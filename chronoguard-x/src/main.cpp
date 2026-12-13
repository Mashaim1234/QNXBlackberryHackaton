#include "supervisor.hpp"
#include "demo_peer.hpp"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <string>

namespace {

using namespace chronoguard;

enum class Scenario {
    Safe, Tampered, WrongSession, Expired, Future, InvalidTtl, UnknownAction,
    Replay, RejectedReplay, Overspeed, Obstacle, Interlock, EmergencyStop,
    SensorFault, StaleTelemetry, DecisionDeadline, Stop, Watchdog, WatchdogObstacle
};

struct Example {
    std::string_view name;
    Scenario scenario;
    Decision expected;
    std::uint32_t expected_speed;
};

constexpr Example examples[] = {
    {"safe", Scenario::Safe, Decision::Accepted, 500},
    {"tampered", Scenario::Tampered, Decision::InvalidSignature, 0},
    {"wrong-session", Scenario::WrongSession, Decision::WrongSession, 0},
    {"expired", Scenario::Expired, Decision::Expired, 0},
    {"future", Scenario::Future, Decision::FutureCommand, 0},
    {"invalid-ttl", Scenario::InvalidTtl, Decision::InvalidTtl, 0},
    {"unknown-action", Scenario::UnknownAction, Decision::InvalidAction, 0},
    {"replay", Scenario::Replay, Decision::Replay, 500},
    {"rejected-replay", Scenario::RejectedReplay, Decision::Replay, 0},
    {"overspeed", Scenario::Overspeed, Decision::SpeedLimit, 0},
    {"obstacle", Scenario::Obstacle, Decision::Obstacle, 0},
    {"interlock", Scenario::Interlock, Decision::InterlockOpen, 0},
    {"estop", Scenario::EmergencyStop, Decision::EmergencyStop, 0},
    {"sensor-fault", Scenario::SensorFault, Decision::SensorFault, 0},
    {"stale-telemetry", Scenario::StaleTelemetry, Decision::StaleTelemetry, 0},
    {"decision-deadline", Scenario::DecisionDeadline, Decision::DecisionDeadline, 0},
    {"stop", Scenario::Stop, Decision::Accepted, 0},
    {"watchdog", Scenario::Watchdog, Decision::LeaseExpired, 0},
    {"watchdog-obstacle", Scenario::WatchdogObstacle, Decision::Obstacle, 0}
};

class DemoClock final : public Clock {
public:
    Tick now_ms() const noexcept override {
        const Tick now = clock_.now_ms() + offset_;
        offset_ += simulated_read_cost_ms_;
        return now;
    }
    void advance(Tick milliseconds) noexcept { offset_ += milliseconds; }
    void set_read_cost(Tick milliseconds) noexcept { simulated_read_cost_ms_ = milliseconds; }

private:
    MonotonicClock clock_;
    mutable Tick offset_ = 10'000;
    Tick simulated_read_cost_ms_{};
};

bool run(const Example& example) {
    DemoCredentials credentials;
    DemoClock clock;
    SimulatedMachine machine;
    Authenticator issuer(credentials.key());
    Supervisor supervisor(machine, clock, credentials.key(), credentials.session());
    const auto now = clock.now_ms();
    MachineState state{now, true, true, false, false};
    Command command{credentials.session(), 1, now, 250, Action::SetSpeed, 500};

    switch (example.scenario) {
    case Scenario::WrongSession: command.session[0] ^= 1; break;
    case Scenario::Expired: command.issued_ms -= command.ttl_ms; break;
    case Scenario::Future: command.issued_ms += 100; break;
    case Scenario::InvalidTtl: command.ttl_ms = 0; break;
    case Scenario::UnknownAction: command.action = static_cast<Action>(99); break;
    case Scenario::Overspeed: command.speed_mm_s = SafetyPolicy::max_speed_mm_s + 1; break;
    case Scenario::RejectedReplay:
    case Scenario::Obstacle: state.obstacle_detected = true; break;
    case Scenario::Interlock: state.interlock_closed = false; break;
    case Scenario::EmergencyStop: state.emergency_stop = true; break;
    case Scenario::SensorFault: state.sensors_healthy = false; break;
    case Scenario::StaleTelemetry: state.sampled_ms -= SafetyPolicy::max_telemetry_age_ms; break;
    default: break;
    }

    machine.update_state(state);
    auto packet = seal_demo_command(issuer, command);
    if (example.scenario == Scenario::Tampered) {
        ++packet.command.speed_mm_s;
    }
    if (example.scenario == Scenario::DecisionDeadline) {
        clock.set_read_cost(TimingPolicy::decision_budget_ms);
    }

    const auto started = std::chrono::steady_clock::now();
    auto decision = supervisor.submit(packet);
    auto elapsed = std::chrono::steady_clock::now() - started;
    const auto retime = [&](auto operation) {
        const auto start = std::chrono::steady_clock::now();
        const auto result = operation();
        elapsed = std::chrono::steady_clock::now() - start;
        return result;
    };

    if (example.scenario == Scenario::RejectedReplay && decision == Decision::Obstacle) {
        state.obstacle_detected = false;
        machine.update_state(state);
        decision = retime([&] { return supervisor.submit(packet); });
    } else if (decision == Decision::Accepted) {
        switch (example.scenario) {
        case Scenario::Replay:
            decision = retime([&] { return supervisor.submit(packet); });
            break;
        case Scenario::Stop:
            command.sequence = 2;
            command.issued_ms = clock.now_ms();
            command.action = Action::Stop;
            command.speed_mm_s = 0;
            packet = seal_demo_command(issuer, command);
            decision = retime([&] { return supervisor.submit(packet); });
            break;
        case Scenario::Watchdog:
            clock.advance(command.ttl_ms);
            decision = retime([&] { return supervisor.tick(); });
            break;
        case Scenario::WatchdogObstacle:
            state.obstacle_detected = true;
            machine.update_state(state);
            decision = retime([&] { return supervisor.tick(); });
            break;
        default: break;
        }
    }

    const bool matches = decision == example.expected && machine.speed() == example.expected_speed;
    const auto elapsed_us = std::chrono::duration<double, std::micro>(elapsed).count();
    std::cout << (matches ? "PASS  " : "FAIL  ") << std::left << std::setw(19) << example.name
              << describe(decision) << " | speed " << machine.speed() << " mm/s | "
              << std::fixed << std::setprecision(1) << elapsed_us << " us\n";
    if (!matches) {
        std::cout << "      Expected " << describe(example.expected) << " at "
                  << example.expected_speed << " mm/s\n";
    }
    return matches;
}

void list() {
    for (const auto& example : examples) {
        std::cout << "  " << example.name << '\n';
    }
}

bool run_named(std::string_view name) {
    const auto* result = std::find_if(std::begin(examples), std::end(examples),
                                     [name](const Example& item) { return item.name == name; });
    if (result == std::end(examples)) {
        std::cerr << "Unknown scenario: " << name << '\n';
        return false;
    }
    return run(*result);
}

bool run_all() {
    bool passed = true;
    for (const auto& example : examples) {
        passed = run(example) && passed;
    }
    return passed;
}

} // namespace

int main(int argc, char** argv) {
    try {
        std::cout << "ChronoGuard X | simulated mobile machine\n";
        if (argc == 1) {
            return run_all() ? 0 : 1;
        }
        const std::string_view option = argv[1];
        if (argc == 2 && option == "--verify") {
            const bool scenarios_passed = run_all();
            const bool ipc_passed = run_ipc_demo(IpcMode::Scripted) == 0;
            const bool timing_passed = run_ipc_demo(IpcMode::TimingCheck) == 0;
            const bool passed = scenarios_passed && ipc_passed && timing_passed;
            std::cout << (passed ? "PASS: ChronoGuard X verification" : "FAIL: ChronoGuard X verification")
                      << '\n';
            return passed ? 0 : 1;
        }
        if (argc == 2 && (option == "--ipc-demo" || option == "--ipc-live")) {
            return chronoguard::run_ipc_demo(option == "--ipc-live" ? IpcMode::Live : IpcMode::Scripted);
        }
        if (argc == 2 && option == "--ipc-benchmark") {
            return run_ipc_demo(IpcMode::Benchmark);
        }
        if (argc == 2 && option == "--showcase") {
            std::cout << "QNX IPC latency benchmark\n";
            const int benchmark = run_ipc_demo(IpcMode::Benchmark);
            if (benchmark != 0) {
                return benchmark;
            }
            std::cout << "\nLive command supervisor\n";
            const int live = run_ipc_demo(IpcMode::Live);
            if (live == 0) {
                std::cout << "PASS: ChronoGuard X showcase\n";
            }
            return live;
        }
        if (argc == 2 && (option == "--help" || option == "--list")) {
            std::cout << "Usage: chronoguard-x [--verify | --interactive | --ipc-demo | "
                         "--ipc-live | --ipc-benchmark | --showcase | scenario ...]\n";
            list();
            return 0;
        }
        if (argc == 2 && option == "--interactive") {
            std::cout << "Enter a scenario, all, list, or quit.\n";
            std::string input;
            while (std::cout << "chronoguard> " && std::getline(std::cin, input) && input != "quit") {
                if (input == "list") {
                    list();
                } else if (input == "all") {
                    run_all();
                } else if (!input.empty()) {
                    run_named(input);
                }
            }
            return 0;
        }
        bool passed = true;
        for (int i = 1; i < argc; ++i) {
            passed = run_named(argv[i]) && passed;
        }
        return passed ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << "ChronoGuard X: " << error.what() << '\n';
        return 1;
    }
}

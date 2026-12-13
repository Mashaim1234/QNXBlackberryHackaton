#include "live_console.hpp"

#include <charconv>
#include <chrono>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

namespace chronoguard {
namespace {

constexpr Tick obstacle_arrival_ms = 200;
constexpr Tick obstacle_clear_ms = 1'400;
constexpr std::uint32_t motion_ttl_ms = 500;
constexpr Tick observation_margin_ms = 150;
constexpr auto commands = "move <mm/s>, stop, status, timing, expire, tamper, replay, quit";

void show_timing(const LiveTiming& timing, std::uint64_t command_replies) {
    std::cout << "Command decisions " << timing.command_decisions
              << " | console replies " << command_replies << " | max processing ";
    if (timing.command_decisions != 0) {
        std::cout << std::fixed << std::setprecision(3) << timing.max_decision_ns / 1'000.0
                  << " us" << std::defaultfloat;
    } else {
        std::cout << "no samples yet";
    }
    std::cout << " | deadline rejections " << timing.deadline_rejections << '\n';
    const auto show_stop = [](const char* label, bool observed, Tick delay) {
        std::cout << label;
        if (observed) {
            std::cout << delay << " ms\n";
        } else {
            std::cout << "no sample yet\n";
        }
    };
    show_stop("Simulated obstacle to stop ", timing.observed_obstacle_stop, timing.obstacle_stop_ms);
    show_stop("Lease expiry to simulated stop ", timing.observed_lease_stop, timing.lease_stop_ms);
}

} // namespace

MachineState LiveSimulation::snapshot(Tick now) const noexcept {
    bool obstacle = false;
    if (first_motion_ && now >= *first_motion_) {
        const Tick elapsed = now - *first_motion_;
        obstacle = elapsed >= obstacle_arrival_ms && elapsed < obstacle_clear_ms;
    }
    return MachineState{now, true, true, obstacle, false};
}

void LiveSimulation::observe_motion(Tick now) noexcept {
    if (!first_motion_) {
        first_motion_ = now;
    }
}

std::optional<Tick> LiveSimulation::obstacle_arrival() const noexcept {
    if (!first_motion_) {
        return std::nullopt;
    }
    return *first_motion_ + obstacle_arrival_ms;
}

bool run_live_console(const LiveClient& client, const DemoCredentials& credentials,
                      const Clock& clock) {
    Authenticator issuer(credentials.key());
    std::uint64_t sequence = 0;
    std::uint64_t command_replies = 0;
    const auto make_command = [&](Action action, std::uint32_t speed) {
        return Command{credentials.session(), ++sequence, clock.now_ms(), motion_ttl_ms, action, speed};
    };
    const auto send_command = [&](const SignedCommand& packet) {
        const int result = client.submit(packet);
        if (result == -1) {
            std::perror("Command IPC");
            return false;
        }
        ++command_replies;
        std::cout << "Command #" << packet.command.sequence << " -> "
                  << describe(static_cast<Decision>(result)) << '\n';
        return true;
    };

    std::cout << "Commands: " << commands << '\n'
              << "A simulated obstacle crosses the path during the first move.\n";
    std::string line;
    while (std::cout << "ipc> " && std::getline(std::cin, line)) {
        std::istringstream input(line);
        std::string action, value, extra;
        if (!(input >> action)) {
            continue;
        }
        input >> value >> extra;
        if (!extra.empty() || (action != "move" && !value.empty())) {
            std::cout << "Commands: " << commands << '\n';
            continue;
        }
        if (action == "quit") {
            return true;
        }
        if (action == "status" || action == "timing") {
            LiveStatus status{};
            if (!client.read_status(status)) {
                std::perror("Status IPC");
                return false;
            }
            if (action == "timing") {
                show_timing(status.timing, command_replies);
            } else {
                std::cout << "Speed " << status.speed_mm_s << " mm/s | path "
                          << (status.obstacle_detected ? "blocked" : "clear")
                          << " | last watchdog intervention: "
                          << (status.last_intervention == Decision::Accepted ? "none" :
                              describe(status.last_intervention)) << '\n';
            }
            continue;
        }
        if (action == "move") {
            std::uint32_t speed = 0;
            const auto end = value.data() + value.size();
            const auto result = std::from_chars(value.data(), end, speed);
            if (result.ec != std::errc{} || result.ptr != end) {
                std::cout << "Enter a whole number in mm/s, for example move 500.\n";
                continue;
            }
            if (!send_command(seal_demo_command(issuer, make_command(Action::SetSpeed, speed)))) {
                return false;
            }
        } else if (action == "stop" || action == "replay") {
            const auto packet = seal_demo_command(issuer, make_command(Action::Stop, 0));
            if (!send_command(packet) || (action == "replay" && !send_command(packet))) {
                return false;
            }
        } else if (action == "tamper") {
            auto packet = seal_demo_command(issuer, make_command(Action::SetSpeed, 400));
            ++packet.command.speed_mm_s;
            if (!send_command(packet)) {
                return false;
            }
        } else if (action == "expire") {
            auto command = make_command(Action::SetSpeed, 500);
            command.issued_ms = 0;
            command.ttl_ms = 1;
            if (!send_command(seal_demo_command(issuer, command))) {
                return false;
            }
        } else {
            std::cout << "Commands: " << commands << '\n';
        }
    }
    return std::cin.eof();
}

bool run_timing_check(const LiveClient& client, const DemoCredentials& credentials,
                      const Clock& clock) {
    Authenticator issuer(credentials.key());
    LiveStatus status{};
    const auto read_status = [&] {
        if (client.read_status(status)) {
            return true;
        }
        std::perror("Status IPC");
        return false;
    };
    const auto expect_decisions = [&](std::uint64_t expected) {
        if (status.timing.command_decisions == expected) {
            return true;
        }
        std::cerr << "FAIL: expected " << expected << " command decisions, observed "
                  << status.timing.command_decisions << '\n';
        return false;
    };
    const auto exercise_motion = [&](std::uint64_t sequence, Tick quiet_ms, Decision stop_reason) {
        const Command move{credentials.session(), sequence, clock.now_ms(), motion_ttl_ms,
                           Action::SetSpeed, 500};
        const int reply = client.submit(seal_demo_command(issuer, move));
        if (reply == -1) {
            std::perror("Motion IPC");
            return false;
        }
        if (reply != static_cast<int>(Decision::Accepted)) {
            std::cerr << "FAIL: move rejected, " << describe(static_cast<Decision>(reply)) << '\n';
            return false;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(quiet_ms));
        const Tick query_started = clock.now_ms();
        if (!read_status() || !expect_decisions(sequence)) {
            return false;
        }
        if (status.speed_mm_s != 0 || status.obstacle_detected ||
            status.last_intervention != stop_reason || status.last_watchdog_stop_ms >= query_started) {
            std::cerr << "FAIL: expected watchdog stop before status query for " << describe(stop_reason)
                      << ", observed " << describe(status.last_intervention)
                      << " at " << status.speed_mm_s << " mm/s\n";
            return false;
        }
        return true;
    };

    if (!read_status() || !expect_decisions(0) ||
        !exercise_motion(1, obstacle_clear_ms + observation_margin_ms, Decision::Obstacle)) {
        return false;
    }
    if (!status.timing.observed_obstacle_stop) {
        std::cerr << "FAIL: missing obstacle stop measurement\n";
        return false;
    }
    if (!exercise_motion(2, motion_ttl_ms + observation_margin_ms, Decision::LeaseExpired)) {
        return false;
    }
    if (!status.timing.observed_obstacle_stop || !status.timing.observed_lease_stop) {
        std::cerr << "FAIL: expected both watchdog stop measurements\n";
        return false;
    }
    show_timing(status.timing, 2);
    return true;
}

} // namespace chronoguard

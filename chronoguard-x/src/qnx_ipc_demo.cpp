#include "demo_peer.hpp"

#include <cstdio>

#if defined(__QNXNTO__)

#include "live_console.hpp"
#include "supervisor.hpp"
#include "wire.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <exception>
#include <optional>
#include <signal.h>
#include <sys/neutrino.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

namespace chronoguard {
namespace {

constexpr Tick demo_limit_ms = 5'000;
constexpr std::uint64_t receive_timeout_ns = 10'000'000;
constexpr std::uint64_t send_timeout_ns = 1'000'000'000;
constexpr unsigned char status_request = 'S';

class ControlChannel {
public:
    ControlChannel() noexcept : id_(ChannelCreate(_NTO_CHF_FIXED_PRIORITY)) {}
    ~ControlChannel() { close(); }
    ControlChannel(const ControlChannel&) = delete;
    ControlChannel& operator=(const ControlChannel&) = delete;

    int id() const noexcept { return id_; }

    void close() noexcept {
        if (id_ != -1) {
            ChannelDestroy(id_);
            id_ = -1;
        }
    }

private:
    int id_;
};

class ProducerConnection final : public LiveClient {
public:
    ProducerConnection(pid_t supervisor, int channel) noexcept
        : id_(ConnectAttach(0, supervisor, channel, _NTO_SIDE_CHANNEL, 0)) {}

    ~ProducerConnection() override {
        if (id_ != -1) {
            ConnectDetach(id_);
        }
    }
    ProducerConnection(const ProducerConnection&) = delete;
    ProducerConnection& operator=(const ProducerConnection&) = delete;

    bool connected() const noexcept { return id_ != -1; }

    int submit(const SignedCommand& packet) const noexcept override {
        const auto bytes = encode_packet(packet);
        return send(bytes.data(), bytes.size());
    }

    bool read_status(LiveStatus& status) const noexcept override {
        return send(&status_request, sizeof(status_request), &status, sizeof(status)) == 0;
    }

    int send(const void* bytes, std::size_t length, void* reply = nullptr,
             std::size_t reply_size = 0) const noexcept {
        if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                         nullptr, &send_timeout_ns, nullptr) == -1) {
            return -1;
        }
        return MsgSend(id_, bytes, length, reply, reply_size);
    }

private:
    const int id_;
};

bool expect_reply(const ProducerConnection& connection, const SignedCommand& packet,
                  const char* label, Decision expected) {
    const int result = connection.submit(packet);
    if (result == -1) {
        std::perror(label);
        return false;
    }
    const auto decision = static_cast<Decision>(result);
    const auto description = describe(decision);
    std::printf("%s: %s -> %.*s\n", decision == expected ? "PASS" : "FAIL", label,
                static_cast<int>(description.size()), description.data());
    return decision == expected;
}

bool run_producer(pid_t supervisor, int channel, const DemoCredentials& credentials, IpcMode mode) {
    const ProducerConnection connection(supervisor, channel);
    if (!connection.connected()) {
        std::perror("ConnectAttach");
        return false;
    }
    MonotonicClock clock;
    if (mode == IpcMode::Live) {
        return run_live_console(connection, credentials, clock);
    }
    if (mode == IpcMode::TimingCheck) {
        return run_timing_check(connection, credentials, clock);
    }
    if (mode == IpcMode::Benchmark) {
        return run_ipc_benchmark(connection, credentials, clock);
    }
    const unsigned char malformed = 0;
    if (connection.send(&malformed, sizeof(malformed)) != -1 || errno != EBADMSG) {
        std::fputs("FAIL: supervisor did not reject the short IPC frame\n", stderr);
        return false;
    }
    std::puts("PASS: malformed IPC frame rejected");

    Authenticator issuer(credentials.key());
    Command command{credentials.session(), 1, clock.now_ms(), 500, Action::SetSpeed, 500};
    auto tampered = seal_demo_command(issuer, command);
    ++tampered.command.speed_mm_s;
    if (!expect_reply(connection, tampered, "tampered", Decision::InvalidSignature)) {
        return false;
    }

    command.issued_ms = 0;
    command.ttl_ms = 1;
    if (!expect_reply(connection, seal_demo_command(issuer, command), "expired", Decision::Expired)) {
        return false;
    }

    command.issued_ms = clock.now_ms();
    command.ttl_ms = 500;
    command.speed_mm_s = SafetyPolicy::max_speed_mm_s + 1;
    if (!expect_reply(connection, seal_demo_command(issuer, command), "overspeed", Decision::SpeedLimit)) {
        return false;
    }

    command.sequence = 2;
    command.issued_ms = clock.now_ms();
    command.speed_mm_s = 500;
    const auto motion = seal_demo_command(issuer, command);
    return expect_reply(connection, motion, "safe motion", Decision::Accepted) &&
           expect_reply(connection, motion, "replay", Decision::Replay);
}

struct IpcSession {
    pid_t producer;
    IpcMode mode;
    std::optional<int> producer_status;
};

bool serve(int channel, Supervisor& supervisor, SimulatedMachine& machine,
           const MonotonicClock& clock, IpcSession& session) {
    const bool live = session.mode != IpcMode::Scripted;
    const bool simulate_obstacle = session.mode == IpcMode::Live || session.mode == IpcMode::TimingCheck;
    const Tick started = clock.now_ms();
    bool was_moving = false;
    LiveSimulation simulation;
    LiveTiming timing{};
    const auto record_watchdog = [&](const WatchdogIntervention& intervention) {
        if (intervention.reason == Decision::Obstacle) {
            const auto arrival = simulation.obstacle_arrival();
            if (arrival && intervention.stopped_ms >= *arrival) {
                timing.obstacle_stop_ms = intervention.stopped_ms - *arrival;
                timing.observed_obstacle_stop = true;
            }
        } else if (intervention.lease_lateness_ms) {
            timing.lease_stop_ms = *intervention.lease_lateness_ms;
            timing.observed_lease_stop = true;
        }
    };
    const auto sample = [&](Tick now) {
        machine.update_state(live ? simulation.snapshot(now) : MachineState{now, true, true, false, false});
        const auto decision = supervisor.tick();
        if (live && decision != Decision::Accepted) {
            record_watchdog(supervisor.last_watchdog_intervention());
        }
        return decision;
    };

    for (Tick now = clock.now_ms(); live || now - started < demo_limit_ms; now = clock.now_ms()) {
        const auto watchdog = sample(now);
        if (live) {
            int status = 0;
            const auto reaped = waitpid(session.producer, &status, WNOHANG);
            if (reaped == session.producer) {
                session.producer_status = status;
                return true;
            }
            if (reaped == -1 && errno != EINTR) {
                std::perror("waitpid");
                return false;
            }
        }
        if (!live && watchdog != Decision::Accepted) {
            const bool stopped = was_moving && watchdog == Decision::LeaseExpired && machine.speed() == 0;
            std::printf("%s: supervisor watchdog, simulated speed %u mm/s\n",
                        stopped ? "PASS" : "FAIL", static_cast<unsigned>(machine.speed()));
            return stopped;
        }

        WirePacket bytes{};
        struct _msg_info info {};
        if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE,
                         nullptr, &receive_timeout_ns, nullptr) == -1) {
            std::perror("TimerTimeout");
            return false;
        }
        const auto received = MsgReceive(channel, bytes.data(), bytes.size(), &info);
        if (received == 0 || (received == -1 && (errno == ETIMEDOUT || errno == EINTR))) {
            continue;
        }
        if (received == -1) {
            std::perror("MsgReceive");
            return false;
        }

        if (info.pid != session.producer) {
            MsgError(received, EPERM);
            continue;
        }
        if (live) {
            sample(clock.now_ms());
            if (info.srcmsglen == 1 && info.msglen == 1 && bytes.front() == status_request) {
                if (info.dstmsglen != static_cast<decltype(info.dstmsglen)>(sizeof(LiveStatus))) {
                    MsgError(received, EBADMSG);
                    continue;
                }
                const auto& last_stop = supervisor.last_watchdog_intervention();
                const LiveStatus status{machine.speed(), machine.snapshot().obstacle_detected,
                                        last_stop.reason, last_stop.stopped_ms, timing};
                MsgReply(received, 0, &status, sizeof(status));
                continue;
            }
        }

        SignedCommand packet{};
        if (info.srcmsglen != static_cast<decltype(info.srcmsglen)>(bytes.size()) ||
            info.msglen != static_cast<decltype(info.msglen)>(bytes.size()) ||
            !decode_packet(bytes, packet)) {
            MsgError(received, EBADMSG);
            continue;
        }

        using DecisionClock = std::chrono::steady_clock;
        const auto command_start = live ? DecisionClock::now() : DecisionClock::time_point{};
        const auto decision = supervisor.submit(packet);
        if (live) {
            const auto decision_end = DecisionClock::now();
            const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
                decision_end - command_start);
            ++timing.command_decisions;
            timing.max_decision_ns = std::max(timing.max_decision_ns,
                                              static_cast<std::uint64_t>(elapsed.count()));
            if (decision == Decision::DecisionDeadline) {
                ++timing.deadline_rejections;
            }
            record_watchdog(supervisor.last_watchdog_intervention());
            if (simulate_obstacle && decision == Decision::Accepted && machine.speed() != 0) {
                simulation.observe_motion(clock.now_ms());
            }
        }
        was_moving = was_moving || machine.speed() != 0;
        MsgReply(received, static_cast<int>(decision), nullptr, 0);
    }
    std::fputs("FAIL: demo ended before observing the watchdog stop\n", stderr);
    return false;
}

bool producer_succeeded(const IpcSession& session) {
    if (session.producer_status) {
        return WIFEXITED(*session.producer_status) && WEXITSTATUS(*session.producer_status) == 0;
    }
    int status = 0;
    pid_t result;
    do {
        result = waitpid(session.producer, &status, 0);
    } while (result == -1 && errno == EINTR);
    if (result == -1) {
        std::perror("waitpid");
        return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

} // namespace

int run_ipc_demo(IpcMode mode) {
    ControlChannel channel;
    if (channel.id() == -1) {
        std::perror("ChannelCreate");
        return 1;
    }
    DemoCredentials credentials;
    MonotonicClock clock;
    SimulatedMachine machine;
    const pid_t supervisor_pid = getpid();
    IpcSession session{0, mode, std::nullopt};
    bool stopped;
    {
        Supervisor supervisor(machine, clock, credentials.key(), credentials.session());
        std::fflush(nullptr);
        session.producer = fork();
        if (session.producer == -1) {
            std::perror("fork");
            return 1;
        }
        if (session.producer == 0) {
            bool passed = false;
            try {
                passed = run_producer(supervisor_pid, channel.id(), credentials, mode);
            } catch (const std::exception& error) {
                std::fprintf(stderr, "Producer: %s\n", error.what());
            }
            std::fflush(nullptr);
            _exit(passed ? 0 : 1);
        }

        std::printf("Supervisor PID %lld | producer PID %lld\n",
                    static_cast<long long>(supervisor_pid), static_cast<long long>(session.producer));
        std::fflush(stdout);
        stopped = serve(channel.id(), supervisor, machine, clock, session);
    }

    channel.close();
    if (!stopped && mode != IpcMode::Scripted && !session.producer_status) {
        kill(session.producer, SIGTERM);
    }
    const bool producer_ok = producer_succeeded(session);
    const bool passed = stopped && producer_ok;
    if (mode == IpcMode::Live) {
        std::puts(passed ? "PASS: live session closed at 0 mm/s" : "FAIL: live session ended with an error");
    } else if (mode == IpcMode::TimingCheck) {
        std::puts(passed ? "PASS: QNX watchdog timing and command counts" :
                            "FAIL: QNX watchdog timing or command counts");
    } else if (mode == IpcMode::Benchmark) {
        std::puts(passed ? "PASS: QNX IPC latency benchmark" : "FAIL: QNX IPC latency benchmark");
    } else {
        std::puts(passed ? "PASS: two-process QNX IPC demo" : "FAIL: two-process QNX IPC demo");
    }
    return passed ? 0 : 1;
}

} // namespace chronoguard

#else

namespace chronoguard {

int run_ipc_demo(IpcMode) {
    std::fputs("The two-process IPC demo requires a QNX target.\n", stderr);
    return 2;
}

} // namespace chronoguard

#endif

#include "live_console.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <iomanip>
#include <iostream>

namespace chronoguard {

bool run_ipc_benchmark(const LiveClient& client, const DemoCredentials& credentials,
                       const Clock& clock) {
    using SampleClock = std::chrono::steady_clock;
    using Microseconds = std::chrono::duration<double, std::micro>;
    constexpr std::size_t cycles = 100;
    constexpr std::size_t commands_per_cycle = 4;
    constexpr std::uint32_t motion_ttl_ms = 500;
    std::array<SampleClock::duration, cycles * commands_per_cycle + 1> samples{};

    Authenticator issuer(credentials.key());
    std::uint64_t sequence = 0;
    std::size_t completed = 0;
    const auto measure = [&](const SignedCommand& packet, Decision expected) {
        const auto started = SampleClock::now();
        const int reply = client.submit(packet);
        const auto elapsed = SampleClock::now() - started;
        if (reply == -1) {
            std::perror("Benchmark IPC");
            return false;
        }
        const auto actual = static_cast<Decision>(reply);
        if (actual != expected) {
            std::cerr << "FAIL: benchmark command #" << packet.command.sequence
                      << " expected " << describe(expected) << ", observed " << describe(actual) << '\n';
            return false;
        }
        samples[completed++] = elapsed;
        return true;
    };

    for (std::size_t cycle = 0; cycle < cycles; ++cycle) {
        const auto motion = seal_demo_command(issuer, Command{credentials.session(), ++sequence,
            clock.now_ms(), motion_ttl_ms, Action::SetSpeed, 500});
        auto tampered = motion;
        ++tampered.command.speed_mm_s;
        const auto expired = seal_demo_command(issuer, Command{credentials.session(), ++sequence,
            0, 1, Action::SetSpeed, 500});
        if (!measure(motion, Decision::Accepted) || !measure(motion, Decision::Replay) ||
            !measure(tampered, Decision::InvalidSignature) || !measure(expired, Decision::Expired)) {
            return false;
        }
    }

    const auto stop = seal_demo_command(issuer, Command{credentials.session(), ++sequence,
        clock.now_ms(), motion_ttl_ms, Action::Stop, 0});
    if (!measure(stop, Decision::Accepted)) {
        return false;
    }

    LiveStatus status{};
    if (!client.read_status(status)) {
        std::perror("Benchmark status IPC");
        return false;
    }
    if (status.timing.command_decisions != completed || status.speed_mm_s != 0) {
        std::cerr << "FAIL: expected " << completed << " command decisions and 0 mm/s, observed "
                  << status.timing.command_decisions << " decisions at " << status.speed_mm_s << " mm/s\n";
        return false;
    }

    std::sort(samples.begin(), samples.end());
    const auto percentile_us = [&](std::size_t percent) {
        const std::size_t rank = (samples.size() * percent + 99) / 100;
        return Microseconds(samples[rank - 1]).count();
    };
    std::cout << "Command decisions " << completed << " | simulated speed " << status.speed_mm_s << " mm/s\n"
              << "Rejected " << cycles << " replayed, " << cycles << " tampered, "
              << cycles << " expired commands\n"
              << std::fixed << std::setprecision(1)
              << "Command round-trip (us) p50 " << percentile_us(50)
              << " | p95 " << percentile_us(95) << " | p99 " << percentile_us(99)
              << " | max " << Microseconds(samples.back()).count() << '\n'
              << "Supervisor max processing " << status.timing.max_decision_ns / 1'000.0 << " us\n";
    return true;
}

} // namespace chronoguard

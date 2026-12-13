#pragma once

#include "demo_peer.hpp"
#include "machine.hpp"

#include <optional>

namespace chronoguard {

struct LiveTiming {
    std::uint64_t command_decisions{};
    std::uint64_t max_decision_ns{};
    std::uint64_t deadline_rejections{};
    Tick obstacle_stop_ms{};
    Tick lease_stop_ms{};
    bool observed_obstacle_stop{};
    bool observed_lease_stop{};
};

struct LiveStatus {
    std::uint32_t speed_mm_s{};
    std::uint32_t obstacle_detected{};
    Decision last_intervention{Decision::Accepted};
    Tick last_watchdog_stop_ms{};
    LiveTiming timing;
};

class LiveClient {
public:
    virtual ~LiveClient() = default;
    virtual int submit(const SignedCommand& packet) const noexcept = 0;
    virtual bool read_status(LiveStatus& status) const noexcept = 0;
};

bool run_live_console(const LiveClient& client, const DemoCredentials& credentials,
                      const Clock& clock);
bool run_timing_check(const LiveClient& client, const DemoCredentials& credentials,
                      const Clock& clock);
bool run_ipc_benchmark(const LiveClient& client, const DemoCredentials& credentials,
                       const Clock& clock);

class LiveSimulation {
public:
    MachineState snapshot(Tick now) const noexcept;
    void observe_motion(Tick now) noexcept;
    std::optional<Tick> obstacle_arrival() const noexcept;

private:
    std::optional<Tick> first_motion_;
};

} // namespace chronoguard

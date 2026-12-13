#pragma once

#include "machine.hpp"

namespace chronoguard {

class TimingPolicy {
public:
    static constexpr Tick max_ttl_ms = 1'000;
    static constexpr Tick decision_budget_ms = 5;

    Decision check(const Command& command, Tick now) const noexcept;
};

class SafetyPolicy {
public:
    static constexpr Tick max_telemetry_age_ms = 100;
    static constexpr std::uint32_t max_speed_mm_s = 1'000;

    Decision check_action(const Command& command) const noexcept;
    Decision check_motion(const MachineState& state, Tick now) const noexcept;
};

} // namespace chronoguard

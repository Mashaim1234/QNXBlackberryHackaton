#pragma once

#include "command.hpp"

#include <chrono>

namespace chronoguard {

class Clock {
public:
    virtual ~Clock() = default;
    virtual Tick now_ms() const noexcept = 0;
};

class MonotonicClock final : public Clock {
public:
    Tick now_ms() const noexcept override {
        using namespace std::chrono;
        return static_cast<Tick>(duration_cast<milliseconds>(
            steady_clock::now().time_since_epoch()).count());
    }
};

struct MachineState {
    Tick sampled_ms{};
    bool sensors_healthy{};
    bool interlock_closed{};
    bool obstacle_detected{};
    bool emergency_stop{};
};

class Machine {
public:
    virtual ~Machine() = default;
    virtual MachineState snapshot() const noexcept = 0;
    virtual void set_speed(std::uint32_t speed_mm_s) noexcept = 0;
};

class SimulatedMachine final : public Machine {
public:
    MachineState snapshot() const noexcept override { return state_; }
    void update_state(MachineState state) noexcept { state_ = state; }
    void set_speed(std::uint32_t speed_mm_s) noexcept override { speed_ = speed_mm_s; }
    std::uint32_t speed() const noexcept { return speed_; }

private:
    MachineState state_{};
    std::uint32_t speed_{};
};

} // namespace chronoguard

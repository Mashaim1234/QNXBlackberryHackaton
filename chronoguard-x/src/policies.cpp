#include "policies.hpp"

namespace chronoguard {

std::string_view describe(Decision decision) noexcept {
    switch (decision) {
    case Decision::Accepted: return "accepted";
    case Decision::InvalidSignature: return "invalid authentication tag";
    case Decision::WrongSession: return "wrong supervisor session";
    case Decision::InvalidTtl: return "invalid command lifetime";
    case Decision::FutureCommand: return "future timestamp";
    case Decision::Expired: return "expired command";
    case Decision::Replay: return "replayed or out-of-order command";
    case Decision::InvalidAction: return "invalid action or speed";
    case Decision::SpeedLimit: return "speed exceeds simulation limit";
    case Decision::EmergencyStop: return "emergency stop engaged";
    case Decision::InterlockOpen: return "interlock open";
    case Decision::SensorFault: return "sensor unavailable";
    case Decision::StaleTelemetry: return "telemetry too old or future-dated";
    case Decision::Obstacle: return "obstacle detected";
    case Decision::DecisionDeadline: return "supervisor decision deadline exceeded";
    case Decision::LeaseExpired: return "motion authorization expired";
    }
    return "unknown decision";
}

Decision TimingPolicy::check(const Command& command, Tick now) const noexcept {
    if (command.ttl_ms == 0 || command.ttl_ms > max_ttl_ms) {
        return Decision::InvalidTtl;
    }
    if (command.issued_ms > now) {
        return Decision::FutureCommand;
    }
    return now - command.issued_ms >= command.ttl_ms ? Decision::Expired : Decision::Accepted;
}

Decision SafetyPolicy::check_action(const Command& command) const noexcept {
    switch (command.action) {
    case Action::Stop:
        return command.speed_mm_s == 0 ? Decision::Accepted : Decision::InvalidAction;
    case Action::SetSpeed:
        if (command.speed_mm_s == 0) {
            return Decision::InvalidAction;
        }
        return command.speed_mm_s <= max_speed_mm_s ? Decision::Accepted : Decision::SpeedLimit;
    }
    return Decision::InvalidAction;
}

Decision SafetyPolicy::check_motion(const MachineState& state, Tick now) const noexcept {
    if (state.emergency_stop) {
        return Decision::EmergencyStop;
    }
    if (!state.interlock_closed) {
        return Decision::InterlockOpen;
    }
    if (!state.sensors_healthy) {
        return Decision::SensorFault;
    }
    if (state.sampled_ms > now || now - state.sampled_ms >= max_telemetry_age_ms) {
        return Decision::StaleTelemetry;
    }
    return state.obstacle_detected ? Decision::Obstacle : Decision::Accepted;
}

} // namespace chronoguard

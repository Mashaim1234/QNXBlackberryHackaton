#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace chronoguard {

using Tick = std::uint64_t;
using Session = std::array<unsigned char, 16>;
using AuthenticationTag = std::array<unsigned char, 32>;

enum class Action : std::uint8_t { Stop = 1, SetSpeed = 2 };

struct Command {
    Session session{};
    std::uint64_t sequence{};
    Tick issued_ms{};
    std::uint32_t ttl_ms{};
    Action action{};
    std::uint32_t speed_mm_s{};
};

struct SignedCommand {
    Command command{};
    AuthenticationTag tag{};
};

enum class Decision {
    Accepted,
    InvalidSignature,
    WrongSession,
    InvalidTtl,
    FutureCommand,
    Expired,
    Replay,
    InvalidAction,
    SpeedLimit,
    EmergencyStop,
    InterlockOpen,
    SensorFault,
    StaleTelemetry,
    Obstacle,
    DecisionDeadline,
    LeaseExpired
};

std::string_view describe(Decision decision) noexcept;

} // namespace chronoguard

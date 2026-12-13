#include "wire.hpp"

#include <algorithm>

namespace chronoguard {
namespace {

constexpr std::array<unsigned char, 4> version{'C', 'G', 'X', '1'};

void append_integer(unsigned char*& next, std::uint64_t value, unsigned bytes) noexcept {
    while (bytes != 0) {
        --bytes;
        *next++ = static_cast<unsigned char>(value >> (bytes * 8));
    }
}

std::uint64_t read_integer(const unsigned char*& next, unsigned bytes) noexcept {
    std::uint64_t value = 0;
    for (unsigned i = 0; i < bytes; ++i) {
        value = (value << 8) | *next++;
    }
    return value;
}

} // namespace

EncodedCommand encode_command(const Command& command) noexcept {
    EncodedCommand data{};
    auto* next = std::copy(version.begin(), version.end(), data.data());
    next = std::copy(command.session.begin(), command.session.end(), next);
    append_integer(next, command.sequence, 8);
    append_integer(next, command.issued_ms, 8);
    append_integer(next, command.ttl_ms, 4);
    append_integer(next, static_cast<std::uint8_t>(command.action), 1);
    append_integer(next, command.speed_mm_s, 4);
    return data;
}

WirePacket encode_packet(const SignedCommand& packet) noexcept {
    const auto command = encode_command(packet.command);
    WirePacket data{};
    auto tag_start = std::copy(command.begin(), command.end(), data.begin());
    std::copy(packet.tag.begin(), packet.tag.end(), tag_start);
    return data;
}

bool decode_packet(const WirePacket& bytes, SignedCommand& packet) noexcept {
    if (!std::equal(version.begin(), version.end(), bytes.begin())) {
        return false;
    }
    const auto* next = bytes.data() + version.size();
    auto& command = packet.command;
    std::copy_n(next, command.session.size(), command.session.begin());
    next += command.session.size();
    command.sequence = read_integer(next, 8);
    command.issued_ms = read_integer(next, 8);
    command.ttl_ms = static_cast<std::uint32_t>(read_integer(next, 4));
    command.action = static_cast<Action>(read_integer(next, 1));
    command.speed_mm_s = static_cast<std::uint32_t>(read_integer(next, 4));
    std::copy_n(next, packet.tag.size(), packet.tag.begin());
    return true;
}

} // namespace chronoguard

#pragma once

#include "command.hpp"

namespace chronoguard {

using EncodedCommand = std::array<unsigned char, 4 + 16 + 8 + 8 + 4 + 1 + 4>;
using WirePacket = std::array<unsigned char, EncodedCommand{}.size() + AuthenticationTag{}.size()>;

EncodedCommand encode_command(const Command& command) noexcept;
WirePacket encode_packet(const SignedCommand& packet) noexcept;
bool decode_packet(const WirePacket& bytes, SignedCommand& packet) noexcept;

} // namespace chronoguard

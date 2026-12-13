#pragma once

#include "command.hpp"

#include <memory>
#include <openssl/evp.h>

namespace chronoguard {

using CommandKey = std::array<unsigned char, 32>;

class Authenticator {
public:
    explicit Authenticator(const CommandKey& key);
    ~Authenticator();

    bool sign(const Command& command, AuthenticationTag& tag) noexcept;
    bool verify(const SignedCommand& packet) noexcept;

private:
    std::unique_ptr<EVP_MAC_CTX, decltype(&EVP_MAC_CTX_free)> context_;
    CommandKey key_;
};

} // namespace chronoguard

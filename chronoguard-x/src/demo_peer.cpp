#include "demo_peer.hpp"

#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <stdexcept>

namespace chronoguard {

DemoCredentials::DemoCredentials() {
    if (RAND_bytes(session_.data(), static_cast<int>(session_.size())) != 1 ||
        RAND_bytes(key_.data(), static_cast<int>(key_.size())) != 1) {
        OPENSSL_cleanse(key_.data(), key_.size());
        throw std::runtime_error("Could not create demo credentials");
    }
}

DemoCredentials::~DemoCredentials() {
    OPENSSL_cleanse(key_.data(), key_.size());
}

SignedCommand seal_demo_command(Authenticator& issuer, const Command& command) {
    SignedCommand packet{command, {}};
    if (!issuer.sign(command, packet.tag)) {
        throw std::runtime_error("Demo command signing failed");
    }
    return packet;
}

} // namespace chronoguard

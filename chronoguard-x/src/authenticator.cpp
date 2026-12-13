#include "authenticator.hpp"
#include "wire.hpp"

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/params.h>
#include <stdexcept>

namespace chronoguard {

Authenticator::Authenticator(const CommandKey& key)
    : context_(nullptr, EVP_MAC_CTX_free), key_(key) {
    const std::unique_ptr<EVP_MAC, decltype(&EVP_MAC_free)> mac(
        EVP_MAC_fetch(nullptr, "HMAC", nullptr), EVP_MAC_free);
    if (mac) {
        context_.reset(EVP_MAC_CTX_new(mac.get()));
    }
    char digest[] = "SHA256";
    const OSSL_PARAM parameters[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_MAC_PARAM_DIGEST, digest, 0),
        OSSL_PARAM_construct_end()
    };
    if (!context_ || EVP_MAC_init(context_.get(), key_.data(), key_.size(), parameters) != 1) {
        OPENSSL_cleanse(key_.data(), key_.size());
        throw std::runtime_error("OpenSSL HMAC-SHA256 initialization failed");
    }
}

Authenticator::~Authenticator() {
    OPENSSL_cleanse(key_.data(), key_.size());
}

bool Authenticator::sign(const Command& command, AuthenticationTag& tag) noexcept {
    const auto bytes = encode_command(command);
    std::size_t written = 0;
    return EVP_MAC_init(context_.get(), key_.data(), key_.size(), nullptr) == 1 &&
           EVP_MAC_update(context_.get(), bytes.data(), bytes.size()) == 1 &&
           EVP_MAC_final(context_.get(), tag.data(), &written, tag.size()) == 1 &&
           written == tag.size();
}

bool Authenticator::verify(const SignedCommand& packet) noexcept {
    AuthenticationTag expected{};
    return sign(packet.command, expected) &&
           CRYPTO_memcmp(expected.data(), packet.tag.data(), expected.size()) == 0;
}

} // namespace chronoguard

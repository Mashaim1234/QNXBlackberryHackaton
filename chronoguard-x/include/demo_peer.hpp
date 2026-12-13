#pragma once

#include "authenticator.hpp"

namespace chronoguard {

class DemoCredentials {
public:
    DemoCredentials();
    ~DemoCredentials();
    DemoCredentials(const DemoCredentials&) = delete;
    DemoCredentials& operator=(const DemoCredentials&) = delete;

    const CommandKey& key() const noexcept { return key_; }
    const Session& session() const noexcept { return session_; }

private:
    CommandKey key_{};
    Session session_{};
};

SignedCommand seal_demo_command(Authenticator& issuer, const Command& command);
enum class IpcMode { Scripted, Live, TimingCheck, Benchmark };
int run_ipc_demo(IpcMode mode);

} // namespace chronoguard

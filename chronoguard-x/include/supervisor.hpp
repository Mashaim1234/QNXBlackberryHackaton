#pragma once

#include "authenticator.hpp"
#include "policies.hpp"

#include <optional>

namespace chronoguard {

struct WatchdogIntervention {
    Decision reason{Decision::Accepted};
    Tick stopped_ms{};
    std::optional<Tick> lease_lateness_ms;
};

// Submit commands and service the watchdog from one control-loop owner.
class Supervisor {
public:
    Supervisor(Machine& machine, const Clock& clock, const CommandKey& key,
               Session session);
    ~Supervisor();

    Decision submit(const SignedCommand& packet) noexcept;
    Decision tick() noexcept;
    const WatchdogIntervention& last_watchdog_intervention() const noexcept {
        return last_watchdog_intervention_;
    }

private:
    struct Lease {
        Tick issued_ms;
        Tick ttl_ms;
    };

    Decision enforce_watchdog(Tick now) noexcept;
    void stop() noexcept;

    Machine& machine_;
    const Clock& clock_;
    Authenticator authenticator_;
    Session session_;
    TimingPolicy timing_;
    SafetyPolicy safety_;
    std::uint64_t last_sequence_{};
    std::optional<Lease> lease_;
    WatchdogIntervention last_watchdog_intervention_;
};

} // namespace chronoguard

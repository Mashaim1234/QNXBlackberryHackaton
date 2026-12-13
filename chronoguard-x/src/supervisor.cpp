#include "supervisor.hpp"

namespace chronoguard {

Supervisor::Supervisor(Machine& machine, const Clock& clock, const CommandKey& key,
                       Session session)
    : machine_(machine), clock_(clock), authenticator_(key), session_(session) {
    stop();
}

Supervisor::~Supervisor() {
    stop();
}

Decision Supervisor::submit(const SignedCommand& packet) noexcept {
    const Tick started = clock_.now_ms();
    enforce_watchdog(started);
    const auto& command = packet.command;

    if (!authenticator_.verify(packet)) {
        return Decision::InvalidSignature;
    }
    if (command.session != session_) {
        return Decision::WrongSession;
    }
    if (const auto result = timing_.check(command, clock_.now_ms()); result != Decision::Accepted) {
        return result;
    }
    if (command.sequence <= last_sequence_) {
        return Decision::Replay;
    }
    // A fresh, authenticated command has one chance, even if the safety policy refuses it.
    last_sequence_ = command.sequence;

    if (const auto result = safety_.check_action(command); result != Decision::Accepted) {
        return result;
    }
    const auto state = machine_.snapshot();
    const Tick now = clock_.now_ms();
    if (now < started || now - started >= TimingPolicy::decision_budget_ms) {
        stop();
        return Decision::DecisionDeadline;
    }
    if (const auto result = timing_.check(command, now); result != Decision::Accepted) {
        enforce_watchdog(now);
        return result;
    }
    if (command.action == Action::Stop) {
        stop();
        return Decision::Accepted;
    }
    if (const auto result = safety_.check_motion(state, now); result != Decision::Accepted) {
        stop();
        return result;
    }

    machine_.set_speed(command.speed_mm_s);
    lease_ = Lease{command.issued_ms, command.ttl_ms};
    return Decision::Accepted;
}

Decision Supervisor::tick() noexcept {
    return enforce_watchdog(clock_.now_ms());
}

Decision Supervisor::enforce_watchdog(Tick now) noexcept {
    if (!lease_) {
        return Decision::Accepted;
    }
    if (now < lease_->issued_ms || now - lease_->issued_ms >= lease_->ttl_ms) {
        const auto lease = *lease_;
        stop();
        const Tick stopped = clock_.now_ms();
        last_watchdog_intervention_ = {Decision::LeaseExpired, stopped, std::nullopt};
        if (stopped >= lease.issued_ms && stopped - lease.issued_ms >= lease.ttl_ms) {
            last_watchdog_intervention_.lease_lateness_ms = stopped - lease.issued_ms - lease.ttl_ms;
        }
        return Decision::LeaseExpired;
    }
    const auto result = safety_.check_motion(machine_.snapshot(), now);
    if (result != Decision::Accepted) {
        stop();
        last_watchdog_intervention_ = {result, clock_.now_ms(), std::nullopt};
    }
    return result;
}

void Supervisor::stop() noexcept {
    machine_.set_speed(0);
    lease_.reset();
}

} // namespace chronoguard

#ifndef __QNXNTO__
#error Build this sample with the QNX C++ compiler.
#endif

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <sys/neutrino.h>

int main() {
    constexpr int pulse_code = _PULSE_CODE_MINAVAIL;
    constexpr int pulse_value = 42;
    constexpr std::uint64_t receive_timeout_ns = 1'000'000'000;

    const int channel = ChannelCreate(0);
    if (channel == -1) {
        std::perror("ChannelCreate");
        return 1;
    }

    const int connection = ConnectAttach(0, 0, channel, _NTO_SIDE_CHANNEL, 0);
    if (connection == -1) {
        std::perror("ConnectAttach");
        return 1;
    }

    const auto start = std::chrono::steady_clock::now();
    if (MsgSendPulse(connection, -1, pulse_code, pulse_value) == -1) {
        std::perror("MsgSendPulse");
        return 1;
    }

    if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, nullptr,
                     &receive_timeout_ns, nullptr) == -1) {
        std::perror("TimerTimeout");
        return 1;
    }

    struct _pulse pulse {};
    if (MsgReceivePulse(channel, &pulse, sizeof(pulse), nullptr) == -1) {
        std::perror("MsgReceivePulse");
        return 1;
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;

    if (pulse.code != pulse_code || pulse.value.sival_int != pulse_value ||
        elapsed < std::chrono::steady_clock::duration::zero()) {
        std::fputs("FAIL: invalid pulse or monotonic clock reading\n", stderr);
        return 1;
    }

    std::puts("PASS: QNX C++ runtime, monotonic clock, and kernel pulse");
    return 0;
}

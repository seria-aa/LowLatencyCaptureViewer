#pragma once

#include <cstdint>

namespace llcv::capture {

// Packet activity, never signal amplitude: silent PCM is healthy input.
class AudioPacketMonitor {
public:
    static constexpr uint64_t StartupTimeoutMs = 10000;
    static constexpr uint64_t StallTimeoutMs = 5000;
    enum class Timeout { None, Startup, Stalled };

    explicit AudioPacketMonitor(uint64_t startedMs) : startedMs_(startedMs) {}

    Timeout Check(uint64_t nowMs, uint64_t lastPacketMs) const noexcept {
        const bool received = lastPacketMs != 0 && lastPacketMs >= startedMs_;
        const uint64_t since = received ? lastPacketMs : startedMs_;
        const uint64_t limit = received ? StallTimeoutMs : StartupTimeoutMs;
        // A callback can arrive after the caller sampled its clock.
        if (nowMs < since || nowMs - since < limit) return Timeout::None;
        return received ? Timeout::Stalled : Timeout::Startup;
    }

private:
    uint64_t startedMs_;
};

} // namespace llcv::capture

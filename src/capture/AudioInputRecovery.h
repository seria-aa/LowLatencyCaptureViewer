#pragma once

#include "capture/AudioPacketMonitor.h"

namespace llcv::capture {

// Only the diagnostic audio-only graph can restart on missing packets.
using AudioInputWatchdog = AudioPacketMonitor;

enum class AudioInputAttempt { Complete, Failed, InputTimeout };
inline constexpr unsigned AudioInputRetryLimit = 3;

// Attempt must stop/detach/release its graph before returning. Only missing
// packets are retried; device-loss, format rejection and EOS keep their normal
// handling. The budget is per viewer session, not reset by one stray packet.
template<class Attempt, class Running, class Wait, class Notify>
AudioInputAttempt RunAudioInputRecovery(Attempt attempt, Running running,
                                       Wait wait, Notify notify) {
    for (unsigned retry = 0; running(); ++retry) {
        const auto result = attempt();
        if (!running()) return AudioInputAttempt::Complete;
        if (result != AudioInputAttempt::InputTimeout || retry == AudioInputRetryLimit)
            return result;
        notify(retry + 1);
        if (!wait(250u << retry)) return AudioInputAttempt::Complete;
    }
    return AudioInputAttempt::Complete;
}

} // namespace llcv::capture

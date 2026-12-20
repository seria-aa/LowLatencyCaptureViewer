#pragma once

#include <windows.h>
#include <cstdint>
#include <string>

namespace llcv::capture {

// Per attempt. Only mark E_FAIL at the device/driver boundary. In particular,
// errors in a renderer, decoder, or an already running graph are not retries.
struct CaptureOpen {
    std::wstring videoId, audioId;
    bool retryable = false;
    bool internalAudio = false;

    void DriverFailure(HRESULT error) { retryable = error == E_FAIL; }
};

// A silent graph is different from startup failure or a driver-reported
// disconnect. Allow one reopen per playback, across HDMI rate changes.
class VideoInputRecovery {
public:
    static constexpr int64_t WarnUs = 2'000'000;
    static constexpr int64_t ReopenUs = 5'000'000;

    bool Request(int64_t missingUs, const CaptureOpen& input, bool videoOnly, bool allowed) {
        if (used_ || !allowed || missingUs < ReopenUs || input.videoId.empty() ||
            (!videoOnly && !input.internalAudio && input.audioId.empty())) return false;
        used_ = pending_ = true;
        return true;
    }
    bool Pending() const { return pending_; }
    bool TakeRequest() {
        const bool result = pending_;
        pending_ = false;
        return result;
    }
private:
    bool used_ = false;
    bool pending_ = false;
};

// One retry per playback, not per HDMI rate. The caller has released the
// complete failed graph before the wait begins. No changes to saved settings.
class CaptureStartup {
public:
    void Started() { closed_ = true; }

    template<class Open, class Backoff>
    bool Run(const std::wstring& video, const std::wstring& audio, Open open, Backoff wait) {
        CaptureOpen attempt;
        if (open(video, audio, false, attempt)) return true;
        if (closed_ || !attempt.retryable || attempt.videoId.empty()) return false;
        closed_ = true;
        if (!wait()) return false;
        CaptureOpen finalAttempt;
        return open(attempt.videoId, attempt.audioId.empty() ? audio : attempt.audioId,
                    attempt.internalAudio, finalAttempt);
    }

private:
    bool closed_ = false;
};

} // namespace llcv::capture

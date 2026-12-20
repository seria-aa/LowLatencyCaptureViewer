#pragma once

#include <windows.h>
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

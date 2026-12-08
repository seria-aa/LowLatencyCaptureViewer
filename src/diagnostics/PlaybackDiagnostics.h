#pragma once

#include "diagnostics/CaptureFrameRateMonitor.h"
#include <chrono>

namespace llcv::diagnostics {

class PlaybackDiagnostics {
public:
    using Clock = std::chrono::steady_clock;
    struct Sample {
        double inputFps = 0;
        double presentFps = 0;
        CaptureFrameRateMonitor::Observation delivery{};
    };

    Sample Observe(Clock::time_point now, uint64_t tickMs, uint64_t captured,
                   uint64_t presented, int requestedFps, bool tracking) {
        Sample sample;
        if (!tracking) {
            monitor_.Reset();
            tracking_ = false;
            return sample;
        }
        sample.delivery = monitor_.Observe(tickMs, captured, requestedFps);
        const double seconds = std::chrono::duration<double>(now - previous_).count();
        if (tracking_ && seconds > 0 && captured >= captured_ && presented >= presented_) {
            sample.inputFps = (captured - captured_) / seconds;
            sample.presentFps = (presented - presented_) / seconds;
        }
        previous_ = now;
        captured_ = captured;
        presented_ = presented;
        tracking_ = true;
        return sample;
    }

private:
    CaptureFrameRateMonitor monitor_;
    Clock::time_point previous_{};
    uint64_t captured_ = 0, presented_ = 0;
    bool tracking_ = false;
};

} // namespace llcv::diagnostics

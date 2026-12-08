#pragma once

namespace llcv::capture {

// Lives for one playback session. A rejected rate can be retried only
// after a new signal change, never in a loop on a 60 Hz-only device.
class AdaptiveCaptureSession {
public:
    int Rate() const { return rate_; }
    int RejectedRate() const { return rejected_; }

    bool Advance(bool started, int nextRate, bool rejected) {
        if (started && nextRate) {
            fallback_ = rate_;
            rate_ = nextRate;
            rejected_ = 0;
            return true;
        }
        if (!started && rejected && fallback_) {
            rejected_ = rate_;
            rate_ = fallback_;
            fallback_ = 0;
            return true;
        }
        return false;
    }

private:
    int rate_ = 120;
    int fallback_ = 60;
    int rejected_ = 0;
};

} // namespace llcv::capture

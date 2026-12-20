#pragma once

#include "video/Vfg120Cadence.h"

namespace llcv::video {

// Receipt of frames after a long callback gap is a wake-up, not evidence of
// the new mode. The decision uses consecutive pictures captured at 120 Hz.
class HdmiAutoCaptureProbe {
public:
    static constexpr int64_t kSignalGapUs = 350'000;
    static constexpr int64_t kInitialGraceUs = 900'000;
    static constexpr int64_t kResumeSettleUs = 220'000;
    static constexpr int64_t kStableCadenceUs = 1'200'000;

    explicit HdmiAutoCaptureProbe(int connectedFps, int rejectedRate = 0, bool afterSignalLoss = false)
        : rate_(VfgAutoCaptureRate(connectedFps)), announcedRate_(rate_),
          rejectedRate_(rejectedRate), probing_(rate_==120 && rejectedRate_!=60),
          afterSignalLoss_(afterSignalLoss) {}

    bool AnnounceRate(int fps) {
        const int rate=VfgAutoCaptureRate(fps);
        if (!rate || rate==announcedRate_) return false;
        announcedRate_=rate;
        pendingResume_=0;
        returnSince_=0;
        watchingReturn_=rejectedRate_ && !ConnectedRateChanged();
        // Media type notifications can lag the first sample after a gap.
        // Resume picture checks on return even if OnFrame already saw the gap.
        probing_=rate_==120 && !ConnectedRateChanged() && !rejectedRate_;
        ResetObservation();
        return true;
    }

    void OnFrame(int64_t arrival, int64_t signalResume) {
        // Rebuilding a silent graph discards its last callback timestamp.
        // Carry the known interruption across that boundary, but never infer
        // a gap from a normal 120 -> 60 rate change or a fallback.
        if (!firstArrival_) {
            firstArrival_=arrival;
            if (afterSignalLoss_) signalResume=arrival;
        }
        lastArrival_=arrival;
        // A restored graph may repeat the rejected announcement at startup.
        // Unlock only on a new, settled return to the connected rate or a gap.
        if (watchingReturn_) {
            if (!returnSince_) returnSince_=arrival;
            if (arrival-returnSince_>=kResumeSettleUs && arrival-firstArrival_>=kInitialGraceUs) {
                rejectedRate_=0;
                watchingReturn_=false;
                probing_=rate_==120;
            }
        }
        if (signalResume && signalResume<=arrival && signalResume!=seenResume_) {
            seenResume_=signalResume;
            if (afterSignalLoss_ || signalResume-firstArrival_>=kInitialGraceUs) {
                rejectedRate_=0;
                watchingReturn_=false;
                ResetObservation();
                probing_=rate_==120 && !ConnectedRateChanged();
                pendingResume_=rate_==60 && !ConnectedRateChanged() ? signalResume : 0;
                notBefore_=signalResume+kResumeSettleUs;
            }
        }
        if (pendingResume_ && arrival-pendingResume_>=kResumeSettleUs) {
            pendingResume_=0;
            requestedRate_=120;
        }
    }

    bool ConnectedRateChanged() const { return announcedRate_!=rate_; }
    bool WantsPicture(int64_t arrival) const { return probing_ && arrival>=notBefore_; }
    int DetectedRate() const { return detected_; }
    int RequestedRate() const {
        const int target=ConnectedRateChanged() ? announcedRate_ : requestedRate_;
        return lastArrival_>=notBefore_ && target!=rejectedRate_ ? target : 0;
    }

    void OnPicture(int64_t arrival, uint64_t sequence, bool same, bool comparable) {
        if (!WantsPicture(arrival)) return;
        if (!comparable) { ResetObservation(); return; }
        const auto plan=cadence_.Observe(same,arrival,sequence,120);
        const int fps=plan.SourceFps();
        // Keep checking while a downgrade is held by the recorder. A seed
        // means the preceding pair did not match the locked repeat pattern.
        if (fps!=candidate_ || (requestedRate_ && plan.slot==Vfg120Cadence::Slot::Seed)) {
            candidate_=fps;
            candidateSince_=arrival;
            detected_=requestedRate_=0;
        }
        if (!fps || arrival-candidateSince_<kStableCadenceUs) return;
        detected_=fps;
        requestedRate_=(fps==30 || fps==60) ? 60 : 0;
        probing_=requestedRate_!=0;
    }

private:
    void ResetObservation() { cadence_.Reset();candidate_=detected_=requestedRate_=0;candidateSince_=0; }
    const int rate_;
    int announcedRate_,rejectedRate_;
    bool probing_,watchingReturn_=false;
    const bool afterSignalLoss_;
    int candidate_=0,detected_=0,requestedRate_=0;
    int64_t firstArrival_=0,lastArrival_=0,seenResume_=0,pendingResume_=0,notBefore_=0,candidateSince_=0,returnSince_=0;
    Vfg120Cadence cadence_;
};

} // namespace llcv::video

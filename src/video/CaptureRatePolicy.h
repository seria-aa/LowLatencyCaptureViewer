#pragma once

#include "video/AutoFpsCapturePolicy.h"
#include "video/InterpolationMethodPolicy.h"
#include "video/Vfg120Cadence.h"

namespace llcv::video {

constexpr bool DetectableFormat(VideoPixelFormat format) {
    return format!=VideoPixelFormat::Mjpeg;
}

constexpr bool SupportsContentDetection(int width, int height, VideoPixelFormat format) {
    return SupportsVfg120Size(width,height) && DetectableFormat(format);
}

// A session may probe HDMI at 120 Hz without ever interpolating a 120 Hz input.
// Never write a probe or a driver fallback back into the user's preference.
struct CaptureRateSession {
    bool rife=false, vsr=false;
    int hdmiRate=0, vsrFallback=0;
};

struct CaptureRatePlan {
    int fps=0;
    CaptureRateRange range{};
    bool exact=false, unlisted=false, allowVsrFallback=false;
    enum class Detection { Off, Ordinary, Vsr, Rife };
    Detection detection=Detection::Off;
    bool probeHdmi=false;

    int ContentRate(VideoPixelFormat format, int connectedFps) const {
        if (detection==Detection::Off) return 0;
        if (detection==Detection::Vsr)
            return DetectableFormat(format) && Near60(connectedFps) ? 60 : 0;
        const int rate=VfgAutoCaptureRate(connectedFps);
        // Some boards offer only 24–30 Hz in P010. Keep ordinary 2x playback.
        if (!rate && format==VideoPixelFormat::P010 && interpolation::RifeCaptureRateSupported(connectedFps)) return 0;
        return DetectableFormat(format) && rate ? rate : -1;
    }
};

inline CaptureRatePlan PlanCaptureRate(const settings::AppSettings& config,
    int width, int height, int presetFps, CaptureRateSession session) {
    CaptureRatePlan plan;
    const bool supported=SupportsContentDetection(width,height,config.pixelFormat);
    const bool hdr=config.pixelFormat==VideoPixelFormat::P010;
    if (session.rife) {
        const int choice=interpolation::RifeCaptureChoice(config,config.rifeCaptureFrameRate);
        const int rate=hdr && choice==settings::kAutoContentRate ? 0 :
            interpolation::RifeCaptureRate(choice,0,false);
        plan.range={interpolation::kRifeMinCaptureRate,interpolation::kRifeMaxCaptureRate};
        plan.fps=rate ? rate : plan.range.maximum;
        plan.exact=rate>0;
        plan.unlisted=settings::ForcedCaptureRate(choice)!=0;
        if (choice==interpolation::kRifeAutoContentRate) {
            plan.detection=CaptureRatePlan::Detection::Rife;
            plan.probeHdmi=supported && !session.vsr;
        }
        if (plan.probeHdmi && session.hdmiRate==120) {
            plan.fps=session.hdmiRate;
            plan.exact=true;
            plan.range={plan.fps,plan.fps};
        }
    } else if (session.vsr) {
        plan.range.maximum=settings::kVsrMaxCaptureRate;
        const bool fallback=settings::VsrCaptureRateSupported(session.vsrFallback);
        const int choice=fallback ? session.vsrFallback : config.vsrCaptureFrameRate;
        plan.fps=settings::VsrCaptureRateForPreference(choice);
        if (!plan.fps) plan.fps=settings::VsrCaptureRateSupported(config.videoFrameRate)
            ? config.videoFrameRate : plan.range.maximum;
        plan.exact=settings::VsrCaptureRatePreferenceExact(choice);
        plan.unlisted=settings::ForcedCaptureRate(choice)!=0;
        plan.allowVsrFallback=plan.exact && !plan.unlisted && !fallback;
        if (supported && choice==settings::kVsrAutoContentRate)
            plan.detection=CaptureRatePlan::Detection::Vsr;
    } else if (hdr && config.detectGameFrameRate && !config.capture40Fps) {
        plan.range.maximum=plan.fps=settings::kVsrMaxCaptureRate;
        if (supported) {
            plan.detection=CaptureRatePlan::Detection::Ordinary;
            plan.probeHdmi=true;
            if (session.hdmiRate==120) {
                plan.range={120,120};
                plan.fps=120;
                plan.exact=true;
            }
        }
    } else {
        plan.fps=config.capture40Fps ? 40 : session.hdmiRate ? session.hdmiRate :
            config.videoFrameRate>0 ? config.videoFrameRate : presetFps;
        plan.exact=config.capture40Fps || config.videoFrameRate>0;
        plan.unlisted=config.capture40Fps || (config.allowUnlistedFps && plan.exact && plan.fps==30);
        plan.probeHdmi=supported && !config.capture40Fps && config.detectGameFrameRate &&
            VfgAutoCaptureRate(config.videoFrameRate)!=0;
        if (plan.probeHdmi) plan.detection=CaptureRatePlan::Detection::Ordinary;
    }
    return plan;
}

} // namespace llcv::video

#pragma once

#include "video/PresentationPolicy.h"
#include "video/Vfg120Cadence.h"

namespace llcv::video {

// Exact original-only comparison. Never infer a duplicate from the detected
// cadence: a game can start producing unique images on any capture.
class OriginalRepeats {
    Vfg120FrameMatch frames_;
    uint64_t sequence_ = 0;
    int64_t lastPresent_ = 0;
public:
    void Reset() { frames_.Reset(); sequence_=0; lastPresent_=0; }
    void Presented(int64_t arrival) { lastPresent_=arrival; }

    bool Observe(const uint8_t* data, size_t size, size_t pitch, size_t width, size_t height,
                 settings::VideoPixelFormat format, uint64_t sequence, int64_t arrival,
                 FrameReferenceCopy& copy) {
        using Format=settings::VideoPixelFormat;
        using Layout=Vfg120FrameMatch::Layout;
        // Compare YUV byte-for-byte, without the cadence detector's noise tolerance.
        Layout layout=Layout::Rgb;
        switch (format) {
        case Format::P010: width*=2; height+=height/2; break;
        case Format::Nv12: height+=height/2; break;
        case Format::Yuy2: case Format::Uyvy: width*=2; break;
        case Format::Rgb24: width*=3; break;
        case Format::Rgb32: width*=4; layout=Layout::Bgrx; break;
        default: Reset(); return false;
        }
        bool same=false;
        if (!frames_.Observe(data,size,pitch,width,height,same,layout,&copy)) {
            Reset();
            return false;
        }
        // Refresh periodically even during long freezes (occlusion/device checks).
        const bool skip=same && sequence==sequence_+1 && lastPresent_>0 &&
                        arrival>lastPresent_ && arrival-lastPresent_<250'000;
        sequence_=sequence;
        if (!skip) lastPresent_=0;
        return skip;
    }
};

// Per-renderer state. The negotiated capture rate belongs to the capture
// session and survives both a display transition and a GPU reset.
struct InterpolationPresenter {
    presentation::VfgSecondSlotRecovery recovery;
    presentation::VfgAuto60OriginalBudget budget;
    Vfg120ImmediatePacing immediate;
    Vfg120Cadence::Plan plan{};
    bool eligible = false;
    bool admissionFallback = false;
    uint64_t intent = 0, outputGeneration = 0;

    void ResetOutput() {
        recovery = {};
        immediate.Reset();
        admissionFallback = false;
        budget = {};
    }
    void ResetDevice() {
        ResetOutput();
        cadence_.Reset();
        frames_.Reset();
        plan = {};
        eligible = false;
    }
    bool Native60(uint64_t revision) const {
        return eligible && plan.SourceFps() == 60 &&
            plan.slot == Vfg120Cadence::Slot::Native && intent == revision;
    }
    void OriginalPresented(bool trackBudget, int64_t slackUs) {
        admissionFallback = false;
        if (trackBudget) budget.OriginalPresented(slackUs);
        recovery.OriginalPresented();
    }
    bool Observe(bool active, bool observe, uint64_t revision, uint64_t generation,
                 const uint8_t* data, size_t size, size_t pitch, int width, int height,
                 settings::VideoPixelFormat format, int captureFps, int64_t arrival,
                 uint64_t sequence, bool& same, FrameReferenceCopy* pending = nullptr) {
        if (!observe && !eligible) return false;
        if (active != eligible || intent != revision || outputGeneration != generation) {
            cadence_.Reset();
            frames_.Reset();
            immediate.Reset();
        }
        intent = revision;
        outputGeneration = generation;
        eligible = active;
        plan = {};
        if (!observe) return false;

        using Format = settings::VideoPixelFormat;
        using Layout = Vfg120FrameMatch::Layout;
        size_t rows = height, rowBytes = width;
        auto layout = Layout::Rgb;
        switch (format) {
        case Format::P010: rowBytes *= 2; rows += rows / 2; layout = Layout::P010; break;
        case Format::Nv12: rows += rows / 2; layout = Layout::Nv12; break;
        case Format::Yuy2: rowBytes *= 2; layout = Layout::Yuy2; break;
        case Format::Uyvy: rowBytes *= 2; layout = Layout::Uyvy; break;
        case Format::Rgb24: rowBytes *= 3; break;
        case Format::Rgb32: rowBytes *= 4; layout = Layout::Bgrx; break;
        default: eligible = false; return false;
        }
        if (!frames_.Observe(data, size, pitch, rowBytes, rows, same, layout, pending)) {
            cadence_.Reset();
            frames_.Reset();
            return false;
        }
        plan = cadence_.Observe(same, arrival, sequence, captureFps);
        return true;
    }
private:
    Vfg120FrameMatch frames_;
    Vfg120Cadence cadence_;
};

} // namespace llcv::video

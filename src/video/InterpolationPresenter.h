#pragma once

#include "video/PresentationPolicy.h"
#include "video/Vfg120Cadence.h"

namespace llcv::video {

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

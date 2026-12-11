#pragma once

#include <algorithm>
#include <cstdint>

namespace llcv::video {
constexpr bool Near120(int hz) { return hz == 119 || hz == 120; }
constexpr bool Near60(int hz) { return hz == 59 || hz == 60; }
constexpr int VfgAutoCaptureRate(int fps) { return Near120(fps) ? 120 : Near60(fps) ? 60 : 0; }

inline constexpr int64_t kOriginalReserveUs = 1'000;
constexpr int64_t HalfFrameUs(int fps) { return fps > 0 ? 500'000 / fps : 0; }

// Every automatic midpoint owns the first capture slot, including 30->60:
// its second 120 Hz slot holds the previous image rather than accepting a late one.
constexpr int64_t kVfgCaptureSlotUs=1'000'000/120;
constexpr int64_t VfgAutoMidpointSlotUs(int captureFps, int sourceFps) {
    const int rate=VfgAutoCaptureRate(captureFps);
    return rate && (sourceFps==30 || sourceFps==60) ? 1'000'000/(std::max)(rate,2*sourceFps) : 0;
}
enum class Vfg120Admission { Midpoint, Expired, Cancelled };
constexpr Vfg120Admission AdmitVfg120Midpoint(int64_t arrival,int64_t now,bool sameIntent,
                                             int64_t slotUs=kVfgCaptureSlotUs) {
    if(!sameIntent)return Vfg120Admission::Cancelled;
    return arrival>0 && now>=arrival && now-arrival<slotUs
        ? Vfg120Admission::Midpoint : Vfg120Admission::Expired;
}

constexpr int64_t AutoOriginalTargetUs(int64_t arrival, int64_t afterPresent, int64_t slotUs) {
    return (std::min)(afterPresent + slotUs, arrival + 2 * slotUs - kOriginalReserveUs);
}
} // namespace llcv::video

namespace llcv::rife_test {
constexpr int64_t CompletionDeadlineUs(int64_t arrival, int64_t submitted, int fps, bool quality) {
    return quality ? submitted + 200'000 : arrival + video::HalfFrameUs(fps);
}

constexpr int64_t VfgAutoDeadlineUs(int64_t arrival, int64_t slotUs) {
    return arrival + (slotUs > 0 ? slotUs : video::kVfgCaptureSlotUs) - video::kOriginalReserveUs;
}
// Only result completion may use the full slot. Admission and original pacing keep their reserve.
constexpr int64_t VfgResultDeadlineUs(int64_t arrival,int64_t slotUs,bool fullVfgWait) {
    return fullVfgWait && slotUs==video::HalfFrameUs(60) ? arrival+slotUs : VfgAutoDeadlineUs(arrival,slotUs);
}
constexpr int64_t RifeAutoDeadlineUs(int64_t arrival,int sourceFps,int64_t slotUs) {
    // Native 60 fps has a separate pre-Present deadline and a bounded original.
    // Repeated 30 fps input still reserves time before the next capture.
    return arrival+slotUs-(sourceFps==60 ? 0 : video::kOriginalReserveUs);
}

// Comparison policy: keep normal spacing when it fits, but leave time to
// submit the original before the next predicted capture. This is a CPU wait
// target, not a guarantee about when the monitor scans the frame out.
constexpr int64_t CaptureBoundedOriginalSlot(int64_t arrival,int64_t afterPresent,int fps) {
    if(fps<=0||arrival<=0||afterPresent<arrival)return afterPresent;
    const int64_t half=video::HalfFrameUs(fps);
    const int64_t normal=afterPresent+half;
    const int64_t capped=arrival+2*half-half/8;
    return capped<afterPresent?afterPresent:capped<normal?capped:normal;
}
} // namespace llcv::rife_test

namespace llcv::presentation {
// Native 60->120 VSync must leave room for the next refresh and the
// original's draw/submission, rather than spending both on the midpoint.
constexpr std::int64_t VfgOriginalPriorityMidpointUs(std::int64_t halfCaptureUs,
                                                     unsigned refreshHz,
                                                     std::int64_t originalRenderReserveUs) {
    if (halfCaptureUs <= 0 || refreshHz <= 1) return 0;
    const auto refreshUs = (1'000'000LL + refreshHz - 1) / refreshHz;
    const auto remaining = 2 * halfCaptureUs - refreshUs - originalRenderReserveUs;
    return remaining <= 0 ? 0 : remaining < halfCaptureUs ? remaining : halfCaptureUs;
}
} // namespace llcv::presentation

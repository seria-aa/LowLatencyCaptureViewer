#pragma once

#include "diagnostics/ContentFrameRateMonitor.h"
#include "video/DirectShowVideoFormat.h"
#include "video/HdmiAutoCaptureProbe.h"

#include <atomic>
#include <mutex>

namespace llcv::capture {

struct ContentRateTelemetry {
    bool (*enabled)() = nullptr;
    const std::atomic<uint32_t>* session = nullptr;
    std::atomic<uint64_t>* sample = nullptr;
};

// Separate from the renderer's one-slot mailbox: even if VSync renders only
// every other capture, the probe still sees the true 120 Hz cadence. Capture
// callbacks never perform the requested reconnect or write diagnostics.
class HdmiAutoInputObserver {
public:
    explicit HdmiAutoInputObserver(video::VideoSampleFormat format, int rejectedRate = 0,
                          ContentRateTelemetry telemetry = {}, bool afterSignalLoss = false)
        : format_(format), telemetry_(telemetry), probe_(format.fps,rejectedRate,afterSignalLoss) {
        if (video::Near120(format_.fps)) samples_.ReserveSamples(format_.stride);
    }

    // Allow only an explicitly announced 60/120 Hz change with the same
    // usable SDR layout. Individual samples remain safe to play/record while
    // the capture owner waits to reopen at the new rate.
    int AcceptMediaType(const AM_MEDIA_TYPE* type) {
        using Format=video::VideoPixelFormat;
        if (format_.format==Format::P010 || video::IsCompressedVideoFormat(format_.format) ||
            !video::VfgAutoCaptureRate(format_.fps)) return 0;
        const int rate=video::IsRequestedFrameRate(type,60) ? 60 :
            video::IsRequestedFrameRate(type,120) ? 120 : 0;
        if (!rate) return 0;
        auto expected=format_;
        expected.fps=rate;
        if (!video::MatchesVideoSampleFormat(type,expected)) return 0;

        const std::lock_guard lock(inputMutex_);
        if (probe_.AnnounceRate(rate)) {
            samples_.Reset();
            detectedRate_.store(0,std::memory_order_relaxed);
            pending_.store(0,std::memory_order_release);
            if (telemetry_.sample) telemetry_.sample->store(0,std::memory_order_relaxed);
            rateChanged_.store(probe_.ConnectedRateChanged(),std::memory_order_release);
        }
        return rate;
    }

    void Observe(IMediaSample& sample, size_t bytes, int64_t arrival) {
        const std::lock_guard lock(inputMutex_);
        const int connected=video::VfgAutoCaptureRate(format_.fps);
        if (!connected) return;
        if (previousArrival_ && arrival-previousArrival_>=video::HdmiAutoCaptureProbe::kSignalGapUs)
            signalResume_=arrival;
        previousArrival_=arrival;
        ++sequence_;
        probe_.OnFrame(arrival,signalResume_);
        const bool wantsPicture=probe_.WantsPicture(arrival);
        const bool overlay=telemetry_.sample && telemetry_.session && telemetry_.enabled && telemetry_.enabled();
        if (wantsPicture || overlay) {
            const auto session=overlay ? telemetry_.session->load(std::memory_order_acquire) : 0;
            BYTE* data=nullptr;
            int rate=diagnostics::ContentFrameRateMonitor::kUnavailable;
            if (SUCCEEDED(sample.GetPointer(&data)) && data) {
                // Count complete repeat groups (30 fps can repeat four times
                // at 120 Hz) so the displayed number does not depend on phase.
                rate=samples_.Observe(data,bytes,format_.stride,format_.width,format_.height,
                                      format_.format,arrival,sequence_,4);
                if (wantsPicture)
                    probe_.OnPicture(arrival,sequence_,samples_.LastSame(),samples_.LastComparable());
            } else {
                samples_.Reset();
                if (wantsPicture) probe_.OnPicture(arrival,sequence_,false,false);
            }
            if (overlay)
                telemetry_.sample->store(diagnostics::PackContentRateSample(session,GetTickCount(),rate),
                                         std::memory_order_relaxed);
        }
        if (const int fps=probe_.DetectedRate(); fps!=detectedRate_.load(std::memory_order_relaxed))
            detectedRate_.store(fps,std::memory_order_relaxed);
        const int requested=probe_.RequestedRate();
        if (requested || pending_.load(std::memory_order_relaxed))
            pending_.store(requested ? (uint64_t(arrival)<<8) | unsigned(requested) : 0,
                           std::memory_order_release);
    }

    // A busy recorder must not consume the request. Only act on it while
    // fresh frames are still arriving; a new gap may invalidate the decision.
    int RequestedRate(int64_t now) const {
        const auto pending=pending_.load(std::memory_order_acquire);
        return pending && now-static_cast<int64_t>(pending>>8)<diagnostics::ContentFrameRateMonitor::kMaxGapUs
            ? int(pending&255) : 0;
    }
    bool ConnectedRateChanged() const {
        return rateChanged_.load(std::memory_order_acquire);
    }
    int DetectedRate() const { return detectedRate_.load(std::memory_order_relaxed); }

private:
    const video::VideoSampleFormat format_;
    const ContentRateTelemetry telemetry_;
    std::mutex inputMutex_;
    video::HdmiAutoCaptureProbe probe_;
    diagnostics::ContentFrameRateMonitor samples_;
    uint64_t sequence_=0;
    int64_t previousArrival_=0,signalResume_=0;
    std::atomic<bool> rateChanged_{false};
    std::atomic<int> detectedRate_{0};
    std::atomic<uint64_t> pending_{0};
};

} // namespace llcv::capture

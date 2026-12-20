#pragma once

#include "capture/SampleGrabberCompat.h"
#include "diagnostics/LogSink.h"
#include "video/DirectShowVideoFormat.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>

#ifdef LLCV_VFG_PACING_DIAGNOSTIC
namespace llcv::diagnostics { class HdmiTransitionTrace; }
#endif

namespace llcv::capture {

class HdmiAutoInputObserver;

struct VideoSampleTelemetry {
    const std::atomic<uint64_t>* trackingStartMilliseconds = nullptr;
    std::atomic<uint64_t>* capturedFrames = nullptr;
    std::atomic<uint64_t>* replacedFrames = nullptr;
};

// A single-slot mailbox between the DirectShow callback and render thread.
// A newly captured frame replaces an unconsumed older frame, preventing
// application-side video latency from accumulating.
class LatestVideoSample {
public:
    LatestVideoSample(
        size_t expectedBytes, HANDLE readyEvent,
        VideoSampleTelemetry telemetry = {});
    ~LatestVideoSample();

    LatestVideoSample(const LatestVideoSample&) = delete;
    LatestVideoSample& operator=(const LatestVideoSample&) = delete;

    void Push(IMediaSample* sample);
    // Only queried on missing input. A queued sample means the consumer,
    // not the source, may be behind. Startup has its own deadline.
    int64_t MissingForUs(int64_t nowUs);
    IMediaSample* TakeLatest(int64_t& arrivalMicroseconds, uint64_t* sequence = nullptr);
    // Only after slow output reconfiguration: refresh without waiting/queueing.
    void RefreshAfterOutputReset(IMediaSample*& current, int64_t& arrivalMicroseconds,
                                uint64_t* sequence = nullptr);
    uint64_t RejectedSamples() const { return rejectedSamples_.load(std::memory_order_relaxed); }
    void RejectFormat(HRESULT failure);
    HRESULT FormatFailure() const { return formatFailure_.load(std::memory_order_acquire); }
    void SetHdmiAutoObserver(HdmiAutoInputObserver* observer) { hdmiAutoObserver_=observer; } // Before graph start.
    int AcceptHdmiMediaType(const AM_MEDIA_TYPE* type); // 0 if rejected, else the validated rate.

private:
    bool TrackingActive() const;

    std::mutex mutex_;
    IMediaSample* latest_ = nullptr;
    size_t expectedBytes_ = 0;
    HANDLE readyEvent_ = nullptr;
    int64_t latestArrivalMicroseconds_ = 0;
    HdmiAutoInputObserver* hdmiAutoObserver_=nullptr;
    uint64_t latestSequence_ = 0;
    VideoSampleTelemetry telemetry_{};
    // Updated only on invalid input, not on the normal per-frame path.
    std::atomic<uint64_t> rejectedSamples_{0};
    std::atomic<HRESULT> formatFailure_{S_OK};
};

class VideoSampleGrabberCallback final : public ISampleGrabberCB {
public:
    explicit VideoSampleGrabberCallback(
        LatestVideoSample* sampleSlot, diagnostics::LogSink log = nullptr,
        video::VideoSampleFormat format = {});
#ifdef LLCV_VFG_PACING_DIAGNOSTIC
    void SetHdmiTransitionTrace(diagnostics::HdmiTransitionTrace* trace) { hdmiTrace_=trace; }
#endif

    STDMETHODIMP QueryInterface(REFIID id, void** object) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;
    STDMETHODIMP SampleCB(double sampleTime, IMediaSample* sample) override;
    STDMETHODIMP BufferCB(
        double sampleTime, BYTE* buffer, long bufferLength) override;

private:
    std::atomic<ULONG> references_{1};
    LatestVideoSample* sampleSlot_ = nullptr;
    const video::VideoSampleFormat format_;
#ifdef LLCV_RECORDING
    int announcedFps_ = 0; // Video callback thread only; valid until the next media type.
#endif
#ifdef LLCV_VFG_PACING_DIAGNOSTIC
    diagnostics::HdmiTransitionTrace* hdmiTrace_=nullptr;
#endif
};

}  // namespace llcv::capture

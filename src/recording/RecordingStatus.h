#pragma once
#include <Windows.h>
#include <cstdint>
#include <string>

namespace llcv::recording {
// Playback and source screenshots support packed UYVY/HDYC, but recording
// currently rejects UYVY/HDYC. Keep this separate from malformed
// media types so the UI can explain the supported alternative before startup.
inline constexpr HRESULT UnsupportedUyvyRecording =
    MAKE_HRESULT(SEVERITY_ERROR, FACILITY_ITF, 0x401);
inline constexpr HRESULT RgbRecordingTooSlow =
    MAKE_HRESULT(SEVERITY_ERROR, FACILITY_ITF, 0x403);
// Capture was started with video only after its audio could not be connected.
// A recording always carries the capture audio track.
inline constexpr HRESULT NoCaptureAudioRecording =
    MAKE_HRESULT(SEVERITY_ERROR, FACILITY_ITF, 0x404);
inline constexpr HRESULT UnsupportedAudioRecording =
    MAKE_HRESULT(SEVERITY_ERROR, FACILITY_ITF, 0x405);
inline constexpr HRESULT UnsupportedVideoRecording =
    MAKE_HRESULT(SEVERITY_ERROR, FACILITY_ITF, 0x406);
enum class Phase { Idle, Starting, Recording, Finalizing, Saved, Failed, Cancelled };
inline bool IsTerminal(Phase phase) noexcept {
    return phase==Phase::Saved || phase==Phase::Failed || phase==Phase::Cancelled;
}
enum class Failure {
    None, DiskFull, WriteFailed, EncoderOverload, EncoderFailed,
    InvalidInput, StorageUnavailable, FinalizeFailed
};

// Published by the recording worker. UI reads must never query a disk or wait
// for an encoder; an unknown value is distinct from a measured zero.
struct Snapshot {
    Phase phase=Phase::Idle;
    Failure failure=Failure::None;
    HRESULT result=S_OK, finalizeResult=S_OK;
    bool busy=false, playable=false,paused=false;
    uint64_t elapsedMs=0;
    // Worker-side low-space safety check; not a recording-time estimate.
    uint64_t freeBytes=0;
    bool freeBytesKnown=false;
    double rgbConversionMs=0,rgbBudgetMs=0;
    uint64_t rgbBufferBytes=0;
    std::wstring path;
};
}

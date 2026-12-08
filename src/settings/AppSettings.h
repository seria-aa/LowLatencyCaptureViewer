#pragma once

#include "video/VideoColor.h"
#include "video/HdrChroma.h"
#include "input/Shortcuts.h"

#include <cstdint>
#include <string>
#include <vector>

namespace llcv::settings {

enum class UpscalingMethod { NvidiaVsr = 0, CmaaNis = 1 };
inline constexpr int kVsrMaxCaptureRate = 60;
inline constexpr int kAutoContentRate = -2; // Saved value and combo item, distinct from CB_ERR.
inline constexpr int kVsrAutoContentRate = kAutoContentRate; // Detect inside fixed 60 Hz capture.
inline constexpr int kVsrAutoCaptureRate = -3; // Negotiate up to 60 Hz without detecting content.
inline constexpr int kForced30Fps = -30;
inline constexpr int kForced40Fps = -40;
constexpr int ForcedCaptureRate(int choice) noexcept {
    return choice==kForced30Fps ? 30 : choice==kForced40Fps ? 40 : 0;
}
constexpr bool VsrCaptureRateSupported(int rate) noexcept {
    return rate > 0 && rate <= kVsrMaxCaptureRate;
}
constexpr bool VsrCaptureRatePreferenceValid(int rate) noexcept {
    return rate==kVsrAutoContentRate || rate==kVsrAutoCaptureRate || ForcedCaptureRate(rate) || VsrCaptureRateSupported(rate);
}
constexpr bool VsrCaptureRatePreferenceExact(int rate) noexcept {
    return rate==kVsrAutoContentRate || ForcedCaptureRate(rate) || VsrCaptureRateSupported(rate);
}
constexpr int VsrCaptureRateForPreference(int rate) noexcept {
    if (rate==kVsrAutoContentRate || rate==kVsrAutoCaptureRate) return kVsrMaxCaptureRate;
    if (const int forced=ForcedCaptureRate(rate)) return forced;
    return VsrCaptureRateSupported(rate) ? rate : 0;
}

enum class AudioMode {
    WasapiShared,
    WasapiExclusive,
    Asio,
};

enum class DriftCorrectionMode {
    Off,
    Auto,
    Resample,
};

enum class VolumeHudPosition {
    TopLeft,
    TopRight,
    BottomLeft,
    BottomRight,
};

enum class VideoPreset {
    R1920x1080,
    R2560x1440,
    R3840x2160,
    R1280x720,
};

struct VideoPresetInfo {
    VideoPreset preset;
    int width;
    int height;
    int framerate;
    const wchar_t* label;
};

enum class PresentationMode {
    AllowTearing = 0,
    VSync = 1,
    Compatibility = 2,
    ExclusiveFullscreen = 3,
};

enum class ScalingMode {
    Smooth,
    Sharp,
};

enum class FullscreenCursorMode {
    AutoHide,
    AlwaysVisible,
};

enum class FullscreenVideoPosition {
    Center, TopLeft, Top, TopRight, Left, Right, BottomLeft, Bottom, BottomRight,
};
inline constexpr int kFullscreenVideoPositionCount = 9;
constexpr FullscreenVideoPosition FullscreenPositionFromIndex(int index) {
    return index >= 0 && index < kFullscreenVideoPositionCount
        ? static_cast<FullscreenVideoPosition>(index) : FullscreenVideoPosition::Center;
}

enum class VideoPixelFormat {
    Auto,
    Nv12,
    Yuy2,
    Mjpeg,
    P010,
    Uyvy,
    // Native DirectShow SDR BGRX and BGR inputs; these are manual choices.
    Rgb32,
    Rgb24,
};

enum class UiLanguage {
    Auto,
    Korean,
    English,
};

// A preflight verdict belongs to one stable Core Audio endpoint ID. Both
// passes and failures are retained so settings need not retest every launch.
struct ExclusiveEndpointCacheEntry {
    std::wstring endpointId;
    bool supported = false;
    int recommendedBufferMs = 0;
    bool inconclusive = false; // A completed attempt awaiting explicit retry.
};

enum class InterpolationMethod { NvidiaVfg = 1, RifeVulkan = 2 };
inline constexpr int kDefaultRifeHudMode = 2; // luma and chroma

struct AppSettings {
    shortcuts::Bindings shortcuts = shortcuts::Defaults;
    UiLanguage uiLanguage = UiLanguage::Auto;
    bool settingsLightTheme = false; // App chrome; persisted key retained for compatibility.
    AudioMode audioMode = AudioMode::WasapiShared;
    bool consoleSurround51 = false;
#ifdef LLCV_DOLBY_CAPTURE
    bool dolbyCapture = false;
#endif
    int wasapiBufferMs = 20;
    uint32_t wasapiSharedPeriodFrames = 0;
    DriftCorrectionMode driftCorrection = DriftCorrectionMode::Auto;
    int pcmQueueTargetMs = 25;
    int volumePercent = 100;
    int leftVolumePercent = 100;
    int rightVolumePercent = 100;
    bool allowVolumeBoost = false;
    VolumeHudPosition volumeHudPosition = VolumeHudPosition::TopLeft;
    bool muteWhenBackground = false;
    PresentationMode presentationMode = PresentationMode::AllowTearing;
    ScalingMode scalingMode = ScalingMode::Smooth;
    FullscreenCursorMode fullscreenCursorMode =
        FullscreenCursorMode::AutoHide;
    VideoPreset videoPreset = VideoPreset::R1920x1080; // Display size, independent of VSR.
    VideoPreset capturePreset = VideoPreset::R1920x1080;
    // New profiles follow capture; retain a fixed selection for manual switching.
    bool displayMatchesCapture = true;
    FullscreenVideoPosition fullscreenVideoPosition = FullscreenVideoPosition::Center;
    VideoPixelFormat pixelFormat = VideoPixelFormat::Auto;
    int videoFrameRate = 0;
    bool detectGameFrameRate = false; // 60/120 Hz capture with VFG content-rate detection
    int rifeCaptureFrameRate = -1; // -1: inherit the original capture rate, 0: Auto
    // Explicit driver request; leave the normal frame-rate preference intact.
    bool capture40Fps = false;
    bool allowUnlistedFps = false;
    std::wstring captureDeviceId;
    // Empty means: use an audio pin on the video filter when available, then
    // try a clearly matching DirectShow audio-capture filter.
    std::wstring captureAudioDeviceId;
    std::wstring audioOutputDeviceId;
    // A successful low-latency Exclusive preflight is tied to the resolved
    // endpoint, even when the user follows the Windows default.
    std::wstring exclusiveVerifiedEndpointId;
    int exclusiveVerifiedBufferMs = 0;
    std::vector<ExclusiveEndpointCacheEntry> exclusiveEndpointCache;
    std::wstring asioDriverName;
    bool saveLog = false;
    bool screenshotClipboard = false;
    bool vsrEnabled = false;
    int vsrCaptureFrameRate = 0; // Fixed rate, a VSR automatic mode, or 0 for the legacy default.
    bool vfgEnabled = false;
    bool vfgPlaybackEnabled = false;
    bool vfgLowQuality = false;
    bool vfgWaitForFrame = false;
    InterpolationMethod interpolationMethod = InterpolationMethod::RifeVulkan;
    int rifeHudMode = kDefaultRifeHudMode; // 0: off, 1: luma, 2: luma and chroma
    bool cmaaNisEnabled = false;
    UpscalingMethod preferredUpscaler = UpscalingMethod::CmaaNis;
    int nisSharpnessPercent = 15; // 0..100; default 0.15. Display processing only.
    bool cmaaPreserve = false; // Retain the existing HIGH default for old profiles.
    bool showDiagnosticConsole = false;
    bool showFpsBadge = false;
    bool skipStartupSettings = false;
    bool checkForUpdates = true;
    bool preventSleep = true;
    bool audioOnly = false;
    // Client pixels, independent from video sizing preferences.
    int audioOnlyWidth = 380;
    int audioOnlyHeight = 230;
    bool forceHdr10 = false;
    hdr::ChromaLocation hdrChromaLocation = hdr::ChromaLocation::Auto;
    video_color::MatrixOverride mjpegMatrixOverride = video_color::MatrixOverride::Auto;
    video_color::RangeOverride sdrRangeOverride = video_color::RangeOverride::Auto;
    // Older MJPEG profiles stored matrix and range together. Preserve their
    // correction without changing raw SDR until the common range is edited.
    video_color::RangeOverride legacyMjpegRangeOverride = video_color::RangeOverride::Auto;
    bool pixelPerfect = true;
    bool relativeWindowSize = false;
    int relativeWindowScalePpm = 0;
    bool borderlessWindow = false;
    bool roundedCorners = true;
    bool windowSnap = true;
    bool hasWindowPosition = false;
    int windowX = 0;
    int windowY = 0;
    std::wstring monitorDevice;
    // Explicit startup display; empty preserves the last-window-position policy.
    std::wstring preferredDisplayMonitor;
    std::wstring playbackGpuId; // Empty uses automatic GPU selection.
};

// Enabled legacy preferences take priority; OFF remembers the last selection.
inline UpscalingMethod SelectedUpscaler(const AppSettings& settings) {
    return settings.cmaaNisEnabled ? UpscalingMethod::CmaaNis
        : settings.vsrEnabled ? UpscalingMethod::NvidiaVsr : settings.preferredUpscaler;
}

inline VideoPreset EffectiveDisplayPreset(const AppSettings& settings) {
    return settings.displayMatchesCapture ? settings.capturePreset : settings.videoPreset;
}

inline video_color::RangeOverride EffectiveSdrRange(const AppSettings& settings, bool mjpeg) {
    return settings.sdrRangeOverride != video_color::RangeOverride::Auto || !mjpeg
        ? settings.sdrRangeOverride : settings.legacyMjpegRangeOverride;
}

}  // namespace llcv::settings

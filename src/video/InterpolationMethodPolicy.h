#pragma once

#include "settings/AppSettings.h"

namespace llcv::interpolation {
enum class Provider { Unavailable, NvidiaVfg, RifeVulkan };

constexpr Provider ChooseProvider(settings::InterpolationMethod method, bool vfgGpuSupported,
                                  bool rifeBundled) noexcept {
    switch (method) {
    case settings::InterpolationMethod::NvidiaVfg:
        // Keep an explicit VFG choice even if it still needs its download.
        return vfgGpuSupported ? Provider::NvidiaVfg : Provider::Unavailable;
    case settings::InterpolationMethod::RifeVulkan:
        return rifeBundled ? Provider::RifeVulkan : Provider::Unavailable;
    }
    return Provider::Unavailable;
}

constexpr bool UseRifeCaptureOverride(Provider provider, bool optedIn, bool audioOnly,
                                      settings::VideoPixelFormat format) noexcept {
    // F7 skips generation but does not reconnect the capture device.
    return optedIn && !audioOnly && provider==Provider::RifeVulkan && format!=settings::VideoPixelFormat::P010;
}

inline constexpr int kRifeMinCaptureRate = 24;
inline constexpr int kRifeMaxCaptureRate = 60;
inline constexpr int kRifeAutoContentRate = settings::kAutoContentRate;
constexpr bool RifeCaptureRateSupported(int fps) noexcept {
    return fps >= kRifeMinCaptureRate && fps <= kRifeMaxCaptureRate;
}

constexpr bool RifeCaptureRatePreferenceValid(int rate) noexcept {
    return rate == 0 || rate == kRifeAutoContentRate || settings::ForcedCaptureRate(rate) || RifeCaptureRateSupported(rate);
}

constexpr int RifeCaptureRate(int overrideRate, int originalRate, bool capture40) noexcept {
    if (overrideRate == kRifeAutoContentRate) return kRifeMaxCaptureRate;
    if (const int forced=settings::ForcedCaptureRate(overrideRate)) return forced;
    if (overrideRate == 0 || RifeCaptureRateSupported(overrideRate)) return overrideRate;
    if (capture40) return 40;
    return RifeCaptureRateSupported(originalRate) ? originalRate : 0;
}

inline int RifeCaptureChoice(const settings::AppSettings& config, int preference) noexcept {
    if (RifeCaptureRatePreferenceValid(preference)) return preference;
    if (config.capture40Fps) return settings::kForced40Fps;
    if (config.allowUnlistedFps && config.videoFrameRate==30) return settings::kForced30Fps;
    return RifeCaptureRateSupported(config.videoFrameRate) ? config.videoFrameRate : 0;
}

inline int RifeCaptureRate(const settings::AppSettings& settings) noexcept {
    return RifeCaptureRate(RifeCaptureChoice(settings,settings.rifeCaptureFrameRate),0,false);
}
}

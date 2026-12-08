#pragma once

#include "video/InterpolationMethodPolicy.h"
#include <algorithm>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace llcv::settings_ui {

enum class RateProfile { Ordinary, Vsr, Rife };

inline int OrdinaryCaptureRateChoice(const settings::AppSettings& config) {
    if (config.capture40Fps) return settings::kForced40Fps;
    if (config.allowUnlistedFps && config.videoFrameRate == 30) return settings::kForced30Fps;
    return config.detectGameFrameRate ? settings::kAutoContentRate : config.videoFrameRate;
}

// A temporary substitute must not overwrite a saved choice. Confirming the
// substitute in the picker, even without changing rows, supplies a draft.
inline int ApplyVsrChoice(settings::AppSettings& config, int shown, std::optional<int> draft) {
    if (!settings::VsrCaptureRatePreferenceValid(shown)) return 0;
    auto& saved = config.vsrCaptureFrameRate;
    if (draft) saved = *draft;
    if (!settings::VsrCaptureRatePreferenceValid(saved) || shown == settings::ForcedCaptureRate(saved))
        saved = shown;
    return shown == saved ? 0 : settings::VsrCaptureRateForPreference(shown);
}

inline void ApplyOrdinaryChoice(settings::AppSettings& config, int choice, int detectionRate) {
    const int forced = settings::ForcedCaptureRate(choice);
    config.capture40Fps = forced == 40;
    config.allowUnlistedFps = forced == 30;
    if (choice == settings::kAutoContentRate) {
        if (detectionRate) {
            config.videoFrameRate = detectionRate;
            config.detectGameFrameRate = true;
        }
        return;
    }
    config.videoFrameRate = forced ? forced : choice;
    config.detectGameFrameRate = false;
}

struct CaptureRateChoices {
    std::vector<int> listed;
    int selected;
    bool canDetect;
    bool hasMode;

    bool Contains(int fps) const {
        return std::find(listed.begin(), listed.end(), fps) != listed.end();
    }
    bool OfferForced(int choice) const {
        return (hasMode || choice == selected) && !Contains(settings::ForcedCaptureRate(choice));
    }
};

// Only VSR substitutes a temporary listed rate. Other profiles retain the
// unavailable selection so a device refresh cannot silently change it.
inline CaptureRateChoices MakeRateChoices(RateProfile profile, int desired,
                                         std::span<const int> detected, bool allowDetection) {
    CaptureRateChoices result{{}, desired, allowDetection, !detected.empty()};
    for (const int fps : detected) {
        if (fps <= 0) continue;
        if (profile == RateProfile::Vsr && !settings::VsrCaptureRateSupported(fps)) continue;
        if (profile == RateProfile::Rife && !interpolation::RifeCaptureRateSupported(fps)) continue;
        result.listed.push_back(fps);
    }
    auto& rates = result.listed;
    std::sort(rates.begin(), rates.end(), std::greater<int>());
    rates.erase(std::unique(rates.begin(), rates.end()), rates.end());
    if (profile != RateProfile::Ordinary) result.canDetect = allowDetection && result.Contains(60);
    if (const int forced = settings::ForcedCaptureRate(desired)) {
        if (result.Contains(forced)) result.selected = forced;
    } else if (profile == RateProfile::Vsr &&
               !(desired == settings::kAutoContentRate && result.canDetect) &&
               !(desired == settings::kVsrAutoCaptureRate && !rates.empty()) &&
               !result.Contains(desired)) {
        result.selected = rates.empty() ? 0 : rates.front();
    }
    return result;
}

} // namespace llcv::settings_ui

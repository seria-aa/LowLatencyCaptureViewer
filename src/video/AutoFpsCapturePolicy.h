#pragma once

#include "video/DirectShowVideoFormat.h"

namespace llcv::video {

// Only use this at video format negotiation/connection. A graph-wide start
// error could instead belong to audio, another process or a lost device.
enum class AutoFpsFailureStage { Negotiation, SubmitVideoFormat, ValidateVideoLayout };

constexpr bool CanRetryAutoFpsMode(bool autoFps, int preferredFps, HRESULT failure,
    AutoFpsFailureStage stage = AutoFpsFailureStage::Negotiation) {
    if (!autoFps || preferredFps != 120) return false;
    return failure == kRequestedFrameRateMismatch ||
           failure == VFW_E_TYPE_NOT_ACCEPTED ||
           failure == VFW_E_NO_ACCEPTABLE_TYPES ||
           failure == VFW_E_INVALIDMEDIATYPE ||
           failure == HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED) ||
           (stage == AutoFpsFailureStage::ValidateVideoLayout &&
            failure == HRESULT_FROM_WIN32(ERROR_INVALID_DATA)) ||
           (stage == AutoFpsFailureStage::SubmitVideoFormat &&
            (failure == E_FAIL || failure == E_INVALIDARG));
}

// A 120 Hz input cannot be paced against a non-120 Hz VSync clock. A known
// display rate of at least 59 Hz can still show 30->60 from 60 Hz capture.
constexpr bool Prefer60HzVSyncCapture(unsigned refreshHz) {
    return refreshHz >= 59 && refreshHz != 119 && refreshHz != 120;
}

constexpr settings::VideoPixelFormat AutoFpsRetryFormat(
    settings::VideoPixelFormat requested, settings::VideoPixelFormat accepted) {
    // A format accepted during the 120 fps attempt is preferred over a
    // different format that the ordinary Auto priority might otherwise pick.
    return requested == settings::VideoPixelFormat::Auto ? accepted : requested;
}

} // namespace llcv::video

#pragma once

#include "settings/AppSettings.h"

namespace llcv::presentation_ui {

inline constexpr int ModeCount = 4;
enum class PresentTearing : unsigned char { Unknown, Off, On };
struct PlaybackOutput {
    bool exclusive = false;
    PresentTearing tearing = PresentTearing::Unknown;
};

const wchar_t* ImmediateLabel(bool english);
const wchar_t* VSyncLabel(bool english);
const wchar_t* CompatibilityLabel(bool english);
const wchar_t* ExclusiveFullscreenLabel(bool english);
const wchar_t* HelpText(bool english);
const wchar_t* PlaybackModeLabel(settings::PresentationMode configured, bool exclusiveActive, bool english);
const wchar_t* PresentTearingSuffix(PresentTearing state, bool english);
settings::PresentationMode ModeFromSelection(int selection);
int SelectionFromMode(settings::PresentationMode mode);

}  // namespace llcv::presentation_ui

#pragma once

#include <windows.h>

namespace llcv::rife_shutdown {
inline constexpr DWORD kFirstPromptMs=5000;
inline constexpr DWORD kWaitAgainMs=30000;
enum class Action { Join, ForceExit };

// Only an explicit force choice can bypass cleanup, and not if the worker
// finished while the dialog was open. A failed wait never authorizes exit.
template<class Wait, class Prompt>
constexpr Action WaitForCleanup(Wait wait, Prompt forceSelected) {
    DWORD delay=kFirstPromptMs;
    while (wait(delay)==WAIT_TIMEOUT) {
        if (forceSelected())
            return wait(0)==WAIT_TIMEOUT ? Action::ForceExit : Action::Join;
        delay=kWaitAgainMs;
    }
    return Action::Join;
}
}

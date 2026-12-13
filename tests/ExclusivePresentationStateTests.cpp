#include "video/ExclusivePresentationState.h"
#include "video/PresentationPolicy.h"
#include "video/PresentationReadiness.h"

#include <cstdio>
#include <cstdlib>
#include <cwchar>

namespace {
unsigned checks = 0;

void Check(bool value, const char* message) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        std::abort();
    }
}
}

int main() {
    using llcv::presentation::Mode;
    {
        using namespace llcv::presentation;
        for (auto mode : {Mode::AllowTearing, Mode::ExclusiveFullscreen, Mode::VSync, Mode::Compatibility}) {
            Check(PreferIndependentFlip(mode, true, true, false, false, false) == (mode == Mode::AllowTearing),
                  "only foreground low latency fullscreen requests topmost");
            Check(!PreferIndependentFlip(mode, false, true, false, false, false) &&
                  !PreferIndependentFlip(mode, true, false, false, false, false) &&
                  !PreferIndependentFlip(mode, true, true, true, false, false) &&
                  !PreferIndependentFlip(mode, true, true, false, true, false) &&
                  !PreferIndependentFlip(mode, true, true, false, false, true),
                  "windowed, inactive, minimized, blocked or interpolating viewers release topmost");
        }
        Check(VfgPresentationBlock(Mode::VSync,120,144,true,true)==VfgBlock::AutoDisplay &&
              VfgPresentationBlock(Mode::VSync,120,119,true,true)==VfgBlock::None &&
              VfgPresentationBlock(Mode::VSync,120,120,false,true)==VfgBlock::SyncUnavailable,
              "VSync auto FPS requires its own 120 Hz admission clock");
        for(auto mode:{Mode::AllowTearing,Mode::ExclusiveFullscreen,Mode::Compatibility})
            for(unsigned hz:{0u,60u,119u,120u,144u,240u})for(int input:{119,120})
                Check(VfgPresentationBlock(mode,input,hz,false,true)==
                    (mode==Mode::Compatibility?VfgBlock::Compatibility:VfgBlock::None),
                    "immediate auto FPS uses capture cadence, never VSync admission or legacy Blt");
        Check(VfgPresentationBlock(Mode::AllowTearing,60,0,false)==VfgBlock::None &&
              VfgPresentationBlock(Mode::ExclusiveFullscreen,60,0,false)==VfgBlock::None,
              "existing immediate and exclusive VFG paths need no waitable object");
        Check(VfgPresentationBlock(Mode::Compatibility,30,144,true)==VfgBlock::Compatibility,
              "legacy Blt output does not support VFG");
        Check(VfgPresentationBlock(Mode::VSync,60,120,false)==VfgBlock::SyncUnavailable,
              "VSync VFG needs frame admission");
        for(const auto hz:{0u,60u,118u})
            Check(VfgPresentationBlock(Mode::VSync,60,hz,true)==VfgBlock::RefreshRate,
                  "VSync with unknown or insufficient refresh keeps original playback");
        Check(VfgPresentationBlock(Mode::VSync,30,59,true)==VfgBlock::None &&
              VfgPresentationBlock(Mode::VSync,60,119,true)==VfgBlock::None &&
              VfgPresentationBlock(Mode::VSync,60,144,true)==VfgBlock::None,
              "VSync accepts full double-rate cadence and fractional Windows modes");
        Check(VfgPresentationBlock(Mode::VSync,40,80,true,false)==VfgBlock::None &&
              VfgPresentationBlock(Mode::VSync,30,60,true,true)==VfgBlock::None,
              "fixed 40 fps and auto-detected 30 fps are not subject to the 120 fps capture restriction");
        Check(std::wcsstr(VfgBlockText(VfgBlock::AutoDisplay,true),L"120 fps") &&
              std::wcsstr(VfgBlockText(VfgBlock::AutoDisplay,false),L"120fps") &&
              std::wcsstr(VfgBlockText(VfgBlock::RefreshRate,true),L"interpolated FPS") &&
              std::wcsstr(VfgBlockText(VfgBlock::RefreshRate,false),L"보간 후 FPS"),
              "diagnostics distinguish the 120 fps capture rule from output refresh requirements");
        Check(!UseVfgOriginalTimer(Mode::VSync,60,120) &&
               UseVfgOriginalTimer(Mode::VSync,30,144) &&
               UseVfgOriginalTimer(Mode::ExclusiveFullscreen,60,0) &&
               VfgOriginalWaitMs(48)<=50 && VfgOriginalWaitMs(240)>=8,
              "VSync lets the next refresh pace 2x output and bounds the second-slot wait");
        Check(VfgOriginalPriorityMidpointUs(8333,144,4000)==5721 &&
              VfgOriginalPriorityMidpointUs(8333,120,4000)==4332 &&
              VfgOriginalPriorityMidpointUs(8333,240,4000)==8333 &&
              VfgOriginalPriorityMidpointUs(8333,144,1000)==8333,
              "the midpoint leaves a refresh and original render budget without extending its own slot");
        Check(VfgOriginalPriorityMidpointUs(8333,60,4000)==0 && VfgOriginalPriorityMidpointUs(8333,0,4000)==0,
              "unavailable original headroom never admits a midpoint");
        VfgAuto60OriginalBudget budget;
        Check(budget.RenderReserveUs()==4'000,"new output protects originals while startup is settling");
        for (int i=0; i<12; ++i) budget.OriginalPresented(3'000);
        Check(budget.RenderReserveUs()==1'000,"steady original submission restores the midpoint budget");
        budget.OriginalPresented(1'000);
        Check(budget.RenderReserveUs()==4'000,"a near-deadline original immediately tightens the midpoint budget");
        for (int i=0; i<11; ++i) budget.OriginalPresented(3'000);
        budget.OriginalMissed();
        budget.OriginalPresented(3'000);
        Check(budget.RenderReserveUs()==4'000,"a missed original restarts the protected interval");
        Readiness admission;
        HANDLE signal=CreateEventW(nullptr,FALSE,TRUE,nullptr);
        Check(signal!=nullptr,"create synthetic readiness signal");
        admission.Reset(signal);
        Check(admission.Poll()==S_OK,"admit first presentation");
        admission.Presented();
        Check(admission.Wait(1)==S_FALSE && !admission.Ready(),
              "generated presentation cannot reuse its admission credit for the original");
        Check(SetEvent(signal)!=FALSE && admission.Wait(10)==S_OK && admission.Ready(),
              "next signal independently admits the original");
        const VfgOriginalDeadline originalSlot{16'666};
        Check(!VfgOriginalDeadline{}.Expired(100'000) &&
              originalSlot.WaitMs(10'500)==6 &&
              originalSlot.WaitMs(16'665)==0 && !originalSlot.Expired(16'665) &&
              originalSlot.WaitMs(16'666)==0 && originalSlot.Expired(16'666),
              "auto-native original waits stay inside the capture slot and expire at its boundary");
        Check(originalSlot.Expired(24'000) && admission.Ready() && !admission.WaitHandle(),
              "a readiness credit acquired before a render overrun can admit the next capture");
        admission.Presented();
        Check(SetEvent(signal)!=FALSE && originalSlot.Expired(24'000) && !admission.Ready() &&
              admission.Poll()==S_OK,
              "skipping a late original before polling leaves its readiness signal for the next capture");
        admission.Presented();
        VfgSecondSlotRecovery recovery;
        recovery.ObserveRequest(true, 1);
        Check(admission.Wait(0)==S_FALSE,"simulate a missing second slot");
        recovery.TimedOut(60);
        Check(recovery.OriginalOnly() && admission.Enabled() && admission.WaitHandle()==signal,
              "VFG timeout does not disable original-frame readiness");
        recovery.ObserveRequest(true, 1);
        Check(recovery.OriginalOnly(),"same intent with no admitted frame cannot consume the retry delay");
        for (int i=0; i<60; ++i) {
            Check(recovery.OriginalOnly() && !admission.Ready(),
                  "recovery continues to wait for independent original credits");
            Check(SetEvent(signal)!=FALSE && admission.Poll()==S_OK,"source-only slot is admitted");
            admission.Presented();
            recovery.OriginalPresented();
        }
        Check(!recovery.OriginalOnly() &&
                  VfgPresentationBlock(Mode::VSync,60,120,admission.Enabled())==VfgBlock::None,
              "VFG can automatically retry after stable original playback");
        recovery.MissedAutoOriginal();
        recovery.ObserveRequest(true, 1);
        Check(recovery.OriginalOnly() && !admission.Ready(),
              "the first expired original reserves the next successful credit for an original");
        for (int i=0; i<4; ++i) {
            Check(recovery.OriginalOnly() && !admission.Ready(),
                  "automatic VFG remains paused until four originals present");
            Check(SetEvent(signal)!=FALSE && admission.Poll()==S_OK,"admit the next original");
            admission.Presented();
            recovery.OriginalPresented();
        }
        Check(!recovery.OriginalOnly(),"automatic VFG retries after four successful originals");
        recovery.MissedAutoOriginal();
        recovery.ObserveRequest(true, 2);
        Check(!recovery.OriginalOnly(),"a new request clears the automatic VFG recovery interval");
        recovery.TimedOut(60);
        recovery.MissedAutoOriginal();
        for (int i=0; i<4; ++i) recovery.OriginalPresented();
        Check(recovery.OriginalOnly(),"a short automatic recovery does not shorten a longer wait");
        recovery.TimedOut(30);
        recovery.ObserveRequest(true, 3);
        Check(!recovery.OriginalOnly(),"rapid F7 off/on permits a fresh attempt");
        recovery.TimedOut(30);
        recovery.ObserveRequest(false, 4);
        Check(!recovery.OriginalOnly(),"disabling VFG clears the recovery delay");
        admission.Bypass();
        Check(!admission.TryResume() && admission.Wait(1)==S_OK && !admission.Enabled() &&
              admission.Ready() && !admission.WaitHandle(),
              "fallback admission does not block ordinary VSync playback");
        Check(SetEvent(signal) && admission.TryResume() && admission.Enabled() &&
              admission.Ready() && !admission.WaitHandle() && admission.Poll()==S_OK &&
              VfgPresentationBlock(Mode::VSync,60,120,admission.Enabled())==VfgBlock::None,
              "the first real signal restores VFG and grants admission without waiting twice");
        admission.Presented();
        Check(!admission.TryResume() && !admission.Ready() && admission.Poll()==S_FALSE,
              "the recovery signal admits just one presentation");
        admission.Bypass();
        admission.Reset();
        Check(!admission.TryResume() && !admission.Enabled() && admission.Ready(),
              "a removed waitable object cannot restore presentation pacing");
    }
    for (Mode mode : {Mode::AllowTearing, Mode::VSync, Mode::Compatibility,
                      Mode::ExclusiveFullscreen})
    for (bool hdr : {false, true})
    for (bool tearing : {false, true}) {
        const auto desc = llcv::presentation::Description(mode, 2560, 1440, hdr, tearing);
        const bool compatibility = mode == Mode::Compatibility;
        const bool exclusiveMode = mode == Mode::ExclusiveFullscreen;
        Check(desc.Width == 2560 && desc.Height == 1440 && desc.BufferCount == 2 &&
              desc.SampleDesc.Count == 1 && desc.AlphaMode == DXGI_ALPHA_MODE_IGNORE,
              "presentation modes retain geometry, two buffers, opaque non-MSAA output");
        Check(desc.Format == (hdr ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_B8G8R8A8_UNORM),
              "exclusive keeps existing SDR/HDR output precision");
        Check(desc.SwapEffect == (compatibility ? DXGI_SWAP_EFFECT_DISCARD : DXGI_SWAP_EFFECT_FLIP_DISCARD),
              "exclusive uses the existing flip-discard output");
        Check(bool(desc.Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) ==
                  (!compatibility && !exclusiveMode),
              "D3D11 exclusive excludes unsupported waitable-object flag without changing existing modes");
        Check(bool(desc.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING) == (!compatibility && tearing),
              "exclusive retains supported windowed tearing for suspension and fallback");
        Check(llcv::presentation::UsesVSync(mode) ==
                  (mode == Mode::VSync || mode == Mode::Compatibility),
              "exclusive presents without a VSync interval");
        for (bool actualExclusive : {false, true}) {
            const UINT expected = !actualExclusive && tearing &&
                (mode == Mode::AllowTearing || mode == Mode::ExclusiveFullscreen)
                    ? DXGI_PRESENT_ALLOW_TEARING : 0u;
            Check(llcv::presentation::PresentFlags(mode, actualExclusive, tearing) == expected,
                  "actual exclusive never submits the windowed-only tearing flag");
        }
    }
    Check(llcv::presentation::SupportsCapture(Mode::ExclusiveFullscreen,
              llcv::settings::VideoPixelFormat::P010) &&
          !llcv::presentation::SupportsCapture(Mode::Compatibility,
              llcv::settings::VideoPixelFormat::P010),
          "exclusive preserves P010 support and compatibility retains its restriction");
    Check(std::wcscmp(llcv::presentation::ModeName(Mode::ExclusiveFullscreen),
              L"Exclusive fullscreen") == 0 &&
          std::wcscmp(llcv::presentation::PathName(Mode::ExclusiveFullscreen),
              L"Flip-discard") == 0,
          "exclusive mode diagnostics describe actual presentation policy");
    using namespace llcv::exclusive_presentation;
    for (unsigned mask = 0; mask != 64; ++mask) {
        const Inputs state{
            (mask & 1) != 0, (mask & 2) != 0, (mask & 4) != 0,
            (mask & 8) != 0, (mask & 16) != 0, (mask & 32) != 0};
        Check(Wanted(state) == (mask == 7),
              "exclusive is wanted only for an active, unblocked fullscreen viewer");
    }

    Inputs state{true, true, true, false, false, false};
    AttemptGate gate;
    Check(gate.Begin(0, true, false), "initial zero revision is valid");
    Check(!gate.Begin(0, true, false), "zero revision failures remain latched");
    gate.Reset();
    std::uint64_t revision = 1;
    bool exclusive = false;
    Check(gate.Begin(revision, Wanted(state), exclusive), "initial fullscreen entry");
    // Simulate an unsupported entry: playback must continue without trying again
    // for every captured frame while the same UI request remains in force.
    for (unsigned frame = 0; frame != 1000; ++frame)
        Check(!gate.Begin(revision, Wanted(state), exclusive),
              "failed entry is not retried in the frame loop");

    state.active = false;
    Check(!gate.Begin(++revision, Wanted(state), exclusive),
          "Alt+Tab needs no leave call after a failed entry");
    state.active = true;
    Check(gate.Begin(++revision, Wanted(state), exclusive),
          "focus return permits a fresh entry attempt");
    exclusive = true;
    Check(!gate.Begin(revision, Wanted(state), exclusive), "successful entry is stable");

    state.active = false;
    Check(gate.Begin(++revision, Wanted(state), exclusive), "Alt+Tab leaves exclusive");
    exclusive = false;
    Check(!gate.Begin(revision, Wanted(state), exclusive), "suspended window is stable");
    state.active = true;
    Check(gate.Begin(++revision, Wanted(state), exclusive), "Alt+Tab return restores exclusive");
    exclusive = true;

    state.blocked = true;
    Check(gate.Begin(++revision, Wanted(state), exclusive), "settings suspend exclusive");
    exclusive = false;
    state.blocked = false;
    Check(gate.Begin(++revision, Wanted(state), exclusive), "settings return restores exclusive");
    exclusive = true;

    state.fullscreen = false;
    Check(gate.Begin(++revision, Wanted(state), exclusive), "fullscreen shortcut leaves exclusive");
    exclusive = false;
    Check(!gate.Begin(++revision, Wanted(state), exclusive),
          "focus changes cannot reenter after user selects windowed playback");
    state.fullscreen = true;
    Check(gate.Begin(++revision, Wanted(state), exclusive), "fullscreen shortcut allows reentry");
    exclusive = true;

    state.minimized = true;
    Check(gate.Begin(++revision, Wanted(state), exclusive), "minimize suspends exclusive");
    exclusive = false;
    state.minimized = false;
    Check(gate.Begin(++revision, Wanted(state), exclusive), "restore permits exclusive");
    exclusive = true;

    state.selected = false;
    Check(gate.Begin(++revision, Wanted(state), exclusive), "mode change leaves exclusive");
    exclusive = false;
    state.selected = true;
    Check(gate.Begin(++revision, Wanted(state), exclusive), "selecting mode permits reentry");
    exclusive = true;

    state.closing = true;
    Check(gate.Begin(++revision, Wanted(state), exclusive), "shutdown leaves exclusive");
    Check(!gate.Begin(revision, Wanted(state), exclusive),
          "failed leave is not retried on every frame during shutdown");
    exclusive = false;
    Check(!gate.Begin(++revision, Wanted(state), exclusive),
          "closing never reenters exclusive on a later focus revision");

    gate.Reset();
    Check(gate.Begin(revision, true, false), "new swapchain gets a fresh attempt");
    Check(!gate.Begin(revision, true, false), "new swapchain failure stays latched");
    gate.Reset();
    Check(gate.Begin(revision, true, false), "device recreation retries with unchanged UI revision");

    std::printf("Exclusive presentation state: %u checks passed.\n", checks);
    return 0;
}

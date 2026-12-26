// Included by VsrExperimentTests: hidden/offscreen HWNDs and injected workers only.
static void TestUnsupportedVideoModeStatus() {
    const auto saved = g_settings;
    g_settings = {};
    SettingsDialogState state;
    const HWND owner = CreateWindowW(L"STATIC", L"Unsupported modes fixture", WS_POPUP,
        -32000, -32000, 800, 600, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Require(owner != nullptr, "unsupported mode fixture");
    const auto control = [&](const wchar_t* type, DWORD style) {
        return CreateWindowW(type, L"", WS_CHILD | style, 0, 0, 600, 100,
            owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    };
    state.videoCombo = control(L"COMBOBOX", CBS_DROPDOWNLIST);
    state.pixelFormatCombo = control(L"COMBOBOX", CBS_DROPDOWNLIST);
    state.frameRateCombo = control(L"COMBOBOX", CBS_DROPDOWNLIST);
    state.videoCapabilityStatus = control(L"STATIC", 0);
    state.unlistedFpsStatus = control(L"STATIC", 0);
    state.startButton = control(L"BUTTON", BS_PUSHBUTTON);
    state.audioOnlyCheck = control(L"BUTTON", BS_AUTOCHECKBOX);
    for (const auto& preset : kVideoPresets)
        SendMessageW(state.videoCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(preset.label));
    SendMessageW(state.videoCombo, CB_SETCURSEL, 0, 0);
    std::atomic<int> stage{0};
    state.videoModeCache = std::make_unique<llcv::settings_ui::SettingsModeCache<SettingsVideoModes>>(
        [&](const auto&) {
            SettingsVideoModes result;
            if (stage == 0 || stage == 2) {
                result.diagnostics.matchingResolutionTypes = 2;
                result.diagnostics.unsupportedMatchingTypes = 2;
                result.diagnostics.unsupportedFormatNames = {L"YV12", L"v210"};
            }
            if (stage == 2) result.status = E_FAIL;
            if (stage == 3) result.formats = {{VideoPixelFormat::Nv12, 60}};
            if (stage == 4) result.formats = {{VideoPixelFormat::Yuy2, 10}, {VideoPixelFormat::Mjpeg, 60}};
            if (stage == 5) result.formats = {{VideoPixelFormat::Mjpeg, 60}};
            return result;
        }, [] {});
    const auto refresh = [&] {
        state.videoModeCache->Invalidate(); state.appliedVideoModeKey.reset();
        const auto deadline = GetTickCount64() + 2000;
        do { PopulatePixelFormatCombo(&state); if (!state.videoModesPending) break; Sleep(1); }
        while (GetTickCount64() < deadline);
        Require(!state.videoModesPending, "synthetic capability result arrives");
    };
    const auto label = [&] {
        wchar_t text[1024]{}; GetWindowTextW(state.videoCapabilityStatus, text, 1024);
        return std::wstring(text);
    };
    refresh();
    for (const auto language : {UiLanguage::Korean, UiLanguage::English}) {
        g_settings.uiLanguage = language; UpdateVideoCapabilityStatus(&state);
        Require(label().find(language == UiLanguage::English ? L"unsupported pixel formats" : L"미지원 픽셀 포맷") != std::wstring::npos &&
                label().find(L"v210") != std::wstring::npos, "localized unsupported-format reason includes subtype");
    }
    Require(!IsWindowEnabled(state.pixelFormatCombo) && !IsWindowEnabled(state.frameRateCombo) &&
            !IsWindowEnabled(state.startButton), "unsupported formats never enable video start");
    SendMessageW(state.audioOnlyCheck, BM_SETCHECK, BST_CHECKED, 0); UpdateVideoCapabilityStatus(&state);
    Require(IsWindowEnabled(state.startButton), "audio-only remains independent of video modes");
    SendMessageW(state.audioOnlyCheck, BM_SETCHECK, BST_UNCHECKED, 0);
    stage = 2; refresh();
    Require(label().find(L"failed") != std::wstring::npos, "query failure takes precedence over incomplete subtype list");
    stage = 1; refresh();
    Require(!state.videoCapabilityDiagnostics.UnsupportedFormatsOnly() && label().find(L"v210") == std::wstring::npos,
        "empty successful query clears cached unsupported diagnostics");
    stage = 3; refresh();
    Require(IsWindowEnabled(state.startButton) && IsWindowEnabled(state.pixelFormatCombo) &&
            IsWindowEnabled(state.frameRateCombo), "supported refresh restores controls");
    for (int mode : {4, 5}) {
        stage = mode; refresh();
        wchar_t hint[128]{};
        GetWindowTextW(state.unlistedFpsStatus, hint, 128);
        Require(wcsstr(hint,L"MJPEG") && !!IsWindowEnabled(state.startButton)==(mode==4),
                "slow or absent raw modes suggest MJPEG without implicitly enabling it");
    }
    stage = 3; refresh();
    Require(!GetWindowTextLengthW(state.unlistedFpsStatus), "MJPEG suggestion clears on 60 fps device");
    state.videoModeCache.reset(); DestroyWindow(owner); g_settings = saved;
}
#if defined(LLCV_RIFE_TEST) && defined(LLCV_RIFE_OPTIONAL)
static void TestAutoFpsSettings() {
    const HWND owner=CreateWindowW(L"STATIC",L"Auto FPS fixture",WS_POPUP,
        -32000,-32000,800,600,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    Require(owner!=nullptr,"Auto FPS fixture");
    const auto control=[&](const wchar_t* type,DWORD style){
        const HWND hwnd=CreateWindowW(type,L"",WS_CHILD|style,0,0,600,100,
            owner,nullptr,GetModuleHandleW(nullptr),nullptr);
        Require(hwnd!=nullptr,"Auto FPS control");
        return hwnd;
    };
    const auto insert=[](HWND combo,const wchar_t* text,LPARAM data){
        const auto row=SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(text));
        SendMessageW(combo,CB_SETITEMDATA,row,data);
        return row;
    };
    SettingsDialogState state;
    state.videoCombo=control(L"COMBOBOX",CBS_DROPDOWNLIST);
    state.pixelFormatCombo=control(L"COMBOBOX",CBS_DROPDOWNLIST);
    state.frameRateCombo=control(L"COMBOBOX",CBS_DROPDOWNLIST);
    state.presentationCombo=control(L"COMBOBOX",CBS_DROPDOWNLIST);
    state.audioOnlyCheck=control(L"BUTTON",BS_AUTOCHECKBOX);
    for(const auto& preset:kVideoPresets) {
        const auto row=insert(state.videoCombo,preset.label,0);
        if(preset.preset==VideoPreset::R3840x2160)SendMessageW(state.videoCombo,CB_SETCURSEL,row,0);
    }
    for(int i=0;i<llcv::presentation_ui::ModeCount;++i) insert(state.presentationCombo,L"Mode",i);
    SendMessageW(state.presentationCombo,CB_SETCURSEL,
        llcv::presentation_ui::SelectionFromMode(PresentationMode::AllowTearing),0);
    insert(state.pixelFormatCombo,L"NV12",static_cast<LPARAM>(VideoPixelFormat::Nv12));
    SendMessageW(state.pixelFormatCombo,CB_SETCURSEL,0,0);
    const auto automatic=insert(state.frameRateCombo,L"FPS auto",kDetectGameFpsChoice);
    const auto manual=insert(state.frameRateCombo,L"120 fps",120);
    SendMessageW(state.frameRateCombo,CB_SETCURSEL,automatic,0);

    AppSettings settings{};
    settings.videoFrameRate=120;settings.detectGameFrameRate=true;
    SendMessageW(state.audioOnlyCheck,BM_SETCHECK,BST_CHECKED,0);
    ApplyCaptureFrameRateSelection(state,settings);
    Require(settings.videoFrameRate==120&&settings.detectGameFrameRate,
        "audio-only acceptance leaves configured auto FPS intact without video modes");
    SendMessageW(state.audioOnlyCheck,BM_SETCHECK,BST_UNCHECKED,0);
    state.pixelFormats={{VideoPixelFormat::Nv12,60}};
    state.videoModesPending=true;
    ApplyCaptureFrameRateSelection(state,settings);
    Require(settings.videoFrameRate==120&&settings.detectGameFrameRate,
        "pending mode results do not rewrite saved auto FPS");
    state.videoModesPending=false;
#ifdef LLCV_RIFE_VULKAN_BUNDLED
    state.interpolationEnabled=true;
    state.interpolationMethod=llcv::settings::InterpolationMethod::RifeVulkan;
    Require(llcv::settings_ui::SettingsRifeCaptureOverride(state),"fixture uses temporary FHD mode");
    ApplyCaptureFrameRateSelection(state,settings);
    Require(settings.videoFrameRate==120&&settings.detectGameFrameRate,
        "temporary RIFE capture modes cannot rewrite saved native 4K auto FPS");
    state.interpolationEnabled=false;
#endif
    ApplyCaptureFrameRateSelection(state,settings);
    Require(settings.videoFrameRate==60&&settings.detectGameFrameRate,
        "an explicit auto FPS choice uses 60 when native capture only provides 60");
    state.pixelFormats.push_back({VideoPixelFormat::Nv12,120});
    ApplyCaptureFrameRateSelection(state,settings);
    Require(settings.videoFrameRate==60&&settings.detectGameFrameRate,
        "auto FPS prefers 60 Hz pairing over 120 Hz passthrough");
    state.pixelFormats={{VideoPixelFormat::Nv12,120}};
    ApplyCaptureFrameRateSelection(state,settings);
    Require(settings.videoFrameRate==120&&settings.detectGameFrameRate,
        "auto FPS can use 120 Hz passthrough on a 120-only input");
    SendMessageW(state.frameRateCombo,CB_SETCURSEL,manual,0);
    ApplyCaptureFrameRateSelection(state,settings);
    Require(settings.videoFrameRate==120&&!settings.detectGameFrameRate,
        "explicit manual 120 remains a distinct fixed request");
    DestroyWindow(owner);
}

static void TestAutoFpsRenderPairSelection() {
    using namespace llcv::rife_test;
    using Slot=llcv::video::Vfg120Cadence::Slot;
    const auto savedMode=g_settings.presentationMode;
    const auto savedScale=selectedScale.load();
    const bool savedRequested=requested.exchange(true);
    g_settings.presentationMode=PresentationMode::AllowTearing;
#ifdef LLCV_RIFE_VULKAN
    const auto savedModels=vulkanModelDirectory;
    vulkanModelDirectory=L"cadence-fixture"; // No backend is constructed in this test.
#endif
    constexpr int w=1920,h=1080;
    const std::vector<BYTE> dark(w*h*3/2,32),light(w*h*3/2,96);
    const auto run=[&](Scale provider, int capture, int autoRate, int repeats, bool enabled) {
        selectedScale=provider;
        requested=enabled;
        DirectD3D11Renderer renderer;
        renderer.captureWidth=w;renderer.captureHeight=h;
        renderer.captureFps=capture;renderer.autoFpsCaptureRate=autoRate;
        renderer.adapterVendor=IsVfg(provider)?0x10de:0x1002;
        const bool pairs=enabled && capture==60 && autoRate==60;
        for(int i=0;i<80;++i) {
            const auto& frame=(i/repeats)%2?light:dark;
            renderer.ObserveVfgCadence(frame.data(),frame.size(),w,1'000'000+i*1'000'000LL/capture,
                i+1,VideoPixelFormat::Nv12,false);
            Require(renderer.interpolationPresenter.eligible==pairs && renderer.interpolationPresenter.plan.slot!=Slot::Hold,
                "only enabled 60 Hz auto capture may pair; 120 Hz never holds");
        }
        const auto& plan=renderer.interpolationPresenter.plan;
        Require(plan.SourceFps()==(pairs?60/repeats:0),"render path follows the detected original rate");
        if(pairs) Require(plan.slot==(repeats==1?Slot::Native:Slot::Original) &&
            plan.pairedOriginal==(repeats==2), "60 Hz auto pairs only a new frame, then presents the original");
        // Both fixtures end on light. Hold it, then resume with dark.
        for(int i=80;i<112+4*repeats;++i){
            const int j=i-112;
            const auto& frame=j<0 || (j/repeats)%2 ? light : dark;
            llcv::video::FrameReferenceCopy copy;
            renderer.ObserveVfgCadence(frame.data(),frame.size(),w,1'000'000+i*1'000'000LL/capture,
                i+1,VideoPixelFormat::Nv12,false,&copy);
            copy.Commit();
            if(!pairs) Require(!renderer.interpolationPresenter.eligible && !plan.SourceFps(),
                "manual, disabled and 120 Hz paths do not resume auto interpolation");
            else if(i>=92 && j<0) Require(plan.slot==Slot::Still && !plan.SourceFps(),
                "a stationary input has no interpolation work");
            else if(j==repeats) Require(plan.slot==Slot::Prime && !plan.SourceFps() &&
                plan.InputFps()==60/repeats,"prime without reporting a detected frame rate");
            else if(j>repeats && j<2*repeats) Require(plan.slot==Slot::Original &&
                !plan.SourceFps() && !plan.pairedOriginal,"keep the fresh endpoint without a wait");
            else if(j==2*repeats) Require(plan.slot==(repeats==1?Slot::Native:Slot::Start) &&
                plan.SourceFps()==60/repeats,
                "both providers resume from a fresh pair");
        }
    };
    for(const auto provider : {
        Scale::VfgMedium,
#ifdef LLCV_RIFE_VULKAN
        vulkanScale,
#endif
    }) {
        run(provider,60,60,2,true);
        run(provider,60,60,1,true);
        run(provider,60,60,2,false);
        run(provider,60,0,2,true);
        for(const int repeats:{1,2,4}) run(provider,120,120,repeats,true);
    }
    requested=savedRequested;
    selectedScale=savedScale;
    g_settings.presentationMode=savedMode;
#ifdef LLCV_RIFE_VULKAN
    vulkanModelDirectory=savedModels;
#endif
}

static void TestHdmiProbeWithoutRenderConsumption() {
    using Microsoft::WRL::ComPtr;
    constexpr long bytes=64*64*3/2;
    ComPtr<IMemAllocator> allocator;
    Require(SUCCEEDED(CoCreateInstance(CLSID_MemoryAllocator,nullptr,CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&allocator))),"HDMI probe sample allocator");
    ALLOCATOR_PROPERTIES requestedProps{1,bytes,1,0},actualProps{};
    Require(SUCCEEDED(allocator->SetProperties(&requestedProps,&actualProps)) && actualProps.cbBuffer>=bytes &&
        SUCCEEDED(allocator->Commit()),"HDMI probe sample memory");
    ComPtr<IMediaSample> sample;
    Require(SUCCEEDED(allocator->GetBuffer(&sample,nullptr,nullptr,0)),"HDMI probe sample");
    BYTE* pixels=nullptr;
    Require(SUCCEEDED(sample->GetPointer(&pixels)) && pixels,"HDMI probe sample pixels");

    llcv::video::VideoSampleFormat format;
    format.valid=true;format.width=64;format.height=64;format.fps=120;format.stride=64;
    format.format=VideoPixelFormat::Nv12;
    std::atomic<uint32_t> overlaySession{7};
    std::atomic<uint64_t> overlaySample{0};
    const auto telemetry=llcv::capture::ContentRateTelemetry{
        +[] { return true; },&overlaySession,&overlaySample};
    llcv::capture::HdmiAutoInputObserver observer(format,0,telemetry);
    // Give the callback every capture; never consume a renderer frame.
    for(int i=0;i<320;++i) {
        std::memset(pixels,(i/2)%2?96:32,bytes);
        observer.Observe(*sample.Get(),bytes,1'000'000+i*1'000'000LL/120);
    }
    constexpr int64_t last=1'000'000+319*1'000'000LL/120;
    Require(observer.DetectedRate()==60 && observer.RequestedRate(last)==60 &&
            observer.RequestedRate(last+100'000)==60 && observer.RequestedRate(last+150'000)==0,
        "the render owner can defer a fresh request while busy, but cannot reopen from stale input");
    const auto overlayRate=[&] { return int(overlaySample.load()&0xffff)-1; };
    Require((overlaySample.load()>>48)==7 && overlayRate()==600,
        "FPS telemetry uses full input when the renderer has not consumed any frames");

    llcv::capture::HdmiAutoInputObserver native(format,0,telemetry);
    overlaySession=8;
    for(int i=0;i<420;++i) {
        std::memset(pixels,i%2?96:32,bytes);
        native.Observe(*sample.Get(),bytes,1'000'000+i*1'000'000LL/120);
    }
    Require(native.DetectedRate()==120 && !native.RequestedRate(4'490'000) &&
            (overlaySample.load()>>48)==8 && overlayRate()==1200,
        "FPS telemetry keeps measuring native 120 after the initial probe ends");
    for(int i=420;i<1140;++i){
        // Pause, a 30 fps menu and 60 fps loading animation, then native 120.
        const int repeat=i<660?0:i<840?4:i<1020?2:1;
        if(repeat) std::memset(pixels,(i/repeat)%2?96:32,bytes);
        const auto now=1'000'000+i*1'000'000LL/120;
        native.Observe(*sample.Get(),bytes,now);
        Require(native.DetectedRate()==120 && !native.RequestedRate(now),
                "a still or slow scene cannot reopen an established 120 Hz connection");
    }
    sample.Reset();
    allocator->Decommit();
}
#endif

static void TestExplicitCaptureRateSelection() {
    const auto saved = g_settings;
    const bool savedSuppress = g_suppressSettingsSave;
    g_settings = {};
    g_settings.videoFrameRate = 60;
    g_suppressSettingsSave = true;
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = SettingsControllerTestProc;
    wc.lpszClassName = L"LLCV_EXPLICIT_CAPTURE_RATE_TEST";
    Require(RegisterClassW(&wc) != 0, "register explicit FPS fixture");
    SettingsDialogState state;
    state.activeTab = SettingsTab::VideoWindow;
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"Hidden FPS fixture", WS_POPUP,
        -32000, -32000, 1000, 650, nullptr, nullptr, wc.hInstance, &state);
    const auto child = [&](const wchar_t* kind, DWORD style, int id) {
        return CreateWindowW(kind, L"", WS_CHILD | style, 0, 0, 420, 30,
            hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), wc.hInstance, nullptr);
    };
    state.tabControl = child(L"LISTBOX", LBS_NOTIFY, IDC_SETTINGS_TAB);
    for (int i = 0; i < llcv::settings_ui::kSettingsNavigationCount; ++i)
        SendMessageW(state.tabControl, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Page"));
    state.sectionNavigation = child(L"COMBOBOX", CBS_DROPDOWNLIST, IDC_SETTINGS_SECTION);
    state.pixelFormatCombo = child(L"COMBOBOX", CBS_DROPDOWNLIST, IDC_SETTINGS_PIXEL_FORMAT);
    state.frameRateCombo = child(L"COMBOBOX", llcv::settings_ui::kSettingsDropdownStyle, IDC_SETTINGS_FRAME_RATE);
    SetWindowPos(state.frameRateCombo,nullptr,0,0,420,200,SWP_NOZORDER|SWP_NOACTIVATE);
    SendMessageW(state.frameRateCombo,CB_SETITEMHEIGHT,0,20);
    SendMessageW(state.frameRateCombo,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),20);
    state.presentationCombo = child(L"COMBOBOX", CBS_DROPDOWNLIST, IDC_SETTINGS_PRESENTATION);
    for (int i=0;i<llcv::presentation_ui::ModeCount;++i)
        SendMessageW(state.presentationCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Display mode"));
    SendMessageW(state.presentationCombo,CB_SETCURSEL,0,0);
    state.upscalerCombo = child(L"COMBOBOX",CBS_DROPDOWNLIST,IDC_SETTINGS_UPSCALER);
    state.nisSharpnessCombo = child(L"COMBOBOX",CBS_DROPDOWNLIST,IDC_SETTINGS_NIS_SHARPNESS);
    state.cmaaQualityCombo = child(L"COMBOBOX",CBS_DROPDOWNLIST,IDC_SETTINGS_CMAA_QUALITY);
    SendMessageW(state.cmaaQualityCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"High"));
    SendMessageW(state.cmaaQualityCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Preserve"));
    SendMessageW(state.cmaaQualityCombo,CB_SETCURSEL,1,0);
    for(const auto* label:{L"Off",L"CMAA2 -> NIS",L"NVIDIA VSR"})
        SendMessageW(state.upscalerCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
    llcv::settings_ui::PopulateNisSharpnessPicker(state.nisSharpnessCombo,25);
    SendMessageW(state.upscalerCombo,CB_SETCURSEL,1,0);
    state.startButton = child(L"BUTTON", BS_PUSHBUTTON, IDC_SETTINGS_START);
    state.audioOnlyCheck = child(L"BUTTON", BS_AUTOCHECKBOX, IDC_SETTINGS_AUDIO_ONLY);
    state.videoCapabilityStatus = child(L"STATIC", SS_LEFT, 0);
    state.unlistedFpsStatus = child(L"STATIC", SS_LEFT, 0);
    for (auto format : {VideoPixelFormat::Auto, VideoPixelFormat::Nv12, VideoPixelFormat::Yuy2,
                        VideoPixelFormat::P010, VideoPixelFormat::Mjpeg}) {
        const auto row = SendMessageW(state.pixelFormatCombo, CB_ADDSTRING, 0,
            reinterpret_cast<LPARAM>(PixelFormatName(format)));
        SendMessageW(state.pixelFormatCombo, CB_SETITEMDATA, row, static_cast<LPARAM>(format));
    }
    const auto refresh = [&] {
        PopulateFrameRateCombo(&state);
        UpdateVideoCapabilityStatus(&state);
        UpdateAdvancedControlVisibility(&state);
    };
    // The parent intentionally stays hidden: IsWindowVisible would always be
    // false, so inspect the child style to verify actual show/hide decisions.
    const auto warningVisible = [&] {
        return (GetWindowLongPtrW(state.unlistedFpsStatus, GWL_STYLE) & WS_VISIBLE) != 0;
    };
    const auto selectTab = [&](SettingsTab tab) {
        SendMessageW(state.tabControl, LB_SETCURSEL,
            llcv::settings_ui::SettingsNavigationIndex(tab), 0);
        SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(IDC_SETTINGS_TAB, LBN_SELCHANGE),
            reinterpret_cast<LPARAM>(state.tabControl));
        Require(state.activeTab == tab && IsWindow(hwnd) && !IsWindowVisible(hwnd),
            "FPS warning fixture uses the real tab handler without showing a window");
    };
    const auto chooseRate = [&](int fps) {
        for (LRESULT row = 0; row < SendMessageW(state.frameRateCombo, CB_GETCOUNT, 0, 0); ++row) {
            if (SendMessageW(state.frameRateCombo, CB_GETITEMDATA, row, 0) != fps) continue;
            SendMessageW(state.frameRateCombo, CB_SETCURSEL, row, 0);
            SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(IDC_SETTINGS_FRAME_RATE, CBN_SELENDOK),
                reinterpret_cast<LPARAM>(state.frameRateCombo));
            return;
        }
        Require(false, "requested fixture FPS row exists");
    };
    SendMessageW(state.pixelFormatCombo, CB_SETCURSEL, 0, 0);
    state.pixelFormats = {{VideoPixelFormat::Nv12, 120}, {VideoPixelFormat::Yuy2, 60}};
    refresh();
    Require(SelectedCaptureFrameRate(&state) == 60 && SettingsCanStart(&state),
        "explicit 60 survives automatic format union with faster NV12");
    SendMessageW(state.pixelFormatCombo, CB_SETCURSEL, 1, 0);
    refresh();
    Require(SelectedCaptureFrameRate(&state) == 60 && !SettingsCanStart(&state) &&
            !IsWindowEnabled(state.startButton) && GetWindowTextLengthW(state.unlistedFpsStatus) > 0 &&
            warningVisible(),
        "incompatible format preserves explicit FPS and explains disabled Start");
    EnableWindow(state.startButton, TRUE);
    FinishSettingsDialog(hwnd, &state, true);
    Require(!g_settings.cmaaNisEnabled && !g_settings.cmaaPreserve && g_settings.nisSharpnessPercent==15,
        "rejected settings never commit pending upscaler preferences");
    Require(IsWindow(hwnd) && !state.accepted && g_settings.videoFrameRate == 60,
        "stale enabled Start cannot save unavailable FPS as Auto");
    chooseRate(120);
    Require(SettingsCanStart(&state) && IsWindowEnabled(state.startButton) &&
            GetWindowTextLengthW(state.unlistedFpsStatus) == 0 && !warningVisible(),
        "valid FPS re-enables Start and immediately hides the cleared warning");
    selectTab(SettingsTab::Audio);
    selectTab(SettingsTab::VideoWindow);
    Require(!warningVisible(), "cleared FPS warning remains hidden after a tab roundtrip");
    chooseRate(60);
    Require(!SettingsCanStart(&state) && !IsWindowEnabled(state.startButton) &&
            GetWindowTextLengthW(state.unlistedFpsStatus) > 0 && warningVisible(),
        "retained unavailable FPS shows its warning again after a tab roundtrip");
    chooseRate(120);

    // A blocking warning stays beside Start even when the triggering setting
    // lives on another compact page.
    llcv::settings_ui::FitSettingsClientArea(&state, SIZE{760, 520}, 96);
    state.layoutDpi = 96;
    UpdateAdvancedControlVisibility(&state);
    const auto formatPage = std::find(state.compactPageNames.begin(), state.compactPageNames.end(),
        state.english ? L"Video format" : L"영상 형식");
    Require(formatPage != state.compactPageNames.end(), "compact video format page exists");
    SendMessageW(state.sectionNavigation, CB_SETCURSEL,
        static_cast<WPARAM>(formatPage - state.compactPageNames.begin()), 0);
    SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(IDC_SETTINGS_SECTION, CBN_SELCHANGE),
        reinterpret_cast<LPARAM>(state.sectionNavigation));
    const auto requireCompactWarning = [&] {
        RECT warning{}, start{};
        GetWindowRect(state.unlistedFpsStatus, &warning);
        GetWindowRect(state.startButton, &start);
        MapWindowPoints(nullptr, hwnd, reinterpret_cast<POINT*>(&warning), 2);
        MapWindowPoints(nullptr, hwnd, reinterpret_cast<POINT*>(&start), 2);
        Require(!SettingsCanStart(&state) && !IsWindowEnabled(state.startButton) &&
                GetWindowTextLengthW(state.unlistedFpsStatus) > 0 && warningVisible() &&
                llcv::settings_ui::SettingsControlOnCurrentPage(state.unlistedFpsStatus),
            "compact unavailable FPS has a visible warning on the current page");
        Require(warning.left >= state.sidebarWidthDip && warning.right > warning.left &&
                warning.right <= start.left && warning.top >= state.footerTopDip &&
                warning.bottom > warning.top && warning.bottom <= state.clientHeightDip,
            "compact warning remains inside the footer without overlapping Start");
    };
    chooseRate(60);
    requireCompactWarning();
    chooseRate(120);
    Require(SettingsCanStart(&state) && IsWindowEnabled(state.startButton) &&
            GetWindowTextLengthW(state.unlistedFpsStatus) == 0 && !warningVisible() &&
            !llcv::settings_ui::SettingsControlOnCurrentPage(state.unlistedFpsStatus),
        "valid compact FPS removes the empty warning from both visibility and page layout");
    selectTab(SettingsTab::Audio);
    selectTab(SettingsTab::VideoWindow);
    chooseRate(60);
    requireCompactWarning();
    chooseRate(120);
    llcv::settings_ui::FitSettingsClientArea(&state, SIZE{1000, 650}, 96);
    UpdateAdvancedControlVisibility(&state);
    state.pixelFormats.clear(); state.videoCapabilityQueryStatus = E_FAIL;
    refresh();
    Require(SelectedCaptureFrameRate(&state) == 120 && !SettingsCanStart(&state),
        "failed capability refresh preserves the working FPS");
    state.pixelFormats = {{VideoPixelFormat::Nv12, 120}}; state.videoCapabilityQueryStatus = S_OK;
    refresh();
    Require(SelectedCaptureFrameRate(&state) == 120 && SettingsCanStart(&state),
        "successful refresh restores the prior FPS without changing it");
    auto forcedSettings=g_settings;
    for (const int choice : {llcv::settings::kForced30Fps,llcv::settings::kForced40Fps}) {
        chooseRate(choice);
        Require(SettingsCanStart(&state) && IsWindowEnabled(state.frameRateCombo),
            "forced rate is directly selectable without disabling the FPS picker");
        ApplyCaptureFrameRateSelection(state,forcedSettings);
        const int fps=llcv::settings::ForcedCaptureRate(choice);
        Require(forcedSettings.videoFrameRate==fps && !forcedSettings.detectGameFrameRate &&
                forcedSettings.allowUnlistedFps==(fps==30) && forcedSettings.capture40Fps==(fps==40),
            "forced rate sets only its explicit negotiation policy");
        refresh();
        Require(SelectedCaptureFrameRate(&state)==choice,"forced rate survives capability refresh");
        state.pixelFormats.push_back({VideoPixelFormat::Nv12,fps});
        refresh();
        Require(SelectedCaptureFrameRate(&state)==fps,
                "newly listed FPS replaces the forced row without changing the selected rate");
        for (int i=0;i<SendMessageW(state.frameRateCombo,CB_GETCOUNT,0,0);++i)
            Require(SendMessageW(state.frameRateCombo,CB_GETITEMDATA,i,0)!=choice,
                    "a listed rate never has a duplicate forced row");
        state.pixelFormats.pop_back();
        chooseRate(120);
        refresh();
    }
    chooseRate(120);
    ApplyCaptureFrameRateSelection(state,forcedSettings);
    Require(forcedSettings.videoFrameRate==120 && !forcedSettings.capture40Fps && !forcedSettings.allowUnlistedFps,
        "selecting a listed rate clears the forced policy");
    chooseRate(0);
    for (const auto format : {VideoPixelFormat::P010, VideoPixelFormat::Mjpeg}) {
        SendMessageW(state.pixelFormatCombo, CB_SETCURSEL, 0, 0);
        state.pixelFormats = {{format, 60}};
        refresh();
        Require(!SettingsCanStart(&state), "Auto must not enable unsupported HDR/compressed-only selection");
        SendMessageW(state.pixelFormatCombo, CB_SETCURSEL, format == VideoPixelFormat::P010 ? 3 : 4, 0);
        refresh();
        Require(SettingsCanStart(&state), "explicit HDR/compressed formats remain available");
        const auto setPresentation = [&](PresentationMode mode) {
            SendMessageW(state.presentationCombo,CB_SETCURSEL,llcv::presentation_ui::SelectionFromMode(mode),0);
            SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(IDC_SETTINGS_PRESENTATION,CBN_SELCHANGE),0);
        };
        setPresentation(PresentationMode::Compatibility);
        if (format==VideoPixelFormat::P010) {
            wchar_t warning[128]{};
            GetWindowTextW(state.unlistedFpsStatus,warning,ARRAYSIZE(warning));
            Require(!SettingsCanStart(&state) && !IsWindowEnabled(state.startButton) && warningVisible() &&
                std::wstring_view(warning).find(L"P010 HDR10")!=std::wstring_view::npos,
                "P010 and Compatibility disable Start and explain the reason inline");
            for (const int width : {760, 480}) {
                llcv::settings_ui::FitSettingsClientArea(&state, SIZE{width, 520}, 96);
                UpdateAdvancedControlVisibility(&state);
                const auto displayPage = std::find(state.compactPageNames.begin(), state.compactPageNames.end(),
                    state.english ? L"Display" : L"화면 표시");
                Require(displayPage != state.compactPageNames.end(), "compact display page exists");
                SendMessageW(state.sectionNavigation, CB_SETCURSEL, displayPage-state.compactPageNames.begin(), 0);
                SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(IDC_SETTINGS_SECTION, CBN_SELCHANGE),
                    reinterpret_cast<LPARAM>(state.sectionNavigation));
                requireCompactWarning();
                selectTab(SettingsTab::Audio);
                requireCompactWarning();
                selectTab(SettingsTab::VideoWindow);
                setPresentation(PresentationMode::VSync);
                Require(IsWindowEnabled(state.startButton) && !warningVisible(),
                    "choosing a compatible mode immediately clears the compact footer warning");
                setPresentation(PresentationMode::Compatibility);
                requireCompactWarning();
            }
            llcv::settings_ui::FitSettingsClientArea(&state, SIZE{1000, 650}, 96);
            UpdateAdvancedControlVisibility(&state);
            const auto previousFormat=g_settings.pixelFormat;
            EnableWindow(state.startButton,TRUE);
            FinishSettingsDialog(hwnd,&state,true);
            Require(IsWindow(hwnd) && !state.accepted && g_settings.pixelFormat==previousFormat,
                "direct Start cannot save the unsupported display and input combination");
            SendMessageW(state.audioOnlyCheck,BM_SETCHECK,BST_CHECKED,0);
            UpdateVideoCapabilityStatus(&state);
            UpdateAdvancedControlVisibility(&state);
            Require(SettingsCanStart(&state) && IsWindowEnabled(state.startButton) && !warningVisible(),
                "audio-only ignores the video combination and clears the warning");
            SendMessageW(state.audioOnlyCheck,BM_SETCHECK,BST_UNCHECKED,0);
        } else {
            Require(SettingsCanStart(&state) && IsWindowEnabled(state.startButton),
                "Compatibility still accepts SDR MJPEG");
        }
        setPresentation(PresentationMode::VSync);
        Require(SettingsCanStart(&state) && IsWindowEnabled(state.startButton) && !warningVisible(),
            "changing the output to VSync clears the conflict without replacing the pixel format");
        setPresentation(PresentationMode::AllowTearing);
    }
    state.videoModesPending = true;
    Require(!SettingsCanStart(&state), "pending refresh cannot start stale video settings");
    SendMessageW(state.audioOnlyCheck, BM_SETCHECK, BST_CHECKED, 0);
    Require(SettingsCanStart(&state), "audio-only remains independent of video rate availability");
    for (int fps : {30, 60, 120, 144, 240}) {
        g_settings.videoFrameRate = fps;
        Require(RequestsExactCaptureRate() && RequestedVideoFrameRate() == fps && !AllowsUnlistedCaptureRate(),
            "every explicit FPS is strict without implicit direct requests");
    }
    g_settings.allowUnlistedFps = true; g_settings.videoFrameRate = 30;
    Require(AllowsUnlistedCaptureRate(), "30fps direct requests require explicit permission");
    g_settings.videoFrameRate = 60;
    Require(!AllowsUnlistedCaptureRate(), "unlisted opt-in never forces arbitrary unsupported rates");
    g_settings.videoFrameRate = 0;
    Require(!RequestsExactCaptureRate(), "Auto keeps automatic mode selection");
    g_settings.allowUnlistedFps = false;
    Require(!state.videoModeCache && !state.captureAudioProbeCache && !state.sharedProbeCache,
        "FPS edits never initiate hardware or output probes");
    // Exercise the real asynchronous format-list rebuild too, not only the
    // rate list. A missing HDR format must not silently become SDR Auto.
    state.videoCombo = child(L"COMBOBOX", CBS_DROPDOWNLIST, IDC_SETTINGS_VIDEO);
    for (const auto& preset : kVideoPresets)
        SendMessageW(state.videoCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(preset.label));
    SendMessageW(state.videoCombo, CB_SETCURSEL, 1, 0);
    SendMessageW(state.audioOnlyCheck, BM_SETCHECK, BST_UNCHECKED, 0);
    SendMessageW(state.pixelFormatCombo, CB_SETCURSEL, 3, 0);
    SendMessageW(state.frameRateCombo, CB_SETCURSEL, static_cast<WPARAM>(-1), 0);
    g_settings.videoFrameRate = 60;
    std::atomic<int> queryPhase{0};
    state.videoModeCache = std::make_unique<llcv::settings_ui::SettingsModeCache<SettingsVideoModes>>(
        [&](const auto&) {
            SettingsVideoModes modes;
            const int phase = queryPhase.load();
            if (phase == 2) modes.status = E_FAIL;
            else modes.formats = {{phase == 1 || phase == 4 ? VideoPixelFormat::Nv12 : VideoPixelFormat::P010, 60}};
            return modes;
        }, [] {});
    const auto query = [&](int phase) {
        queryPhase = phase;
        state.videoModeCache->Invalidate();
        state.appliedVideoModeKey.reset();
        const auto deadline = GetTickCount64() + 2000;
        do {
            PopulatePixelFormatCombo(&state);
            if (state.videoModesPending) Sleep(1);
        } while (state.videoModesPending && GetTickCount64() < deadline);
        Require(!state.videoModesPending, "synthetic video-mode query completes");
    };
    for (int phase : {0, 1, 2, 3}) {
        query(phase);
        Require(SelectedPixelFormat(&state) == VideoPixelFormat::P010 && SelectedCaptureFrameRate(&state) == 60,
            "format rebuild/query failure never replaces explicit P010 or 60fps");
        Require(SettingsCanStart(&state) == (phase == 0 || phase == 3),
            "missing format blocks startup and recovered format restores it");
    }
    query(4);
    for (LRESULT row = 0; row < SendMessageW(state.pixelFormatCombo, CB_GETCOUNT, 0, 0); ++row) {
        if (SendMessageW(state.pixelFormatCombo, CB_GETITEMDATA, row, 0) == static_cast<LPARAM>(VideoPixelFormat::Nv12))
            SendMessageW(state.pixelFormatCombo, CB_SETCURSEL, row, 0);
    }
    refresh();
    Require(SettingsCanStart(&state), "explicit user format change restores startup");
    query(4);
    Require(SelectedPixelFormat(&state) == VideoPixelFormat::Nv12 && SelectedCaptureFrameRate(&state) == 60 && SettingsCanStart(&state),
        "later refresh retains the user's new format and FPS");
    const auto selectUpscaler = [&](int item) {
        SendMessageW(state.upscalerCombo,CB_SETCURSEL,item,0);
        SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(IDC_SETTINGS_UPSCALER,CBN_SELCHANGE),0);
    };
    const auto offeredRates = [&] {
        std::vector<int> rates;
        for (LRESULT row=0;row<SendMessageW(state.frameRateCombo,CB_GETCOUNT,0,0);++row)
            rates.push_back(static_cast<int>(SendMessageW(state.frameRateCombo,CB_GETITEMDATA,row,0)));
        return rates;
    };
    state.pixelFormats={{VideoPixelFormat::Nv12,144},{VideoPixelFormat::Nv12,120},
        {VideoPixelFormat::Nv12,60},{VideoPixelFormat::Nv12,50},{VideoPixelFormat::Nv12,30}};
    refresh();
    chooseRate(144);
    selectUpscaler(2);
#if defined(LLCV_RIFE_TEST) && defined(LLCV_RIFE_OPTIONAL)
    const std::vector<int> vsrRates{llcv::settings::kVsrAutoCaptureRate,kDetectGameFpsChoice,60,50,30,llcv::settings::kForced40Fps};
#else
    const std::vector<int> vsrRates{llcv::settings::kVsrAutoCaptureRate,60,50,30,llcv::settings::kForced40Fps};
#endif
    Require(offeredRates()==vsrRates &&
            SelectedCaptureFrameRate(&state)==60 && SettingsCanStart(&state),
        "entering VSR offers only its own eligible rates and selects manual 60");
    auto staged=g_settings;
    staged.detectGameFrameRate=false; staged.videoFrameRate=144;
    ApplyCaptureFrameRateSelection(state,staged);
    Require(staged.vsrCaptureFrameRate==60 && staged.videoFrameRate==144 && !staged.detectGameFrameRate,
        "VSR stores an exact rate separately from the original high rate");
    selectUpscaler(0);
    Require(SelectedCaptureFrameRate(&state)==144 && SettingsCanStart(&state),
        "disabling VSR before saving restores the previous high rate");
    chooseRate(0);
    selectUpscaler(2);
    Require(SelectedCaptureFrameRate(&state)==llcv::settings::kVsrAutoCaptureRate && SettingsCanStart(&state),
        "ordinary Auto becomes capped Auto when enabling VSR with no saved preference");
    selectUpscaler(0);
    Require(SelectedCaptureFrameRate(&state)==0, "disabling VSR restores ordinary Auto");
#if defined(LLCV_RIFE_TEST) && defined(LLCV_RIFE_OPTIONAL)
    chooseRate(kDetectGameFpsChoice);
    selectUpscaler(2);
    Require(offeredRates()==vsrRates && SelectedCaptureFrameRate(&state)==60 && SettingsCanStart(&state),
        "ordinary FPS auto-detection does not turn on VSR auto-detection");
#ifdef LLCV_RIFE_VULKAN_BUNDLED
    state.rifeQualityCheck=child(L"BUTTON",BS_AUTOCHECKBOX,llcv::rife_test::QualityCommand);
    state.interpolationMethod=llcv::settings::InterpolationMethod::NvidiaVfg;
#ifdef LLCV_INTERPOLATION_RELEASE
    state.vfgGpuSupported=true;
#endif
    state.interpolationVfgWait=true;
    const auto checkWaitControl = [&](bool allowed) {
        const auto page=state.activeTab;
        state.activeTab=SettingsTab::Interpolation;
        llcv::settings_ui::UpdateInterpolationAvailability(&state);
        Require((IsWindowEnabled(state.rifeQualityCheck)!=FALSE)==allowed &&
                SendMessageW(state.rifeQualityCheck,BM_GETCHECK,0,0)==(allowed?BST_CHECKED:BST_UNCHECKED),
            "only content detection disables VFG completion wait, without changing its preference");
        state.activeTab=page;
    };
    checkWaitControl(true);
#endif
    staged.detectGameFrameRate=true; staged.videoFrameRate=120;
    ApplyCaptureFrameRateSelection(state,staged);
    Require(staged.detectGameFrameRate && staged.videoFrameRate==120 && staged.vsrCaptureFrameRate==60,
        "manual VSR 60 preserves but does not use the ordinary auto-detect preference");
    chooseRate(llcv::settings::kVsrAutoCaptureRate);
    Require(SettingsCanStart(&state) && ApplyCaptureFrameRateSelection(state,staged)==0 &&
            staged.detectGameFrameRate && staged.videoFrameRate==120 &&
            staged.vsrCaptureFrameRate==llcv::settings::kVsrAutoCaptureRate,
        "automatic capture capped at 60 is a separate VSR preference");
#ifdef LLCV_RIFE_VULKAN_BUNDLED
    checkWaitControl(true);
#endif
    chooseRate(kDetectGameFpsChoice);
    wchar_t vsrAutoDetectLabel[96]{};
    SendMessageW(state.frameRateCombo,CB_GETLBTEXT,SendMessageW(state.frameRateCombo,CB_GETCURSEL,0,0),
        reinterpret_cast<LPARAM>(vsrAutoDetectLabel));
    Require(std::wstring_view(vsrAutoDetectLabel)==(IsEnglishUi()?L"Auto-detect FPS":L"FPS 자동 인식"),
        "VFG with VSR uses the shared auto-detect label without a refresh-rate suffix");
    Require(SettingsCanStart(&state) && ApplyCaptureFrameRateSelection(state,staged)==0 &&
            staged.detectGameFrameRate && staged.videoFrameRate==120 &&
            staged.vsrCaptureFrameRate==llcv::settings::kVsrAutoContentRate,
        "the explicit auto choice is saved independently of the ordinary FPS preference");
#ifdef LLCV_RIFE_VULKAN_BUNDLED
    checkWaitControl(false);
#endif
    const auto vsrModes=state.pixelFormats;
    state.pixelFormats={{VideoPixelFormat::Nv12,120},{VideoPixelFormat::Nv12,50}};
    refresh();
    Require(offeredRates()==std::vector<int>{llcv::settings::kVsrAutoCaptureRate,50,llcv::settings::kForced40Fps,llcv::settings::kForced30Fps} && SettingsCanStart(&state) &&
            ApplyCaptureFrameRateSelection(state,staged)==50 &&
            staged.vsrCaptureFrameRate==llcv::settings::kVsrAutoContentRate,
        "unsupported VSR auto uses a fixed session fallback without forgetting the choice");
    state.pixelFormats.push_back({VideoPixelFormat::Nv12,30});
    refresh();
    const auto openFpsList = [&] {
        SendMessageW(state.frameRateCombo,CB_SHOWDROPDOWN,TRUE,0);
        Require(SendMessageW(state.frameRateCombo,CB_GETDROPPEDSTATE,0,0) &&
                state.frameRateBeforeDropdown==50,"native list remembers the initial fallback rate");
    };
    const auto preview30 = [&] {
        SendMessageW(state.frameRateCombo,WM_KEYDOWN,VK_DOWN,1);
        const auto row=SendMessageW(state.frameRateCombo,CB_GETCURSEL,0,0);
        Require(row>=0 && SendMessageW(state.frameRateCombo,CB_GETITEMDATA,row,0)==30 &&
            SelectedCaptureFrameRate(&state)==50 &&
            state.vsrFrameRateDraft==llcv::settings::kVsrAutoContentRate,
            "moving through the native list does not edit the saved VSR choice");
    };
    openFpsList();
    preview30();
    SendMessageW(state.frameRateCombo,WM_KEYDOWN,VK_ESCAPE,1);
    Require(!state.frameRateBeforeDropdown && SelectedCaptureFrameRate(&state)==50 &&
            ApplyCaptureFrameRateSelection(state,staged)==50 &&
            staged.vsrCaptureFrameRate==llcv::settings::kVsrAutoContentRate,
        "Escape restores the visible fallback and keeps the original preference");
    openFpsList();
    preview30();
    refresh();
    Require(!state.frameRateBeforeDropdown && !SendMessageW(state.frameRateCombo,CB_GETDROPPEDSTATE,0,0) &&
            SelectedCaptureFrameRate(&state)==50 && ApplyCaptureFrameRateSelection(state,staged)==50 &&
            staged.vsrCaptureFrameRate==llcv::settings::kVsrAutoContentRate,
        "a capability refresh while browsing does not commit the highlighted FPS");
    openFpsList();
    SendMessageW(state.frameRateCombo,WM_KEYDOWN,VK_RETURN,1);
    Require(!state.frameRateBeforeDropdown && ApplyCaptureFrameRateSelection(state,staged)==0 &&
            staged.vsrCaptureFrameRate==50 && staged.videoFrameRate==120 && staged.detectGameFrameRate,
        "Enter on the unchanged visible fallback explicitly stores a fixed VSR rate only");
    state.vsrFrameRateDraft=llcv::settings::kVsrAutoContentRate;
    llcv::settings_ui::FitSettingsClientArea(&state, SIZE{760, 520}, 96);
    state.compactPages[llcv::settings_ui::SettingsNavigationIndex(SettingsTab::VideoWindow)]=0;
    refresh();
    Require(llcv::settings_ui::SettingsControlOnCurrentPage(state.frameRateCombo),
        "the compact capture page exposes the FPS dropdown");
    openFpsList();
    COMBOBOXINFO comboInfo{sizeof(COMBOBOXINFO)};
    RECT selectedRow{};
    Require(GetComboBoxInfo(state.frameRateCombo,&comboInfo) &&
        SendMessageW(comboInfo.hwndList, LB_GETITEMRECT,
            SendMessageW(state.frameRateCombo,CB_GETCURSEL,0,0),reinterpret_cast<LPARAM>(&selectedRow))!=LB_ERR,
        "find the visible fallback row in the native list");
    RECT listClient{};GetClientRect(comboInfo.hwndList,&listClient);
    Require(selectedRow.top>=0 && selectedRow.bottom<=listClient.bottom,
        "the fallback row is inside the native dropdown's mouse hit area");
    const auto click=MAKELPARAM(selectedRow.left+4,(selectedRow.top+selectedRow.bottom)/2);
    SendMessageW(comboInfo.hwndList,WM_MOUSEMOVE,0,click);
    SendMessageW(comboInfo.hwndList,WM_LBUTTONDOWN,MK_LBUTTON,click);
    SendMessageW(comboInfo.hwndList,WM_LBUTTONUP,0,click);
    Require(!SendMessageW(state.frameRateCombo,CB_GETDROPPEDSTATE,0,0),
        "native mouse selection closes the dropdown");
    Require(state.vsrFrameRateDraft==50,
        "native mouse selection commits the fallback to the VSR draft");
    Require(!state.frameRateBeforeDropdown && ApplyCaptureFrameRateSelection(state,staged)==0 &&
        staged.vsrCaptureFrameRate==50 && staged.videoFrameRate==120 && staged.detectGameFrameRate,
        "clicking the unchanged visible fallback explicitly stores a fixed VSR rate only");
    llcv::settings_ui::FitSettingsClientArea(&state, SIZE{1000, 650}, 96);
    state.pixelFormats.push_back({VideoPixelFormat::Nv12,60});
    refresh();
    Require(SelectedCaptureFrameRate(&state)==50 && ApplyCaptureFrameRateSelection(state,staged)==0 &&
        staged.vsrCaptureFrameRate==50,
        "return of a 60 Hz mode does not revive VSR auto-detect after an explicit 50 fps choice");
    state.pixelFormats.pop_back();
    state.pixelFormats.pop_back();
    refresh();
    chooseRate(llcv::settings::kVsrAutoCaptureRate);
    Require(SettingsCanStart(&state) && ApplyCaptureFrameRateSelection(state,staged)==0 &&
            staged.vsrCaptureFrameRate==llcv::settings::kVsrAutoCaptureRate,
        "automatic capture can start when 50 is the only VSR rate");
    state.pixelFormats=vsrModes;
    refresh();
    Require(SelectedCaptureFrameRate(&state)==llcv::settings::kVsrAutoCaptureRate,
        "restoring a 60 Hz capture mode does not switch capped Auto to content detection");
    chooseRate(kDetectGameFpsChoice);
    refresh();
    Require(SelectedCaptureFrameRate(&state)==kDetectGameFpsChoice,
        "refresh keeps the explicit VSR auto-detect selection");
    chooseRate(60);
#ifdef LLCV_RIFE_VULKAN_BUNDLED
    checkWaitControl(true);
    state.interpolationMethod=llcv::settings::InterpolationMethod::RifeVulkan;
#endif
    Require(ApplyCaptureFrameRateSelection(state,staged)==0 && staged.vsrCaptureFrameRate==60,
        "choosing fixed 60 explicitly clears the VSR auto preference");
    selectUpscaler(1);
    Require(SelectedCaptureFrameRate(&state)==kDetectGameFpsChoice,
        "switching to CMAA2 restores the previous auto-detect choice");
    const auto sdrRow=SendMessageW(state.pixelFormatCombo,CB_GETCURSEL,0,0);
    state.pixelFormats.push_back({VideoPixelFormat::P010,30});
    const auto hdrRow=SendMessageW(state.pixelFormatCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"P010"));
    SendMessageW(state.pixelFormatCombo,CB_SETITEMDATA,hdrRow,static_cast<LPARAM>(VideoPixelFormat::P010));
    SendMessageW(state.pixelFormatCombo,CB_SETCURSEL,hdrRow,0);
    Require(SelectedPixelFormat(&state)==VideoPixelFormat::P010,"select the synthetic HDR format");
    refresh();
    auto hdrSettings=staged;
    hdrSettings.pixelFormat=VideoPixelFormat::P010;
    ApplyCaptureFrameRateSelection(state,hdrSettings);
    Require(SelectedCaptureFrameRate(&state)==llcv::settings::kVsrAutoCaptureRate &&
            SettingsCanStart(&state) && hdrSettings.detectGameFrameRate && hdrSettings.videoFrameRate==120,
        "HDR with only 30 Hz available starts without forgetting the SDR detection preference");
    state.pixelFormats.push_back({VideoPixelFormat::P010,60});
    refresh();
    Require(SelectedCaptureFrameRate(&state)==kDetectGameFpsChoice && SettingsCanStart(&state),
        "HDR restores detection when 60 Hz becomes available");
    state.pixelFormats.pop_back();
    state.pixelFormats.pop_back();
    SendMessageW(state.pixelFormatCombo,CB_DELETESTRING,hdrRow,0);
    SendMessageW(state.pixelFormatCombo,CB_SETCURSEL,sdrRow,0);
    refresh();
    Require(SelectedCaptureFrameRate(&state)==kDetectGameFpsChoice,
        "returning to SDR restores FPS detection");
#endif
    chooseRate(120); selectUpscaler(2); chooseRate(30); selectUpscaler(1);
    Require(SelectedCaptureFrameRate(&state)==120,
        "an explicit VSR rate does not replace the normal rate");
    selectUpscaler(2);
    Require(SelectedCaptureFrameRate(&state)==30,"reselecting VSR restores its own draft");
    selectUpscaler(1);
    chooseRate(120); selectUpscaler(2);
    state.pixelFormats={{VideoPixelFormat::Nv12,120},{VideoPixelFormat::Nv12,50}};
    refresh();
    Require(offeredRates()==std::vector<int>{llcv::settings::kVsrAutoCaptureRate,50,llcv::settings::kForced40Fps,llcv::settings::kForced30Fps} &&
            SelectedCaptureFrameRate(&state)==50 &&
            SettingsCanStart(&state), "VSR falls back to the highest supported rate below 60");
    staged.vsrCaptureFrameRate=60;
    Require(ApplyCaptureFrameRateSelection(state,staged)==50 && staged.vsrCaptureFrameRate==30,
        "temporarily missing VSR draft stays preferred, while this session uses the visible fallback");
    state.vsrFrameRateDraft.reset();
    const int originalVsrRate=g_settings.vsrCaptureFrameRate;
    g_settings.vsrCaptureFrameRate=30;
    refresh();
    Require(ApplyCaptureFrameRateSelection(state,staged)==50 && staged.vsrCaptureFrameRate==30,
        "temporarily missing saved VSR rate is not overwritten by the visible fallback");
    wchar_t rateStatus[128]{};
    GetWindowTextW(state.unlistedFpsStatus,rateStatus,ARRAYSIZE(rateStatus));
    Require(std::wstring_view(rateStatus).find(L"30")!=std::wstring_view::npos &&
            std::wstring_view(rateStatus).find(L"50")!=std::wstring_view::npos,
        "VSR fallback hint distinguishes the saved rate from the current session rate");
    state.pixelFormats.push_back({VideoPixelFormat::Nv12,30});
    refresh();
    Require(SelectedCaptureFrameRate(&state)==30 && ApplyCaptureFrameRateSelection(state,staged)==0 &&
            staged.vsrCaptureFrameRate==30, "returning to a supported format restores the preferred VSR rate");
    g_settings.vsrCaptureFrameRate=originalVsrRate;
    state.pixelFormats={{VideoPixelFormat::Nv12,120}}; refresh();
    Require(SelectedCaptureFrameRate(&state)==0 && !SettingsCanStart(&state) &&
            !IsWindowEnabled(state.startButton), "VSR cannot start in a high-rate-only mode");
    llcv::settings_ui::FitSettingsClientArea(&state, SIZE{480, 520}, 96);
    state.compactReveal=state.upscalerCombo;
    UpdateAdvancedControlVisibility(&state);
    requireCompactWarning();
    wchar_t blockedVsr[128]{};
    GetWindowTextW(state.unlistedFpsStatus,blockedVsr,ARRAYSIZE(blockedVsr));
    Require(llcv::settings_ui::SettingsControlOnCurrentPage(state.upscalerCombo) &&
            std::wstring_view(blockedVsr).find(L"VSR")!=std::wstring_view::npos,
            "VSR explains its blocked 120-only input on the upscaling page");
    selectTab(SettingsTab::Audio);
    requireCompactWarning();
    selectTab(SettingsTab::VideoWindow);
    llcv::settings_ui::FitSettingsClientArea(&state, SIZE{1000, 650}, 96);
    UpdateAdvancedControlVisibility(&state);
    g_settings.vsrCaptureFrameRate=llcv::settings::kVsrAutoCaptureRate;
    refresh();
    Require(SelectedCaptureFrameRate(&state)==0 && !SettingsCanStart(&state) &&
            offeredRates()==std::vector<int>{llcv::settings::kForced40Fps,llcv::settings::kForced30Fps,0},
        "capped Auto never chooses a forced rate implicitly");
    for (const int choice : {llcv::settings::kForced30Fps,llcv::settings::kForced40Fps}) {
        chooseRate(choice);
        Require(SettingsCanStart(&state) && ApplyCaptureFrameRateSelection(state,staged)==0 &&
                staged.vsrCaptureFrameRate==choice && staged.videoFrameRate==120 &&
                !staged.capture40Fps && !staged.allowUnlistedFps,
            "VSR saves a deliberate forced choice independently of ordinary capture");
    }
    g_settings.vsrCaptureFrameRate=originalVsrRate;
    state.vsrFrameRateDraft.reset();
    selectUpscaler(1);
    Require(SelectedCaptureFrameRate(&state)==120 && SettingsCanStart(&state),
        "clearing VSR recovers the high-rate-only mode");
    state.displayResolutionCombo = child(L"COMBOBOX", CBS_DROPDOWNLIST, IDC_SETTINGS_DISPLAY_RESOLUTION);
    for (const auto& preset : kVideoPresets)
        SendMessageW(state.displayResolutionCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(preset.label));
    const auto matchRow = SendMessageW(state.displayResolutionCombo, CB_ADDSTRING, 0,
        reinterpret_cast<LPARAM>(L"Match capture"));
    SendMessageW(state.displayResolutionCombo, CB_SETITEMDATA, matchRow, llcv::settings_ui::kDisplayMatchCaptureItem);
    if (!state.vsrStatus) state.vsrStatus = child(L"STATIC", SS_LEFT, 0);
    const auto selectDisplay = [&](LRESULT item) {
        SendMessageW(state.displayResolutionCombo, CB_SETCURSEL, item, 0);
        SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(IDC_SETTINGS_DISPLAY_RESOLUTION, CBN_SELCHANGE), 0);
    };
    selectDisplay(matchRow);
    selectUpscaler(2);
    Require(!SettingsCanStart(&state), "matching capture still requires a VSR-compatible rate");
    selectDisplay(0);
    wchar_t vsrStatus[128]{};
    GetWindowTextW(state.vsrStatus, vsrStatus, ARRAYSIZE(vsrStatus));
    Require(state.vsrOutputDownscales && SelectedCaptureFrameRate(&state) == 120 &&
            SettingsCanStart(&state) && SendMessageW(state.upscalerCombo, CB_GETCURSEL, 0, 0) == 2 &&
            std::wstring_view(vsrStatus).find(state.english ? L"VSR skipped" : L"표시 해상도가 캡처보다 작아") !=
                std::wstring_view::npos,
        "downscale retains VSR selection, explains the bypass and restores the normal high rate");
    state.pixelFormats={{VideoPixelFormat::Nv12,120},{VideoPixelFormat::Nv12,60}};
    selectDisplay(matchRow);
    Require(!state.vsrOutputDownscales && SelectedCaptureFrameRate(&state) == 60 && SettingsCanStart(&state),
        "matching capture again reapplies the VSR rate limit without a probe");
    chooseRate(llcv::settings::kVsrAutoCaptureRate);
    selectDisplay(0);
    Require(!state.frameRateBeforeVsrLimit && SelectedCaptureFrameRate(&state)==120 &&
            IsWindowEnabled(state.startButton) && ApplyCaptureFrameRateSelection(state,staged)==0 &&
            staged.videoFrameRate==120 && !staged.detectGameFrameRate,
        "downscaling cannot save the VSR-only capped Auto sentinel as an ordinary FPS");
    selectDisplay(matchRow);
    Require(state.frameRateBeforeVsrLimit==120 &&
            SelectedCaptureFrameRate(&state)==llcv::settings::kVsrAutoCaptureRate &&
            IsWindowEnabled(state.startButton) && ApplyCaptureFrameRateSelection(state,staged)==0 &&
            staged.videoFrameRate==120 && staged.vsrCaptureFrameRate==llcv::settings::kVsrAutoCaptureRate,
        "resuming VSR keeps its own rate and the non-VSR rate independent");
    chooseRate(60);
    state.vsrGpuUnavailable=true;
    refresh();
    Require(SelectedCaptureFrameRate(&state)==120 &&
            SendMessageW(state.upscalerCombo,CB_GETCURSEL,0,0)==2 && SettingsCanStart(&state),
        "temporary GPU fallback restores normal FPS without discarding selected VSR");
    state.vsrGpuUnavailable=false;
    refresh();
    Require(SelectedCaptureFrameRate(&state)==60 &&
            SendMessageW(state.upscalerCombo,CB_GETCURSEL,0,0)==2 && SettingsCanStart(&state),
        "returning to NVIDIA restores VSR rate controls without reselecting VSR");
    selectUpscaler(1);
    Require(SelectedCaptureFrameRate(&state) == 120, "leaving VSR still restores the original rate");
    state.vsrGpuUnavailable=true;
    selectUpscaler(2);
    Require(SendMessageW(state.upscalerCombo,CB_GETCURSEL,0,0)==1,
        "a new VSR request on a non-NVIDIA GPU retains the existing CMAA2 selection");
    state.vsrGpuUnavailable=false;
    refresh(); chooseRate(60);
#ifdef LLCV_INTERPOLATION_RELEASE
    state.playbackGpuCombo=child(L"COMBOBOX",CBS_DROPDOWNLIST,IDC_SETTINGS_PLAYBACK_GPU);
    state.displayMonitorCombo=child(L"COMBOBOX",CBS_DROPDOWNLIST,IDC_SETTINGS_DISPLAY_MONITOR);
    state.vfgDownloadButton=child(L"BUTTON",BS_PUSHBUTTON,llcv::settings_ui::control_id::IDC_SETTINGS_VFG_DOWNLOAD);
    state.vfgGpuSupported=false;
    state.vfgOtherCompatibleGpu=true;
#ifdef LLCV_RIFE_VULKAN_BUNDLED
    state.interpolationMethod=llcv::settings::InterpolationMethod::NvidiaVfg;
#endif
    for (SIZE area : {SIZE{1000,650},SIZE{620,325}}) {
        llcv::settings_ui::FitSettingsClientArea(&state,area,96);
        for (bool exclusive : {false,true}) {
            SendMessageW(state.presentationCombo,CB_SETCURSEL,exclusive?3:0,0);
            selectTab(SettingsTab::Interpolation);
            SendMessageW(hwnd, WM_COMMAND,
                MAKEWPARAM(llcv::settings_ui::control_id::IDC_SETTINGS_VFG_DOWNLOAD,BN_CLICKED),
                reinterpret_cast<LPARAM>(state.vfgDownloadButton));
            const HWND target=exclusive?state.displayMonitorCombo:state.playbackGpuCombo;
            Require(state.activeTab==SettingsTab::VideoWindow && !state.compactReveal &&
                llcv::settings_ui::SettingsControlOnCurrentPage(target) &&
                (GetWindowLongPtrW(target,GWL_STYLE)&WS_VISIBLE) && IsWindowEnabled(target),
                "VFG GPU switch navigates to the effective LLCV selector even on a continuation page");
        }
    }
    state.vfgGpuSupported=true;
    state.vfgOtherCompatibleGpu=false;
    SendMessageW(state.presentationCombo,CB_SETCURSEL,0,0);
    llcv::settings_ui::FitSettingsClientArea(&state,SIZE{1000,650},96);
    UpdateAdvancedControlVisibility(&state);
#endif
#ifdef LLCV_RIFE_VULKAN_BUNDLED
    SendMessageW(state.presentationCombo, CB_SETCURSEL, 0, 0);
    state.rifeCaptureFps = child(L"COMBOBOX", llcv::settings_ui::kSettingsDropdownStyle,
                                 IDC_SETTINGS_RIFE_CAPTURE_FPS);
    SetWindowPos(state.rifeCaptureFps,nullptr,0,0,420,200,SWP_NOZORDER|SWP_NOACTIVATE);
    SendMessageW(state.rifeCaptureFps,CB_SETITEMHEIGHT,0,20);
    SendMessageW(state.rifeCaptureFps,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),20);
    state.interpolationMethod = llcv::settings::InterpolationMethod::RifeVulkan;
    state.interpolationEnabled = true;
    state.pixelFormats = {{VideoPixelFormat::Nv12, 120}, {VideoPixelFormat::Nv12, 60},
                          {VideoPixelFormat::Nv12, 30}, {VideoPixelFormat::Yuy2, 40}};
    PopulateFrameRateCombo(&state);
    Require(SendMessageW(state.rifeCaptureFps, CB_GETCOUNT, 0, 0) == 5 &&
            SendMessageW(state.rifeCaptureFps, CB_GETITEMDATA, 1, 0) == llcv::interpolation::kRifeAutoContentRate &&
            SendMessageW(state.rifeCaptureFps, CB_GETITEMDATA, 3, 0) == 30 &&
            SendMessageW(state.rifeCaptureFps, CB_GETITEMDATA, 4, 0) == llcv::settings::kForced40Fps,
        "RIFE FPS list omits high rates and rates from unselected formats");
    wchar_t rifeAutoDetectLabel[96]{};
    SendMessageW(state.rifeCaptureFps,CB_GETLBTEXT,1,reinterpret_cast<LPARAM>(rifeAutoDetectLabel));
    Require(std::wstring_view(rifeAutoDetectLabel)==(state.english?L"Auto-detect FPS":L"FPS 자동 인식"),
        "RIFE uses the shared auto-detect label without a refresh-rate suffix");
    g_settings.videoFrameRate=30;
    selectUpscaler(2);
    Require(SelectedCaptureFrameRate(&state)==60 && SelectedComboItemValue(state.rifeCaptureFps)==30 &&
            state.rifeCaptureFrameRate==-1 && llcv::interpolation::RifeCaptureRate(g_settings)==30,
        "RIFE inherits the original capture rate rather than a hidden VSR rate");
    g_settings.videoFrameRate=60;
    selectUpscaler(1);
    const auto previewRife30 = [&] {
        SendMessageW(state.rifeCaptureFps,CB_SHOWDROPDOWN,TRUE,0);
        SendMessageW(state.rifeCaptureFps,WM_KEYDOWN,VK_DOWN,1);
        Require(state.rifeFrameRateBeforeDropdown==60 && SelectedComboItemValue(state.rifeCaptureFps)==30 &&
                state.rifeCaptureFrameRate==-1,
            "previewing 30 fps in the RIFE list does not overwrite its inherited preference");
    };
    previewRife30();
    SendMessageW(state.rifeCaptureFps,WM_KEYDOWN,VK_ESCAPE,1);
    Require(!state.rifeFrameRateBeforeDropdown && SelectedComboItemValue(state.rifeCaptureFps)==60 &&
            state.rifeCaptureFrameRate==-1,
        "Escape restores the RIFE selection without turning inheritance into an explicit choice");
    previewRife30();
    PopulateFrameRateCombo(&state);
    Require(!state.rifeFrameRateBeforeDropdown && !SendMessageW(state.rifeCaptureFps,CB_GETDROPPEDSTATE,0,0) &&
            SelectedComboItemValue(state.rifeCaptureFps)==60 && state.rifeCaptureFrameRate==-1,
        "a capability refresh cancels an open RIFE preview before replacing the rate list");
    SendMessageW(state.rifeCaptureFps,CB_SHOWDROPDOWN,TRUE,0);
    SendMessageW(state.rifeCaptureFps,WM_KEYDOWN,VK_UP,1);
    SendMessageW(state.rifeCaptureFps,WM_KEYDOWN,VK_RETURN,1);
    Require(state.rifeCaptureFrameRate == llcv::interpolation::kRifeAutoContentRate &&
            SelectedCaptureFrameRate(&state) == 60 && g_settings.rifeCaptureFrameRate == -1,
        "selecting RIFE auto-detect changes only its draft, not the ordinary capture setting");
    SendMessageW(state.rifeCaptureFps,CB_SHOWDROPDOWN,TRUE,0);
    SendMessageW(state.rifeCaptureFps,WM_KEYDOWN,VK_END,1);
    SendMessageW(state.rifeCaptureFps,WM_KEYDOWN,VK_RETURN,1);
    Require(state.rifeCaptureFrameRate == llcv::settings::kForced40Fps && SelectedCaptureFrameRate(&state) == 60 &&
            g_settings.rifeCaptureFrameRate == -1,
        "editing RIFE FPS leaves the ordinary picker and the saved profile untouched");
    g_settings.rifeCaptureFrameRate = state.rifeCaptureFrameRate;
    const bool savedRifeOverride = g_rifeCaptureOverride.exchange(true);
    Require(std::wstring_view(CaptureRateRetryHint(false)).find(L"영상 → 프레임")!=std::wstring_view::npos &&
        std::wstring_view(CaptureRateRetryHint(true)).find(L"Video → Frame rate")!=std::wstring_view::npos,
        "RIFE startup error points to the video rate picker");
#ifdef LLCV_INTERPOLATION_RELEASE
    state.activeTab=SettingsTab::Interpolation;
    state.pageSubtitle=child(L"STATIC",SS_LEFT,0);
    for (const bool english:{false,true}) {
        state.english=english;
        llcv::settings_ui::RefreshSettingsPageHeader(&state);
        wchar_t subtitle[128]{};
        GetWindowTextW(state.pageSubtitle,subtitle,ARRAYSIZE(subtitle));
        Require(std::wstring_view(subtitle).find(L"VFG")==std::wstring_view::npos &&
            std::wstring_view(subtitle).find(english?L"interpolation":L"프레임 보간")!=std::wstring_view::npos,
            "the frame interpolation heading describes both RIFE and VFG");
    }
#endif
    Require(RequestedVideoFrameRate() == 40 && RequestsExactCaptureRate() && AllowsUnlistedCaptureRate(),
        "playback requests the selected RIFE forced FPS exactly");
    g_rifeCaptureOverride.store(false);
    Require(RequestedVideoFrameRate() == 60 && RequestsExactCaptureRate(),
        "leaving RIFE restores the original exact rate");
    g_settings.vfgEnabled=true;
    g_settings.interpolationMethod=llcv::settings::InterpolationMethod::RifeVulkan;
    g_settings.rifeCaptureFrameRate=llcv::interpolation::kRifeAutoContentRate;
    g_settings.presentationMode=PresentationMode::VSync;
    g_settings.pixelFormat=VideoPixelFormat::Nv12;
    Require(ConnectedContentRate(VideoPixelFormat::Nv12,60)==0 &&
            ConnectedContentRate(VideoPixelFormat::Nv12,30)==0,
        "a hidden RIFE auto choice cannot override manual capture in VSync");
    g_settings.presentationMode=PresentationMode::AllowTearing;
    g_settings.pixelFormat=VideoPixelFormat::P010;
    Require(ConnectedContentRate(VideoPixelFormat::P010,60)==0,
        "a hidden RIFE auto choice cannot activate content detection on HDR");
    g_settings.pixelFormat=VideoPixelFormat::Nv12;
    Require(ConnectedContentRate(VideoPixelFormat::Nv12,60)==0,
        "falling back from temporary FHD to a fixed native rate disables RIFE auto detection");
    g_rifeCaptureOverride.store(true);
    Require(ConnectedContentRate(VideoPixelFormat::Nv12,60)==60,
        "the same RIFE auto preference remains available for the next supported FHD input");
    g_rifeCaptureOverride.store(savedRifeOverride);
#ifdef LLCV_INTERPOLATION_RELEASE
    state.activeTab=SettingsTab::Interpolation;
    state.vfgGpuSupported=true;
    const auto makeInterpolationPicker = [&](int id) {
        const auto combo=child(L"COMBOBOX",llcv::settings_ui::kSettingsDropdownStyle,id);
        SetWindowPos(combo,nullptr,0,0,420,200,SWP_NOZORDER|SWP_NOACTIVATE);
        SendMessageW(combo,CB_SETITEMHEIGHT,0,20);
        SendMessageW(combo,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),20);
        return combo;
    };
    state.interpolationProviderCombo=makeInterpolationPicker(llcv::rife_test::ProviderCommand);
    for (const auto* name : {L"RIFE Vulkan",L"NVIDIA VFG"})
        SendMessageW(state.interpolationProviderCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
    state.rifeAutoUiCombo=makeInterpolationPicker(llcv::rife_test::AutoUiCommand);
    for (const auto* name : {L"Off",L"Luma",L"Luma and color"})
        SendMessageW(state.rifeAutoUiCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
    state.rifeScaleCombo=makeInterpolationPicker(llcv::rife_test::ScaleCommand);
    state.rifeHudMode=2;
    state.interpolationVfgLow=false;
    using Method=llcv::settings::InterpolationMethod;
    state.interpolationMethod=Method::RifeVulkan;
    llcv::settings_ui::UpdateInterpolationAvailability(&state);
    const auto pick = [&](HWND combo, WPARAM arrow, WPARAM endKey) {
        const auto row=SendMessageW(combo,CB_GETCURSEL,0,0);
        SendMessageW(combo,CB_SHOWDROPDOWN,TRUE,0);
        SendMessageW(combo,WM_KEYDOWN,arrow,1);
        Require(SendMessageW(combo,CB_GETCURSEL,0,0)!=row,"native interpolation list previews another option");
        SendMessageW(combo,WM_KEYDOWN,endKey,1);
        return SendMessageW(combo,CB_GETCURSEL,0,0);
    };
    const bool hudRestored=pick(state.rifeAutoUiCombo,VK_UP,VK_ESCAPE)==2 && state.rifeHudMode==2;
    const bool methodRestored=pick(state.interpolationProviderCombo,VK_DOWN,VK_ESCAPE)==0 &&
        state.interpolationMethod==Method::RifeVulkan;
    state.interpolationMethod=Method::NvidiaVfg;
    llcv::settings_ui::UpdateInterpolationAvailability(&state);
    const bool qualityRestored=pick(state.rifeScaleCombo,VK_UP,VK_ESCAPE)==1 && !state.interpolationVfgLow;
    Require(hudRestored,"Escape restores the HUD protection draft and caption");
    Require(methodRestored,"Escape restores the interpolation provider draft and caption");
    Require(qualityRestored,"Escape restores the VFG quality draft and caption");
    Require(pick(state.rifeScaleCombo,VK_UP,VK_RETURN)==0 && state.interpolationVfgLow,
        "Enter applies VFG quality");
    Require(pick(state.interpolationProviderCombo,VK_UP,VK_RETURN)==0 &&
            state.interpolationMethod==Method::RifeVulkan,"Enter applies the RIFE provider");
    Require(pick(state.rifeAutoUiCombo,VK_UP,VK_RETURN)==1 && state.rifeHudMode==1,
        "Enter applies HUD protection");
    SendMessageW(state.rifeAutoUiCombo,WM_KEYDOWN,VK_DOWN,1);
    Require(SendMessageW(state.rifeAutoUiCombo,CB_GETCURSEL,0,0)==2 && state.rifeHudMode==2,
        "a closed interpolation picker still accepts a keyboard arrow immediately");
#endif
#endif
    state.videoModeCache.reset();
    DestroyWindow(hwnd); UnregisterClassW(wc.lpszClassName, wc.hInstance);
    g_settings = saved; g_suppressSettingsSave = savedSuppress;
    std::puts("Explicit capture FPS: preservation, invalid-choice gate, opt-in, format availability and Auto passed.");
}

#ifdef LLCV_RECORDING
static void TestOrdinarySettingsRecordingNavigation() {
    const auto saved = g_settings;
    const bool savedSuppress = g_suppressSettingsSave;
    const int savedRequestedTab = g_requestedSettingsTab;
    const auto savedRecordingOptions = llcv::recording::sessionOptions;
    const bool savedRestart = g_restartToSettings.load();
    g_suppressSettingsSave = true;
    g_requestedSettingsTab = -1;
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = SettingsControllerTestProc;
    wc.lpszClassName = L"LLCV_SETTINGS_RECORDING_NAVIGATION_TEST";
    Require(RegisterClassW(&wc) != 0, "register recording navigation fixture");
    wchar_t temporary[MAX_PATH]{};
    Require(GetTempPathW(ARRAYSIZE(temporary), temporary) != 0, "recording fixture storage path");
    for (const bool audioOnly : {false, true}) {
        g_settings = {};
        g_settings.audioOnly = audioOnly;
        g_settings.shortcuts[static_cast<size_t>(keys::Action::Settings)] = keys::Ctrl | 'K';
        const auto originalTab = audioOnly ? SettingsTab::Audio : SettingsTab::VideoWindow;
        SettingsDialogState state;
        state.activeTab = originalTab;
        // Supply completed capabilities: navigation must not launch a real encoder probe.
        state.recordingProbePending = false;
        state.recordingCapabilities[0] = {true, true, {{L"Fixture", L"test"}}, {true, true}, {true, true}};
        state.recordingOptions.folder = temporary;
        state.recordingOptions.maxHeight = 720;
        state.recordingOptions.maxFps = 30;
        HWND hwnd = CreateWindowW(wc.lpszClassName, L"Hidden recording navigation fixture", WS_POPUP,
            -32000, -32000, 1000, 650, nullptr, nullptr, wc.hInstance, &state);
        Require(hwnd != nullptr && !IsWindowVisible(hwnd), "ordinary settings fixture remains hidden");
        const llcv::settings_ui::SettingsControlInitialValues initial{
            g_settings, false, false, kAppVersionLabel, VideoPreset::R1920x1080,
            {}, {}, kVideoPresets, kPcmQueueOptionsMs, {}};
        const llcv::settings_ui::SettingsControlPopulation population{
            &state, [](void*) {}, [](void*) {}, [](void*) {}};
        llcv::settings_ui::CreateSettingsDialogControls(&state, hwnd, wc.hInstance, initial, population);
        llcv::settings_ui::CreateRecordingSettings(&state, hwnd);
        // Unaccepted edits on both the ordinary pages and the shortcut page
        // must survive opening Recording without saving or recreating the HWND.
        SendMessageW(state.videoCombo, CB_SETCURSEL, 2, 0);
        SendMessageW(state.pcmQueueCombo, CB_SETCURSEL, 1, 0);
        SendMessageW(state.pixelCheck, BM_SETCHECK, BST_UNCHECKED, 0);
        state.shortcutBindings[static_cast<size_t>(keys::Action::Settings)] = keys::Ctrl | 'J';
        llcv::settings_ui::RefreshShortcutCaptions(&state);
        const auto editedBindings = state.shortcutBindings;
        auto expectedOptions = state.recordingOptions;
        const auto selectTab = [&](SettingsTab tab) {
            SendMessageW(state.tabControl, LB_SETCURSEL,
                llcv::settings_ui::SettingsNavigationIndex(tab), 0);
            SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(IDC_SETTINGS_TAB, LBN_SELCHANGE),
                reinterpret_cast<LPARAM>(state.tabControl));
            Require(IsWindow(hwnd) && !IsWindowVisible(hwnd) && state.activeTab == tab && !state.recordingLive,
                "ordinary settings navigate in the same hidden non-live dialog");
            Require(state.recordingOptions == expectedOptions && state.shortcutBindings == editedBindings &&
                    SendMessageW(state.videoCombo, CB_GETCURSEL, 0, 0) == 2 &&
                    SendMessageW(state.pcmQueueCombo, CB_GETCURSEL, 0, 0) == 1 &&
                    SendMessageW(state.pixelCheck, BM_GETCHECK, 0, 0) == BST_UNCHECKED,
                "recording navigation preserves all pending recording/playback/shortcut edits");
            Require(g_requestedSettingsTab == -1 && g_restartToSettings.load() == savedRestart,
                "ordinary tab selection does not request a process restart");
        };
        selectTab(SettingsTab::Recording);
        Require(IsWindowEnabled(state.recVolume) && !llcv::settings_ui::CanToggleRecordingSettings(&state),
            "ordinary recording tab permits options without becoming live recording controls");
        // Exercise the real recording control command, not just the state model.
        SendMessageW(state.recVolume, CB_SETCURSEL, 6, 0);
        SendMessageW(hwnd, WM_COMMAND,
            MAKEWPARAM(llcv::settings_ui::kRecordingVolume, CBN_SELCHANGE),
            reinterpret_cast<LPARAM>(state.recVolume));
        expectedOptions.audioVolumePercent = 60;
        Require(state.recordingOptions == expectedOptions, "recording option is editable through the settings tab");
        selectTab(originalTab);
        selectTab(SettingsTab::Recording);
        Require(SendMessageW(state.recVolume, CB_GETCURSEL, 0, 0) == 6,
            "recording volume selection survives leaving and reopening its tab");
        selectTab(originalTab);
        wchar_t shortcutCaption[64]{};
        GetWindowTextW(state.guideKeys[static_cast<size_t>(keys::Action::Settings)], shortcutCaption, ARRAYSIZE(shortcutCaption));
        Require(std::wstring(shortcutCaption) == L"Ctrl+J" &&
                g_settings.shortcuts[static_cast<size_t>(keys::Action::Settings)] == (keys::Ctrl | 'K') &&
                llcv::recording::sessionOptions == savedRecordingOptions,
            "tab navigation retains the edited shortcut caption without committing settings");
        Require(!state.recordingProbe && !state.videoModeCache && !state.captureAudioProbeCache &&
                !state.sharedProbeCache && !state.inventoryCache && !state.exclusiveScanRunning,
            "fixture tab navigation uses supplied capabilities and never opens hardware");
        DestroyWindow(hwnd);
    }
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    g_settings = saved;
    g_suppressSettingsSave = savedSuppress;
    g_requestedSettingsTab = savedRequestedTab;
    std::puts("Settings navigation: Video/Audio to Recording round trips preserve pending options and shortcuts without a live viewer.");
}
#endif

static void TestSettingsShortcutStatusRefresh() {
#ifdef LLCV_RECORDING
    TestOrdinarySettingsRecordingNavigation();
#endif
    const auto saved=g_settings;
    const bool savedSuppress=g_suppressSettingsSave;
    g_suppressSettingsSave=true;
    WNDCLASSW wc{}; wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpfnWndProc=SettingsControllerTestProc; wc.lpszClassName=L"LLCV_SHORTCUT_STATUS_TEST";
    Require(RegisterClassW(&wc)!=0,"register shortcut status fixture");
    SettingsDialogState state; state.asioAvailable=true;
    HWND hwnd=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,wc.lpszClassName,L"Shortcut status fixture",
        WS_POPUP|WS_VISIBLE,-32000,-32000,800,600,nullptr,nullptr,wc.hInstance,&state);
    Require(hwnd!=nullptr,"shortcut status owner");
    const auto child=[&](const wchar_t* name,DWORD style) {
        HWND value=CreateWindowW(name,L"",WS_CHILD|WS_VISIBLE|style,0,0,350,40,hwnd,nullptr,wc.hInstance,nullptr);
        Require(value!=nullptr,"shortcut status control"); return value;
    };
    state.audioCombo=child(L"COMBOBOX",CBS_DROPDOWNLIST);
    for(const auto* mode:{L"Shared",L"Exclusive",L"ASIO"}) SendMessageW(state.audioCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(mode));
    SendMessageW(state.audioCombo,CB_SETCURSEL,0,0);
    state.captureAudioFormatCombo=child(L"COMBOBOX",CBS_DROPDOWNLIST);
    for(const auto* format:{L"Stereo",L"5.1"})
        SendMessageW(state.captureAudioFormatCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(format));
    SendMessageW(state.captureAudioFormatCombo,CB_SETCURSEL,1,0);
    state.audioStatus=child(L"STATIC",SS_LEFT);
    state.guideVideoHint=child(L"STATIC",SS_LEFT);
    for(auto& key:state.guideKeys) key=child(L"BUTTON",BS_PUSHBUTTON);
    const auto text=[&] { wchar_t value[512]{}; GetWindowTextW(state.audioStatus,value,512); return std::wstring(value); };
    const auto edit=[&](UINT key) {
        llcv::settings_ui::BeginShortcutEdit(&state,static_cast<size_t>(keys::Action::Diagnostics));
        MSG input{}; input.hwnd=GetFocus(); input.message=WM_KEYDOWN; input.wParam=key;
        Require(ProcessSettingsShortcutEdit(&state,input,keys::Ctrl),"controller consumes shortcut assignment");
        input.message=WM_KEYUP;
        Require(ProcessSettingsShortcutEdit(&state,input,0),"controller consumes assignment key release");
    };
    UpdateAudioClient3Status(&state);
    Require(text().find(L"Tab")!=std::wstring::npos,"5.1 starts with default diagnostic key");
    edit('D');
    Require(text().find(L"Ctrl+D")!=std::wstring::npos && text().find(L"Tab")==std::wstring::npos,
        "5.1 diagnostic hint updates immediately on assignment");
    SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(IDC_SETTINGS_SHORTCUT_RESET,BN_CLICKED),0);
    Require(state.shortcutBindings==keys::Defaults && text().find(L"Tab")!=std::wstring::npos &&
        text().find(L"Ctrl+D")==std::wstring::npos,"reset updates both binding and 5.1 hint");
    for(int mode:{1,2,0}) {
        SendMessageW(state.audioCombo,CB_SETCURSEL,mode,0);
        SendMessageW(state.captureAudioFormatCombo,CB_SETCURSEL,0,0);
        SetWindowTextW(state.audioStatus,L"Exclusive result must survive");
        UpdateAudioClient3Status(&state);
        const auto previous=text();
        edit('K');
        Require(text()==previous,"shortcut update preserves non-5.1 and Exclusive status");
        SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(IDC_SETTINGS_SHORTCUT_RESET,BN_CLICKED),0);
        Require(text()==previous,"shortcut reset preserves non-5.1 and Exclusive status");
    }
    Require(!state.sharedProbeCache && !state.exclusiveScanRunning,"editing never starts hardware probes");
    DestroyWindow(hwnd); UnregisterClassW(wc.lpszClassName,wc.hInstance);
    g_settings=saved; g_suppressSettingsSave=savedSuppress;
    std::puts("Shortcut status: immediate edit/reset refresh and preserved audio modes passed.");
}

static void TestSettingsBufferModeTransitions() {
    const auto saved = g_settings;
    const bool savedSuppress = g_suppressSettingsSave;
    const bool savedFallback = g_exclusiveStartupFallback;
    g_suppressSettingsSave = true;
    g_settings.audioMode = AudioMode::WasapiExclusive;
    g_settings.audioOnly = true;
    g_settings.wasapiBufferMs = 20;
    g_settings.wasapiSharedPeriodFrames = 960;
    g_settings.audioOutputDeviceId = L"buffer-fixture";
    g_settings.asioDriverName = L"Buffer fixture ASIO";
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = SettingsControllerTestProc;
    wc.lpszClassName = L"LLCV_SETTINGS_BUFFER_TEST";
    Require(RegisterClassW(&wc) != 0, "register buffer fixture");
    SettingsDialogState state;
    state.activeTab = SettingsTab::Audio;
    state.asioAvailable = true;
    state.asioDrivers = {{0, "Buffer fixture ASIO"}};
    state.audioEndpoints = {{L"buffer-fixture", L"Buffer fixture", true}};
    state.exclusiveEndpointResults.resize(1);
    state.exclusiveEndpointResults[0].state = ExclusiveEndpointState::Supported;
    state.exclusiveEndpointResults[0].recommendedBufferMs = 5;
    state.exclusiveScanCompleted = 1;
    state.probeReady = true;
    state.appliedSharedEndpoint = L"buffer-fixture";
    state.probe = {true, S_OK, 480, 48, 96, 1920, 0.0};
    state.selectedBufferMs = 20;
    state.selectedSharedPeriodFrames = 960;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Hidden buffer fixture", WS_POPUP,
        -32000, -32000, 1000, 650, nullptr, nullptr, wc.hInstance, &state);
    Require(hwnd != nullptr, "create buffer fixture");
    const llcv::settings_ui::SettingsControlInitialValues initial{
        g_settings, false, true, kAppVersionLabel, VideoPreset::R1920x1080,
        {}, {}, kVideoPresets, kPcmQueueOptionsMs, {}};
    const llcv::settings_ui::SettingsControlPopulation population{
        &state, [](void* s) { PopulateAudioOutputCombo(static_cast<SettingsDialogState*>(s)); },
        [](void* s) { PopulateSettingsBufferCombo(static_cast<SettingsDialogState*>(s)); },
        [](void*) {}};
    llcv::settings_ui::CreateSettingsDialogControls(&state, hwnd, wc.hInstance, initial, population);
    auto mode = [&](int selection) {
        SendMessageW(state.audioCombo, CB_SETCURSEL, selection, 0);
        SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(IDC_SETTINGS_AUDIO, CBN_SELCHANGE), 0);
    };
    auto displayedBuffer = [&] {
        const LRESULT row = SendMessageW(state.bufferCombo, CB_GETCURSEL, 0, 0);
        return SendMessageW(state.bufferCombo, CB_GETITEMDATA, row, 0);
    };
    auto chooseBuffer = [&](int value) {
        const LRESULT count = SendMessageW(state.bufferCombo, CB_GETCOUNT, 0, 0);
        for (LRESULT row = 0; row < count; ++row) {
            if (SendMessageW(state.bufferCombo, CB_GETITEMDATA, row, 0) != value) continue;
            SendMessageW(state.bufferCombo, CB_SETCURSEL, row, 0);
            SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(IDC_SETTINGS_BUFFER, CBN_SELCHANGE), 0);
            return;
        }
        Require(false, "requested buffer exists in fixture");
    };
    // Both legacy Shared milliseconds and IAudioClient3 frame periods must
    // survive the ASIO explanatory row, without a device query or rescan.
    for (bool sharedLowLatency : {false, true}) {
        state.probe.supported = sharedLowLatency;
        for (int milliseconds : kExclusiveBufferOptionsMs) {
            mode(1);
            chooseBuffer(milliseconds);
            mode(2);
            Require(!IsWindowEnabled(state.bufferCombo), "ASIO buffer is informational only");
            RememberCurrentBufferChoice(&state); // Also used when accepting ASIO.
            Require(state.selectedBufferMs == milliseconds && state.selectedSharedPeriodFrames == 960,
                "ASIO placeholder must not overwrite either saved WASAPI buffer");
            mode(1);
            Require(state.selectedBufferMs == milliseconds && displayedBuffer() == milliseconds &&
                    IsWindowEnabled(state.startButton),
                "Exclusive buffer and enabled Start survive an ASIO round trip");
            mode(0);
            const LRESULT sharedChoice = sharedLowLatency ? 960 : milliseconds;
            Require(displayedBuffer() == sharedChoice, "Shared uses its own buffer units");
            mode(2);
            mode(0);
            Require(displayedBuffer() == sharedChoice && state.selectedBufferMs == milliseconds &&
                    state.selectedSharedPeriodFrames == 960 && IsWindowEnabled(state.startButton),
                "Shared buffer survives ASIO with and without IAudioClient3");
        }
    }
    mode(1);
    chooseBuffer(30);
    state.exclusiveEndpointResults[0].recommendedBufferMs = 10;
    mode(2);
    mode(1);
    Require(displayedBuffer() == 30 && HasExclusiveVerificationForSelection(&state) &&
            IsWindowEnabled(state.startButton),
        "returning from ASIO retains a buffer above the verified Exclusive minimum");
    // Start can be disabled by audio even with a valid input on another tab.
    const auto audioWarningVisible = [&] {
        return (GetWindowLongPtrW(state.startAudioWarning,GWL_STYLE)&WS_VISIBLE)!=0;
    };
    for (const SIZE client : {SIZE{1000,650}, SIZE{480,520}}) {
        llcv::settings_ui::FitSettingsClientArea(&state,client,96);
        state.activeTab=SettingsTab::GuideDiagnostics;
        LayoutSettingsControls(&state,96);
        state.selectedBufferMs=5;
        UpdateAdvancedControlVisibility(&state);
        UpdateExclusiveVerificationUi(&state);
        wchar_t warning[80]{};
        GetWindowTextW(state.startAudioWarning,warning,ARRAYSIZE(warning));
        RECT warningRect{},startRect{};
        GetWindowRect(state.startAudioWarning,&warningRect);
        GetWindowRect(state.startButton,&startRect);
        Require(!IsWindowEnabled(state.startButton) && audioWarningVisible() &&
                std::wstring_view(warning).find(L"10 ms")!=std::wstring_view::npos &&
                warningRect.right<=startRect.left,
            "blocked Exclusive buffer explains minimum beside Start on a different tab");
        state.selectedBufferMs=30;
        UpdateExclusiveVerificationUi(&state);
        Require(IsWindowEnabled(state.startButton) && !audioWarningVisible(),
            "valid buffer clears the audio warning");
    }
    state.activeTab=SettingsTab::Audio;
    llcv::settings_ui::FitSettingsClientArea(&state,SIZE{1000,650},96);
    LayoutSettingsControls(&state,96);
    mode(2);
    Require(!state.exclusiveScanRunning && !state.sharedProbeCache && !state.captureAudioProbeCache,
        "buffer-only mode changes never start hardware probes");
    state.upscalerCombo=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|CBS_DROPDOWNLIST,
        0,0,200,150,hwnd,nullptr,wc.hInstance,nullptr);
    state.nisSharpnessCombo=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|CBS_DROPDOWNLIST,
        0,0,200,150,hwnd,nullptr,wc.hInstance,nullptr);
    for(const auto* label:{L"Off",L"CMAA2 -> NIS",L"NVIDIA VSR"})
        SendMessageW(state.upscalerCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
    llcv::settings_ui::PopulateNisSharpnessPicker(state.nisSharpnessCombo,25);
    SendMessageW(state.upscalerCombo,CB_SETCURSEL,1,0);
    state.cmaaQualityCombo=CreateWindowW(L"COMBOBOX",L"",WS_CHILD|CBS_DROPDOWNLIST,
        0,0,100,100,hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SETTINGS_CMAA_QUALITY)),wc.hInstance,nullptr);
    SendMessageW(state.cmaaQualityCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"High"));
    SendMessageW(state.cmaaQualityCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Preserve"));
    SendMessageW(state.cmaaQualityCombo,CB_SETCURSEL,1,0);
    SendMessageW(state.preventSleepCheck, BM_SETCHECK, BST_UNCHECKED, 0);
    FinishSettingsDialog(hwnd, &state, true);
    Require(g_settings.cmaaNisEnabled && g_settings.cmaaPreserve && !g_settings.vsrEnabled && g_settings.nisSharpnessPercent==25 &&
        g_settings.preferredUpscaler==llcv::settings::UpscalingMethod::CmaaNis,
        "accepted settings save exclusive upscaler mode and exact sharpness");
    Require(state.accepted && !IsWindow(hwnd) && g_settings.audioMode == AudioMode::Asio &&
            g_settings.wasapiBufferMs == 30 && g_settings.wasapiSharedPeriodFrames == 960,
        "accepting ASIO preserves both WASAPI preferences without saving a zero buffer");
    Require(!g_settings.preventSleep, "accepting settings applies the sleep prevention checkbox");
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    g_settings = saved;
    g_suppressSettingsSave = savedSuppress;
    g_exclusiveStartupFallback = savedFallback;
    std::puts("Settings buffers: all 6 Exclusive values, both Shared APIs, ASIO round trips and acceptance passed.");
}

static void TestSettingsSharedRefreshAcrossModes() {
    const auto saved = g_settings;
    const bool savedSuppress = g_suppressSettingsSave;
    g_suppressSettingsSave = true;
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = SettingsControllerTestProc;
    wc.lpszClassName = L"LLCV_SETTINGS_SHARED_REFRESH_TEST";
    Require(RegisterClassW(&wc) != 0, "register Shared refresh fixture");
    struct Case { int mode; bool automatic; bool changeDefault; };
    for (const auto test : {Case{2, false, false}, Case{2, true, false},
                            Case{2, true, true}, Case{0, false, false}, Case{1, false, false}}) {
        g_settings = {};
        g_settings.audioOnly = true;
        g_settings.audioOutputDeviceId = L"A"; // The dialog may have an unaccepted choice of B.
        g_settings.asioDriverName = L"Refresh fixture ASIO";
        SettingsDialogState state;
        state.activeTab = SettingsTab::Audio;
        state.asioAvailable = true;
        state.asioDrivers = {{0, "Refresh fixture ASIO"}};
        state.audioEndpoints = {{L"A", L"Output A", true}, {L"B", L"Output B", false}};
        state.exclusiveEndpointResults.resize(2);
        for (auto& result : state.exclusiveEndpointResults) {
            result.state = ExclusiveEndpointState::Supported;
            result.recommendedBufferMs = 10;
        }
        state.exclusiveScanCompleted = 2;
        state.selectedBufferMs = 20;
        state.selectedSharedPeriodFrames = 960;
        HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Hidden Shared refresh fixture", WS_POPUP,
            -32000, -32000, 1000, 650, nullptr, nullptr, wc.hInstance, &state);
        Require(hwnd != nullptr, "create Shared refresh fixture");
        const llcv::settings_ui::SettingsControlInitialValues initial{
            g_settings, false, true, kAppVersionLabel, VideoPreset::R1920x1080,
            {}, {}, kVideoPresets, kPcmQueueOptionsMs, {}};
        const llcv::settings_ui::SettingsControlPopulation population{
            &state, [](void* s) { PopulateAudioOutputCombo(static_cast<SettingsDialogState*>(s)); },
            [](void* s) { PopulateSettingsBufferCombo(static_cast<SettingsDialogState*>(s)); },
            [](void*) {}};
        llcv::settings_ui::CreateSettingsDialogControls(&state, hwnd, wc.hInstance, initial, population);
        std::array<std::atomic<unsigned>, 2> queries{};
        std::atomic<unsigned> minimum{48}, inventoryQueries{0};
        state.sharedProbeCache = std::make_unique<llcv::settings_ui::SettingsModeCache<AudioClient3Support>>(
            [&](const auto& key) {
                Require(key.device == L"A" || key.device == L"B", "Shared query uses endpoint identity");
                ++queries[key.device == L"B" ? 1 : 0];
                return AudioClient3Support{true, S_OK, 480, 48, minimum.load(), 1920, 0.0};
            }, [hwnd] { PostMessageW(hwnd, WM_AUDIOCLIENT3_PROBE_COMPLETE, 0, 0); });
        state.inventoryCache = std::make_unique<llcv::settings_ui::SettingsModeCache<SettingsDeviceInventory>>(
            [&, test](const auto&) {
                ++inventoryQueries;
                SettingsDeviceInventory inventory;
                // Reordering must not turn a saved endpoint identity into a list index.
                inventory.audioOutputs = {{L"B", L"Output B", test.changeDefault},
                                         {L"A", L"Output A", !test.changeDefault}};
                return inventory;
            }, [hwnd] { PostMessageW(hwnd, WM_SETTINGS_INVENTORY_READY, 0, 0); });
        state.videoModeCache = std::make_unique<llcv::settings_ui::SettingsModeCache<SettingsVideoModes>>(
            [](const auto&) { return SettingsVideoModes{}; },
            [hwnd] { PostMessageW(hwnd, WM_SETTINGS_VIDEO_MODES_READY, 0, 0); });
        state.captureAudioProbeCache = std::make_unique<llcv::settings_ui::SettingsModeCache<InternalCaptureAudioProbe>>(
            [](const auto&) { return InternalCaptureAudioProbe{}; },
            [hwnd] { PostMessageW(hwnd, WM_CAPTURE_AUDIO_PROBE_COMPLETE, 0, 0); });
        const auto pump = [&](auto done) {
            const auto deadline = GetTickCount64() + 3000;
            while (!done() && GetTickCount64() < deadline) {
                MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT);
                MSG message{};
                while (PeekMessageW(&message, hwnd, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
            }
            Require(done(), "injected refresh work completes without hardware");
        };
        const auto output = [&](int row) {
            SendMessageW(state.audioOutputCombo, CB_SETCURSEL, row, 0);
            SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(IDC_SETTINGS_AUDIO_OUTPUT, CBN_SELCHANGE), 0);
            pump([&] { return state.probeReady; });
        };
        const auto mode = [&](int selection) {
            SendMessageW(state.audioCombo, CB_SETCURSEL, selection, 0);
            SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(IDC_SETTINGS_AUDIO, CBN_SELCHANGE), 0);
        };
        output(1); output(2); // Cache both endpoints before refreshing only the selected one.
        output(test.automatic ? 0 : 2);
        mode(test.mode);
        minimum = 96;
        SendMessageW(hwnd, WM_COMMAND, MAKEWPARAM(IDC_SETTINGS_VIDEO_REFRESH, BN_CLICKED), 0);
        pump([&] { return !state.inventoryPending; });
        if (test.mode != 0) Require(queries[0] == 1 && queries[1] == 1,
            "refresh outside Shared only invalidates; it does not eagerly probe audio");
        mode(0);
        pump([&] { return state.probeReady; });
        const size_t target = !test.automatic || test.changeDefault ? 1 : 0;
        Require(state.probe.minimumFrames == 96 && state.appliedSharedEndpoint == (target ? L"B" : L"A"),
            "Shared return uses refreshed capabilities of the preserved selection/current default");
        Require(!state.sharedPeriodChoices.empty() && state.sharedPeriodChoices.front() == 96 &&
                state.selectedSharedPeriodFrames == 960 && state.selectedBufferMs == 20,
            "refreshed buffer choices preserve the user's still-valid buffer preferences");
        Require(SelectedAudioEndpointId(&state) == (test.automatic ? L"" : L"B") &&
                g_settings.audioOutputDeviceId == L"A",
            "refresh preserves unaccepted selection and never changes saved preferences");
        for (unsigned repeat = 0; repeat < 20; ++repeat) { mode(2); mode(1); mode(0); }
        Require(queries[target] == 2 && queries[1-target] == 1 && inventoryQueries == 1,
            "one refresh queries only its target once; subsequent mode changes remain cached");
        Require(!state.exclusiveScanRunning && !state.exclusiveProbeThread.joinable() &&
                state.exclusiveScanCompleted == 2 && IsWindowEnabled(state.startButton),
            "Shared refresh preserves Exclusive verdicts and start eligibility without rescanning");
        state.sharedProbeCache.reset(); state.inventoryCache.reset();
        state.videoModeCache.reset(); state.captureAudioProbeCache.reset();
        DestroyWindow(hwnd);
    }
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    g_settings = saved;
    g_suppressSettingsSave = savedSuppress;
    std::puts("Shared refresh: ASIO explicit/default/default-change, Shared/Exclusive controls, preserved buffers and bounded query counts passed.");
}

static void TestSettingsAudioIdentityAndRefresh() {
    const auto saved = g_settings;
    const bool savedSuppress = g_suppressSettingsSave;
    g_suppressSettingsSave = true;
    g_settings = {};
    g_settings.audioOutputDeviceId = L"B";
    g_settings.asioDriverName = L"Driver one";
    WNDCLASSW wc{};
    wc.hInstance=GetModuleHandleW(nullptr); wc.lpfnWndProc=SettingsControllerTestProc;
    wc.lpszClassName=L"LLCV_SETTINGS_IDENTITY_TEST";
    Require(RegisterClassW(&wc)!=0,"register identity fixture");
    SettingsDialogState state;
    state.activeTab=SettingsTab::Audio;
    state.asioAvailable=true;
    state.asioDrivers={{0,"Driver one"},{1,"Driver two"}};
    for (const auto* id : {L"A",L"B",L"C"}) {
        AudioEndpointInfo endpoint{}; endpoint.id=id; endpoint.name=id; endpoint.isDefault=id==std::wstring(L"A");
        state.audioEndpoints.push_back(endpoint);
    }
    state.exclusiveEndpointResults.resize(3);
    for (auto& result:state.exclusiveEndpointResults) result.state=ExclusiveEndpointState::Supported;
    state.exclusiveScanCompleted=3;
    HWND hwnd=CreateWindowExW(0,wc.lpszClassName,L"Hidden identity fixture",WS_POPUP,
        -32000,-32000,1000,650,nullptr,nullptr,wc.hInstance,&state);
    Require(hwnd!=nullptr,"create identity fixture");
    const llcv::settings_ui::SettingsControlInitialValues initial{
        g_settings,false,true,kAppVersionLabel,VideoPreset::R1920x1080,
        {},{},kVideoPresets,kPcmQueueOptionsMs,{}};
    const llcv::settings_ui::SettingsControlPopulation population{
        &state,[](void* s){PopulateAudioOutputCombo(static_cast<SettingsDialogState*>(s));},
        [](void* s){PopulateSettingsBufferCombo(static_cast<SettingsDialogState*>(s));},[](void*){}};
    llcv::settings_ui::CreateSettingsDialogControls(&state,hwnd,wc.hInstance,initial,population);
    std::atomic<unsigned> queries{0};
    HANDLE started=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HANDLE release=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    state.sharedProbeCache=std::make_unique<llcv::settings_ui::SettingsModeCache<AudioClient3Support>>(
        [&](const auto& key) {
            ++queries;
            if (key.device==L"B") {
                SetEvent(started);
                Require(WaitForSingleObject(release,3000)==WAIT_OBJECT_0,"release slow fake shared driver");
            }
            AudioClient3Support result{}; result.minimumFrames=key.device==L"B"?48:96;
            return result;
        },[hwnd]{PostMessageW(hwnd,WM_AUDIOCLIENT3_PROBE_COMPLETE,0,0);});
    auto mode=[&](int value) {
        SendMessageW(state.audioCombo,CB_SETCURSEL,value,0);
        SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(IDC_SETTINGS_AUDIO,CBN_SELCHANGE),0);
    };
    RequestSettingsSharedProbe(&state,hwnd);
    Require(WaitForSingleObject(started,2000)==WAIT_OBJECT_0,"fake query starts off UI thread");
    const auto before=GetTickCount64();
    SendMessageW(state.audioOutputCombo,CB_SETCURSEL,3,0);
    SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(IDC_SETTINGS_AUDIO_OUTPUT,CBN_SELCHANGE),0);
    mode(2);
    Require(SelectedAsioDriverName(&state)==L"Driver one","WASAPI index never selects unrelated ASIO driver");
    SendMessageW(state.audioOutputCombo,CB_SETCURSEL,1,0);
    mode(0);
    Require(SelectedAudioEndpointId(&state)==L"C","return from ASIO preserves actual WASAPI endpoint ID");
    Require(GetTickCount64()-before<500,"mode/output switches do not join slow driver query");
    SetEvent(release);
    const auto deadline=GetTickCount64()+3000;
    while ((!state.probeReady || state.appliedSharedEndpoint!=L"C") && GetTickCount64()<deadline) {
        MsgWaitForMultipleObjects(0,nullptr,FALSE,20,QS_ALLINPUT);
        MSG message{};
        while(PeekMessageW(&message,hwnd,0,0,PM_REMOVE)) DispatchMessageW(&message);
    }
    Require(state.probeReady && state.probe.minimumFrames==96 && queries==2,
        "late result B cannot overwrite selected C and pending requests coalesce");
    for(int i=0;i<30;++i) {
        mode(2); Require(SelectedAsioDriverName(&state)==L"Driver two","ASIO selection retained independently");
        mode(1); Require(SelectedAudioEndpointId(&state)==L"C","Exclusive shares WASAPI identity");
        mode(0);
    }
    Require(queries==2 && !state.exclusiveScanRunning,"cached mode changes never repeat probes");

    state.captureDevices={{L"capture-B",L"Card B"},{L"capture-A",L"Card A"}};
    state.captureAudioDevices={{L"mic-B",L"Mic B"}};
    llcv::settings_ui::PopulateCaptureDevicePicker(state.captureDeviceCombo,state.captureDevices,L"capture-B",false,false);
    llcv::settings_ui::PopulateCaptureDevicePicker(state.captureAudioDeviceCombo,state.captureAudioDevices,L"mic-B",true,false);
    state.activeTab=SettingsTab::VideoWindow;
    state.captureAudioProbe.state=InternalCaptureAudioState::Available;
    SendMessageW(state.captureAudioDeviceCombo,CB_SETCURSEL,0,0);
    StartCaptureAudioProbe(&state,hwnd);
    Require((GetWindowLongPtrW(state.captureAudioDeviceCombo,GWL_STYLE)&WS_VISIBLE) &&
            !(GetWindowLongPtrW(state.captureAudioStatus,GWL_STYLE)&WS_VISIBLE) &&
            SelectedCaptureAudioDeviceId(&state).empty() && !state.captureAudioProbeCache,
            "automatic internal audio leaves manual picker available without a second device open");
    SendMessageW(state.captureAudioDeviceCombo,CB_SETCURSEL,1,0);
    SettingsDeviceInventory changed;
    changed.videoInputs={{L"capture-A",L"Card A"},{L"capture-B",L"Card B"},{L"capture-new",L"New card"}};
    changed.audioInputs={{L"mic-new",L"New mic"},{L"mic-B",L"Mic B"}};
    changed.audioOutputs={state.audioEndpoints[2],state.audioEndpoints[0],state.audioEndpoints[1]};
    state.exclusiveEndpointResults[2].recommendedBufferMs=17;
    ApplySettingsInventory(&state,changed);
    Require(SelectedCaptureDeviceId(&state)==L"capture-B" && SelectedCaptureAudioDeviceId(&state)==L"mic-B" &&
        SelectedAudioEndpointId(&state)==L"C","inventory reorder preserves all selected IDs");
    Require(state.captureDevices.size()==3 && state.captureAudioDevices.size()==2 &&
        state.exclusiveEndpointResults[0].recommendedBufferMs==17 && state.exclusiveScanCompleted==3,
        "refresh discovers attached devices and retains Exclusive verdicts by endpoint identity");
    changed.videoInputs={{L"capture-A",L"Card A"}};
    changed.audioOutputs={state.audioEndpoints[1]};
    ApplySettingsInventory(&state,changed);
    Require(SelectedCaptureDeviceId(&state)==L"capture-B" && SelectedAudioEndpointId(&state)==L"C",
        "disconnection never silently replaces explicit selections with default");
    state.sharedProbeCache.reset();
    CloseHandle(started); CloseHandle(release);
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName,wc.hInstance);
    g_settings=saved;
    g_suppressSettingsSave=savedSuppress;
    std::puts("Settings identity: 3 endpoints, 2 ASIO drivers, slow/stale probe, cache reuse and inventory reorder passed.");
}

// Included by VsrExperimentTests. Exercises production diagnostic text and
// private fonts with CPU-only DirectWrite; no window, GPU, capture or audio I/O.
static void TestRuntimeVideoColorOsd() {
    using namespace llcv::video_color;
    const auto savedSettings = g_settings;
    const int savedFormat = g_activePixelFormat.load();
    const int savedMatrix = g_activeVideoColorMatrix.load();
    const int savedRange = g_activeVideoColorRange.load();
    g_settings.audioOnly = false;
    struct ColorCase {
        unsigned matrix;
        unsigned nominalRange;
        RangeOverride overrideRange;
        const wchar_t* expected;
    };
    constexpr ColorCase cases[] = {
        {0, 0, RangeOverride::Auto,    L"BT.709 · Limited range"},
        {2, 1, RangeOverride::Auto,    L"BT.601 · Full range"},
        {1, 2, RangeOverride::Auto,    L"BT.709 · Limited range"},
        {1, 2, RangeOverride::Full,    L"BT.709 · Full range"},
        {2, 1, RangeOverride::Limited, L"BT.601 · Limited range"},
    };
    for (const auto language : {UiLanguage::Korean, UiLanguage::English}) {
        g_settings.uiLanguage = language;
        const std::wstring_view label = IsEnglishUi() ? L"Video quality" : L"영상 품질";
        for (auto format : {VideoPixelFormat::Nv12, VideoPixelFormat::Yuy2, VideoPixelFormat::Uyvy}) {
            g_activePixelFormat = static_cast<int>(format);
            for (const auto& test : cases) {
                DirectShowColorMetadata metadata{};
                metadata.present = test.nominalRange != 0;
                metadata.transferMatrix = test.matrix;
                metadata.nominalRange = test.nominalRange;
                g_settings.sdrRangeOverride = test.overrideRange;
                const auto active = ResolveRawSdrVideoColor(format, 1920, 1080, metadata);
                g_activeVideoColorMatrix = static_cast<int>(active.matrix);
                g_activeVideoColorRange = static_cast<int>(active.range);
                // The setting is not the diagnostic source: only the resolved
                // color tuple published by the renderer describes its input.
                g_settings.sdrRangeOverride = active.range == Range::Full
                    ? RangeOverride::Limited : RangeOverride::Full;
                const auto text = BuildRuntimeOsdText(1920, 1080);
                const auto row = text.find(label);
                Require(row != std::wstring::npos, "video quality row exists");
                const auto line = text.substr(row, text.find(L'\n', row) - row);
                Require(line.ends_with(std::wstring(test.expected) + L" · D3D11 Video Processor"),
                    "raw SDR quality reports the active matrix and range in both languages");
            }
        }
    }
    g_settings = savedSettings;
    g_activePixelFormat = savedFormat;
    g_activeVideoColorMatrix = savedMatrix;
    g_activeVideoColorRange = savedRange;
}

#ifdef LLCV_VSR_FEATURE
static void TestIneligibleVsrOff(DirectD3D11Renderer& renderer) {
    using namespace llcv::vsr;
    const auto savedSettings = g_settings;
    const auto savedMode = g_vsrMode.load();
    const auto savedGpu = g_vsrGpuVendor.exchange(0x10de);
    const auto savedFps = g_videoConfiguredFps.exchange(60);
    const auto savedCmaa = g_cmaaNisRequest.load();
    const auto savedHud = g_transientHudContent.load();
    const auto savedHudUntil = g_volumeHudUntilMs.load();
    const auto savedOverlayGeneration = g_overlayGeneration.load();

    g_settings.audioOnly = false;
    g_settings.shortcuts = keys::Defaults;
    g_settings.preferredUpscaler = llcv::settings::UpscalingMethod::NvidiaVsr;
    g_settings.vsrEnabled = true;
    g_settings.cmaaNisEnabled = false;
    renderer.vsrInputWidth = 3840;
    renderer.vsrInputHeight = 2160;
    renderer.vsrDisplayWidth = 1920;
    renderer.vsrDisplayHeight = 1080;
    renderer.vsrEligible = Eligible(0x10de, DXGI_FORMAT_NV12, false, 3840, 2160, 1920, 1080);
    Require(!renderer.vsrEligible, "VSR cannot apply to the downscaled output");

    g_vsrMode = Mode::On;
    Check(renderer.applyVsrMode(true), "configure downscaled VSR without calling the driver");
    Require(renderer.vsrState == State::Bypassed &&
            g_transientHudContent.load() == TransientHudContent::VsrUnavailable,
            "an enabled but ineligible VSR request is unavailable");
    Require(HandleVsrTestKey(VK_F6, 0, 0), "F6 handles the ineligible VSR request");
    Check(renderer.applyVsrMode(), "turn off VSR on ineligible output without calling the driver");
    Require(!g_settings.vsrEnabled && g_vsrMode.load() == Mode::Off &&
            renderer.vsrState == State::Off &&
            g_transientHudContent.load() == TransientHudContent::VsrOff &&
            renderer.vsrOsdLine().find(L"OFF") != std::wstring::npos,
            "explicit OFF appears in the VSR HUD and Tab even on ineligible output");

    g_settings = savedSettings;
    g_vsrMode = savedMode;
    g_vsrGpuVendor = savedGpu;
    g_videoConfiguredFps = savedFps;
    g_cmaaNisRequest = savedCmaa;
    g_transientHudContent = savedHud;
    g_volumeHudUntilMs = savedHudUntil;
    g_overlayGeneration = savedOverlayGeneration;
}
#endif

#if defined(LLCV_RIFE_TEST) && defined(LLCV_RIFE_OPTIONAL)
static void TestVfgRecoveryOsd() {
    using namespace llcv::rife_test;
    using llcv::presentation::VfgBlock;
    NotificationTracker notices;
    const auto observe = [&](Status frame, VfgBlock block = VfgBlock::None) {
        return notices.Observe(true, Scale::VfgMedium, InterpolationNoticeStatus(frame, block), 1);
    };
    Require(observe(Status::Active) == Status::Active, "initial VFG ON notice appears");
    for (auto temporary : {VfgBlock::SyncRecovering, VfgBlock::AwaitingCadence,
            VfgBlock::UnstableInput, VfgBlock::Native120, VfgBlock::Still}) {
        Require(!observe(Status::Unsupported, temporary) && !observe(Status::Active),
                "temporary VFG playback neither reports unavailable nor announces recovery");
    }
    Require(observe(Status::Unsupported, VfgBlock::SyncUnavailable) == Status::Unsupported,
            "a missing VSync signal remains a VFG unavailable notice");
    Require(observe(Status::Failed, VfgBlock::SyncRecovering) == Status::Failed,
            "a real VFG backend failure is not hidden during VSync recovery");

    const auto savedLanguage = g_settings.uiLanguage;
    const auto savedComponents = componentsEnabled.exchange(true);
    const auto savedRequested = requested.exchange(true);
    const auto savedScale = selectedScale.exchange(Scale::VfgMedium);
    const auto savedState = status.exchange(Status::Unsupported);
    const auto savedBlock = g_vfgPresentationBlock.exchange(VfgBlock::SyncRecovering);
    const auto savedObservation = g_vfgAutoObservation.exchange(0);
    for (auto language : {UiLanguage::Korean, UiLanguage::English}) {
        g_settings.uiLanguage = language;
        const bool en = IsEnglishUi();
        g_vfgPresentationBlock = VfgBlock::SyncRecovering;
        status = Status::Unsupported;
        const auto text = BuildRuntimeOsdText(1920, 1080);
        Require(text.find(en ? L"Original · VSync recovering" : L"원본 재생 · VSync 복구 중") != std::wstring::npos,
                "Tab distinguishes temporary VSync recovery from an unsupported mode");
        g_vfgPresentationBlock = VfgBlock::Still;
        const auto paused = BuildRuntimeOsdText(1920, 1080);
        Require(paused.find(en ? L"Still picture · original" : L"정지 화면 · 원본 재생") != std::wstring::npos &&
                paused.find(StateLabel(true, Status::Unsupported, en)) == std::wstring::npos,
                "still pictures are not unsupported interpolation modes");
        status = Status::Failed;
        const auto error = BuildRuntimeOsdText(1920, 1080);
        Require(error.find(StateLabel(true, Status::Failed, en)) != std::wstring::npos,
                "Tab prefers the actual backend error over the recovery reason");
    }
    g_settings.uiLanguage = savedLanguage;
    componentsEnabled = savedComponents;
    requested = savedRequested;
    selectedScale = savedScale;
    status = savedState;
    g_vfgPresentationBlock = savedBlock;
    g_vfgAutoObservation = savedObservation;
}
#endif

static void TestCaptureFrameRateOsd() {
    TestRuntimeVideoColorOsd();
    {
        using llcv::presentation_ui::PresentTearing;
        const auto savedSettings=g_settings;
        const auto savedOutput=g_videoOutputState.exchange({});
        g_settings.audioOnly=false;
        g_settings.presentationMode=PresentationMode::AllowTearing;
        for (const auto language : {UiLanguage::Korean, UiLanguage::English}) {
            g_settings.uiLanguage=language;
            const std::wstring mode=IsEnglishUi()?L"Low latency":L"저지연";
            const auto check = [&](PresentTearing tearing, const wchar_t* suffix) {
                g_videoOutputState.store({false,tearing});
                const auto osd=BuildRuntimeOsdText(1920,1080);
                Require(osd.find(mode+suffix+L"\n")!=std::wstring::npos,
                    "the diagnostic display row reports the last Present tearing flag independently of the mode");
            };
            check(PresentTearing::Unknown,L"");
            check(PresentTearing::On,IsEnglishUi()?L" · Tearing on":L" · Tearing 켜짐");
            check(PresentTearing::Off,IsEnglishUi()?L" · Tearing off":L" · Tearing 꺼짐");
            g_videoOutputState.store({true});
            const auto transitioning=BuildRuntimeOsdText(1920,1080);
            Require(transitioning.find(IsEnglishUi()?L"Exclusive fullscreen\n":L"독점 전체화면\n")!=std::wstring::npos,
                "entering exclusive clears the previous windowed Present status");
        }
        g_videoOutputState=savedOutput;
        g_settings=savedSettings;
    }
#if defined(LLCV_RIFE_TEST) && defined(LLCV_RIFE_OPTIONAL)
    TestVfgRecoveryOsd();
#endif
    const auto savedSettings = g_settings;
    const bool savedTab = g_osdVisible.exchange(false);
    const bool savedBadge = g_fpsOsdVisible.exchange(true);
    const auto savedContent = g_contentSample.load();
    Require(SampleDiagnosticContent(), "FPS-only badge samples original frames even without interpolation");
    g_fpsOsdVisible = false;
    Require(!SampleDiagnosticContent(), "hidden FPS panels do not compare captures");
    g_osdVisible = true;
    Require(SampleDiagnosticContent(), "full diagnostics sample captures");
    const uint64_t sessionBits = uint64_t(static_cast<uint16_t>(g_contentSession.load())) << 48;
    g_contentSample = sessionBits | (uint64_t(100) << 16) | 301;
    Require(ContentRateTenths(100) == 300 && ContentRateTenths(1700) == -1, "content rate expires without input");
    Require(FpsBadgeContentRateTenths(100) == 300, "FPS badge uses the original-frame sample");
    using llcv::overlay_ui::FpsBadge;
    wchar_t badgeLabel[24]{};
    struct BadgeCase { int source; double submitted; bool generated; const wchar_t* expected; };
    const BadgeCase badgeCases[] = {
        {300, 59.94, true, L"30 → 60"}, {600, 119.88, true, L"60 → 120"},
        {600, 116.4, true, L"60 → 116"}, {300, 59.94, false, L"30 FPS"},
        {600, 59.94, false, L"60 FPS"}, {1200, 119.88, false, L"120 FPS"},
        {300, 0.0, true, L"30 FPS"}, {-1, 119.88, true, L"— FPS"},
    };
    for (const auto& [source, submitted, generated, expected] : badgeCases) {
        FpsBadge::FormatLabel(badgeLabel, FpsBadge::DisplayRates(source, submitted, generated));
        Require(std::wstring_view(badgeLabel) == expected, "FPS badge uses only the active interpolation arrow and measured rates");
    }
    {
        llcv::overlay_ui::FpsBadgeCadence cadence;
        uint64_t now=1000;
        uint32_t session=1;
        uint64_t intent=1;
        const auto prepare=[&](int detected,int source) { return cadence.Prepare(now,detected*10,source,session,intent); };
        const auto submitWindow=[&](int source,unsigned frames,bool generated) {
            Require(prepare(source,source).detected==source,"submission window starts on the active source");
            cadence.Presented(now,false);
            const auto start=now;
            for (unsigned i=1;i<=frames;++i) {
                now=start+500'000ull*i/frames;
                prepare(source,source);
                cadence.Presented(now,generated && i%2==1);
            }
        };
        submitWindow(60,60,true);
        Require(prepare(60,60)==FpsBadge::Rates{60,120},"home menu measures 60 to 120");
        Require(prepare(30,30)==FpsBadge::Rates{30,0},"returning to Zelda discards the previous menu's 120 FPS");
        submitWindow(30,30,true);
        Require(prepare(30,30)==FpsBadge::Rates{30,60},"Zelda measures its own 30 to 60 submissions");
        Require(prepare(30,60)==FpsBadge::Rates{30,0},"fixed 60 capture of repeated 30 fps cannot claim 30 to 120");
        submitWindow(60,58,true);
        Require(prepare(60,60)==FpsBadge::Rates{60,116},"misses leave the actual measured output instead of a nominal 2x");
        ++intent;
        Require(prepare(60,60)==FpsBadge::Rates{60,0},"changing interpolation clears the prior measuring window");
        submitWindow(60,60,true);
        now+=250'000;
        Require(prepare(60,60)==FpsBadge::Rates{60,0},"return after a pause cannot reuse the old FPS");
        submitWindow(30,15,false);
        Require(prepare(30,30)==FpsBadge::Rates{30,0},"original-only recovery does not show a generated FPS");
        submitWindow(60,60,true);
        ++session;
        Require(prepare(60,60)==FpsBadge::Rates{60,0},"a newly opened badge never reuses the old session");
    }
    g_contentSample = (sessionBits ^ (1ull << 48)) | (uint64_t(100) << 16) | 301;
    Require(ContentRateTenths(100) == -1, "previous Tab session never leaks its estimate");
    const auto savedCaptureName = g_activeCaptureDeviceName;
    const auto savedOutputName = ActiveAudioOutputName();
    const bool savedLatched = g_resolutionPlanLatched;
    const bool savedWarning = g_captureFrameRateOverdelivery.load();
    const int savedConfigured = g_videoConfiguredFps.load();
    const double savedInputFps = g_osdInputFps.load();
    const double savedPresentFps = g_osdPresentFps.load();
    const auto savedOutput = g_videoOutputState.load();
    const bool savedHdr = g_hdrOutputActive.load();
    const int savedHdrDisplay = g_hdrDisplayState.load();

    g_settings = {};
    g_settings.shortcuts = keys::Defaults;
    g_settings.videoPreset = g_settings.capturePreset = VideoPreset::R1920x1080;
    g_settings.relativeWindowSize = false;
    g_settings.pixelPerfect = true;
    g_resolutionPlanLatched = false;
    g_activeCaptureDeviceName = L"GC573";
    SetActiveAudioOutputName(L"Speakers");

    Microsoft::WRL::ComPtr<IDWriteFactory> factory;
    Check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(factory.GetAddressOf())), "FPS OSD DirectWrite factory");
    llcv::overlay_ui::Fonts fonts;
    Check(fonts.Initialize(factory.Get()), "FPS OSD production font resources");
    Require(fonts.Available(), "FPS OSD measures the bundled font, not a system substitution");
    unsigned measuredLayouts = 0;
    float maximumHeight = 0.0f;
    {
    DirectD3D11Renderer renderer;
#ifdef LLCV_VSR_FEATURE
    TestIneligibleVsrOff(renderer);
    renderer.vsrInputWidth = 1920;
    renderer.vsrInputHeight = 1080;
    renderer.vsrDisplayWidth = 3840;
    renderer.vsrDisplayHeight = 2160;
#endif

    struct RateCase { int setting; bool capture40; bool audioOnly; int request; };
    const RateCase cases[] = {
        {0, false, false, 120},      // Auto never carries a stale manual warning.
        {30, false, false, 30},
        {40, false, false, 40},
        {60, false, false, 60},
        {120, false, false, 120},
        {240, false, false, 240},
        {120, true, false, 40},     // Separate 40 FPS checkbox overrides the list.
        {60, false, true, 60}       // Audio-only mode never displays capture warnings.
    };
    for (UiLanguage language : {UiLanguage::Korean, UiLanguage::English}) {
        g_settings.uiLanguage = language;
        const bool english = IsEnglishUi();
        Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
        Check(fonts.CreateFormat(factory.Get(), DWRITE_FONT_WEIGHT_MEDIUM, 15.0f,
                                 english, &format), "FPS OSD production text format");
        Check(format->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, 20.0f, 15.0f),
              "FPS OSD production line spacing");
        for (const auto& rate : cases) {
            g_settings.videoFrameRate = rate.setting;
            g_settings.capture40Fps = rate.capture40;
            g_settings.audioOnly = rate.audioOnly;
            g_videoConfiguredFps = rate.request;
            g_osdInputFps = rate.request * 2.0;
            g_osdPresentFps = rate.request * 2.0;
            const int requested = RequestedVideoFrameRate();
            if (requested != rate.request)
                std::fprintf(stderr, "FPS OSD fixture: setting=%d override40=%d actual=%d expected=%d\n",
                    rate.setting, rate.capture40, requested, rate.request);
            Require(requested == rate.request,
                    "FPS OSD fixture uses the production requested rate");
            g_captureFrameRateOverdelivery = false;
            g_contentSample = sessionBits | (uint64_t(GetTickCount()) << 16) | 1201;
            const std::wstring baseline = BuildRuntimeOsdText(3840, 2160);
            Require((baseline.find(english ? L"Changes ~120.0" : L"화면 변화 약 120.0") != std::wstring::npos)
                    == !rate.audioOnly, "change estimate belongs to video diagnostics only");
            Require(std::count(baseline.begin(), baseline.end(), L'\n') == 18,
                    "baseline diagnostics retain their nineteen logical lines");
            for (bool warning : {false, true}) {
                g_captureFrameRateOverdelivery = warning;
                const bool expectedWarning = warning && !rate.audioOnly &&
                                             (rate.setting > 0 || rate.capture40);
                std::wstring text = BuildRuntimeOsdText(3840, 2160);
                const std::wstring suffix = english
                    ? L" · Above requested " + std::to_wstring(rate.request)
                    : L" · 요청 " + std::to_wstring(rate.request) + L" 초과";
                const auto suffixPosition = text.find(suffix);
                Require((suffixPosition != std::wstring::npos) == expectedWarning,
                        "only active manual capture warnings name the requested FPS");
                const auto fpsPosition = text.find(english ? L"Actual FPS" : L"실제 FPS");
                Require(fpsPosition != std::wstring::npos, "actual FPS diagnostics remain present");
                const auto fpsEnd = text.find(L'\n', fpsPosition);
                if (expectedWarning) {
                    Require(suffixPosition > fpsPosition && suffixPosition < fpsEnd &&
                            text.find(suffix, suffixPosition + suffix.size()) == std::wstring::npos,
                            "FPS warning occurs once on the actual FPS line");
                }
                std::wstring withoutWarning = text;
                if (expectedWarning) withoutWarning.erase(suffixPosition, suffix.size());
                Require(withoutWarning == baseline,
                        "warning leaves all existing capture and audio diagnostics unchanged");
                Require(std::count(text.begin(), text.end(), L'\n') == 18,
                        "warning never adds a bottom row to the fixed diagnostics panel");

#ifdef LLCV_VSR_FEATURE
                for (auto state : {llcv::vsr::State::Off, llcv::vsr::State::Requested,
                        llcv::vsr::State::Bypassed, llcv::vsr::State::Rejected,
                        llcv::vsr::State::Unknown}) {
                    renderer.vsrState = state;
                    std::wstring rendered = text;
                    // Production refreshOverlayLayouts places VSR after Display.
                    size_t videoEnd = 0;
                    for (int line = 0; line < 5; ++line) {
                        const auto end = rendered.find(L'\n', videoEnd);
                        Require(end != std::wstring::npos, "VSR insertion line exists");
                        videoEnd = end + 1;
                    }
                    rendered.insert(videoEnd, renderer.vsrOsdLine());
#else
                {
                    const std::wstring& rendered = text;
#endif
                    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
                    Check(factory->CreateTextLayout(rendered.c_str(),
                        static_cast<UINT32>(rendered.size()), format.Get(),
                        DirectD3D11Renderer::kOsdTextWidth,
                        DirectD3D11Renderer::kOsdTextHeight, &layout), "FPS OSD text layout");
                    const auto headingEnd = rendered.find(L'\n');
                    Check(layout->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD,
                        DWRITE_TEXT_RANGE{0, static_cast<UINT32>(headingEnd)}),
                        "FPS OSD production heading weight");
                    DWRITE_TEXT_METRICS metrics{};
                    Check(layout->GetMetrics(&metrics), "FPS OSD text metrics");
                    Require(metrics.height <= DirectD3D11Renderer::kOsdTextHeight &&
                            metrics.widthIncludingTrailingWhitespace <= DirectD3D11Renderer::kOsdTextWidth,
                            "bilingual diagnostics and all VSR states fit the unchanged panel");
                    Require(metrics.lineCount ==
                            std::count(rendered.begin(), rendered.end(), L'\n') + 1,
                            "no diagnostic line wraps or pushes another line below the panel");
                    if (expectedWarning) {
                        const auto position = rendered.find(suffix);
                        FLOAT x = 0.0f, y = 0.0f;
                        DWRITE_HIT_TEST_METRICS hit{};
                        Check(layout->HitTestTextPosition(static_cast<UINT32>(
                            position + suffix.size() - 1), FALSE, &x, &y, &hit),
                            "FPS warning final glyph position");
                        Require(hit.top >= 0.0f && hit.left >= 0.0f &&
                                hit.top + hit.height <= DirectD3D11Renderer::kOsdTextHeight &&
                                hit.left + hit.width <= DirectD3D11Renderer::kOsdTextWidth,
                                "the complete FPS warning remains inside the actual clip rectangle");
                    }
                    maximumHeight = (std::max)(maximumHeight, metrics.height);
                    ++measuredLayouts;
                }
            }
        }
    }
    } // Destroy the uninitialized renderer before restoring its diagnostic globals.

    g_contentSample = savedContent;
    g_osdVisible = savedTab;
    g_fpsOsdVisible = savedBadge;
    g_settings = savedSettings;
    g_activeCaptureDeviceName = savedCaptureName;
    SetActiveAudioOutputName(savedOutputName);
    g_resolutionPlanLatched = savedLatched;
    g_captureFrameRateOverdelivery = savedWarning;
    g_videoConfiguredFps = savedConfigured;
    g_osdInputFps = savedInputFps;
    g_osdPresentFps = savedPresentFps;
    g_videoOutputState = savedOutput;
    g_hdrOutputActive = savedHdr;
    g_hdrDisplayState = savedHdrDisplay;
    std::printf("Capture FPS OSD: %u CPU-only bilingual layouts; max height %.1f / %.1f.\n",
                measuredLayouts, maximumHeight, DirectD3D11Renderer::kOsdTextHeight);
}

// Opt-in diagnostic only. A visible moving fixture lets the driver see the
// same Present cadence as the viewer. No real capture or profile is used.
static void TestVsrBgraPacking() {
    using Upload=DirectD3D11Renderer::DiagnosticRgb24Upload;
    constexpr int w=96, h=48, pitch=w*3+16;
    const auto window=CreateWindowW(L"STATIC",L"BGRA packing",WS_POPUP,
        0,0,640,480,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    Require(window!=nullptr,"create BGRA fixture window");
    g_settings={};
    g_settings.displayMatchesCapture=true;
    g_settings.presentationMode=PresentationMode::AllowTearing;
    g_vsrMode=llcv::vsr::Mode::Disabled;
    LatchVideoResolutionPlan();
    for (const auto path:{Upload::CpuBgra,Upload::GpuBgra}) {
        DirectD3D11Renderer::diagnosticRgb24Upload=path;
        DirectD3D11Renderer renderer;
        llcv::video_color::Configuration color{};
        color.range=llcv::video_color::Range::Full;
        Check(renderer.initialize(window,w,h,60,VideoPixelFormat::Rgb24,false,color),"BGRA fixture renderer");
        Require(renderer.inputFormat==DXGI_FORMAT_B8G8R8A8_UNORM,"BGRA view format");
        for (unsigned frame=0;frame<4;++frame) {
            std::vector<BYTE> packed(pitch*h,0xcd);
            for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
                auto* p=packed.data()+size_t(y)*pitch+x*3;
                p[0]=BYTE(13*x+11*y+frame); p[1]=BYTE(7*x+3*y+frame*2);
                p[2]=BYTE(17*x+19*y+frame*3+101);
            }
            renderer.upload(packed.data(),pitch);
            const auto bgra=OutputPixels(renderer,renderer.nv12Textures[renderer.activeUploadSurface]);
            Require(bgra.size()==w*h*4,"BGRA texture dimensions");
            for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
                const auto* src=packed.data()+size_t(y)*pitch+x*3;
                const auto* dst=bgra.data()+(size_t(y)*w+x)*4;
                Require(dst[0]==src[0] && dst[1]==src[1] && dst[2]==src[2] && dst[3]==255,
                        "RGB24-to-BGRA preserves all three channel bytes and writes opaque alpha");
            }
        }
    }
    DirectD3D11Renderer::diagnosticRgb24Upload=Upload::GpuRgba;
    DestroyWindow(window);
    std::puts("PASS: CPU and GPU BGRA match all RGB24 source bytes (four frames, padded stride).");
}

static int RunVsrRateActivation(bool rgb, bool reverse, bool visible) {
    using namespace std::chrono;
    using llcv::vsr::Mode;
    const auto format=rgb?VideoPixelFormat::Rgb24:VideoPixelFormat::Yuy2;
    constexpr int w=1920,h=1080,ow=2560,oh=1440;
    const int bpp=rgb?3:2;
    const auto instance=GetModuleHandleW(nullptr);
    const wchar_t* cls=L"LLCV_VSR_RATE_CHECK";
    WNDCLASSW wc{};wc.hInstance=instance;wc.lpfnWndProc=DefWindowProcW;wc.lpszClassName=cls;
    Require(RegisterClassW(&wc)!=0,"register VSR rate diagnostic window");
    const HWND window=CreateWindowW(cls,L"LLCV VSR rate check",WS_POPUP,
        40,40,ow,oh,nullptr,nullptr,instance,nullptr);
    Require(window!=nullptr,"create VSR rate diagnostic window");
    if(visible){ShowWindow(window,SW_SHOW);SetForegroundWindow(window);UpdateWindow(window);}

    g_settings=AppSettings{};
    g_settings.pixelPerfect=false;
    g_settings.scalingMode=ScalingMode::Smooth;
    g_settings.presentationMode=PresentationMode::AllowTearing;
    g_settings.capturePreset=VideoPreset::R1920x1080;
    g_settings.videoPreset=VideoPreset::R2560x1440;
    g_settings.displayMatchesCapture=false;
    g_suppressSettingsSave=true;
    LatchVideoResolutionPlan();
    std::array<std::vector<BYTE>,24> pattern;
    for(size_t i=0;i<pattern.size();++i){
        auto& p=pattern[i];p.resize(size_t(w)*h*bpp);
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            const int u=x+int(i)*3;
            const BYTE val=BYTE(16+(u/3+y/5+((u/40+y/40)%2)*90)%220);
            const auto at=(size_t(y)*w+x)*bpp;
            if(rgb)p[at]=p[at+1]=p[at+2]=val;
            else {p[at]=val;p[at+1]=128;}
        }
    }
    const auto pump=[] {
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT)return false;
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        return true;
    };
    constexpr std::array<std::pair<int,int>,4> rates{{{60,60},{120,60},{120,120},{60,120}}};
    for(size_t k=0;k<rates.size();++k){
        const auto [nominal,pace]=rates[reverse?rates.size()-1-k:k];
        g_vsrMode=Mode::Off;
        DirectD3D11Renderer renderer;
        llcv::video_color::Configuration color{};
        if(rgb)color.range=llcv::video_color::Range::Full;
        Check(renderer.initialize(window,w,h,nominal,format,false,color),"VSR rate renderer");
        Require(renderer.outputWidth==ow&&renderer.outputHeight==oh,"exact VSR diagnostic target");
        Require(renderer.vsrEligible,"NVIDIA diagnostic route available");
        std::vector<BYTE> off;
        for(unsigned phase=0;phase<4;++phase){
            const bool on=(phase%2)!=0;
            g_vsrMode=on?Mode::On:Mode::Off;
            Check(renderer.applyVsrMode(),"VSR rate switch");
            const auto start=steady_clock::now();
            int shown=0;
            for(int n=0;n<pace*2;++n){
                if(!pump()||!IsWindow(window))return 2;
                const auto& frame=pattern[n%pattern.size()];
                renderer.upload(frame.data(),w*bpp);
                D3D11_VIDEO_PROCESSOR_STREAM stream{};
                stream.Enable=TRUE;stream.pInputSurface=renderer.inputViews[renderer.activeUploadSurface];
                Check(renderer.processVideo(stream),"VSR rate blit");
                if(n+1==pace*2){
                    const auto rendered=OutputPixels(renderer);
                    if(phase==0)off=rendered;
                    std::printf("rate format=%s nominal=%d pace=%d phase=%u on=%d state=%d visible=%d shown=%d focus=%d actual=%.1f ",
                        rgb?"RGB24":"YUY2",nominal,pace,phase,int(on),int(renderer.vsrState),int(visible),shown,
                        int(GetForegroundWindow()==window),
                        n/duration<double>(steady_clock::now()-start).count());
                    PrintPixelDifference(off,rendered,"against OFF");
                    std::fflush(stdout);
                }
                if(visible){
                    const auto hr=renderer.swapChain->Present(0,renderer.allowTearing?DXGI_PRESENT_ALLOW_TEARING:0);
                    Check(hr,"VSR rate present");
                    shown+=hr==S_OK;
                }else renderer.context->Flush();
                std::this_thread::sleep_until(start+microseconds((n+1)*1'000'000LL/pace));
            }
        }
    }
    DestroyWindow(window);
    UnregisterClassW(cls,instance);
    return 0;
}

static std::ofstream g_liveVsrTrace;
#include "VsrLivePerf.inl"
static std::wstring g_vsrFixtureTitle;
static std::wstring g_vsrFixtureVideo;
static constexpr wchar_t kPeerFrames[] = L"LLCV VSR fixture presents";
static constexpr wchar_t kPeerMeasured[] = L"LLCV VSR fixture pixels checked";
static constexpr wchar_t kPeerDiff[] = L"LLCV VSR fixture changed pixels";
static constexpr UINT kPausePeerVideo = WM_APP + 0x64;
static constexpr wchar_t kPeerPaused[] = L"LLCV VSR fixture paused";
static int g_vsrFocusSamplePhase=-1;
static bool g_vsrFocusBackgroundRearm=false;
static void FocusLiveVsr(HWND window);
static void SampleLiveVsr(DirectD3D11Renderer& renderer, D3D11_VIDEO_PROCESSOR_STREAM& stream) {
    using namespace std::chrono;
    using namespace llcv::vsr;
    static const auto start=steady_clock::now();
    static int written=-1,previous=-1,draws=0;
    const auto ms=duration_cast<milliseconds>(steady_clock::now()-start).count();
    const int phase=int(ms/2150);
    if(phase!=previous){
        if(previous>=0)g_liveVsrTrace<<"phase "<<previous<<" draws="<<draws<<'\n'<<std::flush;
        if(!g_vsrFixtureTitle.empty()){
            const auto viewer=GetAncestor(g_videoHost,GA_ROOT);
            const bool background=phase%2!=0 || (phase==2&&g_vsrFocusBackgroundRearm);
            const HWND target=background?FindWindowW(L"LLCV_VSR_FOCUS_FIXTURE",g_vsrFixtureTitle.c_str())
                                        :viewer;
            if(target)FocusLiveVsr(target);
            if (g_vsrFocusSamplePhase==4 && (phase==1 || phase==2))
                PostMessageW(viewer,WM_KEYDOWN,VK_F6,1);
        }else if(previous>=0 && g_vsrFocusSamplePhase<0){
            // Deliver the real UI shortcut instead of mutating the render setting.
            PostMessageW(GetAncestor(g_videoHost,GA_ROOT),WM_KEYDOWN,VK_F6,1);
        }
        previous=phase;
        draws=0;
    }
    ++draws;
    if(ms%2150<1550 || phase==written)return;
    written=phase;
    g_liveVsrTrace<<"capture="<<renderer.captureWidth<<'x'<<renderer.captureHeight
        <<" nominal="<<renderer.captureFps<<" output="<<renderer.outputWidth<<'x'<<renderer.outputHeight
        <<" DXGI_input="<<unsigned(renderer.inputFormat)<<" HDR="<<renderer.hdrOutput
        <<" foreground="<<(GetForegroundWindow()==GetAncestor(g_videoHost,GA_ROOT))
        <<" minimized="<<(IsIconic(GetAncestor(g_videoHost,GA_ROOT))!=FALSE)
        <<" suspended="<<renderer.vsrSuspended
        <<" uptime="<<GetTickCount64()
        <<" phase="<<phase<<" eligible="<<renderer.vsrEligible<<" state="<<unsigned(renderer.vsrState)
        <<" draws="<<draws<<" elapsed="<<ms;
    if(renderer.vsrState==State::Requested && (g_vsrFocusSamplePhase<0 || phase==g_vsrFocusSamplePhase ||
                                               (g_vsrFocusSamplePhase==4 && phase==2))){
        const auto active=OutputPixels(renderer);
        const auto requestOff=SetRequest(renderer.videoContext,renderer.processor,false);
        if(requestOff==S_OK){
            const auto blitOff=renderer.videoContext->VideoProcessorBlt(renderer.processor,renderer.outputView,0,1,&stream);
            if(blitOff==S_OK){
                const auto off=OutputPixels(renderer);
                size_t changed=0;
                for(size_t i=0;i<off.size();i+=4)
                    changed+=active[i]!=off[i] || active[i+1]!=off[i+1] || active[i+2]!=off[i+2];
                g_liveVsrTrace<<" paired_diff="<<changed<<'/'<<off.size()/4;
            }else g_liveVsrTrace<<" off_blit="<<std::hex<<unsigned(blitOff)<<std::dec;
        }else g_liveVsrTrace<<" off_request="<<std::hex<<unsigned(requestOff)<<std::dec;
        const auto reenable=SetRequest(renderer.videoContext,renderer.processor,true);
        g_liveVsrTrace<<" restore_request="<<std::hex<<unsigned(reenable)<<std::dec;
        if(reenable==S_OK)renderer.processVideo(stream);
    }
    g_liveVsrTrace<<'\n'<<std::flush;
}

static void FocusLiveVsr(HWND window) {
    SetForegroundWindow(window);
    if(GetForegroundWindow()!=window){
        const DWORD self=GetCurrentThreadId();
        const DWORD foreground=GetWindowThreadProcessId(GetForegroundWindow(),nullptr);
        if(foreground && foreground!=self && AttachThreadInput(self,foreground,TRUE)){
            BringWindowToTop(window);
            SetForegroundWindow(window);
            AttachThreadInput(self,foreground,FALSE);
        }
    }
}

static void CALLBACK RestoreLiveVsrFixture(HWND window, UINT, UINT_PTR timer, DWORD) {
    KillTimer(window,timer);
    ShowWindow(window,SW_RESTORE);
    FocusLiveVsr(window);
}

static void CALLBACK MinimizeLiveVsrFixture(HWND window, UINT, UINT_PTR timer, DWORD) {
    KillTimer(window,timer);
    ShowWindow(window,SW_MINIMIZE);
    SetTimer(window,timer,2400,RestoreLiveVsrFixture);
}

static void SetUpLiveVsrMinimize(HWND window) {
    FocusLiveVsr(window);
    SetTimer(window,0x2591,2800,MinimizeLiveVsrFixture);
}

static void SetUpLiveFocusFixture(HWND window) {
    MONITORINFO monitor{sizeof(monitor)};
    if(!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor))return;
    FocusLiveVsr(window);
    g_vsrFixtureTitle=L"LLCV VSR focus "+std::to_wstring(GetCurrentProcessId());
    wchar_t exe[32768]{};
    if(!GetModuleFileNameW(nullptr,exe,ARRAYSIZE(exe)))return;
    const int peerWidth=g_vsrFixtureVideo.empty()?100:1600;
    auto args=L"\""+std::wstring(exe)+L"\" --rate-focus-fixture "+
        std::to_wstring(GetCurrentProcessId())+L" "+std::to_wstring(monitor.rcWork.right-peerWidth)
        +L" "+std::to_wstring(monitor.rcWork.top+30);
    if(!g_vsrFixtureVideo.empty())args+=L" "+g_vsrFixtureVideo;
    STARTUPINFOW startup{};startup.cb=sizeof(startup);
    PROCESS_INFORMATION process{};
    if(CreateProcessW(exe,args.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process)){
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
}

static int RunPeerVideoFixture(HWND window,std::string_view mode) {
    using namespace std::chrono;
    using namespace llcv::vsr;
    constexpr int width=1280,height=720;
    const bool requestVsr=mode=="vsr", drawVideo=mode!="render";
    const unsigned fps=mode=="plain30"?30u:60u;
    Check(CoInitializeEx(nullptr,COINIT_MULTITHREADED),"peer video COM");
    g_settings={};
    g_settings.pixelPerfect=false;
    g_settings.scalingMode=ScalingMode::Smooth;
    g_settings.presentationMode=PresentationMode::AllowTearing;
    g_settings.capturePreset=VideoPreset::R1280x720;
    g_settings.videoPreset=VideoPreset::R1920x1080;
    g_settings.displayMatchesCapture=false;
    g_vsrMode.store(!drawVideo?Mode::Disabled:requestVsr?Mode::On:Mode::Off);
    LatchVideoResolutionPlan();
    auto run=[&]{
        DirectD3D11Renderer renderer;
        Check(renderer.initialize(window,width,height,static_cast<int>(fps),VideoPixelFormat::Yuy2),"peer video renderer");
        Require(renderer.vsrEligible,"peer VSR eligible");
        std::array<std::vector<BYTE>,12> images;
        for(size_t i=0;drawVideo && i<images.size();++i){
            auto& image=images[i];
            image.resize(size_t(width)*height*2);
            for(int y=0;y<height;++y)for(int x=0;x<width;++x){
                const int u=x+int(i)*3;
                const auto at=(size_t(y)*width+x)*2;
                image[at]=BYTE(16+(u/3+y/5+((u/40+y/40)%2)*90)%220);
                image[at+1]=128;
            }
        }
        unsigned frames=0, focused=0;
        bool sampled=false;
        const auto started=steady_clock::now();
        for(unsigned frame=0;frame<fps*12;++frame){
            MSG message{};
            while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){
                if(message.message==WM_QUIT)return;
                DispatchMessageW(&message);
            }
            if(GetPropW(window,kPeerPaused)){
                std::this_thread::sleep_until(started+microseconds((frame+1)*1'000'000LL/fps));
                continue;
            }
            D3D11_VIDEO_PROCESSOR_STREAM stream{};
            if(drawVideo){
                renderer.upload(images[frame%images.size()].data(),width*2);
                stream.Enable=TRUE;stream.pInputSurface=renderer.inputViews[renderer.activeUploadSurface];
                Check(renderer.processVideo(stream),"peer video draw");
            }else{
                const float gray=static_cast<float>(frame%60)/60.0f;
                const float color[4]{gray,1.0f-gray,0.5f,1.0f};
                renderer.context->ClearRenderTargetView(renderer.backBufferRenderTarget,color);
            }
            if(drawVideo && !sampled && GetForegroundWindow()==window && ++focused>=fps*3/4){
                sampled=true;
                const auto actual=OutputPixels(renderer);
                Check(SetRequest(renderer.videoContext,renderer.processor,false),"peer video OFF control");
                Check(renderer.processVideo(stream),"peer video OFF draw");
                const auto plain=OutputPixels(renderer);
                size_t different=0;
                for(size_t i=0;i<plain.size();i+=4)
                    different+=actual[i]!=plain[i] || actual[i+1]!=plain[i+1] || actual[i+2]!=plain[i+2];
                if(different)SetPropW(window,kPeerDiff,reinterpret_cast<HANDLE>(different));
                Check(SetRequest(renderer.videoContext,renderer.processor,requestVsr),"restore peer video");
                Check(renderer.processVideo(stream),"restore peer frame");
                SetPropW(window,kPeerMeasured,reinterpret_cast<HANDLE>(1));
            }
            const auto hr=renderer.swapChain->Present(0,renderer.allowTearing?DXGI_PRESENT_ALLOW_TEARING:0);
            Check(hr,"peer video present");
            if(hr==S_OK && ++frames%15==0)SetPropW(window,kPeerFrames,
                reinterpret_cast<HANDLE>(static_cast<uintptr_t>(frames)));
            std::this_thread::sleep_until(started+microseconds((frame+1)*1'000'000LL/fps));
        }
    };
    run();
    if(IsWindow(window))DestroyWindow(window);
    CoUninitialize();
    return 0;
}

static int RunLiveFocusFixture(const char* owner,const char* x,const char* y,const std::string_view video) {
    if(!video.empty() && video!="plain" && video!="vsr" && video!="static" &&
       video!="render" && video!="plain30")return 2;
    auto instance=GetModuleHandleW(nullptr);
    WNDCLASSW wc{};
    wc.hInstance=instance;wc.hbrBackground=GetSysColorBrush(COLOR_WINDOW);
    wc.lpszClassName=L"LLCV_VSR_FOCUS_FIXTURE";
    wc.lpfnWndProc=[](HWND hwnd,UINT message,WPARAM wp,LPARAM lp)->LRESULT{
        if(message==kPausePeerVideo){
            SetPropW(hwnd,kPeerPaused,reinterpret_cast<HANDLE>(1));
            return 0;
        }
        if(message==WM_TIMER || message==WM_CLOSE){DestroyWindow(hwnd);return 0;}
        if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
        return DefWindowProcW(hwnd,message,wp,lp);
    };
    if(!RegisterClassW(&wc))return 2;
    const auto title=L"LLCV VSR focus "+std::to_wstring(std::strtoul(owner,nullptr,10));
    const HWND window=CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,title.c_str(),
        WS_POPUP|(video.empty()?WS_BORDER:0),std::atoi(x),std::atoi(y),
        video.empty()?96:1600,video.empty()?35:900,nullptr,nullptr,instance,nullptr);
    if(!window)return 2;
    ShowWindow(window,SW_SHOWNOACTIVATE);
    if(!video.empty() && video!="static")return RunPeerVideoFixture(window,video);
    SetTimer(window,1,12000,nullptr);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0)DispatchMessageW(&msg);
    return 0;
}

namespace {
using llcv::vsr::Mode;
using llcv::vsr::State;
using llcv::vsr::SetRequest;
static size_t ChangedRgbPixels(const std::vector<BYTE>& a, const std::vector<BYTE>& b) {
    Require(a.size()==b.size(),"VSR comparison dimensions");
    size_t changed=0;
    for(size_t i=0;i<a.size();i+=4)
        changed+=a[i]!=b[i] || a[i+1]!=b[i+1] || a[i+2]!=b[i+2];
    return changed;
}
struct VsrFocusTrial {
    int offWhileAway = -1; // -1 = collect the no-reset baseline; 0 = OFF after return; 1 = before return.
    unsigned framesBeforeOff = 0, plainFrames = 0;
    unsigned presented = 0, returnedAt = 0, offAt = 0;
    uint64_t started = 0, returnedMs = 0, enabledMs = 0;
    bool left = false, returned = false, requestedOff = false, requestedOn = false, sampled = false;
    bool sawBackground = false;
    bool coverViewport = false;
    bool pausePeerOnReturn = false, returnFocus = true;
    bool nativeAudit = false, outputAudit = false, steadyFocus = false;
    bool comparePixels = true;
    bool generatedSampled = false;
    size_t nativeSample = 0;
    uint64_t nativeOneShotMs = 0;

    void AuditNative(DirectD3D11Renderer& renderer, ID3D11VideoProcessor* plain,
                     UINT frameIndex, D3D11_VIDEO_PROCESSOR_STREAM& stream,
                     const std::vector<BYTE>& actual) {
        auto* native=renderer.diagnosticVsrNative.Get();
        Require(native!=nullptr,"VSR native audit needs the split path");
        const auto nativeActual=OutputPixels(renderer,native);
        D3D11_TEXTURE2D_DESC nativeDesc{}, finalDesc{};
        native->GetDesc(&nativeDesc);
        renderer.backBuffer->GetDesc(&finalDesc);
        finalDesc.BindFlags=D3D11_BIND_RENDER_TARGET;
        finalDesc.MiscFlags=0;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> nativeOff, finalOff;
        Check(renderer.device->CreateTexture2D(&nativeDesc,nullptr,&nativeOff),"native OFF comparison texture");
        Check(renderer.device->CreateTexture2D(&finalDesc,nullptr,&finalOff),"scaled OFF comparison texture");
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> offSrv;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> offRtv;
        Microsoft::WRL::ComPtr<ID3D11VideoProcessorOutputView> offVp;
        D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC view{};
        view.ViewDimension=D3D11_VPOV_DIMENSION_TEXTURE2D;
        Check(renderer.videoDevice->CreateVideoProcessorOutputView(nativeOff.Get(),renderer.enumerator,&view,&offVp),
              "native OFF comparison output");
        Check(renderer.device->CreateShaderResourceView(nativeOff.Get(),nullptr,&offSrv),"native OFF comparison shader view");
        Check(renderer.device->CreateRenderTargetView(finalOff.Get(),nullptr,&offRtv),"scaled OFF comparison target");
        Check(renderer.videoContext->VideoProcessorBlt(plain,offVp.Get(),frameIndex,1,&stream),"native OFF comparison blit");
        renderer.drawDiagnosticVsrNative(offSrv.Get(),offRtv.Get());
        g_liveVsrTrace << " native_diff=" << ChangedRgbPixels(nativeActual,OutputPixels(renderer,nativeOff.Get()))
                       << '/' << nativeActual.size()/4
                       << " final_diff=" << ChangedRgbPixels(actual,OutputPixels(renderer,finalOff.Get()))
                       << '/' << actual.size()/4;
    }

    void BeforeFrame(DirectD3D11Renderer& renderer) {
        const auto now = GetTickCount64();
        if (!started) started = now;
        const auto elapsed = now - started;
        const HWND viewer = GetAncestor(g_videoHost, GA_ROOT);
        if (steadyFocus) return;
        const HWND other = FindWindowW(L"LLCV_VSR_FOCUS_FIXTURE", g_vsrFixtureTitle.c_str());
        if (returnFocus && elapsed >= 1500 && elapsed < 3750 && other && !left) {
            if (coverViewport) {
                RECT bounds{};
                if (GetWindowRect(viewer, &bounds))
                    SetWindowPos(other, HWND_TOP, bounds.left, bounds.top,
                                 (bounds.right - bounds.left) / 2, bounds.bottom - bounds.top,
                                 SWP_NOACTIVATE);
            }
            FocusLiveVsr(other);
            left = GetForegroundWindow() == other;
        }
        sawBackground |= other && GetForegroundWindow() == other;
        if (elapsed >= 3750 && !returned) {
            FocusLiveVsr(viewer);
            if (GetForegroundWindow() == viewer) {
                returned = true;
                returnedAt = presented;
                returnedMs = now;
                if (pausePeerOnReturn && other) PostMessageW(other, kPausePeerVideo, 0, 0);
                g_liveVsrTrace << "returned=" << elapsed << " presents=" << presented
                               << " background=" << sawBackground << '\n' << std::flush;
                DEVMODEW display{};
                display.dmSize = sizeof(display);
                MONITORINFOEXW monitor{};
                monitor.cbSize = sizeof(monitor);
                if (GetMonitorInfoW(MonitorFromWindow(viewer, MONITOR_DEFAULTTONEAREST), &monitor) &&
                    EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &display))
                    g_liveVsrTrace << "display=" << display.dmPelsWidth << 'x' << display.dmPelsHeight
                                   << " hz=" << display.dmDisplayFrequency << '\n' << std::flush;
            }
        }
        if (!requestedOff && offWhileAway >= 0 &&
            (offWhileAway ? left && !returned && GetForegroundWindow() == other
                          : returned && presented - returnedAt >= framesBeforeOff)) {
            g_vsrMode.store(Mode::Off);
            requestedOff = true;
            offAt = presented;
            g_liveVsrTrace << "off=" << elapsed << " presents=" << presented
                           << " foreground=" << (GetForegroundWindow() == viewer) << '\n' << std::flush;
        } else if (offWhileAway >= 0 && requestedOff && !requestedOn && returned &&
                   GetForegroundWindow() == viewer && renderer.vsrState == State::Off &&
                   presented - offAt >= plainFrames &&
                   (!offWhileAway || presented - returnedAt >= framesBeforeOff)) {
            g_vsrMode.store(Mode::On);
            requestedOn = true;
            enabledMs = now;
            g_liveVsrTrace << "on=" << elapsed << " foreground_presents=" << presented - returnedAt
                           << " off_presents=" << presented - offAt << '\n' << std::flush;
        }
    }

    void AfterFrame(DirectD3D11Renderer& renderer, D3D11_VIDEO_PROCESSOR_STREAM& stream, bool midpoint = false) {
        const auto now = GetTickCount64();
        const auto since = offWhileAway < 0 ? returnedMs : enabledMs;
        if (midpoint) {
            if (generatedSampled || now - started < 6500) return;
            generatedSampled = true;
        } else if (nativeAudit || outputAudit) {
            constexpr std::array<uint64_t,4> checkpoints{1250,3250,5250,8000};
            if (nativeOneShotMs) {
                if (nativeSample || now-started<nativeOneShotMs) return;
            } else if (nativeSample>=checkpoints.size() || now-started<checkpoints[nativeSample]) return;
            ++nativeSample;
        } else {
            if (sampled || !since || now - since < 1500) return;
            sampled = true;
        }
        const HWND viewer = GetAncestor(g_videoHost, GA_ROOT);
        g_liveVsrTrace << "sample=" << now - started << " background=" << sawBackground
                       << " foreground=" << (GetForegroundWindow() == viewer)
                       << " presents=" << presented << " state=" << unsigned(renderer.vsrState)
                       << " capture=" << renderer.captureWidth << 'x' << renderer.captureHeight
                       << " fps=" << renderer.captureFps << " output=" << renderer.outputWidth
                       << 'x' << renderer.outputHeight << " vp_format=" << unsigned(renderer.inputFormat)
                       << " map_failures=" << renderer.diagnosticMapFailures
                       << " split=" << bool(renderer.diagnosticVsrNative);
        if (midpoint) g_liveVsrTrace << " generated_frame=1";
#if defined(LLCV_RIFE_TEST) && defined(LLCV_RIFE_OPTIONAL)
        if (g_vsrDiagnosticUseCapturePolicy)
            g_liveVsrTrace << " base_fps=" << g_settings.videoFrameRate
                           << " vsr_fps=" << g_settings.vsrCaptureFrameRate
                           << " auto_content=" << renderer.autoFpsCaptureRate;
#endif
        if (nativeAudit || outputAudit)
            g_liveVsrTrace << " rearm=" << renderer.vsrRearmPending
                           << " suspended=" << renderer.vsrSuspended;
#if defined(LLCV_RIFE_TEST) && defined(LLCV_RIFE_OPTIONAL)
        if (outputAudit && llcv::rife_test::componentsEnabled.load())
            g_liveVsrTrace << " generated=" << llcv::rife_test::generated.load()
                           << " late=" << llcv::rife_test::late.load()
                           << " busy=" << llcv::rife_test::busy.load()
                           << " vfg_state=" << unsigned(llcv::rife_test::status.load())
                           << " vfg_block=" << unsigned(g_vfgPresentationBlock.load())
                           << " display_hz=" << renderer.VfgRefreshHz();
#endif
        if(!g_vsrFixtureVideo.empty()){
            const HWND peer=FindWindowW(L"LLCV_VSR_FOCUS_FIXTURE",g_vsrFixtureTitle.c_str());
            g_liveVsrTrace << " peer_presents=" << (peer?reinterpret_cast<uintptr_t>(GetPropW(peer,kPeerFrames)):0)
                           << " peer_measured=" << (peer?reinterpret_cast<uintptr_t>(GetPropW(peer,kPeerMeasured)):0)
                           << " peer_diff=" << (peer?reinterpret_cast<uintptr_t>(GetPropW(peer,kPeerDiff)):0)
                           << " peer_paused=" << (peer&&GetPropW(peer,kPeerPaused)!=nullptr);
        }
        // Compare the same uploaded input against a separate processor. Do
        // not turn the live processor OFF to inspect its current output.
        if (comparePixels &&
            (nativeAudit || outputAudit || ((sawBackground || !returnFocus) && GetForegroundWindow() == viewer)) &&
            renderer.vsrState == State::Requested) {
            const auto actual = OutputPixels(renderer);
            Microsoft::WRL::ComPtr<ID3D11VideoProcessor> plain;
            Check(renderer.videoDevice->CreateVideoProcessor(renderer.enumerator, 0, &plain), "plain VSR control");
            auto* context = renderer.videoContext;
            auto* source = renderer.processor;
            BOOL enabled = FALSE;
            RECT rect{};
            context->VideoProcessorGetStreamSourceRect(source, 0, &enabled, &rect);
            context->VideoProcessorSetStreamSourceRect(plain.Get(), 0, enabled, &rect);
            context->VideoProcessorGetStreamDestRect(source, 0, &enabled, &rect);
            context->VideoProcessorSetStreamDestRect(plain.Get(), 0, enabled, &rect);
            context->VideoProcessorGetOutputTargetRect(source, &enabled, &rect);
            context->VideoProcessorSetOutputTargetRect(plain.Get(), enabled, &rect);
            BOOL backgroundYuv = FALSE;
            D3D11_VIDEO_COLOR background{};
            context->VideoProcessorGetOutputBackgroundColor(source, &backgroundYuv, &background);
            context->VideoProcessorSetOutputBackgroundColor(plain.Get(), backgroundYuv, &background);
            context->VideoProcessorSetStreamAutoProcessingMode(plain.Get(), 0, FALSE);
            if (renderer.rgbInput) {
                auto* context1 = renderer.videoContext1;
                DXGI_COLOR_SPACE_TYPE color{};
                context1->VideoProcessorGetStreamColorSpace1(source, 0, &color);
                context1->VideoProcessorSetStreamColorSpace1(plain.Get(), 0, color);
                context1->VideoProcessorGetOutputColorSpace1(source, &color);
                context1->VideoProcessorSetOutputColorSpace1(plain.Get(), color);
                BOOL mirror = FALSE, x = FALSE, y = FALSE;
                context1->VideoProcessorGetStreamMirror(source, 0, &mirror, &x, &y);
                context1->VideoProcessorSetStreamMirror(plain.Get(), 0, mirror, x, y);
            } else {
                D3D11_VIDEO_PROCESSOR_COLOR_SPACE color{};
                context->VideoProcessorGetStreamColorSpace(source, 0, &color);
                context->VideoProcessorSetStreamColorSpace(plain.Get(), 0, &color);
                context->VideoProcessorGetOutputColorSpace(source, &color);
                context->VideoProcessorSetOutputColorSpace(plain.Get(), &color);
            }
            const auto edge = D3D11_VIDEO_PROCESSOR_FILTER_EDGE_ENHANCEMENT;
            if (renderer.sharpScalingActive) {
                INT level = 0;
                context->VideoProcessorGetStreamFilter(source, 0, edge, &enabled, &level);
                context->VideoProcessorSetStreamFilter(plain.Get(), 0, edge, enabled, level);
            }
            const auto off = SetRequest(context, plain.Get(), false);
            Check(off, "explicit OFF on plain control");
            const auto frameIndex=DirectD3D11Renderer::diagnosticFrameIndices?stream.InputFrameOrField:0;
            if (nativeAudit) {
                AuditNative(renderer,plain.Get(),frameIndex,stream,actual);
                g_liveVsrTrace << '\n' << std::flush;
                return;
            }
            Check(context->VideoProcessorBlt(plain.Get(), renderer.outputView, frameIndex, 1, &stream), "plain VSR control blit");
            renderer.drawDiagnosticVsrNative();
            const auto reference = OutputPixels(renderer);
            g_liveVsrTrace << " separate_diff=" << ChangedRgbPixels(actual, reference) << '/' << actual.size()/4;
            if (midpoint || (outputAudit && !nativeOneShotMs && nativeSample < 4)) {
                // Until the last sample, restore the recorded live image
                // without reconfiguring the live processor.
                Check(context->VideoProcessorBlt(source, renderer.outputView, frameIndex, 1, &stream), "redraw live VSR frame");
                renderer.drawDiagnosticVsrNative();
                g_liveVsrTrace << '\n' << std::flush;
                return;
            }
            // Calibrate the separate OFF processor against the live processor
            // changed to OFF *after* saving the measurement; the trial is over.
            Check(SetRequest(context, source, false), "turn off captured VSR control");
            Check(context->VideoProcessorBlt(source, renderer.outputView, frameIndex, 1, &stream), "live processor OFF blit");
            renderer.drawDiagnosticVsrNative();
            const auto liveOff = OutputPixels(renderer);
            g_liveVsrTrace << " paired_diff=" << ChangedRgbPixels(actual, liveOff)
                           << '/' << actual.size()/4 << " off_controls_diff=" << ChangedRgbPixels(reference, liveOff);
            Check(SetRequest(context, source, true), "restore VSR request");
            Check(context->VideoProcessorBlt(source, renderer.outputView, frameIndex, 1, &stream), "restore live frame");
            renderer.drawDiagnosticVsrNative();
        }
        g_liveVsrTrace << '\n' << std::flush;
    }
} g_vsrFocusTrial;
} // namespace

static int RunVsrLiveActivation(const std::string_view rate, const char* tracePath,
                                const char* referencePath, const std::string_view focus) {
    const int fps=rate=="120"?120:rate=="100"?100:rate=="90"?90:rate=="60"?60:rate=="30"?30:0;
    const auto sourceUpload=CommandLineOptionValue(L"--vsr-rgb24-upload");
    using Upload=DirectD3D11Renderer::DiagnosticRgb24Upload;
    if(sourceUpload==L"cpu-rgba")DirectD3D11Renderer::diagnosticRgb24Upload=Upload::CpuRgba;
    else if(sourceUpload==L"cpu-bgrx")DirectD3D11Renderer::diagnosticRgb24Upload=Upload::CpuBgrx;
    else if(sourceUpload==L"cpu-bgra")DirectD3D11Renderer::diagnosticRgb24Upload=Upload::CpuBgra;
    else if(sourceUpload==L"gpu-bgra")DirectD3D11Renderer::diagnosticRgb24Upload=Upload::GpuBgra;
    else if(sourceUpload==L"cpu-ayuv")DirectD3D11Renderer::diagnosticRgb24Upload=Upload::CpuAyuv;
    else if(sourceUpload==L"cpu-y410")DirectD3D11Renderer::diagnosticRgb24Upload=Upload::CpuY410;
    else if(sourceUpload==L"frozen-rgba")DirectD3D11Renderer::diagnosticRgb24Upload=Upload::FrozenRgba;
    else if(sourceUpload==L"frozen-raw")DirectD3D11Renderer::diagnosticRgb24Upload=Upload::FrozenRaw;
    else if(sourceUpload==L"upload-only")DirectD3D11Renderer::diagnosticRgb24Upload=Upload::UploadOnly;
    else if(sourceUpload==L"dynamic")DirectD3D11Renderer::diagnosticRgb24Upload=Upload::Dynamic;
    else if(sourceUpload==L"plain-update")DirectD3D11Renderer::diagnosticRgb24Upload=Upload::PlainUpdate;
    else if(!sourceUpload.empty())return 2;
    const auto vpPolicy=CommandLineOptionValue(L"--vsr-test-processor");
    if(vpPolicy==L"nominal60")DirectD3D11Renderer::diagnosticNominal60=true;
    else if(vpPolicy==L"speed")DirectD3D11Renderer::diagnosticVideoUsage=D3D11_VIDEO_USAGE_OPTIMAL_SPEED;
    else if(vpPolicy==L"quality")DirectD3D11Renderer::diagnosticVideoUsage=D3D11_VIDEO_USAGE_OPTIMAL_QUALITY;
    else if(vpPolicy==L"indices")DirectD3D11Renderer::diagnosticFrameIndices=true;
    else if(!vpPolicy.empty())return 2;
    const bool focusTrial = focus.starts_with("matrix-");
    g_vsrDiagnosticUseCapturePolicy=CommandLineOptionValue(L"--vsr-live-policy")==L"on";
    const auto contentMode=CommandLineOptionValue(L"--vsr-live-content");
    if(!contentMode.empty() && contentMode!=L"auto" && contentMode!=L"manual")return 2;
    g_vsrDiagnosticAutoContent=contentMode!=L"manual";
    const auto vfgAdmission=CommandLineOptionValue(L"--vsr-live-vfg-admission");
    if(!vfgAdmission.empty() && vfgAdmission!=L"legacy" && vfgAdmission!=L"early")return 2;
    g_vsrDiagnosticLegacyVfgAdmission=vfgAdmission==L"legacy";
    const auto vfgPriority=CommandLineOptionValue(L"--vsr-live-vfg-original-priority");
    if(!vfgPriority.empty() && vfgPriority!=L"on" && vfgPriority!=L"off")return 2;
    g_vsrDiagnosticNoVfgOriginalPriority=vfgPriority==L"off";
    const auto cadenceCsv=CommandLineOptionValue(L"--vsr-live-cadence-csv");
    const auto admissionCsv=CommandLineOptionValue(L"--vsr-live-admission-csv");
    struct AdmissionSample { int64_t arrival, taken, waitingSince; };
    static std::vector<AdmissionSample> admissions;
    if(!admissionCsv.empty()){
        if(cadenceCsv.empty())return 2;
        admissions.reserve(4096);
        DirectD3D11Renderer::afterDiagnosticAdmission =
            [](int64_t arrival,int64_t taken,int64_t waitingSince) {
                if(admissions.size()<admissions.capacity())admissions.push_back({arrival,taken,waitingSince});
            };
    }
    const auto cadencePattern=CommandLineOptionValue(L"--vsr-live-cadence-pattern");
    if(!cadencePattern.empty() &&
       ((cadencePattern!=L"on" && cadencePattern!=L"native60") ||
        cadenceCsv.empty() || !g_vsrDiagnosticUseCapturePolicy || fps!=60)) return 2;
    g_vfgCadencePattern=!cadencePattern.empty();
    g_vfgCadenceNative60Pattern=cadencePattern==L"native60";
    struct CadenceSample {
        bool same;
        uint64_t sequence;
        int64_t arrival;
        int fps;
        unsigned slot;
    };
    static std::vector<CadenceSample> cadence;
    if(!cadenceCsv.empty()) {
        if(!g_vsrDiagnosticAutoContent) return 2;
        cadence.reserve(4096);
        DirectD3D11Renderer::afterDiagnosticCadence =
            [](bool same,uint64_t sequence,int64_t arrival,int matchedFps,unsigned slot) {
                if(cadence.size()<cadence.capacity()) cadence.push_back({same,sequence,arrival,matchedFps,slot});
            };
        g_vsrDiagnosticSmokeTenths=admissionCsv.empty() ? 300 : 100;
    }
    const bool perf = CommandLineOptionValue(L"--vsr-live-perf") == L"on";
    if (perf && !focusTrial) return 2;
    const auto nativeAudit = CommandLineOptionValue(L"--vsr-native-audit");
    if (!nativeAudit.empty()) {
        const bool late = nativeAudit==L"steady-late";
        if (!focusTrial || perf || (nativeAudit!=L"steady" && nativeAudit!=L"switch" && !late) ||
            CommandLineOptionValue(L"--vsr-test-playback")!=L"split") return 2;
        g_vsrFocusTrial.nativeAudit=true;
        g_vsrFocusTrial.steadyFocus=nativeAudit==L"steady" || late;
        if (late) g_vsrFocusTrial.nativeOneShotMs=8000;
    }
    const auto outputAudit = CommandLineOptionValue(L"--vsr-output-audit");
    if (!outputAudit.empty()) {
        if (!focusTrial || perf || !nativeAudit.empty() ||
            (outputAudit!=L"steady-late" && outputAudit!=L"switch-late" &&
             outputAudit!=L"steady-sequence" && outputAudit!=L"steady-metrics")) return 2;
        g_vsrFocusTrial.outputAudit=true;
        g_vsrFocusTrial.steadyFocus=outputAudit!=L"switch-late";
        g_vsrFocusTrial.comparePixels=outputAudit!=L"steady-metrics";
        if(outputAudit==L"steady-late" || outputAudit==L"switch-late")g_vsrFocusTrial.nativeOneShotMs=8000;
    }
    const auto vfg = CommandLineOptionValue(L"--vsr-live-vfg");
#if defined(LLCV_RIFE_TEST) && defined(LLCV_RIFE_OPTIONAL)
    if (!vfg.empty()) {
        if ((vfg!=L"low" && vfg!=L"medium") ||
            CommandLineOptionValue(L"--smoke-test-frame-interpolation")!=L"vfg") return 2;
        llcv::rife_test::SelectScale(vfg==L"low" ? llcv::rife_test::Scale::VfgLow :
                                                llcv::rife_test::Scale::VfgMedium);
    }
#else
    if(!vfg.empty())return 2;
#endif
    const auto vfgTrace=CommandLineOptionValue(L"--vsr-live-vfg-trace");
    const auto presentCsv=CommandLineOptionValue(L"--vsr-live-vfg-present-csv");
    const auto stallOriginal=CommandLineOptionValue(L"--vsr-live-vfg-stall-original");
    struct PresentSample { int64_t arrival; bool generated, recovering; };
    static std::vector<PresentSample> presents;
    if(!presentCsv.empty()) {
        if(vfg.empty())return 2;
        presents.reserve(8192);
        DirectD3D11Renderer::afterDiagnosticVfgPresent =
            [](int64_t arrival,bool generated,bool recovering) {
                if(presents.size()<presents.capacity())presents.push_back({arrival,generated,recovering});
            };
    }
#ifdef LLCV_VFG_PACING_DIAGNOSTIC
    if(!vfgTrace.empty()) {
        if(vfg.empty())return 2;
        llcv::rife_test::vfgPacingTraceFile=vfgTrace;
    }
    if(!stallOriginal.empty()) {
        if(stallOriginal!=L"on" || presentCsv.empty() || cadenceCsv.empty() || fps!=60 ||
           !g_vsrDiagnosticUseCapturePolicy || !g_vsrDiagnosticAutoContent ||
           CommandLineOptionValue(L"--vsr-test-playback")!=L"vsync")return 2;
        g_vfgCadenceStallOriginal=true;
        g_vsrDiagnosticSmokeTenths=100;
    }
#else
    if(!vfgTrace.empty() || !stallOriginal.empty())return 2;
#endif
    const auto vsrEffect=CommandLineOptionValue(L"--vsr-live-effect");
    if(!vsrEffect.empty() && vsrEffect!=L"on" && vsrEffect!=L"off")return 2;
    const auto testResolution = CommandLineOptionValue(L"--vsr-live-resolution");
    const bool qhdTo4k = testResolution == L"qhd-4k";
    const bool qhdToFhd = testResolution == L"qhd-fhd";
    const bool qhdInput = qhdTo4k || qhdToFhd;
    if (!testResolution.empty() && !qhdInput) return 2;
    auto testFormat = CommandLineOptionValue(L"--vsr-live-format");
    if (testFormat.empty()) testFormat=L"rgb24";
    if (testFormat!=L"rgb24" && testFormat!=L"nv12" && testFormat!=L"yuy2") return 2;
    if (!fps || (!focusTrial && focus!="natural" && focus!="foreground" && focus!="background" &&
                 focus!="alternate-away" && focus!="alternate-back" &&
                 focus!="rearm-away" && focus!="rearm-back" && focus!="minimize")) return 2;
    if (focusTrial) {
        if (focus=="matrix-pre0") g_vsrFocusTrial.offWhileAway=1;
        else if (focus=="matrix-pre12") { g_vsrFocusTrial.offWhileAway=1; g_vsrFocusTrial.framesBeforeOff=12; }
        else if (focus=="matrix-post1") { g_vsrFocusTrial.offWhileAway=0; g_vsrFocusTrial.plainFrames=1; }
        else if (focus=="matrix-post12") { g_vsrFocusTrial.offWhileAway=0; g_vsrFocusTrial.plainFrames=12; }
        else if (focus=="matrix-post60") { g_vsrFocusTrial.offWhileAway=0; g_vsrFocusTrial.plainFrames=60; }
        else if (focus=="matrix-postdelay") {
            g_vsrFocusTrial.offWhileAway=0;
            g_vsrFocusTrial.framesBeforeOff=12;
            g_vsrFocusTrial.plainFrames=12;
        } else if (focus!="matrix-control" && focus!="matrix-auto") return 2;
        const auto placement = CommandLineOptionValue(L"--vsr-focus-placement");
        if (!placement.empty() && placement != L"cover") return 2;
        g_vsrFocusTrial.coverViewport = placement == L"cover";
        g_vsrFixtureVideo = CommandLineOptionValue(L"--vsr-focus-peer");
        if(!g_vsrFixtureVideo.empty() && g_vsrFixtureVideo!=L"plain" && g_vsrFixtureVideo!=L"vsr" &&
           g_vsrFixtureVideo!=L"static" && g_vsrFixtureVideo!=L"render" && g_vsrFixtureVideo!=L"plain30")return 2;
        const auto peerPolicy = CommandLineOptionValue(L"--vsr-focus-peer-policy");
        if(!peerPolicy.empty() && peerPolicy!=L"pause" && peerPolicy!=L"hold-focus")return 2;
        g_vsrFocusTrial.pausePeerOnReturn=peerPolicy==L"pause";
        g_vsrFocusTrial.returnFocus=peerPolicy!=L"hold-focus";
    }
    g_liveVsrTrace.open(tracePath);
    Require(g_liveVsrTrace.is_open(),"open live VSR trace file");
    g_testUserDataDirectory=llcv::test_profile::Directory();
    AppSettings settings{};
    settings.capturePreset=qhdInput ? VideoPreset::R2560x1440 : VideoPreset::R1920x1080;
    settings.videoPreset=qhdTo4k ? VideoPreset::R3840x2160 :
                         qhdToFhd ? VideoPreset::R1920x1080 : VideoPreset::R2560x1440;
    settings.videoFrameRate=fps;
    if(fps==30){
        settings.vsrCaptureFrameRate=30;
        settings.allowUnlistedFps=true;
    }
    settings.displayMatchesCapture=false;
    settings.pixelFormat=testFormat==L"nv12" ? VideoPixelFormat::Nv12 :
                         testFormat==L"yuy2" ? VideoPixelFormat::Yuy2 : VideoPixelFormat::Rgb24;
    settings.preferredUpscaler=llcv::settings::UpscalingMethod::NvidiaVsr;
    settings.vsrEnabled=vsrEffect!=L"off";
    settings.presentationMode=PresentationMode::AllowTearing;
    settings.detectGameFrameRate=false;
    settings.vfgEnabled=false;
    settings.vfgPlaybackEnabled=false;
    settings.volumePercent=0;
    settings.checkForUpdates=false;
    if(std::string_view(referencePath)!="-"){
        const auto reference=llcv::settings::LoadFromIni(std::filesystem::path(referencePath).wstring()).settings;
        settings.pixelPerfect=reference.pixelPerfect;
        settings.relativeWindowSize=reference.relativeWindowSize;
        settings.relativeWindowScalePpm=reference.relativeWindowScalePpm;
        settings.borderlessWindow=reference.borderlessWindow;
        settings.hasWindowPosition=reference.hasWindowPosition;
        settings.windowX=reference.windowX;
        settings.windowY=reference.windowY;
        settings.monitorDevice=reference.monitorDevice;
        settings.preferredDisplayMonitor=reference.preferredDisplayMonitor;
        settings.scalingMode=reference.scalingMode;
        settings.vfgEnabled=reference.vfgEnabled;
        settings.interpolationMethod=reference.interpolationMethod;
    }
    if (qhdInput) {
        settings.pixelPerfect=false;
        settings.relativeWindowSize=false;
        settings.borderlessWindow=true;
    }
    const auto playback=CommandLineOptionValue(L"--vsr-test-playback");
    if(playback==L"vsync")settings.presentationMode=PresentationMode::VSync;
    else if(playback==L"split")DirectD3D11Renderer::diagnosticNativeVsrScale=true;
    else if(playback==L"native"){
        settings.videoPreset=settings.capturePreset;
        settings.relativeWindowSize=false;
        settings.pixelPerfect=true;
    }else if(!playback.empty())return 2;
    Require(llcv::settings::SaveToIni(SettingsPath(),settings),"write isolated live VSR profile");
    DirectD3D11Renderer::afterDiagnosticBlit=SampleLiveVsr;
    if(focus=="foreground")DirectD3D11Renderer::onDiagnosticShow=FocusLiveVsr;
    if(focus=="minimize"){
        DirectD3D11Renderer::onDiagnosticShow=SetUpLiveVsrMinimize;
        g_vsrFocusSamplePhase=2;
    }
    if(focus.starts_with("alternate") || focus.starts_with("rearm")){
        DirectD3D11Renderer::onDiagnosticShow=SetUpLiveFocusFixture;
        g_vsrFocusSamplePhase=focus.starts_with("rearm")?4:focus=="alternate-away"?1:2;
        g_vsrFocusBackgroundRearm=focus=="rearm-away";
    }
    if (focusTrial) {
        DirectD3D11Renderer::skipDiagnosticVsrFocusTracking = focus!="matrix-auto";
        DirectD3D11Renderer::onDiagnosticShow = g_vsrFocusTrial.steadyFocus && g_vsrFixtureVideo.empty()
            ? FocusLiveVsr : SetUpLiveFocusFixture;
        DirectD3D11Renderer::beforeDiagnosticVsr = [](DirectD3D11Renderer& renderer) {g_vsrFocusTrial.BeforeFrame(renderer);};
        DirectD3D11Renderer::afterDiagnosticBlit = [](DirectD3D11Renderer& renderer,D3D11_VIDEO_PROCESSOR_STREAM& stream) {
            g_vsrFocusTrial.AfterFrame(renderer,stream);
        };
        if (!vfg.empty() && g_vsrFocusTrial.outputAudit)
            DirectD3D11Renderer::afterDiagnosticGeneratedBlit =
                [](DirectD3D11Renderer& renderer,D3D11_VIDEO_PROCESSOR_STREAM& stream) {
                    g_vsrFocusTrial.AfterFrame(renderer,stream,true);
                };
        DirectD3D11Renderer::afterDiagnosticPresent = [](HRESULT result) {if (result==S_OK) ++g_vsrFocusTrial.presented;};
        if (perf) {
            DirectD3D11Renderer::beforeDiagnosticUpload = [](DirectD3D11Renderer& renderer) {
                g_vsrLivePerf.Start(renderer,g_vsrFocusTrial.returnedMs);
            };
            DirectD3D11Renderer::afterDiagnosticBlit = [](DirectD3D11Renderer& renderer,D3D11_VIDEO_PROCESSOR_STREAM& stream) {
                g_vsrLivePerf.Finish(renderer);
                g_vsrFocusTrial.AfterFrame(renderer,stream);
            };
            DirectD3D11Renderer::diagnosticFrameLatency = [](int64_t latency) {
                if (latency >= 0 && g_vsrLivePerf.InWindow(g_vsrFocusTrial.returnedMs))
                    g_vsrLivePerf.callbackMs.push_back(double(latency)/1000.0);
            };
        }
    }
    std::wstring args=L"--smoke-test --smoke-test-video-format ";
    args+=testFormat;
    args+=L" --smoke-test-resolution ";
    args+=qhdInput ? L"2560x1440" : L"1920x1080";
    args+=L" --smoke-test-fps "+std::to_wstring(fps);
    g_liveVsrTrace<<"smoke profile: "<<std::filesystem::path(g_testUserDataDirectory).string()<<'\n'<<std::flush;
    const int result = wWinMain(GetModuleHandleW(nullptr),nullptr,args.data(),
                    focus=="background"?SW_SHOWNOACTIVATE:SW_SHOW);
    if(!presentCsv.empty()) {
        Require(!presents.empty(),"VFG present trace has frames");
        std::ofstream out{std::filesystem::path(presentCsv)};
        Require(out.is_open(),"open VFG presentation CSV");
        out<<"arrival_us,generated,recovering\n";
        for(const auto& frame:presents)
            out<<frame.arrival<<','<<frame.generated<<','<<frame.recovering<<'\n';
    }
    if(!admissionCsv.empty()) {
        Require(!admissions.empty(),"presentation admission trace has frames");
        std::ofstream out{std::filesystem::path(admissionCsv)};
        Require(out.is_open(),"open presentation admission CSV");
        out<<"arrival_us,take_us,admission_started_us\n";
        for(const auto& frame : admissions)
            out<<frame.arrival<<','<<frame.taken<<','<<frame.waitingSince<<'\n';
    }
    if(!cadenceCsv.empty()) {
        std::ofstream out{std::filesystem::path(cadenceCsv)};
        Require(out.is_open(),"open capture cadence CSV");
        out<<"same,sequence,arrival_us,matched_fps,slot\n";
        for(const auto& frame : cadence)
            out<<frame.same<<','<<frame.sequence<<','<<frame.arrival<<','<<frame.fps<<','<<frame.slot<<'\n';
    }
    if (perf) g_vsrLivePerf.Log(g_liveVsrTrace);
    return result;
}

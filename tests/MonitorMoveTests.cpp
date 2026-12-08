// Diagnostic harness: real application handlers, simulated Win32 geometry.
// No GPU, DWM, capture device, or physical display link is simulated.
#include <windows.h>
#include <dwmapi.h>
#include <shellscalingapi.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
struct VirtualMonitor { RECT rect; UINT dpi; };
static VirtualMonitor fixtureMonitors[2];
static int connectedMonitors = 2;
static bool reverseMonitorEnumeration = false;
static LONG_PTR simulatedStyle = WS_POPUP;
static RECT simulatedWindowRect;
static POINT cursorPoint;
static bool shiftHeld = false;
static bool simulatedMaximized = false;
static int cornerCalls = 0;
static DWM_WINDOW_CORNER_PREFERENCE cornerPreference = DWMWCP_DEFAULT;
static COLORREF viewerBorderColor = DWMWA_COLOR_DEFAULT;
static BOOL WINAPI FakeIsZoomed(HWND) { return simulatedMaximized; }
static HRESULT WINAPI FakeDwmSetWindowAttribute(HWND, DWORD attribute, LPCVOID data, DWORD size) {
    if (attribute == DWMWA_BORDER_COLOR && size == sizeof(viewerBorderColor))
        viewerBorderColor = *static_cast<const COLORREF*>(data);
    if (attribute == DWMWA_WINDOW_CORNER_PREFERENCE && size == sizeof(cornerPreference)) {
        cornerPreference = *static_cast<const DWM_WINDOW_CORNER_PREFERENCE*>(data);
        ++cornerCalls;
    }
    return S_OK;
}
static SHORT FakeGetAsyncKeyState(int key) { return key == VK_SHIFT && shiftHeld ? static_cast<SHORT>(-32768) : 0; }
static HWND testWindow = reinterpret_cast<HWND>(0x12345);
static BOOL FakeShowWindow(HWND hwnd,int command) {
    if (hwnd!=testWindow) return ShowWindow(hwnd,command);
    if (command==SW_RESTORE) simulatedMaximized=false;
    return TRUE;
}
static HWND simulatedCapture = nullptr;
static int audioDragMoves = 0;
static HWND FakeSetCapture(HWND hwnd) {
    const HWND previous = simulatedCapture; simulatedCapture = hwnd; return previous;
}
static HWND FakeGetCapture() { return simulatedCapture; }
static BOOL FakeReleaseCapture() { simulatedCapture = nullptr; return TRUE; }
static LRESULT FakeSendMessageW(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
static HMONITOR MonitorHandle(int i) { return reinterpret_cast<HMONITOR>(INT_PTR(i + 1)); }
static int MonitorIndex(HMONITOR h) { return h == MonitorHandle(1) ? 1 : 0; }
static HMONITOR FakeMonitorFromPoint(POINT p, DWORD) {
    for (int i=0;i<2;++i) if (PtInRect(&fixtureMonitors[i].rect,p)) return MonitorHandle(i);
    return MonitorHandle(0);
}
static HMONITOR FakeMonitorFromRect(LPCRECT r, DWORD) {
    LONG best=-1; int chosen=0;
    for(int i=0;i<2;++i) {
        RECT overlap{}; IntersectRect(&overlap,r,&fixtureMonitors[i].rect);
        LONG area=(overlap.right-overlap.left)*(overlap.bottom-overlap.top);
        if(area>best) { best=area; chosen=i; }
    }
    return MonitorHandle(chosen);
}
static HMONITOR FakeMonitorFromWindow(HWND,DWORD f) {return FakeMonitorFromRect(&simulatedWindowRect,f);}
static BOOL FakeGetMonitorInfoW(HMONITOR h,LPMONITORINFO info) {
    if ((h!=MonitorHandle(0) && h!=MonitorHandle(1)) || MonitorIndex(h)>=connectedMonitors) return FALSE;
    info->rcMonitor=info->rcWork=fixtureMonitors[MonitorIndex(h)].rect;
    info->dwFlags=h==MonitorHandle(0)?MONITORINFOF_PRIMARY:0;
    if (info->cbSize >= sizeof(MONITORINFOEXW))
        swprintf_s(reinterpret_cast<MONITORINFOEXW*>(info)->szDevice,L"DISPLAY%d",MonitorIndex(h));
    return TRUE;
}
static BOOL FakeEnumDisplayDevicesW(LPCWSTR name,DWORD,PDISPLAY_DEVICEW device,DWORD) {
    swprintf_s(device->DeviceID,L"fake-%d",name && wcscmp(name,L"DISPLAY1")==0 ? 1 : 0);
    wcscpy_s(device->DeviceString,L"Simulated monitor");
    return TRUE;
}
static BOOL FakeEnumDisplayMonitors(HDC,LPCRECT,MONITORENUMPROC callback,LPARAM context) {
    for (int i=0;i<connectedMonitors;++i) {
        int index=reverseMonitorEnumeration && connectedMonitors==2 ? 1-i : i;
        if(!callback(MonitorHandle(index),nullptr,&fixtureMonitors[index].rect,context)) break;
    }
    return TRUE;
}
static HRESULT FakeGetDpiForMonitor(HMONITOR h,MONITOR_DPI_TYPE,UINT* x,UINT* y) {
    *x=*y=fixtureMonitors[MonitorIndex(h)].dpi; return S_OK;
}
static UINT FakeGetDpiForWindow(HWND) {return fixtureMonitors[MonitorIndex(FakeMonitorFromWindow(nullptr,0))].dpi;}
static BOOL FakeGetCursorPos(LPPOINT p) {*p=cursorPoint;return TRUE;}
static BOOL FakeScreenToClient(HWND, LPPOINT p) {
    p->x -= simulatedWindowRect.left; p->y -= simulatedWindowRect.top; return TRUE;
}
static BOOL FakeClientToScreen(HWND, LPPOINT p) {
    p->x += simulatedWindowRect.left; p->y += simulatedWindowRect.top; return TRUE;
}
static HWND FakeWindowFromPoint(POINT p) {
    return PtInRect(&simulatedWindowRect, p) ? testWindow : nullptr;
}
static HWND FakeGetAncestor(HWND hwnd, UINT) { return hwnd; }
static BOOL FakeGetWindowRect(HWND,LPRECT r) {*r=simulatedWindowRect;return TRUE;}
static BOOL FakeGetClientRect(HWND,LPRECT r) {
    *r={0,0,simulatedWindowRect.right-simulatedWindowRect.left,simulatedWindowRect.bottom-simulatedWindowRect.top};return TRUE;
}
static LONG_PTR FakeGetWindowLongPtrW(HWND,int index) {return index==GWL_STYLE?simulatedStyle:0;}
static BOOL FakeSetWindowPos(HWND,HWND,int,int,int,int,UINT);
#define EnumDisplayDevicesW FakeEnumDisplayDevicesW
#define EnumDisplayMonitors FakeEnumDisplayMonitors
#define MonitorFromPoint FakeMonitorFromPoint
#define MonitorFromRect FakeMonitorFromRect
#define MonitorFromWindow FakeMonitorFromWindow
#define GetMonitorInfoW FakeGetMonitorInfoW
#define GetDpiForMonitor FakeGetDpiForMonitor
#define GetDpiForWindow FakeGetDpiForWindow
#define GetCursorPos FakeGetCursorPos
#define GetAsyncKeyState FakeGetAsyncKeyState
#define ScreenToClient FakeScreenToClient
#define ClientToScreen FakeClientToScreen
#define WindowFromPoint FakeWindowFromPoint
#define GetAncestor FakeGetAncestor
#define GetWindowRect FakeGetWindowRect
#define GetClientRect FakeGetClientRect
#define GetWindowLongPtrW FakeGetWindowLongPtrW
#define SetWindowPos FakeSetWindowPos
#define SetCapture FakeSetCapture
#define GetCapture FakeGetCapture
#define ReleaseCapture FakeReleaseCapture
#define SendMessageW FakeSendMessageW
#define IsZoomed FakeIsZoomed
#define ShowWindow FakeShowWindow
#define DwmSetWindowAttribute FakeDwmSetWindowAttribute
#include "../src/main.cpp"
#undef IsZoomed
#undef ShowWindow
#undef DwmSetWindowAttribute
#undef fwprintf
#undef EnumDisplayDevicesW
#undef EnumDisplayMonitors
#undef MonitorFromPoint
#undef MonitorFromRect
#undef MonitorFromWindow
#undef GetMonitorInfoW
#undef GetDpiForMonitor
#undef GetDpiForWindow
#undef GetCursorPos
#undef GetAsyncKeyState
#undef ScreenToClient
#undef ClientToScreen
#undef WindowFromPoint
#undef GetAncestor
#undef GetWindowRect
#undef GetClientRect
#undef GetWindowLongPtrW
#undef SetWindowPos
#undef SetCapture
#undef GetCapture
#undef ReleaseCapture
#undef SendMessageW

static void Require(bool value,const char* message) {
    if(!value) {std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}
}
static LRESULT FakeSendMessageW(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCLBUTTONDOWN && wParam == HTCAPTION) {
        Require(hwnd == testWindow && simulatedCapture == nullptr &&
                !g_audioOnlyDragPending, "release capture before native move");
        ++audioDragMoves;
        return 0; // Do not enter the real OS modal move loop in this harness.
    }
    return WndProc(hwnd, msg, wParam, lParam);
}
static BOOL FakeSetWindowPos(HWND hwnd,HWND,int x,int y,int w,int h,UINT flags) {
    Require(hwnd==testWindow,"only simulated viewer may be positioned");
    if (simulatedMaximized && !(flags&SWP_NOSIZE)) return TRUE;
    const int oldW=simulatedWindowRect.right-simulatedWindowRect.left,oldH=simulatedWindowRect.bottom-simulatedWindowRect.top;
    if(flags&SWP_NOMOVE) {x=simulatedWindowRect.left;y=simulatedWindowRect.top;}
    if(flags&SWP_NOSIZE) {w=oldW;h=oldH;}
    simulatedWindowRect={x,y,x+w,y+h};
    if(oldW!=w||oldH!=h) WndProc(hwnd,WM_SIZE,SIZE_RESTORED,MAKELPARAM(w,h));
    return TRUE;
}

static void Reset(bool relative=true,bool perfect=true);
static uint64_t Generation();

static void TestF5FullscreenExit() {
    const auto savedMonitor=fixtureMonitors[0];
    const auto savedSettings=g_settings;
    const auto savedCapture=g_capturePreset;
    const auto savedLatched=g_resolutionPlanLatched;
    fixtureMonitors[0]={{0,0,2560,1440},96};
    for (const bool exclusive : {false,true}) {
        Reset(false,false);
        g_settings.capturePreset=VideoPreset::R1280x720;
        g_settings.videoPreset=VideoPreset::R2560x1440;
        g_settings.displayMatchesCapture=false;
        LatchVideoResolutionPlan();
        g_settings.presentationMode=exclusive ? PresentationMode::ExclusiveFullscreen : PresentationMode::AllowTearing;
        g_fullscreen=true;
        g_prevStyle=WS_POPUP|WS_MAXIMIZE;
        simulatedWindowRect=fixtureMonitors[0].rect;
        simulatedMaximized=true;
        g_videoOutputThreadActive=exclusive;
        g_videoOutputState.store({exclusive});
        const auto generation=Generation();
        WndProc(testWindow,WM_RESTORE_ONE_TO_ONE,0,0);
        if (exclusive) {
            Require(g_fullscreen && simulatedMaximized && Generation()==generation && g_presentationBlocked,
                "F5 waits for exclusive DXGI release before changing HWND geometry");
            UINT_PTR serial=0;
            const auto action=TakeDeferredPresentationUi(serial);
            Require(action==DeferredPresentationUi::OneToOne,"one F5 action was queued");
            g_videoOutputState.store({});
            WndProc(testWindow,WM_PRESENTATION_UI_READY,static_cast<WPARAM>(action),serial);
        }
        Require(!g_fullscreen && !simulatedMaximized && Generation()==generation+1 && !g_presentationBlocked &&
                simulatedWindowRect.right-simulatedWindowRect.left==1280 &&
                simulatedWindowRect.bottom-simulatedWindowRect.top==720,
            "one F5 restores source geometry without a maximized intermediate window");
    }
    // Simulate both a ticket still in the render queue and an acknowledgement
    // already in the UI queue. F11 must supersede F5 in either case.
    for (bool taken : {false,true}) {
        g_fullscreen=true;
        simulatedWindowRect=fixtureMonitors[0].rect;
        WndProc(testWindow,WM_RESTORE_ONE_TO_ONE,0,0);
        UINT_PTR oldSerial=g_deferredPresentationSerial.load();
        if (taken) Require(TakeDeferredPresentationUi(oldSerial)==DeferredPresentationUi::OneToOne,
                           "render owner takes the original F5 request");
        ToggleFullscreen(testWindow);
        UINT_PTR currentSerial=0;
        const auto current=TakeDeferredPresentationUi(currentSerial);
        Require(current==DeferredPresentationUi::ExitFullscreen && currentSerial!=oldSerial,
                "F11 supersedes the outstanding F5 placement");
        WndProc(testWindow,WM_PRESENTATION_UI_READY,static_cast<WPARAM>(DeferredPresentationUi::OneToOne),oldSerial);
        Require(g_fullscreen && g_presentationBlocked && g_presentationUiPending==current,
                "late F5 reply cannot resize or unblock a newer request");
        if (taken) ToggleFullscreen(testWindow);
        WndProc(testWindow,WM_PRESENTATION_UI_READY,static_cast<WPARAM>(current),currentSerial);
        Require(g_fullscreen==taken && !g_presentationBlocked && !g_presentationUiPending,
                "one F11 exits; two F11 presses stay fullscreen even after old replies");
    }
    g_videoOutputThreadActive=false;
    fixtureMonitors[0]=savedMonitor;
    Reset();
    g_settings=savedSettings;
    g_capturePreset=savedCapture;
    g_resolutionPlanLatched=savedLatched;
}
static void ApplyRect(RECT r) {
    FakeSetWindowPos(testWindow,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,0);
}
static void Reset(bool relative,bool perfect) {
    g_settings=AppSettings{};simulatedStyle=WS_POPUP;
    g_settings.relativeWindowSize=relative;
    g_settings.relativeWindowScalePpm=500000;
    g_settings.pixelPerfect=perfect;
    g_settings.windowSnap=false;
    g_settings.audioOnly=false;
    g_audioOnlyDragPending = false; simulatedCapture = nullptr; audioDragMoves = 0;
    g_fullscreen=false;g_videoHost=nullptr;
    g_outputTransition={};
    g_relativeMoveMonitor=nullptr;g_interactiveWindowMove=false;
    simulatedWindowRect={100,100,1060,640};
    cursorPoint={500,110};
    WndProc(testWindow,WM_SIZE,SIZE_RESTORED,MAKELPARAM(960,540));
    g_outputConfigurationGeneration=0;
}
static uint64_t Generation() {return g_outputConfigurationGeneration.load();}
static void Enter() {WndProc(testWindow,WM_ENTERSIZEMOVE,0,0);}
static void Leave() {WndProc(testWindow,WM_EXITSIZEMOVE,0,0);}
static void MoveTo(int monitor) {
    const RECT r=fixtureMonitors[monitor].rect;
    cursorPoint={r.left+100,r.top+100};
    const LONG width=simulatedWindowRect.right-simulatedWindowRect.left;
    const LONG height=simulatedWindowRect.bottom-simulatedWindowRect.top;
    RECT moving{cursorPoint.x-100,cursorPoint.y-10,
                cursorPoint.x-100+width,cursorPoint.y-10+height};
    WndProc(testWindow,WM_MOVING,0,reinterpret_cast<LPARAM>(&moving));
    ApplyRect(moving); // Windows applies the RECT returned from WM_MOVING.
}
static void DpiTo(UINT dpi,int target) {
    SIZE size{};
    Require(WndProc(testWindow,WM_GETDPISCALEDSIZE,dpi,reinterpret_cast<LPARAM>(&size))==TRUE,
            "DPI preflight handled");
    const int x=fixtureMonitors[target].rect.left+100,y=fixtureMonitors[target].rect.top+100;
    RECT r{x,y,x+size.cx,y+size.cy};
    WndProc(testWindow,WM_DPICHANGED,MAKELONG(dpi,dpi),reinterpret_cast<LPARAM>(&r));
}
static void TestSymmetricEdgeSnap() {
    const VirtualMonitor savedMonitors[]{fixtureMonitors[0], fixtureMonitors[1]};
    unsigned cases = 0;
    for (const UINT dpi : {96u, 120u, 144u, 192u})
    for (const bool audioOnly : {false, true})
    for (const bool negativeOrigin : {false, true})
    for (int edge = 0; edge < 4; ++edge) {
        fixtureMonitors[0] = {negativeOrigin ? RECT{-1920,-1080,0,0} : RECT{0,0,1920,1080}, dpi};
        const RECT work = fixtureMonitors[0].rect;
        const int distance = MulDiv(kWindowSnapDistanceDip, dpi, 96);
        const auto rectAt = [&](int offset) {
            RECT r{work.left + 300, work.top + 300, work.left + 940, work.top + 660};
            if (edge == 0) { r.left = work.left + offset; r.right = r.left + 640; }
            if (edge == 1) { r.right = work.right + offset; r.left = r.right - 640; }
            if (edge == 2) { r.top = work.top + offset; r.bottom = r.top + 360; }
            if (edge == 3) { r.bottom = work.bottom + offset; r.top = r.bottom - 360; }
            return r;
        };
        const auto offsetOf = [&](const RECT& r) {
            return edge == 0 ? r.left - work.left : edge == 1 ? r.right - work.right :
                edge == 2 ? r.top - work.top : r.bottom - work.bottom;
        };
        for (int initial : {-distance, 0, distance}) for (int direction : {-1, 1}) {
            Reset(false, false); ResetWindowSnapState();
            g_settings.windowSnap = true; g_settings.audioOnly = audioOnly;
            const POINT anchor{work.left + 500, work.top + 400};
            cursorPoint = anchor;
            RECT candidate = rectAt(direction * (distance + 1));
            ApplyWindowEdgeSnap(testWindow, candidate);
            Require(offsetOf(candidate) == direction * (distance + 1), "no attraction outside snap distance");
            candidate = rectAt(initial);
            ApplyWindowEdgeSnap(testWindow, candidate);
            Require(offsetOf(candidate) == 0, "snap inside and exactly at either zone boundary");
            // Feed back the snapped rectangle to exercise the native moving-
            // rectangle feedback case, not just ideal absolute proposals.
            for (int offset : {0, direction * (distance - 1), direction * distance,
                               direction * (distance + 1)}) {
                cursorPoint = anchor;
                if (edge < 2) cursorPoint.x += offset - initial;
                else cursorPoint.y += offset - initial;
                candidate = rectAt(0);
                ApplyWindowEdgeSnap(testWindow, candidate);
                Require(offsetOf(candidate) == (std::abs(offset) <= distance ? 0 : offset),
                    "release uses the same edge-distance boundary, without a second cursor dead zone");
                Require(candidate.right - candidate.left == 640 && candidate.bottom - candidate.top == 360,
                    "snap/release never changes window size");
            }
            candidate = rectAt(direction * distance);
            ApplyWindowEdgeSnap(testWindow, candidate);
            Require(offsetOf(candidate) == 0, "can reattach immediately after returning into zone");
            shiftHeld = true;
            candidate = rectAt(5); ApplyWindowEdgeSnap(testWindow, candidate);
            Require(offsetOf(candidate) == 5 && g_windowSnapState.horizontal == HorizontalSnapEdge::None &&
                g_windowSnapState.vertical == VerticalSnapEdge::None, "Shift bypass clears latches");
            shiftHeld = false;
            ++cases;
        }
    }
    fixtureMonitors[0] = {{0,0,1920,1080}, 96};
    fixtureMonitors[1] = {{1920,0,4480,1440}, 144};
    Reset(false, false); ResetWindowSnapState(); g_settings.windowSnap = true;
    cursorPoint = {500,400}; RECT corner{10,10,650,370};
    ApplyWindowEdgeSnap(testWindow, corner);
    cursorPoint.x += 11;
    ApplyWindowEdgeSnap(testWindow, corner);
    Require(corner.left == 21 && corner.top == 0, "corner axes release independently");
    cursorPoint = {2420,400}; corner = {1930,100,2570,460};
    ApplyWindowEdgeSnap(testWindow, corner);
    Require(corner.left == 1920, "monitor crossing never retains the old monitor edge");
    for (bool fullscreen : {false, true}) {
        g_fullscreen = fullscreen; g_settings.windowSnap = fullscreen;
        corner = {1930,100,2570,460}; ApplyWindowEdgeSnap(testWindow, corner);
        Require(corner.left == 1930 && g_windowSnapState.horizontal == HorizontalSnapEdge::None,
            "disabled snap and fullscreen bypass magnetism");
    }
    fixtureMonitors[0] = savedMonitors[0]; fixtureMonitors[1] = savedMonitors[1];
    Reset(false, false); ResetWindowSnapState();
    std::printf("Symmetric snap: %u edge/DPI/mode/origin/direction cases plus corner, bypass and monitor crossing passed.\n", cases);
}

static void TestF5SplitResolutionBaseline() {
    const auto savedSettings = g_settings;
    const bool savedSuppress = g_suppressSettingsSave;
    const bool savedLatched = g_resolutionPlanLatched;
    const auto savedCapture = g_capturePreset;
    const VirtualMonitor savedMonitors[]{fixtureMonitors[0], fixtureMonitors[1]};
    g_suppressSettingsSave = true;
    unsigned cases = 0;
    for (bool vsr : {false, true})
    for (const UINT dpi : {96u, 144u, 192u})
    for (const auto capture : {VideoPreset::R1280x720, VideoPreset::R1920x1080})
    for (const auto display : {VideoPreset::R1920x1080, VideoPreset::R2560x1440,
                               VideoPreset::R3840x2160}) {
        fixtureMonitors[0] = {{0, 0, 2560, 1440}, 96};
        fixtureMonitors[1] = {{2560, 0, 5120, 1440}, dpi};
        Reset(true, true);
        g_settings.vsrEnabled = vsr;
        g_settings.capturePreset = capture;
        g_settings.videoPreset = display;
        g_settings.displayMatchesCapture = false; // This fixture explicitly exercises independent sizes.
        LatchVideoResolutionPlan();
        const auto source = CurrentCapturePreset();
        g_settings.relativeWindowScalePpm = RelativeScaleForMonitor(MonitorHandle(0));
        ApplyRect({100, 100, 2020, 1180});
        WndProc(testWindow, WM_RESTORE_ONE_TO_ONE, 0, 0);
        const int expectedScale = source.width * kRelativeScaleUnit / 2560;
        Require(g_settings.relativeWindowScalePpm == expectedScale,
                "F5 relative baseline follows capture, not VSR display resolution");
        for (const int target : {1, 0, 1, 0}) {
            Enter(); MoveTo(target); Leave();
            Require(simulatedWindowRect.right - simulatedWindowRect.left == source.width &&
                    simulatedWindowRect.bottom - simulatedWindowRect.top == source.height &&
                    g_settings.relativeWindowScalePpm == expectedScale,
                    "F5 size survives same-resolution monitor round trips at mixed DPI");
        }
        // The default helper must still describe the selected display size;
        // only F5 explicitly establishes a capture-size baseline.
        Require(RelativeScaleForMonitor(MonitorHandle(0)) ==
                    (std::min)(static_cast<int64_t>(kRelativeScaleUnit),
                        static_cast<int64_t>(CurrentVideoPreset().width) * kRelativeScaleUnit / 2560),
                "ordinary display-size policy remains unchanged");
        ++cases;
    }
    // Matching-monitor fullscreen must also use capture's 100% baseline.
    fixtureMonitors[0] = {{0, 0, 1920, 1080}, 96};
    g_settings.capturePreset = VideoPreset::R1920x1080;
    g_settings.videoPreset = VideoPreset::R1280x720;
    LatchVideoResolutionPlan();
    Require(RelativeScaleForMonitor(MonitorHandle(0), true) == kRelativeScaleUnit,
            "matching capture monitor has a full-size relative baseline");
    const auto generation = g_outputConfigurationGeneration.load();
    WndProc(testWindow, WM_RESTORE_ONE_TO_ONE, 0, 0);
    Require(g_fullscreen && g_fullscreenSourceSize &&
            g_outputConfigurationGeneration.load() > generation &&
            g_settings.videoPreset == VideoPreset::R1280x720,
            "F5 matching-monitor fullscreen restores source size without changing display preference");
    const auto fullscreenGeneration = g_outputConfigurationGeneration.load();
    WndProc(testWindow, WM_RESTORE_ONE_TO_ONE, 0, 0);
    Require(g_fullscreenSourceSize && g_outputConfigurationGeneration.load() > fullscreenGeneration,
            "F5 refreshes geometry even when the window is already fullscreen");
    ToggleFullscreen(testWindow);
    Require(!g_fullscreenSourceSize, "leaving fullscreen clears the temporary F5 override");
    ToggleFullscreen(testWindow);
    Require(!g_fullscreenSourceSize, "ordinary fullscreen returns to the selected display size");
    ToggleFullscreen(testWindow);
    fixtureMonitors[0] = savedMonitors[0]; fixtureMonitors[1] = savedMonitors[1];
    Reset();
    g_settings = savedSettings;
    g_resolutionPlanLatched = savedLatched;
    g_capturePreset = savedCapture;
    g_suppressSettingsSave = savedSuppress;
    std::printf("PASS %u F5 capture/display/DPI cases with four monitor crossings each.\n", cases);
}

static void TestCaptureMatchedDisplayGeometry() {
    const auto savedSettings = g_settings;
    const bool savedSuppress = g_suppressSettingsSave;
    const bool savedLatched = g_resolutionPlanLatched;
    const auto savedCapture = g_capturePreset;
    const bool savedSourceSize = g_fullscreenSourceSize.load();
    const VirtualMonitor savedMonitors[]{fixtureMonitors[0], fixtureMonitors[1]};
    g_suppressSettingsSave = true;
    unsigned cases = 0;
    for (const bool borderless : {false, true})
    for (const bool vsr : {false, true})
    for (const UINT dpi : {96u, 144u, 192u})
    for (const auto capture : {VideoPreset::R1280x720, VideoPreset::R1920x1080,
                               VideoPreset::R2560x1440, VideoPreset::R3840x2160}) {
        fixtureMonitors[0] = {{0, 0, 5120, 2880}, 96};
        fixtureMonitors[1] = {{5120, 0, 10240, 2880}, dpi};
        Reset(false, true);
        simulatedStyle = borderless ? WS_POPUP : WS_OVERLAPPEDWINDOW;
        g_settings.borderlessWindow = borderless;
        g_settings.vsrEnabled = vsr;
        g_settings.capturePreset = capture;
        g_settings.videoPreset = VideoPreset::R3840x2160; // Dormant fixed selection.
        g_settings.displayMatchesCapture = true;
        LatchVideoResolutionPlan();
        const auto source = CurrentCapturePreset();
        Require(CurrentVideoPreset().preset == capture && !SplitResolutionPlan() && SourcePixelPerfect(),
                "capture-matched display is native-size with VSR either enabled or disabled");
        for (const int monitor : {0, 1}) {
            const auto initial = InitialClientPixelsForMonitor(MonitorHandle(monitor));
            const auto desired = DesiredClientPixelsForMonitor(MonitorHandle(monitor));
            Require(initial.cx == source.width && initial.cy == source.height &&
                    desired.cx == source.width && desired.cy == source.height,
                    "capture-matched startup and ordinary/borderless sizing use source pixels at mixed DPI");
        }
        WndProc(testWindow, WM_RESTORE_ONE_TO_ONE, 0, 0);
        const auto outer = OuterSizeForClientPixels(source.width, source.height,
            static_cast<DWORD>(simulatedStyle), 0, 96);
        Require(!g_fullscreen && simulatedWindowRect.right - simulatedWindowRect.left == outer.cx &&
                simulatedWindowRect.bottom - simulatedWindowRect.top == outer.cy,
                "F5 retains capture-native client size for both window frames");
        for (const auto mode : {PresentationMode::AllowTearing, PresentationMode::ExclusiveFullscreen}) {
            g_settings.presentationMode = mode;
            ToggleFullscreen(testWindow);
            Require(g_fullscreen && !g_fullscreenSourceSize &&
                    simulatedWindowRect.right - simulatedWindowRect.left == 5120 &&
                    simulatedWindowRect.bottom - simulatedWindowRect.top == 2880,
                    "normal and exclusive fullscreen intent use the same monitor canvas");
            const auto display = CurrentVideoPreset();
            // Exercise the common production placement policy; this harness
            // deliberately does not enter real DXGI exclusive mode or present.
            const RECT video = llcv::video_placement::Destination(source.width, source.height,
                5120, 2880, true, display.width, display.height,
                llcv::settings::FullscreenVideoPosition::Center);
            Require(video.right - video.left == source.width && video.bottom - video.top == source.height &&
                    video.left == (5120 - source.width) / 2 && video.top == (2880 - source.height) / 2,
                    "capture-matched fullscreen video stays native-sized with symmetric margins");
            ToggleFullscreen(testWindow);
        }
        g_settings.relativeWindowSize = true;
        const int scale = static_cast<int>(static_cast<int64_t>(source.width) * kRelativeScaleUnit / 5120);
        g_settings.relativeWindowScalePpm = RelativeScaleForMonitor(MonitorHandle(0));
        Require(g_settings.relativeWindowScalePpm == scale,
                "relative monitor baseline uses matched capture, not dormant fixed resolution");
        for (const int monitor : {0, 1}) {
            const auto desired = DesiredClientPixelsForMonitor(MonitorHandle(monitor));
            Require(desired.cx == source.width && desired.cy == source.height,
                    "capture-matched relative sizing is DPI-independent on equal-pixel monitors");
        }
        if (borderless) {
            ApplyRect({100, 100, 100 + source.width, 100 + source.height});
            for (const int target : {1, 0}) {
                Enter(); MoveTo(target); Leave();
                Require(simulatedWindowRect.right - simulatedWindowRect.left == source.width &&
                        simulatedWindowRect.bottom - simulatedWindowRect.top == source.height &&
                        g_settings.relativeWindowScalePpm == scale,
                        "capture-matched size survives mixed-DPI monitor round trips");
            }
        }
        Require(g_settings.displayMatchesCapture && g_settings.videoPreset == VideoPreset::R3840x2160,
                "F5, fullscreen and monitor movement preserve automatic mode and dormant fixed display");
        ++cases;
    }
    // Settings are accepted before the next capture plan is latched. Display
    // sizing/rebasing must use the newly selected capture, not the old session.
    Reset(true, true);
    g_settings.videoPreset = VideoPreset::R3840x2160;
    g_settings.capturePreset = VideoPreset::R1280x720;
    g_settings.displayMatchesCapture = true;
    LatchVideoResolutionPlan();
    g_settings.capturePreset = VideoPreset::R2560x1440;
    Require(CurrentCapturePreset().preset == VideoPreset::R1280x720 &&
            CurrentVideoPreset().preset == VideoPreset::R2560x1440 &&
            RelativeScaleForMonitor(MonitorHandle(0)) == kRelativeScaleUnit / 2,
            "new capture-matched settings rebase from the new size despite the previous capture latch");
    LatchVideoResolutionPlan();
    Require(SourcePixelPerfect() && !SplitResolutionPlan(),
            "new capture plan catches up without turning matched display into a split plan");
    g_settings.displayMatchesCapture = false;
    Require(CurrentVideoPreset().preset == VideoPreset::R3840x2160,
            "leaving capture matching restores the dormant fixed display");

    fixtureMonitors[0] = {{0, 0, 1920, 1080}, 96};
    Reset(true, true);
    g_settings.displayMatchesCapture = true;
    g_settings.videoPreset = VideoPreset::R3840x2160;
    LatchVideoResolutionPlan();
    WndProc(testWindow, WM_RESTORE_ONE_TO_ONE, 0, 0);
    Require(g_fullscreen && g_fullscreenSourceSize && g_settings.relativeWindowScalePpm == kRelativeScaleUnit &&
            g_settings.displayMatchesCapture && g_settings.videoPreset == VideoPreset::R3840x2160,
            "F5 matching-monitor fullscreen keeps automatic display and the saved fixed choice intact");
    ToggleFullscreen(testWindow);
    Require(!g_fullscreenSourceSize && CurrentVideoPreset().preset == VideoPreset::R1920x1080,
            "fullscreen exit clears only the temporary F5 override, not capture matching");

    fixtureMonitors[0] = savedMonitors[0]; fixtureMonitors[1] = savedMonitors[1];
    Reset();
    g_settings = savedSettings;
    g_resolutionPlanLatched = savedLatched;
    g_capturePreset = savedCapture;
    g_fullscreenSourceSize = savedSourceSize;
    g_suppressSettingsSave = savedSuppress;
    std::printf("PASS %u capture-matched display/frame/DPI/VSR cases plus F5 and settings rebase.\n", cases);
}

int main(int argc, char** argv) {
    fixtureMonitors[0]={{0,0,1920,1080},96};
    fixtureMonitors[1]={{1920,0,4480,1440},144};
    TestSymmetricEdgeSnap();
    TestF5SplitResolutionBaseline();
    TestF5FullscreenExit();
    TestCaptureMatchedDisplayGeometry();
    // Placement regressions run in the regular suite, not just review mode.
    unsigned placementCases=0;
    for(int layout=0;layout<4;++layout)
    for(bool mixedDpi : {false,true})
    for(int target : {0,1})
    for(auto preset : {VideoPreset::R1920x1080,VideoPreset::R2560x1440,VideoPreset::R3840x2160})
    for(bool decorated : {false,true})
    for(bool relative : {false,true}) {
        fixtureMonitors[1]={layout==0?RECT{1920,0,4480,1440}:
                     layout==1?RECT{-2560,0,0,1440}:
                     layout==2?RECT{0,-1440,2560,0}:RECT{0,1080,2560,2520},
                     mixedDpi?144u:96u};
        Reset(relative,true);
        simulatedStyle=decorated?WS_OVERLAPPEDWINDOW:WS_POPUP;
        g_settings.preferredDisplayMonitor=target?L"interface:fake-1":L"interface:fake-0";
        g_settings.videoPreset=preset;
        const auto chosen=SavedViewerMonitor();
        const auto client=InitialClientPixelsForMonitor(chosen);
        const auto outer=OuterSizeForClientPixels(client.cx,client.cy,
            static_cast<DWORD>(simulatedStyle),0,fixtureMonitors[target].dpi);
        POINT origin{};
        Require(RestoredWindowOrigin(outer,origin),"explicit display restores origin");
        ApplyRect({origin.x,origin.y,origin.x+outer.cx,origin.y+outer.cy});
        NormalizeWindowSize(testWindow,true,chosen);
        Require(simulatedWindowRect.left==origin.x && simulatedWindowRect.top==origin.y,
                "initial normalization keeps selected-display origin even with oversized windows");
        Require(simulatedWindowRect.right-simulatedWindowRect.left==outer.cx &&
                simulatedWindowRect.bottom-simulatedWindowRect.top==outer.cy,
                "startup selection preserves pixel-perfect or relative-size policy");
        ++placementCases;
    }
    fixtureMonitors[1]={{-2560,0,0,1440},144};
    Reset();ApplyRect({-560,100,400,640});
    for(int i=0;i<20;++i) {Enter();Leave();Leave();}
    Require(simulatedWindowRect.left==-560 && simulatedWindowRect.right==400 &&
            simulatedWindowRect.top==100 && simulatedWindowRect.bottom==640 && Generation()==0,
            "stationary boundary gestures and duplicate exits do not resize or rebuild");

    Reset();Enter();MoveTo(1);Leave();
    const RECT settled=simulatedWindowRect;
    const auto settledGeneration=Generation();
    for(int i=0;i<20;++i) {Enter();Leave();}
    Require(EqualRect(&settled,&simulatedWindowRect) && Generation()==settledGeneration,
            "actual cross-monitor move remains settled over subsequent empty gestures");

    Reset();
    const RECT beforeCancel=simulatedWindowRect;
    Enter();MoveTo(1);
    ApplyRect(beforeCancel); // Simulate Windows restoring geometry after Esc.
    Leave();Leave();
    Require(EqualRect(&beforeCancel,&simulatedWindowRect) && Generation()==1 &&
            g_outputTransition.Depth()==0,"cancel-restored geometry is not resized again at exit");

    fixtureMonitors[1]={{1920,0,4480,1440},144};
    Reset(false,true);
    g_settings.preferredDisplayMonitor=L"interface:fake-0";
    ApplyRect({2100,100,3060,640});
    NormalizeWindowSize(testWindow,true); // Runtime call carries no startup target.
    Require(simulatedWindowRect.left>=1920,"startup preference does not pin subsequent movement");
    const RECT runtimeRect=simulatedWindowRect;
    NormalizeWindowSize(testWindow,true,reinterpret_cast<HMONITOR>(999));
    Require(EqualRect(&runtimeRect,&simulatedWindowRect),"invalid startup handle safely uses current monitor");
    g_fullscreen=true;
    NormalizeWindowSize(testWindow,true,MonitorHandle(0));
    Require(EqualRect(&runtimeRect,&simulatedWindowRect),"startup normalization does not override fullscreen geometry");
    g_fullscreen=false;

    std::printf("PASS %u startup placements + boundary/repeated-exit/cancel/free-move regressions\n",placementCases);
    if (argc == 2 && std::string(argv[1]) == "--review-placement") return 0;
    // Always run this regression, including normal CTest invocations.
    unsigned manualCases=0;
    for (UINT dpi : {96u,144u,192u})
    for (int target : {0,1})
    for (int width : {800,1200,1600})
    for (bool appliedBeforeDpi : {false,true}) {
        Reset(true,false);
        ApplyRect({1200,100,2160,640});
        Enter();
        RECT sizing{1200,100,1200+width,100+width*9/16};
        WndProc(testWindow,WM_SIZING,WMSZ_BOTTOMRIGHT,reinterpret_cast<LPARAM>(&sizing));
        if(appliedBeforeDpi) ApplyRect(sizing);
        SIZE pending{width,width*9/16};
        Require(WndProc(testWindow,WM_GETDPISCALEDSIZE,dpi,reinterpret_cast<LPARAM>(&pending))==FALSE,
                "manual preflight delegates pending-size DPI scaling to Windows");
        Require(pending.cx==width && pending.cy==width*9/16,
                "manual pending size is not overwritten by saved ratio");
        // Supply the OS-computed rectangle; the harness does not emulate its
        // linear scaling or non-client layout.
        const LONG x=fixtureMonitors[target].rect.left+100;
        RECT suggested{x,100,x+width,100+width*9/16};
        WndProc(testWindow,WM_DPICHANGED,MAKELONG(dpi,dpi),reinterpret_cast<LPARAM>(&suggested));
        Require(simulatedWindowRect.right-simulatedWindowRect.left==width &&
                simulatedWindowRect.bottom-simulatedWindowRect.top==width*9/16,
                "manual DPI preserves supplied user-controlled size");
        Require(Generation()==0,"manual DPI rebuild remains deferred");
        Leave();
        Require(simulatedWindowRect.right-simulatedWindowRect.left==width && Generation()==1 &&
                g_outputTransition.Depth()==0 && !g_outputTransition.Pending(),
                "manual exit retains size and flushes once");
        const auto& monitor=fixtureMonitors[target].rect;
        Require(g_settings.relativeWindowScalePpm==
                    static_cast<int64_t>(width)*kRelativeScaleUnit/(monitor.right-monitor.left),
                "manual exit saves new relative scale");
        ++manualCases;
    }
    std::printf("PASS %u manual-resize/DPI regressions: pending size preserved, supplied size retained, one final rebuild\n",manualCases);
    if (argc == 2 && std::string(argv[1]) == "--review-manual-dpi") return 0;
    Reset();Enter();
    MoveTo(1);const auto oneCross=Generation();
    for(int i=0;i<1000;++i) MoveTo(1);
    Require(Generation()==oneCross,"stationary target does not repeatedly resize");
    Leave();
    Require(oneCross==0 && Generation()==1,"one crossing defers rebuild until exit");
    std::printf("OBSERVED single crossing: %llu early rebuild request; same-target repeats: 0\n",
                static_cast<unsigned long long>(oneCross));

    Reset();Enter();
    for(int i=0;i<100;++i) MoveTo((i+1)%2);
    const auto bouncing=Generation();Leave();
    Require(bouncing==0 && Generation()==1,"all automatic move sizes coalesce until exit");
    std::printf("OBSERVED 100 alternating crossings: %llu early rebuild requests, exit adds 1\n",
                static_cast<unsigned long long>(bouncing));

    Reset(true,false);Enter();
    RECT sizing=simulatedWindowRect;
    WndProc(testWindow,WM_SIZING,WMSZ_BOTTOMRIGHT,reinterpret_cast<LPARAM>(&sizing));
    for(int i=0;i<100;++i) ApplyRect({100,100,1060+i,640+i});
    Require(Generation()==0,"manual resize defers all intermediate updates");
    Leave();Require(Generation()==1,"manual resize emits one final update");
    std::printf("CONTROL 100 manual sizes: 0 early requests, 1 final request\n");

    // DPI target is monitor B while the pointer is still on A. The production
    // preflight stays on the current target; DPI notification resolves its RECT.
    Reset();Enter();
    cursorPoint={1800,100};
    SIZE preflight{};
    WndProc(testWindow,WM_GETDPISCALEDSIZE,144,reinterpret_cast<LPARAM>(&preflight));
    Require(preflight.cx==960,"DPI preflight uses current move target before crossing");
    DpiTo(144,1); MoveTo(1);
    Require(simulatedWindowRect.right-simulatedWindowRect.left==1280,"crossing subsequently selects B width");
    std::printf("OBSERVED DPI/cursor disagreement: preflight width %ld, settled width %ld\n",
                preflight.cx,simulatedWindowRect.right-simulatedWindowRect.left);
    Leave();

    // Regression: the pointer on A must not override the already-selected B.
    Reset();Enter();MoveTo(1);
    cursorPoint={1800,100};DpiTo(144,1);MoveTo(1);Leave();
    Require(simulatedWindowRect.right-simulatedWindowRect.left==1280 && Generation()==1,"late DPI cursor mismatch resolves B once");
    std::printf("OBSERVED supplied late-DPI order: B expected width 1280, retained width %ld; requests %llu\n",
                simulatedWindowRect.right-simulatedWindowRect.left,static_cast<unsigned long long>(Generation()));

    Reset(false,false);Enter();
    for(int i=0;i<100;++i) MoveTo((i+1)%2);
    Leave();Require(Generation()==0,"relative sizing disabled: moving alone requests no rebuild");
    std::puts("CONTROL relative sizing disabled: 100 crossings, 0 rebuild requests");

    // Nested transitions, duplicate enter/exit and null DPI payload.
    Reset();BeginOutputTransition();Enter();Enter();MoveTo(1);Leave();Leave();
    Require(Generation()==0 && g_outputTransition.Depth()==1,"outer transition owns nested move");
    EndOutputTransition(false);
    Require(Generation()==1,"outer transition flushes exactly once");
    WndProc(testWindow,WM_DPICHANGED,MAKELONG(144,144),0);
    Require(Generation()==1,"null DPI data ignored");

    Reset();
    g_settings.preferredDisplayMonitor=L"interface:fake-1";
    Require(SavedViewerMonitor()==MonitorHandle(1),"explicit monitor overrides unsaved position");
    POINT origin{};
    Require(RestoredWindowOrigin(SIZE{960,540},origin) && origin.x>=1920,"explicit startup placed on B");
    reverseMonitorEnumeration=true;
    Require(SavedViewerMonitor()==MonitorHandle(1),"identity survives enumeration reorder");
    reverseMonitorEnumeration=false;connectedMonitors=1;
    Require(SavedViewerMonitor()==MonitorHandle(0),"missing selected display falls back to primary");
    Require(g_settings.preferredDisplayMonitor==L"interface:fake-1","disconnect preserves preference");
    connectedMonitors=2;
    Require(SavedViewerMonitor()==MonitorHandle(1),"reconnected display restored");
    g_settings.preferredDisplayMonitor.clear();
    Require(SavedViewerMonitor()==nullptr,"automatic retains no-saved-position default");
    std::puts("PASS explicit startup display, enumeration reorder, disconnect/reconnect, automatic default");
    Reset();Enter();MoveTo(1);
    g_settings.audioOnly=true; // Avoid creating a child window in this virtual test.
    WndProc(testWindow,WM_CREATE,0,0);
    Require(g_outputTransition.Depth()==0 && !g_interactiveWindowMove && !g_outputTransition.Pending(),
            "new viewer resets abandoned modal move state");

    Reset(false, true);
    g_settings.audioOnly = true;
    g_settings.borderlessWindow = true;
    Require(ViewerWindowStyle(g_settings) == (WS_POPUP | WS_VISIBLE),
            "audio-only honors the borderless setting even with video pixel-perfect enabled");
    g_settings.borderlessWindow = false;
    Require((ViewerWindowStyle(g_settings) & (WS_CAPTION | WS_THICKFRAME)) ==
                (WS_CAPTION | WS_THICKFRAME),
            "audio-only keeps its resizable caption when borderless is disabled");
    g_settings.borderlessWindow = true;
    simulatedStyle = ViewerWindowStyle(g_settings);
    ApplyRect(RECT{100, 100, 480, 330});
    Require(WndProc(testWindow, WM_NCHITTEST, 0, MAKELPARAM(101, 101)) == HTTOPLEFT,
            "borderless audio-only has a resize corner");
    Require(WndProc(testWindow, WM_NCHITTEST, 0, MAKELPARAM(200, 130)) == HTCLIENT,
            "borderless header uses the same client drag gesture as controls");
    Require(WndProc(testWindow, WM_NCHITTEST, 0, MAKELPARAM(180, 190)) == HTCLIENT &&
                WndProc(testWindow, WM_NCHITTEST, 0, MAKELPARAM(180, 260)) == HTCLIENT &&
                WndProc(testWindow, WM_NCHITTEST, 0, MAKELPARAM(350, 260)) == HTCLIENT,
            "borderless audio-only volume controls retain client mouse interaction");

    g_volumePercent = 100;
    g_leftVolumePercent = 100;
    g_rightVolumePercent = 100;
    for (const auto point : {POINT{20, 45}, POINT{20, 112}, POINT{202, 112}}) {
        g_playbackMuted=true;
        const WPARAM wheelDown = MAKEWPARAM(0, static_cast<WORD>(-WHEEL_DELTA));
        WndProc(testWindow, WM_MOUSEWHEEL, wheelDown,
                MAKELPARAM(point.x + 100, point.y + 100));
        Require(!g_playbackMuted,"master/channel wheel adjustment clears manual mute");
    }
    Require(g_volumePercent == 95 && g_leftVolumePercent == 95 &&
                g_rightVolumePercent == 95,
            "wheel works on expanded master and channel surfaces");
    for (const auto point : {POINT{30, 22}, POINT{30, 103},
                             POINT{190, 150}, POINT{30, 211}}) {
        WndProc(testWindow, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA),
                MAKELPARAM(point.x + 100, point.y + 100));
    }
    Require(g_volumePercent == 95 && g_leftVolumePercent == 95 &&
                g_rightVolumePercent == 95,
            "drag regions never adjust audio-only volume");
    for (const auto point : {POINT{20, 45}, POINT{20, 112}, POINT{202, 112}})
        WndProc(testWindow, WM_LBUTTONDBLCLK, 0, MAKELPARAM(point.x, point.y));
    Require(g_volumePercent == 100 && g_leftVolumePercent == 100 &&
                g_rightVolumePercent == 100,
            "double-click resets each modern audio control independently");

    g_playbackMuted=true;
    const auto speaker=MAKELPARAM(140,170);
    const auto halfDown=MAKEWPARAM(0,static_cast<WORD>(-WHEEL_DELTA/2));
    WndProc(testWindow,WM_MOUSEWHEEL,halfDown,speaker);
    Require(g_playbackMuted && g_volumePercent==100,"partial wheel motion does not unexpectedly unmute");
    WndProc(testWindow,WM_MOUSEWHEEL,halfDown,speaker);
    Require(!g_playbackMuted && g_volumePercent==95,"speaker wheel shares master adjustment and unmutes");
    WndProc(testWindow,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),speaker);
    g_playbackMuted=true;
    WndProc(testWindow,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),MAKELPARAM(130,122));
    Require(g_playbackMuted && g_volumePercent==100,"wheel over header does not change mute");
    g_playbackMuted=false;
    WndProc(testWindow,WM_MOUSEMOVE,0,MAKELPARAM(40,70));
    Require(g_audioOsdHoverTarget==static_cast<int>(llcv::audio_osd::HitTarget::Mute),"speaker has independent hover state");
    for (const auto point : {POINT{100, 65}, POINT{30, 130}, POINT{220, 130}, POINT{190, 150}}) {
        const int target = point.y == 65 ? 3 : point.x == 30 ? 1 : point.x == 220 ? 2 : 0;
        WndProc(testWindow, WM_MOUSEMOVE, 0, MAKELPARAM(point.x, point.y));
        Require(g_audioOsdHoverTarget == target && !g_audioOnlyDragPending,
                "hover identifies controls without moving");
    }
    WndProc(testWindow, WM_MOUSEMOVE, 0, MAKELPARAM(100, 65));
    WndProc(testWindow, WM_MOUSELEAVE, 0, 0);
    Require(g_audioOsdHoverTarget == 0, "leaving client clears hover");
    WndProc(testWindow, WM_MOUSEMOVE, 0, MAKELPARAM(100, 65));
    WndProc(testWindow, WM_NCMOUSEMOVE, 0, 0);
    Require(g_audioOsdHoverTarget == 0, "resize edge clears hover");

    for (const bool borderless : {false, true}) {
        g_settings.borderlessWindow = borderless;
        simulatedStyle = ViewerWindowStyle(g_settings);
        for (const auto point : {POINT{30, 22}, POINT{100, 65}, POINT{30, 130},
                                 POINT{220, 130}, POINT{190, 150}, POINT{30, 211}}) {
            const LPARAM at = MAKELPARAM(point.x, point.y);
            const LPARAM moved = MAKELPARAM(point.x + 40, point.y + 30);
            const int beforeMove = audioDragMoves;
            WndProc(testWindow, WM_LBUTTONDOWN, MK_LBUTTON, at);
            Require(g_audioOnlyDragPending && simulatedCapture == testWindow,
                    "every audio-only region arms drag");
            WndProc(testWindow, WM_MOUSEMOVE, MK_LBUTTON, at);
            Require(audioDragMoves == beforeMove, "click alone never moves window");
            WndProc(testWindow, WM_LBUTTONUP, 0, at);
            Require(!g_audioOnlyDragPending && !simulatedCapture,
                    "click release cancels pending drag");
            WndProc(testWindow, WM_LBUTTONDOWN, MK_LBUTTON, at);
            WndProc(testWindow, WM_MOUSEMOVE, MK_LBUTTON, moved);
            Require(audioDragMoves == beforeMove + 1 &&
                    !g_audioOnlyDragPending && !simulatedCapture,
                    "dragging any audio-only region starts exactly one native move");
            WndProc(testWindow, WM_MOUSEMOVE, MK_LBUTTON, moved);
            Require(audioDragMoves == beforeMove + 1, "drag does not restart move loop");
            WndProc(testWindow, WM_LBUTTONDOWN, MK_LBUTTON, at);
            WndProc(testWindow, WM_CANCELMODE, 0, 0);
            WndProc(testWindow, WM_MOUSEMOVE, MK_LBUTTON, moved);
            Require(audioDragMoves == beforeMove + 1 && !simulatedCapture,
                    "cancelled drag never moves or retains capture");
            WndProc(testWindow, WM_LBUTTONDOWN, MK_LBUTTON, at);
            simulatedCapture = nullptr;
            WndProc(testWindow, WM_CAPTURECHANGED, 0, 0);
            WndProc(testWindow, WM_MOUSEMOVE, MK_LBUTTON, moved);
            Require(!g_audioOnlyDragPending && audioDragMoves == beforeMove + 1,
                    "lost capture cancels pending drag");
            WndProc(testWindow, WM_LBUTTONDOWN, MK_LBUTTON, at);
            WndProc(testWindow, WM_MOUSEMOVE, 0, moved);
            Require(!g_audioOnlyDragPending && !simulatedCapture &&
                    audioDragMoves == beforeMove + 1, "released button cancels drag");
        }
    }
    Require(g_volumePercent == 100 && g_leftVolumePercent == 100 &&
            g_rightVolumePercent == 100, "window drag never changes volume");
    for (const auto point : {POINT{100, 65}, POINT{30, 130}, POINT{220, 130}}) {
        g_volumePercent = 150; g_leftVolumePercent = 85; g_rightVolumePercent = 75;
        const LPARAM at = MAKELPARAM(point.x, point.y);
        const int beforeMove = audioDragMoves;
        WndProc(testWindow, WM_LBUTTONDOWN, MK_LBUTTON, at);
        WndProc(testWindow, WM_LBUTTONUP, 0, at);
        WndProc(testWindow, WM_LBUTTONDBLCLK, MK_LBUTTON, at);
        WndProc(testWindow, WM_LBUTTONUP, 0, at);
        Require(!g_audioOnlyDragPending && !simulatedCapture &&
                audioDragMoves == beforeMove &&
                g_volumePercent == (point.y == 65 ? 100 : 150) &&
                g_leftVolumePercent == (point.y == 130 && point.x == 30 ? 100 : 85) &&
                g_rightVolumePercent == (point.x == 220 ? 100 : 75),
                "complete double-click sequence resets only its control without dragging");
    }
    g_settings.audioOnly = false;
    WndProc(testWindow, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(30, 65));
    Require(!g_audioOnlyDragPending && !simulatedCapture, "video mode does not arm audio drag");
    g_settings.audioOnly = true;

    const UINT originalDpi = fixtureMonitors[0].dpi;
    for (const UINT dpi : {96u, 120u, 144u, 168u, 192u, 240u, 288u}) {
        fixtureMonitors[0].dpi = dpi;
        for (const bool borderless : {false, true}) {
            g_settings.borderlessWindow = borderless;
            simulatedStyle = ViewerWindowStyle(g_settings);
            MINMAXINFO limits{};
            WndProc(testWindow, WM_GETMINMAXINFO, 0,
                    reinterpret_cast<LPARAM>(&limits));
            const auto minimum = llcv::audio_only_view::MinimumClientSize(dpi);
            const SIZE outer = OuterSizeForClientPixels(
                minimum.width, minimum.height,
                static_cast<DWORD>(simulatedStyle), 0, dpi);
            Require(limits.ptMinTrackSize.x == outer.cx &&
                    limits.ptMinTrackSize.y == outer.cy,
                    "audio-only minimum follows DPI and window decoration");
            RECT tiny{100, 100, 150, 130};
            WndProc(testWindow, WM_SIZING, WMSZ_BOTTOMRIGHT,
                    reinterpret_cast<LPARAM>(&tiny));
            Require(tiny.right - tiny.left >= outer.cx &&
                    tiny.bottom - tiny.top >= outer.cy - 1,
                    "resize cannot shrink audio controls below DPI minimum");
        }
    }
    fixtureMonitors[0].dpi = originalDpi;

    // Audio-only geometry must never borrow video sizing/fullscreen policies.
    for (bool relative : {false, true}) for (bool pixelPerfect : {false, true}) {
        Reset(relative, pixelPerfect);
        g_settings.audioOnly = true;
        g_settings.borderlessWindow = true;
        const int videoScale = g_settings.relativeWindowScalePpm;
        const auto generation = Generation();
        const int savedWidth = g_settings.audioOnlyWidth;
        const int savedHeight = g_settings.audioOnlyHeight;
        WndProc(testWindow, WM_SIZE, SIZE_RESTORED, MAKELPARAM(500, 280));
        Require(g_settings.audioOnlyWidth == savedWidth &&
                    g_settings.audioOnlyHeight == savedHeight,
                "automatic audio-only size changes do not overwrite preference");
        Enter();
        RECT rightEdge{100, 100, 700, 450};
        Require(WndProc(testWindow, WM_SIZING, WMSZ_RIGHT,
                        reinterpret_cast<LPARAM>(&rightEdge)) == TRUE &&
                    rightEdge.left == 100 && rightEdge.top == 100 &&
                    std::abs((rightEdge.right - rightEdge.left) * 230 -
                             (rightEdge.bottom - rightEdge.top) * 380) <= 190,
                "audio-only right-edge drag adjusts height proportionally");
        RECT topEdge{100, 100, 700, 500};
        Require(WndProc(testWindow, WM_SIZING, WMSZ_TOP,
                        reinterpret_cast<LPARAM>(&topEdge)) == TRUE &&
                    topEdge.bottom == 500 && topEdge.left == 100 &&
                    std::abs((topEdge.right - topEdge.left) * 230 -
                             (topEdge.bottom - topEdge.top) * 380) <= 190,
                "audio-only top-edge drag adjusts width proportionally");
        RECT audioSizing{100, 100, 740, 460};
        Require(WndProc(testWindow, WM_SIZING, WMSZ_BOTTOMRIGHT,
                        reinterpret_cast<LPARAM>(&audioSizing)) == TRUE &&
                    audioSizing.right - audioSizing.left == 640 &&
                    audioSizing.bottom - audioSizing.top == 387,
                "audio-only border drag locks the client aspect ratio");
        ApplyRect(audioSizing);
        Leave();
        Require(g_settings.audioOnlyWidth == 640 && g_settings.audioOnlyHeight == 387,
                "audio-only remembers normal client size");
        WndProc(testWindow, WM_SIZE, SIZE_MINIMIZED, 0);
        WndProc(testWindow, WM_SIZE, SIZE_MAXIMIZED, MAKELPARAM(1920, 1080));
        Require(g_settings.audioOnlyWidth == 640 && g_settings.audioOnlyHeight == 387,
                "audio-only ignores minimized/maximized sizes");
        const RECT before = simulatedWindowRect;
        WndProc(testWindow, WM_RESTORE_ONE_TO_ONE, 0, 0);
        ToggleFullscreen(testWindow);
        NormalizeWindowSize(testWindow, true);
        Require(EqualRect(&before, &simulatedWindowRect) && !g_fullscreen,
                "video geometry commands leave audio-only unchanged");
        SIZE pending{800, 500};
        Require(WndProc(testWindow, WM_GETDPISCALEDSIZE, 144,
                        reinterpret_cast<LPARAM>(&pending)) == FALSE,
                "audio-only DPI preflight does not apply video dimensions");
        RECT suggested{100, 100, 900, 600};
        WndProc(testWindow, WM_DPICHANGED, MAKELONG(144, 144),
                reinterpret_cast<LPARAM>(&suggested));
        Require(simulatedWindowRect.left == suggested.left &&
                    simulatedWindowRect.top == suggested.top &&
                    simulatedWindowRect.right - simulatedWindowRect.left == 800 &&
                    simulatedWindowRect.bottom - simulatedWindowRect.top == 484,
                "audio-only DPI move keeps the suggested origin and fixed aspect");
        Require(g_settings.audioOnlyWidth == 640 && g_settings.audioOnlyHeight == 387,
                "DPI resize does not replace user-chosen audio-only dimensions");
        Require(g_settings.relativeWindowScalePpm == videoScale &&
                    Generation() == generation && g_outputTransition.Depth() == 0,
                "audio-only geometry does not alter video scale or rebuild output");

        g_settings.windowSnap = true;
        cursorPoint = POINT{25, 110};
        RECT moving{10, 100, 650, 460};
        Enter();
        Require(WndProc(testWindow, WM_MOVING, 0,
                        reinterpret_cast<LPARAM>(&moving)) == TRUE &&
                    moving.left == fixtureMonitors[0].rect.left &&
                    moving.right - moving.left == 640,
                "audio-only retains window edge snap without video resizing");
        Leave();
    Require(g_settings.relativeWindowScalePpm == videoScale &&
                    Generation() == generation,
                "audio-only snap leaves video settings and output untouched");
    }

    Reset(false, false);
    g_suppressSettingsSave = true;
    PersistWindowPosition(testWindow);
    Require(!g_settings.hasWindowPosition,
            "diagnostic run does not persist window placement");
    g_suppressSettingsSave = false;

    // Dedicated audio-only controls scale with the resized window.
    HDC screenDc = GetDC(nullptr);
    Require(screenDc != nullptr, "desktop DC for audio-only paint check");
    HDC panelDc = CreateCompatibleDC(screenDc);
    const RECT largeClient{0, 0, 1200, 730};
    const auto panel = llcv::audio_only_view::ContentRect(
        largeClient.right, largeClient.bottom);
    const int panelWidth = panel.right - panel.left;
    const int panelHeight = panel.bottom - panel.top;
    HBITMAP panelBitmap = CreateCompatibleBitmap(
        screenDc, panelWidth, panelHeight);
    Require(panelDc != nullptr && panelBitmap != nullptr,
            "scaled audio meter back buffer");
    HGDIOBJ previousBitmap = SelectObject(panelDc, panelBitmap);
    const RECT panelPixels{0, 0, panelWidth, panelHeight};
    FillRect(panelDc, &panelPixels,
             reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    g_audioOsdVisible.store(false, std::memory_order_release);
    for (bool light : {false,true}) {
        g_settings.settingsLightTheme = light;
        const auto palette = llcv::ui::PaletteForTheme(light);
        SetViewportOrgEx(panelDc, -panel.left, -panel.top, nullptr);
        PaintAudioOnlyView(panelDc, panel);
        SetViewportOrgEx(panelDc, 0, 0, nullptr);
        Require(GetPixel(panelDc, MulDiv(365, panelWidth, 380),
                         MulDiv(200, panelHeight, 230)) == palette.kBackground,
                "audio-only background follows saved app theme through the real controller");
        Require(GetPixel(panelDc, MulDiv(200, panelWidth, 380),
                         MulDiv(94, panelHeight, 230)) == palette.kControl,
                "audio-only master control renders at its scaled size in both themes");
    }
    g_settings.settingsLightTheme = false;
    g_settings.audioOnly = true;
    ToggleAudioOsd();
    Require(!g_audioOsdVisible.load(std::memory_order_acquire),
            "F3 cannot hide the dedicated audio-only screen");
    SelectObject(panelDc, previousBitmap);
    DeleteObject(panelBitmap);
    DeleteDC(panelDc);
    ReleaseDC(nullptr, screenDc);

    // Replay both DPI/move orderings with negative monitor coordinates and
    // equal/mixed DPI. These are supplied event orders, not a Windows emulator.
    unsigned scenarios=0;
    for(int layout=0;layout<3;++layout)
    for(int mixedDpi=0;mixedDpi<2;++mixedDpi)
    for(int relative=0;relative<2;++relative)
    for(int order=0;order<2;++order)
    for(int repeat=0;repeat<100;++repeat) {
        fixtureMonitors[1]={layout==0?RECT{1920,0,4480,1440}:
                     layout==1?RECT{-2560,0,0,1440}:RECT{0,-1440,2560,0},
                     mixedDpi?144u:96u};
        Reset(relative!=0,true);Enter();
        cursorPoint={fixtureMonitors[1].rect.left+100,fixtureMonitors[1].rect.top+100};
        if(order==0) {DpiTo(fixtureMonitors[1].dpi,1);MoveTo(1);}
        else {MoveTo(1);DpiTo(fixtureMonitors[1].dpi,1);}
        Leave();
        const auto stable=Generation();
        for(int idle=0;idle<20;++idle)
            WndProc(testWindow,WM_SIZE,SIZE_RESTORED,
                MAKELPARAM(simulatedWindowRect.right-simulatedWindowRect.left,simulatedWindowRect.bottom-simulatedWindowRect.top));
        Require(Generation()==stable,"no duplicate-size rebuild loop after settling");
        Require(g_outputTransition.Depth()==0&&!g_outputTransition.Pending(),"no stranded transition");
        Require(simulatedWindowRect.right>simulatedWindowRect.left&&simulatedWindowRect.bottom>simulatedWindowRect.top,"valid geometry");
        ++scenarios;
    }
    // Exercise production WM_SIZE routing for video/audio-only and both frame styles.
    for (bool audio : {false, true}) for (bool borderless : {false, true}) {
        g_settings.audioOnly = audio; g_settings.borderlessWindow = borderless;
        g_settings.roundedCorners = true; g_fullscreen = false;
        g_viewerCorners.Reset(); simulatedMaximized = false;
        WndProc(testWindow, WM_SIZE, SIZE_RESTORED, MAKELPARAM(640,360));
        Require(cornerPreference == DWMWCP_ROUND, "viewer restores standard rounded corners");
        Require(viewerBorderColor == (borderless ? DWMWA_COLOR_NONE : DWMWA_COLOR_DEFAULT),
            "video/audio keeps normal frame; only borderless suppresses DWM outline");
        const int stable = cornerCalls;
        for (int i=0;i<20;++i) WndProc(testWindow, WM_SIZE, SIZE_RESTORED, MAKELPARAM(640,360));
        Require(cornerCalls == stable, "ordinary resize/idle does not repeatedly update DWM");
        simulatedMaximized = true;
        WndProc(testWindow, WM_SIZE, SIZE_MAXIMIZED, MAKELPARAM(1920,1080));
        Require(cornerPreference == DWMWCP_DONOTROUND, "maximized viewer square");
        simulatedMaximized = false; g_fullscreen = true;
        WndProc(testWindow, WM_SIZE, SIZE_RESTORED, MAKELPARAM(1920,1080));
        Require(cornerPreference == DWMWCP_DONOTROUND, "borderless fullscreen square");
        g_fullscreen = false;
        WndProc(testWindow, WM_SIZE, SIZE_RESTORED, MAKELPARAM(640,360));
        Require(cornerPreference == DWMWCP_ROUND, "fullscreen exit rounds again");
        g_settings.roundedCorners = false;
        WndProc(testWindow, WM_SIZE, SIZE_RESTORED, MAKELPARAM(640,360));
        Require(cornerPreference == DWMWCP_DONOTROUND, "OFF stays square in both viewer modes");
        Require(viewerBorderColor == DWMWA_COLOR_DEFAULT, "OFF restores normal window border");
    }
    std::printf("PASS %u topology/order replays: positive geometry, no stranded transition, no idle rebuild loop\n",scenarios);
    std::puts("LIMIT: generations are rebuild requests, not measured GPU recreations or display signal failures.");
    return 0;
}

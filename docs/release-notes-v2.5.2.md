# LLCV v2.5.2

- **FPS 자동 인식:** HDMI 신호가 전환되면 지원하는 캡처 장치에서 60Hz와 120Hz를 다시 확인합니다. 60Hz 캡처에서는 원본 FPS에 맞춰 30→60 또는 60→120fps로 보간하고, 120Hz 캡처에서는 원본을 그대로 재생합니다. 녹화 중에는 캡처를 다시 연결하지 않습니다.
- **RIFE Vulkan:** FHD 비압축 SDR과 저지연 출력에서 FPS 자동 인식을 사용할 수 있습니다.
- **F 키 FPS 표시:** 원본 FPS를 표시합니다. 보간 프레임이 실제로 제출되면 `60 → 120`처럼 원본 FPS와 화면 제출 FPS를 함께 표시합니다.
- **NVIDIA VFG + VSync:** 자동 인식으로 60→120fps를 보간할 때 원본 프레임을 우선합니다. 일시적인 보간 중단과 복구는 화면 알림 대신 Tab 진단에 표시합니다.
- **NVIDIA VSR:** F6으로 빠르게 껐다 켜거나 다른 창에서 돌아왔을 때 다시 적용되도록 개선했습니다. VSR은 60fps 이하에서만 사용할 수 있고, 캡처 FPS는 일반 FPS와 따로 저장합니다.
- **표기 수정:** Tab의 NV12·YUY2·UYVY Full/Limited 표기가 실제 적용값을 따릅니다. VFG 품질과 VSR 도움말도 정리했습니다.

[VSR 사용 안내](USAGE.ko.md#nvidia-vsr-실험적) · [프레임 보간 안내](FRAME_INTERPOLATION.ko.md)

## English

- **Auto-detect FPS:** Supported capture devices recheck 60 Hz and 120 Hz when the HDMI signal changes. At 60 Hz, detected originals can be interpolated from 30 to 60 or 60 to 120 fps. At 120 Hz, playback uses the original frames. Capture does not reconnect while recording.
- **RIFE Vulkan:** Auto-detect FPS is available for uncompressed 1080p SDR capture in low-latency output.
- **F key FPS badge:** Shows original FPS. When generated frames are submitted, it shows both original and submitted FPS, for example `60 → 120`.
- **NVIDIA VFG with VSync:** Auto-detected 60→120 fps interpolation prioritizes original frames. Temporary pauses and recovery appear in Tab diagnostics instead of a playback pop-up.
- **NVIDIA VSR:** VSR refreshes its request after a quick F6 toggle or when returning to the viewer. VSR supports capture rates up to 60 fps and saves its rate separately from the regular FPS setting.
- **Clearer labels:** Tab reports the applied Full/Limited range for NV12, YUY2, and UYVY. VFG quality and VSR help are shorter.

[VSR guide](USAGE.md#nvidia-vsr-experimental) · [Frame interpolation](FRAME_INTERPOLATION.md)

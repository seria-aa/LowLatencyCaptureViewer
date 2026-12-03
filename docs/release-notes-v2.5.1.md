# LLCV v2.5.1

- **FPS 자동 인식 지원 확대:** NVIDIA VFG의 **영상 → 프레임 → FPS 자동 인식**이 FHD뿐 아니라 QHD·4K에서도 동작합니다. 캡처보드가 지원하는 비압축 SDR 60Hz·120Hz 입력에서 30→60fps와 60→120fps 보간을 사용할 수 있습니다. 4K 출력을 위해 FHD·QHD를 업스케일링할 때도 자동 인식은 캡처 원본을 기준으로 합니다.
- **캡처 연결 개선:** 자동 인식에서 장치가 120Hz 영상 모드를 거부하면 해상도를 낮추지 않고 60Hz 연결을 시도합니다. 120Hz와 맞지 않는 VSync 주사율에서도 60Hz 캡처를 우선 시도합니다. 수동 FPS 선택은 바뀌지 않습니다.
- **VSync와 설정 안정화:** 60→120fps 보간에서 표시 기한이 지난 원본을 뒤늦게 제출하지 않습니다. 오디오 전용으로 시작하거나 RIFE가 임시 FHD 입력을 사용해도 저장된 FPS 자동 인식 및 캡처 FPS 설정이 유지됩니다.

[프레임 보간 안내](FRAME_INTERPOLATION.ko.md)

## English

- **Auto-detect FPS:** NVIDIA VFG now supports uncompressed 60 Hz and 120 Hz SDR capture at 1080p, 1440p, and 2160p, with 30→60 and 60→120 fps interpolation. When upscaling FHD or QHD to 4K, detection still uses the captured frames.
- **Capture negotiation:** If the device rejects the 120 Hz video mode, auto detection retries at 60 Hz without lowering the resolution. It also tries 60 Hz first with incompatible VSync refresh rates. Manual FPS selections are unchanged.
- **VSync and settings:** Expired originals are no longer submitted during auto 60→120 fps VSync. Starting in audio-only mode or using RIFE's temporary FHD input no longer changes the saved auto-detection and capture-rate settings.

[Frame interpolation](FRAME_INTERPOLATION.md)

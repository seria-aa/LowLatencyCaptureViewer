# LLCV v2.5.0

- **게임 FPS 자동 인식:** NVIDIA VFG에 **영상 → 프레임 → 게임 FPS 자동 인식** 옵션을 추가했습니다. FHD 120Hz 비압축 SDR 입력에서 30fps 게임은 60fps로, 60fps 게임은 120fps로 보간합니다. 40fps·120fps 영상이나 판정이 어려운 구간은 원본으로 재생합니다. 저지연·독점 전체화면에서 사용할 수 있으며, VSync에서는 모니터를 120Hz로 설정해야 합니다.
- **VFG 시작:** 보간 모델을 불러오는 동안에도 원본 영상이 계속 재생됩니다.
- **진단 표시:** `Tab` 진단에 ‘화면 변화’를 추가했습니다. 캡처 FPS와 별도로 화면 내용이 초당 몇 번 바뀌는지 추정해 표시합니다.
- **녹화 음성 싱크:** 캡처 중 오디오가 잠깐 누락된 뒤 녹화 파일에서 소리가 영상보다 앞서던 문제를 완화했습니다.

[프레임 보간 안내](FRAME_INTERPOLATION.ko.md) · [녹화 안내](RECORDING.ko.md)

## English

- **Detect game FPS:** NVIDIA VFG now offers **Video → Frame rate → Detect game FPS** for uncompressed 1080p120 SDR capture. It interpolates 30 fps games to 60 fps and 60 fps games to 120 fps. It shows original frames for 40 fps, native 120 fps and uncertain patterns. This option works in low-latency and exclusive fullscreen modes; for VSync, set the display to 120 Hz.
- **VFG startup:** Original frames now keep playing while the interpolation model loads.
- **Diagnostics:** The `Tab` overlay now estimates how often the picture changes per second, separately from capture FPS.
- **Recording sync:** Reduced a sync issue that could cause recorded audio to play ahead of the video after a brief capture audio dropout.

[Frame interpolation](FRAME_INTERPOLATION.md) · [Recording](RECORDING.md)

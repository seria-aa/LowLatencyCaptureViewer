# LLCV v2.4.3

- **FPS 표시 기억:** 재생 중 `F`로 FPS 표시를 켜거나 끄면 다음 실행에도 그대로 유지됩니다. `Tab`으로 전체 진단을 닫아도 이전에 선택한 표시로 돌아갑니다.
- **프레임 보간 알림:** 보간 프레임이 잠깐 늦거나 이전 프레임을 처리 중일 때는 알림을 띄우지 않습니다. 기한 초과와 처리 중 건너뛴 횟수는 `Tab`에서 확인할 수 있습니다.
- **RGB24 캡처 + NVIDIA VFG:** 전체 범위 RGB24 입력에서 크기와 색 형식이 이미 맞으면 불필요한 영상 변환을 건너뜁니다. 다른 입력이나 색 변환이 필요한 경우에는 기존 경로를 사용합니다.

[사용 가이드](USAGE.ko.md) · [프레임 보간 안내](FRAME_INTERPOLATION.ko.md)

## English

- **FPS display:** LLCV remembers whether you turned the FPS counter on or off with `F`, including after a restart. Closing full diagnostics with `Tab` restores that choice.
- **Interpolation notices:** A late generated frame or a skipped input while the previous job is running no longer triggers a pop-up. Both counts are still available in `Tab` diagnostics.
- **RGB24 capture with NVIDIA VFG:** When full-range RGB24 already matches the required size and color format, LLCV skips a redundant video conversion. Inputs that need conversion still use the existing path.

[User guide](USAGE.md) · [Frame interpolation guide](FRAME_INTERPOLATION.md)

# LLCV v2.5.4

**NVIDIA VFG:** 60Hz 캡처에서 **FPS 자동 인식**으로 60→120fps 보간을 사용할 때, 저지연 출력(Tearing)에서 중간 프레임이 빠지는 현상을 줄였습니다. 원본 프레임의 출력 시점과 늦은 보간 프레임을 건너뛰는 최종 기한은 그대로입니다.

30→60fps 보간, 수동 FPS, RIFE, VSync, 독점 전체화면의 동작은 바뀌지 않았습니다.

## English

**NVIDIA VFG:** Fewer generated frames are skipped when Auto-detect FPS interpolates 60 to 120 fps from a 60 Hz capture in low-latency output with tearing. Original frame pacing and the final deadline for submitting interpolated frames are unchanged.

This change does not affect 30-to-60 fps interpolation, manual FPS settings, RIFE, VSync, or exclusive fullscreen.

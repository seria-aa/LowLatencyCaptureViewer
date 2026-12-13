# LLCV v2.5.5

- **NVIDIA VFG**를 처음 켤 때 화면이 잠시 멈추는 현상을 줄였습니다. 보간이 준비될 때까지 원본 영상이 계속 재생됩니다.
- **저지연 전체화면(F11)**에서 프레임 보간을 끈 경우, PC 환경에 따라 화면 표시 지연이 줄어듭니다.
- **FPS 자동 인식**에서 화면 일부만 움직일 때 프레임을 더 빠르게 비교합니다. NVIDIA VFG로 60→120fps 보간 시 원본 프레임의 출력 시점도 더 정밀하게 맞춥니다.
- **CMAA2 → NIS**를 사용하는 동안 창 크기를 바꿀 때 처리 시간을 줄였습니다.

## English

- **NVIDIA VFG:** Original frames keep playing while VFG starts up, reducing the brief pause when you first enable interpolation.
- **Low-latency fullscreen (F11):** With interpolation off, supported display configurations can show frames sooner.
- **Auto-detect FPS:** Frame comparisons are faster when only part of the picture changes. NVIDIA VFG also schedules original frames more precisely during 60-to-120 fps interpolation.
- **CMAA2 → NIS:** Resizing the viewer window takes less time.

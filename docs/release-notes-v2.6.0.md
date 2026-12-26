# LLCV v2.6.0

- HDR10(P010) 영상에서도 프레임 보간을 사용할 수 있습니다. RIFE Vulkan은 저지연 모드에서 FHD를, NVIDIA VFG는 FHD·QHD·4K UHD를 지원합니다.
- HDR10에서는 FPS 자동 인식 대신 캡처 속도를 기준으로 보간합니다. 30fps 게임은 30fps로, 60fps 게임은 60fps로 설정하면 각각 60fps와 120fps로 재생할 수 있습니다. SDR로 돌아가면 기존 자동 인식 설정을 다시 사용합니다.
- RIFE의 그래픽 메모리 사용량을 줄였습니다. NVIDIA 그래픽카드에서는 59~60fps 영상을 보간할 때 GPU 클럭을 높게 유지하도록 요청하므로 전력 소모가 늘 수 있습니다.

HDR10 원본은 10비트로 표시합니다. 중간 프레임은 8비트 PQ RGB로 생성한 뒤 P010으로 변환하므로 움직이는 장면의 색상 그라데이션에 띠가 보일 수 있습니다.

## English

- Frame interpolation is now available for HDR10 (P010). RIFE Vulkan supports FHD in low-latency mode. NVIDIA VFG supports FHD, QHD and 4K UHD.
- HDR10 uses the capture rate instead of automatic content FPS detection. Select 30 fps for a 30 fps game or 60 fps for a 60 fps game to target 60 or 120 fps respectively. Switching back to SDR restores your detection preference.
- RIFE uses less GPU memory. On NVIDIA GPUs, RIFE requests higher clocks when interpolating 59–60 fps video, which may increase power consumption.

Original HDR10 frames remain 10-bit. Generated frames use 8-bit PQ RGB before conversion back to P010, so moving gradients may show banding.

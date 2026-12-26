# LLCV v2.6.0

HDR10에서 FPS 자동 인식을 지원하도록 설치 파일과 ZIP을 교체했습니다. 이전 2.6.0을 사용 중이라면 직접 다시 받아 주세요.

- HDR10(P010) 영상에서도 프레임 보간을 사용할 수 있습니다. RIFE Vulkan은 저지연 모드에서 FHD를, NVIDIA VFG는 FHD·QHD·4K UHD를 지원합니다.
- HDR10(P010) 60Hz 캡처에서도 ‘FPS 자동 인식’을 사용할 수 있습니다. 30fps는 60fps로, 60fps는 120fps로 보간합니다. 120Hz 캡처에서는 원본을 표시합니다.
- RIFE의 그래픽 메모리 사용량을 줄였습니다. NVIDIA 그래픽카드에서는 59~60fps 영상을 보간할 때 GPU 클럭을 높게 유지하도록 요청하므로 전력 소모가 늘 수 있습니다.

HDR10 원본은 10비트로 표시합니다. 중간 프레임은 8비트 PQ RGB로 생성한 뒤 P010으로 변환하므로 움직이는 장면의 색상 그라데이션에 띠가 보일 수 있습니다.

## English

The installer and ZIP were rebuilt with HDR10 FPS detection. If you installed the earlier 2.6.0 build, download again to get this change.

- Frame interpolation is now available for HDR10 (P010). RIFE Vulkan supports FHD in low-latency mode. NVIDIA VFG supports FHD, QHD and 4K UHD.
- Auto-detect FPS now supports HDR10 (P010) at 60 Hz. It interpolates 30 fps to 60 fps and 60 fps to 120 fps. A 120 Hz capture plays original frames.
- RIFE uses less GPU memory. On NVIDIA GPUs, RIFE requests higher clocks when interpolating 59–60 fps video, which may increase power consumption.

Original HDR10 frames remain 10-bit. Generated frames use 8-bit PQ RGB before conversion back to P010, so moving gradients may show banding.

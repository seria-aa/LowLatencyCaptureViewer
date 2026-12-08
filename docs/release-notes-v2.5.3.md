# LLCV v2.5.3

- **VSR과 프레임 보간:** VSR을 켜도 지원되는 비압축 SDR 입력에서는 VFG와 RIFE 모두 **FPS 자동 인식**을 선택할 수 있습니다. 60Hz로 캡처하면서 30fps와 60fps 영상을 구분합니다. **자동 (최대 60 fps)**은 캡처 속도만 고릅니다.
- **VFG 완료 대기:** **60 fps**를 직접 선택하면 자동 인식이 켜지지 않으며, 30 fps와 마찬가지로 완료 대기를 선택할 수 있습니다. FPS 자동 인식 중에는 완료 대기가 꺼집니다.
- **FPS 표시(F):** 60fps 홈 화면에서 30fps 게임으로 돌아왔을 때 이전 화면의 수치가 남아 `30 → 120`으로 표시되던 문제를 수정했습니다.
- **창 크기 복원(F5):** 전체화면에서 F5를 두 번 눌러야 캡처 크기의 창으로 돌아오던 문제를 수정했습니다.
- **캡처 프레임 설정:** 별도 추가 설정 없이 **영상 → 프레임** 목록에서 **30 fps (강제)** 또는 **40 fps (강제)**를 선택할 수 있습니다. 장치에 따라 요청이 거부될 수 있습니다.
- **녹화:** 영상과 소리가 기록되기 전에 녹화를 취소하면 빈 파일이 남지 않습니다. 일시 정지 후 녹화를 재개할 때 첫 영상에 맞춰 소리와 경과 시간을 조정합니다.

## English

- **VSR and frame interpolation:** With VSR enabled, VFG and RIFE now offer **Auto-detect FPS** on supported uncompressed SDR inputs. This distinguishes 30 and 60 fps content at a fixed 60 Hz capture rate. **Auto (up to 60 fps)** only selects the capture rate.
- **VFG completion wait:** Manually selecting **60 fps** no longer enables content detection. You can wait for generated frames at fixed 30 or 60 fps. Auto-detect FPS disables this option.
- **FPS counter (F):** Returning from a 60 fps menu to a 30 fps game no longer carries over the previous output rate and shows `30 → 120`.
- **Window size (F5):** Fixed a case where leaving fullscreen at the capture size required pressing F5 twice.
- **Capture rates:** Forced 30 and 40 fps requests are now in the frame rate list under Video. Some devices may reject these rates.
- **Recording:** Canceling before any video or audio arrives no longer leaves an empty file. After a pause, audio and elapsed time align with the first resumed video frame.

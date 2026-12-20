# LLCV v2.5.6

- 스테레오 (자동)에서 캡처 장치가 채널 배치 정보가 있는 5.1·7.1 PCM을 보내면, 센터 채널의 대사까지 좌우에 섞어 재생하고 녹화합니다. 스테레오 입력은 그대로 재생합니다.
- 영상이 나오는데 캡처 장치에서 오디오 데이터가 들어오지 않으면 화면에 안내가 표시됩니다. 별도 오디오 입력이 있으면 영상 탭에서 직접 선택할 수 있습니다.
- 캡처를 시작할 때 일부 장치 연결 오류가 발생하면 같은 장치로 한 번 더 시도합니다.
- 픽셀 포맷과 프레임이 모두 자동이면 60fps까지는 NV12와 YUY2 중 더 빠른 포맷을 선택합니다. 예를 들어 NV12가 10fps, YUY2가 60fps인 경우 YUY2로 시작합니다. MJPEG를 직접 선택해 FPS를 높일 수 있으면 설정에 안내가 표시됩니다.
- FPS 자동 인식에서 화면이 멈춰 있는 동안은 원본을 표시합니다. 60Hz 캡처에서 화면이 다시 움직일 때 이전과 같은 30fps 또는 60fps가 확인되면 보간을 더 빨리 재개합니다.
- 60Hz 캡처에서 FPS 자동 인식을 켜고 내장 보간과 업스케일링을 모두 끄면, 같은 화면을 반복해서 출력하는 횟수를 줄입니다.

## English

- Stereo (automatic) mixes 5.1 or 7.1 PCM with a known channel layout into stereo for playback and recording, keeping center-channel dialogue audible. Stereo input plays unchanged.
- If video plays but the capture device stops sending audio data, LLCV shows a warning. You can select a separate capture audio input in Video when one is available.
- LLCV retries the same capture device once after certain connection errors at startup.
- With both pixel format and frame rate set to Auto, LLCV prefers the faster of NV12 and YUY2 up to 60 fps. If the automatic choice falls short of 60 fps, Settings suggests MJPEG when it offers a higher rate.
- Auto-detect FPS shows original frames during still scenes. With 60 Hz capture, interpolation resumes sooner when motion returns at the same 30 or 60 fps as before.
- With Auto-detect FPS, 60 Hz capture and built-in interpolation and upscaling turned off, LLCV skips redundant presentations of identical frames.

# LLCV v2.5.7

- 재생 중 캡처보드에서 영상이 2초 이상 들어오지 않으면 창 모드에서 ‘영상 신호 대기 중’ 안내가 표시됩니다.
- 5초 이상 영상이 들어오지 않으면 사용 중이던 장치로 한 번만 다시 연결을 시도합니다. 녹화 중에는 다시 연결하지 않습니다.
- 캡처보드가 같은 화면을 계속 보내는 경우에는 재연결하지 않습니다. 게임의 일시 정지 화면이나 로딩 화면에서도 재생을 유지합니다.

## English

- If the capture card stops sending video for two seconds during playback, the windowed viewer displays “Waiting for video signal”.
- After five seconds without video, LLCV tries to reconnect to the same devices once per playback session. It does not reconnect while recording.
- Repeated frames, such as a pause screen or a static loading screen, do not trigger reconnection.

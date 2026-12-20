# LLCV v2.5.6 release candidate

Baseline: v2.5.5 (27c7de4). Candidate branch: release/v2.5.6. See the [release notes](../docs/release-notes-v2.5.6.md).

## Validation

- New x64 Release build in `build-v2560-release-final` with recording, release interpolation, VFG SM 8.6 compatibility and bundled RIFE Vulkan Fast. Diagnostic audio recovery, VFG pacing, upscaling and VSR experiment flags are off.
- Release CTest: 208/209 passed (1,274.82 s, 23 GPU cases, no skips; `release-capture-results.xml`, Release, -j 4). SettingsStoreTests failed the temporary profile's initial DACL protection check in the restricted environment. The same unmodified executable passed separately outside that environment. No application settings were changed for that check.
- During the suite, rebuilt after the UYVY fallback fix and an adjustment to the simulated pre-start audio packet timestamp at low system uptime. Final focused run: 9/9 passed (24.17 s, `release-capture-recheck.xml`, -j 1): DirectShowVideoFormatTests, VideoFormatFaults, VideoLayoutStress, AudioCallbackTests, AudioInputRecoveryTests, SurroundAudioTests, VsrExperimentTests, SettingsControllerTests and CaptureFrameRateOsdTests. All 209 distinct cases passed across runs; this is not a single clean full run on the final snapshot.
- SettingsViewTests expected the disabled channel picker to show the saved Shared choice. Checked the saved choice separately from the active stereo output in Exclusive/ASIO. SettingsControllerTests caught an intermediate status update on return to Shared; the status now reads the saved channel selection even before the picker is restored. Verified 400 controller transitions.
- Simulated device failures verify a single retry with the resolved device IDs, cancellation, no second retry, no retry after startup or access denial and reuse of the selected audio path. The missing-input monitor counts valid silent PCM as live and ignores empty and misaligned packets.
- Simulated capture modes reproduce NV12 at 10 fps masking YUY2 at 60 fps and a 10 fps default with a continuous range up to 60. A regression test also reproduced faster UYVY displacing recordable NV12/YUY2. After the fix, ordinary automatic selection prefers a recordable format, while an explicit rate, an explicit format or driver rejection can still select UYVY. MJPEG remains opt-in.
- At 60 Hz, simulated 30 and 60 fps content resumed at the same cadence after 13, 180 and 3,600 repeated captures. First generation requests occurred 66.7 ms and 33.3 ms after the first change, respectively. These are scheduling intervals, not end-to-end measurements. Changes of rate used normal reacquisition (30 to 60: 183.3 ms; 60 to 30: 366.7 ms).
- Checked 2,048 change/repeat patterns after a pause, 59.94 Hz interruptions, cold startup on a still image, 120 Hz original playback and deferred HDMI reconnection decisions.
- Checked 32 simulated PCM selection/connection/cleanup paths. Automatic stereo can retry stereo if multichannel negotiation fails. Explicit 5.1 never silently falls back.
- Verified front-only stereo at all 65,536 signed 16-bit levels in both six- and eight-channel layouts, center dialogue on both sides, LFE omission, channel isolation, overload handling and rejection of layout changes. Separately reran the extended `SurroundAudioTests` for 16/24/32-bit PCM speaker impulses and floating-point dialogue.
- RecordingDownmixTests: 300/300 video frames in the six-second MP4. All three tones carried solely in the center channel of eight-channel PCM survived AAC decoding. Maximum absolute flash/tone offset: 4.741 ms in this run (file synchronization, not playback latency).
- No physical test on either reporter's hardware, multichannel console, live HDMI transition, clean installation or in-place upgrade in this pass. The original cause of the reported intermittent 0x80004005 is unconfirmed.

## Distribution

- Both the app and the Inno Setup executable have numeric version 2.5.6.0. CMake staging, portable staging and an independently extracted ZIP passed package checks. All 118 relative paths and SHA-256 hashes match the setup manifest; 91 documents and 523 local links checked. No NVIDIA runtime or Dolby preview binaries included.
- `LowLatencyCaptureViewer_v2.5.6_Setup.exe` (28,934,521 bytes): `801f72f7a09abe7e418290ce7a8068a5ec504f2a2698f2da1eba8b2a5b437ede`
- `LowLatencyCaptureViewer_v2.5.6_x64.zip` (29,647,203 bytes): `712ed8030f4833ac3f889ee46720c227e4c159bbb0c2ee394fa8e04d5a5ff3b5`

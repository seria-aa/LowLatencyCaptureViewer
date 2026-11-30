<img align="right" src="docs/images/app-icon.png" width="64" height="64" alt="LLCV">

# LLCV - Low Latency Capture Viewer

A low-latency Windows viewer for video and audio from HDMI capture devices.
Use it to play console games without OBS, or listen in audio-only mode.

**[Download](https://github.com/seria-aa/LowLatencyCaptureViewer/releases/latest)** · [User guide](docs/USAGE.md) · [Release notes](docs/release-notes-v2.4.3.md) · [한국어](README.md)

<br>

| Video settings | Audio settings |
| --- | --- |
| [![Video settings](docs/images/settings-video-en.png)](docs/images/settings-video-en.png) | [![Audio settings](docs/images/settings-audio-en.png)](docs/images/settings-audio-en.png) |

<sub>2.1.6 UI examples. Device lists and supported formats vary by system. Click an image to view it at full resolution.</sub>

<br>

## What's new in 2.4.3

The FPS badge remembers its last setting. Missed interpolation deadlines are reported in Tab diagnostics without interrupting playback. NVIDIA VFG skips a redundant conversion on compatible RGB24 inputs.

## What's new in 2.4.2

Press `F` to show only playback FPS. `Tab` still opens full diagnostics. Interpolation no longer repeats the On notice when it resumes after falling back to original frames. VFG Low also avoids a redundant input copy.

## What's new in 2.4.1

Original frames keep playing while RIFE Vulkan initializes in the background. Jobs that have already missed their deadline skip interpolation. This update also improves GPU error handling for RIFE and NVIDIA VFG.

## What's new in 2.4.0

**RIFE Vulkan** adds frame interpolation for FHD SDR input in low-latency output, without a separate download. Choose RIFE Vulkan or NVIDIA VFG in Frame interpolation settings. Interpolation is off by default, and existing VFG preferences are preserved.

[Frame interpolation guide](docs/FRAME_INTERPOLATION.md)

## What's new in 2.3.2

Choose a playback GPU under **Video → Display**. Automatic prefers a discrete GPU. On hybrid-GPU systems, you can select the compatible NVIDIA GPU for VFG without changing Windows settings.

## What's new in 2.3.1

VFG settings now survive F2 and app restarts. F7 remembers whether playback interpolation was on or off without clearing the VFG checkbox.

## What's new in 2.3.0

Optional **NVIDIA VFG frame interpolation** is off by default. NVIDIA runtimes and models are not bundled.
A compact **REC badge and timer** appears during recording. Windows Explorer shows the duration of normally completed MP4s.
Start video-only if capture audio cannot connect. Press F1 to see all assigned shortcuts.
[Full release notes](docs/release-notes-v2.3.0.md) · [Frame interpolation guide](docs/FRAME_INTERPOLATION.md)

<br>

## Display latency compared with OBS

These measurements were taken with NVIDIA VFG on an instrumented LLCV 2.3.0 build. They do not measure RIFE Vulkan.

| Presentation (fps) | Mean source-frame display latency | Compared with OBS fullscreen |
| --- | ---: | ---: |
| OBS fullscreen projector (60) | 43.5 ms | Baseline |
| LLCV low latency · VFG Low (60 → 120) | 45.1 ms | +1.5 ms |
| LLCV low latency · VFG Medium (60 → 120) | 47.9 ms | +4.4 ms |
| LLCV exclusive fullscreen · VFG Low (60 → 120) | 29.9 ms | −13.6 ms |
| LLCV exclusive fullscreen · VFG Medium (60 → 120) | 32.5 ms | −11.0 ms |

GC573 · RTX 3080 · FHD 60 fps NV12 SDR capture · 4K 144 Hz monitor · OBS 32.2.2. Two runs per condition; the OBS fullscreen runs were measured separately. This is the mean time from the source frame's display event to the matching original frame's display event in the viewer. It does not measure button-to-screen latency, and 120 fps is the interpolation target. Deltas use the unrounded means.

<br>

## Install and run

Requires Windows 10/11 x64 and a capture-device driver.
No codec pack or separate Visual C++ Redistributable installation is needed.
The FFmpeg mux libraries required for recording are included.

Download the installer ending in **Setup.exe** from the [latest release](https://github.com/seria-aa/LowLatencyCaptureViewer/releases/latest).
For the portable version, extract **x64.zip** and run `LowLatencyCaptureViewer.exe`.

1. Close OBS and other apps using the capture device.
2. Check **Capture device** in LLCV and select **Start**.
3. If audio is missing, check **Capture audio device**.

<kbd>F1</kbd> Help · <kbd>F2</kbd> Settings · <kbd>F6</kbd> Upscaling · <kbd>F9</kbd> Record · <kbd>F11</kbd> Fullscreen · <kbd>F12</kbd> Screenshot · <kbd>Tab</kbd> Diagnostics

These are the default keys; change them under **Guide & logs**.

<br>

## Features

- Latest-frame-first presentation with low latency (standard or exclusive fullscreen) and VSync
- NV12/YUY2/UYVY (HDYC), MJPEG, and P010 HDR10 input — UYVY/HDYC supports playback and screenshots, not recording
- Device-advertised RGB24 and XRGB (RGB32) SDR playback, source screenshots, NVIDIA VSR requests and recording — manual selection; [recording converts to BT.709 Limited NV12 (4:2:0)](docs/RECORDING.md)
- Optional 40 fps capture and unlisted 30 fps requests, subject to driver acceptance
- SDR range Auto/Limited/Full, shared by playback, screenshots and recording
- NVIDIA VSR (experimental), with separate or capture-matched display resolutions
- Upscaling: CMAA2 → NIS (High/Preserve) for SDR, NIS + contour protection for HDR10; Off/VSR selection, default sharpness 0.15
- WASAPI Shared/Exclusive, ASIO, console LPCM 5.1, and audio-only mode
- NV12/YUY2/MJPEG/RGB SDR/stereo MP4 recording — codec, quality, volume, pause and splitting
- Source-resolution PNG screenshots with optional clipboard copy
- Local diagnostic ZIPs with logs/settings and partial privacy masking; no automatic upload
- Sleep prevention during playback, with display sleep allowed in audio-only mode
- Dark/light themes, fullscreen, window size locking, volume controls/playback mute, Korean/English UI

HDR10 needs compatible hardware and an HDR display; ASIO needs its driver.
LPCM 5.1 requires multichannel capture and Shared output.

VSR depends on GPU/driver support and may add latency. HDR screenshots are saved as SDR.
See the [feature requirements](docs/USAGE.md#compatibility-and-feature-requirements).

<br>

## Documentation

The [documentation index](docs/INDEX.md) also lists release notes and development/validation records.

- [User guide](docs/USAGE.md) — settings, shortcuts, upscaling/VSR, screenshots and sleep prevention
- [Recording](docs/RECORDING.md) — requirements, quality, splitting and file protection
- [Video and HDR](docs/VIDEO.md) / [Audio and 5.1](docs/AUDIO.md)
- [Troubleshooting](docs/TROUBLESHOOTING.md) / [Diagnostics and logs](docs/DIAGNOSTICS.md) / [Build from source](docs/BUILDING.md)

For Linux, see the independently maintained [LLCV for Linux](https://github.com/Meo-Hong/LLCV-for-Linux) fork.
Installation instructions, supported environments, and support are handled in that repository.

---

Copyright (C) 2026 seria-aa. [GNU GPL v3.0 or later](LICENSE).

# Frame interpolation

[README](../README.en.md) · [User guide](USAGE.md) · [한국어](FRAME_INTERPOLATION.ko.md)

Frame interpolation inserts a generated frame between two captured frames. It smooths preview motion but does not increase the game's frame rate or improve input response. It does not change recordings or source screenshots.

| Method | Capture input | GPU and components |
| --- | --- | --- |
| NVIDIA VFG | FHD, QHD or 4K UHD SDR/HDR10, 24–60 fps | NVIDIA Ada or Blackwell supported by the official Windows x64 runtime |
| RIFE Vulkan | FHD SDR/HDR10, 24–60 fps · low-latency output | Vulkan-capable playback GPU · Fast model included |

- Enable interpolation under **Settings → Frame interpolation** and select RIFE Vulkan or NVIDIA VFG. In new profiles interpolation is off and RIFE Vulkan is selected by default. Existing VFG preferences are preserved. The method does not change automatically.
- RIFE Vulkan does not require a separate download. HUD protection uses luma and color edges by default; you can use luma edges only or turn protection off.
- Original frames keep playing while RIFE starts. If initialization fails or the input is unsupported, playback stays on original frames. After the GPU recovers from an error, toggle interpolation off and on with F7 to retry.
- If RIFE takes too long to release the GPU during shutdown, LLCV offers **Keep waiting** or **Force close** after finishing recording and saving settings. The prompt closes on its own once cleanup finishes.
- RIFE Vulkan accepts NV12, YUY2, UYVY/HDYC, RGB24, XRGB (RGB32), and MJPEG. Starting in low-latency mode sets capture to FHD while keeping the selected pixel format. This also applies to P010 HDR10.
- For HDR10, enable Windows HDR and capture P010 (limited-range PQ/BT.2020). If you used FPS detection in SDR, HDR10 captures at up to 60 fps without detection. Switching back to SDR restores your preference.
- On NVIDIA GPUs, RIFE requests higher GPU clocks when interpolating 59–60 fps video in SDR or HDR10. This can increase power consumption. Turning off interpolation or switching to 30 fps via Auto-detect FPS releases the request.
- Originals stay 10-bit. Generated frames use 8-bit PQ RGB before conversion back to P010. The conversion uses original 10-bit detail in nearly unchanged areas, but moving gradients may still show banding.
- With RIFE selected, the Video tab offers Auto or a listed rate from 24 to 60 fps. Auto-detect FPS is also available for uncompressed 60 Hz SDR input. Starting without RIFE uses your usual capture rate.
- The Video tab previews the effective input without changing display resolution or saved video settings. Switch methods or disable interpolation to see your saved input again. F7 does not reconnect capture.
- VFG works with standard low-latency output, VSync, and exclusive fullscreen. F7 toggles playback without clearing the checkbox. The last on/off choice survives reopening settings with F2 and restarting the app.
- **Standard 2× interpolation:** Auto-detect FPS is not required. Select 30 or 60 fps under Video → Frame rate to interpolate to 60 or 120 fps respectively. **Auto (recommended)** only selects the capture rate; standard interpolation still works if that rate is supported. With VSync, the display must support the interpolated rate and provide a display-ready signal. Compatibility output (Blt) plays originals.
- **Auto-detect FPS:** On uncompressed 60 Hz SDR capture, RIFE and VFG can interpolate detected 30 or 60 fps content to **60 or 120 fps**. A 120 Hz capture plays originals. With VFG in VSync mode, the monitor must support at least the interpolated rate.
- **When auto-detection plays originals:** If interpolation is off or no stable cadence is detected, playback stays on originals. When a capture frame is lost, interpolation skips the incomplete pair and resumes with intact frames.
- **Using VSR as well:** Under Video → Frame rate, **Auto (up to 60 fps)** selects a supported capture rate. **Auto-detect FPS** captures at 60 Hz and detects 30 or 60 fps originals in uncompressed SDR input. A numeric option such as **60 fps** sets a fixed capture rate. Starting without VSR restores the regular FPS setting.
- Detection compares consecutive captures. Isolated one-code YUV chroma changes are indistinguishable from capture noise and cannot trigger interpolation on their own. Repeated capture loss or unstable delivery also falls back to originals. Interpolation resumes when a stable repeat pattern returns. Wait for generated frames does not apply in this mode.
- Without VSR, Auto-detect FPS starts with a 120 Hz probe if the device supports it, then reconnects at 60 Hz when it confirms moving 30 or 60 fps content. It checks again when the signal returns or the capture device reports a rate change. A switch detected while recording is applied after the file is saved, if the switch is still valid.
- **If capture stays at 120 or 60 Hz after switching games:** The capture rate may stay unchanged if the HDMI signal never drops and the device reports no rate change. Restart playback with **Auto-detect FPS** selected and VSR off to check the new game. Switching between 30 and 60 fps content within a 60 Hz capture does not require a restart.
- Ada and Blackwell use NVIDIA's native path. RTX 30 (SM 8.6) is experimental exact-runtime compatibility, verified on RTX 3080. This is not official support or a guarantee for every RTX 30 model.
- If a generated frame is late or the previous job is still running, LLCV shows the original without a pop-up. **Tab diagnostics** counts missed deadlines and busy skips separately.
- **F** shows the detected original FPS. If generated frames are submitted, it shows both values, for example `60 → 120`.
- To use VFG for the first time, open **Settings → Frame interpolation → Download VFG components**. Confirm to download the pinned package (about 416 MiB) from the [NVIDIA package server](https://pypi.nvidia.com/nvidia-vfx/). LLCV verifies it and installs the required DLLs for the current Windows user. No sign-in or admin access is required. The base installer does not bundle NVIDIA DLLs or VFG models.
- Playback works if the download or verification fails. Retry from the same button. Ordinary playback and F7 never start a download.
- Select **Video → Playback GPU**, then press Start. Automatic prefers high-performance GPUs. Exclusive fullscreen uses a GPU connected to the display. If the chosen GPU is unavailable, LLCV tries another playback path. VFG requires a compatible playback GPU; F7 does not switch GPUs.

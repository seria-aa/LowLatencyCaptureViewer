# Frame interpolation

[README](../README.en.md) · [User guide](USAGE.md) · [한국어](FRAME_INTERPOLATION.ko.md)

Frame interpolation inserts a generated frame between two captured frames. It smooths preview motion but does not increase the game's frame rate or improve input response. It does not change recordings or source screenshots.

| Method | Capture input | GPU and components |
| --- | --- | --- |
| NVIDIA VFG | FHD, QHD or 4K UHD SDR, 24–60 fps · automatic content-rate detection for FHD, QHD, or 4K UHD 60/120 Hz input | NVIDIA Ada or Blackwell supported by the official Windows x64 runtime |
| RIFE Vulkan | FHD SDR, 24–60 fps · low-latency output | Vulkan-capable playback GPU · Fast model included |

- Enable interpolation under **Settings → Frame interpolation** and select RIFE Vulkan or NVIDIA VFG. In new profiles interpolation is off and RIFE Vulkan is selected by default. Existing VFG preferences are preserved. The method does not change automatically.
- RIFE Vulkan does not require a separate download. HUD protection uses luma and color edges by default; you can use luma edges only or turn protection off.
- Original frames keep playing while RIFE starts. If initialization fails or the input is unsupported, playback stays on original frames. After the GPU recovers from an error, toggle interpolation off and on with F7 to retry.
- RIFE Vulkan accepts NV12, YUY2, UYVY/HDYC, RGB24, XRGB (RGB32), and MJPEG. Starting in low-latency mode sets capture to FHD while keeping the selected pixel format. P010 HDR is not interpolated and its capture resolution is left unchanged.
- With RIFE selected, the Video tab offers Auto or a detected rate from 24 to 60 fps. Starting without RIFE uses your usual capture rate.
- The Video tab previews the effective input without changing display resolution or saved video settings. Switch methods or disable interpolation to see your saved input again. F7 does not reconnect capture.
- VFG works with standard low-latency output, VSync, and exclusive fullscreen. F7 toggles playback without clearing the checkbox. The last on/off choice survives reopening settings with F2 and restarting the app.
- For 2× interpolation with VSync, the display needs at least twice the capture rate (e.g. 30 fps at 60 Hz, or 60 fps at 120 Hz). If refresh or frame-admission timing is unavailable, playback uses original frames. Legacy Compatibility (Blt) output is not supported.
- In Video → Frame rate, select **Auto-detect FPS** to capture uncompressed SDR at the selected FHD, QHD, or 4K UHD resolution. It prefers 120 fps and uses 60 fps if that capture mode does not offer 120 fps. With VFG in low-latency or exclusive fullscreen mode, stable repeat patterns are interpolated **30→60 and 60→120 fps**. In VSync, 120 Hz capture needs a 120 Hz display; with 60 Hz capture, the display must be fast enough for 30→60 or 60→120 respectively. Compatibility mode plays originals. A skipped source frame does not change the detected rate: the affected pair is skipped, and interpolation resumes on the next intact pair. 40 fps, native 120 fps, and unrecognized patterns pass through; if a generated frame misses its slot, the original is shown. **Auto (recommended)** and manual **120 fps** still set the capture rate only.
- Detection compares consecutive captures. Isolated one-code YUV chroma changes are indistinguishable from capture noise and cannot trigger interpolation on their own. Repeated capture loss or unstable delivery also falls back to originals. Interpolation resumes when a stable repeat pattern returns. Wait for generated frames does not apply in this mode.
- If the capture device rejects the 120 fps video format during connection, LLCV retries at 60 fps without changing the resolution or a manually selected pixel format. For VSync at an incompatible refresh rate, such as 60 or 144 Hz, it tries 60 fps first. Neither choice changes the saved preference, and manually selected rates are not retried at a different rate.
- Ada and Blackwell use NVIDIA's native path. RTX 30 (SM 8.6) is experimental exact-runtime compatibility, verified on RTX 3080. This is not official support or a guarantee for every RTX 30 model.
- If a generated frame is late or the previous job is still running, LLCV shows the original without a pop-up. **Tab diagnostics** counts missed deadlines and busy skips separately.
- **F** shows only playback FPS, including generated frames submitted for display.
- To use VFG for the first time, open **Settings → Frame interpolation → Download VFG components**. Confirm to download the pinned package (about 416 MiB) from the [NVIDIA package server](https://pypi.nvidia.com/nvidia-vfx/). LLCV verifies it and installs the required DLLs for the current Windows user. No sign-in or admin access is required. The base installer does not bundle NVIDIA DLLs or VFG models.
- Playback works if the download or verification fails. Retry from the same button. Ordinary playback and F7 never start a download.
- Select **Video → Playback GPU**, then press Start. Automatic prefers high-performance GPUs. Exclusive fullscreen uses a GPU connected to the display. If the chosen GPU is unavailable, LLCV tries another playback path. VFG requires a compatible playback GPU; F7 does not switch GPUs.

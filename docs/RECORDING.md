<img align="right" src="images/app-icon.png" width="40" height="40" alt="LLCV">

# Recording

[README](../README.en.md) · [Documentation](INDEX.md) · [한국어](RECORDING.ko.md)

Records NV12/YUY2/MJPEG/RGB SDR video with 48 kHz, 16-bit stereo PCM input to MP4.
**Stereo (automatic)** also records 6/8-channel PCM as stereo, including center dialogue.
MJPEG input is decoded on the recording worker and saved with the selected H.264, HEVC or AV1 encoder.
MJPEG recording adds decoding work and can increase CPU usage.
Recordings use the same color interpretation as playback and screenshots. **Video → SDR color range**
applies to all SDR inputs; **MJPEG matrix** applies only to MJPEG. Both default to Auto.
HDR, multichannel and audio-only recording are not supported; playback supports more formats.
If the capture device flags a short audio dropout (up to one second) and both its timestamps and packet delivery confirm the gap, the recording inserts silence to keep later audio in sync. Late delivery alone does not add silence.
UYVY/HDYC also supports playback/screenshots only; attempting to record shows an explanation. Select NV12, YUY2, MJPEG, RGB24 or XRGB (RGB32) if your device offers it.

RGB24/XRGB (RGB32) SDR input can also be recorded. The recording worker
converts it to BT.709 Limited NV12 (4:2:0), fusing downscaling when requested.
Input range and orientation are honored; playback, original PNGs, VSR and OSD remain separate.
CPU usage and raw capture copy volume can increase. Lower recording resolution/FPS caps for high-resolution input.
Before creating an RGB recording file, the worker measures the selected conversion route.
If it has insufficient frame-time headroom, recording does not start and asks you to lower
the recording resolution/FPS; your selected FPS is never changed automatically.
This short check cannot guarantee sustained throughput under changing system load.
RGB raw and converted frame pools are capped at 128 MiB and 192 MiB respectively
(up to 16 buffers each). At 4K RGB32, native recording uses about 316 MiB for these pools;
the default 1080p output uses about 174 MiB. Audio, encoder and GPU allocations are additional.

![Recording settings example](images/settings-recording-en.png)

<sub>Example rendered from the 2.1.6 UI code. Encoder support varies by system.</sub>

<br>

## Start and stop

1. Set the save folder, codec and quality under **Recording**.
2. Start SDR/stereo playback, then press **F9** to record. Press it again to finalize.
3. During recording, **● REC** and the elapsed time appear at the bottom right. When **Finalizing** completes, choose **Open video** or **Open folder**.

Pressing **F9** again before either track has started shows **Recording cancelled** and leaves no empty recording.

**F2** opens general settings, not the Recording tab. While recording or paused, it first asks
whether to finish the recording; **No** keeps playback and the recording state unchanged.
To pause/resume without leaving playback, click the corner recording indicator to open its settings.

Opening the Recording tab for the first time checks encoder support. Supported codecs and rate-control modes become selectable when the check completes; you can close settings before it finishes.
**Encoder check could not finish** means the check failed, not that the codecs are unsupported. Close and reopen settings to retry.

F9 is the default and can be changed under **Guide & logs**. If an existing binding already uses F9, an unused function key is assigned; check the displayed binding.
While settings are open, the recording shortcut works only with **F1–F24 except F4**, with or without Ctrl/Alt/Shift. Other assigned keys still work in the viewer and retain their normal editing/navigation behavior in settings.
During recording, the Recording tab offers pause/resume. Paused time is removed from the file timeline while playback continues.
After you resume, the timer restarts with the first video frame. If audio arrives first, the recorder trims it to that frame.
The corner recording indicator and OSD are not included in the recording.

<br>

## Quality and file size

Defaults: **H.264 · automatic hardware · quality (CQP) · balanced (QP 23)**, **1080p/60fps limits**, AAC 192 kbps, recording volume 100% and splitting off. Lower-resolution/rate input stays unchanged, and existing saved recording preferences are preserved.

| Setting | Behavior |
| --- | --- |
| H.264 / HEVC / AV1 | Enabled only when the installed encoder and container support it. Availability does not guarantee real-time encoding at every resolution/rate. |
| Encoder | Automatic hardware or a supported CPU encoder. No separate software AV1 encoder is bundled. |
| Quality (CQP) | Smaller files (QP 26), balanced (QP 23), higher quality (QP 20). Size varies with content; the same QP does not imply identical quality across codecs/vendors. |
| Target bitrate | Video 2–100 Mbps, audio 128/192 kbps. Actual size depends on encoder behavior and container overhead. |
| Resolution / frame limit | Match capture or 1440p/1080p/720p and 60/30 fps. Never raises the source size/rate and does not alter playback settings. |
| Automatic splitting | Off, duration (15/30/60/120 minutes), or size (1/2/4/8/16 GiB). A segment waits for an independently decodable boundary and may exceed the threshold. |

Set **Recording volume**, next to **Audio (AAC)** in the **Recording** tab, to 0–100% before recording. The default is 100%; 0% mutes the recording. This setting is saved separately from playback volume.
CMAA2 → NIS, VSR, display scaling/placement, OSD, screenshot processing, playback volume changes and playback mute do not affect recordings.
Unsupported combinations report an error instead of silently changing codec or switching to CPU encoding.
If encoding affects playback or cannot keep up, lower the recording resolution/frame-rate limit first.

<br>

## Storage and file protection

The default folder is **Videos → LLCV**. Choose another folder in settings.
The idle Recording tab also queries space asynchronously, so a slow or unresponsive location does not hold up the settings window.
Remaining space updates during recording. If it cannot be checked for the displayed folder, the app shows it as unavailable, not as zero.
Space queries run asynchronously on the existing storage worker, so encoding does not wait for them. Updates can lag; the finalization reserve and detection of actual write failures remain in place.
Long storage stalls can still exhaust bounded queues or delay finalization.
Low space, write failures and overload stop recording with a notice while playback continues.
Closing during recording asks for confirmation, then finishes saving. If saving stalls, follow the prompt; forcing an exit may lose the final section.

H.264, HEVC and AV1 use hybrid MP4: fragmented during recording, with a conventional MP4 sample index completed on normal stop. This lets Windows Explorer read the completed file's duration without re-encoding or copying the media payload. Completed split files receive the same index. Existing recordings are not changed.
Already-written fragments may survive an unexpected exit, but the final fragment, OS write cache and disk failures are not fully protected. An interrupted file may still lack duration in Explorer; keep it and check it with a compatible player. This is not automatic recovery or a lossless guarantee.

Playback settings keep their existing location. Recording preferences are separate; the internal filename `recording-prototype.ini` is retained for compatibility with prototype users. Copies of the installation folder share settings within the same Windows account.
If an individual recording preference is invalid, only that field falls back to its default. Valid folder/codec/encoder choices survive; loading does not rewrite the source file. Legacy files missing resolution/FPS caps retain their original match-capture interpretation.

---

[User guide](USAGE.md) · [Troubleshooting](TROUBLESHOOTING.md) · [한국어](RECORDING.ko.md)

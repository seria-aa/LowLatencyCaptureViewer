<img align="right" src="images/app-icon.png" width="40" height="40" alt="LLCV">

# Low-latency audio

[README](../README.en.md) · [Documentation](INDEX.md) · [한국어](AUDIO.ko.md)

[Capture audio selection](#capture-audio-selection) · [Console LPCM 5.1 (since v1.2.10)](#console-lpcm-51-since-v1210) · [Audio-only mode](#audio-only-mode) · [WASAPI Shared and Exclusive](#wasapi-shared-and-exclusive) · [ASIO](#asio) · [Output-device switching](#output-device-switching) · [WASAPI buffer and PCM target](#wasapi-buffer-and-pcm-target) · [Clock-drift correction](#clock-drift-correction) · [Volume and background mute](#volume-and-background-mute)

Keys in this guide are defaults. If you [change a shortcut](USAGE.md#changing-shortcuts),
use its assigned key instead.

<br>

## Capture audio selection

Automatic selection first looks for a 48 kHz PCM audio pin inside the
selected video capture filter. If a USB device exposes audio as a separate
DirectShow input, the viewer tries to match it by name. Select the corresponding
audio input manually when automatic matching is not correct.

Capture-audio capability checks run in the background. While Settings is open,
results are reused when changing options; use **Refresh** to query the selected
device again after a device or driver change.

Video and audio from separate filters can use slightly different hardware
clocks. Over a long session this can move the PCM queue away from its target.
Clock-drift correction is normally unnecessary for a device with a shared
clock, but may be useful for separate USB video and audio paths.

<br>

## Console LPCM 5.1 (since v1.2.10)

**Stereo (automatic)** is the default. Stereo input passes through unchanged.
If the device offers 6- or 8-channel PCM with a known layout, LLCV tries it first.
It mixes center dialogue into both sides and surround into the corresponding side,
excluding LFE. Recordings use the same stereo mix. If multichannel connection fails,
LLCV retries with stereo. If the device only exposes two channels and dialogue is missing,
set the console to stereo too.

Choose **Console LPCM 5.1** for 5.1 speakers only. This requires WASAPI Shared.

- Set the console to **5.1 LPCM**. Dolby/DTS bitstream decoding and virtual surround
  are not supported.
- The capture device must expose **48 kHz six- or eight-channel PCM** to the PC.
  HDMI surround passthrough alone does not establish capture support.
- Configure the Windows playback speakers as 5.1 for discrete surround. Windows
  downmixes when using a stereo playback endpoint.
- Six-channel input retains center and LFE. Eight-channel input folds back and
  side surrounds into 5.1 at -3 dB per contribution. Unknown/unsupported speaker
  masks are rejected rather than guessed.
- Master volume and mute affect every channel. L/R controls affect front and
  surround speakers on that side; center and LFE use master only. The two meters
  also include center/LFE peaks, not six independent channel readings.
- Some output formats require the classic Shared compatibility path. Check the
  actual output buffer in Tab diagnostics. PCM target and drift settings are unchanged.

Physical capture/playback channel verification is still pending. Use the console
speaker test to check center, surround and LFE routing, and attach diagnostic logs
for failures. Do not open another capture app concurrently during testing.
If the input channel count or format changes during playback, playback stops and
settings reopen. Finalize the console audio settings before starting again.

<br>

## Audio-only mode

Enable **Audio-only mode** to skip the video pin, D3D11 renderer, and video
presentation path. The app runs only the capture-audio-to-selected-output path. If audio
is exposed on the video filter, only that audio pin is connected; when a
separate capture-audio device is selected, only its DirectShow audio filter is
used. WASAPI mode, PCM target, and clock-drift correction remain available with
the same behavior as normal mode. A dedicated audio view shows master and L/R
volume, output levels in dBFS, and clipping status. Scroll anywhere within a
master or channel control to adjust its volume; double-click it to reset to
100%. The header, footer, and gaps between controls do not change volume.
When volume boost is allowed, the master control shows **Up to 200%**; its number
turns amber above 100%. This indicates amplification, not clipping. Actual
clipping is shown separately in the status line.
With **Hide title bar**
enabled, the audio-only window is also borderless. Drag anywhere in the view,
including the master and L/R controls, to move the window; drag an edge to resize
it at a fixed aspect ratio. Master and L/R controls highlight on hover while
remaining draggable.
The minimum window size follows Windows display scaling to keep text and controls readable in a compact window.
The chosen size is saved independently of video-mode sizing and restored on the next launch.

**Prevent sleep during playback** is enabled by default. In audio-only mode it
requests that the system stay awake but allows the screen to turn off. The
request is released when playback ends or fails; Windows power settings are
not changed.

<br>

## WASAPI Shared and Exclusive

**WASAPI Shared** allows other applications to use the output device and keeps
Windows shared-mode effects available. It is the recommended default.

When the endpoint supports `IAudioClient3`, the viewer reads its valid shared
engine periods and starts an event-driven stream with the closest supported
low-latency period through `InitializeSharedAudioStream`. The settings window
shows the supported range and the Tab overlay reports the active period.

Shared capability checks run in the background and are cached per endpoint
while Settings is open. **Refresh** updates the selected device's information;
if used in ASIO mode, returning to Shared queries the retained WASAPI device.
Changing options alone does not repeatedly probe an already checked endpoint.

If `IAudioClient3` is unavailable for the endpoint or format, the viewer falls
back automatically to classic WASAPI Shared. This is a compatibility fallback,
not an initialization failure.

**WASAPI Exclusive** opens the output endpoint directly. It can reduce the
shared-mixer path, but other applications may be unable to use that endpoint at
the same time. Shared-mode APO/DSP processing such as Equalizer APO, HeSuVi, or
Windows spatial effects may also be bypassed. Use Shared when those effects or
general compatibility are required.

Exclusive is offered only after the application has performed a short,
per-endpoint playback-event preflight. The output device list labels each
endpoint as available, unavailable, checking, or retry required; results are
cached by endpoint ID. Preflight uses the renderer's aligned initialization
and whole-packet writes, assessing the actual device period. Busy/disconnected
devices and unstable timing remain unverified rather than permanently unsupported.
Completed attempts are reused across mode switches and launches; use the manual
rescan button to retry. Version 2.0.2 invalidates older probe records once.
This avoids presenting Exclusive for drivers that accept
initialization but do not deliver usable event timing. A passing preflight is
not a universal guarantee, so switch back to Shared or ASIO and attach a log if
the endpoint still misbehaves.

<br>

## ASIO

ASIO appears in the settings only when an installed ASIO driver is detected.
Driver DLLs are not bundled; the selected driver's own buffer size is used. The
capture path supplies 48 kHz PCM, so a driver that cannot run at 48 kHz is
rejected and that run falls back to WASAPI Shared. ASIO output follows the
ASIO driver's output clock, but it supports the same app-side Off/Auto/On
clock-drift correction choices as WASAPI. When enabled, the resampler adjusts
the capture PCM rate without adding a separate queue. Use WASAPI Shared when
Windows APO/DSP effects are required.

At playback start and output restart, saved volume and mute apply from the
first ASIO audio buffer. If ASIO cannot open and output falls back to Shared,
the selected ASIO mode and driver are retained for the next attempt. Tab
diagnostics show the actual active output mode and device, not just the saved
selection.

<br>

## Output-device switching

Switching between WASAPI and ASIO in Settings retains the WASAPI endpoint and
ASIO driver choices separately, along with valid WASAPI buffer choices. ASIO
continues to use its driver's buffer setting; returning to WASAPI restores its
previous supported buffer selection.

With **Follow the Windows default output device**, changing the Windows default
while the viewer is running reopens only WASAPI output. Video capture remains
running. Pending PCM is cleared so that endpoint initialization time does not
become accumulated playback latency; a short silence or small click can occur
during the switch.

Choose a fixed endpoint when the viewer should remain on one device regardless
of Windows default-device changes.

<br>

## WASAPI buffer and PCM target

These controls affect different parts of the path:

- **WASAPI output buffer** requests the endpoint's output period or buffer.
- **PCM buffer target** is the application's capture-to-render safety depth.
- **Clock-drift correction** changes the long-run sample-rate relationship; it
  does not replace either buffer setting.

New installations start with a 25 ms PCM target. Only legacy saved 20 ms targets
are upgraded to 25 ms once on first launch; other values are preserved. Choosing
20 ms afterward is respected on subsequent launches.
Once a system is stable, try `25 → 20 → 15 → 10 ms` only when lower latency
matters more than scheduling headroom;
raise a too-small target back to 15, 20, 25, or 30 ms when underruns repeat. A
larger target improves scheduling tolerance but adds the same amount of audio
queueing. A single occasional underrun is not necessarily audible or a reason
to raise the target.

The DirectShow allocator reported in the log is controlled partly by the
capture driver. Its block size or buffer count does not necessarily equal the
amount of audio queued by this application.

<br>

## Clock-drift correction

**Off** leaves PCM samples unaltered. **Auto** (the default) watches the PCM
queue and starts correction only after an imbalance has remained for five
seconds; once started, it stays on for that session instead of repeatedly
toggling. **On** uses the resampler from startup. Choose Auto when a
long-running session shows repeated breakup or a persistent, growing PCM queue
imbalance—especially when video and audio use separate capture filters.

Correction makes small continuous rate adjustments to keep the PCM queue near
its target. It does not intentionally add another frame or packet queue. Use the
Tab overlay for 10–30 minutes before deciding from the estimated ppm value;
short startup or scheduling disturbances can distort the estimate.

<br>

## Volume and background mute

The mouse wheel changes volume in 5% steps. With mute off and master/L/R all at
100%, PCM volume processing is bypassed. **Allow volume boost above 100%** permits up to 200% digital gain
without adding an audio buffer, but loud signals may clip.

To adjust channels independently, show the meter with `F3` in video mode or
use the always-visible audio-only view, then scroll over an **L** or **R** card.
Only that channel changes, in 5% steps. In video mode, scrolling over the master
area or outside the channel cards changes master volume. In audio-only mode,
the wheel acts only inside master/L/R controls; the header, footer, and gaps
do not change volume. Independent L/R gain remains
limited to 100%; the optional 200% boost applies only to the master volume.

The **speaker button in the F3 audio OSD or audio-only view**, or **M** (customizable), toggles
playback mute without changing the previous volume or recorded audio. Wheel adjustments
and volume resets also unmute. Mute state resets on app exit and is independent of background auto-mute.
With the audio OSD hidden, a small translucent mute icon remains at the top-right of the video.
It disappears on unmute and is not included in recordings.

Background auto-mute changes output gain only. Capture and WASAPI consumption
continue while the window is inactive, preventing accumulated PCM latency when
the viewer becomes active again.

---

[README](../README.en.md) · [Documentation](INDEX.md) · [한국어](AUDIO.ko.md)

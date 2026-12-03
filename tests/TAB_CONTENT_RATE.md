# Tab picture-change diagnostic

The FPS badge does not sample pixels. Full video diagnostics compare fixed
visible rows of the original input (decoded NV12 for MJPEG), before overlays
or interpolation. The first second and gaps in the delivered capture sequence
are unmeasured, not zero. Static images can legitimately measure zero. Changes
between sampled rows can be missed. Do not use this estimate to discard or
schedule frames.

## Local performance check (2026-12-03)

GC573, RTX 3080, 3840×2160 RGB24 at 60 fps, VFG Medium, low latency. Both
conditions used the same diagnostic executable with the Tab overlay visible.
Four 30-second runs, excluding the first 5 seconds each. Only the sampling
gate changed. No busy decisions in the retained windows.

| Sampling | Eligible pairs | Late | Arrival to ready p95, ready pairs only |
| --- | ---: | ---: | ---: |
| Off | 1477 | 518 | 8.271 ms |
| On | 1482 | 353 | 8.232 ms |
| On | 1483 | 353 | 8.267 ms |
| Off | 1484 | 400 | 8.238 ms |

Both sampled runs reported a first complete window of 0.0 changes/s.
This checks the cost on this input, not recognition of moving game footage
or a benefit to interpolation. Deadlines were missed even with sampling off.
In the standalone synthetic 4K 2:2 test (300 timed observations), comparison
p95 was 0.022 ms for RGB24 and 0.015 ms for NV12 on this PC.

To repeat, use a private VFG pacing build with the normal isolated 4K RGB24
VFG smoke arguments, legacy pacing and a unique trace file for each run.
Add `--smoke-test-overlay --smoke-test-30` to both cases; add
`--smoke-test-content-baseline` only to the off case. Compare late counts
as well as ready-only percentiles. Check the connected format and, for the
on case, the first complete sampling window in the isolated log.

## Automatic VFG playback on a 144 Hz display

### First midpoint request

On a deterministic 120 Hz capture clock, the release fixture starts at each
possible phase of a stable 2:2 or 4:4 repeat. Time starts at the first
observation; the endpoint is the first midpoint request (not GPU completion
or display). Previously the content window started after clock validation.

| Source | Previous request | Overlapping clock and picture checks |
| --- | ---: | ---: |
| 60 fps (2 phases) | 383.3–391.7 ms | 216.7–225.0 ms |
| 30 fps (4 phases) | 566.7–591.7 ms | 375.0–400.0 ms |

Run `ContentFrameRateTests --check-startup` to print the per-phase times.
The normal test also checks the startup bound. No seed, hold or generated
request is admitted on a partial clock window. Capture gaps, rejected timing
and a slow/fast burst whose average resembles 120 Hz must not supply stale
votes. This change affects acquisition, not steady-state interpolation latency.

### Display timing

On 2026-12-03 the GC573 negotiated FHD NV12 at 120 fps. An isolated RTX 3080
diagnostic build substituted known 30/60/40/120 fps patterns at the real
capture callbacks (not recordings of four games). Each output mode ran for
30 seconds with VFG Medium. The exclusive run logged DXGI actual=1.

| Mode | 30→60 Present interval, median | 60→120 Present interval, median | Generated / late / busy |
| --- | ---: | ---: | ---: |
| Low latency | 16.77 ms | 8.57 ms | 645 / 1 / 0 |
| Exclusive fullscreen | 16.78 ms | 8.46 ms | 621 / 1 / 0 |

Intervals are between successive Present calls within each detected rate,
not optical display times. Neither undecided nor native-120 trace rows had
a generated Present. The 40 fps pattern is intentionally not interpolated.
To reproduce, run the private pacing build with the bounded smoke switches
`--smoke-test --smoke-test-30 --smoke-test-video-format nv12 --smoke-test-resolution 1920x1080 --smoke-test-fps 120 --smoke-test-frame-interpolation vfg --smoke-test-vfg-cadence --smoke-test-cadence-pattern`,
add `--smoke-test-cadence-display low` or `exclusive`, and provide a fresh
path with `--smoke-test-cadence-trace`. Omit the pattern switch for live pixels.

For the final submission deadline, add `--smoke-test-cadence-stall` to
the patterned run. This stalls the diagnostic renderer after drawing every
40th ready midpoint. Run `python tests/CheckVfgCadenceFallback.py <run-dir>`
with the directory containing submit.csv and the isolated profile. On the
same hardware at 144 Hz, all 16 injected stalls in low-latency mode and all
15 in exclusive fullscreen produced a successful original Present for the
same capture, no generated Present, and subsequent interpolation at both
source rates. This verifies app submissions, not monitor scan-out or 120 Hz
VSync hardware timing.

### 4K scaler interaction

Add `--smoke-test-cadence-upscale 4k` on the private diagnostic build for
FHD or QHD input. Check the connected input layout, a 3840×2160 swap chain,
and `CMAA2 -> NIS active=1` before interpreting `submit.csv`. On GC573 +
RTX 3080, 4K output with VFG Medium kept both detected rates working with
FHD NV12 60 Hz (low latency and 144 Hz VSync) and QHD RGB24 120 Hz (low
latency and exclusive). All 87 injected *midpoint* stalls in those runs
submitted the matching original instead and recovered afterward.

For a separate VSync test, use FHD NV12 60 Hz with the same 4K output and
use `--smoke-test-cadence-stall-original` instead of the midpoint stall.
It delays the renderer after a generated 60→120 frame, before checking the
next DXGI credit. The original audit reproduced the issue: all eight marked
originals were submitted 24–26 ms after capture, after their 16.67 ms slot.
Run `python tests/CheckVfgCadenceFallback.py --vsync-original <run-dir>` to
check that the expired originals are not submitted and 60→120 resumes on a
later capture. This is separate from the same-frame fallback when a midpoint
itself is late.

With the original 120 fps input options, use the low-latency display and add
`--smoke-test-cadence-reject-120` to exercise a rejected video pin connection
after selecting the 120 fps format. The capture log should show a retry on
the same resolution and manually selected format at 60 fps. Check the final
negotiated layout and both detected rates in the trace, not just the retry
message.

After the fixes, the original-slot test skipped all eight expired originals
and resumed 60→120 after about 33.3 ms each time. The rejected-120 test
reconnected at FHD NV12 60 fps and submitted 482 midpoints in the 30 fps
phases and 700 in the 60 fps phases.

Unstalled 30-second comparisons with the same 4K CMAA2→NIS output:

| Input / display | Before: mean VFG GPU time / late midpoints | After: mean VFG GPU time / late midpoints |
| --- | --- | --- |
| FHD NV12 60 / VSync | 2.874 ms / 10 | 2.846 ms / 11 |
| QHD RGB24 120 / low latency | 3.272 ms / 6 | 3.413 ms / 21, 3.270 ms / 4, 3.250 ms / 1 |

The first QHD run had a cluster of late midpoints; it did not repeat.
These are VFG GPU-stage measurements and submission counts, not optical
display latency or a guarantee for other GPUs.

For a held-upload A/B, use the same patterned low-latency command above
without the injected stall. Add `--smoke-test-cadence-upload-baseline`
only to the control runs: it uploads the original even when the plan holds
the previous image. It does not change the capture pattern, VFG loading,
or the presentation policy. Alternate runs and compare the session's
generated/late counters; a trace row's status can persist on repeat slots
and is not a count of individual deadline misses.

GC573 + RTX 3080, FHD120 NV12 mixed fixture, four 30-second runs on
2026-12-04: baseline / skip / skip / baseline generated 636 / 643 / 641 /
656 midpoints and missed 20 / 15 / 17 / 3 deadlines. The skip runs each
logged at least 600 omitted uploads; none of the four reported busy skips
or replaced captures in the smoke summary. These results confirm less
upload work, not a lower deadline-miss rate.

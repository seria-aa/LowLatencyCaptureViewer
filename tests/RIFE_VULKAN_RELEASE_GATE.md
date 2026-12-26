# RIFE Vulkan release gate

- Configure the VFG release build with `LLCV_RIFE_VULKAN=ON`, the Vulkan headers
  and static-CRT replay-enabled ncnn SDK. Set `LLCV_RIFE_VULKAN_MODELS` to the
  directory containing the four reference Fast files and `LLCV_RIFE_NCNN_SOURCE`
  to the patched source tree including its glslang submodule. Leave both model
  and source paths empty for a diagnostics-only build.
- CMake pins all four Fast files by SHA-256. Installers and ZIPs include only
  these four files and the three license notices. The NVIDIA package stays
  separate. The exact ncnn replay patch is in `third_party/frame-generation`.
  Preserve model conversion inputs and reproducible instructions with the
  release sources.
- Test fresh profiles and upgrades: frame interpolation remains off for a new
  profile. A legacy enabled VFG preference must remain VFG, including a saved
  F7-off state. The default method in a fresh profile is RIFE; preview profiles
  with the retired Automatic method also resolve to RIFE. The method remains
  independent of VFG download and hardware readiness.
- Test the real settings window, F7 persistence, and original-frame fallback
  for unsupported formats, missing models, and unsupported Vulkan devices.
  RIFE is restricted to FHD SDR/HDR10 in low-latency presentation. Verify the
  selected SDR formats and check P010 with both chroma locations using ReleaseInterpolationPolicyTests --hdr-gpu rife-vulkan top (or left).
  Repeat with `--hdr-gpu rife-vulkan left 1920 60` and `top 1920 60` without
  a trace file. Check the ramp, moving bar and patch codes. On a supported
  NVIDIA adapter verify one clock boost request for 59–60 fps RIFE in SDR
  and HDR10 and a matching release on F7-off, backend failure and teardown.
  With 60 Hz SDR capture, check auto-detected 60 → still → 30 → 60: release
  at still, stay off at 30, resume at 60. Reseeding a dropped 60 fps frame
  must not toggle boost. Check that manual 30 fps and VFG never request it,
  and that missing or unsupported NVAPI does not prevent Vulkan playback.
  Check that the RIFE rate picker lists only Auto and supported 24–60 fps
  options and leaves the ordinary capture rate untouched.

## Vulkan submission trace

- Run the worker-failure diagnostic. An input waiting on D3D, a rejected
  submission or a history-only job must never authorize an early GPU wait
  for a midpoint. For HDR60 check original Present intervals as well as the
  percentage of midpoints submitted within the deadline.

- Use a new CSV path with `--rife-vulkan-trace` in the isolated
  `--rife-vulkan-fast` diagnostic run. A prior CSV with different columns
  is rejected, not appended to.
- Join the renderer and worker timestamps by job ticket within the same
  playback session. Compare `d3d_input_ready_us - d3d_input_wait_begin_us`
  with `d3d_input_wait_begin_us - worker_enqueued_us`. The latter includes
  the worker handoff and command preparation. `vk_submit_begin_us` is when
  the Vulkan call begins, not when the GPU starts executing.
- Count jobs marked `generate` with `vk_submit_result=0` whose Vulkan submission
  begins at or after their deadline. A zero timestamp means the event was not recorded. Keep
  the on-time-ready rate separate from the rate of accepted generated
  Presents, which uses all inputs inspected by the interpolation session,
  including busy and seed inputs. Present acceptance is not scan-out.
- `expired_before_graph=1` identifies a job accepted for generation on the
  render thread that was already late after the worker's D3D11 input wait.
  It advances history without writing or presenting a midpoint. Also verify
  that a fresh playback session continues showing originals while the backend
  loads, and does not adopt an abandoned initialization after renderer reset.
- In the worker-failure diagnostic, inject device loss before the first
  startup upload and verify that the next backend creates a fresh device.
  A preparation failure or the 10-second UI limit must keep original
  playback running. Cancellation prevents further initialization work at
  safe points; an already submitted Vulkan command still owns its resources
  until completion or confirmed device loss. The UI limit is not a process
  exit timeout for an unresponsive driver.

## v2.5.0 preparation

- Local candidate on `release/v2.5.0`, based on the v2.4.3 merge.
  Fresh x64 Release build `build-v2500-release`; the pre-startup-change
  baseline passed all 207 tests (0 failures, 1344.24 s). The updated
  candidate also passed the full 207-test suite with no retries (1492.58 s).
- The candidate's content-rate tests passed, including clock jitter, missing
  samples, native/unsupported repeat patterns and late-slot admission.
  At FHD the NV12, YUY2 and UYVY fixtures each requested 180 midpoints in 360
  samples. Full Tab diagnostics estimate picture changes; this estimate is
  not used to decide which originals to discard.
- In the overlapping-window candidate, a stable synthetic 120 Hz input first
  requests a midpoint at 216.7–225.0 ms (60 fps) or 375.0–400.0 ms (30 fps),
  covering every starting phase. This is not an end-to-end display benchmark.
  A separate three-point luma precheck did not consistently improve comparison
  p95 across static, panning, central and corner changes in NV12/YUY2/UYVY.
  No precheck, new pixel threshold or steady-state pacing change was shipped.
- Earlier GC573 / RTX 3080 diagnostic runs used known patterns over live
  FHD120 capture callbacks. Low latency and exclusive fullscreen were tested
  on a 144 Hz display. Rechecking the final low-latency stall trace confirmed
  an original Present for all 16 deliberately expired 30/60 fps midpoints.
  This is not an optical latency measurement or a physical 120 Hz VSync test.
  See [cadence test conditions](TAB_CONTENT_RATE.md).
- Repeated the patterned FHD120 NV12 stall test on the startup-change build.
  Low latency returned the same capture's original on all 16 injected stalls;
  confirmed DXGI exclusive fullscreen did so on all 15. Both resumed generation.
  An initial hidden-window run with actual=0 did not count as exclusive.
  The successful exclusive run reported 73 replaced captures and 16 late jobs
  (15 deliberately stalled); this test does not establish dropout-free playback.
- Verified staging, independently extracted ZIP and CMake-install payloads.
  The installer's 112 payload files match the ZIP by destination path and
  SHA-256. Setup reports 2.5.0.0. A fresh Windows install/in-place upgrade
  and Radeon hardware were not tested for this candidate.
- Two documentation-only repacks changed the release notes and both releasing
  guides, then the three READMEs. Verified the 112-file ZIP and installer
  manifests at both steps; the tested executable did not change.
- Asset SHA-256: ZIP `53ef13f94bf5a15191ccfd040f06d103d3e76acd38c350882db25d0fc49d0dec`;
  Setup `fe6ac5b66b1f53fc9791769cca865f6064b833a33f28c137550cbf8c2705cd7f`.

## v2.4.3 preparation

- Branch `release/v2.4.3`, fresh Release x64 build `build-v2430-release`.
  Recording, VFG and bundled RIFE are enabled; VFG pacing diagnostics are off.
- Checked legacy/default FPS display, both persisted values, preservation of
  unrelated keys and the Tab-to-FPS transition. Late and busy remain separate
  diagnostics; neither interrupts playback with a notice.
- Matching full-range RGB24 VFG inputs use a same-size shared RGBA8 copy.
  Limited-range, other formats, size mismatches and multisampled inputs
  do not qualify. No diagnostic upload, direct repack or timing change ships.
  On this machine, `Rgb24RepackerTests --compare-native-copy` compared every
  output byte of a synthetic 3840×2160 frame against the original video processor.
- Earlier diagnostic A/B, GC573 and RTX 3080, RGB24 60 fps, VFG Medium:
  30-second runs, excluding the first five seconds. At QHD neither path
  missed an eligible deadline (0/2,984 each); ready-only p95 changed
  from 5.84–5.88 to 5.39–5.47 ms. At 4K the late-pair rate changed from
  13.81–17.49% to 0.47–0.67%. These are readiness measurements, not
  end-to-end latency, and are not a claim about other hardware.
- A separate smoke run of the EXE from the release ZIP negotiated QHD60
  RGB24 on the GC573. VFG Medium with the separate runtime generated 537
  frames; one pair was late, none busy. Live settings were unchanged.
  This was a playback check, not another performance benchmark.
- The full Release CTest run passed 203/204. SettingsStoreTests reported
  Win32 access denied saving the independent capture/display fixture;
  it passed twice afterward in fresh temporary directories (standalone,
  then serial CTest). The final serial run also passed the hardware and
  WARP RGB24 repacker tests and the release interpolation policy test.
  No product change was made for the transient failure; its cause was not
  established.
- Verified the staged portable files, independently extracted ZIP and CMake
  install tree; all 111 ZIP files match the installer's manifest by installed
  path and SHA-256. Setup reports version 2.4.3.0. A fresh install and an
  in-place upgrade on a separate Windows installation were not exercised.

## v2.4.2 preparation

- Release branch: `release/v2.4.2`; build directory: `build-v2420-release`.
  The release does not compile the VFG pacing experiment. Configure
  `LLCV_VFG_PACING_DIAGNOSTIC=ON` in a separate build directory to run
  `--smoke-test-vfg-pacing legacy|capture --smoke-test-vfg-pacing-trace <csv>`.
  For the input-copy comparison, use `--smoke-test-vfg-input fixed|reuse`
  with legacy pacing and the ordinary isolated VFG smoke-video arguments.
- F toggles only the playback FPS badge; Tab still opens full diagnostics.
  The settings migration keeps an existing F binding. Frame interpolation
  notices still report initial enablement and problems, but not automatic recovery.
- VFG Low reuses one input buffer on consecutive frames. The synthetic GPU
  audit matched generated pixels at FHD, QHD and UHD, including a reseed.
  QHD60 VFG Medium on GC573 + RTX 3080 had 11 late decisions in 9,897
  fixed-copy pairs and 14 in 9,898 reuse pairs across three runs per mode.
  Bursts varied by run, so Medium stays fixed-copy. The actual monitor
  scan-out time was not measured. The separate pacing trial did not change
  the default timing policy.
- The fresh Release x64 build registered all 204 tests, including the
  independent recording file checks and crash recovery cases. The initial
  run passed 202; two settings fixtures found insufficient bottom margin
  after adding the FPS shortcut. After correcting the layout, all 38 tests
  linked against the settings view passed on the final build. The two runs
  cover all 204 tests.
- The independently extracted ZIP passed the release and documentation
  checks. The Setup EXE reports version 2.4.2.0; all 110 payload paths and
  SHA-256 hashes match the ZIP. Both packaging paths reject a VFG timing
  diagnostic build.
- The FPS badge passed automated drawing and shortcut checks. The final
  viewer was not run on the GC573 because another capture app was active;
  clean installation and upgrades were not executed.

## v2.4.1 preparation

- Release branch: `release/v2.4.1`. Use a fresh Release x64 build,
  the full CTest suite, and independently verify the portable ZIP and
  installer manifest before publication.
- The fresh `build-v2410-release` build registered 204 tests, including the
  independent recording media and crash-recovery tests. The portable ZIP
  passed the release check after independent extraction (28 required files).
  The installer reported file version 2.4.1.0, and all 109 packaged files
  matched by installed path and SHA-256 between the ZIP and installer manifest.
- The full Release x64 CTest run passed 204/204, including the recording
  crash-recovery tests and both document/package checks. The installer
  was not run against an installed or clean Windows system.
- The EXE extracted from the release ZIP loaded the bundled Fast model
  with color-edge HUD protection on GC573 + RTX 3080 (FHD60 NV12). In the
  10-second smoke, 514 of 525 pairs were ready in time; 11 used original
  playback. The local settings file was unchanged. This smoke covers
  packaging and normal playback, not a performance comparison.
- Keep test scope distinct: an injected Vulkan device loss verifies the
  startup recovery path, while a GC573 run on RTX 3080 verifies normal
  playback. Neither is a real driver reset or Radeon hardware validation.
- No change to supported inputs, presentation modes, RIFE model hashes,
  or the VFG component download. The capture-based pacing comparison
  remains a diagnostic option and is not enabled in release playback.

## v2.4.0 preparation

- The Release x64 application and test targets build together. The bundled
  settings fixture checks RIFE and VFG as the only methods, FPS staying
  independent of the ordinary capture setting, and access to the FPS picker
  in desktop, compact and narrow layouts.
- Built the portable ZIP and Inno Setup executable. The independently
  extracted ZIP passed the package check (28 required files). The installer
  manifest matches the ZIP for the executable, recording DLLs, the four
  pinned RIFE model hashes and the associated notices.
- The isolated GC573 smoke test on the preceding integration build selected
  Fast in Automatic mode with no VFG components. The 541 attempted jobs
  met the deadline, one frame was skipped while busy, and the real settings
  hash did not change.
- The release build registers 204 tests with the recording media tools.
  The full run passed 201. The compact-layout failure was fixed, and the
  remaining two compiler checks were rerun with the Visual Studio SDK
  environment initialized. The three affected tests passed on the final
  candidate. The real settings file was unchanged by the full run.
- Final candidate device playback was skipped because another capture
  application was active. Fresh-install and upgrade execution on a separate
  Windows system were not performed.

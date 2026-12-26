# LLCV v2.6.0 release candidate

Baseline: v2.5.7 (94e8e4e). Branch: release/v2.6.0. See the [release notes](../docs/release-notes-v2.6.0.md).

## Scope

- New x64 Release build in `build-v2600-release-final` with recording, release interpolation, VFG SM 8.6 compatibility and bundled RIFE Vulkan Fast. No private diagnostics or experimental renderer flags.
- HDR10 uses the negotiated capture rate, not SDR content detection. A saved detection preference must not force a 120 Hz probe on P010 or be lost when switching back to SDR. RIFE uses FHD in low-latency mode. Only the midpoint passes through the 8-bit PQ RGB representation; a 10-bit test ramp does not establish 10-bit precision during motion.

## Validation

- CTest: 209/209 passed, no skips, 23 GPU cases, 1,319.71 seconds (`build-v2600-release-final/release-results.xml`). The two tests using the HDR test executable (`ReleaseInterpolationPolicyTests` and `PlaybackGpuHardwareTests`) also passed after rebuilding that test tool. No changes to the shipped executable during the run. `git diff --check` passed.
- Tested the generated frames on an RTX 3080 using synthetic P010 inputs in `ReleaseInterpolationPolicyTests --hdr-gpu`. Checked six midpoints per case, including a moving edge between the two endpoint positions and readback through the video processor. All ten cases passed. The eight flat color patches had zero error in the sampled P010 codes. The first displayed static ramp retained 877 distinct red levels in each case.
- RIFE Fast: FHD, both top-left and left chroma locations at both 30 and 60 fps. Each 60 fps run logged a successful boost request and release; neither 30 fps run requested boost.
- VFG Low: FHD and UHD top-left at 30 fps and left at 60 fps; QHD left at 30 fps and top-left at 60 fps. Used a separate test profile with the five hash-verified runtime DLLs. Fixed relative profile path handling in the test tool and repeated the checks. The app uses an absolute profile directory. These short functional tests allowed late jobs and ran alongside other tests. They are not measurements of sustained deadline performance or display latency.
- The release binary passed 11 Vulkan lifecycle/error checks (including device loss, missing signals, post-submit failure, expiry and retirement). History-only and input-flip comparisons each matched the reference over 6,220,800 output pixels and 57,024,000 HUD mask samples, with no residual weights after the scene cut.
- Not verified here: physical HDR monitor output, Radeon or RTX 40/50 hardware, VFG Medium image quality, a clean Windows install or in-place upgrade. No additional live-board benchmark in this release check.

## Distribution

- App 2.6.0; Setup 2.6.0.0. All 120 relative paths and SHA-256 digests matched between the Inno manifest, portable directory, extracted ZIP and CMake staging directory. Package checks covered 28 required files, 93 documents and 532 local links. RIFE is bundled; NVIDIA VFG runtime files are not.
- `LowLatencyCaptureViewer_v2.6.0_Setup.exe` (28,934,478 bytes): `408cf711c8e4dff97d021a618ec9ea0b6822a1942e907eda5327e3f9c4e08594`
- `LowLatencyCaptureViewer_v2.6.0_x64.zip` (29,654,601 bytes): `94d48033417618ab7b391ba40ce01ac30c1a34be7ad9b39d6b44c32505a26faa`

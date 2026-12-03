# LLCV v2.5.1 release audit

- Comparison point: published tag `v2.5.0`.
- Candidate branch: `release/v2.5.1`; build: `build-v2510-release`.
- User-visible changes: [v2.5.1 release notes](../docs/release-notes-v2.5.1.md).
- Candidate hardware evidence: [60/120 Hz cadence and 4K scaler audit](TAB_CONTENT_RATE.md#4k-scaler-interaction).

The pre-version-bump candidate was exercised on RTX 3080 with GC573. With
CMAA2 → NIS active at 3840×2160, it submitted both interpolation rates from
FHD NV12 at 60 fps and QHD RGB24 at 120 fps. A forced 120 fps pin rejection
recovered at FHD NV12 60 fps. The VSync deadline test skipped all eight
forced expired originals and resumed interpolation on subsequent captures.
In repeated 30-second performance samples, the initial QHD deadline-miss
increase did not repeat. These are GPU-stage timings and Present traces,
not optical latency or a hardware claim for other RTX generations.

## Build and packages

- Fresh x64 Release build completed. Recording, VFG (including the RTX 30
  compatibility path), and bundled RIFE Vulkan are on; diagnostic options are off.
- The ZIP passed the staged and separately extracted package checks. The Setup
  executable reports file version `2.5.1.0`. Its manifest and the extracted ZIP
  contain the same 113 payload hashes. A separate CMake install staging tree
  also passed the package checker. The release ZIP does not include the
  separate NVIDIA VFG runtime.
- From the extracted ZIP, GC573 negotiated 2560×1440 RGB24 at 60 fps and
  played originals without VFG components present. After adding the verified
  runtime to a separate private test copy, the same build recorded 534 VFG
  submissions and one late result. This was a functional check, not another
  performance measurement or an installation test.
- SHA-256 (ZIP): `c9d2dd34b2616ee3610e943e438b3af2a129b12d96a55ef16bf2c7276de30c73`.
- SHA-256 (Setup): `3f16d2c7f6e68770d49342bd92b053e6a5c1908efa26950abe025905e52a1c8b`.
- The full CTest run finished in 1,254.60 seconds: 206 of 207 tests passed.
  `RecordingStorageCrash_av1` failed the completed-prefix packet threshold
  once. The unchanged test and recording sources were checked against v2.5.0;
  the test executable's code section and all three FFmpeg DLL hashes matched.
  Standalone runs passed 3/3 on v2.5.1 and 2/2 on v2.5.0, each recovering 330
  video and 516 audio packets. The original CTest entry also passed on an
  isolated rerun (13.01 seconds). No threshold, fixture or product code
  was changed in response to this failure.
- Clean installation and upgrade in a separate Windows environment have
  not been verified.

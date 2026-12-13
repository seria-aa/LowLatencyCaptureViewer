# LLCV v2.5.5 release candidate

Baseline: v2.5.4 (e1bddb1). Candidate branch: release/v2.5.5. See the [release notes](../docs/release-notes-v2.5.5.md).

## Validation

- Clean x64 Release build in `build-v2550-release-final`. Recording, release interpolation, VFG SM 8.6 compatibility and bundled RIFE Vulkan Fast enabled. No diagnostic pacing, audio recovery, upscaling or VSR experiment flags.
- Full Release CTest: 208/208 passed in one run (1195.85 seconds, including 23 GPU tests). JUnit reports 208 distinct cases, 0 failed, 0 skipped. Command: `ctest --test-dir build-v2550-release-final -C Release -j 4 --output-on-failure --output-junit release-results.xml`.
- Coverage included viewer lifecycle and focus policies, FPS recognition, interpolation settings and fallback, SDR/HDR and VSR, screenshots, audio, recording and external media verification, segmented recording and crash recovery, and optional build boundaries. The resize regression checks reused versus freshly initialized output within one 8-bit code value per color channel.
- Checked that the F11 window-order preference excludes windowed, inactive, minimized, blocked, interpolating, VSync, exclusive and compatibility presentations. A pre-existing topmost flag is not claimed by the viewer.
- Checked exact frame comparisons after skipped submissions, capture sample recycling, single-pixel changes outside the probes, padding, unused BGRX bytes and isolated chroma noise. Probes can only reject a repeat; a probe miss still takes the full comparison path.
- The automatic VFG timer targets the existing original-frame slot. Its final polling interval is capped at 350 microseconds. No midpoint budget or final cutoff was extended.

## Earlier diagnostic measurements (not the packaged executable)

GC573, QHD RGB24 60 fps, RTX 3080, 4K 144 Hz output. Each run lasted 30 seconds. Results are local observations, not controller-to-panel latency or guarantees on other PCs.

- Low-latency F11 without interpolation: capture-to-display median 10.26 ms (composed flip) versus 5.87 ms (independent flip). Windows determines the display path.
- VFG Medium startup with a repeating test pattern: maximum display gap in the first two seconds 118.1 ms in both baseline runs versus 28.1 ms with background preparation. First generated frame still took about 1.2 s.
- Actual gameplay with VFG Medium and CMAA2 → NIS, A/B then B/A, comparing the last two optimizations only. Excluding each run's initial attempt, 1/3494 versus 0/3494 late. Candidate p95 result time increased by 0.600 and 0.121 ms. No consistent reduction in missed deadlines established.

## Distribution

- CMake staging, portable staging and independently extracted ZIP payloads passed the package and documentation checks (90 documents, 520 local links). All 117 extracted paths and SHA-256 hashes match the Inno Setup manifest. Both executables have numeric file version 2.5.5.0. No NVIDIA runtime or Dolby preview binaries included.
- Setup SHA-256: 8467EB23B6B1E9E9A5E160C93295B1301DB3A19D0F46C6F20FF8E62838848439
- ZIP SHA-256: C3272BF0F8DBA0C0BF1C17B32619959A791FC04A02355FE0CF95A3C94CF84599

Clean installation and upgrade on a separate Windows system, Radeon hardware, and RTX 40/50 hardware were not tested for this candidate.

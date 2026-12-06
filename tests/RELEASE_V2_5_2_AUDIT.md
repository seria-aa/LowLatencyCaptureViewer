# LLCV v2.5.2 release audit

- Comparison point: published tag `v2.5.1`.
- Candidate branch: `release/v2.5.2`; build: `build-v2520-release-final`.
- User-visible changes: [v2.5.2 release notes](../docs/release-notes-v2.5.2.md).

## Hardware checks

- The VSync check used RTX 3080, GC573, 60 fps capture and a 120 Hz display. It checked frame admission and submission, not physical display latency.
- GC573, FHD NV12 SDR, on December 6: while recording at 60 Hz, the source switched to a 120 Hz game. The capture graph stayed at 60 Hz until the file finished saving, then reopened at 120 Hz, confirmed 120 fps content, and stayed there until the viewer closed. The MP4 contained a final movie index and reported 37.087 seconds. This was run with an isolated diagnostic build of the same reconnect code.
- Synthetic regression tests also cover a deferred downgrade canceled by a cadence change without an HDMI interruption, and a driver repeating a rejected rate after fallback.

## Release candidate

- A clean x64 Release build completed with diagnostic options off. It uses the pinned recording runtime and bundles the RIFE Vulkan Fast models. It includes experimental RTX 30 compatibility, but not NVIDIA's separately downloaded VFG runtime.
- The portable staging folder and the independently extracted ZIP passed `Test-ReleasePackage.ps1`. Setup's numeric file version is `2.5.2.0`; all 114 hashes in its manifest match the ZIP payload.
- SHA-256 (ZIP): `55e2906f7661cc1fe293d7c55415cb459b141ccf02a4e7ce107122bdc26a97e6`.
- SHA-256 (Setup): `0f5eeec35326a1c8e039a3c7a3264766add282600a0a85ae18c1834b5c249f56`.
- The final build passed all 208 CTest cases with zero failures or skips (1,185.30 seconds), including independent media decoding, forced-stop recording recovery and the CMake install-package check. Validated Setup and ZIP files are in `outputs/v2.5.2`.

Clean installation and upgrade in a separate Windows environment remain deferred.

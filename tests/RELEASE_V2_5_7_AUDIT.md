# LLCV v2.5.7 release candidate

Baseline: v2.5.6 (85d7d9e). Branch: release/v2.5.7. See the [release notes](../docs/release-notes-v2.5.7.md).

## Scope

- New x64 Release build in `build-v2570-release-final`, with recording, release interpolation, VFG SM 8.6 compatibility and bundled RIFE Vulkan Fast. Used the previous release's dependency paths. Diagnostic and experimental switches remain off.
- Repeated frames count as live input. A short/empty sample cannot reset the arrival clock. A queued frame, a format rejection, an unknown device identity, and startup before the first valid frame cannot trigger the new reopen. At most one stall recovery is allowed per playback session. This is separate from normal adaptive capture rate changes.
- Rebuilding a 60 Hz graph previously lost the signal-gap evidence for adaptive mode. Confirmed the recovered observer asks to probe 120 Hz after settling while normal startup does not. NV12, YUY2 and RGB24 fixtures exercise the actual observer. Checked a second interruption during settling, 120 fps originals and a 30 fps cadence after a previously rejected rate.
- Reproduced an allowed reconnect after finalizing a recording and before the UI finished closing. The capture thread now checks the closing state independently of recorder activity. Active, paused and exclusive-live recording tests cover cancellation, save, the interval after save and final shutdown. The test uses isolated temporary recordings, not a live board.
- No physical reproduction on the reported console and capture card. A driver that continuously delivers the same image cannot be distinguished from a still scene by arrival timing. Driver hangs inside Stop, a clean installation and an in-place upgrade were not tested.

## Validation

- Release CTest: 208/209, no skips, 23 GPU cases, 1,198.30 s (`release-results.xml`). SettingsStoreTests failed only the temporary file's initial DACL protection assertion in the restricted environment. The identical executable passed separately with normal Windows permissions.
- Rebuilt during the suite after correcting the close race. Final focused recheck: 23/23 passed in 98.06 s (`release-recheck.xml`), covering previously run targets affected by the rebuild and expanded regression fixtures. All 209 distinct tests passed across runs, not in a single run on the final build.

## Distribution

- App 2.5.7, Setup 2.5.7.0. Compared 119 relative paths and SHA-256 digests in each of the extracted ZIP, portable folder and CMake installation against the Inno Setup manifest. No differences. Verified 92 documents and 526 local links.
- `LowLatencyCaptureViewer_v2.5.7_Setup.exe` (28,936,051 bytes): `f564aa782a643862719d193ea04964af7e1fa146ecab3859bca649f096b62866`
- `LowLatencyCaptureViewer_v2.5.7_x64.zip` (29,830,739 bytes): `c992037e1cac927be56f8757cd3d73125621b951cfa43b2e8fd8bfd5fe677573`

# LLCV v2.5.3 release audit

- Comparison point: published tag `v2.5.2` (3005740).
- Candidate: `release/v2.5.3`, clean x64 Release build in `build-v2530-release-final`.
- [Changes since v2.5.2](../docs/release-notes-v2.5.3.md)

## Verification

- The clean v2.5.3 build passed 24/24 targeted tests (222.21 seconds), including settings, frame rate, fullscreen, recording, screenshots, VSR, updating, interpolation and release packaging. The full 208-test suite was not repeated after the version bump.

- Before the version and documentation changes, the development build passed all 208 CTest cases, including 23 GPU tests. The FPS badge regression covers a 30 fps game, a 60 fps menu, and return to the game. Window placement tests cover F5 with outstanding fullscreen transitions. These are not end-to-end Switch tests.
- Two 30-second diagnostic runs on GC573 and RTX 3080 used 1080p NV12 SDR, low-latency output, RIFE Fast with chroma protection and automatic detection. Both switched from the 120 fps probe to 60 fps. Generated Present counts were 1,615/1,633 and 1,631/1,635 eligible pairs. These measure submission, not display latency.
- The release build enables recording, VFG with RTX 30 compatibility, and bundled RIFE Vulkan Fast. Diagnostic and preview switches are off. NVIDIA's VFG runtime is not bundled.

## Artifacts

- Portable staging and the independently extracted ZIP passed package validation. The Setup manifest and extracted ZIP have matching SHA-256 multisets (115 files). Setup and the viewer both have numeric file version `2.5.3.0`.
- ZIP SHA-256: `f6329d64657d8d437509a87669f66290ef7ec490dfddfe392f1805eb717497b4`.
- Setup SHA-256: `7d59557763f15c602d840784c724bdb633ba06d604eb40cfba67f68e2b686c5c`.

Clean installation and upgrade in a separate Windows environment remain deferred.

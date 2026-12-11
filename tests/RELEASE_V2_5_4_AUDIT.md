# LLCV v2.5.4 release candidate

Baseline: v2.5.3. Candidate branch: release/v2.5.4. See the [release notes](../docs/release-notes-v2.5.4.md).

- Clean x64 Release build: build-v2540-release-final. All 23 selected CTest cases passed (56.55 seconds; six GPU cases). The entire suite was not rerun.
- The completion deadline matrix checks all 32 combinations of native auto-60 eligibility, presentation mode, tearing availability, and exclusive state. Only eligible windowed low-latency tearing output gets the full 8.33 ms slot. Manual FPS, 30-to-60 and RIFE retain their timing. Neither original scheduling nor the final submission cutoff was extended.
- Earlier 30-second GC573 / RTX 3080 diagnostic run with QHD RGB24 and VFG Medium: 1,721 generated frames for 1,733 eligible pairs; no missing original submissions or originals crossing the next capture arrival. This measures application submission, not physical display time.
- The extracted portable package passed both release payload and document validation. All 116 file hashes match the Setup manifest. Both Setup and viewer carry numeric file version 2.5.4.0.
- Setup SHA-256: FF7EE68C0BBA19D903E95E79EC5E2CDB1BFA9604A3DCE6D1077C2B1F9A22C70E
- ZIP SHA-256: EFB1E62498EDD3593A9D1C7B5B4DBA9F5FB346D12FA51317B1B484C4A698DBFD

Clean install and upgrade on a separate Windows system were not tested.

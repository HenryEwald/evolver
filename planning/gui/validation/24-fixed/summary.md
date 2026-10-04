# Release checklist fixes (2026-10-04)

The verbose completion and output latency gates are closed on the selected
D-137 Windows/Qt/NVIDIA matrix. Final full-matrix and package audit results
are recorded in the release checklist and session 24.

Changes:

- `src/storage.c`: the normal Windows verbose memory report uses the CRT
  heap handle, native HeapWalk enumeration state and HeapLock/HeapUnlock.
  Printing and warnings occur after unlock. No numerical operations change.
- `gui/shell.cpp`: replace the console document directly when an incoming
  chunk evicts all its retained blocks. Smaller chunks still append. Keep
  raw stream retention, limits, and the final 2000 console blocks.
- `gui/verify_usability.cpp`: publish console insertion component timings;
  measure through final stdout drain; compare the displayed tail exactly
  against a bounded Qt document. The 100 ms target and stress fixture stay.
- `validation/regressions.ps1`: accept an explicit engine path so the native
  CMake build cannot be confused with an older root `bin` copy.

Three isolated exposed real-GPU runs on the final executable files:

| Gate | Run 1 | Run 2 | Run 3 |
| --- | --- | --- | --- |
| Output settings, independent engine and fresh CLI parity | 197/197 | 197/197 | 197/197 |
| Usability, exact console tail, DPI 1/1.5/2 | 68/68 | 68/68 | 68/68 |
| Heavy output maximum event-loop gap, target <100 ms | 71.91 ms | 73.25 ms | 65.09 ms |
| Maximum console insertion time | 51.51 ms | 46.61 ms | 50.46 ms |

Every run's full component, cancellation, state, FPS, memory and CLI/bridge
measurements and both gate checks are retained under `run1`, `run2`, `run3`.

Original failures and intermediate attempts:

- Phase-24 initial/isolated failures remain in `24-native`, and full raw
  artifacts remain under `build-21-gui/r24-regress` and `r24-final`.
- Unchanged verbose isolated run passes once (`24a-diagnose.txt`), then
  stalls again (`build-21-gui/r24a-repeat2`). The owner stack is retained
  here: msvcrt `_heapwalk` / Windows HeapWalk; idle bridge writer/receiver,
  and the second engine owner awaiting input. Stalled processes terminated.
- First rebuilt attempts `r24a-fixed1` and `r24a-current1` still used the
  stale root engine. They were terminated, not counted as fixed gates.
  The explicit native-path run `24a-native1.txt` passes 197/197.
- Unchanged console baseline misses at 116.42 ms (`24b-baseline.txt` and
  `baseline-measurements.txt`). First optimized run `24b-fixed1.txt` passes
  68/68 with a 62.91 ms gap, before the stronger tail assertion was added.
- `fixed-run1.txt` and `tail.txt` fail the new verifier's premature capture,
  rather than the latency target. Control completion and stdout are separate
  channels. Keeping capture through settle makes the exact-tail test pass.
  Raw expected/actual comparison files remain in `r24-tail`.
- Package staging initially stopped on windeployqt's DirectX warning when
  native stderr was redirected under PowerShell Stop. Running it normally
  succeeds. The package requires desktop OpenGL and does not deploy DirectX.

Commands from repository root:

```powershell
cmake --build build-native --parallel 2
cmake --build build-21-gui --parallel 2
# Root CLI and engine copies are updated and hashes compared to build-native/bin.
planning/gui/validation/regressions.ps1 -Engine build-native/bin/evolver-engine.exe -Routes output-settings,usability -Parallel 1 -Retry 0 -Out build-21-gui/r24-verified1 -Summary planning/gui/validation/24-native/verified1.txt
# Repeat in distinct verified2 and verified3 directories; no retry overwrites.
planning/gui/validation/regressions.ps1 -Engine build-native/bin/evolver-engine.exe -Retry 0 -Out build-21-gui/r24-complete -Summary planning/gui/validation/24-native/regressions-complete.txt
py -3 gui/protocol/test_real_engine.py build-native/bin/evolver-engine.exe
ctest --test-dir build-protocol --output-on-failure
cmake -P scripts/smoke.cmake
py -3 planning/gui/validation/24-numerical.py
py -3 planning/gui/validation/V01-check-contracts.py
packaging/windows/stage.ps1 -Out build-package-24-fixed
```

Numerical reports match fresh p1 CLI and bridge processes at all 17 printed
digits with zero tolerance for nine fixtures, including ambient coordinates,
body volumes/targets/pressures, counts and zero consistency errors. Native
builds, 47 protocol groups, CTest 2/2, V01 1277/1277 and CLI smoke pass.
Smoke energy is 6 to 4.90465376266204. Original installation acceptance D-140
and the selected platform/toolchain limits remain unchanged.

Closing audit: the full native matrix passes 94/94 routes with zero failures,
no retries or expected-failure whitelist (`24-native/regressions-complete.txt`).
Its output gap is 55.83 ms. Fresh coverage is operational 196/196 and visual
80/80. Matching installer passes Unicode 14/14, ASCII 17/17 including CLI,
and GUI 22/22 each; all 183 manifest hashes match. Package bytes 19,776,837;
SHA-256 `dafd46a90c0f77745f9570b91f94682f826e24ee03a660f72cab121dd67315bf`.
The installer is in `build-package-24-fixed`. Local links/anchors and whitespace
checks pass. No checklist blockers remain before the final build; distribution
has not been published. Raw package stdout/stderr and first-attempt artifacts
retain their original bytes; compact text evidence is trimmed for review.

Additional measured components (ms unless labelled otherwise):

| Measure | Run 1 | Run 2 | Run 3 |
| --- | --- | --- | --- |
| Stop GUI handling (ms) | 5.01 | 5.34 | 4.95 |
| Engine cancellation (ms) | 96.39 | 124.43 | 293.61 |
| Small-state maximum latency (ms) | 29.61 | 31.66 | 40.10 |
| Typical orbit (frames/s) | 89.89 | 71.87 | 219.82 |
| Large GUI working set (MB) | 309.40 | 309.18 | 305.32 |
| Large engine working set (MB) | 64.34 | 64.37 | 64.37 |
| CLI g 20 (ms) | 122.80 | 113.16 | 119.69 |
| Bridge g 20, autodisplay off (ms) | 161.35 | 144.79 | 158.72 |

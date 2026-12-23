<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 179 (2026-12-22) merged both tracks. Next is session 180.

## Where things stand
- Merge bcb405a5 includes Study 178 and export 20. Both agents use this
  relay. See [integration checks](../validation/se-fit-integration/checks.txt).
- Screens 01–06 remain partial. Screen 06 covers recalled failed and
  unresolved attempts with tamper detection. No B3 restart verdict.
- E1–E5 integrated. Screens 12–13 have agent review with differences.
- bin/ GUI, unit, engine and CLI checked s179. MCP host remains s115.
- Open FIX-180, FIX-182, FIX-183, FIX-184, FIX-185.

## Next
Start [shared priority 1](../SE-FIT-HANDOFF.md) in the existing checkout.
Exercise a failing middle cold point in gui/mcp/tools_sweep.cpp. The current
failure path persists the failure record and stops. Prove explicit Skip keeps
the evidence and proceeds to an independent point. Keep Stop as default.
The next dependency test needs actual warm state. The family predictor
only supplies fresh search bounds. See [session 178](PROGRESS-178.md).

## Needs the user
- Screens 12–13 visual differences and E5 scientific interpretation are
  listed in the [closed export handoff](../se-fit-export-loop/HANDOFF.md).
- Screen 05 layout review of trace-order table with paired status in Study
  versus angle-grouped rows in the reference (se-fit-2/screens.md).
- Final visual approval of screens 01-04, including the kept 330 px Design
  dock width (+64 px vs reference), Stop shown disabled before a search,
  and screen 04 gaps (a) Search combo and (b) read-only Private engines.
- FIX-184 direction: whether the default fluid_solve certificate should
  get a stricter stop (numerical change, needs a known-solution gate) or
  whether CG approach should be the default for tilted gravity.

## Facts the next session needs
- Sweeps run in parallel by default since catalog 1.68 (D-280). Leave
  `parallel` out. Older live checks pass `parallel=1` because they assert
  serial order; new checks should not. Pattern:
  ../validation/parallel-sweeps/check-parallel.py. An engine count saved in
  the window's Automation preferences overrides the new default.
- File edits: build-gui/fit54/ed.py sub(path, old, new) keeps CRLF; run
  `build-tools/Scripts/python.exe -I -` with a heredoc. Heredocs lose
  backslashes: use the Edit tool for strings with backslash escapes.
  limitsearchpanel.cpp
  is now LF in the working copy (index LF); shell.h is CRLF.
- Route: PowerShell regressions.ps1 -Routes limit-search -Parallel 1 -Retry 0
  with -Build build-gui -Out build-gui/fit180/cap, EVOLVER_VERIFY_NO_FOCUS=1,
  QT_SCALE_FACTOR=0.6666666667, EVOLVER_VERIFY_LIMIT_RETRY=1 (s178 took 337 s, 1146 checks).
  Unset the retry variable for default mode. EVOLVER_VERIFY_LIMIT_SETUP=1
  exercises setup in about 90 s. FIX-185 has been intermittent.
  Do not relink evolver-gui-unit during a route.
- The cancelled family run in the route leaves an attempt-log.txt in the
  shared private root; route log lookups must filter by run id.
- Fail-before: swap a variant of the panel file in, build, run, restore
  (build-gui/fit54/panel.after.cpp pattern), rebuild.
- Side-by-side crops: build-gui/fit54/side.ps1 <ref> <cap> <out> 1046 1110 330;
  downscale: half.ps1 <in> <out> <scale> (PowerShell System.Drawing, no PIL).
- Build: PATH=/c/Qt/6.8.3/mingw_64/bin:/c/Qt/Tools/mingw1310_64/bin:
  /c/Qt/Tools/CMake_64/bin, `cmake --build build-gui --target
  evolver-gui-unit evolver-gui -j 8` (shell.h change = long rebuild; run in
  background). One suite: build-gui/gui/bin/evolver-gui-unit.exe <suite>.
- exactDecimal writes 17-digit decimals; compare values, not text.
- Rich-text QLabels collapse spaces: use &nbsp;.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run, Run folder or
  Export CSV in a route.
- Do not rebuild evolver-mcp while an MCP smoke runs (bin exe locked).
- FamilyExecution's cancel handler reaches only the current window's live
  attempts; the route's Stop check cancels during the first window only.

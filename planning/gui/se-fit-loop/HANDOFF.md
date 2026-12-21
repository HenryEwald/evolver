<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 40 (2026-12-20) was the last worked session (soft wind-down: operator
stop). Next is session 41.

## Where things stand
- Screen 03 dock Facts groups landed and committed: endpoint, then Retained
  files (View input/dump, Worker log, Run folder, Verify and reload, status;
  always visible), then Solver evidence. No scroll area. Dock event text no
  longer repeats "Solver convergence is per probe...".
- Default limit-search route PASS 477/477 (fit40/default2); =finish retry
  PASS 55/55 (fit40/finish1). Plain retry route (=1, captures 02) not rerun
  after this change; gui-unit not rerun (no unit change).
- bin/: evolver-gui = s40 HEAD build (cmp ok); evolver-gui-unit s38;
  evolver-mcp s36; engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183.

## Next
1. Run the plain retry route (`EVOLVER_VERIFY_LIMIT_RETRY=1`, 200 s) to
   confirm 02 still passes with the dock change; then gui-unit (6 min).
2. Top (+23 px) and dock (+64 px) offsets with the shared Design layout.
3. Agent visual verdicts for screens 01-03 (both themes, canonical and
   compact) against GATES.md; record in se-fit-1a/screens.md.
4. Then step 2 (A3, A4, B3...) per SE-FIT-PLAN.md delivery table.

## Needs the user
- Final visual approval of screens 01-03 when the agent verdicts pass.

## Facts the next session needs
- Python with psutil: build-tools/Scripts/python.exe -I (py -3 -I lacks it).
  No PIL anywhere: crop PNGs with PowerShell System.Drawing.
- Captures are DPR 1.5 (03-dark 2160x1350). The GUI exe builds to
  build-gui/gui/bin/evolver-gui.exe.
- Edit C++ with the Edit tool or Python scripts written with Write; inline
  bash/python quoting of "\n" in C strings fails. Git Bash sed -i strips CRs;
  autocrlf=true normalizes, so mixed endings are harmless in the diff.
- QTableWidget::visibleRegion excludes its viewport and header; check
  viewport()->visibleRegion() instead.
- Canonical DPR 1 on this 150% desktop uses `QT_SCALE_FACTOR=0.6666666667`.
- `EVOLVER_VERIFY_LIMIT_RETRY=1` runs the retry case that captures 02 (200 s);
  `=finish` lets the replacement complete (390 s). The default route (8 min)
  is the one that exercises 03 details, keyboard focus at 1280/1000/1440.
- Runner: `planning/gui/validation/regressions.ps1 -Build build-gui -Out
  build-gui/fit<N>/routes -Parallel 1 -Retry 0 -Routes limit-search`. Fresh
  -Out per run. PATH needs `C:\Qt\Tools\mingw1310_64\bin` and
  `C:\Qt\6.8.3\mingw_64\bin`. Never build while a route runs (exe locked).
  gui-unit: `ctest --test-dir build-gui -R gui-unit` (about 6 minutes).
- New dock controls need gui/help/controls.json entries.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run or Run folder in a
  route (Explorer).

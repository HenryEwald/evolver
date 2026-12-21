<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 39 (2026-12-20) was the last worked session. Next is session 40.

## Where things stand
- Default limit-search route PASS 475/475 on the s38 HEAD (fit39/routes-default).
- Screen 02: new capture-time dock row-pitch check in verify_limitsearch.cpp
  capture() (retry 60/60, pitch 20 px both themes). The s38 50 px spread did
  not reproduce; treat item as closed unless it reappears.
- Screen 03 dock Facts port (endpoint / Solver evidence / Retained files) is
  NOT committed. Untracked patch: build-gui/fit39/03-facts-wip.patch (panel,
  verify port, README and user-guide text, plus a failed QScrollArea wrapper).
- bin/: evolver-gui = HEAD build (cmp ok, s39); evolver-gui-unit s38;
  evolver-mcp s36; engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183.
- tools/session-loop/campaigns/se-fit/config.json: the pre-existing,
  uncommitted driver edit (seven-day thresholds 1.0) was committed unchanged
  in s39, not reverted, so the driver keeps its current budgets.

## Next
1. Screen 03 dock Facts: `git apply build-gui/fit39/03-facts-wip.patch`, then
   drop the QScrollArea part (limitRunEvidence + focusChanged hook; it made
   Reload clip even at 1440). With the Facts groups alone, the default route
   failed only "focus limitInput" at 1280 and 1000 (dock too tall; the
   heading check fix for interior probes is already in the patch). Make room
   instead: e.g. shorten the dock's summary text (title/event paragraph
   duplicates the centre report) or put Retained files actions before the
   solver group, so View input..Reload fit at 1000x768. Rerun the default
   route (8 min) and the =finish retry route; commit only when both pass.
2. Top (+23 px) and dock (+64 px) offsets with the shared Design layout.
3. Then step 2 (A3, A4, B3...) per SE-FIT-PLAN.md delivery table.

## Needs the user
- Final visual approval of screens 01-03 when the agent verdicts pass.

## Facts the next session needs
- Python with psutil: build-tools/Scripts/python.exe -I (py -3 -I lacks it).
  No PIL anywhere: crop PNGs with PowerShell System.Drawing.
- gui/*.cpp files are CRLF. Write patch scripts with the Write tool (bash
  heredocs drop backslashes); open .html with encoding='utf-8'.
- QTableWidget::visibleRegion excludes its viewport and header; check
  viewport()->visibleRegion() instead.
- Canonical DPR 1 on this 150% desktop uses `QT_SCALE_FACTOR=0.6666666667`.
- `EVOLVER_VERIFY_LIMIT_RETRY=1` runs the retry case that captures 02 (200 s);
  `=finish` lets the replacement complete (380 s). The default route (8 min)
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

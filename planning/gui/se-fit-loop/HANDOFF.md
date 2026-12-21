<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 41 (2026-12-21) was the last worked session (soft wind-down at 34%
context). Next is session 42.

## Where things stand
- Screen 03 centre heading is now one title row ("Geometric crossing", plus
  "/ Historical design"; unresolved keeps its last-supported line) with Open
  folder (limitReportOpenFolder) and Export CSV (limitExportCsv; CSV built by
  limitSearchCsv(Shell&) from recorded result fields). Help, README and user
  guide updated. Commit e8413990.
- limit-search route logs `INFO <capture> landmarks ...` from widget geometry.
  At DPR 1: content top 165 (= reference), status top 868 (-4), dock x 1110
  (+64 = shared Design 330 px dock; explained and kept, see screens.md).
- Default route PASS 485/485 at DPR 1 (fit41/default100b); plain retry
  60/60 on s40 HEAD (fit41/retry1); gui-unit PASS on e8413990.
- bin/: evolver-gui and evolver-gui-unit = e8413990 builds (cmp ok);
  evolver-mcp s36; engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183.

## Next
1. Apply build-gui/fit41/dock-summary-wip.patch (`git apply`): hides the
   dock's duplicated outcome/event labels (limitDockSummary, limitDockEvent)
   while the centre report is open, plus two route checks. Show fail-before
   (build with the two setVisible lines removed, run default route), then
   build and run the default route at DPR 1; commit; copy exe to bin/.
2. Then consider restoring approved dock order (endpoint, Solver evidence,
   Retained files) now that the dock is shorter; must still pass the 03
   "details fit dock" checks at 1280/1000/1440 (s40 reason for the order).
3. Agent visual verdicts for screens 01-03 (both themes, canonical and
   compact) against GATES.md; record in se-fit-1a/screens.md using the
   GATES record template (landmarks now come from the INFO lines).
4. Then step 2 (A3, A4, B3...) per SE-FIT-PLAN.md delivery table.

## Needs the user
- Final visual approval of screens 01-03 when the agent verdicts pass,
  including the kept 330 px Design dock width (+64 px vs reference).

## Facts the next session needs
- Python with psutil: build-tools/Scripts/python.exe -I (py -3 -I lacks it).
  No PIL anywhere: crop PNGs with PowerShell System.Drawing (Bitmap.Clone).
- Canonical DPR 1 on this 150% desktop: `$env:QT_SCALE_FACTOR='0.6666666667'`
  before the runner (captures 1440x900). Without it captures are DPR 1.5.
- The GUI exe builds to build-gui/gui/bin/evolver-gui.exe.
- Backslash escapes (\n, \Q) in Python written through a Bash heredoc get
  interpreted; use the Edit tool for any text containing backslashes.
- QTableWidget::visibleRegion excludes its viewport and header; check
  viewport()->visibleRegion() instead.
- `EVOLVER_VERIFY_LIMIT_RETRY=1` runs the retry case that captures 02 (200 s);
  `=finish` lets the replacement complete (390 s). The default route (about
  9.5 min) exercises 03 details, header, CSV and keyboard at 1280/1000/1440.
- Runner: `planning/gui/validation/regressions.ps1 -Build build-gui -Out
  build-gui/fit<N>/routes -Parallel 1 -Retry 0 -Routes limit-search`. Fresh
  -Out per run. PATH needs `C:\Qt\Tools\mingw1310_64\bin` and
  `C:\Qt\6.8.3\mingw_64\bin`. Never build while a route runs (exe locked).
  gui-unit: `ctest --test-dir build-gui -R gui-unit` (about 7 minutes).
- New controls need gui/help/controls.json entries ("effects" uses the
  fixed vocabulary: none, file, design, mesh, history).

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run, Run folder or
  Export CSV in a route (Explorer / modal dialog).

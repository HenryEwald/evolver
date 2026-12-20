<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 36 (2026-12-20) was the last worked session. Next is session 37.

## Where things stand
- gui-unit PASS (s35 build). evolver-mcp built in build-mcp-gui, in bin/.
- B2 fixture R: check-fixture-r.py PASS in all six lanes, first run, no
  script change (checks.txt s36). Other B2 fault cases cite check-grid lanes.
- Screen 02 (gui/fluid/limitsearchpanel.cpp): live monitor has heading
  "Limit search" (limitLiveTitle), event subtitle (limitLiveSubtitle), live
  BondInterval graphic (limitLiveGraphic, loadLive), and Facts label/value
  rows (limitActivity_*, limitSelectedAttempt_*). limit-search retry route
  PASS 44/44 (build-gui/fit36/retry2). Screen 02 verdict now Partial.
- bin/: evolver-mcp, evolver-gui updated s36 (cmp ok); engine, CLI and
  evolver-gui-unit are the s35 builds.
- Open ledger items: FIX-180, FIX-182, FIX-183.

## Next
1. Dock Facts rows still render label ABOVE value despite
   QFormLayout::DontWrapRows in class Facts (limitsearchpanel.cpp). Find
   what overrides it (theme/polish code walking QFormLayouts, or the
   "compactNumericRows" handling in the dock); fix, rerun with
   EVOLVER_VERIFY_LIMIT_RETRY=1 and QT_SCALE_FACTOR=0.6666666667 the
   limit-search route, crop the dock to confirm side-by-side rows.
2. Rebuild evolver-gui-unit after any change that touches tests and run
   gui-unit; copy to bin/.
3. Screen 02 remaining: Open folder / Copy as JSON header actions, worker
   log as an event timeline (keep the verified transcript reachable),
   hide generic Study controls above the rows while a search runs. Then
   screen 03 dock rows with the same Facts helper (03 report dock).
4. Top (+23 px) and dock (+64 px) offsets with the shared Design layout.
5. Then step 2 (A3, A4, B3...).

## Needs the user
- Final visual approval of screens 01-03 when the agent verdicts pass.

## Facts the next session needs
- Python with psutil: build-tools/Scripts/python.exe -I (py -3 -I lacks it).
- Canonical DPR 1 on this 150% desktop uses `QT_SCALE_FACTOR=0.6666666667`.
- `EVOLVER_VERIFY_LIMIT_RETRY=1` runs the retry case that captures 02;
  `=finish` lets the replacement search complete.
- Runner: `planning/gui/validation/regressions.ps1 -Build build-gui -Out
  build-gui/fit<N>/routes -Parallel 1 -Retry 0 -Routes a,b`. Run from
  PowerShell so env vars apply. evolver-gui target alone builds in minutes.
- Git Bash sed strips CR in CRLF files; edit with Python (newline='').
- Audit and replay helpers: `planning/gui/validation/se-fit-1a/*.py`.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes.

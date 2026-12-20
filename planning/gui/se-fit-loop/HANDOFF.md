<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 35 (2026-12-20) was the last worked session. Next is session 36.

## Where things stand
- Merged tree rebuilt in this checkout: build-gui reconfigured (its old
  cache named a moved checkout), engine and CLI rebuilt in build-native.
  bin/ holds the session 35 evolver-engine, evolver, evolver-gui,
  evolver-gui-unit (cmp verified). Engine 781923E8... (unchanged src).
- Sweep and limit routes on the merged tree: fluid-sweep 50/50, ui-sweep
  2276/2276, critical-fill 42/42, limit-search 475/475, design-workspace
  128/128 (build-gui/fit35/routes). gui-unit NOT run yet on this build.
- B2: new `planning/gui/validation/se-fit-1a/check-fixture-r.py` (fixture
  R: five cold cases, fault at case 3 attempt 1, lanes exit silent active
  changed deny stop, reopen byte-identity). Written, never run; expect to
  debug it on first run.
- Screens: 01 Partial, 02 Fail, 03 Partial (screens.md, unchanged).
- Open ledger items: FIX-180, FIX-182, FIX-183 (FIX-181 is Verified).

## Next
1. Run gui-unit: `ctest --test-dir build-gui -R gui-unit --output-on-failure`
   with the Qt kit on PATH; log to build-gui/fit36/.
2. Build evolver-mcp in `build-mcp-gui` (EVOLVER_BUILD_MCP=ON, Qt kit on
   PATH), copy to bin/ with cmp. Run from `build-gui/fit35/r` (has fe/):
   `py -3 -I <repo>/planning/gui/validation/se-fit-1a/check-fixture-r.py
   <mcp exe> <repo>/bin/evolver-engine.exe
   <repo>/gui/fluid/templates/01-sessile-drop.fe`. Fix the script, never
   weaken assertions; a product defect goes to fix-ledger. Record in
   checks.txt. Existing single-point lanes (publishkill, duplicate, deny,
   retrystop) in check-grid.py cover the other B2 fault cases; cite them.
3. Screen 02 (gui/fluid/limitsearchpanel.cpp, live monitor ~line 405):
   heading "Limit search" with event subtitle (as report), make
   BondInterval (line 43) usable from interval JSON for the live view,
   and structured label/value dock rows replacing the activity/selection
   notes (approved/02-light.png: Search in progress / Selected probe).
   Then rerun limit-search and update screens.md.
4. Top (+23 px) and dock (+64 px) offsets with the shared Design layout.
5. Then step 2 (A3, A4, B3...).

## Needs the user
- Final visual approval of screens 01-03 when the agent verdicts pass.

## Facts the next session needs
- Canonical DPR 1 on this 150% desktop uses `QT_SCALE_FACTOR=0.6666666667`;
  `QT_ENABLE_HIGHDPI_SCALING=0` fails compact-size checks (test environment).
- `EVOLVER_VERIFY_LIMIT_RETRY=finish` lets the replacement search complete.
- Runner: `planning/gui/validation/regressions.ps1 -Build build-gui -Out
  build-gui/fit<N>/routes -Parallel 1 -Retry 0 -Routes a,b` (engine default
  bin/evolver-engine.exe). Full GUI rebuild takes about 30 min at -j8.
- Audit and replay helpers: `planning/gui/validation/se-fit-1a/*.py`.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes.

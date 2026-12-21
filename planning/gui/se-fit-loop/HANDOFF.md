<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 52 (2026-12-21) was the last worked session (handed off at the
soft context wind-down). Next is session 53.

## Where things stand
- A3 span wiring landed in limit_family_find (commit "SE-FIT session 52"):
  done rows carry span {run,min,max,value}; optional span_absolute,
  span_relative, span_floor (relative needs floor) give span_step
  {from_run, previous, change, flags, relative_change?, break?} per trace;
  no extents -> no span fields. Catalog 1.59.0. mcpLimitFamily 34/34,
  mcpLimitSearch 37/37, mcpDrift 1021/1021 (family schema now just under
  3072 bytes: any new family argument needs a byte cut elsewhere).
- Full gui-unit ctest was started at wind-down (log
  build-gui/fit52/ctest.log); its result was not read. Read the tail and
  record PASS/FAIL in se-fit-2/checks.txt and the ledger.
- Real-engine smoke started at wind-down: angles [0, 10], forward, CG
  design, span thresholds 0.005 / 0.02 / floor 0.1. Log
  build-gui/fit52/smoke.log, job.json in build-gui/fit52/smoke/. Expect
  about 10-20 min. Record row bounds, decision steps (10 deg should be
  predicted) and the span / span_step fields; this is the first real
  extent-to-span evidence and also covers queue item 1.
- bin/: evolver-gui, evolver-gui-unit, evolver-mcp = s52 builds (cmp ok).
  Engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183, FIX-184.

## Next
1. Read ctest.log and smoke.log results; record them (checks.txt, ledger).
   If the smoke shows no span on done rows, debug limitRowExtent against a
   real limit-search.json probe row (extent.min/max hold strings by axis).
2. Screen 04 (Set up a family), GATES.md row 04; reference
   build-gui/fit50/04-dark-small.png. Gate: 14 independent trace positions
   (0-90 by 15, both traces), two cold starts, refusal of an invalid floor
   and of an exhausted budget. Suggested atomic steps:
   a. Pure/testable preview first: a function (tools_limitsearch) that runs
      parseLimitFamily + L::startFamily on panel args and returns searches,
      cold starts and the refusal text (span floor, total_s over
      policy.budget.jobHours). gui-unit checks with fail-before.
   b. Panel: in gui/fluid/limitsearchpanel.cpp (form built in
      limitSearchPanel(), ~line 596) add a "Study family" group (Geometry,
      Orientation list, Trace combo, Predict check + note), "Flag changes
      in <axis> span" (Absolute, Relative %, Scale floor + note), Worker
      limits (Private engines, Total time), the preview callout and Copy as
      JSON / Run family. Dispatch a new typed LimitFamilyJob via
      Shell::dispatch (like LimitSearchJob at line ~450, shell.h:566)
      calling Mcp::findLimitFamily on the Search controller.
   c. verify route + controls.json entries, captures dark/light canonical
      and compact, agent comparison in se-fit-1a/screens.md style.
3. Then screens 05/06.

## Needs the user
- Final visual approval of screens 01-03, including the kept 330 px Design
  dock width (+64 px vs reference) and Stop shown disabled before a search.
- FIX-184 direction: whether the default fluid_solve certificate should
  get a stricter stop (numerical change, needs a known-solution gate) or
  whether CG approach should be the default for tilted gravity.

## Facts the next session needs
- Python: build-tools/Scripts/python.exe -I with a heredoc on stdin for
  file edits; it cannot read /tmp (use build-gui/fit<N>/). Check each
  file's line endings before replacing with 
 (test_mcplimitsearch.cpp
  and README.md are LF in the working tree; tools_limitsearch.cpp CRLF).
  MCP SDK scripts need `py -3` (no -I).
- exactDecimal writes 17-digit round-trip decimals (0.2 ->
  "0.20000000000000001"); compare values, not text, in checks.
- Fake family runner run IDs are now "run-<call>-<attempt>" (unique per search).
- CLI scripts: `n` and `prev` are not usable as variable names.
- Build: PATH=/c/Qt/6.8.3/mingw_64/bin:/c/Qt/Tools/mingw1310_64/bin:
  /c/Qt/Tools/CMake_64/bin, `cmake --build build-gui --target
  evolver-gui-unit evolver-gui -j 8`; one suite:
  build-gui/gui/bin/evolver-gui-unit.exe <suite>. evolver-mcp:
  `cmake --build build-mcp-gui --target evolver-mcp` (exe in
  build-mcp-gui/gui/bin/).
- Family smoke: `py -3 build-gui/fit52/family_smoke.py ROOT
  ROOT/build-gui/fit52/smoke ROOT/bin/evolver-mcp.exe
  ROOT/bin/evolver-engine.exe` (reads ../design.json).
- No PIL; downscale with PowerShell System.Drawing. Canonical DPR 1:
  QT_SCALE_FACTOR=0.6666666667. Route wrapper build-gui/fit47/route.sh.
- Rich-text QLabels collapse spaces: use &nbsp;.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run, Run folder or
  Export CSV in a route (Explorer / modal dialog).
- Do not rebuild evolver-mcp while the fit52 smoke may still run (bin exe
  locked); check tasklist for evolver-mcp.exe first.
- Do not rebuild evolver-gui-unit while ctest is running (exe locked).
- FamilyExecution's cancel handler reaches only the current window's live
  attempts; verify Stop on a real run before claiming B-style evidence.

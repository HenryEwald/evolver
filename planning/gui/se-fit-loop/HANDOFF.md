<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 50 (2026-12-21) was the last worked session (handed off at the
soft context wind-down). Next is session 51.

## Where things stand
- limit_family_find is registered (jobs, destructive; catalog 1.58.0;
  tools.csv "Study Limit family"; engine effect set; limit-search guide;
  doc/agent/index.md; gui/README.md note). Family schema reuses
  limitSearchSchema with terse descriptions to stay under the 3072-byte
  mcpDrift budget (little headroom: new arguments need short text).
- mcpLimitFamily 25/25 (adds registration, schema, budget refusals, null
  launcher -> two gap rows, family.csv + family-spec.json). Fail-before
  stub 18/19. mcpDrift 1021/1021, mcpLimitSearch 37/37.
- Full gui-unit PASS on the s50 tree (ctest 353 s, fit50/ctest.log).
- Real-engine family smoke (build-gui/fit50/family_smoke.py, run with
  `py -3`, not -I; SDK in user site): 0 deg done [0.375, 0.4375]; 10 deg
  predicted [0.3125, 0.5] -> convergence_missing -> cold fallback cold-1
  -> convergence_missing -> unresolved gap. Recorded in se-fit-2/checks.txt.
- bin/: evolver-gui, evolver-gui-unit and evolver-mcp = s50 builds (cmp ok).
  Engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183.

## Next
1. Find why the 10 deg tilted-gravity probes miss the schedule
   convergence criterion (transcripts under build-gui/fit50/smoke/project/
   runs/20261221-122420-1 and -122945-1): rerun one angle-10 limit search
   with require_convergence false or a longer schedule to separate physics
   from schedule; fix-ledger entry if it is a generator/schedule defect.
2. A3 span wiring in the family job (plan in LEDGER Decisions s50):
   optional span_absolute / span_relative / span_floor in
   limitFamilySchema (check mcpDrift bytes), LimitFamilyRequest gets
   L::SpanThresholds (validate(); floor required with span_relative);
   FamilyExecution onEnd reads the lower-run row (Execution::rows,
   run_id, extent.min/max on req.axis) into a run_id -> (min,max) map;
   limitFamilyResult builds SpanState per trace in schedule order and
   attaches spanSteps fields to rows. Fail-before stub + unit checks.
3. Screen 04 (Set up a family) in the Study dock per GATES.md row 04:
   "Study family" (Geometry, Orientation list, Trace, Predict + note),
   "Flag changes in <axis> span" (Absolute, Relative, Scale floor, note),
   "Worker limits" (Private engines, Total time), summary callout (N
   searches, each direction cold), Copy as JSON / Run family. Panel is
   gui/fluid/limitsearchpanel.cpp (form rows ~600-735). Reference
   downscaled copy: build-gui/fit50/04-dark-small.png. New controls need
   controls.json entries; route checks per GATES "How to compare".
4. Then 05/06.

## Needs the user
- Final visual approval of screens 01-03, including the kept 330 px Design
  dock width (+64 px vs reference) and Stop shown disabled before a search.

## Facts the next session needs
- Python: build-tools/Scripts/python.exe -I with a heredoc on stdin for
  file edits; build-gui/fit50/rep.py FILE < JSON [[old,new],...] does
  CRLF-safe exact replacements. MCP SDK scripts need `py -3` (no -I).
- Build: PATH=/c/Qt/6.8.3/mingw_64/bin:/c/Qt/Tools/mingw1310_64/bin:
  /c/Qt/Tools/CMake_64/bin, `cmake --build build-gui --target
  evolver-gui-unit -j 8`; one suite: build-gui/gui/bin/evolver-gui-unit.exe
  <suite>. evolver-mcp: `cmake --build build-mcp-gui --target evolver-mcp`.
- Fail-before for job code: copy the real .cpp to the build tree, put HEAD's
  version in place (git show HEAD:path), build, run the suite, restore.
- Portable harness (no Qt): g++ -std=c++17 -Igui -Igui/fluid
  gui/fluid/limitsearch.cpp gui/tests/portable/limitsearch_check.cpp.
- No PIL; downscale with PowerShell System.Drawing. Canonical DPR 1:
  QT_SCALE_FACTOR=0.6666666667. Route wrapper build-gui/fit47/route.sh.
- Rich-text QLabels collapse spaces: use &nbsp;.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run, Run folder or
  Export CSV in a route (Explorer / modal dialog).
- FamilyExecution's cancel handler reaches only the current window's live
  attempts; verify Stop on a real run before claiming B-style evidence.
- Do not rebuild evolver-gui-unit while ctest is running (exe locked).

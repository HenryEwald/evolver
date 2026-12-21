<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE
STATUS: CONTINUE

## Session
Session 48 (2026-12-21) was the last worked session (handed off at the
soft context wind-down). Next is session 49.

## Where things stand
- Step 2 Qt-free cores in gui/fluid/limitsearch.h/.cpp, checks in
  gui/tests/limitsearch_cases.h (gui-unit suite limitSearch + portable
  harness, 125/125): A3 spanSteps, A4 planWindow/afterSearch, A5
  schedule/familyCsv/familySegments, and (s48) the family run state machine:
  startFamily, readyJobs (one job per trace, schedule order), finishJob
  (optional searchRef prefixes attempt refs), failJob, stopFamily, familyRows.
  A cold fallback opens branch cold-<n> on its trace.
- s48 gui/fluid/limitadapter.h withOrientation(design, axis, degrees):
  rotates the numeric authored gravity direction (suite familyOrientation).
- gui-unit PASS on the s47-core build; s48 build ran suites familyOrientation
  8/8, limitSearch 131/131, signedBond 27/27 (full gui-unit not rerun on s48).
- bin/: evolver-gui and evolver-gui-unit = s48 build (cmp ok); evolver-mcp
  s36; engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183.

## Next
1. MCP `limit_family_find` job in gui/mcp/tools_limitsearch.{h,cpp}. Start
   from build-gui/fit48/family-mcp-header-wip.patch (declarations:
   LimitFamilyRequest, limitFamilySchema, parseLimitFamily,
   familyCaseRequest, LimitWindowRunner, driveLimitFamily,
   limitFamilyResult). Plan: family args = limit_search_find args (bracket =
   outer limits) + geometry, angles, rotation_axis (default y), traces
   (forward/reverse/both), predict, margin, min_pad, widen_factor,
   max_widenings, total_s. familyCaseRequest = parseLimitSearch on args with
   withOrientation design and bracket [job.lo, job.hi], spec.branch =
   job.branch, family fields added to frozen and the digest recomputed.
   driveLimitFamily queues readyJobs and runs them one at a time; checks
   job.cancelled() (stopFamily cancelled) and affordable() (stopFamily
   exhausted) before each search. Real runner: add an optional onStop hook
   and a baseSeconds to Execution so stop() hands the Search back instead of
   job.finish/fail; write family.csv + family.json under a "limit_family"
   run. Unit test in gui/tests/test_mcplimitsearch.cpp with a fake
   LimitWindowRunner first (case order, cold starts, fallback recorded, gaps,
   cancel), then registration/schema refusal like limit_search_find.
2. Rebuild evolver-gui, evolver-gui-unit (and evolver-mcp in build-mcp-gui),
   run full gui-unit, copy to bin/ (cmp).
3. Screen 04 (Set up a family) in the Study dock, then 05/06 per GATES.md.
   Read approved/04-*.png crops first (04 shows Geometry, Orientation (deg)
   list, Trace, Predict check box, Flag changes in Z span: absolute,
   relative, scale floor; Worker limits: private engines, total time; summary
   "14 searches..."; Copy as JSON / Run family). New controls need
   controls.json. A3 span flags still need wiring from A1 extremes.

## Needs the user
- Final visual approval of screens 01-03, including the kept 330 px Design
  dock width (+64 px vs reference) and Stop shown disabled before a search.

## Facts the next session needs
- Python with psutil: build-tools/Scripts/python.exe -I (pass a heredoc on
  stdin or a script file; never `-` without stdin). No PIL; composites:
  `build-gui/fit42/tools/pair.ps1 -A cap.png -B approved.png -Out out.png
  -Scale 0.5 [-X -Y -W -H crop]` (after `[IO.Directory]::SetCurrentDirectory`).
- Portable harness (seconds, no Qt): with /c/Qt/Tools/mingw1310_64/bin on
  PATH, `g++ -std=c++17 -Wall -Wextra -Wpedantic -Igui -Igui/fluid
  gui/fluid/limitsearch.cpp gui/tests/portable/limitsearch_check.cpp -o X`.
  Fail-before: python-stub a copy of limitsearch.cpp into the build tree
  (build-gui/fit48/stub.py). Guard every vector index in checks.
- One unit suite only: `build-gui/gui/bin/evolver-gui-unit.exe <suite>`
  (seconds) with the Qt kit on PATH; full gui-unit via ctest is ~6 min.
- These files are CRLF. Python edits: open(newline='') and write '\r\n';
  check with `file` (a stray \r\r\n shows as "CRLF, CR"). Prefer Edit.
- Canonical DPR 1: `QT_SCALE_FACTOR=0.6666666667` (captures 1440x900).
  Route wrapper: build-gui/fit47/route.sh <out> [retry-value]; edit its
  fit47 paths for a new session. Never build while a route runs.
- GUI exe: build-gui/gui/bin/evolver-gui.exe; unit exe beside it.
- Rich-text QLabels collapse spaces: use &nbsp;.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run, Run folder or
  Export CSV in a route (Explorer / modal dialog).

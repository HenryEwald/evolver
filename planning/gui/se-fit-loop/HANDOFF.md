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
Session 47 (2026-12-21) was the last worked session (handed off at the
soft context wind-down). Next is session 48.

## Where things stand
- Step 2 started with Qt-free cores in gui/fluid/limitsearch.h/.cpp, checks
  in gui/tests/limitsearch_cases.h (shared by gui-unit suite limitSearch and
  gui/tests/portable/limitsearch_check.cpp):
  - A3 (4e88ead6): SpanState/SpanThresholds/spanSteps, validate.
  - A4 (ef0f185e): QualifiedInterval/WindowPolicy/WindowPlan, planWindow,
    afterSearch (predict, widen toward event, cold fallback or unresolved).
  - A5 (d30adf57): FamilySpec/schedule (forward+reverse, cold start each),
    FamilyRow, familyCsv/parseFamilyCsv, familySegments.
  Portable harness 114/114. Evidence: planning/gui/validation/se-fit-2/checks.txt.
- gui-unit PASS on s46 HEAD (before the cores). NOT rebuilt/rerun with the
  cores yet.
- Retry (=1) and finish (=finish) limit-search routes were launched on the
  s46 gui build into build-gui/fit47/retry and fit47/finish (outputs
  fit47/retry.out, fit47/finish.out). If their results are not in
  se-fit-1a/checks.txt, read the last lines of those .out files and record
  them (s46 expectations: retry 60/60, finish 57/57).
- bin/: evolver-gui = s46 build; evolver-gui-unit = s46-source build
  (cmp ok, s47); evolver-mcp s36; engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183.

## Next
1. Record the fit47 retry/finish route results if missing. Rebuild
   evolver-gui and evolver-gui-unit (cores link into both via
   EVOLVER_MCP_SOURCES), run gui-unit, copy both exes to bin/ (cmp).
2. Family job (MCP): a `limit_family_find` job over the A5 schedule that runs
   one limit Search per case through the existing private-worker path
   (tools_limitsearch.cpp driveLimitSearch), A4 windows per trace, A3 span
   flags from the A1 extremes, CSV export; same validation for GUI and MCP.
   Check: unit test with a fake runner first (case order, cold starts,
   fallback recorded, gaps kept).
3. Screen 04 (Set up a family) in the Study dock, then 05/06 per GATES.md.
   Read approved/04-*.png crops first; new controls need controls.json.

## Needs the user
- Final visual approval of screens 01-03, including the kept 330 px Design
  dock width (+64 px vs reference) and Stop shown disabled before a search.

## Facts the next session needs
- Python with psutil: build-tools/Scripts/python.exe -I. No PIL; composites:
  `build-gui/fit42/tools/pair.ps1 -A cap.png -B approved.png -Out out.png
  -Scale 0.5 [-X -Y -W -H crop]` (after `[IO.Directory]::SetCurrentDirectory`).
- Portable harness (seconds, no Qt): with /c/Qt/Tools/mingw1310_64/bin on
  PATH, `g++ -std=c++17 -Wall -Wextra -Wpedantic -Igui -Igui/fluid
  gui/fluid/limitsearch.cpp gui/tests/portable/limitsearch_check.cpp -o X`.
  Fail-before: sed a stub copy of limitsearch.cpp into the build tree.
  Guard every vector index in checks (a stub must fail, not segfault).
- Git Bash `sed -i` strips CRLF from these CRLF files; re-add with
  `sed -i 's/$/\r/' file` and confirm with `file`. Prefer the Edit tool.
- Never run `python -` without stdin in Bash (hangs).
- Canonical DPR 1: `QT_SCALE_FACTOR=0.6666666667` (captures 1440x900).
  Route wrapper: build-gui/fit47/route.sh <out> [retry-value] (runs
  regressions.ps1 -Routes limit-search, writes fit47/<out>.out with "exit N").
  Edit its fit47 paths for a new session. Fresh -Out per run; never build
  while a route runs. Wait with `until grep -q "^exit" <out>; do sleep 20; done`.
- `EVOLVER_VERIFY_LIMIT_RETRY=1` retry case (~200 s); `=finish` (~390 s);
  default (~8 min) captures 01, early 02 and 03.
- GUI exe: build-gui/gui/bin/evolver-gui.exe; unit exe beside it. gui-unit:
  `ctest --test-dir build-gui -R gui-unit` (~6 min). Don't relink during a route.
- Rich-text QLabels collapse spaces: use &nbsp;. 03 dock table objectName
  "limitProbes"; centre tabs 0 Endpoints, 1 All probes, 2 Attempts, 3 Worker log.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run, Run folder or
  Export CSV in a route (Explorer / modal dialog).

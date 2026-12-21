<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 49 (2026-12-21) was the last worked session (handed off at the
soft context wind-down). Next is session 50.

## Where things stand
- Step 2 Qt-free cores in gui/fluid/limitsearch.h/.cpp (A3 spanSteps, A4
  planWindow/afterSearch, A5 schedule/CSV/segments and the FamilyRun state
  machine) with portable harness 125/125; withOrientation in limitadapter.h.
- s49 MCP family layer in gui/mcp/tools_limitsearch.{h,cpp}:
  limitFamilySchema, parseLimitFamily, familyCaseRequest, driveLimitFamily
  (JobManager first arg; LimitWindowDone(Search, ref, failure)),
  limitFamilyResult. Suite mcpLimitFamily 18/18 (fake runner), mcpLimitSearch
  37/37. Real runner: Execution::onEnd/baseSeconds hand the Search back;
  FamilyExecution (anonymous namespace) writes family-spec.json, family.json,
  family.csv under a "limit_family" run; findLimitFamily (budget refusal like
  limit_search_find) exists but is NOT registered and has never run an engine.
- bin/: evolver-gui-unit = s49 build (cmp ok); evolver-gui = s48 build (no
  GUI source change since); evolver-mcp s36; engine and CLI s35.
- Full gui-unit not rerun since s47 cores (only single suites).
- Open ledger items: FIX-180, FIX-182, FIX-183.

## Next
1. Register limit_family_find: ToolSpec in registerLimitSearchTools (jobs,
   destructive, two-sentence description, inputSchema limitFamilySchema(),
   outputSchema jobSchema()); row in gui/mcp/tools.csv (Study Limit family);
   add to the engine effect set in gui/mcp/toolregistry.cpp:23; extend the
   "limit-search" guide text in gui/mcp/hosttools.cpp:108 and
   doc/agent/index.md; bump catalogVersion (gui/mcp/version.cpp, 1.57.0 ->
   1.58.0). Run suite mcpDrift (listed JSON per tool must be <= 3072 bytes;
   shorten family schema descriptions if over). Add registration/schema/
   budget-refusal checks to mcpLimitFamily like limit_search_find's
   (test_mcplimitsearch.cpp, after "Registration, schema and budget
   refusal"), plus a null-launcher run: every window fails launch -> rows
   are gaps, family run settles, family.csv exists.
2. Rebuild evolver-gui, evolver-gui-unit and evolver-mcp (build-mcp-gui),
   run full gui-unit (ctest ~6 min), copy to bin/ (cmp).
3. A real-engine family smoke (two angles, forward) through evolver-mcp or a
   verify route; record in se-fit-2/checks.txt.
4. Screen 04 (Set up a family) in the Study dock, then 05/06 per GATES.md
   (read approved/04-*.png crops first). New controls need controls.json.
   A3 span flags still need wiring from A1 extremes.

## Needs the user
- Final visual approval of screens 01-03, including the kept 330 px Design
  dock width (+64 px vs reference) and Stop shown disabled before a search.

## Facts the next session needs
- Python: build-tools/Scripts/python.exe -I with a heredoc on stdin. Edit
  CRLF files by normalizing to LF in Python and writing back CRLF; Git-bash
  `sed -i` strips the CRs (check with `file`).
- Build: PATH=/c/Qt/6.8.3/mingw_64/bin:/c/Qt/Tools/mingw1310_64/bin:
  /c/Qt/Tools/CMake_64/bin, `cmake --build build-gui --target
  evolver-gui-unit -j 8`; one suite: build-gui/gui/bin/evolver-gui-unit.exe
  <suite> (seconds). Log to build-gui/fit<n>/.
- Fail-before for new job code: stub in the real .cpp (keep a copy in the
  build tree), build, run the suite, restore (s49 used this).
- Portable harness (no Qt): g++ -std=c++17 -Igui -Igui/fluid
  gui/fluid/limitsearch.cpp gui/tests/portable/limitsearch_check.cpp.
- No PIL; composites via build-gui/fit42/tools/pair.ps1. Canonical DPR 1:
  QT_SCALE_FACTOR=0.6666666667. Route wrapper build-gui/fit47/route.sh.
- Rich-text QLabels collapse spaces: use &nbsp;.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run, Run folder or
  Export CSV in a route (Explorer / modal dialog).
- FamilyExecution's cancel handler reaches only the current window's live
  attempts; verify Stop on a real run before claiming B-style evidence.

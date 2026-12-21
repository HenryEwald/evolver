<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 53 (2026-12-21) was the last worked session (handed off at the
soft context wind-down). Next is session 54.

## Where things stand
- Screen 04 step a: Mcp::previewLimitFamily(args, budget, usedSeconds) and
  Mcp::limitFamilyBudgetRefusal (shared with limit_family_find) in
  gui/mcp/tools_limitsearch.{h,cpp}. mcpLimitFamily 39/39 (stub 35/39).
- Screen 04 step b1: gui/fluid/limitsearchpanel.cpp has a "Search" combo
  (limit_scope: Single search / Study family) and a hidden family section
  (limitFamilySetup): geometry, family_angles, family_traces,
  family_predict, span_absolute/relative(%)/floor, Private engines
  (read-only budget), family_total_min, limitFamilyPreview callout.
  familyArgs() lambda builds limit_family_find args; Copy as JSON uses it.
  Run button reads "Run family" but is disabled in family mode (status says
  not wired yet). Route =1 70/70 (before 64/65), default 563/563.
  Help: 10 controls.json entries, user-guide #limit-family, gui/README.md
  (both say Run family is not wired yet; update them when it is).
- bin/: evolver-gui, evolver-gui-unit (s53 final), evolver-mcp (s53 step a).
  Engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183, FIX-184.

## Next
1. Screen 04 step b2: Run family. Add a typed LimitFamilyJob (like
   LimitSearchJob, shell.h:566; dispatch at limitsearchpanel.cpp ~450)
   calling Mcp::findLimitFamily on the Search controller with
   args["design"]=design.toJson(). The controller's refresh() expects a
   single-search result (search_id, qualified); a family result has rows
   instead, so keep a separate family id/result (or branch on job kind)
   and show the family state in the status note at least. Enable Run in
   family mode when preview ready and no job busy; Stop cancels. Remove the
   "not wired yet" text from panel, user guide and README. Add route checks
   (no real long family run in the default route; a refused launch or a
   quick cancel is enough) with fail-before.
2. Step c: capture 04 dark/light canonical + compact (capture() in
   verify_limitsearch.cpp ~443 with family mode on), agent comparison vs
   build-gui/fit50/04-dark-small.png in se-fit-1a/screens.md style.
   Reference differences to judge: reference has no Search combo (it has
   Sweep mode + "Signed Bo - Max Z"), shows Private engines as an edit.
3. Optional: why the 10 deg predicted window fell back
   (build-gui/fit52/smoke/job.json).
4. Then screens 05/06.

## Needs the user
- Final visual approval of screens 01-03, including the kept 330 px Design
  dock width (+64 px vs reference) and Stop shown disabled before a search.
- FIX-184 direction: whether the default fluid_solve certificate should
  get a stricter stop (numerical change, needs a known-solution gate) or
  whether CG approach should be the default for tilted gravity.

## Facts the next session needs
- Python: build-tools/Scripts/python.exe -I with a heredoc on stdin for
  file edits; it cannot read /tmp (use build-gui/fit<N>/). Check line
  endings first (limitsearchpanel.cpp, tools_limitsearch.* CRLF;
  verify_limitsearch.cpp, test_mcplimitsearch.cpp, README.md LF).
  MCP SDK scripts need `py -3` (no -I).
- Route: `bash build-gui/fit53/route.sh <out> 1` = retry mode (about 200 s,
  70 checks incl. the 6 screen-04 checks); empty 2nd arg = default (477 s,
  563). Do not relink evolver-gui-unit during a route ("MIXED binaries"
  makes the route exit 1 even when all checks pass).
- Fail-before for route checks: build with `git show HEAD:<panel file>`
  swapped in, run, restore, rebuild.
- exactDecimal writes 17-digit decimals; compare values, not text.
- Build: PATH=/c/Qt/6.8.3/mingw_64/bin:/c/Qt/Tools/mingw1310_64/bin:
  /c/Qt/Tools/CMake_64/bin, `cmake --build build-gui --target
  evolver-gui-unit evolver-gui -j 8`; one suite:
  build-gui/gui/bin/evolver-gui-unit.exe <suite>. evolver-mcp:
  `cmake --build build-mcp-gui --target evolver-mcp`.
- No PIL; downscale with PowerShell System.Drawing. Canonical DPR 1:
  QT_SCALE_FACTOR=0.6666666667 (route.sh sets it).
- Rich-text QLabels collapse spaces: use &nbsp;.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run, Run folder or
  Export CSV in a route.
- Do not rebuild evolver-mcp while an MCP smoke runs (bin exe locked).
- FamilyExecution's cancel handler reaches only the current window's live
  attempts; verify Stop on a real run before claiming B-style evidence.

<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 51 (2026-12-21) was the last worked session (handed off at the
soft context wind-down). Next is session 52.

## Where things stand
- limit_family_find registered (catalog 1.58.0); mcpLimitFamily 25/25,
  full gui-unit PASS on s50 tree. Family schema is near the 3072-byte
  mcpDrift budget: new arguments need very short descriptions.
- 10 deg unresolved case explained (FIX-184, se-fit-2/checks.txt s51):
  the plain-gradient single-step energy stop certified a creeping tilted
  bubble; CG continuation lowers E by 5.9e-3 and moves the gas x moment
  0.034 -> 0.158. Bracket still held. Not physics.
- A 10 deg family rerun with study conjugate_gradient on was started in
  the background: build-gui/fit51/smoke.log and smoke/job.json (design
  build-gui/fit51/design.json, script fit51/family_smoke.py; run with
  `py -3 build-gui/fit51/family_smoke.py ROOT ROOT/build-gui/fit51/smoke
  ROOT/bin/evolver-mcp.exe ROOT/bin/evolver-engine.exe`). Result unread.
- A3 span wiring drafted but unbuilt/untested, shelved at
  build-gui/fit51/span-wiring-wip.patch (git apply). Decisions in LEDGER
  s51. It adds span_absolute/span_relative/span_floor (familyOnly, schema,
  parse with refusal "span_floor is required with span_relative", frozen
  "span"), limitRowExtent(rows, run_id, axis), Execution::endRows set in
  stop(), FamilyExecution::extents filled in onEnd, limitFamilyResult(run,
  req, extents) adding row "span" {run,min,max,value} and "span_step"
  {from_run, previous, change, flags, relative_change?, break?}.
- bin/: evolver-gui, evolver-gui-unit, evolver-mcp = s50 builds. Engine
  and CLI s35. Nothing rebuilt in s51.
- Open ledger items: FIX-180, FIX-182, FIX-183, FIX-184.

## Next
1. Read build-gui/fit51/smoke.log: if the CG 10 deg case is done, record
   it in se-fit-2/checks.txt (A5 real-engine evidence with CG approach).
   If it is still unresolved, compare its probe transcripts with fit51
   cg.log before anything else.
2. Apply span-wiring-wip.patch, add mcpLimitFamily checks (span parse,
   refusal, frozen span, limitRowExtent on a synthetic row, smooth family
   with an extents map: flags on a jump, break on a gap / new branch,
   no span fields without extents), check mcpDrift bytes, fail-before
   with HEAD's tools_limitsearch.cpp, build gui-unit and evolver-mcp,
   copy to bin/ (cmp), commit. Add the arguments to the limit-search
   guide and gui/README.md note.
3. Screen 04 (Set up a family) in the Study dock per GATES.md row 04
   (panel gui/fluid/limitsearchpanel.cpp, reference
   build-gui/fit50/04-dark-small.png; controls.json entries).
4. Then 05/06.

## Needs the user
- Final visual approval of screens 01-03, including the kept 330 px Design
  dock width (+64 px vs reference) and Stop shown disabled before a search.
- FIX-184 direction: whether the default fluid_solve certificate should
  get a stricter stop (numerical change, needs a known-solution gate) or
  whether CG approach should be the default for tilted gravity.

## Facts the next session needs
- Python: build-tools/Scripts/python.exe -I with a heredoc on stdin for
  file edits; build-gui/fit50/rep.py FILE < JSON [[old,new],...] does
  CRLF-safe exact replacements. MCP SDK scripts need `py -3` (no -I).
- CLI scripts: `n` and `prev` are not usable as variable names in the
  command language (syntax error); use longer names.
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
- Do not rebuild evolver-mcp while the fit51 background smoke may still be
  running (exe locked); check for a live evolver-mcp.exe first.
- Do not rebuild evolver-gui-unit while ctest is running (exe locked).

<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 55 (2026-12-21) was the last worked session. Next is session 56.

## Where things stand
- Screen 04 Run family wired (s54): LimitFamilyJob + Shell::dispatch
  (gui/fluid/limitsearchpanel.{h,cpp}, gui/shell.h) runs limit_family_find
  on the panel's Search controller; c->family / c->familyResult keep the
  family apart from single-search result; Stop cancels; status line shows
  "Family <state>: n of m cases qualified - reason". limitFamilyRecord(Shell&)
  for routes. Degree-sign byte fixed. README / user guide updated.
- s55: screen 04 gap (d) closed (preview callout on the accent bar);
  route =1 81/81 (fail-before 80/81). Commit 74c77861.
- Route limit-search =1 80/80 at s54 (10 screen-04 checks + 6 captures 04-dark/
  light at 1440, 1280, 1000); default 567/567 before the capture change.
- Screen 04 agent verdict Partial: planning/gui/validation/se-fit-2/screens.md
  (gaps a-e).
- bin/: evolver-gui (s55, 74c77861), evolver-gui-unit (s54),
  evolver-mcp (s53). Engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183, FIX-184.

## Next
1. Optional run of the default limit-search route on HEAD (capture change
   landed after the 567/567 run; =1 80/80 covers it).
2. Screen 04 gap (c) units in values (needs a fail-before check; route
   set() helpers write plain numbers into the QLineEdits, so keep parsing
   tolerant of a unit suffix if you add one).
3. Screen 05 (family results view; see GATES.md row 05 and SE-FIT-PLAN.md
   step 2) using limitFamilyRecord(...)["result"]["rows"]; then 06.
4. Optional: why the 10 deg predicted window fell back
   (build-gui/fit52/smoke/job.json).

## Needs the user
- Final visual approval of screens 01-04, including the kept 330 px Design
  dock width (+64 px vs reference), Stop shown disabled before a search,
  and screen 04 gaps (a) Search combo and (b) read-only Private engines.
- FIX-184 direction: whether the default fluid_solve certificate should
  get a stricter stop (numerical change, needs a known-solution gate) or
  whether CG approach should be the default for tilted gravity.

## Facts the next session needs
- File edits: build-gui/fit54/ed.py sub(path, old, new) keeps CRLF; run
  `build-tools/Scripts/python.exe -I -` with a heredoc. Heredocs lose
  backslashes: use the Edit tool for strings with backslash escapes.
  limitsearchpanel.cpp
  is now LF in the working copy (index LF); shell.h is CRLF.
- Route: `bash build-gui/fit55/route.sh <out> 1` = retry mode (about 205 s,
  80 checks); empty 2nd arg = default (479 s, 567 + 6 capture checks now).
  Do not relink evolver-gui-unit during a route.
- The cancelled family run in the route leaves an attempt-log.txt in the
  shared private root; route log lookups must filter by run id.
- Fail-before: swap a variant of the panel file in, build, run, restore
  (build-gui/fit54/panel.after.cpp pattern), rebuild.
- Side-by-side crops: build-gui/fit54/side.ps1 <ref> <cap> <out> 1046 1110 330;
  downscale: half.ps1 <in> <out> <scale> (PowerShell System.Drawing, no PIL).
- Build: PATH=/c/Qt/6.8.3/mingw_64/bin:/c/Qt/Tools/mingw1310_64/bin:
  /c/Qt/Tools/CMake_64/bin, `cmake --build build-gui --target
  evolver-gui-unit evolver-gui -j 8` (shell.h change = long rebuild; run in
  background). One suite: build-gui/gui/bin/evolver-gui-unit.exe <suite>.
- exactDecimal writes 17-digit decimals; compare values, not text.
- Rich-text QLabels collapse spaces: use &nbsp;.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run, Run folder or
  Export CSV in a route.
- Do not rebuild evolver-mcp while an MCP smoke runs (bin exe locked).
- FamilyExecution's cancel handler reaches only the current window's live
  attempts; the route's Stop check cancels during the first window only.

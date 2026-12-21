<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 56 (2026-12-21) was the last worked session. Next is session 57.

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
- bin/: evolver-gui (s56, cmp passed), evolver-gui-unit (s54),
  evolver-mcp (s53). Engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183, FIX-184.

- s56 implemented gap (c) with child labels and reserved margins. Numeric text
  and accessible names unchanged. Source checks 0/4 to 4/4. GUI built.
  Real-window approval request failed twice before launch.

## Next
1. Verify gap (c) with inherited limit-search assertion. Save current panel,
   use git show 8d8c5f14:gui/fluid/limitsearchpanel.cpp for the before panel
   only, rebuild and run retry mode, restore panel, rebuild, cmp and rerun.
   Review captures in both themes and update Partial verdict. Use fit57 outputs.
2. Optional default limit-search run.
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

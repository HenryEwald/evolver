<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 112 (2026-12-22) was the last worked session. Next is session 113.

## Where things stand
- s112 Screen 05 A5 fixed FIX-187. Lower rejected a matching attempt with the wrong run and Upper verified independently. Setup passed 563/563 at both scales. Screen partial.
- s111 Screen 05 A5 rejected a changed transcript prefix and reopened the intact upper log. Setup passed 561/561 at both scales. Screen partial.
- s110 Screen 05 A5 long endpoint tails and Page Down passed 559/559 at both scales. Screen partial.
- s109 Screen 05 A5 fixed endpoint tab order (FIX-186). Compact setup passed 551/551 at both scales. Screen partial.
- s108 Screen 05 Lower log and Upper log inspect the selected qualified case through private search probes and workerLog. Synthetic records in setup. Screen partial.
- s107 Screen 05 A5 audit found display-only endpoint IDs. Family selection does not drive single-search run actions. Failed rows need separate attempt lookup. Partial. No bin changes.
- s106 Screen 05 forward 30 deg combined visual subset passed across 12 captures. Study and action layout remain partial. See se-fit-2/screens.md. No bin changes.
- s105 Screen 05 history returned from reverse 60 via the cancelled family to forward 0 with matching bounds, JSON and CSV. Setup 546/546 each scale. Screen partial.
- s104 Screen 05 Right keys selected the failed forward and qualified reverse 60 degree rows with unchanged family and CSV. Setup 522/522 each scale. Screen partial.
- s103 Screen 05 reverse 30 degree selection and nine Left keys back to forward passed on one recorded family. Setup 456/456 at each scale. Screen partial.
- s102 Screen 05 combined forward 30 degree selection, flagged pair, forward gap, intact reverse and matching CSV passed both themes and scales. Setup 326/326 each. Screen partial.
- s101 Screen 05 history stayed readable with the shell engine pointer cleared at 1000 x 768 in both themes. Setup 320/320 at each scale. Screen partial.
- s100 Screen 05 long JSON paths passed at 1000 x 768 in both themes and scales. Setup 316/316 each. Screen partial.
- s99 Screen 05 signed Bo history [-13,-12] and [-1,1] passed both themes and scales. Setup 312/312 each. Screen partial.
- s98 Screen 05 empty family cleared selection, bounds, JSON and CSV and hid table and plot in both themes. Setup 300/300. Screen partial. History hides with comparison. Fixture reset uses hidden chooser index.
- s97 Family history visual slice passed both scales. Screen 05 partial.
- s96 qualified history fixtures passed both switches. Setup 285/288 (FIX-185).
- s95 added Family history in Compare traces. Cancelled A/B passed. Setup 283/286 (FIX-185).
- s94 audited Screen 05 against GATES.md. Partial. See session 94 in
  validation/se-fit-2/screens.md and checks.txt. No bin changes.
- s93 compact 90 degree direction switch passed both scales. Screen 05 partial. Close FIX-059.
- s65 added synthetic 14-row display fixture in verify_limitsearch.cpp.
  Six widget grabs under build-gui/fit65/cap/limit-search/05-fixture-*.
  Plot now follows table reset. No solver qualification or fallback test.
  Use explicit UTF-8 with Python read_text on Windows.
- s64 verified family.json reload after cancellation (22 rows, 11 per trace).
- s63 verified A5 CSV reconstruction in mcpLimitFamily (49/49).
- s62 added limitFamilyPlot in limitsearchpanel.cpp. Left/Right follow table order.
  Setup 55/58 (FIX-185). Cancellation checks selection only. Qualified plot visuals pending.
- s61 added Fluid::familyPlot(rows) in gui/fluid/limitfamilyplot.h.
  previousRow and row index the scheduled source array. Rebuild on reset.
  Missing bounds mark gaps. Only linked pairs can carry flags. Unit 46/46.
- s60 added limitFamilyEvidence, the full selected row as read-only JSON.
  Both traces and deselection verified. FIX-185 tracks three pre-existing
  setup-mode visible-reason failures (53/57 before, 54/57 after).
- s59 wired limitFamilyResults in Study family. Selection survives refresh
  (limit-search 83/83 after 82/83). >20 rows load from family.json by family_id,
  verified in s64. V14 has 22 existing authoring failures.
- Screen 04 Run family wired (s54): LimitFamilyJob + Shell::dispatch
  (gui/fluid/limitsearchpanel.{h,cpp}, gui/shell.h) runs limit_family_find
  on the panel's Search controller; c->family / c->familyResult keep the
  family apart from single-search result; Stop cancels; status line shows
  "Family <state>: n of m cases qualified - reason". limitFamilyRecord(Shell&)
  for routes. Degree-sign byte fixed. README / user guide updated.
- s55 closed (d) accent preview. s56 implemented (c) inline units. s57
  verified (c) with retry 81/82 before and 82/82 after, both themes at
  1440x900, 1280x800 and 1000x768. Screen 04 remains Partial for (a),
  (b) and (e). See planning/gui/validation/se-fit-2/screens.md.
- bin/ evolver-gui s112 (cmp passed), evolver-gui-unit s65 (cmp passed), evolver-mcp
  s53, engine and CLI s35. Open FIX-180, FIX-182, FIX-183, FIX-184, FIX-185.
- Session close writes local handoff then fails on existing FIX-059 status.

## Next
1. Screen 05 A5. Review compact endpoint log captures from
   build-gui/fit112/fixed/cap{1,0.6666666667}/limit-search/05-endpoint-*.png
   for clipping, readable status and separation of the two controls.
   Compare both themes with Screen 05 evidence area. Record subset verdict.
   Leave failed-row links to Screen 06.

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
- Route: PowerShell regressions.ps1 -Routes limit-search -Parallel 1 -Retry 0
  with -Build build-gui -Out build-gui/fit113/cap, EVOLVER_VERIFY_NO_FOCUS=1,
  QT_SCALE_FACTOR=0.6666666667, EVOLVER_VERIFY_LIMIT_RETRY=1 (about 216 s, 87 checks).
  Unset the retry variable for default mode. EVOLVER_VERIFY_LIMIT_SETUP=1
  exercises setup in about 90 s. FIX-185 has been intermittent.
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

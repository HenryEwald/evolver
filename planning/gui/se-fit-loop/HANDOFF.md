<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 93 (2026-12-21) was the last worked session. Next is session 94.

## Where things stand
- s93 compact 90 degree direction switch passed both scales. Screen 05 partial. Close FIX-059.
- s92 compact reverse fallback passed both scales. Screen 05 partial. Close FIX-059.
- s91 compact forward fallback plot keys and Study JSON passed both scales. Screen 05 partial. Close FIX-059.
- s90 Screen 05 compact fallback captures. Note lives in centre comparison.
  Study contains gap and JSON. Screen partial.
- s89 JSON Tab chain has external stops both ways. Setup 261/261 both scales. Screen 05 partial. Close FIX-059.
- s88 Ctrl+End/Home ignored, neither scrollbar moved. Down/Up pass.
  Screen 05 partial. Close FIX-059.
- s87 compact JSON Down and Up passed both scales. Screen 05 partial.
  Initial Ctrl+End/Home probe failed. See se-fit-2/checks.txt.
- s86 Screen 05 flagged pair and bounds checked together in setup.
  Pair is in the centre. Study scroll affects bounds only. Screen partial.
- s85 fixed Study capture positioning. Setup 205/205 both scales.
  All 16 compact crops show full bounds or gap and JSON start.
  Screen 05 partial. Close still fails on FIX-059.
- s84 reviewed 48 Study clients. Partial. See se-fit-2/screens.md. No bin changes. Close FIX-059.
- s83 selected bounds and run IDs above Study JSON. Setup 157/157 both scales. V14 and FIX-059 persist.
- s82 scheduled orientation ticks added. Screen 05 partial. See se-fit-2/checks.txt.
- s81 amber legend and gap labels passed agent review across 24 saved clients. Screen 05 partial. No bin changes. Close FIX-059.
- s80 default limit-search passed 650/650 in 502 s. No bin changes. Close FIX-059.
- s79 traced the s52 fallback to an indeterminate midpoint. See se-fit-2/checks.txt. No binary changes. Close FIX-059.
- s78 reverse squares, lines and legend use amber. Screen 05 partial.
  Setup contrast checks cover 1440 in both themes. V14 still has 22 errors.
- s77 labels gaps below the plot for either direction at the selected angle.
  Setup 126/126 both scales. Screen 05 partial. Close FIX-059.
- s76 fixed compact Reason visibility for both 60 degree selections. Failed
  families move Reason beside Trace and use font-sized rows. Setup 102/102
  both scales. Screen 05 partial. Close FIX-059.
- s75 verified compact keyboard selection and accessible Reason at both scales.
  Setup 98/98 each. Visual clipping remains. Close FIX-059.
- s74 reviewed all 24 gap clients. Native setup 94/94. Screen 05 partial.
  At 1000 wide the failed reason clips. See se-fit-2/screens.md.
  No binary changes. Close still fails on FIX-059.
- s73 added 05-gap-{forward,reverse} captures at 60 degrees alongside qualified
  captures. Setup 94/94 at 100%. Dark 1440 crop confirms break. Synthetic only.
- s72 reviewed 24 Screen 05 clients after CSV controls. Setup 81/81 both scales.
  CSV buttons fit. Partial, see se-fit-2/screens.md. No binary changes.
  Close wrote local handoff then failed on FIX-059. V14 last failed in s71.
- s71 family CSV preview and export. Setup 81/81, native save dialog untested. V14 and close still blocked.
- s67 moved comparison into the Design centre like the live monitor.
  Compare traces toggles the view. JSON stays in Study. Bounds and both run
  columns precede status. See se-fit-2/screens.md. Screen 05 still partial.
- s66 captured 05 in build-gui/fit66/{final,native}/limit-search/05-fixture-*.png.
  Setup passed 72/72 at both scales. FIX-185 did not reproduce. See screens.md.
  Pending panel refresh restores real rows. Keep fixture paint synchronous.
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
- bin/ evolver-gui s93 (cmp passed), evolver-gui-unit s65 (cmp passed), evolver-mcp
  s53, engine and CLI s35. Open FIX-180, FIX-182, FIX-183, FIX-184, FIX-185.
- Session close writes local handoff then fails on existing FIX-059 status.

## Next
1. Audit Screen 05 against GATES.md using se-fit-2/screens.md and checks.txt.
   Record which functional and visual requirements remain open and name
   the first missing check or visual correction. Avoid repeating covered cases.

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
  with -Build build-gui -Out build-gui/fit94/cap, EVOLVER_VERIFY_NO_FOCUS=1,
  QT_SCALE_FACTOR=0.6666666667, EVOLVER_VERIFY_LIMIT_RETRY=1 (about 216 s, 87 checks).
  Unset the retry variable for default mode. EVOLVER_VERIFY_LIMIT_SETUP=1
  exercises setup in about 26 s. FIX-185 has been intermittent.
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

<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 177 (2026-12-22) was the last worked session. Next is session 178.

## Where things stand
- s177 Screen 06 partial. Study lists failed attempts on failed or unresolved
  gaps. See inspectFailures in gui/verify_limitsearch.cpp and se-fit-2/checks.txt.
- s176 Screen 06 failure links audited. See se-fit-2/screens.md. No bin changes.
- s175 Screen 05 gap display passed 12/12 saved clients. No bin changes.
- s174 Screen 05 partial. Study shows opposite status at a gap. See se-fit-2/checks.txt.
- s173 Screen 05 paired status passed 12/12 saved clients. No bin changes.
- s172 Screen 05 partial. Study shows opposite row status. See se-fit-2/checks.txt.
- s171 Screen 05 partial. Gate matrix in se-fit-2/screens.md. No bin changes.
- s170 Screen 05 CSV metadata. See se-fit-2/checks.txt.
- s169 Screen 05 ordered CSV references. See se-fit-2/checks.txt.
- s168 Screen 05 CSV history refresh. See se-fit-2/checks.txt.
- s167 Screen 05 Study comparison recall. See se-fit-2/checks.txt.
- s166 Screen 05 fallback audit partial. See se-fit-2/screens.md. No bin changes.
- s165 Compact span flag review passed 4/4. See se-fit-2/screens.md. No bin changes.
- s164 Screen 05 partial. Study shows the selected flagged span change. See se-fit-2/checks.txt.
- s163 Compact opposite IDs and logs passed 4/4. See se-fit-2/screens.md. No bin changes.
- s162 Screen 05 partial. Study lists both opposite endpoint run IDs. See se-fit-2/checks.txt.
- s161 Compact verdict and both logs fit 8/8 saved captures. See se-fit-2/screens.md.
- s160 Study identifies the opposite direction and one-based row. Screen 05 partial.
- s159 Screen 05 adjacent rows audited. See se-fit-2/screens.md. No bin changes.
- s158 Screen 05 compact 17-digit intervals and both log buttons passed both selections and themes. See se-fit-2/screens.md.
- s157 Screen 05 marker review passed 12 saved clients. See se-fit-2/screens.md. No bin changes.
- s156 Screen 05 partial. Study marks the selected direction with >. See se-fit-2/checks.txt.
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
- bin/ evolver-gui s177, evolver-gui-unit s174 and evolver-mcp s115 (cmp passed), engine and CLI s35. Open FIX-180, FIX-182, FIX-183, FIX-184, FIX-185.
- Session close writes local handoff then fails on existing FIX-059 status.

## Next
1. Extend Screen 06 inspectFailures to a recalled unresolved row (the
   finishJob path). Mix a successful probe with failed attempts and
   corrupt one failed log after saving. Require only failed choices,
   verification failure without stale text, and the intact sibling log.
   Compact visual review and B3 branch checks remain separate.

## Needs the user
- Screen 05 layout review of trace-order table with paired status in Study
  versus angle-grouped rows in the reference (se-fit-2/screens.md).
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
  with -Build build-gui -Out build-gui/fit153/cap, EVOLVER_VERIFY_NO_FOCUS=1,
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

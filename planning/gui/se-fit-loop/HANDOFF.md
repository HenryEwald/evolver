<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 43 (2026-12-21) was the last worked session (handed off near the
100k context mark). Next is session 44.

## Where things stand
- Retry route 60/60 on HEAD 39732ec4 (screen 02 unchanged).
- Screen 03 centre report: Search history line (accepted probes, worker
  exits, successful retries, link "Inspect both attempts at probe pNN" that
  selects the first attempt) and success-tone interpretation callout (theme
  `finish` token) (243c9cec). Default limit-search before 514/522, after
  522/522 DPR 1 (build-gui/fit43/after2); finish route 57/57 (fit43/finish2).
- bin/: evolver-gui = 243c9cec build (cmp ok); evolver-gui-unit s41 build
  (gui-unit not rerun in s43; no unit-test or shared-library change);
  evolver-mcp s36; engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183.

## Next
1. Remaining 03 gaps (screens.md): (c) dock clutter above the facts (Report/
   Sweep tabs, history combo, endpoint buttons, Return to viewport), (e)
   Worker log as a centre tab (reference tabs Endpoints | All probes |
   Attempts | Worker log). Each with fail-before/after on the default route.
2. 01 gaps: pin Copy as JSON / Run at the dock foot, Frame and Orientation
   rows, check boxes for convergence/retry.
3. Run gui-unit once before moving on to step 2.
4. Then step 2 (A3, A4, B3...) per SE-FIT-PLAN.md delivery table.

## Needs the user
- Final visual approval of screens 01-03, including the kept 330 px Design
  dock width (+64 px vs reference).

## Facts the next session needs
- Python with psutil: build-tools/Scripts/python.exe -I. No PIL. Side-by-side
  composites: `build-gui/fit42/tools/pair.ps1 -A cap.png -B approved.png
  -Out out.png -Scale 0.5` (run after `[IO.Directory]::SetCurrentDirectory`
  to the repo root). PowerShell variables are case-insensitive ($a = $A).
- Never run `python -` without stdin in Bash (hangs until timeout).
- Canonical DPR 1 on this 150% desktop: `$env:QT_SCALE_FACTOR='0.6666666667'`
  before the runner (captures 1440x900).
- The GUI exe builds to build-gui/gui/bin/evolver-gui.exe.
- Use the Edit tool for text containing backslashes (heredocs mangle them).
- `EVOLVER_VERIFY_LIMIT_RETRY=1` runs the retry case that captures 02 (205 s);
  `=finish` lets the replacement complete (390 s) and returns from its own
  branch in verify_limitsearch.cpp before the 03 review (put finish-only 03
  checks there). The default route (~8 min) captures 01, early 02 and 03.
- Runner: `planning/gui/validation/regressions.ps1 -Build build-gui -Out
  build-gui/fit<N>/routes -Parallel 1 -Retry 0 -Routes limit-search`. Fresh
  -Out per run. PATH needs `C:\Qt\Tools\mingw1310_64\bin` and
  `C:\Qt\6.8.3\mingw_64\bin`. Never build while a route runs (exe locked).
  Clear EVOLVER_VERIFY_LIMIT_RETRY for the default route. Per-check lines are
  in <out>/limit-search/checks.txt.
- Wait for a background route with a Bash `until grep -q "^exit" <output>`
  loop (foreground `sleep N; cat` is blocked).
- Rich-text QLabels collapse runs of spaces: use &nbsp; for the "   ·   "
  separators and compare plain text with U+00A0 mapped to spaces.
- The 03 dock table is objectName "limitProbes"; the centre Endpoints grid
  shares its model, so the interval marker labels read its cell text.
- New controls need gui/help/controls.json entries.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run, Run folder or
  Export CSV in a route (Explorer / modal dialog).

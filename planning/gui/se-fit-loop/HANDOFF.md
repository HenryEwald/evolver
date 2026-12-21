<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 45 (2026-12-21) was the last worked session (handed off before the
context wind-down). Next is session 46.

## Where things stand
- 03 gap (c) closed (20ce4cf8): with the centre report open, Return to
  viewport and the Search history chooser (only with >1 search) sit in the
  report header; dock starts at Report/Sweep tabs (kept, shared chrome) and
  the facts. Default 552/552, retry 60/60, finish 57/57.
- Stopped-replacement branch is live: reached only via
  EVOLVER_VERIFY_LIMIT_RECORD with a saved stopped record (recipe in
  se-fit-1a/checks.txt, s45); PASS 31/31. Fixture at
  build-gui/fit45/stopped-fixture (untracked).
- 01: Retries combo is now the reference check box "Retry once from
  verified input" (182d69f5); gui-unit PASS.
- bin/: evolver-gui and evolver-gui-unit = s45 builds (cmp ok);
  evolver-mcp s36; engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183.
- Screen 03 agent verdict: structure matches except step 2 family actions
  (screens.md); still Partial.

## Next
1. 01 remaining gap: pin Run limit search / Stop (and a Copy as JSON) at
   the Study dock foot. Docks are QScrollArea widgets built in
   Shell::designPanelDock (gui/fluid/designpanels.cpp:64) and cast with
   static_cast<QScrollArea*>(dock->widget()) in several places; a footer
   needs a container widget or a per-panel footer slot. Decide and record.
   Frame / Orientation rows wait for step 2 (ledger s45 decision).
2. 02: waiting interval graphic is an empty axis. Reference 02 axis has
   end ticks labelled with the search range (-0.50 / 0.50) plus the
   supported interval with Below/Above above it and its bounds below.
   Code: BondInterval::paintEvent in gui/fluid/limitsearchpanel.cpp:96
   returns early in live mode before any bound; draw the spec range ends
   (the spec bracket, not mockup numbers) always. Add a route check.
3. Then step 2 (A3, A4, B3...) per SE-FIT-PLAN.md delivery table.

## Needs the user
- Final visual approval of screens 01-03, including the kept 330 px Design
  dock width (+64 px vs reference).

## Facts the next session needs
- Python with psutil: build-tools/Scripts/python.exe -I. No PIL; downscale
  captures with PowerShell System.Drawing. Side-by-side composites:
  `build-gui/fit42/tools/pair.ps1 -A cap.png -B approved.png -Out out.png
  -Scale 0.5` (after `[IO.Directory]::SetCurrentDirectory` to repo root).
- Never run `python -` without stdin in Bash (hangs until timeout).
- Bash heredocs that write C++ through Python lose backslash escapes
  (escaped CR-LF in a string literal became real newlines in s44); patch
  text with backslashes via the Edit tool.
- gui sources are CRLF or LF per file; Python patch scripts must normalise
  to LF, replace, and restore.
- Canonical DPR 1 on this 150% desktop: `$env:QT_SCALE_FACTOR='0.6666666667'`
  before the runner (captures 1440x900).
- GUI exe builds to build-gui/gui/bin/evolver-gui.exe; unit exe beside it.
  gui-unit: `ctest --test-dir build-gui -R gui-unit` (~6 min). Do not relink
  gui-unit during a route (runner reports MIXED binaries).
- Fail-before recipe: copy the fixed source aside, `git checkout` it, build,
  run the route with the new checks, copy back, rebuild, run again.
- `EVOLVER_VERIFY_LIMIT_RETRY=1` runs the retry case (02, 200 s); `=finish`
  completes the replacement (390 s, own return branch before the 03 review).
  Default route (~8 min) captures 01, early 02 and 03.
- Runner: `planning/gui/validation/regressions.ps1 -Build build-gui -Out
  build-gui/fit<N>/<name> -Parallel 1 -Retry 0 -Routes limit-search` via
  powershell.exe from Bash, PATH with /c/Qt/Tools/mingw1310_64/bin and
  /c/Qt/6.8.3/mingw_64/bin. Fresh -Out per run; never build while a
  route runs. Run it in the background and wait with a Bash
  `until grep -q "^exit" <out>; do sleep 20; done` loop.
- Rich-text QLabels collapse spaces: use &nbsp; separators; compare plain
  text with U+00A0 mapped to spaces.
- 03 dock table objectName "limitProbes"; the centre grid shares its model
  and selection. Centre tab indexes: 0 Endpoints, 1 All probes, 2 Attempts,
  3 Worker log.
- New controls need gui/help/controls.json entries.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run, Run folder or
  Export CSV in a route (Explorer / modal dialog).

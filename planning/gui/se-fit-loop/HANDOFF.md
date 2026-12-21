<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 44 (2026-12-21) was the last worked session (handed off at the soft
context wind-down). Next is session 45.

## Where things stand
- 03 gap (e) closed (c8f314f3): centre tabs Endpoints | All probes (N) |
  Attempts (M) | Worker log; Worker log tab (objectName limitReportLog) shows
  the verified log of the selected attempt. Default 538/538 (before 454/458),
  retry 60/60, finish 57/57, gui-unit PASS.
- 03 gap (c) part 1 (this session's last commit): dock lower/upper endpoint
  buttons hide while the centre report is open; the route selects bounds by
  clicking the centre Endpoints rows. Before 538/546 (fit44/c-before), after
  see checks.txt and the commit message.
- bin/: evolver-gui = s44 last build (cmp ok); evolver-gui-unit s44 (cmp ok);
  evolver-mcp s36; engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183.

## Next
1. 03 gap (c) rest: the dock still shows Report/Sweep tabs (shared Results
   dock chrome, probably keep as explained), the Search history combo and
   Return to viewport above the facts. Decide (record in ledger): e.g. move
   the combo/toggle into the centre header or keep as explained chrome. Then
   re-record the 03 agent verdict in screens.md.
2. The unqualified "stopped replacement counts and filter" branch in
   verify_limitsearch.cpp is not reached by default, =1 or =finish modes;
   find which mode reaches it or record that it is dead.
3. 01 gaps: pin Copy as JSON / Run at the dock foot, Frame and Orientation
   rows, check boxes for convergence/retry.
4. Then step 2 (A3, A4, B3...) per SE-FIT-PLAN.md delivery table.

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

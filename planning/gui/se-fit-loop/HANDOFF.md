<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 42 (2026-12-21) was the last worked session (handoff written at
about 85% of the context budget). Next is session 43.

## Where things stand
- Screen 03: dock hides the outcome/event lines while the centre report is
  open (69b4d352); dock groups in reference order endpoint, Solver
  evidence, Retained files (10bcdb8d); Extreme and distance shown one
  decimal finer than the event tolerance, recorded value in tooltip
  (9cac0cd6). Each with fail-before/after on the default route.
- Default limit-search route PASS 514/514 at DPR 1 (build-gui/fit42/prec).
- Agent visual verdicts for 01-03 recorded in se-fit-1a/screens.md
  ("Session 42 agent verdicts"): all Partial, with the open gaps listed.
- bin/: evolver-gui = 9cac0cd6 build (cmp ok); evolver-gui-unit s41
  (e8413990; no unit change since); evolver-mcp s36; engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183.

## Next
1. Run gui-unit on HEAD (`ctest --test-dir build-gui -R gui-unit`, ~7 min)
   since limitsearchpanel.cpp changed; if PASS, rebuild/copy
   evolver-gui-unit to bin/ (cmp) and note it in the ledger.
2. Run the retry route (`EVOLVER_VERIFY_LIMIT_RETRY=1`) on HEAD to confirm
   02 still passes 60/60 (02 code untouched, but shared panel file).
3. Work the remaining 03 gaps from screens.md (b) centre Search history
   summary (accepted probes, worker exits, retries, link to retried probe),
   (d) success-tone interpretation callout, (c) dock clutter above facts.
   Then 01 gaps: pin Copy as JSON / Run at the dock foot, Frame and
   Orientation rows, check boxes for convergence/retry.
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
- `EVOLVER_VERIFY_LIMIT_RETRY=1` runs the retry case that captures 02 (200 s);
  `=finish` lets the replacement complete (390 s). The default route (~9.5
  min) captures 01, early 02 and 03 at 1440/1280/1000.
- Runner: `planning/gui/validation/regressions.ps1 -Build build-gui -Out
  build-gui/fit<N>/routes -Parallel 1 -Retry 0 -Routes limit-search`. Fresh
  -Out per run. PATH needs `C:\Qt\Tools\mingw1310_64\bin` and
  `C:\Qt\6.8.3\mingw_64\bin`. Never build while a route runs (exe locked).
- The 03 dock table is objectName "limitProbes"; the centre Endpoints grid
  shares its model, so the interval marker labels read its cell text.
- New controls need gui/help/controls.json entries.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder, Open run, Run folder or
  Export CSV in a route (Explorer / modal dialog).

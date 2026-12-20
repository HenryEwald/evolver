<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 37 (2026-12-20) was the last worked session. Next is session 38.

## Where things stand
- gui-unit PASS (s37 build). evolver-mcp in bin/ is the s36 build.
- B2 fixture R PASS all six lanes (s36). Other B2 fault cases cite check-grid lanes.
- Screen 02 (gui/fluid/limitsearchpanel.cpp) s37: dock Facts rows keep labels
  beside values (compactNumericRows opts out of Responsive::tame stacking);
  monitor header Open folder (limitOpenFolder, private search dir) and Copy
  as JSON (limitCopyJson, limitLiveRecord); focusStudyForm hides the other
  Study form rows during a search and restores them. Retry route PASS 50/50
  (build-gui/fit37/focus2), default limit-search 475/475 (fit37/default).
- bin/: evolver-gui (focus2 build = HEAD source) and evolver-gui-unit (header-step
  build; rebuild after next change) updated s37 (cmp ok); evolver-mcp
  s36; engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183.

## Next
1. Screen 02 worker log as an event timeline. s37 WIP (reverted, untracked):
   `git apply build-gui/fit37/timeline-wip.patch` adds observeAttempts,
   limitTimeline(Shell&), limitTimeline/limitShowLog widgets, catalog and
   guide text and two route checks. Built and gui-unit PASS, but retry route
   51/52: "worker events timeline orders exit before verified restart" failed
   (the link/Show log check passed). Likely cause: p03.a2 row lacks
   retry_verified while running, so its start reads "Started a private
   worker."; log limitTimeline() in the route to confirm, then derive the
   restart text from a prior exited attempt of the same probe or from
   retry_verified when it appears. Original plan: (reference approved/02-*.png:
   time, probe/attempt, event text, "Show stderr" link). Proposal: keep a
   per-controller event list built from attempt-row changes observed by the
   GUI update timer (new attempt, stage change, verdict, retry_verified);
   label times as observed; keep the verified transcript reachable behind a
   Show log toggle (existing route checks read limitWorkerLog text).
2. Screen 02 dock: per-probe attempt sub-table (Attempt / Worker / Evidence)
   and Open run beside Stop.
3. Screen 03 dock rows with the same Facts helper (03 report dock).
4. Top (+23 px) and dock (+64 px) offsets with the shared Design layout.
5. Then step 2 (A3, A4, B3...).

## Needs the user
- Final visual approval of screens 01-03 when the agent verdicts pass.

## Facts the next session needs
- Python with psutil: build-tools/Scripts/python.exe -I (py -3 -I lacks it).
  No PIL anywhere: crop PNGs with PowerShell System.Drawing.
- Canonical DPR 1 on this 150% desktop uses `QT_SCALE_FACTOR=0.6666666667`.
- `EVOLVER_VERIFY_LIMIT_RETRY=1` runs the retry case that captures 02 (200 s);
  `=finish` lets the replacement search complete. Without it the default
  limit-search route takes about 8 minutes.
- Runner: `planning/gui/validation/regressions.ps1 -Build build-gui -Out
  build-gui/fit<N>/routes -Parallel 1 -Retry 0 -Routes a,b`. Run from
  PowerShell with `C:\Qt\Tools\mingw1310_64\bin` and `C:\Qt\6.8.3\mingw_64\bin`
  on PATH. GUI exes land in build-gui/gui/bin/. gui-unit: `ctest --test-dir
  build-gui -R gui-unit` (about 6 minutes).
- New dock controls need gui/help/controls.json entries.
- Git Bash sed strips CR in CRLF files; edit with Python (newline=''). Bash
  heredocs drop backslashes; use the Write tool for text with backslashes.
- Audit and replay helpers: `planning/gui/validation/se-fit-1a/*.py`.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder in a route (Explorer).

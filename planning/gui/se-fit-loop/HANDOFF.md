<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md, checks.txt, STATUS.md and commit
messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 38 (2026-12-20) was the last worked session. Next is session 39.

## Where things stand
- Screen 02 (gui/fluid/limitsearchpanel.cpp) s38: Worker log is an observed
  event timeline (limitTimeline, limitShowLog toggles the verified log); live
  progress rows carry retry_verified (gui/mcp/tools_limitsearch.cpp report()).
  Dock Selected probe has limitProbeAttempts (Attempt / Worker / Evidence),
  limitProbeNote and limitOpenRun beside limitStop.
- Evidence: retry route 58/58 (build-gui/fit38/after), gui-unit PASS (HEAD).
  Default limit-search 475/475 ran after the timeline step only, not after
  the dock step.
- bin/: evolver-gui and evolver-gui-unit = HEAD build (cmp ok, s38);
  evolver-mcp s36; engine and CLI s35.
- Open ledger items: FIX-180, FIX-182, FIX-183.

## Next
1. Rerun the default limit-search route (about 8 min, no
   EVOLVER_VERIFY_LIMIT_RETRY) on HEAD and record it in se-fit-1a/checks.txt.
2. Screen 02 dock row pitch: in build-gui/fit38/dock/limit-search/02-light.png
   the Selected probe Facts rows are about 50 px apart (capture px, DPR 1.5)
   versus about 30 px in s37. The route guard (gap <= 8 px at check time)
   passes with and without Fixed size policies, so the spread happens at
   capture time (another layout state). Measure the gap right at the 02
   capture in verify_limitsearch.cpp, make that fail, then fix.
3. Screen 03 dock (limitSearchResults, limitRunDetails note): replace the
   multi-line text with Facts groups like reference 03: "<Lower|Upper>
   endpoint / <run>" (Start Cold / independent, Signed Bo, Extreme, Distance
   to plane), "Solver evidence" (Energy test, Mesh target, Hessian), "Retained
   files" (View input, View dump, Worker log). Route checks reading
   limitRunDetails lines are at verify_limitsearch.cpp verifyDetails (~131),
   ~360 and ~501; port them to fact reads with the same content.
4. Top (+23 px) and dock (+64 px) offsets with the shared Design layout.
5. Then step 2 (A3, A4, B3...).

## Needs the user
- Final visual approval of screens 01-03 when the agent verdicts pass.

## Facts the next session needs
- Python with psutil: build-tools/Scripts/python.exe -I (py -3 -I lacks it).
  No PIL anywhere: crop PNGs with PowerShell System.Drawing.
- gui/*.cpp files are CRLF. Write patch scripts with the Write tool as files
  under build-gui/fit<N>/ (bash heredocs drop backslashes); use
  chr(13)+chr(10) for CRLF, normalise to LF, edit, convert back.
- QTableWidget::visibleRegion excludes its viewport and header; check
  viewport()->visibleRegion() instead.
- Canonical DPR 1 on this 150% desktop uses `QT_SCALE_FACTOR=0.6666666667`.
- `EVOLVER_VERIFY_LIMIT_RETRY=1` runs the retry case that captures 02 (200 s);
  `=finish` lets the replacement search complete. Without it the default
  limit-search route takes about 8 minutes.
- Runner: `planning/gui/validation/regressions.ps1 -Build build-gui -Out
  build-gui/fit<N>/routes -Parallel 1 -Retry 0 -Routes a,b`. Use a fresh -Out
  folder per run (a reused folder keeps stale checks.txt lines). Run from
  PowerShell with `C:\Qt\Tools\mingw1310_64\bin` and `C:\Qt\6.8.3\mingw_64\bin`
  on PATH. GUI exes land in build-gui/gui/bin/. gui-unit: `ctest --test-dir
  build-gui -R gui-unit` (about 6 minutes).
- New dock controls need gui/help/controls.json entries.
- Audit and replay helpers: `planning/gui/validation/se-fit-1a/*.py`.

## Warnings
- The user may be at the desktop: off-desktop windows only, no cursor or
  focus-stealing routes. Never click Open folder or Open run in a route
  (Explorer).

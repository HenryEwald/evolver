<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 11 (2026-11-26). Pairwise PASS at scales 1, 1.25, 1.5 and 2.
FP-layout full product PASS. Fixed QA-026. QA-006 closed, QA-009
confirmed. QA-012: 8 routes are engine-2.70; constraint-surfaces is still
open.

## Where things stand
- build-qa-gui exe = 3e7f9650 code (QA-026 fix). build-qa-snap still holds
  the 19584f57 exe. Refresh it before the full batch.
- Every PW-* row: PASS at all four scales (pw150b, pw200 plus pw200r, and
  pwdd11). FP-layout: PASS (explore-fp11, 432 states). Only the display
  clamp (decision 3) and sizes below 900x500 (decision 9) remain.
- qa-pairwise change (47093a11): the design shortcut case now presses the
  Design Undo QShortcut (`designUndoShortcut`). Ledger decision s11.
- design-layout now starts a third child ("shrink"): 1600x960 shrunk to
  683x427 at scale 1.5, Dark, studio, then Design. It checks that every HUD
  control fits.
- Junctions are back on build-qa-native.

## Next
1. QA-012 constraint-surfaces: it fails 6 checks with 2.30c too
   (build-qa-gui/qa/qa012-cs230, 466 s; first FAIL "documented preparation
   evolves with tank visible"). To run it with 2.30c, repoint both
   junctions to build-qa-230 (`cmd /c rmdir`, then `mklink /J`) and pass
   `-Engine build-qa-230/bin/evolver-engine.exe`. Find out whether it is a
   GUI defect or a slow, stale check. Restore the junctions afterwards.
2. Refresh the snap exe (decision 2). Then run the full regression batch:
   par.txt, then ser.txt, in the background. Compare against baseline-s3.
   Expected FAILs are only QA-010/011/012/013/014/015.
3. Phase 4 visual review: Read a sample of the explore-fp11 screenshots
   (each scale, theme and presentation, ws0/1/2). Record any finding.
4. If 1-3 find no new S1-S3 defect, record sweep 1 in Sweeps. The
   definition of done needs a second sweep in a later session.

## Open defects (top by severity)
- QA-012 constraint-surfaces (triage pending; the other routes are engine-2.70).
- QA-010, QA-011, QA-013, QA-014, QA-015 engine-2.70 (record only).

## Facts the next session needs
- Start each PowerShell command with
  `Set-Location C:/Users/Henry/Documents/Research/evolver-gui-qa`.
- Relink: `$env:PATH="C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH";
  cmake --build build-qa-gui --target evolver-gui --parallel 8` (about 1 min).
  Check `$LASTEXITCODE`.
- Run scripts as `powershell -NoProfile -Command "& <script> ..."`.
- Edit files with Python reading and writing bytes. In Bash heredocs, write
  backslashes as `chr(92)`; a literal `
` inside a heredoc broke twice.
  gui/fluid/designworkspace.cpp has mixed CRLF and LF line endings.
- pairwise.ps1 deletes its -Out scale directory first, so use a new -Out
  for each run.
- Size findings: explore clamps 1920x1080 and larger in device pixels
  (screen 1709x1047 logical at DPR 1.5). Classify them by the physical
  size, not the logical size.
- Single routes: `regressions.ps1 -Build build-qa-gui -Routes a,b -Retry 0
  -Out build-qa-gui/qa/<dir>`. design-layout takes 45 s, visual-fixes 90 s.

## Warnings
- Soft wind-down at 55% context.
- Do not build or relink while a pairwise run or serial route is running.
- Do not fix QA-010..015 here (charter migration rule).

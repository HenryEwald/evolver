<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 14 (2026-11-26). Archived the ledger (LEDGER-ARCHIVE.md holds the full
text of closed defects, decisions and sessions 0-11). The exploration harness
found QA-030 (QA-028 regression: captions forced a horizontal scroll bar in
narrow docks), fixed in 693bf2df. Unit tests PASS on 693bf2df.

## Where things stand
- build-qa-gui exe = 693bf2df code (QA-030 fix). build-qa-snap exe = 415c07a0
  code (before QA-030); the par12 batch started on it at 12:12 and may still be
  running or finished when you start. Its summary: build-qa-snap/sum12-par.txt
  (log par12.log is empty; per-route checks in build-qa-snap/regressions12/).
- Partial par12 tallies at wind-down: every FAIL route was in a known
  engine-2.70 group (ide-port-* QA-011; QA-012 routes; selection QA-013;
  fluid-gg QA-010). Not yet compared route by route with baseline-s3.
- explore-s14 full product (415c07a0 code): same as s11 except the one QA-030
  overflow; explore-s14b scale 2 on the fix: 0 overflow. So only scale 2 was
  rerun after the fix; scales 1-1.5 had no overflow before it.
- visual-fixes 511/511, ide-editor 81/81, design-layout 170/170, usability
  68/68, design-workspace 127/127 PASS on 693bf2df.

## Next
1. The par12 batch was KILLED at the 2 h background limit (in its retry
   pass); sum12-par.txt was never written. Tally build-qa-snap/regressions12/
   <route>/checks.txt instead (all 103 dirs exist; a dir with a
   `-attempt-1` sibling was retried). Compare FAIL routes with baseline-s3
   expected FAILs (QA-010..015). Any other FAIL: rerun it alone on
   build-qa-gui before calling it a defect. For future batches, split par12
   into two halves (or -Retry 0) so each fits 2 h.
2. Copy build-qa-gui/gui/bin/evolver-gui.exe to build-qa-snap/gui/bin (only
   after par12 is finished), then run ser12a.txt and ser12b.txt in the
   background (same command as par12, -Summary sum12-sera.txt / sum12-serb.txt,
   -Out regressions12s). These are focus routes: run nothing else meanwhile.
3. Rerun explore.ps1 full product on 693bf2df (90 s) and visually sample
   narrow-dock states at 1.5 and 2.
4. If 1-3 find no new S1-S3 defect, record sweep 1 in Sweeps (unit tests PASS
   s14; regressions par12 on 415c07a0 + visual-fixes on 693bf2df; harness).
   QA-030 changed only gui/responsive.cpp caption minimums, so par12 on the
   older exe is acceptable for the other routes; say so in the sweep row.

## Open defects (top by severity)
- QA-012 (engine-2.70; constraint-surfaces BLOCKED for the fe/ owner).
- QA-010, QA-011, QA-013, QA-014, QA-015 engine-2.70 (record only).
- No open GUI-side S1-S4 defect.

## Facts the next session needs
- Start each PowerShell command with
  `Set-Location C:/Users/Henry/Documents/Research/evolver-gui-qa`.
- Relink: `$env:PATH="C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH";
  cmake --build build-qa-gui --target evolver-gui --parallel 8` (about 1 min).
- Batch: `& planning/gui/validation/regressions.ps1 -Build build-qa-snap -Engine
  build-qa-native/bin/evolver-engine.exe -Routes (Get-Content build-qa-snap/<list>.txt).Split(',')
  -Out build-qa-snap/<dir> -Summary build-qa-snap/<sum>.txt` (background, 2 h limit).
- One route: same with `-Build build-qa-gui -Routes <a,b> -Out build-qa-gui/qa/<dir>`;
  add `-Retry 0` for a before-fix run. visual-fixes about 95 s.
- Qt: QWidget::setMinimumWidth(0) means "unset", so a word-wrapped QLabel falls
  back to its minimumSizeHint (up to its maximum width). Use 1 to release it.
- Git Bash heredocs drop backslashes (`'\n'` became a newline in C++ code);
  use the Edit tool for lines with backslashes.
- PowerShell Copy-Item keeps the old LastWriteTime; set it to now after
  restoring a source so make rebuilds it.
- git archive must run in Git Bash (a PowerShell pipe corrupts the tar).
- Size findings: classify by physical size (display 1709x1047 logical at
  DPR 1.5; decision 3); below 900x500 logical is unsupported (decision 9).

## Warnings
- Soft wind-down at about 34% context this session (hook threshold).
- Do not replace the snap exe while a batch is running on it.
- Do not fix QA-010..015 here (charter migration rule).

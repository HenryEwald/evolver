<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 15 (2026-11-26). Finished sweep-1. par12 was tallied against baseline-s3
(no new FAIL). ser12a and ser12b ran on the 693bf2df exe (only known
engine-2.70 FAILs). explore-s15 full product was clean, and so was the visual
review. Sweep-1 is recorded in LEDGER Sweeps with no new S1-S3 defect.
Then qa-pairwise ran at 1.25, 1.5 and 2 (pw-s15). The one real FAIL, PW-editor-034,
was a gap in the route's check, fixed in 7defb7d9 (decision s15). The editor
family passes at all scales.

## Where things stand
- build-qa-gui exe = 7defb7d9 (adds the qa-pairwise route fix; product
  code is the same as 693bf2df). build-qa-snap exe = 693bf2df. Copy
  build-qa-gui's exe to build-qa-snap before the sweep-2 batch.
- Sweep-1 is done (sessions 14-15). The Definition of done needs a second
  consecutive clean full sweep in a different session: sweep-2 is the main
  remaining work.
- Matrix rows: the PW-* rows passed qa-pairwise at scale 1 in s15 (the batch
  runs scale 1 only; scales 1.25-2 were last run s8-s11). FP-layout, INV-*
  and DLG-forms passed in s15.
- Known batch FAILs (accepted; engine-2.70, decision in charter migration
  rule): QA-010 fluid-gg, fluid-physics 115/119, fluid-templates 310/332;
  QA-011 27 ide-port-* routes; QA-012 group (incl. constraint-surfaces 51/54);
  QA-013 selection 75/84; QA-014 visual-styles 103/110; QA-015 fluid-vanes
  261/266. Expected per-route counts: evidence/baseline/refail-s3.txt.

## Next
1. Sweep-2 (must be this new session). Run it on the current exe (693bf2df code):
   a. Unit tests (about 285 s; see gui/AGENTS.md).
   b. Parallel batch split in two halves so each fits the 2 h background limit:
      build-qa-snap/par13a.txt (52 routes) and par13b.txt (51), already
      split from par12.txt in s15. Launch from the repository root. In s15 one launch ran
      with build-qa-snap as cwd, so its -Out landed in
      build-qa-snap/build-qa-snap/. Then run ser12a.txt and ser12b.txt (ser12a
      took 71 min and ser12b 99 min). Run nothing with windows while the serial
      halves run.
   c. To compare, tally each route's checks.txt against refail-s3.txt counts.
      A FAIL that is not in that file gets a rerun alone on build-qa-gui
      before you call it a defect.
   d. explore.ps1 full product (about 90 s; -Out build-qa-gui/qa/explore-s16).
      Expected: only the size and warning detectors, with the counts in
      explore-fp11.log.
   e. `planning/gui-qa/tools/pairwise.ps1 -Scales 1.25,1.5,2 -Out
      build-qa-gui/qa/pw-s16` (about 17 min, keyboard focus, run alone). In
      s15, 1.25 ran 124 cases, 1.5 ran 109 and 2 ran 108. Rerun any failing
      case alone with -Cases before calling it a defect.
   f. Visual review of states not sampled in s15, for example Design and
      Editor in Light Studio at 1.5 and 2, and Legacy at 1024x640 scale 1.
2. If sweep-2 finds no new S1-S3 defect and every matrix row passed, check
   the Definition of done. Open S4: none GUI-side. The engine-2.70 rows
   QA-010..015 are migration-owned and accepted as known failures under the
   charter's migration rule. Then set STATUS: DONE, citing both sweeps.
3. If anything new turns up, fix it (failing check first) and the sweep count
   restarts.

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
  The summary file is written only at the end (after retries).
- To wait on a batch without ending the turn, use a foreground PowerShell loop
  (`while(-not (Test-Path sum.txt) -and $t -lt 590){Start-Sleep 20;$t+=20}`,
  timeout 600000). Ending the turn burns a stop-hook continuation.
- One route: same with `-Build build-qa-gui -Routes <a,b> -Out build-qa-gui/qa/<dir>`;
  add `-Retry 0` for a before-fix run.
- Inspector rows stack (caption above value) below Responsive::StackWidth;
  that is by design, not a finding.
- Qt: QWidget::setMinimumWidth(0) means "unset"; use 1 to release a minimum.
- Git Bash heredocs drop backslashes; use the Edit tool for such lines.
- Size findings: classify by physical size (display 1709x1047 logical at
  DPR 1.5; decision 3); below 900x500 logical is unsupported (decision 9).

## Warnings
- Soft wind-down at about 34% context (hook threshold).
- Do not replace the snap exe while a batch is running on it.
- Do not fix QA-010..015 here (charter migration rule).

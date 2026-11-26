<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 13 (2026-11-26). Closed the QA-012 constraint-surfaces triage (not GUI,
not an engine regression). Fixed QA-029 (dcc69dfc) and QA-028 (415c07a0).
No full batch run yet.

## Where things stand
- build-qa-gui exe = 415c07a0 code. build-qa-snap still holds the 19584f57
  exe. Copy build-qa-gui/gui/bin/evolver-gui.exe there before the batch.
- At wind-down a check run was still going in the background:
  build-qa-gui/qa/qa028-nbr (usability, shell, qa-forms, analysis,
  checkpoints, ide-editor PASS; display-entry 5 FAIL = known QA-012;
  design-layout, design-workspace, design-commands, model-tree,
  presentation not finished). Read build-qa-gui/qa/qa028-nbr.txt first. A
  new FAIL there would be a QA-028 regression (S1): fix it or revert 415c07a0.
- visual-fixes 508/508 and ide-editor 81/81 PASS with both fixes.
- Batch lists are ready in build-qa-snap: par12.txt (103 routes), ser12a.txt
  (25 serial routes), ser12b.txt (fluid-vanes, qa-pairwise). Each fits the
  2 h background limit.
- Junctions bin and build-native point at build-qa-native.

## Next
1. Check qa028-nbr.txt (see above).
2. Refresh the snap exe (decision 2). Run par12.txt, then ser12a.txt, then
   ser12b.txt in the background with
   `regressions.ps1 -Build build-qa-snap -Engine build-qa-native/bin/evolver-engine.exe
   -Routes (Get-Content build-qa-snap/par12.txt).Split(',') -Out build-qa-snap/regressions12 -Summary build-qa-snap/sum12-par.txt`.
   Compare with baseline-s3. Expected FAILs: QA-010/011/012/013/014/015
   (constraint-surfaces is now an expected FAIL too).
3. Rerun the exploration harness (explore.ps1) on the new exe and look at a
   sample: QA-028 changes form layouts in every dock, so check narrow docks
   at 1.5 and 2 for clipped or overflowing captions.
4. If 1-3 find no new S1-S3 defect, record sweep 1 in Sweeps.

## Open defects (top by severity)
- QA-012 (engine-2.70; constraint-surfaces BLOCKED for the fe/ owner:
  fe/vanetank.fe gomesh takes about 460 s on every engine here).
- QA-010, QA-011, QA-013, QA-014, QA-015 engine-2.70 (record only).
- No open GUI-side S1-S4 defect.

## Facts the next session needs
- Start each PowerShell command with
  `Set-Location C:/Users/Henry/Documents/Research/evolver-gui-qa`.
- Relink: `$env:PATH="C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH";
  cmake --build build-qa-gui --target evolver-gui --parallel 8` (about 1 min).
- Run one route: `powershell -NoProfile -Command "& planning/gui/validation/regressions.ps1
  -Build build-qa-gui -Engine build-qa-native/bin/evolver-engine.exe -Routes <a,b>
  -Out build-qa-gui/qa/<dir> -Summary build-qa-gui/qa/<dir>.txt"`. visual-fixes takes 91 s.
- PowerShell Copy-Item keeps the old LastWriteTime, so make does not rebuild a
  restored file. Set LastWriteTime to now after copying sources back.
- Git Bash sed -i on gui/ files can drop CRs and failed to match; edit with the
  Edit tool or a Python script file (heredoc backslashes get lost).
- git archive must run in Git Bash (a PowerShell pipe corrupts the tar).
- Size findings: classify by physical size (display 1709x1047 logical at
  DPR 1.5; decision 3), and below 900x500 logical is unsupported (decision 9).

## Warnings
- Soft wind-down at 55% context.
- Do not build or relink while a batch or serial route is running.
- Do not fix QA-010..015 here (charter migration rule).

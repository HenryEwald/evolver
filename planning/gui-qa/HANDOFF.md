<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 16 (2026-11-26). Started sweep-2 on the 7defb7d9 exe (copied to
build-qa-snap/gui/bin). Unit tests PASS (1/1, 277 s). par13a: 52 routes, 20 PASS,
32 known, 0 new. par13b: 51 routes, 44 PASS, 7 known, 0 new. explore-s16 full
product had the same detector counts as fp11. qa-pairwise at 1.25/1.5/2: 0 failed.
Visual review found nothing. New tool: planning/gui-qa/tools/tally.ps1. New finding
(decision 16): channel-physics has never finished in any batch, because its
Solve runs up to 3 h and outlives the 2 h background limit. Earlier tallies counted
it PASS on partial evidence. Evidence: planning/gui-qa/evidence/sweep-2/.

## Where things stand
- Both build-qa-gui and build-qa-snap exes = 7defb7d9 (hash 8C40352E00E9).
  The exe path is `<build>/gui/bin/evolver-gui.exe`.
- Sweep-2 is in progress (LEDGER Sweeps row "sweep-2"). Done: unit, par13a,
  par13b, explore, pairwise, visual review. Left: ser13a (launched at about 20:25
  in s16, background; it may have been killed when s16 ended), ser13b, and
  channel-physics alone.
- Known batch FAILs (accepted; engine-2.70): QA-010 fluid-gg, fluid-physics
  115/119, fluid-templates 310/332; QA-011 27 ide-port-* routes; QA-012 group
  (incl. constraint-surfaces 51/54); QA-013 selection 75/84; QA-014
  visual-styles 103/110; QA-015 fluid-vanes 261/266. Counts: refail-s3.txt.

## Next
1. Check ser13a: `build-qa-snap/ser13a-sum.txt` exists means it finished.
   Otherwise check `build-qa-snap/ser13a/` and rerun whatever is missing (if no
   evolver-gui process is running, rerun the whole list with the command below,
   -Out build-qa-snap/ser13a2). Tally with
   `planning/gui-qa/tools/tally.ps1 -Out build-qa-snap/ser13a`. Expected: FAIL only
   constraint-surfaces, fluid-physics, fluid-templates and visual-styles, with s15 counts.
2. ser13b: same command with ser12b.txt, -Out build-qa-snap/ser13b, -Parallel 1
   (about 99 min). Expected: qa-pairwise PASS, fluid-vanes 261/266.
3. channel-physics alone (decision 16). Launch it detached so the 2 h background
   limit does not apply, for example
   `Start-Process powershell -ArgumentList '-NoProfile','-Command',"Set-Location <repo>; & planning/gui/validation/regressions.ps1 -Build build-qa-gui -Engine build-qa-native/bin/evolver-engine.exe -Routes channel-physics -Out build-qa-gui/qa/chphys-s17 -Summary build-qa-gui/qa/chphys-s17-sum.txt -Retry 0"`
   and poll the sum file (up to about 3 h 10 min). Run nothing with windows
   while it runs, or run it after the serial halves. Physics FAILs
   (G-CC2/G-CC3 energy, convergence) belong to the capillary-channels campaign
   (planning/gui/STATUS.md Task 34.7): record them, do not fix them here. A
   GUI-side FAIL (Solve ready never true while the engine is idle, or a crash)
   is a defect and is triaged as usual. If it hits the 3 h runTimeout, record
   it as a FAIL owned by capillary-channels physics, with the iteration count
   from the solve-progress file.
4. If nothing new: complete the sweep-2 row, then check the Definition of done
   (every matrix row passed; open S4: none GUI-side; QA-010..015 engine-2.70
   accepted under the migration rule). Then set STATUS: DONE, citing sweep-1 and
   sweep-2. The sweep-2 half done in s16 and the half done in s17 are both in
   sessions after sweep-1, so they count as one later sweep.
5. If anything new turns up, fix it (failing check first) and the sweep count
   restarts.

## Open defects (top by severity)
- QA-012 (engine-2.70; constraint-surfaces BLOCKED for the fe/ owner).
- QA-010, QA-011, QA-013, QA-014, QA-015 engine-2.70 (record only).
- No open GUI-side S1-S4 defect.

## Facts the next session needs
- Start each PowerShell command with
  `Set-Location C:/Users/Henry/Documents/Research/evolver-gui-qa`.
- Batch: `& planning/gui/validation/regressions.ps1 -Build build-qa-snap -Engine
  build-qa-native/bin/evolver-engine.exe -Routes (Get-Content build-qa-snap/<list>.txt).Split(',')
  -Out build-qa-snap/<dir> -Summary build-qa-snap/<sum>.txt [-Parallel 1]`
  (background, 2 h limit). The summary is written only at the end.
- Tally: `planning/gui-qa/tools/tally.ps1 -Out <dir>[,<dir>]`. It skips
  `-attempt-N` dirs and reads checks.txt only, so it cannot tell a killed route from
  a finished one. Also check the summary file or the route's exit.
- Wait without ending the turn: a foreground loop
  `while(-not (Test-Path sum.txt) -and $t -lt 540){Start-Sleep 20;$t+=20}`,
  timeout 600000. Use 540 s rather than 590 s, so the tool does not time out first.
- To time the CLI, feed commands from a file through cmd (`cmd /c "evolver.exe x.fe < cmds"`).
  A PowerShell pipe adds a BOM and nothing runs.
- Inspector rows stack below Responsive::StackWidth by design. Size findings:
  decision 3 / decision 9 (below 900x500 logical is unsupported).
- Git Bash heredocs drop backslashes; use the Edit tool for such lines.

## Warnings
- Soft wind-down at about 34% context (hook threshold).
- Do not replace the snap exe while a batch is running on it.
- Do not fix QA-010..015 or channel-physics physics here.
- LEDGER.md is about 20k chars (target 15k). Next session: move closed
  defect rows to the archive.

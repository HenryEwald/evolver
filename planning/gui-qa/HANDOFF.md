<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 2 (2026-11-25). Phases 1, 2 and 5: harness routes running, first fixes.

## Where things stand
- qa-inventory and qa-forms run and pass; both are in
  `planning/gui/validation/regression-routes.txt`. qa-explore runs; its
  findings are real defects (QA-004..QA-007), so it is not in the batch yet.
- Fixed and committed: QA-001 (Window menu duplicates, 89cc7264 plus a
  follow-up in 85ea4bc2), QA-002 (Selection dock forced 775 px window height,
  90d8d1f4), QA-003 (hidden Editor page forced window width, 85ea4bc2).
- Campaign defect IDs are now QA-nnn (D-nnn is taken by DECISIONS.md).
- Baseline batch, parallel half: started at about session start against a
  frozen exe copy, `build-qa-snap/gui/bin/evolver-gui.exe` (pre-QA-001
  build). Output: `build-qa-snap/summary-par.txt` and `build-qa-snap/par.log`
  The run was KILLED at the 2 h tool limit in its retry phase; no summary.
  Per-route FAIL counts are in `planning/gui-qa/evidence/baseline/checks.txt`
  (42 routes with FAIL lines, mostly ide-port-*, session-files 17,
  selection 10, fluid-gg 8, display-text 7). Route dirs:
  `build-qa-snap/regressions/<route>/checks.txt`. Parallel 4 with 101 routes
  plus retries does not fit 2 h: split par.txt in two halves next time.
  The serial half (`build-qa-snap/ser.txt`, 26 routes) has NOT run.

## Next
1. Rerun only the failing parallel routes (list in evidence/baseline) with
   `-Parallel 1` to separate flakes from real failures. Then run the serial half the same way:
   `$r=(Get-Content build-qa-snap/ser.txt).Split(','); planning/gui/validation/regressions.ps1 -Build build-qa-snap -Engine build-qa-native/bin/evolver-engine.exe -Routes $r -Out build-qa-snap/regressions-ser -Summary build-qa-snap/summary-ser.txt`
   in the background with timeout 7200000. Run no focus-dependent route while
   it runs. Record the Sweeps "baseline" row and save a compact copy to
   `planning/gui-qa/evidence/baseline/checks.txt`.
   Known pre-existing failure: selection FAIL 75/84 ("0 copies cover the
   picked pixel" and 8 follow-ons), identical on the frozen pre-fix exe.
2. Triage baseline FAILs (see the ledger Sweeps row for groups). 2.70a engine
   behavior -> `engine-2.70` defect with a minimal reproduction, no fix.
3. QA-004 (Editor ribbon labels overlap at 1024): apply
   `git apply planning/gui-qa/wip/QA-004-ribbon-fold.patch`. It folds groups
   into menu buttons with Ribbon::collapse and compiles. It failed
   ide-editor's "every Editor ribbon label fits its button" check, because
   the check measures hidden folded buttons too (width 640). Either fix the
   check to measure visible buttons only (explain why in the commit and
   ledger) or keep the folded buttons out of its search. Then verify with
   explore at 1024x640 (no ribbon "clipped" findings) and ide-editor.
4. QA-007 (height grows 58-80 px over workspace round trips at 1024x640):
   in `Shell::setEditorMode` (gui/ideshell.cpp) and the Design mode switch,
   hide the outgoing toolbar (editorRibbon / designRibbonHost) before showing
   the incoming one. Check: explore -Sizes 1024x640, no "size" findings.
5. QA-005 (HUD collapse button clipped at 1024), QA-006 (Inspector page
   22 px wider than its viewport at every size).
6. Then the full explore product (`explore.ps1` default) and screenshot
   review; record defects. Add qa-explore to regression-routes.txt once its
   findings are fixed or accepted.

## Open defects (top by severity)
- QA-004 S3 Editor ribbon labels overlap at 1024 px (WIP patch parked).
- QA-007 S3 Window height grows across workspace switches at 1024x640.
- QA-005 S3 Viewport HUD collapse button clipped at 1024 px.
- QA-006 S3 Inspector dock page wider than viewport (horizontal scroll).

## Facts the next session needs
- Junctions `bin` -> `build-qa-native/bin` and `build-native` ->
  `build-qa-native` exist. Remove them only with `cmd /c rmdir`.
- Start each PowerShell command with
  `Set-Location C:/Users/Henry/Documents/Research/evolver-gui-qa`. Do not leave
  a Bash cwd inside a directory a script must delete (Windows locks it).
- Batches run on the frozen copy in `build-qa-snap` (ledger decision s2), so
  build-qa-gui can be relinked meanwhile. Refresh the copy before a new batch.
- Foreground tool calls that pass 600 s are moved to the background and
  killed at 10 min; start long route sets with run_in_background and a long
  timeout from the start.
- Bash heredocs passed to `py -3 -` lose `\n` escapes: use the Edit tool for
  C++ string literals with backslashes.
- explore.ps1 takes lists: `-Sizes 1024x640,1600x960 -Workspaces 1,2`.
  qa-explore logs `minimum <state> <part> WxH` lines in checks.txt whenever
  the window size moves; use them to find the widget that sets a minimum.
- Screen devicePixelRatio is 1.5; screenshots are 1.5x the logical size.
- To compile one object: in `build-qa-gui/gui`, `mingw32-make ide/editorworkspace.cpp.obj`.

## Warnings
- A soft wind-down at 55% context ended this session; keep route output short
  (grep checks files, cut long lines).
- QA-003 fix sets size policies on centreStack pages; Design mode itself does
  not go through setEditorMode(true), so check Design-only paths if a later
  change touches it.

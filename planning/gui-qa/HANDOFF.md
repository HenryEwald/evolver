<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 5 (2026-11-25). fluid-vanes solo rerun started; pairwise runner written.

## Where things stand
- build-qa-snap exe refreshed from build-qa-gui (session 4 code, 19584f57).
- fluid-vanes solo rerun on the snap started about 09:53
  (`build-qa-snap/regressions-vanes`, summary `build-qa-snap/vanes-summary.txt`,
  log `build-qa-snap/vanes.log`, background limit 2 h, so it ends by about
  11:53). At wind-down it was in the ZV3 full sweep (route waits up to 90 min),
  134 PASS, no FAIL. The engine was busy (CPU), not hung.
  CAUTION: build-qa-gui was relinked during this run. If the only FAIL is
  "ZV3 active-run event-loop maximum100ms", suspect CPU contention and rerun
  alone with nothing else running.
- New, committed, NOT run: pairwise runner `--verify-qa-pairwise <dir>`
  (gui/verify_qapairwise.cpp) and driver `planning/gui-qa/tools/pairwise.ps1`.
  It reads planning/gui-qa/pairwise.tsv and runs the cases whose scale matches
  QT_SCALE_FACTOR. Per case it sets size, theme, presentation, model,
  workspace and engine state, then drives one family control through the
  case's input path (the `operate` table) and records results.tsv.
  The exe in build-qa-gui was linked before the last edit (context menu:
  set the closer before the right click; send QContextMenuEvent only if the
  release opened nothing). The object compiles; relink before running.
- Matrix PW-* rows now point at qa-pairwise (still TODO).

## Next
1. Check that no fluid-vanes processes remain (`tasklist | findstr evolver`).
   Read vanes-summary.txt / grep FAIL in regressions-vanes checks.txt.
   On FAIL, compare with the 2.30c engine
   (-Engine build-qa-230/bin/evolver-engine.exe) to decide engine-2.70
   vs GUI. Record in ledger (Sweeps row baseline-s3, serial half).
2. Relink build-qa-gui (`cmake --build build-qa-gui --target evolver-gui
   --parallel 8` with the Qt PATH), then debug the pairwise runner on a
   small slice: `planning/gui-qa/tools/pairwise.ps1 -Scales 1 -Limit 5`,
   then `-Families file`, etc. Expect harness bugs first (menu click
   paths, Alt mnemonics, engine-exited via `q` at the file prompt, Design
   and Editor control names). Fix the harness until FAILs are real, then
   run all scales (about 150 cases each) and record PW rows and defects.
   Add qa-pairwise to regression-routes.txt and the regressions.ps1
   $serial list once it is stable.
3. Confirm QA-009 in a real window: visual-fixes (serial; VF-26) and
   `explore.ps1 -Scales 1.5 -Sizes 1024x640 -Workspaces 2 -Themes 0
   -Presentations studio`; no "text" finding on designStartSketch /
   designStartTemplate. Recheck QA-006 with the same explore at ws0
   (no overflow finding seen in sessions 3-4 explore runs; if none at
   any size, close it with that evidence).
4. QA-012 triage with junctions repointed at build-qa-230 (steps in the
   ledger QA-012 row and session 4 handoff in git history: `cmd /c rmdir
   bin`, `cmd /c mklink /J bin build-qa-230\bin`, same for build-native;
   restore to build-qa-native afterwards). Nothing else may run meanwhile.
5. Phase 4 explore product and screenshot review; full regression batch on
   a refreshed snap (par.txt / ser.txt split).

## Open defects (top by severity)
- QA-006 S3 Inspector page wider than viewport (recheck; may be gone).
- QA-009 real-window confirmation pending (fixed by unit check).
- QA-010, QA-013, QA-014 engine-2.70 (record only).
- QA-011, QA-012 engine-2.70 groups (QA-012 triage partly done).

## Facts the next session needs
- Junctions `bin` -> `build-qa-native/bin` and `build-native` ->
  `build-qa-native` exist. Remove them only with `cmd /c rmdir`.
- Start each PowerShell command with
  `Set-Location C:/Users/Henry/Documents/Research/evolver-gui-qa`.
- Unit runner for one suite: PATH needs both
  `C:/Qt/Tools/mingw1310_64/bin` and `C:/Qt/6.8.3/mingw_64/bin`, then
  `build-qa-gui/gui/bin/evolver-gui-unit.exe <suite>`.
- Single routes: `regressions.ps1 -Build build-qa-gui -Routes <r> -Retry 0
  -Out build-qa-gui/qa/<dir>`. Serial (focus) routes: build-qa-snap/ser.txt.
- Restart replaces `shell.engine` with a new Engine object; routes must not
  hold an Engine reference across a restart (the pairwise runner uses
  `shell.engine`).
- Viewport context menus open on the right-button release (navigation
  controller), the model tree uses customContextMenuRequested.
- Verify runs set AA_DontUseNativeDialogs, so file dialogs are Qt widgets
  and close with Esc.
- Explore sizes are physical: at QT_SCALE_FACTOR 1.5, 1024x640 means
  683x427 logical. Display is about 1709x1047 logical.

## Warnings
- Soft wind-down came at 55% context again; keep route output short.
- Do not build or relink while a serial route or a timing-sensitive route
  runs.
- Do not fix QA-010..014 here (charter migration rule).

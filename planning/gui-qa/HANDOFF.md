<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 7 (2026-11-25). Fixed QA-018, QA-019, QA-020; qa-pairwise scale 1
now passes for all 12 families.

## Where things stand
- build-qa-gui exe = session 7 code (QA-018/019/020 + harness fixes).
  build-qa-snap still holds the 19584f57 exe; refresh it before a batch.
- qa-pairwise scale 1: every family PASS (evolve/mesh/view/console pw2,
  editor pwE, file/selection/docks/dialogs/analysis pw3, design/preferences
  pw5; all under build-qa-gui/).
- Affected routes after QA-019/020 all PASS (design-commands, -interaction,
  -workspace, -layout, shell, usability; visual-fixes 486/486 after VF-22
  was moved to 1280 px, see ledger decision s7).

## Next
1. Add qa-pairwise to regression-routes.txt and to the $serial list in
   regressions.ps1 (route runs the scale-1 cases when QT_SCALE_FACTOR is
   unset; ~10 min for 262 cases). Run it once through regressions.ps1.
2. Run pairwise scales 1.25, 1.5, 2 (one scale per background run,
   `pairwise.ps1 -Scales 1.25 -Out build-qa-gui/pw125` etc.). Fix harness
   FAILs first, then record real defects. Fill the PW-* rows per scale.
3. QA-006: run `explore.ps1 -Scales 1 -Sizes 1600x960 -Workspaces 0
   -Themes 1 -Presentations studio`; the overflow finding now names the
   widest Inspector page widget. Likely cause: value QLabels in
   Shell::renderState (shell.cpp ~350) are added after Responsive::tame ran,
   so they keep a text-width minimum.
4. QA-009 real-window confirmation (explore.ps1 -Scales 1.5 -Sizes
   1024x640 -Workspaces 2 -Themes 0 -Presentations studio; visual-fixes
   serial).
5. QA-012 triage with junctions repointed at build-qa-230 (steps in the
   ledger QA-012 row). Then Phase 4 screenshot review and a full batch on
   a refreshed snap.

## Open defects (top by severity)
- QA-006 S3 Inspector page wider than viewport (recheck; diagnostic ready).
- QA-009 real-window confirmation pending.
- QA-010, QA-013, QA-014, QA-015 engine-2.70 (record only).
- QA-011, QA-012 engine-2.70 groups (QA-012 triage partly done).

## Facts the next session needs
- Junctions `bin` -> `build-qa-native/bin` and `build-native` ->
  `build-qa-native` exist. Remove them only with `cmd /c rmdir`.
- Start each PowerShell command with
  `Set-Location C:/Users/Henry/Documents/Research/evolver-gui-qa`.
- Relink: `$env:PATH="C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH";
  cmake --build build-qa-gui --target evolver-gui --parallel 8` (about 1 min).
- Failing-first trick: copy the fixed file aside, `git checkout` it, build,
  run the check, copy back, then SET LastWriteTime to now (Copy-Item keeps
  the old mtime and make skips the rebuild).
- Python edits through Bash heredocs lose backslashes: write `chr(92)` for
  a backslash in C++ text.
- pairwise.ps1 deletes its -Out scale dir first: never leave a Bash cwd
  inside it; use a new -Out per run.
- Single cases: `pairwise.ps1 -Scales 1 -Cases PW-x-nnn,... -Out <dir>`.
  Case order matters (state carries over).
- A hung route: `planning/gui-qa/tools/windows.ps1` lists window titles.
- Engine-2.70 triage shortcut: grep the engine diagnostic text in
  `git show main:src/<file>.c`; if 2.30c lacks it, it is 2.70a behavior.
- Single routes: `regressions.ps1 -Build build-qa-gui -Routes <r> -Retry 0
  -Out build-qa-gui/qa/<dir>`.

## Warnings
- Soft wind-down came at 55% context again; keep tool output short.
- Do not build or relink while a pairwise or serial route runs.
- Do not fix QA-010..015 here (charter migration rule).

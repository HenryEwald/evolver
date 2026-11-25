<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 4 (2026-11-25). Baseline triage finished, QA-005, QA-008, QA-009 fixed.

## Where things stand
- Fixed and committed: QA-008 (Editor fits 900 px, c9ae5fa5; ide-editor
  check), QA-005 (HUD hides trailing controls in a narrow Explore viewport,
  e273a1a1; viewport route check), QA-009 (Browser narrows so the Design
  start card keeps its minimum width, 19584f57; unit overlayPlacement).
- QA-009 has only the unit check so far. Real-window confirmation is still
  owed: run visual-fixes (serial; VF-26 start card) and
  `explore.ps1 -Scales 1.5 -Sizes 1024x640 -Workspaces 2 -Themes 0 -Presentations studio`
  and confirm no "text" finding on designStartSketch/designStartTemplate.
- Baseline Sweeps row recorded. Every baseline FAIL is now assigned:
  QA-010 (`--` token: fluid-gg, fluid-physics, fluid-templates),
  QA-011 (ide-port-*), QA-012 (engine-parity group), QA-013 (selection,
  now engine-2.70), QA-014 (new: visual-styles, 2.70 removed hide_flag).
- New triage tool: build-qa-230 holds a 2.30c engine and CLI built from
  `main` source (see ledger Decisions, session 4). With it the same GUI exe
  passes selection, display-text, display-entry, files and fluid-gg.
- build-qa-gui exe is current (HEAD 19584f57 code). build-qa-snap is older
  (2a81d62f); refresh it (copy evolver-gui.exe and evolver-mcp.exe) before
  the next batch.
- A solo fluid-vanes rerun on the snap (`build-qa-snap/regressions-vanes`)
  was killed by the 30 min background limit inside its ZV3 sweep (route
  allows up to 90 min); no summary was written. Its GUI or engine process
  may still be alive; check `tasklist` and stop only that run's processes.
  Rerun it alone with a background timeout of at least 7200000 ms.

## Next
1. Rerun fluid-vanes alone (2 h timeout). If it FAILs again,
   compare with the 2.30c engine (-Engine build-qa-230/bin/evolver-engine.exe)
   to decide engine-2.70 vs GUI.
2. Confirm QA-009 in a real window (see above). Recheck QA-006 (Inspector
   page 22 px wider than its viewport) with the same explore run at ws0.
3. Finish QA-012 triage. With nothing else running, repoint the junctions
   at the 2.30c build: `cmd /c rmdir bin`, `cmd /c mklink /J bin
   build-qa-230in`, `cmd /c rmdir build-native`, `cmd /c mklink /J
   build-native build-qa-230` (routes use `build-native/bin/evolver.exe`).
   Rerun gravity, session-files, quantity-tools, output-settings,
   element-reports, model-order, startup, ide-port-debugger,
   constraint-surfaces and visual-styles with
   -Engine build-qa-230/bin/evolver-engine.exe. Then restore both
   junctions to build-qa-native/bin and build-qa-native. A route that
   passes there is engine-2.70; record per-route results in QA-012.
4. Full explore product and screenshot review (phase 4), then the full
   regression batch on a refreshed snap (split par.txt / ser.txt, -Retry 0
   on the serial half to fit 2 h).

## Open defects (top by severity)
- QA-006 S3 Inspector page wider than viewport (recheck).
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
  `build-qa-gui/gui/bin/evolver-gui-unit.exe <suite>` (exit 123 without
  the mingw path).
- Single routes: `regressions.ps1 -Build build-qa-gui -Routes <r> -Retry 0
  -Out build-qa-gui/qa/<dir>`. Never relink build-qa-gui while a batch
  uses it. Serial (focus) routes are those in build-qa-snap/ser.txt.
- Explore sizes are physical: at QT_SCALE_FACTOR 1.5, 1024x640 means
  683x427 logical. Display is about 1709x1047 logical.
- The worktree's src is 2.70a. 2.70a `transform_depth 2` on phelanc.fe
  gives 25 transforms (2.30c far fewer).

## Warnings
- Soft wind-down came at 55% context; keep route output short (grep
  checks.txt for FAIL/MEASURED only; never cat generated .fe files).
- Do not fix QA-010..014 here (charter migration rule).

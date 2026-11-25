<!--
Handoff template. Every session overwrites this whole file at the end and keeps
these sections. Keep it under about 150 lines: it is loaded into the next
session's context. Put history in LEDGER.md and commit messages, not here.

STATUS is one of CONTINUE, DONE, BLOCKED (see GOAL.md "Definition of done").
-->
STATUS: CONTINUE

## Session
Session 1 (2026-11-25). Phase 0 bootstrap and the start of phases 1 and 2.

## Where things stand
- Phase: 0 is nearly done. The baseline regression batch was still running when
  the session ended. Phases 1 and 2 are scaffolded.
- Engine `build-qa-native` and GUI `build-qa-gui` are built. The smoke check and
  unit tests pass. LEDGER.md "Environment" has the exact commands and durations.
- Commits: 9f300e79 adds the pairwise generator and `pairwise.tsv`. c4abc2e0
  adds the routes `--verify-qa-inventory`, `--verify-qa-explore` and
  `--verify-qa-forms`, plus `tools/explore.ps1`.
- The three qa routes compile as objects only. They have NOT been linked or run,
  because a relink would replace the exe while the batch still used it.
- Uncommitted work: the ledger edits from this session's end. Commit them first
  if `git status` shows them.

## Next
1. The session-1 batch was killed at the tool's 2 h background limit before it
   finished: 101 of 132 route directories exist and there is no summary file.
   No GUI or engine processes remain. First build `build-qa-gui`, which links
   the qa routes. Then rerun the batch with the junctions in place. Split it so
   each run fits the 2 h limit: run the parallel routes with `-Routes`, then the
   `$serial` list in `regressions.ps1` separately. Use `-Out` directories inside
   `build-qa-gui`. Record the result in the ledger Sweeps "baseline" row, and
   save a compact copy to `planning/gui-qa/evidence/baseline/checks.txt`.
2. Triage the routes that are still FAIL after the retry. A failure caused by
   2.70a engine behavior is an `engine-2.70` defect: record it with a minimal
   reproduction and do not fix it. The memory note on the 2.70 merge and
   `planning/gui/validation/engine-270/checks.txt` list the known behavior
   changes. Candidate GUI defects to check: selection "0 copies cover the
   picked pixel"; display-entry "GPU triangle buffer omits hidden facets"
   (paintedTriangles != count, maybe Studio vs Legacy); agent-attach and
   mcp-capture consent relay; research-ui; element-reports __x/__force.
3. Run:
   `build-qa-gui/gui/bin/evolver-gui.exe -qwindowgeometry 1600x960+-4000+-4000 --engine build-qa-native/bin/evolver-engine.exe --model fe/cube.fe --directory . --verify-qa-inventory build-qa-gui/qa/inventory`
   Debug the route, then fill the scenario matrix from its TSVs (actions,
   menus, docks, controls, shortcuts). Record each shortcut conflict as a defect.
4. Run `--verify-qa-forms` the same way. Then run
   `planning/gui-qa/tools/explore.ps1` with a small `-Sizes` and `-Scales 1`
   first, then the full product. Tune the detectors' false positives: viewport
   HUD overlays, and intentionally elided labels (`Responsive::exactText`).
   Review the screenshots with Read. Record the defects.
5. Once the qa routes are stable, append them to
   `planning/gui/validation/regression-routes.txt`.
6. Fix loop (phase 5), highest severity first.

## Open defects (top by severity)
None recorded yet. The baseline triage (Next 2) will add some.

## Facts the next session needs
- Ignored junctions `bin` -> `build-qa-native/bin` and `build-native` ->
  `build-qa-native` exist, because routes hard-code those CLI paths. Remove
  them only with `cmd /c rmdir`, never with `rm -rf`.
- The PowerShell tool's working directory drifts. Start every command with
  `Set-Location C:/Users/Henry/Documents/Research/evolver-gui-qa`. A `cmake -S .`
  run from `gui/` once created a stray `gui/build-qa-gui`, which was deleted.
- `python` in Git Bash hangs on the Store stub. Use `py -3` from PowerShell, or
  use the Edit tool.
- To compile a single object without relinking, run
  `mingw32-make <file>.cpp.obj` in `build-qa-gui/gui`.
- Registry menu items are named `action_<id>`. Theme actions are
  `themeScheme0..2` (System/Dark/Light). The workspace selector is the combo
  `workspaceMode` (Explore / Evolve, Editor, Design). Action forms are
  non-modal and use WA_DeleteOnClose.
- The engine is the merged 2.70a (ad8af94f), not 2.30c.

## Warnings
- A soft wind-down at 55% context ended this session early, so pace the
  output from long routes. Grep the checks files rather than dumping them.
- While a regression batch runs, never relink the GUI or run focus-dependent
  routes.

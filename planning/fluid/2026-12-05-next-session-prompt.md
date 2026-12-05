# Next session prompt: plan 2026-12-05 step 3 (and steps 1-2 native close-out)

Paste the block below into the next session.

```text
Continue planning/fluid/2026-12-05-design-mesh-implementation-plan.md on
claude/sleepy-mendel-tq3jau, starting at be97a44. Application source changes
are authorized for these steps. First read the repository instructions that
apply: root and directory AGENTS.md, CLAUDE.md, gui/ARCHITECTURE.md, and
planning/gui/STATUS.md. Then read the audit handoff
(planning/fluid/2026-12-04-design-mesh-audit-handoff.md) and the steps 1-2
evidence (planning/fluid/validation/2026-12-05-steps-1-2/README.md and
checks.txt).

Part A. Steps 1-2 native close-out. Do this only if the pinned Windows kit
is available: TDM-GCC 10.3 for the engine and CLI, Qt 6.8.3 with MinGW-w64
GCC 13.1.0 for the GUI. If it is not, say so and go on to Part B.
- Build the engine, CLI, GUI and gui-unit. Copy each changed exe into bin/
  and verify each copy with cmp.
- Run gui-unit. The new suites must pass: fluidCornerWetting,
  fluidResultsCorners, fluidSolveRecord and fluidSolveOutcome.
- Re-record the Windows baselines that steps 1-2 legitimately changed:
  generatorGradient exact template SHA256 for 09-13
  (gui/tests/test_generatorgradient.cpp), the SI fixture for 09 in
  fluidSiEmissionCompatibility (gui/tests/test_dimensionless.cpp), and the
  committed gui/fluid/templates/*.fe bytes. Before re-recording, confirm
  that the only differences are the blocks that gui/tests/legacyemission.h
  removes, the 09 body volconst rounding and the test author-ID numbering.
- Run the real-window --verify-* routes that are affected: templates,
  physics, Results, walls, multiphase and sweeps. Also run regressions.ps1.
- In Results on template 09 at 45/60/90 degrees, check that the corner
  wetting is in the engine energy. Check that an older 09 datafile shows
  outcome "unknown" plus the corner warning. Check that templates 10 and
  17 show the slow and limit outcomes with the numbers in checks.txt.

Part B. Step 3, guarded high-order statics (R0, R2, R5, R8). Follow the
plan's step 3 text and gate.
- Review and apply validation/mesh-audit/r0-r2-prototype.patch. Split the
  header/import change from the solver policy.
- Cover quadratic and Lagrange order, the authoring round-trip, keyword
  coverage, and engine loading without -q.
- Expose the polish as opt-in for eligible smooth models: two line-searched
  steps, then guarded Newton moves. Preserve the user's previous guard
  state, including on errors. On rejection, report it and restore the best
  validated coordinates. Verify design serialization with the flag absent
  and set.
- Keep triple-junction models (template 12) linear in the automatic route.
- Gap energy: restore the previous gap value rather than using k 0. Keep
  zero-vane and prism designs out of the automatic polish.
- Extend the step-2 solve record with a rejected-Newton stop reason.
  gui_converge_reason values 0-4 are in use. Add a new value, and teach
  Fluid::solveOutcome and the MCP results_get schema about it. Bump the
  catalog version per the evolver-mcp-upkeep skill.
- Gate: load high-order 05 and compare pressure, volume and energy with
  the audit's reference. Exercise a template 12 rejection and a template 17
  gap-energy exclusion. Unit counts should exceed the step-2 numbers with
  only the 28 known Linux float-format failures (or 0 on the pinned kit).
  Compare complete generator bytes on the pinned kit when it is available.

Also open: the second-order contact-angle estimator (R7). Validate it
against the audit's plane and sphere fits before extending it.

Keep solver defaults unchanged unless step 3 says otherwise. Run the CLI
smoke test (cmake -P scripts/smoke.cmake) and the affected datafiles.
Record commands, exact pass/fail counts, energy errors and residuals under
planning/fluid/validation/2026-12-05-step-3/, with a status note in the
plan and in planning/gui/STATUS.md. Keep raw logs and build trees out of
commits. Report the bin/ copy status. Commit and push only to
claude/sleepy-mendel-tq3jau. Do not open a PR.
```

## Context the prompt relies on

- **Linux without the kit.** A Qt 6.4 scratch build needs compatibility
  edits in a copy outside the repo: drop the `EXACT 6.8.3` pin and patch
  `gui/theme.cpp`, `gui/fluid/profiles.cpp`, `gui/mcp/tools_export.cpp`
  and `gui/authoring/sourceimport.cpp`. Run gui-unit from the source root,
  because the seed suites read repository files.
- **Steps 1-2 runtime names.** Corner terms live in the quantity
  `volconst` of `wetting_*` and `wetted_area_*`. `procedure
  fluid_corner_update` is attached with `on_assign_call`. Solve-record
  globals are `gui_converge_{reason,iterations,limit,tolerance,change,
  start,scale0,scale,energy,window}`. Report lines are `fluid_report
  corners N` and `fluid_report junction count/mean/min/max`.
- **Reference numbers (fluid_solve).**

  | Template | Stop | Energy |
  | --- | --- | --- |
  | 09 at 45° | limit, 2000/2000 | −0.579096094944 |
  | 10 | tolerance after 1592/2000 | 2.26083660666, junction mean 0.300728 |
  | 17 at 30° | limit | −3.683644874024 |
  | 17 at 75° | tolerance after 1328/2000 | 57.969437655315 |

# Next session prompt: plan 2026-12-05 steps 5 and 6

Paste the block below into the next session.

```text
Continue planning/fluid/2026-12-05-design-mesh-implementation-plan.md on
claude/wonderful-davinci-e9j1nm from 8e19b93, plus the handoff commit after it.
That branch is claude/sleepy-mendel-tq3jau (9755d47) with step 4 on top.
Application source changes are authorized for these steps.

Read first:
- the repository instructions: root and directory AGENTS.md, CLAUDE.md,
  gui/ARCHITECTURE.md, planning/gui/STATUS.md;
- the plan's steps 5 and 6;
- planning/fluid/validation/2026-12-05-step-4/README.md and checks.txt, for
  the conventions and baselines;
- planning/fluid/validation/2026-12-05-step-5-draft/README.md, which holds
  the unfinished step-5 work from the previous session.

Step 4 is closed on Linux:
- material-junction Checks (material_junction, material_spreading,
  material_marginal, material_unresolved);
- seed-sector measurement with a 15-degree warning;
- the coaxial Young-Laplace lens seed for template 10. It converges in one
  step to within 5.5e-5 of E = 1.98932801033 at R2; the stacked seed stalls
  13.7% high.

Do steps 5 and 6 in order, the same way as steps 3 and 4. Validate each
change before you alter generated schedules or template bytes. Commit and
push each step separately, with its evidence under
planning/fluid/validation/2026-12-05-step-N/. Run the full unit suite after
each step.

Step 5 (R4, R10, R11).
- Concus-Finn advisory.
  - Review step-5-draft/concus-finn.patch. It applies cleanly with git apply
    and has no tests yet.
  - The straight-wedge validation it depends on is done (draft README table):
    the margin's sign decides boundedness at 2-alpha = 90 and 60 degrees,
    margin 0 is marginal, and unequal angles with the same sum behave alike.
  - Add unit tests:
    - a box tank whose liquid wets two perpendicular walls at 30 degrees
      (below threshold) and 60 degrees (none);
    - the marginal case at 45 degrees;
    - a missing angle (no check);
    - a curved or smooth wall (excluded);
    - obstacles ignored.
  - Keep the check informational.
- Template 15 (R10, zero-vane tank).
  - The draft README shows the mesh is already degenerate after
    fluid_prepare(0.8). Area ratio reaches 1e6-5e10; chi stays 0.
  - 212 of 246 small facets lie wholly on the tank-wall contact sheet, not
    at the vanes. The run ended at iteration 400 on a zero-area facet.
  - Rerun step-5-draft/zv-trace.cmd. It needs `procedure`-safe guards for the
    division by zero in mstat.
  - On zv_collapse.dmp, test topology-preserving maintenance (u, V, a
    restricted t/w on wall-only edges). After each operation, measure chi,
    volume, the area/edge ratios and the contact membership.
  - Only then consider separating the energy and mesh tests in
    fluid_relax, or stalling on a zero scale.
- R4: accuracy-driven seeding. Match the target volume first, then compare
  energy at two levels. The lens seed starts 0.3-0.5% below its target
  volumes, which is a ready test case.

Step 6 (R3).
- In gui/fluid/generator.cpp, specialize the emitted methods for parameters
  that are genuinely fixed:
  - gravity_ facet_vector_integral, with the gx/gy/gz parameters and the
    Bond modulus;
  - gravity_wall edge integrals;
  - the tension_update_ facet_scalar_integral.
- Keep the general form when any of these is present: a sweep, a push or
  load ramp, an acceleration model, or a runtime parameter.
- Test the zero, axis-aligned and general-vector cases separately.
- Check every consumer of the quantity names (Results, reports, MCP
  results_get).
- On identical meshes, compare energy components, pressures and volume
  residuals before timing anything.
- Keep a general-form reference for each specialization.

Linux scratch build (no pinned kit in the cloud).
- Build gui-unit with Qt 6.4 from a git archive copy that has five
  compatibility edits:
  - drop `EXACT 6.8.3` in gui/CMakeLists.txt;
  - gui/theme.cpp returns Scheme::Light;
  - gui/authoring/sourceimport.cpp lines 603-604 use .sliced and
    .toByteArray().trimmed();
  - gui/fluid/profiles.cpp builds the message in a local QString;
  - gui/mcp/tools_export.cpp uses meta.value("engine_build").toString().
- Run gui-unit from the repository root with QT_QPA_PLATFORM=offscreen.
- The CLI is a GCC headless build into bin/.
- The step-4 Linux baseline is 11098 passed and 28 failed:
  generatorGradient 14, fluidSiEmissionCompatibility 13 and
  fluidZeroVaneEquivalence 1, all Linux float format.

Record commands, exact pass/fail counts, energy errors and residuals. Add a
status note to the plan and to planning/gui/STATUS.md. Keep raw logs and
build trees out of commits. Commit and push only to the session's designated
branch. Do not open a PR.

At the end, list the Windows-side checks that remain open:
- the pinned-kit rebuild;
- bin/ copies verified with cmp;
- the real-window --verify-* routes (templates, physics, results,
  multiphase, sweep, walls, channel);
- the regressions.ps1 matrix resume;
- the template byte and SHA256 refreshes: 10 for the lens seed, plus any
  step-6 templates;
- the installer hashes.
```

## Context the prompt relies on

- **Open from steps 3 and 4 (Windows only).**
  - Pinned TDM-GCC 10.3 and Qt 6.8.3/MinGW 13.1.0 rebuild; copy into
    `bin/` and verify with `cmp`. `bin/` was not refreshed in the cloud
    sessions.
  - Real-window routes:
    - `--verify-fluid-results` (Restore check_increase, R7 angles);
    - templates, physics, multiphase, sweep and walls (the new
      material-junction Info rows and the seed warning);
    - channel UI.
  - Resume the `regressions.ps1` matrix from the preserved logs.
  - Refresh template 10 bytes and its `generatorGradient` SHA256 and SI
    fixture.
  - Refresh the installer package hashes.
- **Gap energy.** Designs with gap energy (17) are not valid at quadratic or
  Lagrange order.
- **Lens seed scope.** The lens seed applies only to two unrotated,
  equal-radius, coaxially stacked Liquid Cylinders on one horizontal planar
  report wall, with gravity along -z or none, and a strict tension triangle.
  `study.lensSeed.why` names the reason for any fallback.

# Next session prompt: after plan 2026-12-05 step 6

Steps 1-6 of the plan are implemented on Linux. Step 6 (R3, D-255) is on
`claude/loving-goldberg-42vj92`. The plan's remaining work is the open R10
item (template 15), the R4 follow-up, the D-255 follow-ups and the
Windows-side checks. Paste the block below into the next session.

```text
Continue planning/fluid/2026-12-05-design-mesh-implementation-plan.md on
claude/loving-goldberg-42vj92, from the step-6 handoff commit. Application
source changes are authorized for the R10 work below.

Read first:
- the repository instructions: root and directory AGENTS.md, CLAUDE.md,
  gui/ARCHITECTURE.md, planning/gui/STATUS.md;
- the plan's status notes under steps 3-6;
- planning/fluid/validation/2026-12-05-step-5/README.md section 5b (template 15)
  and planning/fluid/validation/2026-12-05-step-6/README.md;
- D-205, D-206 and D-255 in planning/gui/DECISIONS.md;
- the audit handoff's R10 and R4 (planning/fluid/2026-12-04-design-mesh-audit-handoff.md).

Task: R10, template 15 (zero vane). The default solve is not at equilibrium:
- it ends at E 5.639 with the polish still falling;
- a normal-motion relax reaches E 5.574, but its audit flags vane contact.

1. Build a D-205/D-206 hand reference at fill 0.8 that decides between those
   two states, before any schedule change. State its tolerance and gates
   first.
2. Find the source of the free-surface sliver ring at the waist
   (ρ ≈ 0.19, z ≈ 0). Check the seed and fluid_setfill.
3. Make averaging effective there. `V` is a no-op because the global wall
   constraint is missing from the edge constraint maps.
4. Only then change the zerovanegen.cpp schedule or stopping test. Keep the
   runtime controls: fluid_rampbond and fluid_pushrelax change fluid_bond and
   fluid_ax/ay/az at run time, so template 15 stays in the general form
   (D-255).
Validate each change against the reference before changing template 15's
bytes. Its SHA256 and fixtures are refreshed on the pinned kit.

If time remains, R4: observable-based stopping (R2/R6) before seed volume
matching. Template 10's one-step convergence test leaves its geometry
seed-dependent at about 3e-4.

Linux scratch build (no pinned kit in the cloud): as in the step-5 and
step-6 READMEs.
- Qt 6.4.2 from apt.
- The five compatibility edits from ../mesh-audit/regen_driver.cpp.
- The scratch regen suite.
- Run QT_QPA_PLATFORM=offscreen from the copy's root.
- Headless GCC CLI into bin/.
The step-6 Linux baseline, with the scratch regen suite, is 332 suites,
11258 passed and 30 failed:
- generatorGradient 15;
- fluidSiEmissionCompatibility 14;
- fluidZeroVaneEquivalence 1.
These are Linux float format plus the step-6 byte changes. Template 04 now
fails its pins too, because its bytes changed in step 6.

Record commands, exact pass/fail counts, energy errors and residuals under
planning/fluid/validation/<date>-r10/. Add status notes to the plan and to
planning/gui/STATUS.md. Keep raw logs and build trees out of commits. Commit
and push only to the session's designated branch. Do not open a PR.

At the end, list the Windows-side checks that remain open (see below).
```

## Context the prompt relies on

- **Open Windows-side checks (steps 3-6).**
  - Pinned TDM-GCC 10.3 and Qt 6.8.3/MinGW 13.1.0 rebuild. Copy
    evolver-gui.exe, evolver-gui-unit.exe, evolver-engine.exe and evolver.exe
    into `bin/` and verify each with `cmp`. No cloud session has refreshed
    `bin/`. The Linux builds put only ignored ELF `bin/evolver` and
    `bin/evolver-engine` in the container.
  - Template bytes, `generatorGradient` SHA256 pins and SI emission fixtures:
    - template 10 for the step-4 lens seed;
    - templates 01-13 for step 6 (D-255);
    - 14-17 are unchanged.
    The Linux SI and SHA mismatches are float format and do not replace the
    kit's bytes.
  - Real-window routes:
    - `--verify-fluid-core`, whose runtime-edit fixture now declares
      `fm1_live` and so stays general;
    - `--verify-fluid-results` (Restore check_increase, R7 angles);
    - templates (the step-4 material-junction rows and seed warning, and the
      step-5 Concus-Finn rows, which no template shows);
    - physics, multiphase, sweep, walls, `--verify-fluid-gg`;
    - channel UI.
  - Resume the `regressions.ps1` matrix from the preserved logs.
  - Refresh the installer package hashes.
- **Open R10 work.** As in the prompt. Step-5 README 5b has the measurements:
  - `u` flips 3 edges;
  - no topology-preserving operation keeps the area ratio below 100;
  - unrestricted `t` drops a vane vertex, and `w` changes χ;
  - the longest zero-scale run is 40 iterations;
  - the energy test alone first passes on a stall 1.2% above the polish.
- **D-255 follow-ups (not urgent).**
  - The boundary-representation inline wall integrands and the
    information-only `pressure_height_*` still use the symbolic gravity field.
  - Templates 16 and 17 stay general because `th` is a runtime parameter.
    They gain 1.5-1.6× when a study fixes `th`.
  - A fixed design ignores prompt assignments of gx, gy, gz or a tension. The
    user guide and the fluid-statics guide say to declare a runtime parameter
    for that.
- **R4 follow-up.** Observable-based stopping (R2/R6) comes before seed volume
  matching.
- **Gap energy.** Designs with gap energy (17) are not valid at quadratic or
  Lagrange order.
- **Lens seed scope.** The lens seed applies only to two unrotated,
  equal-radius, coaxially stacked Liquid Cylinders on one horizontal planar
  report wall, with gravity along -z or none, and a strict tension triangle.
  `study.lensSeed.why` names the reason for any fallback.

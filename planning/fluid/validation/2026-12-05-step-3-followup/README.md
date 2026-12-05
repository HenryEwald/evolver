# Plan 2026-12-05 step 3 follow-up: evidence

This follow-up closes three open items of step 3 from the
[design mesh implementation plan](../../2026-12-05-design-mesh-implementation-plan.md),
started at efba20f6 on `claude/sleepy-mendel-tq3jau`. The run was on Linux
in a cloud container, with the same Qt 6.4 scratch build as
[step 3](../2026-12-05-step-3/README.md). The pinned Windows kit and the
real-window routes were not available. Exact numbers are in
[checks.txt](checks.txt).

## Lagrange mesh policy

The engine refuses mesh operations in the Lagrange model:

* refine raises ERROR 2199 (`trirevis.c`);
* vertex averaging raises ERROR 1379 (`veravg.c`);
* equiangulation skips the model.

`fluid_solve` always refines the contact edges, so a Lagrange solve
stopped even with zero requested refinement levels.

**Policy.** The generator's `applyLagrangeMeshPolicy` handles the Lagrange
order.

* It inserts the registered `model.quadratic` action before the first mesh
  operation of `fluid_solve`.
* It inserts `model.lagrange` with the design's order (2) after the last
  mesh operation.
* The final `go 40`, the convergence loop, the outcome record and the polish
  therefore all run at Lagrange order.
* A solve without mesh operations, such as 12 with zero refinements, is
  unchanged.
* Linear and quadratic files are unchanged byte for byte.
* Zero-vane and film studies take their own generators and are not covered.

**Before the schedule changed**, the policy was validated as follows.

* The conversions keep every coordinate and the energy. A quadratic →
  Lagrange → quadratic → Lagrange round trip changes nothing. On a solved
  Lagrange 05 the quadratic energy differs by 2.5e-16 relative, and the
  return trip by 0.
* Lagrange 05 at zero refinements gives the Windows scratch probe's energy
  and pressure to 15 digits: E is +1.41e-8 from the audit reference, against
  +1.40e-7 for quadratic.
* Six eligible templates (01, 02, 05, 06, 07, 13) and one refinement level
  on 05 complete with V = target, two accepted Newton steps and the guard
  restored.
* A second `fluid_solve` and dump/reload without `-q` reproduce the energy
  exactly.

**Accuracy is mixed.** Lagrange order 2 is closer to the reference than
quadratic on 02 and 05. It is further on 01, 06, 07 and 13; for example, the
07 pressure error is +4.3e-5 at Lagrange order against +2.5e-6 at quadratic.
The policy makes the Lagrange route work, but it is no reason to prefer
Lagrange over quadratic. Without the polish, the default Lagrange 05 study
reaches the 2000-step limit at +5.5e-4.

**Gap energy.** 17 converts and runs at Lagrange order, but its energy after
200 steps (+5.80) is far from the linear one (−3.65), and quadratic order
shows the same gap (+6.84). That is a separate finding, not caused by the
policy. Gap-energy designs stay out of the polish, and high-order gap energy
is not validated.

## Guard restoration after an interrupted polish

The engine side is unchanged: after a `kb_error` or a Stop,
`gui_polish_active` stays 1 until the next solve, polish or
`fluid_hessian_restore()` runs. What is new:

* The registered action `fluid.hessian_restore` runs
  `fluid_hessian_restore()`.
* Results shows **Restore check_increase** whenever the *published* state
  has `gui_polish_active` 1, with or without a report. Before, the warning
  appeared only in an explicit report, and every revision change cleared it.
* The button goes through `Shell::dispatch`, so History records it.
* The panel re-renders when the published flag changes.

The GUI never restores the guard on its own. That would be a command the
user did not ask for.

## R7 second-order contact angle in Results

`contactAngleCommand` is an explicit listing appended to `fluid_report()` in
the same redirected block. It follows the precedent of
`contactFoldCommand`, so generated datafiles and template bytes do not
change. The listing prints:

* vertices;
* edges, with the midpoint vertex when quadratic;
* each body's facets as oriented edge loops;
* per report wall, its contact edges and vertices, with the report's own
  wall normal evaluated by the engine at the chord midpoint or the vertex.

The GUI never evaluates an expression. The quadratic choice follows the
published `model_type`.

`parseContactAngles` rebuilds the `AngleMesh` and runs the R7 estimators.
`addContactAngles` then fills `PhysicalResults::Wall::secondOrder`:

* `fit` on linear meshes and `patch` on quadratic ones, with min, max and
  spread rows;
* plane and sphere walls only, which are the wall types validated against
  the audit;
* otherwise a reason it is unavailable, including for the Lagrange model.

**Where it appears.**

* Results updates through **Update report**.
* MCP `results_get` adds `angle2_method`, `angle2_mean`, `angle2_min`,
  `angle2_max` and `angle2_unavailable` to `walls`, in catalog 1.36.0.

**Check.** On the real engine after solve and polish, 01, 06 and 07 (linear)
and 07 (quadratic) reproduce the audit table and `angle_est.py` to four
decimals. On linear meshes the facet mean equals `fluid_report`'s mean to
every printed digit, which also checks the printed normals.

## Not done here

* Pinned Windows builds, complete generator bytes and `bin/` copies. No
  executable or template byte changes are expected from this follow-up,
  apart from rebuilt GUI, GUI unit and MCP executables.
* Every real-window route, including `--verify-fluid-results` for the new
  Results rows and button.
* Resuming the full matrix from the preserved logs.
* A verify route that drives Restore check_increase after a real
  interrupted polish.

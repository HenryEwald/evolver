# Design mesh and Results implementation plan

5 December 2026. Start on `claude/sleepy-mendel-tq3jau`. The audit contains
the measurements, reproduction commands and numerical references. Each
step below can ship separately. The first implementation session should
finish steps 1 and 2 before changing solver defaults. [Audit handoff](2026-12-04-design-mesh-audit-handoff.md)

## 1. Correct corner wetted area and energy

Start in the contact loop of `gui/fluid/generator.cpp` that emits
`wetting_` and `wetted_area_`. Reconstruct the oriented boundary of the
wetted face from the liquid, the contact loops and the shared fixed seam.
For a fully wetted circular cap rim, add its signed disk area to the
engine's area quantity and −σ cos θ times that area to the wetting
energy quantity. Use model units after scaling. A dry rim contributes
zero. Count a shared rim once per wetted face and liquid. Carry the
orientation through holes. Where a seam is partially wetted or moves,
mark the correction unresolved until the actual boundary arc is known.
Do not infer a whole disk from a wall pair merely touching.

Keep the correction in the generated model so command-line energies,
reports, Results and sweeps agree. Use the quantity `volconst` field for
constant offsets. Verify load, parameter edits, sweep and dump/reload
behavior. If the engine evaluates a coefficient only at load, arrange
runtime weighting of the area contribution before exposing the correction
for adjustable tensions and angles.

**Gate.** On the 09 seed, A changes from −1.568193583884 to
1.573399069706, ΔE is −π/√2 and ΔV is zero to 1e−10. At 60°, check
ΔE = −π/2 on identical coordinates. At 90°, area still changes and
wetting energy does not. Exercise reversed loop order, a dry rim and
an isolated disk drop. Compare the generated result with an independently
closed wetted cap. Review affected template bytes on the pinned kit.

**Status (5 December 2026).** Implemented with steps 1 and 2. The initial Linux unit and CLI gates passed. The pinned Windows kit has
now reproduced the corner-energy delta and solve records, and the Windows
fixtures and shipped template bytes have been refreshed.
[Linux evidence](validation/2026-12-05-steps-1-2/README.md) and
[Windows evidence](../gui/validation/2026-12-05-design-mesh-native/checks.txt).

## 2. Make Results show how the solve ended (R1, R6, R7)

Trace the generated convergence loop through `gui/fluid/results.cpp` and
`resultspanel.cpp`. Expose the engine's iteration count, cap, stop reason,
volume residual and available mesh/step diagnostics. Record an explicit
stop reason in generated output when the count alone is ambiguous. Old
datafiles lacking diagnostics should show that the outcome is unknown.
Preserve the engine as numerical authority and route model changes
through the shared dispatcher.

Use matched observations over a window: energy, contact radius or wetted
area, height or junction position, plus constraint residuals. Distinguish
a capped run, a collapsed step, a rejected Newton move and convergence
at a stated mesh tolerance. Separate warnings about mesh quality from
physical nonexistence. For angles, validate the second-order estimator
against the audit's plane and sphere fits before extending it to other
wall types. Show angle spread beside the mean.

**Gate.** Template 10 default must expose the slow stop at E = 2.26084
with ring z = 0.30073; the refined reference run gives 0.11625. Templates
09 and 17 hit the limit even though their later behavior differs. The
75° tube can have a zero step at a nearly stationary contact span.
Check the Results route with older generated files and current files.

**Status (5 December 2026).** Implemented; see the step 1 status above.
Step 3 added the rejected-Newton stop reason and validated the second-order
angle estimator (R7). The step 3 follow-up added it to Results.

## 3. Enable guarded high-order statics (R0, R2, R5, R8)

Review and apply the [prototype patch](validation/mesh-audit/r0-r2-prototype.patch)
in an implementation worktree. Split the header/import change from the
solver policy. Cover quadratic and Lagrange order, authoring round-trip,
keyword coverage, and actual engine loading without `-q`. For eligible
smooth models expose the polish as opt-in. Use two line-searched steps
and guarded Newton moves. Preserve the user's previous guard state,
including on errors. Report rejection and restore the best validated
coordinates. Verify design serialization with the flag absent and set.

Keep triple-junction models linear in the automatic route. Fixing only
the junction endpoints made the quadratic Newton step work on 12, but
pinning alters the problem. For gap energy, `k 0` changes engine state
where assigning `gap_constant := 0` does not. Restore the previous gap
value, relax and measure with the original energy before accepting any
experimental result. Keep zero-vane and prism designs outside the
automatic polish until individually validated.

**Gate.** Load high-order 05 and compare pressure, volume and energy with
the audit's reference. Exercise a 12 rejection and a 17 gap-energy
exclusion. Compare complete generator bytes on the pinned Windows kit.
The original prototype passed 10,760 checks, and the updated patch
passed 10,765 with the same fixture export enabled. All 28 historical
Linux failures also occur without the patch.

**Status (5 December 2026).** Implemented on Linux, with only partial
evidence; see [step 3 evidence](validation/2026-12-05-step-3/README.md).

* **R0.** The `everything_quantities` header covers the authoring round
  trip and `dump.c`. Quadratic and Lagrange designs load without `-q`.
* **Polish.** The guarded Hessian polish is opt-in through
  `study.hessian_polish`. It skips gap-energy, prism, zero-vane and film
  designs, and triple junctions at quadratic order.
* **Rejections.** A rejected Newton step is reported as
  `gui_converge_reason` 5 in Results and in MCP 1.35.0. The engine's guard
  restores the coordinates.
* **Gate results.**
  * 05 Q0 gives +1.40e-7 energy, +1.02e-7 pressure and a volume residual
    of 0.
  * 12 is rejected and restored at the seek energy.
  * 17 is excluded, and the guard is restored after a forced ERROR 1604.
* **R7.** The second-order angle estimators match `angle_est.py` and the
  audit table, and Results and `results_get` (catalog 1.36.0) show them for
  plane and sphere walls (follow-up below).
* **Windows.** The Windows high-order CLI and dump/reload probes and complete
  generator-byte comparison are recorded with the
  [Windows evidence](../gui/validation/2026-12-05-design-mesh-native/checks.txt).

**Follow-up (5 December 2026, Linux).** See the
[follow-up evidence](validation/2026-12-05-step-3-followup/README.md).

* **Lagrange.** A Lagrange `fluid_solve` converts to quadratic for its mesh
  operations and back before the final relaxation. The policy was validated
  on 01, 02, 05, 06, 07 and 13 before the schedule changed.
* **Guard.** Results offers Restore check_increase while an interrupted polish
  is pending.
* **R7.** Results shows the second-order contact angle.
* **Open.**
  * Pinned Windows rebuild, the affected real-window routes and the
    full-matrix resume.
  * Lagrange order 2 is not uniformly more accurate than quadratic.
  * Gap-energy designs at quadratic or Lagrange order disagree with linear
    (17).

## 4. Add material-junction diagnostics and improve the lens seed (R9)

Use `gui/fluid/designchecks.cpp` and its `DesignCheck` records for material
and topology diagnostics. Bind by phase identity and pairwise interface,
including ambient. For each phase i, compute Sᵢ = σⱼₖ − σᵢⱼ − σᵢₖ in
common units. Report complete spreading for positive Sᵢ and a marginal
case near zero within declared input precision. For a strict tension
triangle compute the three through-phase Neumann angles (handoff R9).
Report missing, nonfinite or nonpositive tensions as unresolved. Repeat
the check for sweep values that alter a tension.

Measure seed angles only where generated oriented geometry is available.
Project the three incident facet rays into the edge-normal plane and
sort by azimuth. Assign the intervening sector to the common phase.
Length-weight summaries, preserve reflex sectors and report extremes.
Flag mismatch against the chosen angular tolerance and report normalized
force imbalance. Keep the material check usable before geometry exists.
Add a coaxial three-interface Young–Laplace seed as a separate change
after the diagnostic works. Fall back to the existing seed when geometric
assumptions or root checks fail.

**Gate.** Equal tensions give 120° per phase. Test a triangle just inside,
at and beyond degeneracy. Template 10 has S_oil = −7.25 mN/m, with target
water/oil/air angles 161.34°/50.89°/147.77° and seed sectors
92.93°/92.93°/174.13°. Permuting IDs must preserve the phase labels.
Compare the new seed against E = 1.98932801033, volumes, ring and floor
geometry over two levels. The existing full ladder gives 1.989502184
then 1.989370169. Track iterations saved to reach comparable accuracy.

**Status (5 December 2026).** Implemented on Linux; see
[step 4 evidence](validation/2026-12-05-step-4/README.md).

* **Diagnostic.** `material_junction` (Info) and `material_spreading`,
  `material_marginal` and `material_unresolved` (Warnings), with sweep points.
  Seed sectors are measured after generation, and a seed more than 15° from
  Neumann adds a study warning. Every gate item passed, including the audit's
  92.93°/92.93°/174.13° and 0.405 on the stacked 10 seed.
* **Lens seed.** Template 10 is seeded on the solved coaxial lens with the
  same mesh. The solve reaches E 1.98958018 at R1 and 1.98938304 at R2
  (reference 1.98932801033) in one converge step, 6.7 s and 30 s. The stacked
  seed stops 13.7% high after 1592 steps (203 s) at R1 and 136 steps (105 s)
  at R2.
* **Open.** Template 10 bytes and its SHA256 on the pinned kit, and the
  real-window routes that show the new Checks rows.

## 5. Keep geometric warnings and mesh repairs evidence-based (R4, R10, R11)

A Concus–Finn advisory can report the margin θ₁ + θ₂ + 2α − 180° for a
known wetted seam with liquid-side opening 2α. Distinguish below-threshold
and marginal cases. Validate the warning on a straight wedge before enabling
it for curved seams. The 09 finite ring stalled at 45°, 50° and 60° with
Bo = 1; at Bo = 0 the 45° wall angles were 45.045–45.104°. Keep the warning
informational. Template 17 has a smooth wall and a finite 30° drop of
span about 1.961. Exclude smooth surfaces, dry corners and unidentified
phase-wall pairs from this check.

For mesh repairs, first identify the collapsing elements on 15 and
measure area/edge ratios, Euler characteristic, volume and contact
membership before and after each operation. The earlier unrestricted
weed changed topology. Test topology-preserving maintenance independently
before changing the zero-vane schedule. For accuracy-driven seeding,
match target volume first, then compare observables at two levels.

**Status (5 December 2026).** The advisory is implemented. The template 15
and R4 work is measured only, with no change; see
[step 5 evidence](validation/2026-12-05-step-5/README.md).

* **R11.** `concus_finn` and `concus_finn_marginal` are Info rows for straight
  seams between two planar wall faces with declared angles.
  * The margin's sign decided boundedness on the 60° and 90° wedges.
  * 80 unit checks: box-tank corner, unequal plates, a 60° tube corner,
    missing angles, obstacles, a dry corner, a curved wall, and all 17
    templates, none of which reports a row.
* **R10 (15).** The schedule is unchanged.
  * The collapse is a free-surface sliver ring at the waist (ρ ≈ 0.19, z ≈ 0),
    not the wall sheet. The draft counted every vertex as on the wall, because
    the wall constraint is global.
  * `V` moves no vertex on this model. `u` switches 3 edges.
  * No topology-preserving operation keeps the area ratio below 100.
    Unrestricted `t` drops a vane vertex, and `w` changes χ.
  * A zero-scale stop never fires: the longest zero run is 40 iterations.
  * The energy test alone first passes on a stall 1.2% above the polish.
  * Normal motion throughout reaches E 5.574, against the default's 5.639, but
    its audit flags vane contact.
  * Next: repair the waist ring at its source, make averaging effective, and
    decide between the two states with a hand reference.
* **R4.** Matching the lens seed's meshed volume to target worked (to 1e-11)
  but did not help: the same energy error, and worse R2 floor radius, ring
  height and P1. It was reverted. At about 3e-4, the solve's stopping test
  leaves the geometry seed-dependent, so observable-based stopping (R2/R6)
  comes before the rest of R4.

**Final status (5 December 2026, pinned Windows kit).** R11 is closed. R10
and R4 are decided, with these items deferred; see the
[Windows finalization evidence](../gui/validation/2026-12-06-design-mesh-final/README.md)
and its [R10 gates](../gui/validation/2026-12-06-design-mesh-final/r10-gates.txt).

* **R10 hand reference.** This is the D-205 model at fill 0.8 and Bo 0.3,
  with the template's schedule, the V25c shake and a 6000-step normal-motion
  relax.
  * The ring seed W4 (the template's seed) has no valid state at this fill.
    Two window crossings collapse at every stage (E 5.510, 5.445 and 5.437),
    and the energy keeps falling toward the two-window state.
  * W2 is valid at every stage, with E 5.42023, 5.41984 and 5.41985, and
    liquid z −0.030. That matches the accepted D-205 row (5.42001, −0.0289)
    to 0.004%.
  * So the template's 5.639 and 5.574 are both states of a collapsing ring,
    and neither is an equilibrium. The template already reports this: its
    seam audit fails with 2 or 3 collapsed windows.
* **Sliver ring source.** It forms in gomesh's `fluid_relax(600)`. After
  the three refinements the area ratio is 27. After the relax it is 5.1e5,
  with 19 slivers, all at the waist. The seed and `fluid_setfill` are not
  the cause: the seed gas volume already equals the fill-0.8 target.
* **Decision.** The zero-vane schedule and stopping test are unchanged
  (rule 2 of the gates), and template 15's bytes are unchanged.
* **Deferred: the seed.** Seeding W2 at high fill is a seed-policy change
  for the D-207 seed map, so it needs its own gates over the fill range. The
  zero-vane templates and sweeps also start from the ring at low fill.
* **Deferred: effective averaging.** Putting the global wall constraint in
  the edge maps, or projected raw averaging, would change template 15's
  bytes without making the ring state valid. It should follow the seed
  change.
* **R4 deferred.** Seed volume matching gave no benefit until stopping is
  observable-based (5c). That rule changes solver policy for every template,
  so it needs its own gates on 01-13 at two mesh levels. It is out of scope
  for this close-out, and the current one-step test stays.

## 6. Reduce step cost after physics gates pass (R3)

Specialize emitted gravity and tension methods for genuinely fixed
parameters. Keep runtime and swept parameters live. Test the zero,
axis-aligned and general-vector cases separately. On identical meshes
compare energy components, body pressures and volume residuals before
timing per-step cost. Keep a general-form reference for each specialization.

**Status (5 December 2026).** Implemented on Linux as D-257; see
[step 6 evidence](validation/2026-12-05-step-6/README.md).

* **Fixed designs** have no sweep, push, obstacle, gradient or both
  acceleration model, runtime parameter or variable wall offset. They emit:
  * numeric gravity components (one for an axis-aligned field, the factored
    `c*(lin)^2` for a general vector);
  * no gravity at zero Bond, and no wall correction that is identically zero;
  * no `tension_update_`/`update_tension_`.
* **General form** is unchanged for every other design. The film (14), zero vane (15)
  and the runtime-`th` templates (16, 17) keep it. Templates 01-13 change
  bytes.
* **Equivalence.** An independent script specialization of the shipped
  templates matched first. The generator pairs (spec against a runtime-parameter
  general reference, on identical meshes) are bit-identical for every axis and
  zero case, including the solved states. Tilted cases agree at the seed to
  ≤2.4e-15. After optimizing steps they agree within the general form's own
  one-ulp spread, and fixed-scale steps give identical energies.
* **Cost.** `g 20` on the solved mesh is 1.3-2.7× faster along an axis (median
  about 1.8×), 5.7-8.1× at zero Bond, and 1.1-1.3× for a general vector.
* **Open.** Pinned-kit refresh of the template 01-13 bytes, SHA256 pins and
  SI fixtures. The real-window routes. Specializing the boundary-representation
  wall integrands and `pressure_height`, and the runtime-`th` templates.

**Final status (5 December 2026, pinned Windows kit).** Closed; see the
[Windows finalization evidence](../gui/validation/2026-12-06-design-mesh-final/README.md).
Main took D-255 and D-256 for other work, so this decision is D-257. Windows
reproduces the step-6 pairs. Templates 01-13 are refreshed from the real
generator, and the only changes are D-257's blocks (plus the lens seed in 10).
On the same mesh, `fluid_solve` gives bit-identical results to the general
form. The pins and the SI cohort are refreshed. Still deferred, and not
needed for correctness: specializing the boundary-representation wall
integrands, `pressure_height` and the runtime-`th` templates (16, 17).

## Validation and delivery

Follow root and directory AGENTS.md, CLAUDE.md, GUI_PLAN.md and the current
GUI planning decisions. For changed Design-format keys, actions or MCP
behavior, follow the repository's Evolver MCP upkeep guidance. Run unit
logic plus the affected native real-window verification routes (templates,
physics, Results, walls, multiphase or sweeps as applicable). Run CLI
smoke and the affected datafiles. Use the pinned Windows toolchains for
native deliverables and verify each copy to bin/ with cmp. Keep raw logs
and build trees outside commits. Record commands, exact pass/fail counts,
energy errors and residuals. Push only the named branch, without a PR.

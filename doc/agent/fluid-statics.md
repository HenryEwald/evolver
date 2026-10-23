# Fluid statics with Evolver

## Intake before solving

Record the question and reference figure or equation; container geometry and
orientation; fluid/gas densities and surface tension; conserved volumes or fill;
contact angles and their phase convention; gravity, orbit and vehicle CM;
coefficient variant; initial topology; mesh and schedule; convergence criteria;
and the observable to compare. Distinguish source facts from assumptions. Refuse
unsupported geometry rather than replacing its physics without a recorded ruling.
For model construction, consult the checkout's `reference/collicott-guide/README.md`.

## Units and scales

An empty Design is dimensionless; older files and templates retain their stored
units. State the length scale, density contrast and surface tension. Orbit inputs
are SI, vehicle CM uses Design lengths, and field axes are directions. Inspect
`design_generate` scales and the emitted source before Apply. `scales_compute`
and `acceleration_compute` return labelled analytic references, not measured
simulation results. Keep model and SI units explicit in exported comparisons.

Uniform Bond is `delta_rho * acceleration * length^2 / sigma`. The radial
gradient reference is `3 * delta_rho * omega^2 * length^3 / (4 * sigma)`;
uniform-equivalent Bond at that distance is four times that reference. A Bond
number alone does not specify an entire nonuniform field.

## Acceleration and D-01

`set_acceleration` selects off, uniform, gradient or both. Gradient disables
uniform gravity; both includes it. Record orbit or angular rate, axis, vehicle
CM, `hydrostatic` or `published` coefficient, and radial or full tidal terms.
Hydrostatic is the default. The Veal project's D-01 tracks the published versus
hydrostatic coefficient discrepancy; Chapter 3 comparisons require both variants
with radial terms. Report both and the fixed G-GG2 slot-law evidence rather than
selecting whichever agrees with the thesis. Results identify current engine
coefficient/tidal settings; custom or unknown settings remain explicit.

Gradient energy includes free volumetric interfaces and supported wetted wall
integrals. Pinned closures include fixed energy terms. Curved walls require
contact-line refinement. Unsupported combinations can still be refused: in
particular, the zero-vane wetted-wall gradient path currently reports
`gravity gradient on wetted walls needs Task 27/28`. Keep that diagnostic as a
product follow-up; the task number in the message is not evidence of support.

## Solve and verify

Apply the generated source through the shared workspace, then run the named
solve schedule as a budgeted job. `results_get` and `moments_get` explicitly
report authoritative engine quantities with units and provenance. Missing or
stale cells are null. Use `precision: "full"` for engine decimal strings;
linked files retain full precision. First volume moments have SI units m^4,
volumes m^3 and centroids m; dimensionless results use 1. Do not read numerical
values from viewport floats or infer convergence from an image.

Fix known-solution tolerances before running, check volume/constraint residuals,
and refine until the requested observable stabilizes. Energy stopping alone does
not prove mesh convergence or physical stability. Perturbations and initial
topology can reveal alternate equilibria; retain their provenance and failures.
Replay each reported run with `replay_cli` in a fresh CLI at relative energy
`1e-12`. Analytic helpers and advisory voxel topology supplement this evidence.
Critical-fill brackets remain advisory; equal endpoints, nonmonotone probes and
unknown convergence cannot establish a physical bifurcation. Record discrepancies
and required human reviews using `evolver://guide/research`.

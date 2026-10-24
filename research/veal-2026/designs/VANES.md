# Chapter 3 vane geometry spike

The three vane drafts below were authored through Evolver MCP using existing
zero-vane features. They pass generator diagnostics, disposable validation,
live Apply and fresh CLI loading. These checks establish starting documents,
not equilibrium, mesh independence, critical fill or agreement with the thesis.

Sections 3.3–3.5 were read and Figures 3.9–3.14 inspected as page images
(pp. 43–47). The local source SHA-256 is
`358685ee5f87ab82e598fe98bef4cdb18732d7cbe34177bfe09226406947486c`.
The PDF and page images remain untracked. Published fills are references.

The four earlier documents are unchanged: `sphere-R0.1.fe`, `sphere-R4.5.fe`,
`sphere-R9.fe` and `capsule-R4.5.fe`. The capsule has a 2R barrel and
hemispherical ends (§3.3.4, p. 37/Fig. 3.4). Their preliminary seed/schedule
choices remain recorded in A-04/A-05.
Fresh MCP reads clarify that the capsule's `R*(1-0.5)^(1/3)` seed radius
does not establish a capsule liquid fill of 0.5 (A-15). Its intended campaign
fill must be set explicitly and verified in the engine. The four earlier
documents also retain coarse-mesh warnings; they are not certified meshes.

## New documents and source choices

| Document | Existing features | Source and explicit hypotheses |
| --- | --- | --- |
| [Simple vanes](capsule-R4.5-simple-vanes.fe) | DomedTank; one zero Plate group with four radial copies; annular fixed-volume Gas Extrude | §3.5.1, p. 44/Fig. 3.10 supplies 70% span. A-06 interprets this as 70% of full 4R length, centred: −1.4R to +1.4R. A-07 assumes radial material from the axis to R; the tank guard bounds portions beyond the caps. Exact tips, centering and radial reach are undimensioned. |
| [Full vanes](capsule-R4.5-full-vanes.fe) | DomedTank; four zero Plate copies with a polygonal curved outline; annular Gas Extrude | §3.5.2, pp. 44–45/Fig. 3.11 states an axial 0.1R inset and bottom radius 0.9R. A-08 uses a lower half-ellipse with radial semiaxis R and axial semiaxis 0.9R, a 2R barrel and an upper hemisphere. Tips are −1.9R and +2R. The ellipse interpretation is a hypothesis. |
| [Asymmetric horizontal vanes](capsule-R4.5-asymmetric-horizontal-vanes.fe) | DomedTank; two coaxial zero Plate groups with two opposite copies each, rotated 90° relative to one another; annular Gas Extrude | §3.5.3, pp. 46–47/Figs. 3.12–3.14 supplies unequal X-Z/Y-Z outlines. A-09 chooses widths 0.70R/0.45R; A-10 chooses axial cap semiaxes 0.70R, a 2R middle and axial centre −0.30R. Tips are −2R and +1.4R. These are qualitative choices, not calibrated dimensions. |

R is fixed at 4.5 m in these files. Curved radial half-profiles use 12 angular
chords per quarter-ellipse (A-11). They are polygons, not analytic arcs or
approved traces. The asymmetric groups give four distinct uniformly spaced
rays rather than repeating one profile. Vanes have zero thickness; tank
contact-angle inputs are zero.

The exact MCP operation lists are committed as authoring recipes:

- [Simple recipe](../data/inputs/task46-capsule-R4.5-simple-vanes-recipe.json)
- [Full recipe](../data/inputs/task46-capsule-R4.5-full-vanes-recipe.json)
- [Asymmetric recipe](../data/inputs/task46-capsule-R4.5-asymmetric-horizontal-vanes-recipe.json)

They use `update_fluid` for LOX/Gas, `update_sketch`/`add_sketch` for loops,
and feature operations for attachment. No campaign product code was patched.
Sketch coordinates are fixed numeric inputs in metres. Template parameters
are reference values; editing R or a reference parameter alone does not resize
the loops. Rebuild the loops from the recipe when changing their dimensions.

## Units, orientation and starting seeds

The zero-vane route uses dimensionless solver coordinates. Geometry is entered
in metres with length scale `RD = 4.5`, so one solver length unit is one tank
radius. LOX density 1141 kg/m³, gas density zero and tension 0.0132 N/m follow
A-01. The generated scale dictionary reports `L0 = 4.5` and `sigma0 = 1`.
Model outputs require this normalization before physical comparison. Loading
does not certify units, convergence or physical agreement.

All files use Earth at 320 km, CM at the tank centre, hydrostatic coefficient
and radial tidal terms as their base setup. The four non-vane files and the
vertical vanes use radial +z. The horizontal case keeps the tank on local +z
and uses radial +y, orbit normal +x (A-14). This follows the transverse
`gy`/`gz` convention in §3.3.5, p. 38, equivalent to rotating a horizontal
tank under a global +z field. X-Z/Y-Z labels above are tank-local. Both
coefficient variants remain mandatory for campaign results.

A-12 records the starting Gas seed: two regular octagons of radii 0.20R/0.10R,
height 0.02R and connected chain `keep=1111;open=1110`. The simple/full seeds
start at z = −1.95R and the asymmetric seed at +1.70R, beyond vane material.
These are admissible initial guesses, not published fills, centred equilibria
or demonstrated stable topologies. The generator computes initial fill from
the seed. Campaigns must set intended fills and test competing starts.

A-13 records initial mesh/schedule inputs: target length 0.2R, linear elements,
one refinement, 2000 iterations and energy-change tolerance 1e-7. No solve was
run. This tolerance is not a target acceptance tolerance.

## Capability evidence and limits

The earlier second-Plate rejection remains in D-05 and historical Task 46
evidence. Separate D-225 product work added polygon profiles, curved
approximations, unequal coaxial groups and MCP authoring. Its Stop prerequisite
was corrected and validated in `8208021c`, preserving the 100 ms gate. D-05
is resolved for capability; its original finding remains. This approves no
reconstructed geometry or scientific result.

Initial probes rejected disconnected kept sectors and rotations away from the
supported copy axis. The final inputs use a connected chain and transverse
field, without changing validation. All three have zero generator errors and
warnings, and pass disposable validation, live Apply and fresh CLI loading.
Calls and failed probes remain under the build tree; compact evidence lives
under `planning/agent/validation/mcp-task-46-resume/`.

Exact tips, offsets and curvature remain unverified because the figures give
no full dimensions or original datafiles. Geometry sensitivity, mesh
convergence, drainage searches, multi-start stability, both coefficients and
fresh CLI replay of every actual solve remain required. No trace overlay or
geometry review is approved.

`target_evaluate` was attempted for R3.1–R3.9. Each reports missing result
evidence; all targets remain `not_started`. No run-ledger entry or numerical
result was fabricated. Checkpoint D is not approved.

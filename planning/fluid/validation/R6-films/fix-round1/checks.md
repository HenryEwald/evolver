Fix round 1 addresses independent review findings I1-I4 from
`.sdd/redesign/task-55-review.md`, against fix BASE
`fe4858bdb0ce3656d4d04000d05ca4e9ab612e1d`.

I1: the separately authorized, single predeclared recovery strategy passes.
Local manual facts (`doc/catenoid.htm`, `doc/iterate.htm#conjugate gradient`,
`doc/toggle.htm#conj_grad`) and shipped `fe/cat.fe` gogo3 establish conjugate
gradients as an existing catenoid relaxation strategy. The geometry/scales,
original 2000-cap schedule and meshes are retained. After the original endpoint,
both models use Polak-Ribiere conjugate gradients, no remeshing, unchanged
absolute energy-change criterion 1e-10, cap 10000, minimum 20 steps.
`recovery-settings.txt` was recorded before the first recovery solve.
Complete read preflights compile both schedules and observation tails without
invoking them. No numerical core change or repeated tuning occurred.

| Recovered endpoint | Energy | Last change | Recovery steps | V/E/F/body counts | Ring residual (m) |
| --- | --- | --- | --- | --- | --- |
| Generated production Film | 6.5106141143025242 | 8.8404839004851965e-11 | 2259 | 4264/12584/8320/0 | 3.3306690738754696e-16 |
| Native `fe/cat.fe` reference | 6.5113592156938198 | 9.865264161135201e-11 | 2155 | 12480/37056/24576/0 | 1.1102230246251565e-16 |

Both converge without exhausting the declared cap. Relative energy difference
is 0.000114431006893264 (0.0114431006893264 percent), passing unchanged 0.005
(0.5 percent). Independent fresh CLI repeats start from each original file,
execute the complete original plus recovery schedule, and repeat all energies,
counts and residuals exactly. Relative replay errors are zero for **both**,
passing unchanged 1e-12. The generated original stage invokes production
`fluid_solve`. Native `check` reports no consistency problems. All processes
complete with exit zero and no stderr diagnostics. Mesh differences are
unchanged from the original gate and remain a comparison limitation.

Original and supplementary capped endpoints, timeouts and syntax failures
remain untouched in the parent evidence directory. Its original convergence
gate remains historically failed. This explicitly scoped recovery supersedes
that acceptance gap; no historical failure is reclassified as passing.
Replay does not repeat the already documented 20000-step plain supplementary
failure; the recovery schedule replaces that stage, as predeclared.

I2: finite chord endpoints are inserted into the actual exterior mesh topology
before contact assignment. The adjacent boundary triangle splits preserve its
orientation, and an inserted joint has one parameter tuple and stays fixed.
Regression reproduces the review's exact width-2/height-1, h=0.25 rectangle
with bottom-chain joint x=0.1 between grid samples. All rim edges are assigned;
no unsupported incomplete coverage is emitted for this case. Actual native
CLI fixed/sliding samples show 37 -> 148 contact vertices after two refinements,
zero unbound rim edges before and after evolution, joint fixed count 1 and
joint residual 8.3266726846886741e-17 m, exact area 2. Optional fixed rim-edge
counts remain 37 -> 148 for fixed curves and 0 -> 0 for sliding curves.

I3: geometry evaluates against the full document; only Film solids are emitted.
The Ghost Box face dependency is therefore retained while its geometry is
omitted from the film model. Unit and actual native load evidence confirm
area 2 and 91 vertices/234 edges/144 facets/zero bodies, identical film facet
count to the same sweep without the Ghost construction dependency.

I4: runtime parameters retain the existing volume-route declaration behavior:
numeric validated initial values are exported as PARAMETER declarations.
Static names in tolerance expressions are replaced by parenthesized validated
numbers; entirely static expressions emit their validated numeric result.
The mixed tolerance `eps+bias` emits declared runtime `eps=1e-10` and
`eps+(0)`. Native load plus actual production `fluid_solve` succeed and reproduce
the original capped endpoint, energy 6.5110195815771315, without undefined
symbols. Static named tolerance loads as literal 1e-10 with no declarations.
This named-tolerance regression does not claim its original capped solve
converges; recovered acceptance is measured separately above.

Meaningful new regressions first fail 2 pass/9 fail on the prior implementation,
then pass 11/11. The initial test build lacked a local forward declaration; its
compiler diagnostic is also retained. Final pinned GUI build and full CTest
pass: 82 suites/2598 checks, zero failures. Existing focused Film checks remain
24/24. Native TDM 10.3 engine/CLI build and smoke pass; cube energy is unchanged
6 -> 4.90465376266204. The recovery/regression/provenance checker passes 59/59.
All new product code remains below 600 lines: filmgen.cpp 443; tests 350.

Product diff check passes. Standard artifact-inclusive diff check continues to
fail on authentic captured CLI/build whitespace and generated EOF blank lines;
those raw artifacts are preserved and no whitespace policy exception is added.
No new JSON keys, format change, source/bridge/protocol/dependency or UI role
wiring change. No real-window or packaging gate is claimed for this scoped fix.

Final artifact-inclusive check against FIX_BASE: exit 2, 263 trailing-whitespace/EOF diagnostics. Scoped four-product-file check: exit 0. Raw output is retained at .sdd/redesign/task-55-fix1-artifact-diff-check.txt.

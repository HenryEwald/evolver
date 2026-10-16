# Ch. 13–16: Center of mass, capillary stability, critical wetting, Concus–Finn

Book pp. 131–149. Paraphrased notes. Book files `grav_cyl.fe`, `squareg.fe`,
`corner1.fe`, `corner2.fe` are not in this repository; `corner1.fe` and
`corner2.fe` are summarized in full below.

## Ch. 13 Center of mass (p. 131)

- r_cm = (1/(ρ_L V_L)) ∭_L ρ r dV; components are independent, so compute
  each one separately (z shown). For a wetting liquid in a tank, model the gas
  bubble: V_T = V_L + V_G. Uses: GN&C inputs, comparing topologies or
  asymmetry, checking analytic models. Mass center is not a default
  quantity. The chapter ends at an empty "13.1 Summary" heading (p. 132 is
  blank in the book). Method: see the Ch. 12 notes (`mzg`, M_z,L = M_z − M_z,G).

## Ch. 14 Capillary stability

- Goal: the critical Bond number B_cr separating stable and unstable
  solutions, found as **bounds from successive runs**, not computed directly.
  Precision costs compute time and patience.
- Nondimensional energy with σ = 1 (default face tension), density 1, and
  `GRAVITY_CONSTANT` = Bond number:
  Ẽ = Ã_FS − cos θ Ã_WS + Bo ∫ z̃² dÃ (Eq. 14.6).
- `grav_cyl.fe` = `good_cyl.fe` + gravity: body `1 1 volume (PI/10)` becomes
  `1 1 volume (PI/10) density 1`. `i` reports
  `Gravity is ON; gravitational constant 1.000000.`
- **Sign of Bond number**: determine by experiment. With `G` set 100, 20
  iterations: interface goes flat except near the contact line (stabilizing).
  With −100 the solution "explodes" in a few iterations (Fig. 14.1). So in
  this file negative `GRAVITY_CONSTANT` destabilizes (straw picking up soda).
- Procedure: evolve a stable state (θ = 30°: zero-g solution, refine contact
  line with `refine edge where on_constraint 1`, refine to ~1100 faces),
  `dump "gczero.dmp"`, then raise |Bo|.

### Three methods

1. **Compute to instability** (§14.1.1): `G` −0.5, `{vug;g10}10`, continue
   to −2.0 (taller interface); between −1 and −2.2 it explodes. Explosion =
   no stable static equilibrium; stop. Ctrl-C to break; may need several and
   can crash the console. Dump good states often (`d`).
   - Bisection: always run the average of the largest stable and smallest
     unstable Bond numbers; record results (recovery after instability is not
     possible).
   - Automated stepping by 0.05 with a blow-up detector:

     ```
     axialextent := max(vertex where not fixed, z)-min(vertex where not fixed, z);
     logit := {printf "%.4f %.0f %.4e\n", GRAVITY_CONSTANT, facet_count, axialextent};
     goodcase := 1;
     myloop := {while goodcase==1 do {GRAVITY_CONSTANT := GRAVITY_CONSTANT+0.05;g;
     {while goodcase==1 do vug;g200;if axialextent>10 then goodcase:=0}25;
     logit >> "mylog.txt"}};
     myloop
     ```

     (As printed; brace and loop structure is garbled in the scan; see
     ambiguities.)
2. **Eigenvalue** (§14.1.2): `vug; g200; eigenprobe 0` at a given Bond
   number; reports how many Hessian eigenvalues are below, equal to and above
   0. A negative eigenvalue on a well-evolved state signals instability.
   `ritz(0,5)` gives the first five eigenvalues. Faster, especially with
   flat walls or explicit (higher-order) gap energies (`squareg.fe`).
   Caution: a tiny negative eigenvalue (≈ −1e−6 with the next one at 0.01)
   can be finite-precision noise, not instability. Not usable with `convex`
   walls (Ch. 10).
3. **Perturbation** (§14.1.3): push the converged surface and see whether it
   returns. Best perturbation mimics the least stable mode, e.g. tilt along
   the longest dimension normal to gravity:
   `perty := {set vertex where not fixed z z+0.01*y}` (`not fixed` leaves the
   outline alone). Keep the amplitude small (linear stability).

### One volume, two interfaces (§14.2)

- Slobozhanin's result: a fixed liquid volume with two separate interfaces
  is less stable than with one. Example: a liquid-filled cube with one or two
  holes of radius `rd` at y = ±`dd` in the bottom face (gravity −z, bottom at
  z = 0, so V from facets to z = 0 is 0 and default volume and gravity work).
- §14.2 ends there in the printed book (p. 136); the two-hole cube is posed
  but not worked.
- Fig. 14.2 (p. 137): critical Bond number for all horizontal rectangular
  cylinders, from Manning and Collicott (*Microfluidics and Nanofluidics*
  19(5), 2015). Only the caption is printed; the plot is absent.

### Higher-order modes (§14.3)

- Symmetry planes can suppress the most unstable (odd) modes, so a half or
  quarter model reports a higher critical Bond number for the same physical
  case. An axisymmetric model of a circular tube is much more stable than the
  3-D model because 3-D mode shapes cannot exist in it.

### Summary (§14.4)

- Stability limits come from a series of runs; this is a linear stability
  analysis. Validation against classical capillary-stability results:
  Collicott and Weislogel, *AIAA J.* 42, 2004 (ref. 23).
- Symmetry planes and 2-D models can remove the most unstable modes: useful,
  or a rude surprise later.
- Eigenvalue testing saves time but rarely removes all imprecision
  (floating-point limits).

### Exercises (§14.5, candidate gates)

1. Square cylinder, 45° < θ < 135°: five models (full square, two halves of
   which one uses the diagonal as a symmetry plane, two quarters). Compare
   how much each half or quarter raises the critical Bond number, and why.
2. Rectangular cylinder, 45° < θ < 135°: how the critical Bond number depends
   on the short and long sides (one file suffices).
3. Manning, Collicott and Finn (*J. Fluid Mech.* 682, 2011) give existence
   criteria for a semi-infinite plug in a horizontal cylinder (different from
   stability). Compute the critical Bond number for a rectangular cylinder
   with gravity normal to the axis and parallel to one side, and check points
   on Fig. 14.2. Hints: model the interface, not the semi-infinite fluid
   volume; with the cylinder axis on z, default volume works but horizontal
   gravity needs a `quantity`.

## Ch. 15 Critical wetting (square cylinder)

- Concus–Finn: in a corner of interior half-angle α, a liquid with
  θ < π/2 − α has no bounded meniscus; liquid wicks up the corner without
  limit. Square cylinder (α = 45°): θ_crit = 45°. Circular cylinder: none.
  Chernousko (Russian, a year earlier) reached the same result by a different
  route.
- Critical wetting is about existence of a free-surface form, not stability,
  but the computing workflow is similar.
- Surface Evolver has been calibrated against critical-wetting analysis, drop
  towers and the 2006–2007 ISS Capillary Fluids Experiment (Vane Gap).
- **No special code is needed**; critical behavior emerges from free and
  wetted surface energies alone.

### `corner1.fe` (works; Collicott, April 2000)

Quarter of a square tube, side 2 (walls x = 1, y = 1; symmetry planes x = 0,
y = 0); zero gravity, default volume with volume 0 relative to z = 0; flat
square initial face (split into 4 triangles at load). Wetted strips
dA = z dy (Fig. 15.2):

```
PARAMETER Cang = 60
#define cosca (-cos(Cang*pi/180))
constraint 1 // wetting a wall
formula x = 1
energy:
e1: 0
e2: -z*cosca
e3: 0
constraint 2 // wetting a wall
formula y = 1
energy:
e1: z*cosca
e2: 0
e3: 0
constraint 3 nonnegative
formula: x*(1-x) = 0
constraint 4 nonnegative
formula: y*(1-y) = 0
constraint 5 // on symmetry plane
formula: x = 0
constraint 6 // on symmetry plane
formula: y = 0
vertex
1 0 0 0 constraint 5 6
2 0 1 0 constraint 5 2
3 1 1 0 constraint 1 2
4 1 0 0 constraint 1 6
5 0 0 0 fixed // outline
6 0 1 0 fixed // outline
7 1 0 0 fixed // outline
edge
1 1 2 constraint 5 4
2 2 3 constraint 2 3
3 3 4 constraint 1 4
4 4 1 constraint 6 3
5 5 6 fixed bare no_refine color blue // outline
6 5 7 fixed bare no_refine color red // outline
face
1 -4 -3 -2 -1 constraint 3 4
body
1 1 volume 0
read
ah := histogram(face where not fixed, area)
lh := histogram(edge where not fixed, length)
vug := {{V 3; u 3; g3}3;}
re := {refine edge where on_constraint 1 or on_constraint 2}
```

Symmetry planes (constraints 5, 6) carry no wetting energy: 90° walls.
Vertex 3 is the corner contact-line vertex.

### Running it

- θ = 60°: `r;r;re;vug;g50;U;vug;g50;r;{vug;g50}5`. Converges nicely.
- θ = 46° (`A`): `refine edge where not fixed and length > 0.1;vug;g10010`;
  monitor `printf "%f.4\n",vertex[3].z` or `list vertex[3]`; corner height
  levels off near z ≈ 0.9.
- θ = 44°: `g500` then `lh` shows edge lengths 0.027–2.54 (two orders):
  convergence slows. Repeat refine/`vug;g10010` and watch vertex 3 rise
  without bound.
- Logging sweep:
  `myout := {printf "%.1f %.0f %.6e\n", Cang, facet_count, vertex[3].z} >> "corner1.log"`
  and `{Cang:=Cang-1;g;{vug;g200}5;myout}15`.
- **Discrete models give an upper bound on θ_crit**: the faceted surface has a
  slightly lower critical angle than the continuum. More faces and more
  iterations approach 45°.
- Teaching sequence near critical: θ = 45.1°, ~300 faces (`r;r;r;re`),
  `vug;g2005` ×~5, `U`, repeat; corner z ≈ 1.008. Then θ = 44.9°: the corner
  vertex stalls near z ≈ 1.15 with scale factor 0; `lh`/`ah` show ~9 orders
  of magnitude in edge length (grid broken); fix with
  `refine edge where not fixed and length > 0.08; vug; g10020`, check again
  whether the height still grows.
- Plan for finite precision from the start of any critical-wetting project.
- Reproduced on 2026-10-15 with `build-native/bin/evolver.exe` and the
  listing above, after the θ = 60° command sequence (vertex 3 at z = 0.4069,
  E = 0.91108). At θ = 46° with `{refine edge where not fixed and length >
  0.1;vug;g1000}3` and then `{vug;g1000}3`, z₃ = 0.8953 both times
  (bounded). At θ = 44° with the same commands, z₃ = 6.83 and then 9.02
  (unbounded).

### `corner2.fe` (fails)

- Same geometry, wetted area as horizontal strips dA = y dz (Fig. 15.3):
  constraint 1 `e3: y*cosca`, constraint 2 `e3: -x*cosca`.
- Loads without error but "behaves badly" after `r;r;re` and iteration.
  Cause: the strips cannot account for wetted area across the meniscus fall
  below z = 0, from edge to edge at a given height; the integrand fails
  Green's theorem on the wall. **The integrand must be valid for any
  contact-line shape the solution may take**, not only the initial one.
  Relevant check for generated wall integrals in this repository.

### Exercises (useful gates)

- Plot corner height vs θ; is it symmetric about 90°?
- Add gravity −z; how does the critical angle move?
- Derive θ_crit = 45° for a square cylinder of side L; show no critical angle
  for a circular cylinder of radius R.

## Ch. 16 Modified Concus–Finn analysis

- The chapter is empty in the printed book: title page only (p. 149),
  p. 150 blank. No content to catalogue.

## Ambiguities in the scan

- Ch. 13 stops at the "13.1 Summary" heading; book p. 132 is blank, so the
  printed book has no summary text. Book pp. 138 and 150 are blank.
- Fig. 14.2 has a caption but no plot in the printed book.
- `myloop` is printed with an inner
  `{while goodcase==1 do vug;g200;if axialextent>10 then goodcase:=0}25;`
  that is not valid as a repeat block; intent is "iterate, stop when the
  axial extent exceeds 10, log". Rewrite before use.
- `printf "%f.4\n"` in the book looks like a typo for `"%.4f\n"`.

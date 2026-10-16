# Ch. 4: Wetting and energy (contact-angle constraint integrals)

Book pp. 43–57. Paraphrased notes.

## Core idea

Surface Evolver has no contact-angle boundary condition. You assign surface
energy densities; the angle results. For wetted (or dry) wall area that is
**not** faceted, put a **constraint energy** line integral on the contact-line
edges. The vector `e = (e1, e2, e3)` in the constraint's `energy:` block is
integrated along each edge on that constraint: E = ∫ e · ds. By Green's/Stokes'
theorem this equals a wall-area integral. This is the mechanism behind
`fe/mound.fe` constraint 1 and behind the fluid modeler's contact-line
integrals (MD-1, `gui/fluid/wallfields.cpp`).

## `mound.fe` worked numbers (§4.2)

- At load, contact line edges 1–4 bound the unit square in z = 0. With
  `e1 = -WALLT*y` (WALLT = −cos θ in the demo), only the top edge (edge 3,
  y = 1, ds = −dx i) contributes, giving E_wet = −cos θ × (wetted area 1).
- Geometric view (Fig. 4.2): ∫ e·ds over the loop is the area as a sum of
  vertical strips dA = y dx (Green's theorem). Leftward-running edges add,
  rightward-running edges subtract.
- Hands-on check with book file `mound_notable.fe` (mound without table-top
  faces; edges 13–16 are `bare no_refine color blue`):
  `A` then `1 0` (θ = 0) → `i` shows E = 4 = 5 (free area) − 1 (wetted).
  `set vertex y y*2 where not fixed` → E = 6 = 8 − 2.
  θ = 60° → E = 7; θ = 90° → E = 8 (wetted term vanishes); θ = 120° → E = 9.
  These are exact, iteration-free checks of a wetting integrand.
  Reproduced on 2026-10-15 with `build-native/bin/evolver.exe` on
  `fe/mound.fe` with face 7 deleted and edges 13–16 made `bare`, setting
  `angle` and running `recalc`: at load E = 4.0, 4.5, 5.0, 5.5 for θ = 0°,
  60°, 90°, 120°; after the y stretch E = 6, 7, 8, 9.
- §4.4 Shift invariance: in `e1` you may replace `y` by `(y - ya)` for any
  constant `ya`; the closed-loop integral is unchanged.
- §4.5 Derive `e` from differential-area strips (easier and verifiable with
  Green's theorem) rather than vector calculus. The vector is not unique.
  The V-plate and corner-wetting chapters show the pitfalls.

## Wet or dry area? (§4.6)

- Energy of the zero-Bond state: E = σ_dry A_dry + σ_wet A_wet + σ A.
  With A_T = A_dry + A_wet fixed (a given tank), E = σ cos θ A_dry + σ A +
  σ_wet A_T. So modeling dry area instead of wet area only adds the constant
  σ_wet A_T. Energies are comparable only for the same tank and same angle.
- §4.6.1 **Symmetry plane** = wall at 90° contact angle with no wall energy
  term (cos 90° = 0). Demo: delete the energy integrands from `mound.fe`, set
  θ = 90° and zero gravity → hemisphere for any volume.
- §4.7 **Zero contact angle** pitfall: σ_dry = σ, so a free-surface facet lying
  on the wall costs the same as dry wall. Nothing drives the film off the
  wall; contact line stalls and zig-zags. Book's fix: "blow up a bubble" —
  facet the dry wall as free surface of the enclosed gas so the system drives
  smoothly to the minimum, accepting some ugliness.

## Example: liquid in an interior cube corner, `cubevert.fe` (§4.8)

- Three wall planes x = 0, y = 0, z = 0 as constraints 1–3 with
  `PARAMETER CANG = 90`. Integrands as printed (cos = `cos(CANG*pi/180)`):
  - x = 0: `e1: 0`, `e2: cos*z`, `e3: 0`
  - y = 0: `e1: -cos*z`, `e2: 0`, `e3: 0`
  - z = 0: `e1: cos*y*0.5`, `e2: -cos*x*0.5`, `e3: 0` (symmetric split of the
    strip area)
  The printed listing labels the y = 0 constraint as `constraint 1`; it must be
  `constraint 2` (book typo). Signs depend on the contact-line edge
  orientation in the datafile.
- Geometry: axes drawn as `fixed bare no_refine` colored edges (outline only,
  no wall faces); three contact-line vertices at 0.5 on each axis-plane pair,
  one triangular face, body `volume 0.3 density 0`.
- Default volume and gravity methods work because the walls through the origin
  are normal to z = 0 or are z = 0. Gravity is off via `density 0`.
- Evolve: `r; r; r; vug; g50` (64 faces), then refine contact-line edges
  (`refine edge where on_constraint 1`, then 2, 3) because extra contact-line
  vertices help convergence (they have only two degrees of freedom), `U`
  (conjugate gradient), refine faces, `{vug; g100}10`.
- Analytic check: the solution is a spherical shell piece. A sphere of radius R
  cut by a plane at distance h meets it at cos θ = h/R everywhere, so three
  orthogonal planes at the same h give a constant angle on all three. For
  roughly 45° < θ < 135° the solution stays a spherical piece; at 90° it is a
  sphere octant; the cap flips from convex to concave across a planar case.
- Max liquid volume in one corner of a side-2 cube before it touches liquid in
  neighbouring corners: increase volume with `b`, iterate (`vug; g200`) and
  monitor `printf "%f\n", max(vertex where not fixed, x)`.

## Viewing transforms (§4.8.1)

- `transforms on` / `transforms off` toggle display copies.
- `view_transform_generators n` in the datafile followed by n 4×4 homogeneous
  matrices; translation goes in the last column. Corner example: reflect y and
  translate 2 (`0 -1 0 2` row), similarly x (`-1 0 0 2`) and z
  (`0 0 -1 2`); then `transform_expr "abc"` displays all eight corners.
- Display only: `v` still reports volume 0.3 and `c` the original face count.
  A `.dmp` can be edited to add view generators after a run (keep an unedited
  copy).

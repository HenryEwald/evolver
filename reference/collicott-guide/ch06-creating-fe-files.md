# Ch. 6: Creating `.fe` files (workflow, folded plate, `#define` vs `PARAMETER`)

Book pp. 69–83. Paraphrased notes. Template file: see
[appendices.md](appendices.md) (`skeleton.fe`).

## Editor hygiene

- Save as plain US-ASCII text. A BOM or non-ASCII header gives, at line 1:
  `ERROR 3658: Illegal character`. (Same failure this repository hits when
  PowerShell pipes add a BOM.)

## Design workflow (§6.1–6.2)

1. Draw the geometry large on paper. Draw the **outline** first: label
   vertices, draw arrows for edge direction, label edges with underscored
   numerals (e.g. `_1`).
2. List constraints in words first ("C1: wetting the +y plate",
   "C3 nonneg: +y space", …); formulas later. Table 6.1 style notes:
   parameters, defines, constraints, counts of outline/fluid vertices, edges,
   faces, bodies.
3. Add the initial fluid vertices and edges; fewer is simpler to debug.
   Contact-line edges must run consistently around the contact line
   (either sense works).
4. Add faces with consistent orientation (outward normals by the right-hand
   rule). An edge shared by two faces appears `+e` in one and `-e` in the
   other (Fig. 6.5: faces `1: 3 -4 -5`, `2: 2 1 -3`).
5. Surface Evolver cannot know inside from outside; it only integrates what
   you define. Consistency is the author's job.
- The outline is not physics (it can even be wrong) but is invaluable for
  debugging and communicating. Make outline edges
  `fixed bare no_refine color blue`.

## Worked example: drop on a folded plate, zero-g

- Plates fold about the z axis: x = y tan(far) for y ≥ 0 and
  x = −y tan(far) for y ≤ 0, `#define far (fang*pi/180)`, `fang 10`,
  `PARAMETER Cang = 60`, `GRAVITY_CONSTANT 0` (one way to turn off gravity),
  `#define Lout 2` for outline size.
- Constraints: 1 wet +y plate `y*tan(far) - x = 0`; 2 wet −y plate
  `y*tan(far) + x = 0`; 3 `nonnegative` `y = 0` (stay in +y half); 4
  `nonnegative` `(-y) = 0`; 5 `nonnegative` `x = 0` (x > 0 side); 6 `x = 0`
  plane.
- Wetting integrand from strips dA = s dz with s the distance along the plate
  from the fold to the contact line, s = y cos(far) + x sin(far):
  `e1: 0`, `e2: 0`, `e3: cos(Cang*pi/180)*(y*cos(far) + x*sin(far))` on both
  plates as printed.
- Initial mesh: 6 outline vertices at ±Lout, contact-line vertices 7 (0,0,1)
  and 9 (0,0,−1) on constraints 1 2, 8 (sin far, cos far, 0) on 1 3,
  10 (sin far, −cos far, 0) on 2 4, free-surface vertex 11 (1,0,0) on
  constraint 5. Edges 8–11 contact line (`color red`), 12–15 free surface,
  4 faces, 1 body.
- Results: Fig. 6.7 θ = 90° gives a near-hemispherical drop; Fig. 6.8 θ = 30°
  gives a flat spread drop (10° fold each side).

## `#define` versus `PARAMETER` (§6.2.1)

- `PARAMETER` creates a variable that persists into the session and dump
  files; change it while iterating (e.g. contact angle). Only `PARAMETER`
  values are visible to commands.
- `#define` is a text substitution at load and is lost afterwards.
  Always parenthesize the right-hand side. Good for repeated subexpressions,
  e.g. `#define xb (1+tau*cos(phi))`.
- Demo: load `mound.fe`, `dump "temp.dmp"`. The dump has
  `PARAMETER angle = 90` but `WALLT` is gone; constraint 1 reads
  `E1: -(-cos(angle*pi/180)*y)`. Mnemonic: "PARAMETERS persist, defines are
  destroyed".
- The dump also shows `CONSTRAINT_TOLERANCE: 1e-012` and the `VIEW_MATRIX`.

## Curved outlines (§6.2.2)

- Give curved outline geometry its own constraint, separate from the fluid
  constraint, even for the same wall:
  - shared constraints with wetting or content integrands can add energy or
    volume on outline edges unless they are `bare`;
  - separate constraints let you select outline and fluid elements
    independently.
- Example: ellipse outline `formula: 1-((x/aa)^2+(y/bb)^2) = 0` as
  constraint 3, then `{refine edge where on_constraint 3;}5` turns 4 edges
  into 128. Put it after the `read` section.

## Ambiguity in the scan

- The prose for the wetting strip uses `vang` (the sketch label) while the code
  uses `far`/`fang`. Both are the fold angle. Both plates are printed with the
  same `e3` sign; the true sign depends on contact-line edge direction (book
  Ch. 7 discusses this). Verify at load (see Ch. 7 notes).

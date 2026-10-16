# Ch. 10–11: Curved walls (gap energy) and nonnegative constraints

Book pp. 107–116. Paraphrased notes. Book files `bad_cyl.fe`, `good_cyl.fe`,
`mygap_cyl.fe` are not in this repository; `fe/tankex.fe` is Brakke's
vector-calculus version of the same gap correction.

## Ch. 10 Curved walls

### Problem (`bad_cyl.fe`)

- Straight edges between contact-line vertices on a cylinder wall leave a gap
  between edge and wall. Missing: free-surface area in the gap and the gap's
  volume (and its gravity). Symptom: wall vertices bunch together in pairs
  and the free surface shrinks toward zero while volume is held by rising
  vertices.

### Fix 1: `convex` attribute (§10.1)

- `constraint 1 convex` adds Brakke's **gap energy** (approximates the
  missing area). The gap constant is set with `k` (e.g. `k 5`; default
  `k 1`); a larger constant resists bunching more. `convex` is a confirmed
  datafile keyword (`src/datafile.lex`).
- Good enough for many cases and for early debugging.
- **Limitation**: the author says `convex` prevents use of `eigenprobe 0`,
  `hessian` and similar second-order commands. Use Fix 2 for stability work.

### Contact angle on a cylinder wall (§10.2, `good_cyl.fe`)

- Wetted strip measured up from z = 0: dA = z ds with ds = R dφ,
  φ = atan(y/x), giving dA = (y z / R) dx − (x z / R) dy (Eq. 10.8).
  Integrands are Cartesian components, not curvilinear.

  ```
  #define tankwalleqn rt^2 - (x^2 + y^2) = 0
  constraint 1 convex // cylinder wall
  formula: tankwalleqn
  energy:
  e1:  cos(Cang*PI/180)*z*y/rt
  e2: -cos(Cang*PI/180)*z*x/rt
  e3: 0
  ```

- Keep `rt` in the integrand even when rt = 1, or a later diameter change
  silently breaks wetted area.
- Practice: a separate constraint (3) for outline vertices/edges of the same
  wall; one `#define` for the wall equation used by all three constraints.

### Fix 2: explicit gap integrals, no `convex` (§10.3, `mygap_cyl.fe`)

- Gap between chord and arc: circular-sector area minus triangle (center,
  ds). Add the missing free-surface area to the constraint `energy` and the
  gap prism (that area × height z above z = 0) to `content`:

  ```
  constraint 1 // cylinder wall for fluids
  formula: tankwalleqn
  energy:
  e1:  cos(Cang*PI/180)*z*y/rt + 0.5*(-rt^2*y/(x^2+y^2) + y)
  e2: -cos(Cang*PI/180)*z*x/rt + 0.5*( rt^2*x/(x^2+y^2) - x)
  e3: 0
  content:
  c1: 0.5*z*(-rt^2*y/(x^2+y^2) + y)
  c2: 0.5*z*( rt^2*x/(x^2+y^2) - x)
  c3: 0
  ```

  x² + y² = rt² holds only at edge end points; the correction integrates the
  difference along the chord.
- Gravity g = (gx, gy, gz) for the cylinder case:
  - free surface: `quantity mygravity energy method facet_vector_integral`
    with `q3: gx*x*z + gy*y*z + 0.5*gz*z^2`;
  - gap: `quantity gapgravity energy method edge_vector_integral` with
    `q1: 0.5*z*((gx*x + gy*y + 0.5*gz*z)*(-rt^2*y/(x^2+y^2)+y))`,
    `q2: 0.5*z*((gx*x + gy*y + 0.5*gz*z)*(rt^2*x/(x^2+y^2)-x))`, `q3: 0`.
- An edge integral like `gapgravity` can also live in the constraint's
  `energy`; a facet integral like `mygravity` cannot.
- The author believes this is the geometric equivalent of Brakke's
  `tankex.fe` analysis (that example lives in the PostScript/PDF manual, not
  the HTML manual).
- Relevance here: the fluid modeler's wall fields (MD-1) represent wetting,
  omitted-face volume and gravity as contact-line integrals. These formulas
  are an independent derivation to cross-check against for cylinder walls.

## Ch. 11 Nonnegative constraints

- `constraint n nonnegative` with `formula: LHS = RHS` enforces
  LHS − RHS ≥ 0. Example: stay above the table top, `formula: z = 0`.
- Debugging rules:
  1. Write the inequality as `LHS = 0`.
  2. If the RHS is non-zero, parenthesize it: `7 - (x + 3.14159) = 0` matches
     `7 = x + 3.14159`; `7 - x + 3.14159 = 0` does not.
  3. Use `nonnegative` only; mixing in `nonpositive` invites sign mistakes.
- Inside a sphere of radius RD centered at (0,0,2):
  `formula: RD^2 - (x^2+y^2+(z-2)^2) = 0` (squares are cheaper than square
  roots).
- **Constraint count per vertex is limited by the space dimension** (Brakke's
  manual), so "inside a box" cannot be six one-sided constraints. Use one
  two-sided "between" constraint per direction via a product:

  ```
  constraint 6 nonnegative // between x = -aa and x = aa
  formula: (x+aa)*(aa-x) = 0
  constraint 7 nonnegative // between y = -bb and y = bb
  formula: (y+bb)*(bb-y) = 0
  ```

  Variants: within ±aa of x = dd, `aa - abs(x - dd) = 0`; between 0° and 60°,
  `pi/6 - abs(atan2(y,x) - pi/6) = 0`. Use two-letter names (`aa`, `bb`)
  because single letters clash with built-ins.
- Exercises: the July 2006 ISS Vane Gap vessel was a 4:3 elliptic cylinder
  with flat ends (major axis y, base z = 0, top z = L); write the pair of
  nonnegative constraints that keep free vertices inside it.

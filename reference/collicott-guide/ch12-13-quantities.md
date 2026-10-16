# Ch. 12–13: Quantities (mass center, propellant distribution, combined methods)

Book pp. 117–131. Paraphrased notes. Book file `sphere_mi.fe` (Collicott,
Feb 2021) is summarized below; it is not in this repository.

## Three quantity types

- `energy`: added to the total energy that is minimized.
- `fixed`: held at a target by a Lagrange multiplier (volume is the common
  case). Change the target live: `myvol.target := 2`,
  `myvol.target := myvol.target*2`, `myvol.target *= 2`.
- `info_only`: tracked and reported, no effect on the solution (mass center,
  radius of gyration, …).
- The manual lists ~120 methods; the book uses `facet_vector_integral`,
  `edge_vector_integral` and constraint `energy`/`content` integrals.
- Typo trap: `vector_integrand` (not "integral") on the second line; check
  these two words first when a quantity gives a syntax error.

## Volume as a quantity (`cubevol.fe` exercise)

```
quantity myvol fixed=1 method facet_vector_integral global
vector_integrand:
q1: 0
q2: 0
q3: z
```

Put it above `vertex`, delete `volume 1` from the body (turns off the default
volume), load, check with `Q`, then `r; r; g50`: same result as `cube.fe`.
`global` applies the method to every facet; otherwise name the quantity on
each face.

## Mass center (§12.1)

- z_cm,L = M_z,L / V_L with M_z = ∭ z dV; density cancels. A gravity energy
  would be an `energy` quantity, not `info_only`.
- For a closed vessel: M_z,L = M_z (vessel, constant; choose the origin so it
  is 0) − M_z,G. So compute the gas moment and post-process:
  z_cm,L = (M_z − M_z,G)/V_L.
- Gas bubble moment (fully faceted bubble, e.g. zero contact angle where dry
  wall costs the same as free surface, so a faceted bubble may touch walls):

  ```
  quantity mzg info_only method facet_vector_integral
  vector_integrand:
  q1: 0
  q2: 0
  q3: 0.5*z^2
  ```

  or equivalently `q2: y*z`, `q3: 0`. Quantity definitions are not unique.

## Propellant distribution (§12.2)

- "How much gas is above z = zctr?" One global quantity with a sign trick,
  no per-face bookkeeping:

  ```
  quantity tophalf info_only method facet_vector_integral global
  vector_integrand:
  q1: 0
  q2: 0
  q3: 0.5*((z-zctr)+abs(z-zctr))
  ```

  Above zctr the bracket is 2(z − zctr); below it is 0. Generalizes to any
  band (per inch of tank length, angular sectors). Prefer re-running with the
  diagnostic built into the datafile over adding it afterwards.

## Combining methods (§12.3): partially filled sphere in zero-g

- Analytic reference: NASA SP-106 Fig. 11.14 (reproduced as book Fig. 12.1):
  contact-line height L1/R and free-surface center height L2/R versus liquid
  fill fraction for θ = 20°…160°.
- Neither default volume nor `symmetric_content` is right for all fills and
  angles. Volume = facet pyramids to the sphere center (`fvol`) + spherical
  sector bounded by the contact line (`evol`), summed in one quantity:

  ```
  #define RD 1
  #define spheqn RD^2-(x^2+y^2+z^2) = 0
  constraint 1 // sphere outline only
  formula: spheqn
  constraint 2 convex // contact line
  formula: spheqn
  energy:
  e1:  cos(CANG*PI/180)*RD*(z+RD)*y/(x^2+y^2)
  e2: -cos(CANG*PI/180)*RD*(z+RD)*x/(x^2+y^2)
  e3: 0
  constraint 3 nonnegative // inside sphere
  formula: spheqn
  method_instance fvol method facet_vector_integral
  vector_integrand:
  q1: (x/3)
  q2: (y/3)
  q3: (z/3)
  method_instance evol method edge_vector_integral
  vector_integrand:
  q1: -(RD+z)*(RD^2/3)*y/(x^2+y^2)
  q2:  (RD+z)*(RD^2/3)*x/(x^2+y^2)
  q3: 0
  quantity myvol fixed = 2*PI/3 method fvol method evol
  ```

  - `evol`: dV = (R³/3)(1 + z/R) dθ (Eq. 12.14).
  - Wetted cap area: dA = R²(1 + cos φ) dθ = R(R + z) dθ (Eq. 12.15).
  - Mesh: 6 outline vertices at ±RD on the axes (constraint 1, fixed),
    4 contact-line vertices at (±RD,0,0), (0,±RD,0) on constraint 2, 12
    outline edges `constraint 1 fixed bare no_refine color blue`, contact-line
    edges `constraint 2 evol`, one face `1 13 14 15 16 constraint 3 fvol`,
    body `1 1 density 0` (no volume: defaults off, zero gravity).
  - `read`: `{refine edge where on_constraint 1}5;`, `lh`, `ah`, `vug`.
- `method_instance` + multi-method `quantity` works for `info_only` too.
  Energies need no combining; all energies are summed anyway.

### Verification (§12.3.1)

- θ = 90° at half volume gives a flat interface: a weak test, because any
  error multiplied by cos θ vanishes. Test other angles too.
- Sweep fill 1%–99% in 1% steps (2%–98% for θ = 20° and 160°, which do not
  converge at the extremes without a spherical gap-constant formula); shift
  the origin to the tank bottom for plotting. Result (book Fig. 12.3) matches
  SP-106 throughout. **Strong candidate physics gate** for spherical-tank
  templates: compare L1/R and L2/R to the analytic curves.

## Ambiguities in the scan

- The prose version of `fvol` says `face_vector_integral`; the listing says
  `facet_vector_integral` (the engine name).
- Constraint 2 `e1`/`e2` signs differ between the prose (p. 125: e1 negative)
  and the listing (p. 126: e1 positive); the prose also writes `(RD+Z)`. The
  correct sign depends on contact-line edge direction; the listing is the run
  file.
- The prose `myvol` target is `2*PI*RD^3/3`; the listing uses `2*PI/3`
  (equal for RD = 1).

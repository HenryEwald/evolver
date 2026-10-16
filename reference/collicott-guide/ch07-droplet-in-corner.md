# Ch. 7: Droplet in a corner (V-plate with gravity; custom volume and gravity)

Book pp. 85–93. Book file: `veeplate_grav.fe` (Collicott, April 2007; not in
this repository). Paraphrased notes; the datafile structure is summarized
below.

## Problem

Same folded plate as Ch. 6 but rotated so gravity is −z and the drop sits in
the V: plates z = |y| tan(vang). Three tasks:

1. Volume: the default z-prism counts the "extra" wedge between the plates and
   z = 0 (Fig. 7.1). Options: (a) `SYMMETRIC_CONTENT` (pyramid from the
   origin to each facet; works here for volume but not for gravity),
   (b) a `content:` integral on the contact-line constraint to subtract the
   wedge, (c) a fixed volume `quantity` with the defaults turned off.
2. Gravity: the default fails for the same reason; write an energy quantity.
3. Wetting: a contact-line energy integral on each plate.

## Content integral (task 1b)

- Under contact-line arc dx the wedge is a triangle of base y and height
  z = y tan(vang): dV = ½ y² tan(vang) dx (Eq. 7.1), so it goes in `c1`.
- Prose form: `c1: -0.5*y^2*tan(vang*pi/180)`. Listing form:
  `c1: 0.5*y*z` (equal on the plate since z = y tan(vang); the sign flips with
  edge direction).
- **Sign rule**: content and energy line integrals change sign with the
  direction of the contact-line edges. If unsure, reload with the sign flipped
  and check whether the volume at load goes up or down; or multiply an
  integrand by `*0` to see its effect. A small sign table helps.
- Energy integrals add to total energy; content integrals add to body volume.

## Wetting (task 3)

- Strip from the fold to the contact line: dA = (y cos(vang) + z sin(vang)) dx
  (Eq. 7.2), so on the +y plate
  `e1: -cos(Cang*pi/180)*(y*cos(vang*pi/180) + z*sin(vang*pi/180))`,
  and on the −y plate `e1: cos(Cang*pi/180)*(-y*cos(vang*pi/180) + z*sin(vang*pi/180))`.

## Gravity (task 2)

- Liquid column under a free-surface point has height z_H = z − y tan(vang)
  and center z_cm = ½(z + y tan(vang)): dE = ρ g ½ (z − y tan)(z + y tan) dA_z
  (Eq. 7.3). Nondimensional:

  ```
  quantity vgrav energy method facet_vector_integral
  vector_integrand:
  q1: 0
  q2: 0
  q3: Bond*0.5*(z-y*tan(vang*pi/180))*(z+y*tan(vang*pi/180))
  ```

  It is attached to each free-surface face by name (`1 -8 12 -13 vgrav`), not
  `global`. Default gravity is turned off with `density 0` on the body (or
  `GRAVITY_CONSTANT 0`).
- The integrand is even in y, so one quantity covers both plates.

## `veeplate_grav.fe` structure

- `PARAMETER Bond = 1`, `PARAMETER Cang = 60`, `#define vang 20`,
  `#define Lout 2`.
- Constraints: 1 `z - y*tan(vang*pi/180) = 0` with energy and content;
  2 `z + y*tan(vang*pi/180) = 0` with energy and content (`c1: 0.5*y*z`);
  3 `nonnegative` `y = 0`; 4 `nonnegative` `-y = 0`;
  5 `nonnegative` `z - abs(y)*tan(vang*pi/180) = 0` (stay above the plates).
- Outline vertices 1–6 at (±Lout, 0 or ±Lout, …) fixed; interface vertices
  7 (−1,0,0) and 9 (1,0,0) on constraints 1 2 (the fold line), 8
  (0, cos, sin) on 1 3, 10 (0, −cos, sin) on 2 4, 11 (0,0,1) on 5.
- Edges 1–7 outline (`fixed bare no_refine color blue`), 8–11 contact line,
  12–15 free surface on constraint 5; faces `1 -8 12 -13 vgrav`,
  `2 -9 13 -14 vgrav`, `3 -10 14 -15 vgrav`, `4 -11 15 -12 vgrav`;
  body `1 1 2 3 4 volume 1 density 0`.
- `read` section: `ah`, `lh` histograms, `vug`, and
  `re := {refine edge where on_constraint 1 or on_constraint 2}`.

## Physics caveat

- Critical wetting (Concus–Finn): in a wedge of half-angle α a drop with
  θ < π/2 − α wicks indefinitely along the fold. Restrict first runs to
  vang < θ < π/2 − vang (vang is the plate tilt, so the half-angle is
  90° − vang).

## Exercises worth reusing as checks

- Correct the default gravity with an `energy` integrand on the contact-line
  constraint (analogous to the content correction).
- Derive a gravity method geometrically analogous to `SYMMETRIC_CONTENT`.
- Different contact angle on each plate.

## Ambiguities in the scan

- Prose names the method `face_vector_integral`; the engine method is
  `facet_vector_integral` (`src/quantity.c`). The listing uses the correct
  name.
- The listing writes `Q3:` (capital) for the vgrav integrand; the lexer is
  case-insensitive for these keywords.

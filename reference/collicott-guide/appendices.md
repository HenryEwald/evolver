# Appendices A–E: template, constants, defaults, time savers, 2-D integration

Book pp. 175–187. Paraphrased notes; `skeleton.fe` reproduced because it is a
short template.

## A. `skeleton.fe` (Collicott, March 2007)

A starting template, not a loadable model (loading it gives errors).

```
// skeleton.fe
PARAMETER CANG=90 // Contact angle, degrees
#define ( )       // RHS of defines always in parenthesis
constraint        // example constraint
formula: = 0      // RHS always zero.
constraint nonnegative // example constraint
formula: = 0
constraint        // example constraint with energy integrand
formula: = 0
energy:
e1:
e2:
e3:
quantity dog fixed = 1.0 method facet_vector_integral
vector_integrand:
q1:
q2:
q3:
vertices
1 fixed // outline vertex
edge
1 1 2 fixed bare no_refine color blue // outline edge
face
1
body
1 1 volume 1
read
ah := histogram(face where not fixed, area)
lh := histogram(edge where not fixed, length)
vug := {{V 3; u 3; g3}3;}
```

## B. Quantities (units and constants)

Table of units (mm, cm, m, in, ft, mi, s) and useful numbers: g₀ = 9.81 m/s²
(32.17 ft/s²); Earth radius 6373 km; nautical mile 1852 m; G = 6.674e−11
m³/(kg s²); μ_Earth = 3.99e5 km³/s²; Earth rotation 7.272e−5 s⁻¹; Moon
radius 1737 km, mass 7.346e22 kg, G·M_Moon = 4.90e3 km³/s². The book points
to NIST for authoritative values. (Book p. 178 is blank.)

## C. Defaults (Table C.1)

| Default | Value / behaviour | How to change |
|---|---|---|
| Volume computation | ∬ z k·n dA, i.e. measured down to z = 0 | `SYMMETRIC_CONTENT`, or own quantity with no body `volume` |
| Volume constraint | none | `volume v` in the body; without a volume or pressure target, minimization collapses the body |
| Initial geometry volume | may be wrong | first `g` rescales toward the target (may miss it because of constraints) |
| Body density | 1 (`density 1`) | `density 0` turns gravity off for that body |
| Facet tension | 1 (`tension 1`) | `tension 0` on every face turns off surface energy |
| Gravity | constant 1 along −z, multiplied by density | `gravity_constant 0` (as in `mound.fe`) or `G` |
| Units | none | user keeps units consistent |
| Initial polygons | an N-gon face gets a centroid vertex and N triangles | `cube.fe` squares become four 45-45-90 triangles |

## D. Saving your time

### Preventing hours of debugging

1. Draw large; use the Ch. 9 labeling protocol.
2. Separate constraints for outline and fluid elements.
3. Load and debug the outline and its constraints before adding fluid.
4. If dimensional, comment units on every `#define`, `PARAMETER`, quantity.
5. Use all `nonnegative` (or all `nonpositive`), never a mix.
6. A confined region = nonnegative product of two terms.
7. Parenthesize every `#define` body.
8. Zero right-hand side in nonnegative constraints.
9. If the RHS is non-zero, parenthesize both sides.
10. An `s` command after `read` needs its final `x` on the same line.
11. Use `atan2(y,x)`, not `atan(y/x)`.
12. Remember the branch cut at y = 0, x < 0 for arctangents.
13. Spiky contact-line corners usually mean inconsistent wetted-area
    definitions where two constraints meet: check signs and continuity.
14. Log files for automated runs.

### Speeding up evolution

1. `vug` to even out facet sizes.
2. `lh`; refine long fluid edges, e.g.
   `refine edge where not fixed and length > 3.5; vug`.
3. Brakke's advice: `t` before and after `w`.
4. `ah`; refine the largest faces, e.g. `refine face where area > 2.7; vug`.
5. Keep contact-line edges at or below the average edge length.

### Output commands

- `printf "max z =%.9f\n", max(vertex where not fixed, z)`
- `printf "(nx, ny, nz) = (%.9f, %.9f, %.9f)\n", face[1].x, face[1].y, face[1].z`

## E. Integration of 2-D surfaces (shooting method)

- Pre-Surface-Evolver approach for planar y = f(x) or axisymmetric r = f(z)
  surfaces. **Parameterize by arc length s** (x(s), y(s)): derivatives stay
  in [−1, 1]; switching between dy/dx and dx/dy fails.
- Pressure jump: uniform gravity (p_L − p_G) = (p₀ − p_G) − ρgy; solid-body
  spin ω adds ½ρω²r². Set equal to Young–Laplace σ(k₁ + k₂).
- Axisymmetric (book example: Gravity Probe-B helium dewar; Brakke's
  `ringblob.fe` is the zero-g spinning model, not in this repository):
  k₂ = z′/r, k₁ = φ′ with φ = arctan(z′/r′); using r′² + z′² = 1,
  k₁ = −r″/z′ = z″/r′. With p_G − p_L = ρω²r²/2 + ρgz:
  r″ = −z′(ρω²r²/2 + ρgz − z′/r), z″ = r′(ρω²r²/2 + ρgz − z′/r).
- Boundary conditions at the post contact line (zero contact angle): r(0) =
  r₀, r′(0) = 0, z(0) = 0, z′(0) = 1; the unknown second derivative (via the
  pressure q₀) is the shooting parameter. Predictor–corrector or circular-arc
  stepping with small dφ works well.
- Use: independent check of Surface Evolver solutions for axisymmetric cases
  (pressure/curvature route, not energy).
- Exercises: axisymmetric sessile drop shape; contact angle from volume and
  height; Jeff Allen's analytic small-angle drop height (ref. 37) as a check;
  1-g Gravity Probe-B bubble wrapping (annular bubble between post and plate
  underside, Fig. E.3); spinning liquid with a small bubble; ring tensiometer
  (Fig. E.4) and its contact-angle dependence.

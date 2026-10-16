# Ch. 5: Volume and gravity (default methods, mesh vs reality)

Book pp. 59–68. Paraphrased notes.

## Default volume method (§5.1)

- `facet_volume` (default) and `symmetric_content` both integrate a vector
  field over facets (divergence theorem); they differ in the field.
- Default: V = Σ_facets ∬ (z k) · n dA. Each facet contributes the triangular
  prism between the facet and its projection on z = 0. So the default
  **measures volume down to the z = 0 plane**.
- Same thing as an explicit fixed quantity (turn off the default by not giving
  a body volume):

  ```
  quantity def_vol fixed = 62 method facet_vector_integral global
  vector_integrand:
  q1: 0
  q2: 0
  q3: z
  ```

- When the default works: the volume is fully enclosed by facets (`cube.fe`),
  or it is bounded by z = 0 plus facets (`mound.fe`, where z = 0 is the wetted
  wall). Walls whose normals are perpendicular to k (vertical walls) also
  bound correctly (quarter-mound sketch, Fig. 5.2).
- When it fails: liquid on a folded or cylindrical wall (Fig. 5.3). The prism
  below the wall down to z = 0 is counted as liquid. Then write your own
  volume quantity (Ch. 7 example) or use `symmetric_content`.
- Tip: sketch the dV for one facet first, then check that contiguous facets
  fill the liquid volume.

## Default gravity method (§5.2)

- Mass dM = ρ z dA (n·k); raising it to its center z/2 costs
  dW = ½ ρ g z² (n·k) dA. Same prism as the volume method, same validity.
- Nondimensional equivalent (BOND = Bond number):

  ```
  quantity def_grav energy method facet_vector_integral global
  vector_integrand:
  q1: 0
  q2: 0
  q3: 0.5*BOND*z^2
  ```

- Gravity along y while the default (z-prism) volume still holds:
  `q3: BOND*y*z` (exercise: show this, and write the equivalent with `q2`).
- Dimensional runs need acceleration × density in place of BOND.

## Mesh versus reality (§5.3)

- Vertices generally do not lie on the true surface and flat facets cut
  through it (circle vs equal-area triangle; sphere vs equal-volume
  tetrahedron, area 17.72 vs 4π).
- Quantitative example: 120° sessile drop on a flat plate in zero-g, unit
  radius cap, volume ≈ 3.534, analytic contact-line diameter √3 ≈ 1.732.
  With 16,384 faces after ~20,000 iterations: vertex radii lie within
  1 … 1.0002 of the exact sphere (slightly outside), contact-line vertices sit
  slightly outside the exact circle, and the tilt of faces with an edge on the
  contact line is 119.0°–119.8° (within 1° of 120°).
  Good reference case for a spherical-cap physics gate.
- **Do not judge contact angle by eye**; print quantities. Face normal (not
  unit) component: `printf "%f\n", face[34].z`; unit z component:
  `printf "%f\n", face[34].z/sqrt(face[34].x^2+face[34].y^2+face[34].z^2)`.
- Face tilt at the contact line approximates θ, but θ is an energy result. At
  a pinning edge or corner the faces can sit at another angle.
- Exercises: rebuild the sphere/tetrahedron and cap/coarse-mesh figures
  entirely in Surface Evolver (second body of equal volume, centroid control).

# Collicott guide: candidate physics gates and product gaps

This file maps the book's worked cases to this repository. It is a backlog,
not a plan. Before turning a candidate into a gate, rebuild the book's model
and run it in the real engine (`bin/evolver` or `evolver-engine`). Fix the
tolerance at the first run, as the fluid modeler's physics-gate policy
requires (CLAUDE.md, "Physics gates").

## Candidate physics gates (known answers)

| Case | Book | Reference answer | Fluid modeler link |
|---|---|---|---|
| Wetting-integrand arithmetic on `mound.fe` without the table top | Ch. 4 §4.2 | Exact at load with no iteration: E = 4, 6, 7, 8, 9 for the listed θ and stretches | Unit check for generated wall integrals (`wallfields.cpp`) |
| Sessile drop at 120°, zero-g | Ch. 5 §5.3 | Cap radius 1, V ≈ 3.534, contact-line diameter √3. Face tilt at the contact line 119.0–119.8° at 16k faces | Template `01-sessile-drop.fe` |
| Interior cube corner | Ch. 4 §4.8 | Spherical piece for roughly 45° < θ < 135°; octant at 90° | Corner primitives; symmetry planes |
| Partially filled sphere, zero-g | Ch. 12 §12.3 | NASA SP-106 Fig. 11.14: L1/R and L2/R vs fill fraction, θ = 20–160° | Spherical tanks, `13-spline-tank.fe`; best gate for tank fill sweeps |
| Critical wetting, square cylinder | Ch. 15 | θ_crit = 45°: bounded at 46°, unbounded at 44°. A discrete model gives an upper bound. Circular cylinder: none | Interior corners of any extruded profile |
| Capillary rise | Ch. 3 §3.4.2 | h/R = 2 cos θ / B | Tube meniscus gate |
| Capillary stability of a straw (`grav_cyl.fe`) | Ch. 14 | Explodes between Bo = −1 and −2.2 at θ = 30° (sign depends on the file) | Results stability check (`eigenprobe`/`ritz` in `resultspanel.cpp`) |
| Capsule-tank bubble, zero contact angle | Ch. 19 | Sphere of radius rt has V = 4π rt³/3; dry patches appear once it contacts the wall | `09-tank-ring.fe`, propellant-tank plan |
| Axisymmetric shooting solution | App. E | ODEs E.10–E.11 | Independent check for axisymmetric templates (drops, bridges) |

## Techniques the book documents that the product may lack

I checked these with only a quick `rg` over `gui/fluid/`. Confirm each one
before acting on it.

- **Critical-wetting sweep.** The book steps the contact angle down, logs
  `vertex[3].z` and watches for unbounded rise. `gui/fluid` has no
  Concus–Finn or critical-wetting workflow. This could become a Study sweep
  with a divergence detector.
- **Critical Bond-number search.** The book uses bisection, or stepping with
  an axial-extent blow-up check. Results already runs `eigenprobe`/`ritz`.
  The sweep with an instability stop and the perturbation test (`perty`) may
  be missing.
- **Gravity-gradient energy** (Ch. 18). Not present.
- **Mass-center and banded fill diagnostics** (`tophalf` sign trick, gas
  moment `mzg`). Check whether `fluid_report` already publishes these.
- **Vane PMDs** (Ch. 19). Template15 now generates zero-thickness radial
  constraint vanes with annular and connected starting shapes. ZV1 validates
  specified homework states; unresolved fills, vertical pushes and a complete
  mesh study remain gaps. Keep the historical `fe/vanetank*.fe` consumers until
  their explicit migration.
- **Two-interface stability** (Slobozhanin, Ch. 14 §14.2). The book poses
  the two-hole cube but does not work it.
- **Critical Bond number for horizontal rectangular cylinders** (Ch. 14
  §14.5, Manning and Collicott 2015). This would be a known-answer gate, but
  the book prints no plot for Fig. 14.2, so the reference data has to come
  from the paper.
- **Symmetry-plane mode suppression** (§14.3). Half and quarter models can
  hide the most unstable mode. A stability check on a symmetric model should
  warn about this.

## Pitfalls to encode as checks or warnings

Zero-vane implementation evidence: [accepted Phase A reference](../../planning/fluid/validation/PT2-ring-phaseA-V25-results.md),
[ZV1 numerical gate](../../planning/fluid/validation/ZV1.txt), and
[template 15 workflow](../../gui/user-guide.html#fluid-zero-vanes).
These do not close unresolved fills, vertical-push coverage or mesh independence.
The source PDF must never be committed.

- Default volume and gravity are measured down to z = 0. They are wrong for
  liquid on folded or curved walls (Ch. 5, Ch. 7).
- The sign of a contact-line `energy` or `content` integrand follows the edge
  direction. Verify it at load by checking the volume change (Ch. 7).
- A wall integrand must be valid for every contact-line shape the solution
  can reach. `corner2.fe` fails Green's theorem below z = 0 (Ch. 15).
- With θ = 0, dry wall and free surface cost the same energy. Model the gas
  as a faceted bubble (Ch. 4 §4.7, Ch. 19).
- The `convex` gap energy blocks `hessian`/`eigenprobe`. Use explicit gap
  integrals instead (Ch. 10).
- Spikes come from large parameter jumps. Ramp volume, gravity and angle in
  small steps (Ch. 3).
- Keep the edge-length spread within one order of magnitude and the area
  spread within two (Ch. 8). A spread of 9 orders means the grid is broken.
- Testing at θ = 90° alone hides errors, because cos θ = 0 (Ch. 12).

## Capillary channel gates (now exist)

The capillary channels plan (D-235;
[plan section 6](../../planning/fluid/archive/2026-10-23-capillary-channels-plan.md#6-physics-gates-fixed-at-the-first-run-widening-needs-a-recorded-reason))
added real-engine gates for tubes, run by `gui/verify_channelphysics.cpp`
(route `channel-physics`). G-CC1 checks plug seed energy at load against
2·A_disk − cos θ·P·ℓ. G-CC2 checks the plug energy law in a circular tube and an
AR 1.5 ellipse. G-CC3 checks a drop on the flat of a slot against the spherical
cap. G-CC4 checks the plug minimum volume (Eq. 1) found by continuation at
θ = 80, 60, 40 and 20° ([evidence](../../planning/fluid/validation/cc-task-30/checks.txt)).
G-CC5 and G-CC6 check a sleeve and a slot bridge against the meniscus oracle.
G-CC7 replays every gate model in a fresh CLI at 1e-12 relative energy. G-CC8
checks stability counts, with the gap energy switched off for the probe (the
`convex` pitfall above). G-CC9 to G-CC11 (gap energy, split sleeve, migration)
follow.
`planning/fluid/validation/cc-task-30/` records which gates pass and the open
items (F-30A, F-30C, F-30D). G-CC12 replays the existence points in a fresh
native CLI, and G-CC13 compares this branch's engine with stock 2.30c
([engine equivalence](../../planning/fluid/validation/CC12-engine-equivalence.md)).
The workflow is in the user guide
([Channels and tubes](../../gui/user-guide.html#channels),
[Regime maps](../../gui/user-guide.html#regime-map)).

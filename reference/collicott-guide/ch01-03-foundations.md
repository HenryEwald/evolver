# Ch. 1–3: Introduction, low-gravity, capillary physics basics

Source: Collicott, *A Practical Guide to Surface Evolver for Problems in Fluid
Mechanics and Space Flight* (2026), book pp. 9–41. Paraphrased notes, not a
transcription.

## Ch. 1 Introduction (pp. 9–12)

- Audience: aerospace and microfluidics engineers who can run the demos but
  cannot "move on to original work". The book bridges that gap and supplements
  (does not replace) Brakke's manual.
- Background references the author recommends: NASA SP-106 Ch. 11 (Reynolds &
  Satterlee), Dodge, *The New Dynamic Behavior of Liquids in Moving
  Containers* (SwRI, 2000), Myshkis et al., Langbein *Capillary Surfaces*
  (2002), Berthier & Brakke *Microfluidics*, Dreyer's book.
- Out of scope: PMD design and propellant slosh. Slosh with real Bond number is
  a CFD problem; zero-g slosh lacks good CFD tools.
- Topics the book claims Surface Evolver handles well: critical wetting,
  near-critical wetting, capillary stability, multiple locally stable free
  surface topologies, moments of liquid distributions in tanks, pitfalls of
  assuming too much symmetry, contact line pinning, experiment scaling, PMD and
  PMD-like geometries.
- §1.3 "AI and SE?": the author says AI cannot yet write correct original
  `.fe` files; verify any generated geometry. (Relevant caution for this
  repository's generated models: every generated model is gated against a
  known solution.)

## Ch. 2 Zero-g, low-g (pp. 13–20)

- Weightlessness = free fall. Orbit, parabolic flight, sounding rocket and drop
  tower obey the same equations of motion; only initial conditions differ.
  "Zero-g" is the accepted but physically wrong label.
- Parabolic flight: ~20–25 s of low-g; aircraft should tolerate ~0.05 g0
  steady and ~0.01 g0 oscillation. Drop towers: Δy = ½ g0 t², so doubling time
  needs 4× height (Bremen 5 s / 9 s with catapult; NASA Glenn 2.2 s; Purdue
  0.8 s and 2 s towers used for Vane-Gap work).
- Neutral buoyancy and skydiving are *not* weightlessness (surface forces act).
- No Surface Evolver content. Low value for this repository.

## Ch. 3 Capillary fluid physics (pp. 21–41)

### Physics summary

- Surface tension σ is best treated as **energy per area** (free-surface energy
  E_FS = σ A_FS), not a tensile force; the "balloon membrane" analogy is a
  three-phase model and misleads.
- Young–Laplace: ΔP = σ(1/R1 + 1/R2); sphere ΔP = 2σ/R. Independent of which
  side is liquid.
- Wetting: wetted surface energy density σ_wet (σ_LS). σ_wet < 0 means the
  liquid seeks to wet. **Contact angle is an effect, not a cause and not a
  boundary condition**: it results from the energy densities.
  Young relation used throughout: σ_dry − σ_wet = σ cos θ (Eq. 3.27).
- Dimensional analysis: six quantities (E, σ, ρ, a, R, θ) give three groups:
  θ, E/(σR²), and the **Bond number** B = ρ a R²/σ (or (ρ1−ρ2) a R²/σ for two
  liquids). B is hydrostatic over capillary pressure.
- Water/air in 1 g: B ≈ (14 cm⁻²) R². Pool 10 m: 1.4e7 (flat); bowl 10 cm:
  1.4e3 (flat); test tube 1 cm: 14 (curved at perimeter); straw 2 mm: 0.6
  (curved); capillary 0.05 cm: 0.004 (≈ spherical).
- **Nondimensional energy** (Eq. 3.34), length scale L̃ (tube radius or cube
  root of volume):

  E = A_FS − cos θ · A_wet + B ∭_V z dV

  This is the form `mound.fe` uses; B is the Surface Evolver
  `gravity_constant` (set in the datafile or with the `G` command).
- Consequence: at B = 0 the static equilibrium depends only on geometry and θ;
  density, σ and viscosity do not matter. "Zero-g statics is a geometry
  problem."
- Capillary rise by energy (§3.4.2): E = (−σ cos θ) 2πRh + ½ ρ g π R² h²,
  so h = 2σ cos θ/(ρ g R), h/R = 2 cos θ / B. Good closed-form check.
- Duality (§3.5): an interface shape solution is two solutions (e.g. droplet on
  a table and bubble under a lid, with supplementary contact angle measured in
  the liquid). Holds in zero-g too.

### Surface Evolver positioning (§3.6)

- The author calls Surface Evolver "CFS — computational fluid statics": no
  time, no motion (except solid-body rotation and constant linear
  acceleration). Strengths over CFD: surface mesh not volume mesh, volume
  conserved to ~12 digits, contact angle emerges from energy, contact line
  pinning at an edge is modeled naturally.

### `cube.fe` (§3.7.1)

- Only free-surface energy. σ = 1 by default (`tension` unset), so σ is
  irrelevant; length scale is cube root of volume.
- `initorient.fe` (book's file) shows the default view orientation: x out of
  screen, y right, z up. `show`/`showq` with no model show the background
  (`set background lightblue`).
- Exercises: discretization error vs a perfect sphere; `set vertex y y+2`
  translation invariance; set body volume to (4/3)π(0.25/π)^(3/2) so the
  ideal area is 1 and observe that area converges from above; add `density 1`
  to the body and see nothing changes without gravity.

### `mound.fe` (§3.7.2)

- Table-top facets in `mound.fe` are display-only and get refined
  needlessly: after `r; g25; r; g50`, 64 of 384 faces (20%) are table top.
  Restrict refinement with any of:
  `refine face where not fixed`, `refine face where original < 6`,
  `refine face where density > 0`, `refine edge where not fixed`,
  `refine edge where original < 13`,
  `refine face ff where sum(ff.vertex,fixed) == 0`,
  `refine edge ee where sum(ee.vertex,not fixed) > 0`,
  `refine edge where not fixed and length > 0.3`.
  Preferred fix: draw the boundary outline with edges only (no faces); in
  `mound.fe` remove face 7, keep edges 13–16. Note `l` (long-edge refine) then
  refines the fixed outline edges too.
- **Spike example** (book file `mound_dv.fe`, not in this repository): reduce
  body volume from 1.0 to 0.1 (`b` or `body[1].target := 0.1`), `g100`.
  Spikes form at the top and on the contact line: near-zero-area facets and
  near-zero-length edges. They do not change energy much but stall
  minimization. Diagnose with the `lh`/`ah` edge-length / area histograms
  defined in that file. Shortest/longest edge spread of ~9 orders of
  magnitude is bad; **rule: keep edge-length spread within 2 orders of
  magnitude** (1 order is practical in about half the cases).
- Remedy: deleting short edges does not help; lengthen them with
  `vug := {{V 3; u 3; g3}3;}` and `{vug; g50}4`. After that edge lengths are
  within a factor 5 and areas within 12.
- **Avoid spikes in the first place**: change volume (or gravity, contact
  angle) in small steps, e.g.
  `{body[1].target := body[1].target - 0.05; g; vug; g50}18`.
  Large parameter jumps produce non-physical features.
- Gravity sign: positive pushes a droplet down onto a plate; negative gives a
  pendant drop.
- Exercises: color table top with `set face color green where original==7`;
  max volume mound that stays on the plate at θ = 45°, gravity −1; replace 18
  subtractive steps with a constant-factor reduction; capillary rise by two
  control-volume force balances.

### Handwritten margin note in the scan (p. 39)

A reader's note (not the author's) distinguishes two modeling styles:
1. `mound.fe` style: define vertices and edges on the contact line; no facets on
   wet or dry walls; wetted surface energy enters as a constraint energy.
2. `tank.fe` style: "blow up a bubble" — the gas phase is fully enclosed by
   facets, and vertices can hit the tank wall.

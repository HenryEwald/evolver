# Ch. 17–18: Capillary advance (scaling, SE vs CFD) and gravity gradient

Book pp. 151–160. Paraphrased notes. Mostly physics and scaling, little
datafile code.

## Ch. 17 Capillary advance

Order-of-magnitude analysis of the Navier–Stokes z-momentum equation for a
liquid that starts moving when gravity is removed (drop tower), with L the
advance distance, R the free-surface radius, w the velocity:
unsteady ρw/t, convective ρw²/L, pressure σ/(RL), viscous μw/R², gravity ρg.

| Regime | Balance | Advance law |
|---|---|---|
| Re-orientation (start, w ≈ R/t) | ρw/t ≈ σ/(RL) | L ∝ (σ/(ρR²)) t²; duration t₁ ∝ √(ρR³/σ) |
| Transition (convective) | ρw²/L ≈ σ/(RL) | L ∝ √(σ/(ρR)) t |
| Washburn (viscous) | σ/(RL) ≈ μw/R² | L ∝ √(σR/μ) t^½ |

- Steady spacecraft acceleration ending is the same as gravity removal in a
  drop tower.
- Drop tower data (Table 17.1, 1 in = 25.4 mm cylinder, one vane): quadratic
  0–0.13 s (0–4 mm), linear 0.13–0.28 s (4–12 mm), Washburn from 0.28 s
  (12 mm onward). Fig. 17.1: meniscus tip height vs t^½ for gaps 0.025,
  0.05, 0.1, 0.125 in with vane thickness 0.05 in (1.27 mm), vane normal to
  wall. Fig. 17.2: photo sequence, gap 0.64 mm, t = 0…1.0 s.
- **Vane–wall gap rule** (Chen thesis and papers): a gap equal to the vane
  thickness still produces critical wetting like a solid corner; a gap of
  twice the vane thickness does not.
- Scaling a drop-tower model (subscript m) to a tank (t) with scale factor
  s = R_m/R_t (example s = 1.27/50 = 0.0254, same liquid, geometric
  similarity required including vanes):
  quadratic T_Q,t = T_Q,m s^(−3/2) → 32 s, L_Q,t = L_Q,m/s = 1.72 m;
  linear ΔT_t = ΔT_m s^(−3/2) → 37 s (ends at 39 s);
  Washburn ΔT_W,t = ΔT_W,m / s → 28.3 s; total ≈ 65 s for 1 s in the model.
  Check for laminar–turbulent transition at tank Reynolds numbers.

### Surface Evolver vs CFD (§17.6)

- Surface Evolver has no time: t, d/dt and ∂/∂t are absent. The motion seen
  while iterating is the minimization path, not physics. Exceptions: solid
  body rotation and some approximate pressure-loss work (Klatte, Capillary
  Channel Flow).
- Curvature error estimate, cubic domain side L, N points:
  CFD Δx = L/N^(1/3), interface height known to a cell fraction ε ≈ 0.05,
  N ≈ 10⁹ gives h_xx error ≈ 50/L. Surface Evolver Δx = L/√N, ε ≈ 1e−13
  (floating point), error ≈ 1e−8/L. Static interfaces: Surface Evolver wins
  by far; moving fluids: CFD. Use both (Surface Evolver for initial and final
  states of a CFD transient).
- Parallel hardware helps CFD more; for Surface Evolver it mainly helps
  parameter sweeps.

## Ch. 18 Gravity gradient

- Circular orbit radius R_o, point offset r radially: a = 2μr/R_o³ + rω²;
  with μ/R_o² = R_o ω², a = 3μ r/R_o³. Take the local z axis radial:
  a = 3μ z/R_o³.
- 300 km Earth orbit: a(R_T) = 4.1e−6 s⁻² z = 4.2e−7 g₀ z/m. Zero at the
  mass center, ± extremes at the tank radius R_T.
- Energy E_gg = ∫ ρ (3μ/R_o³) z² dz dA = (ρμ/R_o³) z³ dA, as a contact-line
  constraint energy:

  ```
  energy:
  e1: 0
  e2: 0
  e3: (rho*mu/Ro^3)*z^3
  ```

- Reference: recent work by Veal. The chapter is two pages; the printed
  `e3` form puts a facet-type integrand (z³ dA) into a line integrand, so the
  vector field needs to be rederived for a specific wall before use.

## Ambiguity

- Ch. 18 is only book pp. 159–160 in the scan. The stated mapping from the
  area integral to `e3: (rho*mu/Ro^3)*z^3` is as printed; confirm whether the
  author intends a free-surface facet integral (`q3`) instead.

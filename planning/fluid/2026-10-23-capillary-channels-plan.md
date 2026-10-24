# Capillary channels: plan

Status: approved by the user 2026-10-23 (plan and mockups). Not started.
Task 1 records decision D-223 (or the next free number) adopting CC-1 to
CC-20, the way D-143 adopted MD-n.

Revised 2026-10-24: the user supplied Jaron's MS thesis. Both sources are now
in `research/jaron-2008/source/` (section 0.1). Changed: U-2 (update note),
section 2.3 (D-04 and D-05 settled, D-08 to D-11 new), new section 2.4,
CC-15 (prism plug law), CC-17, section 4.5 (a Blob is the side-drop seed;
a Drop that large is refused), G-CC2, section 7 (A-09, thesis targets T-1 to
T-11), section 8 (Tasks 50 and 51 swapped so the thesis targets run before
the report) and section 9 (low-angle convergence). The task cards changed to
match: Tasks 1, 12, 13, 15, 45 and 47-51.

Companion files:

- [Task cards](2026-10-23-capillary-channels-tasks.md): Global Constraints and
  Tasks 1-52, each sized for one small-context agent session (Codex GPT sol
  6.1 at medium effort, or Claude).
- [Execution prompts](capillary-channels-prompts.md): controller,
  implementer, campaign and reviewer prompts.
- [UI mockups](https://claude.ai/artifact/X7WF2UdwbDEwoggqXL4RXL) (private to
  the owner until shared): sketch with Ellipse, Extrude as Tube wall, Checks,
  Place fluid, Regime map setup, Regime map results, Research compare.

## 0. Summary

**Goal.** Make the fluid modeler flexible enough for general capillary
engineering problems in channels and containers whose walls come from any
sketch. A user should be able to sketch a profile, extrude it into a wall,
assign a contact angle, drop in a liquid of a chosen starting shape and
volume, and then map which equilibrium shapes exist and which one has the
least energy. No hand-written constraint formulas, and no requirement that a
liquid face coincide exactly with a wall face. The product warns when a wall
will not hold the fluid.

**First targets.**

1. Reproduce J. M. Jaron and S. H. Collicott, *Two-phase Static Capillary
   Phenomena in Flattened Tubes*, AIAA 2008-826: liquid in a stadium-section
   ("flattened") tube in zero gravity, six shapes (plug, annulus, liquid
   bridge, end-cap drop, flat-plate drop, side drop), their existence and
   stability, and the minimum-energy maps in the V-θ plane at aspect ratios
   1.1, 1.5 and 3.0 (Figs. 10-17).
2. Reproduce the results that only Jaron's thesis has (section 2.4): the
   AR 2.0 and 5.0 maps, the plug and bridge studies, the mesh-convergence
   points, and a cross-check against the thesis's own Evolver datafiles.
3. Answer the course problem: "5. Elliptic tube: droplet vs. plug vs. sleeve.
   Compare to Jaron's thesis. (a) Ranges of existence for each shape. (b)
   Which shape is minimum energy where there are multiple solutions?"

### 0.1 Sources

Both PDFs are local copies in `research/jaron-2008/source/`. They are not
committed: `research/.gitignore` ignores `*/source/` (MR-17). Cite them by
these paths and hashes.

| File | Document | SHA-256 |
| --- | --- | --- |
| `source/jaron-collicott-2008.pdf` | J. M. Jaron and S. H. Collicott, *Two-phase Static Capillary Phenomena in Flattened Tubes*, 46th AIAA Aerospace Sciences Meeting, AIAA 2008-826, DOI 10.2514/6.2008-826. 18 pages. The downloaded file was named `jaron-collicott-2012-…`; it is the 2008 paper. | `c77e6ae6e6baff1c567f40df2d4475ade4fcb17779dc76204cad3d81855ef008` |
| `source/jaron-2007-ms-thesis.pdf` | J. M. Jaron, *Static Two-Phase Solutions in a Laterally-Compressed Circular Cylinder in Zero Gravity*, M.S. thesis, Purdue University, August 2007 (paper ref. 24). 135 PDF pages with a text layer. Unnumbered divider pages shift the page numbers: thesis pages 1-70 (main text) are PDF page n + 12, the references (71-72) n + 13, and Appendix A (73-121) n + 14. | `5b21af429409215283a9de7bf7994923e98229edad9dea4807207eb524b57940` |

Trace a figure that appears in both from the paper (the published
reference). Trace thesis-only figures from the thesis.

**The user's choices (2026-10-23):**

| ID | Choice |
| --- | --- |
| U-1 | Both cross-sections: the stadium reproduces the paper exactly; a true ellipse answers Problem 5. The ellipse is matched to Jaron by aspect ratio at constant perimeter 2π. |
| U-2 | Try to get Jaron's MS thesis. It is not online: Collicott's student list names it (August 2008) with no PDF, and no repository holds it. Plan the paper targets now and keep thesis target slots (T-1 to T-3) that unblock when the PDF is placed in `research/jaron-2008/source/`. **Update 2026-10-24:** the user supplied the thesis (section 0.1). The slots became thesis targets T-1 to T-11 (section 7), and none is blocked. |
| U-3 | All six shapes. The Problem 5 answer groups the drop subtypes. |
| U-4 | Physics first: walls, starting shapes, classifier, stability and the existence finder are validated against known answers (and usable by agents over MCP) before the user-facing UI is built on them. |
| U-5 | Everything must be generic (any sketch profile, any starting shape, any study), not tube-specific, and user friendly, with warnings when walls will not constrain the fluid. |
| U-6 | Implementers are small-context agents. Work is cut into task cards with exact interfaces, interaction tables and object names. |

**Shape of the work.**

```
 CC1 geometry core ─ CC2 wall physics ─ CC3 fluid shapes ─ CC4 analysis ─ CC5 studies ─ CC6 MCP ─┐ checkpoint A
                                                                                                 ├ CC7 authoring UI (checkpoint B)
                                                                                                 ├ CC8 study and results UI (checkpoint C)
                                                                                                 ├ CC9 templates, docs
                                                                                                 ├ CC10 campaign (checkpoint D)
                                                                                                 └ CC11 release
```

## 1. Starting point (surveyed 2026-10-23 on `mcp-research` at `f7226210`)

The count the user asked for: **33 capabilities are needed. 10 exist and are
used as they are, 11 exist and need changes, 12 are new.**

### 1.1 Exists, used as is (10)

| # | Capability | Where |
| --- | --- | --- |
| E1 | Parametric sketch; dimensions are expressions over design parameters, so the constant-perimeter aspect ratio is a parameter expression | `gui/fluid/sketchsolver.cpp` (`solve(Sketch&, const Evaluator&, …)`) |
| E2 | Slot (stadium) sketch tool | `sketchshapes3.cpp` `commitSlot` |
| E3 | Extrude, Wall role, contact angle per fluid and wall | `profiles.cpp` `sketchSolid`, `design.role_wall`, `design.contact_angles` |
| E4 | Generated `fluid_solve` schedule, refinements, iterations | `generator.cpp` (`solve.name="fluid_solve"`) |
| E5 | Results: energy, wetted area and contact length per wall, contact-angle statistics, pressure | `results.h` `PhysicalResults` |
| E6 | Body moment quantities | `bodymoments.cpp` (D-191) |
| E7 | Research project format: targets, gates, assumptions, discrepancies, ledger, report build | `research/README.md`, `gui/research/`, MCP research tools |
| E8 | Figure crop, curve trace, overlay approval | `research/tools/pdf_figure.py`, `research/lib/matlab/digitize_curve.m`, RESEARCH › Figures |
| E9 | CSV with unit headers plus JSON sidecar; MCP jobs, engine pool, run cache | `gui/mcp/` (MR-4, MR-6) |
| E10 | Oracles `sphericalCap` and `tubeMeniscus` | `gui/fluid/oracles.h` |

### 1.2 Exists, needs changes (11)

| # | Capability | Gap |
| --- | --- | --- |
| M1 | Extrude | Always a capped solid; a liquid can only wet its outside. Needs a Tube wall result (hollow, liquid inside, finite or infinite length). |
| M2 | Containment guard (one-sided wall for free vertices) | Only for walls of revolution (`containment.h`, DomedTank). Needs extruded profiles. |
| M3 | Stability check (`eigenprobe -1e-6`, `ritz(-1e-3,5)`) | No neutral-mode handling: a drop that can slide along an infinite tube has a zero eigenvalue. Needs rigid-mode pins, λ_min and a neutral count. |
| M4 | Topology classifier | Tank and gas-bubble only (`topology.h`: ring coverage, severed regions). |
| M5 | Parameter sweep | One-dimensional and tank-centric rows (`sweep.h`). The contact angle is a number fixed at generation, so it cannot be swept. |
| M6 | Critical fill finder | Cold probes on fill fraction with tank events (`criticalfill.h`). Existence limits need warm continuation and other events. |
| M7 | Dimensionless units (D-186) | No way to say L_ref = √(A_xsec/π): no sketch area or perimeter measures, and the advisory evaluator lacks `ellipticE`/`ellipticK` (the engine has them). |
| M8 | Results rows | No free-surface area row; no normalized (V*, E*) columns. |
| M9 | Sweep plot | No family overlay of E-V curves. |
| M10 | Constraint role | The user writes level-set and integrand text by hand (`constraintrole.h`). This is the "restrictive constraints" pain; the Tube wall removes the need for it in channel problems. |
| M11 | Obstacle crossing check | Thin plates only (`obstacle.h` `crossingDepth`). Needs wall penetration and self-proximity for any wall. |

### 1.3 New (12)

| # | Capability | Why |
| --- | --- | --- |
| N1 | Ellipse sketch entity | Today an ellipse needs a spline, and spline faces are `SurfaceType::Freeform`, which the generator never wets. |
| N2 | Prism (extruded profile) level-set wall with exact edge fields for wetting, volume, gravity, gravity gradient and pins | Exact per-segment faces refuse a contact line that crosses a segment join (`"contact line on … meets the corner with …"`, generator.cpp). Side drops, plugs and sleeves all cross joins. |
| N3 | Place fluid: a catalog of starting shapes (Drop, Plug, Sleeve, Bridge, Blob), each an analytic primitive clipped to the walls | Today a liquid's contact face must coincide exactly with a wall face (generator.cpp contact search). |
| N4 | Design health checks with live warnings and Fix actions | "Warn if the wall won't constrain the fluid": open ends, seed outside the wall, sharp corners, missing guard, neutral modes. |
| N5 | Interface topology classifier | Names a converged state (plug, sleeve, bridge, drop subtypes) from contact loops, winding about the channel axis and wetted wall patches. |
| N6 | Event detectors | Wall touch, free-surface self-proximity, contact-loop proximity: how existence limits end. |
| N7 | Existence-limit finder | Warm continuation in V (or θ) with rollback and step halving to locate where a shape stops existing, with the cause. |
| N8 | Regime-map study | Families × θ × V, optional geometry outer loop (aspect ratio), energy comparison, map output. |
| N9 | Regime-map plot and results view | Regions by minimum-energy shape, existence boundaries labelled by cause, E-V curves, point inspector. |
| N10 | Oracles | Plug minimum volume and energy (paper Eqs. 1-4), plug energy at any volume, axisymmetric meniscus shooting for plate bridges and sleeves. |
| N11 | MCP tools | `checks_get`, `stability_check`, `existence_find`, `regime_map_run`; `design_edit` operations; `topology_get` interface mode. |
| N12 | Content | `research/jaron-2008` (paper targets, Problem 5 targets, thesis targets), templates 16 and 17, user-guide sections. |

## 2. What the paper and the problem need

### 2.1 Geometry and scales (paper section II and III.B)

Cross-section: two parallel plates joined by semicircular caps. Perimeter held
at 2π (a unit circle). With the flat half-length L_F and cap radius R_E:

- AR = (L_F + R_E)/R_E, perimeter 4L_F + 2πR_E = 2π
- R_E = π / (2(AR − 1) + π), L_F = (π − πR_E)/2 (paper Eqs. 7-8, checked)
- A_xsec = 4 L_F R_E + π R_E²; L_ref = √(A_xsec/π)
- V* = V / L_ref³ (Eq. 15), E* = E / (σ L_ref²) (Eq. 16), constant dropped.
  The thesis datafiles define the same length as `Lc` (Appendix A).
- For a plug well above its minimum, dE*/dV* = −2 cos θ / L_ref, because
  P = 2π and A_xsec = π L_ref² (the prism plug law, CC-15).

Problem 5 ellipse (U-1): semi-axes a ≥ b, AR = a/b, perimeter 4a·E(m) = 2π
with m = 1 − 1/AR² and E the complete elliptic integral of the second kind,
so a = π / (2E(m)), b = a/AR, A_xsec = πab, L_ref = √(ab).

Energy (zero gravity, σ = 1): E = A_FS − Σ cos θ · A_WS. The engine's energy
is exactly this when the wall is a prism level set (section 4.3): the wetting
edge field integrates the wetted area exactly, so energies of different shapes
are directly comparable.

### 2.2 The six shapes and how each one stops existing

| Shape | Signature (section 4.6) | Limits seen in the paper | Event that detects it |
| --- | --- | --- | --- |
| Plug | 2 free-surface components, each one contact loop winding once about the axis | Minimum volume (line ABC, Eq. 1): menisci touch (θ < 90°) or the wetted band shrinks to zero (θ > 90°) | `self_proximity`, `loop_proximity` |
| Sleeve (annulus) | 1 component, 2 loops each winding once | Lower and upper stability lines (GHI; Fig. 4, Fig. 12); core closing gives a plug | `unstable`, `self_proximity` |
| Bridge | 1 component, 2 loops not winding, on opposite flats | Minimum (GH) and maximum (HI) volume | `unstable`, `self_proximity`, `class_change` |
| End-cap drop | 1 component, 1 loop not winding, on one cap only | Contact line reaches a flat: becomes a side drop | `class_change` |
| Flat drop | 1 loop on one flat only | Maximum volume JKI: touches the opposite plate, reaches a cap, or goes unstable | `wall_touch`, `class_change`, `unstable` |
| Side drop | 1 loop touching both flats (and one cap) | Maximum volume DEF: unstable, or (AR 1.1) the contact line touches the second cap | `unstable`, `wall_touch`, `class_change` |

A shape "exists" at (V, θ) when a converged state of that signature has no
negative eigenvalue of the constrained Hessian after rigid-mode pins (CC-9).
The minimum-energy shape at (V, θ) is the existing shape with the least
energy (CC-12).

### 2.3 Discrepancies found while reading

These go into `research/jaron-2008/research.json` in Task 1. The campaign
settles each one with evidence.

| ID | Finding | How it is settled |
| --- | --- | --- |
| D-01 | Eq. 13 writes E_T = σ(A_FS + A_WS cos θ) + C. Eqs. 12 and 16 have the minus sign. | Use the minus sign (the engine's wetting energy is −cos θ·A_WS); G-CC1 checks the sign at load. |
| D-02 | Eqs. 1 and 4 print "0° ≤ θ ≥ 90°" and "≤ 90° ≤ θ ≥ 180°". | Read as 0° ≤ θ ≤ 90° and 90° ≤ θ ≤ 180°. Rederived from spherical caps (cap radius R/cos θ, height R(1 − sin θ)/cos θ, valid on both sides of 90°); Task 12 tests both branches and continuity at 90°. |
| D-03 | Section I.B.1 calls the dimensional volume V* (V = V*/R³); Eq. 15 calls the nondimensional volume V*. | The product and this project use V* for the nondimensional volume (Eq. 15). |
| D-04 | Reference 24 dates the thesis August 2007; Collicott's student list says August 2008 and the plural "Cylinders" in the title. | **Settled by the thesis title page:** "Static Two-Phase Solutions in a Laterally-Compressed Circular Cylinder in Zero Gravity", August 2007 (singular "Cylinder"). Reference 24 is correct. Status `resolved`. |
| D-05 | "Capillary pressure non-dimensionalized by L_C/σ": L_C is not defined. | **Settled by the thesis:** Appendix A defines `Lc = sqrt((4*Lf*re + pi*re^2)/pi)`, which is L_ref. A-05 is now sourced. Status `resolved`. |
| D-06 | Problem 5 says "elliptic tube"; Jaron's tube is a stadium. | Resolved by U-1: run both at equal AR and perimeter. |
| D-07 | Section IV.C.1: at AR 1.1 "the annulus does not exist for volumes below approximately one". In Fig. 15, the annulus region starts near V* ≈ 1.6 (point G). The thesis (section 5.4.1, Fig. 5.12) has the same text and figure. | Compare with the AR 1.1 sleeve existence run (target J-05). |
| D-08 | Thesis Fig. 5.9 shows the minimum plug energy E* = π at θ = 90° for every AR, and section 5.4 says it equals "the area of a circle with a radius of unity". A full plug has two menisci: Fig. 5.10's θ = 90° line is near 2π, and Eq. 3 gives A_FS = 2πR² at 90°. Fig. 5.9 seems to plot one meniscus of the plug model, which has a z = 0 symmetry plane (section 4.4.2). | The product reports full-plug energies. T-4 compares E*/2 with Fig. 5.9 and E* with Fig. 5.10, and records which convention fits. |
| D-09 | Thesis Eq. 4.18 is garbled: "E_plug = A_FS − (P_TUBE z_add) + (A1s + A1c + A2s + A2c) cos θ". | Read it as E = E_min − cos θ · P · z_add with z_add = (V − V_min)/A_xsec: the menisci stay the same and the wetted band grows. Task 12 implements this as the prism plug law; T-5 tests it against Fig. 5.10. |
| D-10 | The published energies include a gap-energy term with a per-case factor `ec` (thesis section 4.2.2): raised until the surface converges, then lowered. The plug datafile uses ec = 10 for θ < 15° and ec = 4 for θ > 154°; the side-drop datafile uses 100 and 10. The paper does not mention the term, and its size is not reported. | The product has no such term (CC-4 fields). T-9 and T-11 compare energies at fixed points. Offsets at extreme angles are recorded, not tuned away. |
| D-11 | The thesis solved the plug and annulus with symmetry planes (section 4.3). A half or quarter model cannot show an antisymmetric unstable mode, so the published annulus limits (GHI) can be wider than full-model limits. | The product solves full models (CC-9). In J-04 and J-05, a sleeve boundary that differs from the trace is rerun with a symmetric model before it is called a mismatch. |

### 2.4 What the thesis adds

Figure and equation map (paper → thesis): Fig. 4 → 2.3, Fig. 6 → 2.5,
Fig. 8 → 3.1, Fig. 10 → 5.3, Fig. 11 → 5.4, Fig. 12 → 5.5, Fig. 13 → 5.6,
Fig. 14 → 5.7, Fig. 15 → 5.12, Fig. 16 → 5.13, Fig. 17 → 5.14;
Eqs. 1-4 → 2.1-2.4, Eqs. 5-8 → 3.1-3.4, Eqs. 9-13 → 3.5-3.9,
Eqs. 14-16 → 3.10-3.12.

Content only in the thesis:

| Thesis item | Content | Used by |
| --- | --- | --- |
| Figs. 5.18, 5.19 | Minimum-energy maps at AR 2.0 and 5.0 | T-1, T-2, P5-4 |
| Figs. 5.8, 5.9, 5.10 | Plug minimum volume and minimum energy against θ (AR 1.0, 1.1, 1.5, 3.0, 5.0); plug E-V lines (AR 1.1, 1.5, 3.0, 5.0) | T-3, T-4, T-5 |
| Fig. 5.2, section 5.1.2 | Bridge E-V at AR 3.0 and 5.0; no bridge at AR 1.1 or 1.5; the first bridge near AR 1.7 | T-6, T-8 |
| Fig. 5.1, Eqs. 4.19-4.23 | Minimum stable bridge between plates against Langbein (1992): volume limit below about 31°, bifurcation limit above; Evolver within 4 % (mostly below 1 %) | T-7 |
| Figs. 4.16, 4.17, Table 4.1 | Raw energy and free-surface area against average facet area at four points: annulus (AR 1.5, V 2.25, θ 15°), plug (AR 2.0, V 0, θ 45°), bridge (AR 5.0, V 1.5, θ 50°), side drop (AR 5.0, V 0.5, θ 45°) | T-9 |
| Figs. 5.15-5.17 | The AR 1.1, 1.5 and 3.0 maps in dimensional volume (V = V*·L_ref³) | T-10 |
| Appendix A | Jaron's four Evolver datafiles: annulus, liquid bridge, plug and side droplet | T-11 |

Method details that confirm or inform this plan:

- **Rigid-mode pins.** The bridge datafile holds the z centroid fixed
  (`quantity zcm fixed = 0`). The side-drop datafile holds the z and y
  centroids. This is the CC-9 pin approach.
- **Stability.** `hessian_seek`, `ritz(0,1)` and `eigenneg`. A state counts
  as stable when `eigenneg = 0` and `last_hessian_scale` is near 1. There is
  no neutral-mode handling apart from the pins.
- **Starting shapes.** The side drop starts as one face that wets both flats
  and one cap (section 4.4.3). Starts that wet two caps and one flat, one
  cap and part of one flat, or both flats and both caps migrate to one side
  or split (Fig. 4.12). A Drop that large is refused (its radius exceeds
  the inradius, section 4.5), so the side-drop seed is a Blob centred on
  the cap's centre point with a radius a little above R_E (Task 15 test,
  template 16).
- **Angle ramp.** In the plug and side-drop datafiles, an extreme θ (below
  15°, or above about 155°) is first converged 5° closer to 90° and then
  stepped to θ in 1° steps.
- **Mesh.** The target average facet area is about 2e-4 (model units),
  ±10 %. Table 4.1 gives errors of at most 0.11 % in energy.
- **Published grid.** The runs used steps of 0.1 in V and 1° in θ on the
  µFluids volunteer grid. Lost cases were filled by interpolation
  (section 4.1). See A-09.
- **Plug post-processing.** The thesis solved one plug interface per θ and
  added volume analytically (Eqs. 4.16-4.18; D-09). The product solves each
  plug volume directly; the prism plug law is the check.
- **Datafile edits needed.** The Appendix A files are µFluids templates.
  `%var1%`-`%var4%` stand for θ, AR, the goal facet area and the volume.
  `BOINCsave` and `boinc_percent` are not plain Evolver. T-11 records every
  edit.

## 3. Decisions

| ID | Decision |
| --- | --- |
| CC-1 | **Generic toolkit, first campaign.** Every feature is generic: any star-shaped extruded profile, any starting shape, any regime study. Jaron and Problem 5 are the first campaign and the acceptance evidence, like MR-n for Veal. No feature is keyed to "tube" or "AR" names. |
| CC-2 | **Prism wall is one face.** An Extrude with `dims["tube"] = "inside"` (the Tube wall result) evaluates to one lateral face of a new `SurfaceType::Prism`, carrying a `PrismProfile` (`gui/fluid/prismwall.h`). Contact lines move freely across tangent-continuous joins of the profile. The face keeps a display patch per profile segment. Capped solids keep their exact per-segment faces, and their generated bytes do not change. |
| CC-3 | **Prism level set.** f(u, v) > 0 on the liquid side, zero on the wall, in model units. Closed forms for a circle, slot, ellipse and rounded rectangle (section 4.2). Any other profile of lines, arcs and ellipses that is star-shaped about its area centroid uses angular sectors from that centroid, one closed-form piece per segment, selected with `?:` on `atan2`. A tangent jump above 1° at a join is a sharp corner: a warning ("a contact line may pin at corner k"), never a refusal. A profile that is not star-shaped is refused with the reason. Splines in a general profile are out of scope for v1 (refused with "fillet or replace the spline", like R6 before Task 62a). |
| CC-4 | **Prism wall fields.** For a density ρ on the wall, the edge field is w = G·t̂ with t̂ = n̂ × a and G = ∫₀^w ρ dw′, where a is the extrusion axis, w = a·(x − c) the axial coordinate and n̂ the liquid outward unit normal (into the wall). Then (curl w)·n̂ = ρ on the wall, the convention of `planeField` and `revolutionField`, so `FieldText` and every caller's sign stay as they are. G is closed form for Wetting, Content, Gravity, GravityGradient and Pin (section 4.3). The 1D integral order is at least 4 when a prism contact exists. |
| CC-5 | **Infinite extent.** `dims["extent"] = "infinite"` gives a wall with no end loops. `dims["display_length"]` (default 4 × the profile's largest dimension) only sets the drawn length. Axial translation is always a neutral mode of an infinite prism and is pinned automatically (CC-9). |
| CC-6 | **Fluid shapes.** New `FeatureKind::FluidShape` (JSON `"fluid_shape"`), role Liquid or Gas, with dims `shape` (`drop`, `plug`, `sleeve`, `bridge`, `blob`), `host` (the wall feature id), `anchor_s` (profile arclength fraction 0-1), `anchor_w` (axial position), `volume` (expression), `volume_mode` (`physical` or `normalized`), and per-shape keys (section 4.5). The GUI builds an explicit starting mesh and contact loops: plug and sleeve exactly, the others by clipping a primitive with the host's level set. Contact faces are `Prism` faces with the host's profile, so the generator's ordinary contact search finds them; exact face coincidence is no longer required. The body's starting volume is the seed volume; `fluid_solve` ramps it to the requested volume in 10 steps. |
| CC-7 | **Design health checks.** One pure function, `designChecks(const FluidDesign &) → QVector<DesignCheck>`, with fixed codes (section 5.3). The Checks panel and the status chip show it live; the generator calls it too: errors block generation, warnings join the study warnings. Each check may carry one Fix that edits the design through `Shell::applyDesignEdit`. |
| CC-8 | **Interface classifier.** A converged state's signature is: free-surface components, contact loops per component, the winding number of each loop about the channel axis, the wetted patch set of each loop, and whether the liquid occludes the channel. An ordered rule table maps a signature to a class (section 4.6). Patch names come from the profile (auto names: `flat ±v`, `cap ±u`, `end ±u`, `side ±v`; editable in Properties). The output is advisory, like MD-2: engine values (energy, volume, areas, eigenvalues) stay authoritative. |
| CC-9 | **Stability v2.** Rigid-mode pins are `fixed` named quantities holding a body's first moment along a direction d, added automatically: the axis of an infinite prism always, plus in-plane directions while the wetted patch set lies on one flat, plus the angular direction for a circular profile. `eigenprobe 0` counts and `ritz(-1e-3, 6)` give λ_min. An eigenvalue below −ε is negative, |λ| ≤ ε is neutral, with ε = 1e-6 in model units (the existing probe value). Studies without pins keep today's command and text. |
| CC-10 | **Events.** `unstable` (one or more negative eigenvalues), `wall_touch` (a free vertex with f < 0.25 h), `self_proximity` (two non-neighbouring free facets closer than 0.5 h), `loop_proximity` (vertices of two different contact loops closer than 0.5 h), `class_change` (signature differs from the previous point; not terminal), `solve_failed` (no convergence within the schedule, or a mesh audit failure), `range_end`. h is the mean edge length. Thresholds are settings with these defaults. |
| CC-11 | **Continuation.** Existence limits come from warm continuation: from an accepted state, step V* by Δ, ramp the target, solve, classify, check events. A terminal event restores the last accepted dump and halves Δ until Δ ≤ Δ_min (default 0.01); the boundary is then the bracket (last accepted, failed) with its cause. Both directions run from the seed volume. If a cold seed fails at V0, the runner tries the family's seed-volume list in order. A class change is located the same way, recorded, and continuation goes on. |
| CC-12 | **Regime map.** Settings: families (FluidShape feature ids), contact angles (list or `from:step:to`), V* range and step, an optional geometry parameter with values (each value regenerates the design), event switches, a tie tolerance. Jobs run per (geometry value, family, θ) in parallel `-p1` worker engines inside the MR-7 budget. Outputs: `points.csv`, `boundaries.csv`, `winners.csv`, each with a JSON sidecar and provenance. The winner at a grid point is the existing class with the least energy, by linear interpolation along each branch; energies within the tie tolerance (1e-6 relative + 1e-9 absolute) are a tie. |
| CC-13 | **Report scales.** Optional design block `report_scales` with `length` (expression) and `label`. The advisory evaluator gains `ellipticE(m)` and `ellipticK(m)` with the engine's names and parameter convention (m = k², `src/userfunc.c`). A report-scale expression may also use the measure names `area_<sketch>` and `perimeter_<sketch>` (the sketch name made an identifier) of every closed sketch profile; they exist only there, so sketch dimensions cannot depend on them. Results and studies show V*, E*, A* beside physical values, and volume inputs accept V*. |
| CC-14 | **Runtime contact angle.** When a contact-angle expression is exactly the name of a runtime design parameter, the generated wetting integrand uses that parameter directly, so sweeps and regime runs set θ with `name := value`. Otherwise the generated bytes are unchanged. |
| CC-15 | **Oracles.** `plugMinimum(θ, R)` (Eqs. 1-4), `plugEnergy(V, θ, R)` (E = E_min − 2 cos θ (V − V_min)/R in a circular tube), the prism plug law `plugEnergyPrism(V, θ, P, A, V_min, E_min)` (E = E_min − cos θ · P (V − V_min)/A in any prism tube; thesis Eqs. 4.17-4.18 as read in D-09), and an axisymmetric meniscus integrator for a bridge between parallel plates and a sleeve in a circular tube (Collicott guide App. E form). The existing `sphericalCap` covers a drop on a flat. |
| CC-16 | **MCP.** New curated tools `checks_get`, `stability_check`, `existence_find` (job) and `regime_map_run` (job). `design_edit` gains operations `tube_wall`, `place_fluid`, `report_scales` and `regime_settings`; `topology_get` gains `mode: "interface"`. Catalog minor version bump (AG-15). Upkeep follows `gui/mcp/AGENTS.md`. |
| CC-17 | **Research project.** `research/jaron-2008` holds paper targets J-01 to J-16, Problem 5 targets P5-1 to P5-4 and thesis targets T-1 to T-11. `research.json` keeps the paper as `source` and lists both PDFs with their hashes in an added `sources` array (section 0.1). PDFs, published crops and datafiles extracted from the thesis stay in the ignored `source/` folder and are never committed (MR-17); the committed record is the extraction recipe and the hashes. |
| CC-18 | **Order and checkpoints (U-4).** Physics and MCP first (CC1-CC6), then checkpoint A: an agent reproduces Eq. 1, the plug energy law and one Fig. 12 point over MCP. Checkpoint B after the authoring UI (screenshots), C after the study UI (screenshots), D after the campaign report. Approval is never inferred. |
| CC-19 | **Ellipse entity.** `EntityKind::Ellipse` (JSON `"ellipse"`): `centre` (point id), `a` (point id at the end of the major semi-axis; it sets the major radius and the rotation), `radius` (the minor semi-axis b). A Radius dimension on an ellipse sets b; a Distance from the centre to the axis point sets a. Elliptical arcs are deferred. |
| CC-20 | **One active starting shape.** Several FluidShapes may share a host. Ordinary Generate uses the unsuppressed ones; Place fluid suppresses other shapes on the same host and says so. The regime map uses every listed family regardless of suppression. Overlapping unsuppressed shapes are a Checks error. |

## 4. Design details

### 4.1 Prism frame

The sketch plane gives the origin c, in-plane axes e_u, e_v and the extrusion
axis a = e_u × e_v (`sketchPlaneFrame`). Model coordinates are SI divided by
L0, as everywhere in the generator. For a point x:

```
U = e_u·(x − c),  V = e_v·(x − c),  w = a·(x − c)
```

In Evolver text, `U` is `(eux*(x-cx)+euy*(y-cy)+euz*(z-cz))` with numbers
written by `num()`. Every closed form below uses `eps2 = 1e-24` inside square
roots so that axis points never divide by zero.

### 4.2 Level sets and normals (liquid inside the tube)

n̂ is the liquid outward unit normal (pointing into the wall). In each row,
(P, Q) are coordinates along the shape's axis δ and its perpendicular
δ⊥ = (−δ_v, δ_u), measured from the shape centre m:
P = δ_u(U − m_u) + δ_v(V − m_v), Q = −δ_v(U − m_u) + δ_u(V − m_v).

| Shape | f | n̂ (in the e_u, e_v plane) |
| --- | --- | --- |
| Circle, radius r | r − √((U−m_u)² + (V−m_v)² + eps2) | ((U−m_u), (V−m_v)) / ρ |
| Slot, half length L, radius r | Pc = P − max(min(P, L), −L); ρ = √(Pc² + Q² + eps2); f = r − ρ | (Pc·δ + Q·δ⊥) / ρ |
| Ellipse, semi-axes A (along δ), B | ρe = √((P/A)² + (Q/B)² + eps2); f = min(A, B)·(1 − ρe) | (P/A²·δ + Q/B²·δ⊥) / √(P²/A⁴ + Q²/B⁴ + eps2) |
| Rounded rectangle, half sizes H_P, H_Q, corner radius r | Pc = P − clamp(P, ±(H_P − r)), Qc = Q − clamp(Q, ±(H_Q − r)); ρ = √(Pc² + Qc² + eps2); f = r − ρ | (Pc·δ + Qc·δ⊥) / ρ |

`max`/`min`/`clamp` are written with Evolver's `maximum(a,b)` and
`minimum(a,b)`. A liquid outside a prism (a rod in a pool) negates f and n̂;
v1 implements only `tube = "inside"` and leaves `outside` refused with a
message.

General star-shaped profiles (CC-3): the centre m is the area centroid; the
profile is star-shaped when the polar angle of the CCW boundary samples
increases strictly. Sector k spans the polar angles of segment k's ends.
With φ = atan2(V − m_v, U − m_u) shifted into [φ_0, φ_0 + 2π), f is
`(φ<φ_1 ? f_1 : (φ<φ_2 ? f_2 : … f_N))`. A line piece is the signed distance
to its infinite line (positive inside); a convex arc is r − |p − centre|, a
concave arc |p − centre| − r. Each piece has its own normal text. The zero
set is continuous because adjacent pieces both vanish at the join.

### 4.3 Wall fields on a prism (CC-4)

Let a be the axis, n̂ the normal of 4.2 and w the axial coordinate. With
t̂ = n̂ × a and the wall parametrized by profile arclength s (CCW) and w,
X_s × X_w = n̂, and for any G, ∮ G·t̂·dX = ∫∫ ∂G/∂w dA. So the field for density
ρ is G·t̂ with:

| Density (wallfields `Density`) | ρ on the wall | G |
| --- | --- | --- |
| Wetting | 1 | w |
| Content (symmetric content, F = x/3) | (x·n̂)/3 (independent of w because a·n̂ = 0) | w·(x·n̂)/3 |
| Gravity (unit g, F = −((g·x)²/2) g) | −(g·x)²(g·n̂)/2 | −(g·n̂)/2 · (q²w + qγw² + γ²w³/3), with γ = g·a, q = g·x − γw |
| GravityGradient (`GradientField` axis A, normal N, centre c_g, k, t) | −k S³(A·n̂) + t M³(N·n̂)/6, S = A·(x − c_g), M = N·(x − c_g) | −k(A·n̂)·I(S₀, α) + t(N·n̂)·I(M₀, β)/6 with α = A·a, β = N·a, S₀ = S − αw, M₀ = M − βw and I(s₀, α) = s₀³w + (3/2)s₀²αw² + s₀α²w³ + α³w⁴/4 |
| Pin (first moment along unit d, F = ((d·x)²/2) d) | (d·x)²(d·n̂)/2 | the Gravity G with g := d, negated |

Every G is exact in w; the only discretisation error is the usual chord
error of the contact edges. When d = a (the axial pin), d·n̂ = 0, so the pin
needs no wall term.

### 4.4 Containment guard

A Tube wall adds a second constraint, `NONNEGATIVE` with the same formula f,
applied to every non-contact vertex of a body inside it. This is the generic
form of the DomedTank containment (M2): it keeps free surfaces from passing
through the wall, and it makes `wall_touch` observable (a guarded vertex with
f < 0.25 h).

### 4.5 Starting shapes (CC-6)

| Shape | Keys (defaults) | Construction |
| --- | --- | --- |
| Drop | `anchor_s`, `anchor_w`, `volume` | Sphere of radius r centred on the wall point P(anchor), clipped by f ≥ 0. r starts at (3V/2π)^(1/3) and is corrected by two secant steps on the clipped volume. Refused if r exceeds the profile's inradius ("too big for a drop here: use Plug or Blob"). |
| Plug | `anchor_w`, `volume` | Two planar cross-section disks at w = anchor_w ± ℓ/2 with ℓ = V/A_xsec; contact face is the wall band between them (one `Prism` face with two loops). Exact. |
| Sleeve | `anchor_w`, `volume`, `thickness` (0.15 × inradius) | Inner surface is the profile offset inward by the thickness, between two annular end rings; contact face is the band. ℓ = V/(A_xsec − A_inner). Exact. |
| Bridge | `anchor_s`, `anchor_w`, `volume` | Cylinder along −n̂(P) from P to the opposite wall point P′ (ray against the profile), radius from V, clipped at both walls. Refused if the ray leaves the profile or |PP′| < 4h. |
| Blob | `centre` (Vec3 expression), `radius` | Sphere clipped by f ≥ 0; contact loops wherever it leaves the domain (zero or more). The general case, and the side-drop seed (section 2.4). |

Drop and Blob use the clip mesher (Task 13); Plug, Sleeve and Bridge build
`Solid` faces and use `meshFaces`. All return a `ShapeMesh`: the free-surface
mesh, the contact loops (vertex index lists) and the seed volume computed with
the same fields the engine uses (free facets plus prism content field).

### 4.6 Interface classifier (CC-8)

Input: free facets of one body (vertex positions and triangles from element
pages), the host `PrismProfile`, and h.

1. Boundary edges (one adjacent free facet) are contact edges; chain them
   into loops (every vertex of degree 2, else `nonmanifold`).
2. Components: facets connected through shared edges.
3. Winding of each loop: the sum of polar-angle steps of its vertices about
   the profile centre, divided by 2π and rounded (|w| ∈ {0, 1}).
4. Patch set of each loop: `prismPatch(x)` for each loop vertex.
5. Occludes: true when two components each have one loop with |winding| = 1.

Default rule table (first match wins):

| Order | Rule | Class |
| --- | --- | --- |
| 1 | no loops | Free drop |
| 2 | 2 components, each 1 loop with \|winding\| = 1 | Plug |
| 3 | 1 component, 2 loops, both \|winding\| = 1 | Sleeve |
| 4 | 1 component, 2 loops, winding 0, loops on two opposite flat (or side) patches | Bridge |
| 5 | 1 component, 1 loop, winding 0, patches include both opposite flats (sides) | Side drop |
| 6 | 1 component, 1 loop, winding 0, patches within one cap (end) | End-cap drop |
| 7 | 1 component, 1 loop, winding 0, patches within one flat (side) | Flat drop |
| 8 | 1 component, 1 loop, winding 0 | Drop |
| 9 | otherwise | Unclassified (signature text) |

On an ellipse, the auto patches `end ±u` act as caps and `side ±v` as flats,
so the same names apply (the Problem 5 report says so).

### 4.7 Continuation and the regime map (CC-11, CC-12)

```
for each geometry value g (regenerate the design):
  for each family f, angle θ (parallel jobs, -p1 workers):
     seed f at V0 (the family's seed-volume list until one converges and is stable)
     branch up:   V = V0 + Δ, V0 + 2Δ, …  until a terminal event or V_max
     branch down: V = V0 − Δ, …           until a terminal event or V_min
     at a terminal event: restore the last accepted dump, Δ := Δ/2, retry;
                          at Δ ≤ Δ_min record the boundary (V_ok, V_fail, cause)
     at a class change:   locate it the same way, record it, continue
winners: on the grid θ_i × V_j, each branch's energy by linear interpolation
         between accepted points; least energy wins; ties are labelled.
```

Each accepted point records: geometry value, family, class, θ, V*, E*,
A_FS*, A_WS*, pressure*, λ_min, negative and neutral counts, events,
iterations, run id and dump path.

### 4.8 Health checks (CC-7)

| Code | Severity | Condition | Message (shortened) | Fix |
| --- | --- | --- | --- | --- |
| `seed_outside` | Error | A FluidShape anchor or centre has f < 0 for its host | "Starting shape is outside the wall" | Move anchor onto the wall |
| `seed_too_big` | Error | Drop radius exceeds the inradius at the anchor | "Too big for a drop here" | Change shape to Plug |
| `host_missing` | Error | `host` is not an unsuppressed Tube wall | "Choose the wall this fluid sits in" | Pick host |
| `profile_not_star` | Error | Profile not star-shaped about its centroid | "Profile too concave for a level-set wall" | none |
| `contact_seam` | Error | A capped-solid (exact faces) contact would cross a segment join | "Contact line would cross from face to face" | Make it a Tube wall |
| `shapes_overlap` | Error | Two unsuppressed FluidShapes overlap | "Only one starting shape can solve at a time" | Suppress the older one |
| `open_end` | Warning | Finite Tube wall, a seed within 2 L_ref of an open end | "Liquid can run out of the open end" | Make the wall infinite |
| `sharp_corner` | Warning | Tangent jump > 1° at a profile join | "A contact line may pin at corner k" | Fillet corners (sketch fillet tool) |
| `guard_missing` | Warning | A free surface can reach a wall that has no guard (exact faces) | "The surface can pass through this wall" | Make it a Tube wall |
| `mesh_coarse` | Warning | Target length > 0.25 × inradius | "Mesh too coarse for this channel" | Set length to 0.1 × inradius |
| `theta_extreme` | Warning | θ < 10° or > 170° | (existing generator text) | none |
| `axial_drift` | Info | Infinite Tube wall | "Liquid can slide along the wall; the axial mode is pinned for stability" | none |
| `symmetry_hidden_modes` | Info | A symmetry plane cuts the model | "Half models can hide unstable modes" | none |
| `no_support` | Error | (existing "has no support under gravity") | unchanged | none |

## 5. User interface

All screens follow the existing Design workspace (dark and light themes,
IBM Plex, ribbon, Browser, Properties, command dialogs, History bar). The
mockups show each screen.

### 5.1 Ribbon placement

| Action id | Tab | Group | Label |
| --- | --- | --- | --- |
| `design.sketch_tool_ellipse` | SKETCH | CREATE | Ellipse |
| `design.place_fluid` | FLUID | PLACE (new, first) | Place fluid (large) |
| `design.checks` | DESIGN | INSPECT | Checks |
| `design.study_regime` | STUDY | MAP (new) | Regime map |
| `design.study_run_regime` | STUDY | MAP | Run map |
| `design.show_regime` | RESULTS | REPORT | Map |

### 5.2 Interactions

**Ellipse tool** (`sketchToolEllipse`).

| Input | Result |
| --- | --- |
| Click 1 | Centre (snaps like Circle) |
| Click 2 | End of the major semi-axis (sets a and rotation; Shift snaps to 15°) |
| Click 3 | Minor semi-axis b (distance from the major axis line) |
| Esc | Cancel the current ellipse; second Esc leaves the tool |
| Dimension tool on the ellipse | Radius → b, Distance centre-to-axis point → a; expressions allowed |

**Extrude dialog** (`designCommandDialog`, Extrude).

| Field | Object name | Values | Behaviour |
| --- | --- | --- | --- |
| Result | `extrudeResult` | Solid, Tube wall (fluid inside), Surface | Tube wall needs a closed profile; it sets role Wall, wall representation `levelset` and shows the contact-angle row |
| Extent | `extrudeExtent` | Distance, Volume, Fill, Through all (infinite) | Through all only for Tube wall; hides the value row and shows Display length |
| Contact angle | `extrudeContactAngle` | expression, default 90 | Writes the angle for the design's liquid on this wall |

**Place fluid** (`fluidPlaceDialog`).

| Input | Result |
| --- | --- |
| Open (ribbon or `P` while a Tube wall is selected) | Dialog docks right; host = selected Tube wall or the only one |
| Shape cards `placeShapeDrop`, `placeShapePlug`, `placeShapeSleeve`, `placeShapeBridge`, `placeShapeBlob` | Select a shape; fields below change; preview updates |
| Hover the host wall in the viewport | Ghost anchor marker follows the cursor (Drop, Bridge) or the axial position (Plug, Sleeve) |
| Click the host wall | Sets `anchor_s`, `anchor_w` (Blob: sets the centre on the wall's inner side) |
| Volume `placeVolume` + mode `placeVolumeMode` (V*, design units) | Preview resizes; the seed volume and the requested volume both show |
| Thickness `placeThickness` (Sleeve) | Inner surface moves |
| Checks strip `placeChecks` | Live CC-7 results for the shape being placed; OK disabled while an error shows |
| OK `placeOk` | One `applyDesignEdit` ("Place drop"); other shapes on the host suppressed with a toast |
| Cancel `placeCancel` / Esc | No document change |

Budget: preview mesh for at most 20,000 triangles in under 150 ms on the
reference machine, else debounce 250 ms and compute on a worker thread; the
UI never blocks.

**Checks** (`designChecksPanel`, status chip `designChecksChip`).

| Input | Result |
| --- | --- |
| Any design edit | Checks recompute (pure, under 20 ms for 50 features); chip shows error and warning counts with colour |
| Click a row | Selects the feature in the Browser and viewport |
| Fix button `checkFix_<code>` | Applies the fix as one Undo entry, named after the fix |
| Generate with errors | Generate is disabled; tooltip names the first error |

**Regime map setup** (`regimePanel`, in the Study dock).

| Field | Object name | Notes |
| --- | --- | --- |
| Families | `regimeFamilies` | Checklist of FluidShapes with a seed-volume list each |
| Contact angles | `regimeAngles` | `10:10:170` or a list |
| V* from, to, step, min step | `regimeVolumeFrom`, `regimeVolumeTo`, `regimeVolumeStep`, `regimeVolumeMinStep` | V* when report scales exist, else design units |
| Geometry parameter, values | `regimeGeometryParameter`, `regimeGeometryValues` | Any non-runtime design parameter; empty for none |
| Events | `regimeEvent_<name>` | Checkboxes, all on by default |
| Engines, budget | `regimeEngines` | Defaults from MR-7 |
| Run, Stop | `regimeRun`, `regimeStop` | Run shows an estimate (jobs × points) and asks if over budget |
| Progress | `regimeProgress` | Per job: family, θ, current V*, accepted points, boundary found |

**Map results** (`regimeMapView`).

| Element | Object name | Behaviour |
| --- | --- | --- |
| Map plot | `regimeMapPlot` | x = V*, y = θ; regions filled by winning class; ties hatched; existence boundaries dashed per family, labelled by cause; hover shows the point's classes and energies |
| Geometry selector | `regimeGeometryValue` | Switches maps between geometry values (AR) |
| E-V plot | `regimeEvPlot` | Branches for the chosen θ, one colour per class, unstable continuation dotted |
| Existence table | `regimeExistenceTable` | Family × θ: V*_low, V*_high, cause at each end |
| Point inspector | `regimePointInspector` | Selected point: class, energies, λ_min, events, run id; `regimeLoadState` loads its dump into the engine and viewport |
| Export | `regimeExport` | CSV and JSON sidecars, PNG of the map |
| Compare | `regimeCompareTrace` | Overlays an approved research trace (RESEARCH › Figures) on the map |

## 6. Physics gates (fixed at the first run; widening needs a recorded reason)

| Gate | Case | Reference | Initial tolerance proposal |
| --- | --- | --- | --- |
| G-CC1 | Plug seed in circular and AR 1.5 tubes, energy at load, no iteration | 2·A_disk − cos θ·P·ℓ | 1e-3 relative at refine 0, falling as h² |
| G-CC2 | Circular tube plug, θ = 30°, 60°, 120°, 150°, V = V_min + 1 and + 2; AR 1.5 slot plug, θ = 60° and 120°, V = 4 and 5 | `plugEnergy`; for the slot, E(5) − E(4) against the prism plug law slope −cos θ · P/A | 1e-3 relative at refine 3 |
| G-CC3 | Drop on the flat of an AR 5 tube, small V | `sphericalCap` energy and contact radius | 1e-3 and 1e-2 relative |
| G-CC4 | Plug minimum volume by `existence_find`, circular tube, same angles | `plugMinimum` (Eq. 1) | 0.05 absolute in V* |
| G-CC5 | Sleeve in a circular tube, θ = 10°, V* = 3 | meniscus oracle | 2e-3 relative energy |
| G-CC6 | Bridge between the flats of an AR 5 tube, θ = 60° | meniscus oracle | 2e-3 relative energy |
| G-CC7 | Every gate model replays in a fresh CLI | same energy | 1e-12 relative |
| G-CC8 | Stability: circular plug stable with 1 neutral pinned; sleeve θ = 50°, V* = 5 stable; sleeve θ = 50°, V* = 2 unstable or not existing | Slobozhanin region (Fig. 4) | exact counts |

## 7. Research targets (`research/jaron-2008`)

| ID | Target | Published reference | Tool |
| --- | --- | --- | --- |
| J-01 | Plug minimum volume vs θ, circular tube | Eq. 1 | evolver + oracle |
| J-02 | Minimum-plug energy vs θ | Eqs. 2-4 | evolver + oracle |
| J-03 | AR 1.0 minimum-energy map | Fig. 6 (trace) | regime map |
| J-04 | Sleeve existence region, AR 1.01 | Fig. 12, Fig. 4 (trace); stable for 0°-59° | regime map |
| J-05 | Sleeve E-V, AR 1.01, 1.1, 1.5 | Fig. 13 (trace) | regime map |
| J-06 | Sleeve exists up to AR 1.7, not at AR 3.0 | text, section IV.B | existence finder over AR |
| J-07 | Flat drop E-V, AR 1.1, 1.5, 3.0, 5.0 | Fig. 10 (trace) | regime map |
| J-08 | Side drop E-V, AR 1.1, 1.5, 3.0, 5.0 | Fig. 11 (trace) | regime map |
| J-09 | AR 1.1 map | Fig. 15 (trace) | regime map |
| J-10 | AR 1.5 map | Fig. 16 (trace) | regime map |
| J-11 | AR 3.0 map | Fig. 17 (trace) | regime map |
| J-12 | AR 1.1: side drop lower energy than plug wherever both exist | text, IV.C.1 | winners table |
| J-13 | AR 1.5: drop-plug boundary is a volume limit for θ > 130°, an energy boundary below | text, IV.C.2 | boundaries table |
| J-14 | E(V) concave on every branch (single interface beats two halves) | text, IV.A.3 | branch second differences |
| J-15 | Bridge and flat drop are never minimum energy (AR 1.1, 1.5, 3.0) | text, V | winners table |
| J-16 | AR 3.0: only plug, end-cap drop and side drop win | text, IV.C.2 | winners table |
| P5-1 | Ellipse geometry table: a, b, A_xsec, L_ref at AR 1.01, 1.1, 1.5, 2.0, 3.0, 5.0 | computed | evaluator |
| P5-2 | Existence ranges per shape per θ per AR (ellipse) | none (original) | regime map |
| P5-3 | Minimum-energy maps per AR (ellipse) | none (original) | regime map |
| P5-4 | Ellipse vs stadium boundary shifts | J-09 to J-11, T-1, T-2 and own stadium runs | report |
| T-1 | AR 2.0 map | thesis Fig. 5.18 (trace) | regime map |
| T-2 | AR 5.0 map | thesis Fig. 5.19 (trace) | regime map |
| T-3 | Plug minimum volume vs θ at AR 1.0, 1.1, 1.5, 3.0, 5.0 | thesis Fig. 5.8 (trace); section 5.4: at AR 5 and high θ, "almost 300% larger" than at AR 1 | existence finder |
| T-4 | Minimum plug energy vs θ, same aspect ratios | thesis Fig. 5.9 (trace); E* equal for every AR at 90° (D-08) | existence finder |
| T-5 | Plug E-V lines at AR 1.1, 1.5, 3.0, 5.0 | thesis Fig. 5.10 (trace); slope −2 cos θ / L_ref (section 2.1) | regime map, prism plug law |
| T-6 | Bridge E-V at AR 3.0 and 5.0 | thesis Fig. 5.2 (trace) | regime map |
| T-7 | Minimum stable bridge between the flats of an AR 5 tube against Langbein | thesis Fig. 5.1, Eqs. 4.19-4.23; limits cross near 31°; Evolver within 4 % | existence finder, MATLAB (`matlab/T-7.m`) |
| T-8 | No bridge at AR 1.1 or 1.5; the first bridge near AR 1.7 | thesis section 5.1.2 (claim) | existence finder over AR |
| T-9 | Mesh-convergence points (four shapes, section 2.4) | thesis Figs. 4.16, 4.17 (trace), Table 4.1 | evolver |
| T-10 | Dimensional maps at AR 1.1, 1.5, 3.0 | thesis Figs. 5.15-5.17 (trace) | report from J-09 to J-11 results |
| T-11 | Jaron's own datafiles against the product at the T-9 points | thesis Appendix A | plain CLI and evolver |

Assumptions: A-01 zero gravity, σ = 1, perimeter 2π; A-02 θ grid 10°-170°
step 10°; A-03 V* step 0.1, boundaries bisected to 0.01; A-04 infinite tube;
A-05 pressure scale L_ref (sourced by D-05); A-06 mesh refined until boundary
V* moves less than 0.02; A-07 "sleeve" = annulus, "droplet" = any wall-bound
drop; A-08 ellipse compared at equal AR and perimeter; A-09 the published
maps come from a 0.1 × 1° (V, θ) grid with lost cases interpolated (thesis
section 4.1), so a trace gate on a published boundary is never tighter than
0.1 in V* or 1° in θ.

## 8. Phases

| Phase | Tasks | Content | Gate at the end |
| --- | --- | --- | --- |
| CC0 | 1 | Decision and research scaffold | JSON parses |
| CC1 | 2-7 | Engine spike, ellipse entity, evaluator functions, prism profile and level sets, Tube wall | Unit suites; spike numbers recorded |
| CC2 | 8-13 | Prism wall fields, FluidShape with the plug start, generator prism contacts, runtime contact angle, plug oracles, physics route part 1 | G-CC1, G-CC2, G-CC7 |
| CC3 | 14-19 | Clip mesher, drop/blob/bridge/sleeve starts, volume ramp and active shapes, design checks, route part 2 | G-CC3; every shape generates and solves |
| CC4 | 20-24 | Classifier, events, acquisition, rigid pins and stability v2, report scales | Unit suites |
| CC5 | 25-30 | Meniscus oracle, continuation, existence runner, regime model and runner, route part 3 | G-CC4, G-CC5, G-CC6, G-CC8 |
| CC6 | 31-34 | MCP operations and tools; agent reproduction packet | **checkpoint A** |
| CC7 | 35-40 | Ellipse tool, Extrude as Tube wall, Place fluid, Checks, Browser/Properties/Results, authoring route | **checkpoint B** (screenshots) |
| CC8 | 41-44 | Regime setup, map plot, map results view, map route | **checkpoint C** (screenshots) |
| CC9 | 45-46 | Templates 16 and 17, docs, coverage, status | Template route |
| CC10 | 47-51 | Campaign (agents with tools; no product code); Task 50 runs the thesis targets, Task 51 writes the report | **checkpoint D** (report) |
| CC11 | 52 | Full regression batch, numerics, package hashes | All pass |

Branching: CC1-CC5 touch `gui/fluid/`, `gui/tests/` and new files only, so
they can start on branch `capillary-channels` from `mcp-research` once the
user's uncommitted Task 43 work is committed. CC6 and later wait for
`mcp-research` Task 45 (RESEARCH tab and Figures view). CC11 runs after
`mcp-research` Task 53 so the package is built once.

## 9. Risks

| Risk | Mitigation |
| --- | --- |
| Evolver's second derivatives (`hessian`, `eigenprobe`) may not support `maximum`, `minimum` or `?:` in constraint formulas | Task 2 tests all three on the real engine before any product code. If one fails, the closed forms switch to `?:`-free forms (squared clamps written with `abs`) and the general sector form waits for a small engine card (recorded as a ruling). |
| Neutral modes make Newton steps singular | Automatic axial pin (CC-9); `hessian_epsilon` unchanged. |
| Clip-mesher slivers at grazing intersections | Snap within 0.05 h before cutting; refuse a seed whose minimum angle is below 5° with "move the anchor or change the volume". |
| States lost by restarting cold (HW3 lesson) | Warm continuation with dump/restore (CC-11). |
| Long regime runs | Parallel workers, run cache (MR-4h), budget prompts (MR-7), per-job resume from the last dump. |
| Event thresholds misplace boundaries | Thresholds are settings; G-CC4 fixes them against Eq. 1 at the first run. |
| Slow or failed convergence at extreme angles on curved walls. The thesis needed a scaled gap-energy term there (D-10), and some low-angle, high-AR runs took about a day (thesis section 6.2). | Seed extreme angles as the thesis did: converge 5° closer to 90°, then continue in θ (N7). G-CC5 (θ = 10°) shows the problem early. If it fails, a gap-area correction for prism contact edges becomes a separate card, recorded as a ruling. |

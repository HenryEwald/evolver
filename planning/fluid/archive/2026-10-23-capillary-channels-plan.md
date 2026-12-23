# Capillary channels: plan

Approved 2026-10-23. D-235 records CC-1 to CC-22. The campaign has produced
the [Problem 5 report](../../../research/jaron-2008/reports/problem5.html) and
the [stock-engine comparison](../validation/CC12-engine-equivalence.md).
The [results review](../../../research/jaron-2008/reports/capillary-channels-review.md)
and [plug diagnostics](../../../research/jaron-2008/reports/plug-diagnostics.md)
track the open physics questions and subsequent checks.

Revised 2026-10-24: the user supplied Jaron's MS thesis. Both sources are now
in `research/jaron-2008/source/` (section 0.1). Changed: U-2 (update note),
section 2.3 (D-04 and D-05 settled, D-08 to D-11 new), new section 2.4,
CC-15 (prism plug law), CC-17, section 4.5 (a Blob is the side-drop seed;
a Drop that large is refused), G-CC2, section 7 (A-09, thesis targets T-1 to
T-11), section 8 (Tasks 50 and 51 swapped so the thesis targets run before
the report) and section 9 (low-angle convergence). The task cards changed to
match: Tasks 1, 12, 13, 15, 45 and 47-51.

Revised 2026-10-29 with guidance from S. H. Collicott, relayed by the user
(U-7 to U-12), and a third source, Collicott, Lindsley and Frazer, *Physics
of Fluids* 18, 087109 (2006), the circular-tube study (section 2.5). The
campaign now solves wetting liquids only, in a true ellipse only. Jaron's
stadium results are compared through their published traces; no stadium
regime map is run. Changed: section 0 (targets, sources, U-1, U-3, U-7 to
U-12), 2.1, 2.2, 2.3 (D-01, D-08, D-10, D-11; D-12 and D-13 new), new 2.5
and 2.6, CC-6, CC-8 to CC-10, CC-12, CC-17, new CC-21 (gap energy) and CC-22 (split
sleeve), 4.4 to 4.8, 5.2, section 6 (wetting angles; G-CC9 to G-CC11
new), section 7 (scope column; C-01 to C-07 and P5-5, P5-6 new), section 8
and section 9. Task cards changed to match: Tasks 1, 2, 10, 12, 13, 15, 18,
19, 21, 23, 28-30, 34, 36, 45 and 47-51.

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

**First targets** (reordered 2026-10-29, U-7 to U-12).

1. Answer the course problem in a true elliptic tube, wetting liquids only:
   "5. Elliptic tube: droplet vs. plug vs. sleeve. Compare to Jaron's
   thesis. (a) Ranges of existence for each shape. (b) Which shape is
   minimum energy where there are multiple solutions?" Existence is mapped
   first and reviewed; the energy comparison follows (U-11).
2. Validate on the circular tube (AR 1.0), where the ellipse and the stadium
   coincide: S. H. Collicott, W. G. Lindsley and D. G. Frazer,
   *Zero-gravity liquid-vapor interfaces in circular cylinders*, Phys.
   Fluids 18, 087109 (2006) (section 2.5), plus the plug formulas and the
   AR 1.0 and AR 1.01 results of Jaron and Collicott.
3. Compare the elliptic results with J. M. Jaron and S. H. Collicott,
   *Two-phase Static Capillary Phenomena in Flattened Tubes*, AIAA 2008-826,
   and Jaron's thesis (section 2.4): their stadium-section ("flattened")
   tube, six shapes, and minimum-energy maps at AR 1.1, 1.5, 2.0, 3.0 and
   5.0. The comparison uses their published traces. Reproducing the stadium
   maps, bridges and the thesis datafiles is deferred (section 7).

### 0.1 Sources

All three PDFs are local copies in `research/jaron-2008/source/`. They are not
committed: `research/.gitignore` ignores `*/source/` (MR-17). Cite them by
these paths and hashes.

| File | Document | SHA-256 |
| --- | --- | --- |
| `source/jaron-collicott-2008.pdf` | J. M. Jaron and S. H. Collicott, *Two-phase Static Capillary Phenomena in Flattened Tubes*, 46th AIAA Aerospace Sciences Meeting, AIAA 2008-826, DOI 10.2514/6.2008-826. 18 pages. The downloaded file was named `jaron-collicott-2012-…`; it is the 2008 paper. | `c77e6ae6e6baff1c567f40df2d4475ade4fcb17779dc76204cad3d81855ef008` |
| `source/jaron-2007-ms-thesis.pdf` | J. M. Jaron, *Static Two-Phase Solutions in a Laterally-Compressed Circular Cylinder in Zero Gravity*, M.S. thesis, Purdue University, August 2007 (paper ref. 24). 135 PDF pages with a text layer. Unnumbered divider pages shift the page numbers: thesis pages 1-70 (main text) are PDF page n + 12, the references (71-72) n + 13, and Appendix A (73-121) n + 14. | `5b21af429409215283a9de7bf7994923e98229edad9dea4807207eb524b57940` |
| `source/collicott-lindsley-frazer-2006.pdf` | S. H. Collicott, W. G. Lindsley and D. G. Frazer, *Zero-gravity liquid-vapor interfaces in circular cylinders*, Phys. Fluids 18, 087109 (2006), DOI 10.1063/1.2345026. 8 pages with a text layer. Supplied by the user on 2026-10-29 (downloaded as `PhysFluids_18_087109.pdf`); Collicott recommended it as context. | `b0a2c613ba2902294abe89787ff34de3027c11e8a7b8fed9c6f351af93e2ad8e` |

Trace a figure that appears in both from the paper (the published
reference). Trace thesis-only figures from the thesis. Trace circular-tube
figures from the 2006 paper, the original publication of those results.

**The user's choices (2026-10-23):**

| ID | Choice |
| --- | --- |
| U-1 | Both cross-sections: the stadium reproduces the paper exactly; a true ellipse answers Problem 5. The ellipse is matched to Jaron by aspect ratio at constant perimeter 2π. **Narrowed 2026-10-29 by U-12:** the campaign solves the ellipse only. The product keeps the slot level set (CC-3), and the gates still use it where only a flat wall has a known answer (G-CC3, G-CC6). |
| U-2 | Try to get Jaron's MS thesis. It is not online: Collicott's student list names it (August 2008) with no PDF, and no repository holds it. Plan the paper targets now and keep thesis target slots (T-1 to T-3) that unblock when the PDF is placed in `research/jaron-2008/source/`. **Update 2026-10-24:** the user supplied the thesis (section 0.1). The slots became thesis targets T-1 to T-11 (section 7), and none is blocked. **2026-10-29:** T-6 to T-11 are deferred (U-7, U-12). |
| U-3 | All six shapes. The Problem 5 answer groups the drop subtypes. **2026-10-29:** the product still builds all six starting shapes. The Problem 5 campaign uses drop, plug and sleeve (connected and split, U-9). Bridge and flat-drop targets are deferred. |
| U-4 | Physics first: walls, starting shapes, classifier, stability and the existence finder are validated against known answers (and usable by agents over MCP) before the user-facing UI is built on them. |
| U-5 | Everything must be generic (any sketch profile, any starting shape, any study), not tube-specific, and user friendly, with warnings when walls will not constrain the fluid. |
| U-6 | Implementers are small-context agents. Work is cut into task cards with exact interfaces, interaction tables and object names. |

**Collicott's guidance, relayed by the user (2026-10-29):**

| ID | Guidance | Effect on the plan |
| --- | --- | --- |
| U-7 | Stick with wetting liquids. | Campaign angles are 10°-80° in 10° steps (A-02). Engine gates use θ < 90° only. Nonwetting targets are deferred (J-13). The oracles keep both branches because they are pure formulas, and the Checks panel reports θ ≥ 90° on a Tube wall as unvalidated (`theta_unvalidated`, 4.8). |
| U-8 | The liquid will migrate to the small sides. | A wetting liquid gathers at the ends of the major axis, where the wall curvature is largest (2.6). A Drop's default anchor is that end (4.5). On a profile without straight segments, no in-plane pin holds a drop on a side, so the drift stays visible (CC-9). G-CC11 and P5-5 test the claim. |
| U-9 | The sleeve has liquid on top and bottom, split. | In the ellipse, the sleeve family includes a split sleeve: two separate pieces of liquid, one at each end of the major axis ("top and bottom" when that axis is drawn vertically). It is a derived family (CC-22). G-CC10 and P5-6 test it. |
| U-10 | Use chapter 10 of the Collicott guide for the concave wall. `convex` will be needed to account for the area gap next to the curve. | The inside of a tube is a concave wall for the liquid, so a straight contact edge cuts a gap between itself and the wall. Tube-wall contact constraints are declared `CONVEX` with Brakke's gap energy (CC-21; `reference/collicott-guide/ch10-11-curved-walls-nonnegative.md`). |
| U-11 | Look for existence first, then minimum energy. | The regime map runs in two stages: existence (branches and limits) and then energy (winners) (CC-12). The campaign stops for a review of the existence ranges before it compares energies (Task 49). |
| U-12 | Use a true ellipse, not a stadium. | Every Problem 5 run uses the Ellipse profile. Jaron's stadium results are compared through published traces, with a review gate (section 7). Own stadium maps are deferred. |
| U-13 | Option B (2026-11-11): replay less. | From Task 48 on, `replay_cli` runs only for the points a report cites and the runs at each boundary's `v_ok` and `v_fail`. Other points stay in the tables as `replay: not_run`, and no claim rests on them alone. Task 47 kept full replay. |
| U-14 | Option B: a smaller grid, and quarantine instead of stopping. | Task 49 runs AR 1.1, 1.5 and 3.0 at θ = 10°, 20°, 40°, 60° and 80°. AR 1.01, 2.0 and 5.0, with T-1, T-2, J-12 and J-16 where they depend on them, are deferred and listed in the report. A failed point or replay is quarantined with its evidence and the rest continue. A run stops only when a fault blocks every remaining job, when accepted evidence turns out invalid, or when the budget would be exceeded. Campaigns run through `research/tools/campaign.py`. |
| U-15 | Session-2 decisions (2026-11-13). | Fix the existence tool before Tasks 48-50 (F-S2B, commits e4aac339 and dfefb751: warm reruns on a signature change, an energy jump or a terminal cause). The noise band proposed as F-S2A was not built: the false high-angle limits were a mesh artifact (R-78). Re-baseline the circle first. Budget 195 h for the re-baseline and Tasks 48-50 (407 h total), disk 32 GB. Task 48 is trimmed to about 40 h: J-05 at AR 1.1 and 1.5 for θ = 10° and 60°, J-06 at θ = 10° for AR 1.5, 2.0 and 3.0, and J-04 deferred with AR 1.01. In Task 49, sleeves run only at θ = 10° and 20°, where the annulus can win (C-06). The Fig. 8 and Fig. 12 trace offsets (about 2 px low) are recorded as trace limitations, not retraced. Evidence: `.sdd/capillary-channels/session2-triage.md`. |
| U-16 | Pictures of the states (Henry, 2026-11-15). | The final report shows a rendered picture of each shape family at a representative volume and angle, and of the interesting cases: each existence limit's last accepted state and first failed state, the end drop's class change, side drops migrating to the ends (U-8), a connected sleeve draining off the flats into the split sleeve (U-9), and the AR 3.0 contact-line fold. Pictures are rendered from the saved dumps with a fixed script, so they need no attached GUI and are reproducible. They are display-only evidence; the numbers stay on the result tables. |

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
| N12 | Content | `research/jaron-2008` (circular-tube targets, Problem 5 targets, comparisons with the paper and thesis), templates 16 and 17 (17, the elliptic tube, carries the regime block), user-guide sections. |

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

The ellipse is the campaign geometry (U-12). The stadium formulas stay
because Jaron's traces are stated in them and the gates use the slot.

Energy (zero gravity, σ = 1): E = A_FS − Σ cos θ · A_WS (paper Eq. 16;
2006 paper Eq. 11). With a prism level-set wall (section 4.3), the wetting
edge field integrates the wetted area exactly. A_FS is the facet area plus
Brakke's gap energy at `GAP_CONSTANT` 1, which estimates the free-surface
area missing between each straight contact edge and the concave wall (CC-21).
Every reported and compared energy uses gap constant 1, so energies of
different shapes are directly comparable.

### 2.2 The six shapes and how each one stops existing

| Shape | Signature (section 4.6) | Limits seen in the paper | Event that detects it |
| --- | --- | --- | --- |
| Plug | 2 free-surface components, each one contact loop winding once about the axis | Minimum volume (line ABC, Eq. 1): menisci touch (θ < 90°) or the wetted band shrinks to zero (θ > 90°) | `self_proximity`, `loop_proximity` |
| Sleeve (annulus) | 1 component, 2 loops each winding once | Lower and upper stability lines (GHI; Fig. 4, Fig. 12); core closing gives a plug | `unstable`, `self_proximity` |
| Bridge | 1 component, 2 loops not winding, on opposite flats | Minimum (GH) and maximum (HI) volume | `unstable`, `self_proximity`, `class_change` |
| End-cap drop | 1 component, 1 loop not winding, on one cap only | Contact line reaches a flat: becomes a side drop | `class_change` |
| Flat drop | 1 loop on one flat only | Maximum volume JKI: touches the opposite plate, reaches a cap, or goes unstable | `wall_touch`, `class_change`, `unstable` |
| Side drop | 1 loop touching both flats (and one cap) | Maximum volume DEF: unstable, or (AR 1.1) the contact line touches the second cap | `unstable`, `wall_touch`, `class_change` |
| Split sleeve (ellipse, U-9) | 2 bodies, each 1 component with 1 loop not winding, at opposite ends of the major axis | Exists while each half (an end drop of V/2) exists and the halves stay apart; when they meet, the liquid becomes a connected sleeve or a plug | derived from the end-drop branch (CC-22); `mirror_touch` |

In a circular tube (2006 paper), a wetting drop's maximum volume has two
causes. Below about 20°, the contact line spreads around the whole
circumference until it meets itself on the far side, so the drop becomes an
annulus. Above about 20°, the drop goes unstable first. The first cause is
`loop_proximity` within one loop (CC-10). The same wrap ends an end drop in
the ellipse.

On the ellipse, the auto patches `end ±u` act as caps and `side ±v` as flats
(4.6), but the sides are curved. A "flat drop" or "side drop" placed there
drifts toward an end (U-8). If it converges at a side, that state is
expected to be unstable.

A shape "exists" at (V, θ) when a converged state of that signature has no
negative eigenvalue of the constrained Hessian after rigid-mode pins (CC-9).
The minimum-energy shape at (V, θ) is the existing shape with the least
energy (CC-12).

### 2.3 Discrepancies found while reading

These go into `research/jaron-2008/research.json` in Task 1. The campaign
settles each one with evidence.

| ID | Finding | How it is settled |
| --- | --- | --- |
| D-01 | Eq. 13 writes E_T = σ(A_FS + A_WS cos θ) + C. Eqs. 12 and 16 have the minus sign. | Use the minus sign (the engine's wetting energy is −cos θ·A_WS); G-CC1 checks the sign at load. The 2006 paper (Eqs. 8 and 11) also has the minus sign. |
| D-02 | Eqs. 1 and 4 print "0° ≤ θ ≥ 90°" and "≤ 90° ≤ θ ≥ 180°". | Read as 0° ≤ θ ≤ 90° and 90° ≤ θ ≤ 180°. Rederived from spherical caps (cap radius R/cos θ, height R(1 − sin θ)/cos θ, valid on both sides of 90°); Task 12 tests both branches and continuity at 90°. |
| D-03 | Section I.B.1 calls the dimensional volume V* (V = V*/R³); Eq. 15 calls the nondimensional volume V*. | The product and this project use V* for the nondimensional volume (Eq. 15). |
| D-04 | Reference 24 dates the thesis August 2007; Collicott's student list says August 2008 and the plural "Cylinders" in the title. | **Settled by the thesis title page:** "Static Two-Phase Solutions in a Laterally-Compressed Circular Cylinder in Zero Gravity", August 2007 (singular "Cylinder"). Reference 24 is correct. Status `resolved`. |
| D-05 | "Capillary pressure non-dimensionalized by L_C/σ": L_C is not defined. | **Settled by the thesis:** Appendix A defines `Lc = sqrt((4*Lf*re + pi*re^2)/pi)`, which is L_ref. A-05 is now sourced. Status `resolved`. |
| D-06 | Problem 5 says "elliptic tube"; Jaron's tube is a stadium. | Resolved by U-1: run both at equal AR and perimeter. |
| D-07 | Section IV.C.1: at AR 1.1 "the annulus does not exist for volumes below approximately one". In Fig. 15, the annulus region starts near V* ≈ 1.6 (point G). The thesis (section 5.4.1, Fig. 5.12) has the same text and figure. | Compare with the AR 1.1 sleeve existence run (target J-05). |
| D-08 | Thesis Fig. 5.9 shows the minimum plug energy E* = π at θ = 90° for every AR, and section 5.4 says it equals "the area of a circle with a radius of unity". A full plug has two menisci: Fig. 5.10's θ = 90° line is near 2π, and Eq. 3 gives A_FS = 2πR² at 90°. Fig. 5.9 seems to plot one meniscus of the plug model, which has a z = 0 symmetry plane (section 4.4.2). | The product reports full-plug energies. T-4 compares E*/2 with Fig. 5.9 and E* with Fig. 5.10, and records which convention fits. The 2006 paper supports the full-plug reading: its 90° plug line is "two flat disks spanning the tube, or Ẽ = 2π" (section III.A, Fig. 7). |
| D-09 | Thesis Eq. 4.18 is garbled: "E_plug = A_FS − (P_TUBE z_add) + (A1s + A1c + A2s + A2c) cos θ". | Read it as E = E_min − cos θ · P · z_add with z_add = (V − V_min)/A_xsec: the menisci stay the same and the wetted band grows. Task 12 implements this as the prism plug law; T-5 tests it against Fig. 5.10. |
| D-10 | The published energies include a gap-energy term with a per-case factor `ec` (thesis section 4.2.2): raised until the surface converges, then lowered. The plug datafile uses ec = 10 for θ < 15° and ec = 4 for θ > 154°; the side-drop datafile uses 100 and 10. The paper does not mention the term, and its size is not reported. | **Revised 2026-10-29 (U-10):** the product now uses the same kind of term, Brakke's gap energy on a `CONVEX` contact constraint (CC-21). It may raise the gap constant while evolving, as Jaron raised ec, but it reports every energy at gap constant 1. T-9 and T-11, which would compare energies at fixed points, are deferred with the stadium work. Offsets at extreme angles are recorded, not tuned away. |
| D-11 | The thesis solved the plug and annulus with symmetry planes (section 4.3). A half or quarter model cannot show an antisymmetric unstable mode, so the published annulus limits (GHI) can be wider than full-model limits. | The product solves full models (CC-9). The 2006 paper also computed full three-dimensional drops and showed half views only for illustration. In J-04 and J-05, a sleeve boundary that differs from the trace is rerun with a symmetric model before it is called a mismatch. |
| D-12 | The 2006 paper's worked example (section III.A) gives a V = 5 plug at θ = 20° "energy −5" and two plugs of V = 2.5 "−0.2 (2) ≈ −0.4". Its Eqs. 13-16 with R_T = 1 give V_min = 1.840259, E_min = 1.095353, E(5) = −4.843018 and E(2.5) = −0.144555 (computed 2026-10-29). | Read as values rounded from Fig. 7. The conclusion (one plug beats two) holds either way. Task 12 tests the computed values. |
| D-13 | The paper's AR 1.0 map (Fig. 6) and the 2006 paper's circular-tube map (Fig. 16, regions OBCKO, OKIO and above IKC) cover the same problem. It is not stated whether Fig. 6 is a redrawing of Fig. 16. | J-03 traces both and records whether their wetting halves agree within A-10. |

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

### 2.5 What the 2006 Physics of Fluids paper adds

Collicott, Lindsley and Frazer (2006) solve the circular tube (R_T = 1, so
perimeter 2π and L_ref = 1, the AR 1.0 case of this plan) for every contact
angle. They compare four solutions: the free sphere, the wall-bound drop
(full three-dimensional Evolver models), the axisymmetric annulus (sleeve)
and the axisymmetric plug. Only the wetting half (θ < 90°) is used here
(U-7). The angles in parentheses are the paper's.

| Item | Content | Used by |
| --- | --- | --- |
| Eqs. 12-16 | Plug: R = R_T/cos θ, V_min (Eq. 13), E = A_end − A_wet cos θ with A_end = 4πR_T²/(1 + sin θ) and A_wet = 4πR_T²(1 − sin θ)/cos θ. These are the paper's Eqs. 1-4 with the inequalities printed correctly (D-02). | J-01, J-02 |
| Fig. 6 | Limits against θ: plug minimum volume, drop maximum volume, annulus maximum volume. The free sphere that fills the tube is V = 4π/3 ≈ 4.19. | C-01, C-02 |
| Fig. 7, section III.A | Plug energy lines; slope −2 cos θ; pressure 2 cos θ, independent of V; worked example (D-12) | C-07 |
| Figs. 8-10 | Annulus energy against V (each curve concave, through the origin) and pressure; Fig. 9 compares one θ = 0 annulus with two half-volume annuli | C-03, C-06 |
| Figs. 12-14 | Drop energy, drop energy over the free-sphere energy at equal volume, drop pressure (10°-170°) | C-04 |
| Fig. 15 | Energy of drop, annulus and plug at θ = 10°, 60° (and 120°) | C-05 |
| Fig. 16 | Minimum-energy map. Drop in region OBCKO, annulus in OKIO, plug above IKC. Limit curves CAL (plug minimum), CEFMO (drop maximum), HJ (annulus maximum). | J-03 |

Claims to test (wetting half):

- The drop's maximum volume peaks near θ = 20°. Below about 20°, the
  contact line wraps the circumference (Fig. 11, θ = 10°). Above about 20°,
  the limit is an instability, and past it the drop becomes a plug.
- The annulus can exist at larger volumes than the drop only for θ below
  about 13°. It is the minimum-energy solution only in a small region below
  about 21°.
- The free sphere is never the minimum-energy solution.
- Every energy curve is concave, so one volume always has lower energy than
  two smaller volumes with the same total. This is the evidence behind J-14
  and CC-22.
- A drop does not exist at θ = 0. It tends to the annulus or the plug.
- Stated uncertainty: about ±0.05 in volume for the drop and annulus limits
  and for curve IKC, and about ±1° for curve OK. Below 10°, the drop maximum
  is poorly resolved because straight contact edges represent the curved
  contact line badly (A-10; the gap of CC-21).
- No liquid bridge across a diameter was ever found in the circular tube.

### 2.6 Expected physics in the elliptic tube (U-8, U-9)

These are expectations to test, not assumptions.

- **Migration to the ends.** A wetting liquid lowers its energy by wetting
  where the wall curves most, so a drop collects at an end of the major
  axis. Seeds start there by default. A drop seeded on a side either drifts
  to an end during the solve or, if it stays by symmetry, has a negative
  eigenvalue along the profile (G-CC11, P5-5).
- **Split sleeve.** As AR grows or V falls, the sleeve thins over the flatter
  sides and splits into two pieces, one at each end. With no phase change
  (2006 paper, assumption 4), the two pieces cannot exchange liquid, so each
  keeps V/2 and is an end drop of V/2. The split sleeve's energy is
  therefore 2·E_end(V/2) (CC-22). Because E(V) is concave, the split sleeve
  never beats a single end drop of V where one exists. It can matter above
  the end drop's maximum volume, where it competes with the plug.
- **Connected sleeve.** Jaron found the stadium sleeve up to about AR 1.7
  (J-06). The ellipse value is found, not assumed.

## 3. Decisions

| ID | Decision |
| --- | --- |
| CC-1 | **Generic toolkit, first campaign.** Every feature is generic: any star-shaped extruded profile, any starting shape, any regime study. Jaron and Problem 5 are the first campaign and the acceptance evidence, like MR-n for Veal. No feature is keyed to "tube" or "AR" names. |
| CC-2 | **Prism wall is one face.** An Extrude with `dims["tube"] = "inside"` (the Tube wall result) evaluates to one lateral face of a new `SurfaceType::Prism`, carrying a `PrismProfile` (`gui/fluid/prismwall.h`). Contact lines move freely across tangent-continuous joins of the profile. The face keeps a display patch per profile segment. Capped solids keep their exact per-segment faces, and their generated bytes do not change. |
| CC-3 | **Prism level set.** f(u, v) > 0 on the liquid side, zero on the wall, in model units. Closed forms for a circle, slot, ellipse and rounded rectangle (section 4.2). Any other profile of lines, arcs and ellipses that is star-shaped about its area centroid uses angular sectors from that centroid, one closed-form piece per segment, selected with `?:` on `atan2`. A tangent jump above 1° at a join is a sharp corner: a warning ("a contact line may pin at corner k"), never a refusal. A profile that is not star-shaped is refused with the reason. Splines in a general profile are out of scope for v1 (refused with "fillet or replace the spline", like R6 before Task 62a). |
| CC-4 | **Prism wall fields.** For a density ρ on the wall, the edge field is w = G·t̂ with t̂ = n̂ × a and G = ∫₀^w ρ dw′, where a is the extrusion axis, w = a·(x − c) the axial coordinate and n̂ the liquid outward unit normal (into the wall). Then (curl w)·n̂ = ρ on the wall, the convention of `planeField` and `revolutionField`, so `FieldText` and every caller's sign stay as they are. G is closed form for Wetting, Content, Gravity, GravityGradient and Pin (section 4.3). The 1D integral order is at least 4 when a prism contact exists. |
| CC-5 | **Infinite extent.** `dims["extent"] = "infinite"` gives a wall with no end loops. `dims["display_length"]` (default 4 × the profile's largest dimension) only sets the drawn length. Axial translation is always a neutral mode of an infinite prism and is pinned automatically (CC-9). |
| CC-6 | **Fluid shapes.** New `FeatureKind::FluidShape` (JSON `"fluid_shape"`), role Liquid or Gas, with dims `shape` (`drop`, `plug`, `sleeve`, `bridge`, `blob`), `host` (the wall feature id), `anchor_s` (profile arclength fraction 0-1; the default 0 is the profile's first point, which on an ellipse is the end of the major axis, U-8), `anchor_w` (axial position), `volume` (expression), `volume_mode` (`physical` or `normalized`), and per-shape keys (section 4.5). The GUI builds an explicit starting mesh and contact loops: plug and sleeve exactly, the others by clipping a primitive with the host's level set. Contact faces are `Prism` faces with the host's profile, so the generator's ordinary contact search finds them; exact face coincidence is no longer required. The body's starting volume is the seed volume; `fluid_solve` ramps it to the requested volume in 10 steps. |
| CC-7 | **Design health checks.** One pure function, `designChecks(const FluidDesign &) → QVector<DesignCheck>`, with fixed codes (section 5.3). The Checks panel and the status chip show it live; the generator calls it too: errors block generation, warnings join the study warnings. Each check may carry one Fix that edits the design through `Shell::applyDesignEdit`. |
| CC-8 | **Interface classifier.** A converged state's signature is: free-surface components, contact loops per component, the winding number of each loop about the channel axis, the wetted patch set of each loop, and whether the liquid occludes the channel. An ordered rule table maps a signature to a class (section 4.6). Patch names come from the profile (auto names: `flat ±v`, `cap ±u`, `end ±u`, `side ±v`; editable in Properties). The output is advisory, like MD-2: engine values (energy, volume, areas, eigenvalues) stay authoritative. The classifier works on one body; the two-body split sleeve is a derived family (CC-22), not a classifier rule. |
| CC-9 | **Stability v2.** Rigid-mode pins are `fixed` named quantities holding a body's first moment along a direction d, added automatically: the axis of an infinite prism always, plus in-plane directions while the wetted patch set lies on one straight (zero-curvature) segment, plus the angular direction for a circular profile. The sides of an ellipse are curved, so a drop there gets no in-plane pin and its drift toward an end stays visible (U-8). `eigenprobe 0` counts and `ritz(-1e-3, 6)` give λ_min. An eigenvalue below −ε is negative, \|λ\| ≤ ε is neutral, with ε = 1e-6 in model units (the existing probe value). Gap energy has no Hessian (engine error 1604, `src/hessian.c`), so the stability command first sets `gap_constant := 0`, which also clears the convex flag (`src/evalmore.c`). It then re-converges, probes, restores the gap constant and re-converges again (CC-21). Studies without pins keep today's command and text. |
| CC-10 | **Events.** `unstable` (one or more negative eigenvalues), `wall_touch` (a free vertex with f < 0.25 h), `self_proximity` (two non-neighbouring free facets closer than 0.5 h), `loop_proximity` (vertices of two different contact loops closer than 0.5 h, or two vertices of one loop closer than 0.5 h while at least 8 loop edges apart both ways round the loop: the contact line wrapping round the tube, 2.2), `mirror_touch` (a vertex within 0.5 h of the plane through the profile centre perpendicular to the anchor direction; not terminal for the drop itself, but terminal for a split sleeve derived from it, CC-22), `class_change` (signature differs from the previous point; not terminal), `solve_failed` (no convergence within the schedule, or a mesh audit failure), `range_end`. h is the mean edge length. Thresholds are settings with these defaults. |
| CC-11 | **Continuation.** Existence limits come from warm continuation: from an accepted state, step V* by Δ, ramp the target, solve, classify, check events. A terminal event restores the last accepted dump and halves Δ until Δ ≤ Δ_min (default 0.01); the boundary is then the bracket (last accepted, failed) with its cause. Both directions run from the seed volume. If a cold seed fails at V0, the runner tries the family's seed-volume list in order. A class change is located the same way, recorded, and continuation goes on. |
| CC-12 | **Regime map, existence first (U-11).** Settings: families (FluidShape feature ids), derived families (CC-22), contact angles (list or `from:step:to`; default `10:10:80`, U-7), V* range and step, an optional geometry parameter with values (each value regenerates the design), event switches, a tie tolerance, and the stage. Stage `existence` runs jobs per (geometry value, family, θ) in parallel `-p1` worker engines inside the MR-7 budget. It writes `points.csv` and `boundaries.csv`, each with a JSON sidecar and provenance, and no winners. Stage `energy` runs no engine. It reads a finished existence output, adds the derived families and writes `winners.csv`. The winner at a grid point is the existing class with the least energy, by linear interpolation along each branch; energies within the tie tolerance (1e-6 relative + 1e-9 absolute) are a tie. The energy stage refuses an existence output whose sidecar says `"complete": false`, or one built from a different design hash. |
| CC-13 | **Report scales.** Optional design block `report_scales` with `length` (expression) and `label`. The advisory evaluator gains `ellipticE(m)` and `ellipticK(m)` with the engine's names and parameter convention (m = k², `src/userfunc.c`). A report-scale expression may also use the measure names `area_<sketch>` and `perimeter_<sketch>` (the sketch name made an identifier) of every closed sketch profile; they exist only there, so sketch dimensions cannot depend on them. Results and studies show V*, E*, A* beside physical values, and volume inputs accept V*. |
| CC-14 | **Runtime contact angle.** When a contact-angle expression is exactly the name of a runtime design parameter, the generated wetting integrand uses that parameter directly, so sweeps and regime runs set θ with `name := value`. Otherwise the generated bytes are unchanged. |
| CC-15 | **Oracles.** `plugMinimum(θ, R)` (Eqs. 1-4), `plugEnergy(V, θ, R)` (E = E_min − 2 cos θ (V − V_min)/R in a circular tube), the prism plug law `plugEnergyPrism(V, θ, P, A, V_min, E_min)` (E = E_min − cos θ · P (V − V_min)/A in any prism tube; thesis Eqs. 4.17-4.18 as read in D-09), and an axisymmetric meniscus integrator for a bridge between parallel plates and a sleeve in a circular tube (Collicott guide App. E form). The existing `sphericalCap` covers a drop on a flat. |
| CC-16 | **MCP.** New curated tools `checks_get`, `stability_check`, `existence_find` (job) and `regime_map_run` (job). `design_edit` gains operations `tube_wall`, `place_fluid`, `report_scales` and `regime_settings`; `topology_get` gains `mode: "interface"`. Catalog minor version bump (AG-15). Upkeep follows `gui/mcp/AGENTS.md`. |
| CC-17 | **Research project.** `research/jaron-2008` holds the targets of section 7 whose scope is `validate` or `compare`: paper targets J-n, circular-tube targets C-01 to C-07, Problem 5 targets P5-1 to P5-6 and thesis targets T-1 to T-5. Deferred targets stay in the plan only. `research.json` keeps the paper as `source` and lists the three PDFs with their hashes in an added `sources` array (section 0.1). PDFs, published crops and datafiles extracted from the thesis stay in the ignored `source/` folder and are never committed (MR-17); the committed record is the extraction recipe and the hashes. |
| CC-18 | **Order and checkpoints (U-4).** Physics and MCP first (CC1-CC6), then checkpoint A: an agent reproduces Eq. 1, the plug energy law and one Fig. 12 point over MCP. Checkpoint B after the authoring UI (screenshots), C after the study UI (screenshots), D after the campaign report. Approval is never inferred. |
| CC-19 | **Ellipse entity.** `EntityKind::Ellipse` (JSON `"ellipse"`): `centre` (point id), `a` (point id at the end of the major semi-axis; it sets the major radius and the rotation), `radius` (the minor semi-axis b). A Radius dimension on an ellipse sets b; a Distance from the centre to the axis point sets a. Elliptical arcs are deferred. |
| CC-20 | **One active starting shape.** Several FluidShapes may share a host. Ordinary Generate uses the unsuppressed ones; Place fluid suppresses other shapes on the same host and says so. The regime map uses every listed family regardless of suppression. Overlapping unsuppressed shapes are a Checks error. |
| CC-21 | **Gap energy on concave walls (U-10).** A Tube wall has `dims["gap_constant"]` (expression, default `1`). When it is not 0, the generated contact constraint is `CONVEX`, and the datafile header has `GAP_CONSTANT` with the value. The one-sided guard (4.4) is never `CONVEX`, because the manual warns against convex one-sided constraints (`doc/constrnt.htm`). `fluid_solve` may evolve with a larger evolve constant (`dims["gap_evolve"]`, default equal to `gap_constant`; Jaron's ec, D-10). It ends with `gap_constant := <gap_constant>; g 5`, so reports and comparisons use the reporting value. Brakke's gap energy (`gap_energy` in `src/method4.c`) is scaled to best approximate the true area between the edge and the wall at constant 1. It adds no volume, and the missing gap volume is O(h³) per edge. Axial contact edges have no gap (s·∇f = 0). Hessian commands need the gap off (CC-9). The engine cannot read `gap_constant` (error 2385, set-only), so every reset writes the design's value. The fallback, if Task 2 or G-CC9 shows the gap-off probe moves a limit by more than A-10, is chapter 10.3's explicit gap integrals, which work with Hessians. They are closed form for a circle (sector minus triangle) and an ellipse ((AB/2)(Δt − sin Δt) in the eccentric anomaly t). That fallback becomes its own card, recorded as a ruling. |
| CC-22 | **Split sleeve (U-9).** A derived regime family `split:<drop family>` with factor 2: E_split(V) = 2·E_drop(V/2), and the free and wetted areas double in the same way. It exists at V where the drop branch has an accepted point at V/2 with no `mirror_touch` (the two mirror-image halves stay apart). Its upper limit is the first V/2 where the drop branch records `mirror_touch` or ends, with that cause. Two separate bodies are correct physics: with no phase change the pieces cannot exchange liquid. One body with two components would show the exchange as a false negative eigenvalue, because E(V) is concave. G-CC10 checks the derivation against a direct two-body run. |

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
f < 0.25 h). The guard is never `CONVEX`; only the contact constraint
carries the gap energy (CC-21).

### 4.5 Starting shapes (CC-6)

| Shape | Keys (defaults) | Construction |
| --- | --- | --- |
| Drop | `anchor_s` (0: the major-axis end on an ellipse, U-8), `anchor_w`, `volume` | Sphere of radius r centred on the wall point P(anchor), clipped by f ≥ 0. r starts at (3V/2π)^(1/3) and is corrected by two secant steps on the clipped volume. Refused if r exceeds the profile's inradius ("too big for a drop here: use Plug or Blob"). |
| Plug | `anchor_w`, `volume` | Two planar cross-section disks at w = anchor_w ± ℓ/2 with ℓ = V/A_xsec; contact face is the wall band between them (one `Prism` face with two loops). Exact. |
| Sleeve | `anchor_w`, `volume`, `thickness` (0.15 × inradius) | Inner surface is the profile offset inward by the thickness, between two annular end rings; contact face is the band. ℓ = V/(A_xsec − A_inner). Exact. |
| Bridge | `anchor_s`, `anchor_w`, `volume` | Cylinder along −n̂(P) from P to the opposite wall point P′ (ray against the profile), radius from V, clipped at both walls. Refused if the ray leaves the profile or \|PP′\| < 4h. |
| Blob | `centre` (Vec3 expression), `radius` | Sphere clipped by f ≥ 0; contact loops wherever it leaves the domain (zero or more). The general case, and the side-drop seed (section 2.4). |

The split sleeve has no starting shape of its own. It is derived from the
end-drop branch (CC-22). G-CC10 builds it directly as two Drops of V/2, at
`anchor_s` 0 and 0.5, which are two separate liquids and therefore two bodies.

Drop and Blob use the clip mesher (Task 14); Plug, Sleeve and Bridge build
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
so the same names apply (the Problem 5 report says so). The report calls an
ellipse "End-cap drop" an end drop. A "Flat drop" or "Side drop" on an
ellipse is a drop away from the ends, expected to drift there or be unstable
(2.6).

### 4.7 Continuation and the regime map (CC-11, CC-12)

```
stage existence (engines):
for each geometry value g (regenerate the design):
  for each family f, angle θ (parallel jobs, -p1 workers):
     seed f at V0 (the family's seed-volume list until one converges and is stable)
     branch up:   V = V0 + Δ, V0 + 2Δ, …  until a terminal event or V_max
     branch down: V = V0 − Δ, …           until a terminal event or V_min
     at a terminal event: restore the last accepted dump, Δ := Δ/2, retry;
                          at Δ ≤ Δ_min record the boundary (V_ok, V_fail, cause)
     at a class change:   locate it the same way, record it, continue
  → points.csv, boundaries.csv (complete or not)

review the existence ranges (the campaign stops here, U-11)

stage energy (no engine; refuses an incomplete or mismatched existence output):
derived:  for each split:<f>, points at V = 2v from f's points at v without
          mirror_touch, energy and areas doubled (CC-22)
winners:  on the grid θ_i × V_j, each branch's energy by linear interpolation
          between accepted points; least energy wins; ties are labelled.
  → winners.csv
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
| `gap_off` | Warning | Tube wall with `gap_constant` 0 | "Contact edges can cut across the curved wall; turn on the gap energy" | Set gap constant to 1 |
| `theta_unvalidated` | Info | A contact angle of 90° or more on a Tube wall | "Nonwetting liquids in channels are outside the validated range" | none |
| `seed_drifts` | Info | A Drop anchored where the profile curvature is below 0.99 of the profile's largest curvature | "A wetting liquid drifts toward the tightest curve; this start may move" | Move anchor to the nearest end |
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
| Gap energy | `extrudeGapEnergy` (check, on) and `extrudeGapConstant` (expression, default 1) | Tube wall only | Off writes `gap_constant = 0`, which raises the `gap_off` warning (CC-21) |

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
| Stage | `regimeStage` | Existence (runs engines) or Energy (reads a finished existence output; no engine). Energy is disabled until an existence output for this design is complete (CC-12, U-11) |
| Contact angles | `regimeAngles` | `10:10:80` (default, U-7) or a list |
| Derived families | `regimeDerived` | Checklist "Split sleeve from <drop family>" (CC-22); used by the Energy stage |
| V* from, to, step, min step | `regimeVolumeFrom`, `regimeVolumeTo`, `regimeVolumeStep`, `regimeVolumeMinStep` | V* when report scales exist, else design units |
| Geometry parameter, values | `regimeGeometryParameter`, `regimeGeometryValues` | Any non-runtime design parameter; empty for none |
| Events | `regimeEvent_<name>` | Checkboxes, all on by default |
| Engines, budget | `regimeEngines` | Defaults from MR-7 |
| Run, Stop | `regimeRun`, `regimeStop` | Run shows an estimate (jobs × points) and asks if over budget |
| Progress | `regimeProgress` | Per job: family, θ, current V*, accepted points, boundary found |

**Map results** (`regimeMapView`).

| Element | Object name | Behaviour |
| --- | --- | --- |
| Map plot | `regimeMapPlot` | x = V*, y = θ. After the Existence stage: one band per family where it exists, boundaries labelled by cause, no winners. After the Energy stage: regions filled by winning class; ties hatched; existence boundaries dashed per family, labelled by cause; hover shows the point's classes and energies |
| Geometry selector | `regimeGeometryValue` | Switches maps between geometry values (AR) |
| E-V plot | `regimeEvPlot` | Branches for the chosen θ, one colour per class, unstable continuation dotted |
| Existence table | `regimeExistenceTable` | Family × θ: V*_low, V*_high, cause at each end |
| Point inspector | `regimePointInspector` | Selected point: class, energies, λ_min, events, run id; `regimeLoadState` loads its dump into the engine and viewport |
| Export | `regimeExport` | CSV and JSON sidecars, PNG of the map |
| Compare | `regimeCompareTrace` | Overlays an approved research trace (RESEARCH › Figures) on the map |

## 6. Physics gates (fixed at the first run; widening needs a recorded reason)

| Gate | Case | Reference | Initial tolerance proposal |
| --- | --- | --- | --- |
| G-CC1 | Plug seed in a circular tube and an AR 1.5 ellipse, θ = 30° and 60°, energy at load, no iteration | With gap constant 0: 2·A_disk − cos θ·P·ℓ from the generated loop polygons. With gap constant 1: recorded beside the smooth value 2·A − cos θ·P·ℓ of the true profile (the gap should close most of the polygon deficit) | 1e-3 relative at refine 0, falling as h² (gap 0) |
| G-CC2 | Circular tube plug, θ = 20°, 40°, 60°, 80°, V = V_min + 1 and + 2; AR 1.5 ellipse plug, θ = 30° and 60°, V = 4 and 5 | `plugEnergy`; for the ellipse, E(5) − E(4) against the prism plug law slope −cos θ · P/A | 1e-3 relative at refine 3 |
| G-CC3 | Drop on the flat of an AR 5 slot, θ = 30° and 60°, small V (the only flat wall with a known answer, U-1) | `sphericalCap` energy and contact radius | 1e-3 and 1e-2 relative |
| G-CC4 | Plug minimum volume by `existence_find`, circular tube, θ = 20°, 40°, 60°, 80° | `plugMinimum` (Eq. 1); the cause is `self_proximity` | 0.05 absolute in V* (the 2006 paper's ±0.05) |
| G-CC5 | Sleeve in a circular tube, θ = 10°, V* = 3 | meniscus oracle | 2e-3 relative energy |
| G-CC6 | Bridge between the flats of an AR 5 slot, θ = 60° (product gate; bridges are not in the campaign) | meniscus oracle | 2e-3 relative energy |
| G-CC7 | Every gate model replays in a fresh CLI | same energy | 1e-12 relative |
| G-CC8 | Stability: circular plug stable with 1 neutral pinned; sleeve θ = 50°, V* = 5 stable; sleeve θ = 50°, V* = 2 unstable or not existing | Slobozhanin region (Fig. 4) | exact counts |
| G-CC9 | Gap energy (CC-21): circular plug θ = 30°, V = V_min + 1 at mesh lengths 0.2, 0.1 and 0.05, gap constant 1 and 0; G-CC5's sleeve likewise. Then the stability command on each converged gap-1 state | `plugEnergy`, meniscus oracle. The gap-1 error is smaller than the gap-0 error at each mesh length. The stability command runs without engine error 1604, and its counts equal G-CC8's | error ratio < 1 at every length; exact counts |
| G-CC10 | Split sleeve (CC-22): AR 2 ellipse, θ = 30°, two Drops of V/2 at `anchor_s` 0 and 0.5 (two bodies), V* = 0.4 and 0.8 | 2·E_drop(V/2) from the single end-drop run | 1e-3 relative |
| G-CC11 | Migration (U-8): AR 2 ellipse, θ = 30°, V* = 0.3, Drop at `anchor_s` 0.25 (a side) and at 0 (an end), no in-plane pin | The side seed either ends with its centroid moved toward an end by more than 0.5 b, or has at least 1 negative eigenvalue. The end seed is stable with 0 negative, and its energy is the lower of the two | exact counts; energy order |
| G-CC12 | Existence-point replay (closes the G-CC7 gap: existence rows record `replay: not_run`): the seed, a mid-branch point and the last accepted and first failed point of each G-CC4 angle, each `model.fe` + `run.cmd` in a fresh native CLI | the GUI engine's recorded energy, volume and Ritz values | 1e-12 relative ([result](../validation/CC12-engine-equivalence.md#g-cc12-native-cli-against-the-gui-engine-1e-12-relative)) |
| G-CC13 | Stock-engine equivalence (documentation; not a release gate, 2026-11-02): the G-CC12 points, one model per gate G-CC1 to G-CC11, and `fe/cube.fe`, `mound.fe`, `column.fe`, `tankex.fe`, replayed in unmodified Surface Evolver 2.30c (commit `eb23492c`) and in this branch's CLI, both built in WSL Ubuntu, and in the native Windows CLI | per quantity: identical, within 1e-12 relative, or larger with an explained cause (source change, platform math library, thread count) | recorded, not gated ([result](../validation/CC12-engine-equivalence.md#g-cc13-three-way-classification-recorded-not-gated)) |

## 7. Research targets (`research/jaron-2008`)

Scope (2026-10-29): `validate` targets are run and gated against a known
answer (the circular tube, where ellipse and stadium coincide, and the AR
1.01 tube, where the two profiles' semi-axes differ by about 0.0014 and
their areas by 1e-5, far inside A-09's trace tolerance). `compare` targets
set an elliptic result beside Jaron's stadium trace or claim, with a
`review` gate; differences are findings, not failures. `review` targets are
original Problem 5 results with no published answer; a person reviews them.
`deferred` targets need stadium maps, bridges or nonwetting angles (U-7,
U-12). They stay listed here for a later campaign and are not written to
`research.json`. Every angle range is 10°-80° (A-02).

| ID | Scope | Target | Published reference | Tool |
| --- | --- | --- | --- | --- |
| J-01 | validate | Plug minimum volume vs θ, circular tube | paper Eq. 1; 2006 paper Eq. 13 | evolver + oracle |
| J-02 | validate | Minimum-plug energy vs θ | paper Eqs. 2-4; 2006 paper Eqs. 14-16 | evolver + oracle |
| J-03 | validate | AR 1.0 minimum-energy map, wetting half | 2006 paper Fig. 16 and paper Fig. 6 (traces; D-13) | regime map |
| J-04 | validate | Sleeve existence region, AR 1.01 | Fig. 12, Fig. 4 (trace); stable for 0°-59° | regime map |
| J-05 | validate at AR 1.01; compare at 1.1, 1.5 | Sleeve E-V | Fig. 13 (trace) | regime map |
| J-06 | compare | Largest AR with a connected sleeve (ellipse) | text, section IV.B: stadium sleeve up to AR 1.7, not at 3.0 | existence finder over AR |
| J-07 | deferred | Flat drop E-V (the ellipse has no flat) | Fig. 10 | — |
| J-08 | compare | End drop E-V, AR 1.1, 1.5, 3.0, 5.0 | Fig. 11 (Jaron's side drop, RV-01) | regime map |
| J-09 | compare | AR 1.1 map | Fig. 15 (trace) | regime map |
| J-10 | compare | AR 1.5 map | Fig. 16 (trace) | regime map |
| J-11 | compare | AR 3.0 map | Fig. 17 (trace) | regime map |
| J-12 | compare | AR 1.1: the drop has lower energy than the plug wherever both exist | text, IV.C.1 | winners table |
| J-13 | deferred | AR 1.5 drop-plug boundary for θ > 130° (nonwetting) | text, IV.C.2 | — |
| J-14 | validate | E(V) concave on every branch (one interface beats two halves) | text, IV.A.3; 2006 paper sections III.B, III.C | branch second differences |
| J-15 | deferred | Bridge and flat drop never minimum energy | text, V | — |
| J-16 | compare | AR 3.0: which shapes win | text, IV.C.2 (stadium: plug, end-cap drop, side drop) | winners table |
| C-01 | validate | Drop maximum volume vs θ, circular tube, with its cause: `loop_proximity` within one loop (wrap) below about 20°, `unstable` above; peak near 20° | 2006 paper Fig. 6 (curve CEFMO, trace), Fig. 11, section III.C | existence finder |
| C-02 | validate | Annulus maximum volume vs θ; the annulus outlasts the drop only below about 13° | 2006 paper Fig. 6 (curve HJ, trace), section III.D | existence finder, meniscus oracle |
| C-03 | validate | Annulus E-V and pressure vs V | 2006 paper Figs. 8, 10 (traces) | regime map, meniscus oracle |
| C-04 | validate | Drop E-V, E over the free-sphere energy, pressure | 2006 paper Figs. 12, 13, 14 (traces) | regime map |
| C-05 | validate | Energies of drop, annulus and plug at θ = 10° and 60° | 2006 paper Fig. 15 (trace; the 120° curves are not used) | regime map |
| C-06 | validate | Claims: the free sphere never wins; one volume beats two; no drop at θ = 0; the annulus wins only below about 21° | 2006 paper sections III.D, IV | winners table, branch second differences |
| C-07 | validate | Plug energy lines, slope −2 cos θ, pressure 2 cos θ independent of V, worked example (D-12) | 2006 paper Fig. 7 (trace), section III.A | evolver + oracle |
| P5-1 | validate | Ellipse geometry table: a, b, A_xsec, L_ref at AR 1.01, 1.1, 1.5, 2.0, 3.0, 5.0 | computed | evaluator |
| P5-2 | review | Existence ranges per shape (end drop, side-seeded drop, plug, connected sleeve, split sleeve) per θ per AR (ellipse), with the cause at each end. Stage 1; reviewed before P5-3 (U-11) | none (original) | regime map, existence stage |
| P5-3 | review | Minimum-energy maps per AR (ellipse) | none (original) | regime map, energy stage |
| P5-4 | compare | Ellipse vs stadium boundary shifts | traces of J-03 and J-09 to J-11, thesis Figs. 5.18 and 5.19 | report |
| P5-5 | review | Migration to the ends: side-seeded drops at AR 1.5, 3.0, 5.0 either reach an end or are unstable at the side | Collicott's guidance U-8 | regime map, stability |
| P5-6 | review | Split sleeve: where the connected sleeve stops existing, and how the split sleeve's energy compares with the plug above the end drop's maximum volume | Collicott's guidance U-9 | regime map, energy stage |
| T-1 | compare | AR 2.0 map | thesis Fig. 5.18 (trace) | regime map |
| T-2 | compare | AR 5.0 map | thesis Fig. 5.19 (trace) | regime map |
| T-3 | compare | Plug minimum volume vs θ at AR 1.0, 1.1, 1.5, 3.0, 5.0 (the AR 1.0 curve validates) | thesis Fig. 5.8 (trace) | existence finder |
| T-4 | compare | Minimum plug energy vs θ, same aspect ratios (AR 1.0 validates; D-08) | thesis Fig. 5.9 (trace) | existence finder |
| T-5 | compare | Plug E-V lines at AR 1.1, 1.5, 3.0, 5.0. The slope −cos θ·P/A validates in any prism; the lines are compared | thesis Fig. 5.10 (trace) | regime map, prism plug law |
| T-6 | deferred | Bridge E-V at AR 3.0 and 5.0 | thesis Fig. 5.2 | — |
| T-7 | deferred | Minimum stable bridge between plates against Langbein | thesis Fig. 5.1, Eqs. 4.19-4.23 | — |
| T-8 | deferred | No bridge at AR 1.1 or 1.5; the first near AR 1.7 | thesis section 5.1.2 | — |
| T-9 | deferred | Mesh-convergence points (stadium) | thesis Figs. 4.16, 4.17, Table 4.1 | — |
| T-10 | deferred | Dimensional stadium maps | thesis Figs. 5.15-5.17 | — |
| T-11 | deferred | Jaron's own datafiles against the product (stadium). First pick for a later stadium campaign: it is the direct test of CC-21 against Jaron's ec term | thesis Appendix A | — |

`research.json` gets 31 targets: 13 J, 7 C, 6 P5 and 5 T.

Assumptions: A-01 zero gravity, σ = 1, perimeter 2π; A-02 θ grid 10°-80°
step 10° (wetting only, U-7); A-03 V* step 0.1, boundaries bisected to 0.01;
A-04 infinite tube; A-05 pressure scale L_ref (sourced by D-05); A-06 mesh
refined until boundary V* moves less than 0.02; A-07 "sleeve" = connected
annulus or split sleeve (U-9), "droplet" = any wall-bound drop; A-08 ellipse
compared at equal AR and perimeter; A-09 the published maps come from a
0.1 × 1° (V, θ) grid with lost cases interpolated (thesis section 4.1), so a
trace gate on a published boundary is never tighter than 0.1 in V* or 1° in
θ; A-10 the 2006 paper's stated uncertainty (±0.05 in V on drop and annulus
limits and curve IKC, ±1° on curve OK; θ < 10° poorly resolved) is the floor
for C-target trace tolerances; A-11 every reported energy uses gap constant
1 (CC-21).

## 8. Phases

| Phase | Tasks | Content | Gate at the end |
| --- | --- | --- | --- |
| CC0 | 1 | Decision and research scaffold | JSON parses |
| CC1 | 2-7 | Engine spike, ellipse entity, evaluator functions, prism profile and level sets, Tube wall | Unit suites; spike numbers recorded |
| CC2 | 8-13 | Prism wall fields, FluidShape with the plug start, generator prism contacts with gap energy, runtime contact angle, plug oracles, physics route part 1 | G-CC1, G-CC2, G-CC7 |
| CC3 | 14-19 | Clip mesher, drop/blob/bridge/sleeve starts, volume ramp and active shapes, design checks, route part 2 | G-CC3; every shape generates and solves |
| CC4 | 20-24 | Classifier, events (with loop wrap and `mirror_touch`), acquisition, rigid pins and stability v2 with the gap switched off for the probe, report scales | Unit suites |
| CC5 | 25-30 | Meniscus oracle, continuation, existence runner, regime model (two stages, derived split sleeve) and runner, route part 3 | G-CC4, G-CC5, G-CC6, G-CC8, G-CC9, G-CC10, G-CC11 |
| CC6 | 31-34 | MCP operations and tools; agent reproduction packet | **checkpoint A** |
| CC7 | 35-40 | Ellipse tool, Extrude as Tube wall, Place fluid, Checks, Browser/Properties/Results, authoring route | **checkpoint B** (screenshots) |
| CC8 | 41-44 | Regime setup, map plot, map results view, map route | **checkpoint C** (screenshots) |
| CC9 | 45-46 | Templates 16 and 17, docs, coverage, status | Template route |
| CC10 | 47-51 | Campaign (agents with tools; no product code): circular baseline (47), near-circular sleeves (48), elliptic existence (49, then the user reviews the ranges, U-11), elliptic energy maps and the Jaron comparisons (50), report (51) | existence review after 49; **checkpoint D** (report) |
| CC11 | 52 | Full regression batch, numerics, package hashes | All pass |
| CC12 | 53-55 | Engine provenance (documentation): stock 2.30c reference build, replay matrix against stock and the native CLI, existence-point replay and the equivalence report | G-CC12 passes; G-CC13 recorded |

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
| Slow or failed convergence at low angles on curved walls. The thesis needed a scaled gap-energy term there (D-10), the 2006 paper could not resolve drops below 10° (A-10), and some low-angle, high-AR runs took about a day (thesis section 6.2). | Gap energy is on by default (CC-21), with a larger evolve constant when needed. Seed low angles as the thesis did: converge 5° closer to 90°, then continue in θ (N7). The grid starts at 10° (A-02). G-CC5 and G-CC9 (θ = 10°, 30°) show the problem early. |
| The stability probe runs with the gap off (CC-9), so it sees a slightly different energy from the one that was minimized. Near a limit, this can move an `unstable` boundary. | Task 2 measures the energy and eigenvalue shift when the gap goes from 1 to 0. G-CC9 checks the counts. If a limit moves by more than A-10, the explicit chapter 10.3 gap integrals replace the gap energy (CC-21 fallback, a ruling and its own card). |
| A side-seeded drop on a nearly circular ellipse (AR 1.01, 1.1) drifts very slowly, because the curvature hardly varies. The solve may stop before it reaches an end. | The schedule's iteration cap ends the run as converged-at-side or `solve_failed`. The stability probe then decides (G-CC11). P5-5 reports slow drift instead of calling it a stable side drop. |
| The split sleeve is derived, not solved (CC-22). An error in the drop branch doubles into it. | G-CC10 checks the derivation against direct two-body runs. |

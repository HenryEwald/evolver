# Elliptic plug and filament checks, 2026-11-18

At aspect ratio (AR) 3 and 60°, two same-volume comparisons bracket the plug/end-drop crossing between **V* = 5.6875 and 5.7875**. The end drop is lower by 0.0255 E* at the first point and the plug is lower by 0.0437 E* at the second. Linear interpolation gives 5.72. The end drops come from map-4 runs `20261115-225658-1` and `20261115-230615-1`. The plug energies come from fresh native CLI solves with the rim sampling described below. The previous estimate near 4.8 used a folded plug. Other families and the stability of this plug still require separate checks before J-16 can have a winner map.

## Why the AR 3 plug lost energy

The paired runs started from identical meniscus heights in the campaign model from `20261115-083609-1`. Both used gap constant 1, the same free-surface mesh, body volume, wall integrals and relaxation schedule. In one run contact vertices could slide freely around the ellipse. In the other a radial plane through each original contact station kept its azimuth fixed. Every contact height and every interior vertex remained free. This choice is specific to a plug with a contact loop around the entire rim.

| θ | Graph E* at V* = 8 | CLI E*, azimuth fixed | CLI E*, azimuth free | Largest free edge interval¹ | Free rim flagged as folded |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 20° | −14.4502 | −14.4374 | −18.4186 | 70.3° | 4.3% |
| 40° | −10.0657 | −10.0666 | −11.8152 | 88.3° | 0% |
| 60° | −4.0426 | −4.0447 | −5.5752 | 97.8° | 0% |
| 80° | 2.8132 | 2.8125 | 2.8019 | 19.0° | 0% |

¹ Angle in the ellipse parameter `atan2(y/b,x/a)`. The maximum interval on the initial rim was 5.90°. A chord spanning a quarter of the rim poorly approximates the curved wall even when its neighboring facets have plausible normals. The 40° and 60° free runs passed the fold and guard checks while accumulating errors of 1.75 and 1.53 E*. Holding the rim sampling fixed reduced both errors below 0.003 E*. At 20° the fixed-rim mean contact angle was still 26.1° and its pressure magnitude was 0.87% low. All V* residuals in the table were below 5×10⁻¹². This experiment isolates circumferential mesh drift as a failure mechanism. It does not apportion the error between wetted area, volume and free-surface discretization.

The same check on all 278 accepted map-4 plug interfaces found a large interval on **every one of the 13 AR 3 plugs**. Their largest intervals ranged from 65.39° to 83.43° at 40°, with the worst in run `20261115-172510-1`. Across the 265 plugs at AR 1.1 and 1.5 the largest interval was 12.68°. This supplies an independent geometric reason to withhold the entire AR 3 production plug branch from energy comparisons.

## Independent height-graph calculation

Use lengths in units of L_ref. The ellipse has semi-axes √AR and 1/√AR. Represent the menisci by heights +u and −u. The liquid volume is 2∫u dA, the free area is 2∫√(1+|∇u|²) dA, and the wetted area is 2∮u ds. Translating the menisci apart gives the prism pressure P* = −cos(θ) P/A, where P is the perimeter. Subtract the area mean from u and minimize the remaining area and wall energy on a triangulation of the section. Restoring the mean gives E*(V*) = intercept + P* V*. The two graphs first touch when the minimum upper height reaches zero. The construction assumes a smooth spanning graph at each end and positive separation above contact.

| AR 3 | Graph V* at first touch | Graph P* | Comparison with accepted end drops |
| --- | ---: | ---: | --- |
| 20° | 3.046 | −2.3081 | No accepted end-drop branch |
| 40° | 1.955 | −1.8816 | End drop lower throughout the overlap, which ends at 2.3375 |
| 60° | 1.123 | −1.2281 | Crossing at 5.726 against the sampled end drop |
| 80° | 0.367 | −0.4265 | The end-drop samples stop below first touch |

The sequence of 8, 16, 32 and 64 rings ends at 24,576 triangles per meniscus. At 60° the 32-to-64-ring change in crossing volume was 0.0019. For the unit circle at 60°, the finest mesh gave first touch at 0.82177 against the spherical-cap value 0.82164, and an energy intercept of 5.87212 against 5.87236. At AR 1.5 and 60° the energy differs from the 29 overlapping campaign plug points by less than 0.00064 E*. These checks cover the discretization and normalization. Neither the graph calculation nor the fixed-rim release measures stability against other topologies.

## Force balance at the sharp end (RV-09)

For a meniscus graph write T = ∇u/√(1+|∇u|²). Its equilibrium equation gives div T = cos(θ) P/A, and T·n = cos(θ) at the tube wall. Cut off a tip region of area B, bounded by wall length S and an interior arc of length C. Integrating over the region requires a flux of magnitude cos(θ) |S − PB/A| across the arc. Because |T| ≤ 1, **cos(θ) |S − PB/A| ≤ C** is necessary for a smooth spanning graph.

One explicit cut at AR 3 has B = 0.049135, S = 0.807469 and C = 0.658437 in L_ref units. The producer checks that the full circular arc lies inside the ellipse. The required flux exceeds capacity by 2.72% at 10° and 0.75% at 15°. This one cut excludes a smooth spanning plug graph below **16.52°**, independently of the mesh or the length of the plug. Above this angle other cuts could still violate the inequality. Identifying the stable finite-volume state requires a three-dimensional competitor, including its end energy. The filament slope alone cannot settle that comparison at every volume.

## Pressure after extra relaxation (RV-10)

Each test started from a saved plug at V* = 6. After one gradient step, 1000 conjugate-gradient steps and a final gradient step, the low-angle multiplier still differed from the analytic prism pressure. Translating the separated menisci in opposite directions by ±0.0001 in model coordinates gives a second pressure estimate from the energy and volume differences on that same mesh.

| AR | θ | Map P* | Relaxed multiplier P* | Translation dE*/dV* | Prism P* |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1.5 | 10° | −1.97059 | −1.97140 | −2.03059 | −2.03038 |
| 1.1 | 20° | −1.86493 | −1.86854 | −1.88267 | −1.88259 |
| 1.5 | 60° | −1.03036 | −1.03055 | −1.03087 | −1.03085 |

The relaxed low-angle multipliers are 2.91% and 0.75% low in magnitude. On those meshes the translation slopes agree with the prism law within 0.011%. The energies changed during the extra relaxation by only 0.000031 and 0.000007 E*. A small change in energy per step is therefore insufficient evidence of pressure convergence. D-19 remains open.

## One or two filaments at AR 1.5 and 10° (Q-3)

Starting from the last accepted single end drop at V* = 4.0875 (run `20261115-231928-1`), scale every axial coordinate by the desired volume ratio. This invertible deformation preserves the topology, cross-section and wall contact of the original trial mesh. Set the new target to its measured volume, relax with the gap energy on, then run the campaign gap-off stability probe. Compare to the split sleeve and plug by linear interpolation within their accepted branches.

| V* | Single E*, relaxed | Derived split E* | Map plug E* | Negative modes in diagnostic |
| ---: | ---: | ---: | ---: | ---: |
| 4.0875 | −4.84141 | −4.84040 | −4.04954 | 1 |
| 4.5 | −5.33920 | −5.33000 | −4.88821 | 0 |
| 5.0 | −5.94167 | −5.92264 | −5.90078 | 2 |
| 5.2 | −6.18242 | −6.16069 | −6.30589 | 3 |

At 4.5 and 5.0 the single and split energies differ by less than the campaign resolution of 0.02 E*. At 5.2 the sampled plug lies below both. Every trial held its requested V* to within 4×10⁻¹⁵ and had zero interior guard hits after relaxation. The starting dump had an evolution scale of 3.8×10⁻¹². The additional relaxation changed E* by less than 0.00006, so these energies also describe the stretched trial meshes. The gap-off inertia counted one negative mode even at the original accepted endpoint, where the campaign had recorded zero. These tests provide competing single-filament configurations beyond 4.09. Establishing an equilibrium branch and its stability still requires production continuation with geometric event checks. The split–plug crossing near 5.03 is a pairwise comparison.

## Reproduction

Run the following from the checkout root with Python, NumPy and SciPy. The graph calculation reads the tracked map. CLI replays also need the campaign's local `runs/` artifacts. The records identify the input dumps or model, SHA-256 hashes and the native CLI. Each CLI case was run twice in separate processes. These are diagnostics supplementing frozen map-4.

```text
py -3 research/jaron-2008/scripts/plug_graph_check.py
py -3 research/jaron-2008/scripts/plug_graph_release.py bin/evolver.exe 60
py -3 research/jaron-2008/scripts/plug_graph_release.py bin/evolver.exe 60 --fixed-rim --volume 5.6875
py -3 research/jaron-2008/scripts/plug_pressure_probe.py bin/evolver.exe 1.5 10 6
py -3 research/jaron-2008/scripts/filament_stretch_probe.py bin/evolver.exe 4.5
py -3 research/jaron-2008/scripts/review_checks.py rim data/results/ellipse-map-4
```

The [graph meshes and flux calculation](../data/results/plug-diagnostics/plug-graph.json), [paired free and fixed rim runs](../data/results/plug-diagnostics/graph-release.json), [pressure trials](../data/results/plug-diagnostics/pressure-probe.json) and [stretched filament trials](../data/results/plug-diagnostics/filament-stretch.json) retain unrounded values.

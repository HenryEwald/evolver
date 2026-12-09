# Project 5 laboratory · Liquid shapes in an elliptic tube

**Begin with the AR 1.5 plug.** Look at its two apparently disconnected surfaces. The space between them holds one specified volume of liquid. Where did the rest of its boundary go? Answering that question will take you through the Editor, the energy calculation and the first Evolve run. Then change the starting shape and the tube to see which conclusions survive.

## Start the laboratory

1. From the checkout root in Windows PowerShell, launch the native desktop application with the commands below. An installed desktop build with **Help > Tutorials** also works. For a source build, use the repository's [Windows GUI build instructions](../../gui/README.md).
2. In **Help > Tutorials > Open lesson file…**, select **research/aae518-project5/project5-lesson.json**. Save any live model state you want to keep before choosing **Start**. Start loads a working copy of the first plug. Leave the lesson beside its `submission` folder so each retry can find its seed. [Open the lesson file](project5-lesson.json). The lesson has 69 steps in eight parts: the physics and scales, a first measurement, the header, the wall, integrals and quantities, the mesh records, the driver, running and checking the plug, and the other four cases with extensions. Three Editor exercises open practice copies of the plug: two fill-in exercises and one repair of an authored face-orientation fault. The submission files themselves are never changed.
3. Keep this page beside the app. The coach checks your commands, answers and selected numerical results. Use **Go to Editor** or **Go to Evolve** when the card offers a workspace switch. The lesson chip opens the step map. If the card obscures the mesh, **Window > Tutorial panel** puts the lesson in a dock. Allow several minutes per solve, especially for the sleeves.
4. For a self-guided run, select **Editor**, focus the editor, press **Ctrl+O** and open the plug file in the first row below. Choose **Apply and open Evolve**. The **Console** tab in the bottom drawer accepts the commands in this guide. Switching workspaces lets you inspect the source and return to the same live mesh. Applying a file again starts from its source geometry.

```powershell
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
.\bin\evolver-gui.exe --engine .\bin\evolver-engine.exe
```

| Open these files in order | AR | Target V* | What to look for |
| --- | ---: | ---: | --- |
| [Plug](submission/p5_AR1.5_th40_plug.fe) | 1.5 | 3 | Two menisci span the bore. The implicit wall closes the liquid body between them. |
| [End drop](submission/p5_AR1.5_th40_enddrop.fe) | 1.5 | 0.5 | One patch of liquid sits near a major-axis tip in cross-section. “End” refers to the ellipse. The tube extends indefinitely along z. |
| [Nearly round sleeve](submission/p5_AR1.1_th40_sleeve.fe) | 1.1 | 2 | A collar of liquid follows the wall around a central gas passage. Look along z to see the opening. |
| [Flatter sleeve](submission/p5_AR1.5_th40_sleeve.fe) | 1.5 | 2 | Watch the neck between liquid collecting at the two major-axis tips. |
| [Sharp-ended plug](submission/p5_AR3.0_th40_plug.fe) | 3 | 3 | Inspect the tips for folds and compare the measured pressure with the prism law. |

All five files use a 40° contact angle, unit surface tension and zero gravity. AR means the semi-major axis divided by the semi-minor axis. Each ellipse has perimeter 2π in model units. Fixing the perimeter holds the available wall length per unit axial distance constant while the cross-sectional area and curvature change. Slide 4 shows the three shapes side by side. [Team 5 submission slides](submission/AAE518_Project5_Team5.pdf#page=4)

![Longitudinal slices of the submitted seeds. The plug fills the bore between two menisci, the end drop touches one wall, and the sleeve leaves a gas passage through its center.](seed-sections.png)

These sections cut the **starting meshes** through the major axis, at y ≈ 0, with z running left to right. Each orange point is where the slice crosses a contact line. The two strips of the sleeve join around the back and front of the tube. Predict which liquid boundary the Editor lists as triangles by tracing a solid teal line, then tracing a dashed wall line beside it.

## 1. Take a measurement before changing anything

In Evolve, run each line separately with Enter. In the lesson, wait until the first card is active before sending `report`. This command is a short program in the submitted datafile.

```text
report
print Lref
print body[1].target
print volume_Water
```

On the fresh AR 1.5 plug, expect **2,320 facets, 256 contact edges, V* = 2.9986459724 and E* = 1.5462471726**. The zero pressure printed immediately after loading is a seed reading. Use a relaxed state for pressure comparisons.

Why are the two volume numbers different? The initial body target is **2.73738161625005** in model units. The requested final volume is **2.7386176709132**. The input specifies V* = 3 with a length unit of `Lref = sqrt(aa*bb) = 0.970070692042505`. Thus `V = 3 × Lref³`. The driver gradually takes the seed from the first target to the second. Save both reports for each case, including facet and rim-edge counts.

**Try it on screen.** Fit the mesh, rotate to look along z, then rotate to a side view. The axial view can superimpose the two menisci. The side view separates them. Trace the rim of either meniscus with your eye. That rim supplies the numerical information for the wall that closes the body.

## 2. Read one complete datafile in the Editor

Open the live plug source. If another tab has focus, use **Open live source**. **Ctrl+G** jumps to a line and **Ctrl+F** finds the same declaration in another case. These line numbers refer to the submitted AR 1.5 plug. Other meshes contain different numbers of rows.

| Lines in the plug | Find | Question this block answers |
| --- | --- | --- |
| 1–38 | `// Case:` | Which physical experiment and starting mesh does this file represent? |
| 39–51 | `soapfilm` | What surface representation, integration rules, scales and constants apply? |
| 53–64 | `#define NN` | Where is the wall and how does it complete the body volume? |
| 66–86 | `method_instance wetting_inst` | Which integrals contribute energy, measurements or a constraint? |
| 88–1379 | `vertices` | Where can each mesh point move? |
| 1380–4989 | `edges` | Which pairs of vertices connect, and which edges measure the rim? |
| 4990–7311 | `faces` | How do oriented edge loops form triangles? |
| 7312–7315 | `bodies` | Which triangles bound the liquid, and what volume does the seed enclose? |
| 7316–7346 | `read` and `fluid_solve :=` | How will Evolver ramp the volume, improve the mesh and relax it? |
| 7347–7358 | `Lref :=` and `report :=` | How are the target and printed measurements scaled? |
| 7359–end | `converge :=`, `finer :=`, `procedure goto_vstar` | How do you extend the experiment after its first solve? |

Use these **Ctrl+G destinations** when you change files. All five start their vertex table on line 88. The seed volume at the end of the body row also appears as the starting value in the ten-step volume ramp.

| File case | `edges` | `faces` | `bodies` | `read` | Seed volume in model units |
| --- | ---: | ---: | ---: | ---: | ---: |
| AR 1.5 plug | 1380 | 4990 | 7312 | 7316 | 2.737382 |
| AR 1.5 end drop | 379 | 1177 | 1687 | 1691 | 0.447769 |
| AR 1.1 sleeve | 2650 | 10076 | 14942 | 14946 | 1.989806 |
| AR 1.5 sleeve | 2906 | 11100 | 16478 | 16482 | 1.825555 |
| AR 3 plug | 1508 | 5502 | 8080 | 8084 | 1.618187 |

### Header, mesh model and scale

Lines beginning with `//` are comments. The command sequence in the header is a recipe for the person running the case. The mesh-length comment describes how the **seed** was constructed. The coordinates and connectivity farther down are the actual input Evolver loads.

- `soapfilm` represents a two-dimensional surface in three-dimensional space. `linear` makes its edges straight and its facets flat. Refinement adds points so those facets can approximate a curved meniscus.
- `integral_order_1d 8` and `integral_order_2d 2` set quadrature orders on edges and facets. The high edge order helps integrate expressions that sample the varying wall normal. Increasing the order improves integration on existing elements. Refinement also changes the shape the mesh can represent.
- `symmetric_content` computes the facet contribution to volume using the flux of **(x,y,z)/3**. Its divergence is one, so the outward flux through a closed boundary equals its enclosed volume. That fact explains the factor of three in the wall correction. [Local manual on symmetric content](../../doc/datafile.htm#symmetric_content)
- `th` is the contact angle in degrees measured through the liquid. `aa` and `bb` are semi-axes in the x and y directions. For AR 1.5 they are approximately **1.18809** and **0.79206**. The literal `parameter volume_Water = 3` initializes a variable. The executable setup below `read` overwrites it with the scaled final volume every time the file loads.
- `gravity_constant 0` removes gravity. With unit surface tension the energy in model units is **E = free area − cos(θ) × wetted area + gap energy**. At 40°, each additional unit of wetted area contributes about **−0.76604** energy units. Creating more free surface costs energy. The equilibrium balances both effects while preserving volume.
- `gap_constant 1` sets the curved-wall gap correction used with `convex`. Imagine joining two points on the ellipse with a ruler. Both endpoints touch the wall and the middle of the ruler lies inside the tube. This geometric mismatch persists even when the vertex coordinates are exact.

### The omitted wall still contributes volume and energy

Write `ρ = sqrt((x/aa)^2 + (y/bb)^2)`. The wall formula is essentially `bb*(1−ρ)`. At `(aa,0,z)` it vanishes. At `(0,0,z)` it is positive and at `(2*aa,0,z)` it is negative. The tiny positive terms in the square roots regularize their behavior on the axis. The absence of z from the wall formula lets the contact line move along the tube.

`#define` introduces textual expressions. `NN` is the regularized length of `(x/aa², y/bb²)`, proportional to the gradient of the ellipse equation. `NX` and `NY` divide those components by `NN` to give the outward unit normal on the wall. At the positive x tip the normal is approximately (1,0). At the positive y tip it is approximately (0,1).

| Declaration | Where it acts | What to picture |
| --- | --- | --- |
| `constraint 1 convex` | Contact vertices and rim edges | Vertices satisfy the wall equality. The straight edges approximate arcs. Evolver adds gap energy on this convex constraint. |
| `content: c1, c2, c3` | Oriented wall edges | The free facets account for only part of the closed-surface volume flux. Integrating `c1 dx + c2 dy + c3 dz` on the rim supplies the missing wall contribution with its orientation. |
| `constraint 2 nonnegative` | Free-surface mesh | The same formula permits positions with value ≥ 0. A point can move freely in the interior and is guarded against crossing outside. |

To decode `content`, group the repeated factor as `H = z*(NX*x + NY*y)/3`. The three components are `(−NY*H, NX*H, 0)`. The dot product with the outward wall normal contributes `NX*x + NY*y` to the symmetric flux. Multiplying by z accumulates the wall strip height. The remaining normal components form an oriented tangent in the cross-section. The rim integral accounts for wetted wall volume even though the mesh lists only free-surface triangles. Wetting uses a *different* integral on the same rim. [Volume and gravity notes](../../reference/collicott-guide/ch05-volume-gravity.md) · [Curved walls and one-sided constraints](../../reference/collicott-guide/ch10-11-curved-walls-nonnegative.md)

### A method specifies a calculation. A quantity gives it a role.

Read each `method_instance` together with its `quantity` and one mesh row that uses it. A vector integrand on an edge means `q1 dx + q2 dy + q3 dz` along that directed edge. A vector integrand on a facet means flux through its oriented area.

| Method and quantity | Calculation | Effect on the experiment |
| --- | --- | --- |
| `wetting_inst`, `quantity wetting energy` | Integrates `−cos(th*pi/180)` times `z*(NY dx − NX dy)`. The angle conversion supplies radians to `cos`. | Adds the contact-angle energy to the objective minimized by Evolver. |
| `wetted_area_inst`, `wetted_area info_only` | Integrates the same oriented strip-area expression without the cosine factor. On the plug, the two rim orientations account for the difference in their heights. | Reports wetted wall area. `info_only` makes it available without adding another energy term. |
| `contact_length_inst`, `contact_length info_only` | Sums the lengths of all marked rim edges using `edge_length`. | Measures the total contact-line length, including both rims of a plug. |
| `pin_axis_inst`, `pin_axis fixed` | Integrates flux of `(0,0,z²/2)` through the free facets. Its divergence is z and its flux through the vertical wall is zero. The result is `∫ z dV`. | Fixes the first moment about z = 0. An axial translation by distance d changes the moment by Vd while preserving energy. This constraint removes that neutral motion. |

The pin target starts at zero or at a tiny roundoff value in the submitted files. During the solve, `set pin_axis target pin_axis.value` sets the target to the current moment after the volume ramp. Vertices can still move and the shape can still relax.

**Check in Evolve.** Run these on the untouched plug seed. The first two results should agree at about **−4.457634**. The third is about **0.00252204**, the gap contribution to the seed energy in model units. The fourth is about **4.4 × 10⁻¹⁶** on the reference run, even though the seed has yet to reach the requested final volume.

```text
print wetting.value
print -cos(th*pi/180)*wetted_area.value
print total_energy - (total_area + wetting.value)
print body[1].volume - body[1].target
```

### Reconstruct a triangle from three small tables

1. At line 88, a vertex row reads `ID x y z constraint N`. Vertex 1 is `(0, 0, −0.46317463736142134)` on constraint 2. Locate two other vertices with this z coordinate. You are looking at one initially flat meniscus.
2. At line 1380, an edge row reads `ID tail head` followed by attributes. The first three edges go **1 → 3**, **3 → 2**, **2 → 1**. Numbers here identify vertices. At line 2816, edge 1436 joins vertices 518 and 519 on constraint 1 and carries all three rim methods. An interior edge carries constraint 2.
3. At line 4990, a face row reads `ID signed_edge_1 signed_edge_2 signed_edge_3` followed by attributes. Face 1 uses edges `1 2 3`, so walking them returns to vertex 1. Face 2 uses `4 5 −1`. Walk **1 → 4 → 3 → 1**. The minus sign reverses the stored direction of edge 1. Adjacent faces traverse their shared edge in opposite directions. This orientation determines the sign of a facet's volume flux.
4. At line 7312, body 1 lists its oriented face IDs. Scroll horizontally to the end of that long row to find `volume 2.7373816162500475  volconst 0`. The first number fixes the seed's volume target in model units. `volconst` permits an additive volume offset and is zero here. The boundary includes the wall contribution carried by constraint 1. An editor diagnostic such as **Body 1 faces do not close** is consistent with that deliberately omitted wall in these files. Verify the rim assignments and body volume before interpreting such a warning in an edited model.

You can now read any of the thousands of mesh rows. An ID has meaning within its own table. Edge 1, face 1 and body 1 name different elements. On the end drop, repeat the exercise with face 1, whose edge list is `1 2 −3`. This time its last edge is a contact edge. [Manual on datafile sections](../../doc/datafile.htm)

## 3. Follow the driver, then run it

`read` ends the list of geometry. Below it, `name := { … }` defines a command you invoke by name. Standalone assignments such as `Lref := sqrt(aa*bb)` execute when the file loads. `fluid_solve` and `report` wait for you to call them. Evolver uses semicolons between commands in a block, and braces group commands. A quoted single letter inside the driver invokes Evolver's built-in operation.

| Find in `fluid_solve` | What it does and why |
| --- | --- |
| `gap_constant := 1`, `local kk`, `for … kk <= 10` | Sets the coefficient and creates a local counter. Each pass interpolates the target from the literal seed volume to `volume_Water` by `kk/10`. `go 5` allows five relaxation iterations at each intermediate volume. `breakflag` lets an interrupted loop end. |
| `set pin_axis target pin_axis.value`, `conj_grad on` | Holds the attained moment and enables conjugate-gradient descent. Evolver uses the energy gradient subject to the body and geometric constraints. |
| `refine edge where on_constraint 1`, `go 300` | Splits the rim edges first. More chords approximate the wall better where wetting and content are integrated. The iterations relax the newly added degrees of freedom. |
| `'u'`, `refine edge ee where …`, `'V'` | Equiangulation swaps eligible triangle diagonals to improve shape. The filter selects an interior edge whose **two endpoints** are on the wall but whose **edge** is off the wall. Splitting it gives the free surface room between the contact points. Vertex averaging redistributes vertices subject to constraints and approximately preserves volume to first order. |
| `'r'` followed by more selective splits and `go 300` | Refines the whole surface, then relaxes at the new resolution. Count these lines in the source. The plug and sleeves do one whole-mesh refinement inside the driver. The smaller end-drop seed does two. |
| `edgeweed 0.0001`, `areaweed 1e-08`, final `'u'` and selective split | Removes very short edges and tiny facets using length and area thresholds in model units. Connectivity and final counts can differ between runs, especially near a thinning neck. |
| `conj_grad off`, `go 40`, `do … while`, final `go 5` | Returns to ordinary descent. Each `g` advances one iteration. The loop tracks the absolute change in **model energy** and stops at change ≤ 10⁻⁸, 4,000 iterations, or an interrupt. The driver sets the gap coefficient to one and takes five final iterations. A small step-to-step change alone cannot establish mesh convergence. |

**Make your prediction now.** The refined plug should have more facets, lower final energy and volume closer to V* = 3 than the seed. In Editor select the AR 1.5 plug and choose **Apply and open Evolve**. In the Evolve console, send one command at a time. Wait for `fluid_solve` to finish before entering the final `report`. `quiet on` suppresses routine iteration output. The GUI's busy indicator shows when the engine is working.

```text
report
quiet on
fluid_solve
report
```

Call `fluid_solve` **once per fresh seed**. Calling it again on the relaxed mesh repeats the seed-based ramp and adds more refinements. Use `converge` for further relaxation or `finer` for a deliberate resolution study. Reapply the source to reproduce the original experiment.

## 4. Interpret the four lines of output

Here is one native 2.70a CLI replay of the submitted AR 1.5 plug, with the same commands as the desktop console.

```text
facets 10298, contact edges 1018
V* = 3.0000000000  E* = 0.4796277254  P* = -1.57757490
free area* = 7.6870479565  wetted area* = 9.4089959964  contact length* = 13.0920040555
prism-law (long plug) P* = -1.57935798
```

- **Line 1** counts all facets and the edges satisfying `on_constraint 1`. Compare with the seed's 2,320 and 256. The increased rim resolution changes both the geometry and its numerical integrals.
- **Line 2** prints measured body volume divided by `Lref³`, total energy divided by `Lref²` and the volume-constraint pressure multiplied by `Lref`. Unit tension is implicit. Pressure measures the variation of equilibrium energy with liquid volume. The asterisk marks a dimensionless quantity. Initializing `vstar` sets a desired value, while this line measures the actual one.
- **Line 3** divides both areas by `Lref²` and contact length by `Lref`. As a check, multiply wetted area* by `−cos(40°)` and add free area*. The small remaining difference to E* is the gap contribution on this mesh. Each `printf` format controls display precision, so agreement in printed digits has a finite limit.
- **Line 4** is an independent long-plug prediction. Lengthening an ideal plug by dz wets area `S dz` at fixed meniscus shape and adds volume `A dz`. Hence `P = dE/dV = −cos(θ) S/A`, with `S = 2π` and `A = π aa bb`. Multiplication by `Lref` gives `P* = −2 cos(θ)/Lref`. The absolute pressure difference above is **0.00178**, about **0.11%** of the prediction. The file prints the same formula for every topology. Its physical assumption applies to a plug.

## 5. Change one feature at a time

For each remaining row, open the specified file in **Editor**, choose **Apply and open Evolve**, then run `report`, `quiet on`, `fluid_solve` and `report`. Record a sentence describing the shape next to each pair of reports. Use the absolute volume residual command from section 2 if the reported V* differs from the expected target.

| Case | Seed facets / rim edges | Seed V* | Solved V* | Team 5 E* | Team 5 P* |
| --- | ---: | ---: | ---: | ---: | ---: |
| AR 1.5 plug | 2,320 / 256 | 2.998646 | 3 | 0.47961 | −1.57820 |
| AR 1.5 end drop | 508 / 68 | 0.490506 | 0.5 | 0.29354 | −0.02901 |
| AR 1.1 sleeve | 4,864 / 256 | 1.999991 | 2 | 1.01906 | −0.50911 |
| AR 1.5 sleeve | 5,376 / 256 | 1.999792 | 2 | 1.03414 | −0.79355 |
| AR 3 plug | 2,576 / 256 | 2.997118 | 3 | −1.41144 | −1.42389 |

The seed measurements come from loading each submitted file in native 2.70a and calling `report`. The final reference columns are the team's **stock 2.70** results on slide 31. The two well-resolved teaching cases use an absolute E* tolerance of 0.002 in the coach. The sleeve and sharp-plug exercises check the case and achieved volume, then ask you to inspect geometry. Slide 31 reports sleeve energy changes of order 0.01 between near-identical runs. [Submitted reproduction table](submission/AAE518_Project5_Team5.pdf#page=31)

**Compare your own replay.** The following results came from separate fresh processes using the PowerShell recipe below and the five submitted files, on the checkout's native Windows 2.70a CLI. Values are rounded for comparison. For example, the AR 1.1 sleeve reached the requested volume in both runs while its E* differed from the submitted value by 0.00936.

| Case | Solved facets / rim edges | V* | E* | P* |
| --- | ---: | ---: | ---: | ---: |
| AR 1.5 plug | 10,298 / 1,018 | 3.000000 | 0.479628 | −1.577575 |
| AR 1.5 end drop | 9,216 / 544 | 0.500000 | 0.293542 | −0.028995 |
| AR 1.1 sleeve | 20,350 / 1,024 | 2.000000 | 1.009696 | −0.488520 |
| AR 1.5 sleeve | 22,169 / 1,019 | 2.000000 | 1.039861 | −0.794570 |
| AR 3 plug | 11,392 / 1,018 | 3.000000 | −1.392623 | −1.446828 |

1. **End drop.** On the first report the body is already close to its requested fill. Relaxation still changes E* from approximately 0.91050 to 0.29354. The final free area* is about 2.63515 and wetted area* about 3.05680. More wall becomes wet during the solve. Explain how the energy can fall even while the free area increases.
2. **Two sleeves.** Both solve at 40° and V* = 2. Compare their axial views. The flatter ellipse has sharp and relatively flat portions of wall. The project describes liquid draining from the flatter portions toward both tips, with the neck ultimately pinching into two end drops. Look for triangle crowding and any residual connection on your finite mesh. An energy number cannot tell you whether that connection has vanished. For two equal separated drops, a physical comparison is `2 × E_drop(V/2)` evaluated in the same tube.
3. **Two plugs.** Both solve at 40° and V* = 3. Compare pressure discrepancies and inspect the sharp ends. In the native AR 3 replay, measured P* was **−1.44683** against **−1.88152** from the prism law, a discrepancy of about **23%**. Reaching V* = 3 and a low energy still leaves a poorly resolved sharp-end geometry. The team withheld an energy ranking for this branch.

**Check your answer for the end drop.** In the native replay, free area* grew from 2.02182 to 2.63515, an energy cost of about 0.6133. Wetted area* grew from 1.45315 to 3.05680, an energy gain of about 1.2285 in magnitude at 40°. Wetting paid for the extra free surface. Including the change in gap energy gives the observed net decrease of about 0.6170.

**Explain the result to yourself.** The plug at V* = 3 and the end drop at V* = 0.5 answer two different physical questions. To decide which shape the liquid prefers, solve both candidates at the same AR, angle and V*, then check their mesh quality. The starting topology can lead descent to different local equilibria. The team reports a drop–plug crossover near V* = 4.2 at AR 1.5 and 40°, using |ΔE*| < 0.02 as a tie band. The five default reports alone do not locate that crossing. [Project results and regime maps](../jaron-2008/reports/problem5.html)

## 6. Extend the run deliberately

**Check numerical resolution.** From the relaxed AR 1.5 plug, record `report`. Run `finer` once. It calls `r` to subdivide, `u` to equiangulate, `V` to average vertices, `converge` to relax, then `report`. Compare E*, pressure error, facet count and volume residual across the two meshes. `converge` enables conjugate gradients, takes at least one step, stops its loop at |ΔE| ≤ 10⁻⁹, 6,000 steps or an interrupt, disables conjugate gradients and takes 20 final steps. A smaller mesh-to-mesh change than the energy difference of interest supports resolving that difference. The submission's refinement table uses **unscaled** E and P. Convert before comparing it to starred columns. [Plug refinement table](submission/AAE518_Project5_Team5.pdf#page=32)

**Change volume along one branch.** From an already relaxed plug at V* = 3, enter `goto_vstar(3.2)`. Read the intermediate `step` lines and the final `report`. The argument `vt` is dimensionless. The procedure measures current `vfrom`, chooses `ceil(abs(vt−vfrom)/0.1)` steps with a minimum of one, and sets each intermediate body target back in model units. At each step it calls `converge` and prints the measured V*, E* and P*. It works in either volume direction. Floating-point rounding can affect the number of subdivisions at an exact multiple of 0.1. To investigate the reported crossover, repeat with **independently relaxed** plug and end-drop seeds and continue each toward `goto_vstar(4.2)`. Record whether its shape family survives at each volume.

**Check what pressure measures.** In the native replay, the continuation above printed V* = 3.066667, 3.133333 and 3.200000. At the last step E* was 0.1639069. Using your first plug report, estimate the slope of energy versus volume. Here it is (0.1639069 − 0.4796277) / (3.2 − 3.0) = **−1.57860**. Compare its sign and magnitude with the measured P* values at the two ends, −1.57757 and −1.57465. You can now obtain a pressure estimate from two energy measurements.

**Change contact angle.** On a practice copy, predict what will happen to the coefficient of wetted area as θ moves from 40° to 60°. In Evolve enter `th := 60`, `recalc`, `converge` and `report` in sequence. The coefficient changes from about −0.766 to −0.5. The shape can respond, so both areas can change. In the continued plug above, V* stayed at 3.2 while P* changed to −1.02152. To make a repeatable fresh-seed experiment, save a separate Editor copy, change `parameter th` there and apply it. For another starting volume change `vstar` near the end of that copy. Changing only the earlier `parameter volume_Water` gets overwritten on load. For a different AR, use a matching seed including its axes, vertices and rim geometry.

**Probe local stability.** Use a separate session on a solved AR 1.5 plug. The header's optional procedure tests the curvature of the constrained energy near equilibrium. Use the serial engine. Send one line at a time.

```text
convert_to_quantities
k 0
g 5
eigenprobe 0
ritz(-1e-3, 6)
k 1
converge
report
```

`convert_to_quantities` expresses the model in named-quantity form. `k 0` disables the convex gap energy for second derivatives and `g 5` settles the altered model. The file header calls for the **k command** because assigning `gap_constant := 0` alone leaves the gap term active. `eigenprobe 0` counts Hessian eigenvalues below, at and above zero. A negative direction provides a way to lower energy locally. Near-zero modes need interpretation, including possible symmetries and resolution effects. `ritz(-1e-3, 6)` estimates six modes near the negative shift. The submitted plug example had zero negative eigenvalues in this gap-off test. This is a local test of that configuration with the modified energy. Restore the solve conditions with `k 1` and `converge` before comparing energies. [Submitted stability example](submission/AAE518_Project5_Team5.pdf#page=24)

## Replay from PowerShell

Use the same commands in the CLI to reproduce a number without opening a window. From the repository root, this example prints the seed report, solves and prints the final report. Replace the filename with any row from the first table. The final two `q` commands leave the surface and exit the next-datafile prompt.

```powershell
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
$model = '.\research\aae518-project5\submission\p5_AR1.5_th40_plug.fe'
@('report', 'quiet on', 'fluid_solve', 'report', 'q', 'q') |
    & .\build-native-270\bin\evolver.exe -x $model
```

For an interactive CLI, run `& .\build-native-270\bin\evolver.exe -x $model` and type the console commands yourself. The GUI version adds the viewport, source navigation and checked exercises. Both paths use the procedures defined in the selected source file.

## When an observation surprises you

| Observation | What to inspect next |
| --- | --- |
| `report` or `fluid_solve` is unknown | Check the live filename and search the selected source below `read` for that definition. Use the submitted file and **Apply and open Evolve**. A generated Design template can have a different command set. |
| The source shows the new angle but the live model still uses 40° | Applying the selected Editor tab reloads its definitions and seed. Check `print th` in Evolve and confirm the live filename. |
| You see the seed numbers after solving | Check whether you applied the file again. Switching back to Evolve preserves live geometry. Applying the file reloads the seed. |
| The coach says the solve is incomplete | Wait for the engine to finish and send `report`. Check its V*, mesh counts and filename. The first plug exercise also checks that you printed a report during the card. If you loaded the wrong case, use the card's checkpoint retry or apply the correct file before solving. |
| E* looks unlike the Inspector's energy | Evaluate `print total_energy/Lref^2` and compare it with `report`. Inspector energy uses model units. |
| Stopping produces a plausible number | Check V*, residual and mesh counts against the intended run. An interrupted ramp or partially refined mesh can have perfectly finite energy. Restart from a fresh seed for the recorded comparison. |
| You want guided practice constructing the ellipse | **Help > Tutorials > Problem 5: an end drop in an elliptic tube** takes you through Design, a four-blank Editor exercise and an end-drop solve. Its practice file has its own line numbering. |

**Final checkpoint.** Without consulting the code, trace the AR 1.5 plug from a wall vertex to a contact edge, from the edge to a wetted-area integral, and from the integral to a negative pressure prediction. Then open the AR 3 result and name the observation that weakens the same inference there. If you can do both, you can explain what the solver measured and judge where its answer needs more evidence.

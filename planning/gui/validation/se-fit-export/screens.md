# SE-FIT-EXPORT screen evidence

Entries follow the "Evidence format" of
[GATES.md](../../se-fit-mockups/GATES.md). Captures, logs and comparison
images stay in the untracked build tree; paths and SHA-256 digests below.
Agent verdicts are agent reviews only; user approval is separate.

## Screen 12 · Export a surface · E1 E2

Shared by the six captures below.

```text
Card / screen / subset: E1 E2 / 12 / retained open film, Reflect across X = 0, merged seam, Save disabled (ack unchecked)
Deferred controls: none required; Results ribbon Export / Review groups not added (see verdict)
Commit: 559d8fe9 (route) on claude/se-fit-export
Binaries: bin/evolver-gui.exe 89c5a59da0440e7c208879d9dfb357007f6b40e38c0066094383c70b1640ce51
          bin/evolver-engine.exe 74d621718cabe9937c7b0f4d9e7ce3d69d2c8aab0f1e23c5fe5cb7d468295391
Qt 6.8.3 MinGW 13.1.0 / Windows 11 10.0.26300 / QT_SCALE_FACTOR 0.6667 (DPR 1, exact client pixels)
Renderer: real OpenGL context (route check), off-desktop window at -4000,-4000, grabWindow capture
Route: bin/evolver-gui.exe --engine bin/evolver-engine.exe --model fe/cube.fe --directory .
       --verify-stl-export build-gui/s12/route1   (sections 9-10; 145 PASS, 0 FAIL)
Fixture: planning/gui/validation/se-fit-export/fixtures/halfcat.fe 827b3eabb3d6ee766972ac8bf131a00bd12dfa82620224b409516a69ebc703d8
Commands: r; r; g 20; dump halfcat-r.dmp (046f5040e4ebd8a749a4cf723288b381108383bc36300876190ff5ac1927dd26)
Selection / stage: Source Saved halfcat-r.dmp (retained reader engine), Free facets, 1 unit = 1 mm,
       ASCII 12 digits, Reflect across X = 0 x1, Merge coincident edges; Design workspace,
       Local camera, side view (0.35, -1, 0.45), Browser folded, dock scrolled to the top
Approved: approved/12-dark.png E9B1A56CB73860854BA14CE2D2109FDE81DD43834A6123E50F067FB28F8936A1
          approved/12-light.png 38051AAD5E84F0844488D8D7D64B145B16C87DBE15817C7590D9257EAEBA3F41
```

### Captures

| Theme | Client | Capture (build-gui/s12/route1/) | SHA-256 | Content top / dock x / status top |
|---|---|---|---|---|
| dark | 1440x900 | screen12-dark-1440.png | 00ff80a4d4b2f5c1e0300a39f743e1616291c4cf62a40f9da058642cefaea203 | 165 / 1046 / 868 (targets 165 / 1046 / 872: deltas 0 / 0 / -4) |
| dark | 1280x800 | screen12-dark-1280.png | ef54a1acc7d88aa438bdc653bd1694a242befacd9533a57eaa5332ed85afa0bc | 165 / 886 / 768 |
| dark | 1000x768 | screen12-dark-1000.png | 0a20f302a00ce1b3c79342637a58ce4c8c4eee5b486a0110a456e177d149124a | 165 / 606 / 736 |
| light | 1440x900 | screen12-light-1440.png | 16a97bfcf0900c67a721abc5e89da6fcdd11938f9b0affe0248ae2b1a7e296f9 | 165 / 1046 / 868 |
| light | 1280x800 | screen12-light-1280.png | a080b72378b54bb85727c113077d39db249bf8bf73b39f7b2d5b301acd54ca6f | 165 / 886 / 768 |
| light | 1000x768 | screen12-light-1000.png | de14c6d237cb402564db4ebf80fc5357e093a5a46f1e19fb00f1d8262e1ce8b6 | 165 / 606 / 736 |

Dock width 394 at 1440 in both themes. Status top 868: our status bar is 32 px
tall against the reference 28 px; no landmark exceeds the
12 px / 20 px review triggers at the canonical size.

### Landmark record (1440, both themes)

- Layout: Design workspace, Results dock right at full height with the Export
  STL tab, export preview in the viewport, "STL preview / halfcat-r.dmp, 384
  triangles" chip at the upper left (right of the folded Browser header), view
  cube upper right, viewport toolbar bottom centre. Matches approved order.
- Text and units: Source, Selection, Scale (1.000000 mm), Precision (ASCII 12
  digits), Transformed copies (Operation, Copies, Seam, Reflected normals),
  Output preview (Triangles 192 x 2 = 384, 10 vertices welded; Open
  boundaries 2 loops; Walls; Winding; Signed volume marked "open surface: not
  a volume"; Bounds in mm), open-film warning, "Export as an open film"
  acknowledgement, Cancel / Save STL... (Save disabled). Approved shows the
  same information in the same order; ours adds Read again, Winding, Signed
  volume and Bounds rows (E1 diagnostics), so Cancel/Save sit below the fold
  at 1440 and are reached by scrolling (route asserts reachability of the
  warning, acknowledgement, Save, operation and counts at all six sizes).
- Viewport: original (theme frontTint) and reflected copy (theme finish)
  side by side, merged seam drawn in the accent colour and labelled, both open
  loops in the constraint-edge colour and labelled "Open loop 1/2", labels
  apart and inside the viewport (route check). Not colour-only.
- Keyboard and adjacent state: covered by the route's earlier sections
  (cancel, stale source, write failure preserving the destination; single-copy
  E1 state before E2 reflection), see checks.txt s4-s11.
- Compact sizes: 1280x800 and 1000x768 keep the dock at 394 px; the ribbon
  and dock rows fit without overlap; the Design status text elides at 1000.
  150% Windows scaling: not exercised separately (the route runs at DPR 1);
  recorded as a validation gap.

### Differences from the approved design

1. Geometry: the approved image shows a catenoid cut across its waist (axis
   horizontal, seam = the waist circle). The fixture cuts the catenoid along
   its axis (mirror plane x = 0 contains the axis), so the seam is two
   vertical lines and the film reads as an hourglass seen from the side. Same
   semantics (retained open film, reflected copy, visible merged seam, two
   open loops); different cut. The approved mesh is finer (8,192 x 2
   triangles vs 192 x 2). Accepted: the fixture is pinned for exact numeric
   asserts.
2. Results ribbon: ours shows Report / Classify point / Stability; approved
   shows Report / Export / Review groups. The Results ribbon is shared with
   the main relay (Codex); Export STL is reached by the dock tab. Not changed
   here; recorded for the user's decision.
3. Results dock has a Report / Sweep / Export STL tab row above the form
   (approved has none); Cancel/Save scroll with the form (approved pins them
   at the bottom). The dock scroll area belongs to the shared Design panels.
4. Light theme: the Design viewport background stays dark. This is the Design
   default for every theme (`Viewport::designGuideColours`, viewport.cpp
   "Default Design views use the same dark background regardless of the
   theme"), not an export defect. Approved light has a light viewport.
5. The Browser is folded to its header (approved shows none); the Design
   timeline bar ("Features you add appear here, in build order.") shows below
   the viewport (approved has none). Both are the shared Design workspace.
6. Label placement: "Reflected copy" sits at the foot of the seam next to
   "Merged seam"; legible and apart, but it points at the seam end rather
   than the middle of the copy.

### Verdicts

- Visual (agent): PASS WITH DIFFERENCES. Workspace, information order,
  primary action, warning state, selection, units and viewport semantics
  match; differences 1-6 above are recorded, none hides a blocking reason or
  confuses the result with the live model. User approval pending.
- Functional: PASS (route 145 PASS / 0 FAIL; Save disabled until the
  acknowledgement; reachability at all sizes).
- Numerical: PASS (independent reader `stl_reader.py check build-gui/s12/route1`:
  triangle counts, mirror image across x = 0 worst 3.9e-17, 0 doubled faces,
  winding, boundary loops).
- Reviewer: agent (SE-FIT-EXPORT session 12), 2026-12-22.

## Screen 13 · Review a sequence · E3 E4 E5

Shared by the six captures below.

```text
Card / screen / subset: E3 E4 E5 / 13 / bubble sequence, frame 2 selected, frame 3 missing, paused,
       camera locked, Mean curvature on a Fixed scale, volume centroid on, mass center unavailable
Deferred controls: none required; Results ribbon Export / Review groups not added (as Screen 12)
Commit: session 19 route section 9c (see checks.txt s19) on claude/se-fit-export
Binaries: bin/evolver-gui.exe a8200122c830b6387aa2599c406376444dba63f40ceed73ad734fe17d5becb23
          bin/evolver-engine.exe 74d621718cabe9937c7b0f4d9e7ce3d69d2c8aab0f1e23c5fe5cb7d468295391
Qt 6.8.3 MinGW 13.1.0 / Windows 11 10.0.26300 / QT_SCALE_FACTOR 0.6667 (DPR 1, exact client pixels)
Renderer: real OpenGL context, off-desktop window at -4000,-4000, grabWindow capture
Route: bin/evolver-gui.exe --engine bin/evolver-engine.exe --model fe/cube.fe --directory .
       --verify-sequence build-gui/s19/r3   (section 9c; 124 PASS, 0 FAIL; two runs gave identical PNGs)
Fixture: planning/gui/validation/se-fit-export/fixtures/bubble/ (cube.fe, r; g 40 0/1/3 times, V = 1)
       bubble_0.dmp 1e875aaba90286d44862fdd4abd25d093e5d7737b1f798a9446000fe6b832924
       bubble_1.dmp 782cdccba1396631b53892c255309549a0724c75762f2e0b79d9cb0c354b456a
       bubble_3.dmp 5c1d52415e01f4a9ad2eec8f0a2608254a37d3c13f3c55ecc7254e1257305614 (density 1)
Selection / stage: Sequence tab, folder bubble, FE and DMP, Number in name, Lock camera on, frame 2
       (bubble_1.dmp, 96 triangles) selected, Facet colour Mean curvature, Scale Fixed across frames,
       Volume centroid on; Design workspace, Local camera (default view), Browser as opened
Approved: approved/13-dark.png E546D9A3BC8E3C4A4196F63E0C64CABA2D4F3AE8565E8AF6E534063A5FC1DB54
          approved/13-light.png 15FDA1E2AB23601F4D3123AEBE9191298DB288C5731EEAAB1EECD188A6AD111B
```

### Captures

| Theme | Client | Capture (build-gui/s19/r3/) | SHA-256 | Content top / dock x / status top |
|---|---|---|---|---|
| dark | 1440x900 | screen13-dark-1440.png | 00535ad133b91a156112a9cce4822d6275422af7169b2fb69ab82bff59e8a811 | 165 / 1046 / 868 (targets 165 / 1046 / 872: deltas 0 / 0 / -4) |
| dark | 1280x800 | screen13-dark-1280.png | b3106d175e4dcfbd5a92ac1cf9c6e17e7568fa26d2463f84edff2a85fa8e79c5 | 165 / 886 / 768 |
| dark | 1000x768 | screen13-dark-1000.png | f635d564dabd1d82534838d7807b3bde8ff9d88d85764b9d3a3a8a3328ce2e74 | 165 / 606 / 736 |
| light | 1440x900 | screen13-light-1440.png | 7ea576cc322d4b48b2a21a115c12256624bd63a9a7f4360320d127f183f01351 | 165 / 1046 / 868 |
| light | 1280x800 | screen13-light-1280.png | 0b6ecb54ac4a2fa1fcebc5d7bba27a0f61b79f79a66cbc43293fde9d9a370ed3 | 165 / 886 / 768 |
| light | 1000x768 | screen13-light-1000.png | 0c44fdb7abebf6bdceb0cb9bd555162ca89fee945e2a0728b9b89db0bb5397fd | 165 / 606 / 736 |

Dock width 394 at every size. Status top 868 at 1440 (32 px status bar
against the reference 28 px), as Screen 12; no landmark exceeds the review
triggers at the canonical size.

### Landmark record (1440, both themes)

- Layout: Design workspace, Results dock right at full height on the
  Sequence tab, frame 2 as the viewport content with the chip "Read-only
  preview - bubble_1.dmp / 96 triangles" at the upper left, the curvature
  legend plate ("Mean curvature (1/model length)", 1.595 to 1.704, "Fixed
  across 3 frames", "+ Volume centroid") lower right, centroid cross at the
  sphere centre, view cube upper right, viewport toolbar bottom centre.
- Dock information order matches approved: "Saved sequence / Read-only",
  Filter, Order, Lock camera across frames (checked), frame table (Frame,
  Number, Source, State; row 02 selected; row 03 "Missing" in the warning
  colour, text not colour-only), previous / Play / next with "Frame 2 of 4",
  equilibrium note, Overlays (Facet colour Mean curvature, Scale Fixed across
  frames, curvature summary, Volume centroid checked with "Body 1: (0.5, 0.5,
  0.5)", Mass center "Unavailable - no density"), trust note, "Open read-only
  viewer...". Ours adds the folder row, a gap/step note and a reader status
  line, so the trust note and viewer button sit below the fold at 1440 and
  are reached by scrolling (route asserts reachability at all six sizes).
- Units: the legend and summary state 1/model length (engine units; the
  fixture has no unit declaration). Approved shows mm^-1 illustrative data.
- Functional states named in the gate row are route sections already in
  checks.txt: step into the gap and pause at the missing file (s14 sections
  3-4), reopen read-only (s18 section 9b), unsupported curvature on the mound
  contact line (s17 section 8), no implicit execution (sandboxed readers,
  trust note; s14), no live edits or document writes (section 10 isolation:
  live revision, generation, History and the dumped surface unchanged).
- Compact sizes: 1280x800 and 1000x768 keep the dock at 394 px; the table
  has no horizontal scroll and the State column shows Missing (route check);
  150% Windows scaling not exercised separately (route at DPR 1): validation gap.

### Differences from the approved design

1. Sphere prominence: approved fills about 60% of the viewport height, ours
   about 30%. The locked camera frames the union bounding box of the Ready
   frames through the shared D-EXP-6 paint-time fit (projected box corners,
   scale 0.85), which stays fixed across frames and any orientation; a
   tighter vertex fit would move between frames. Not tuned to the picture.
2. Mesh: 96 triangles (one refinement) vs approved 4,096; values are the
   fixture's measured ones (legend 1.595-1.704 vs illustrative 0.08-0.12).
3. Results ribbon Report / Classify point / Stability vs approved Report /
   Export / Review (shared, Codex; user decision, as Screen 12).
4. Report / Sweep / Export STL / Sequence tab row above the form; extra
   folder, step and reader-status rows push the viewer button below the fold.
5. Light theme: the Design viewport background stays dark (Design default,
   as Screen 12 difference 4).
6. Browser shows the live cube.fe tree and the Design timeline bar shows
   below the viewport (approved shows a design tree and feature chips): the
   shared Design workspace for the live document, not the sequence.

### Verdicts

- Visual (agent): PASS WITH DIFFERENCES. Workspace, information order,
  selection (frame 2), warning state (Missing row), playback controls, overlay
  semantics (fixed legend, centroid, mass center unavailable with its reason)
  and the read-only labelling match; differences 1-6 recorded, none hides a
  blocking reason or confuses the sequence with the live model. User approval
  pending.
- Functional: PASS (route 124 PASS / 0 FAIL, captures at six sizes with
  state, legend, marker and reachability asserts).
- Numerical: PASS (bubble frame 2: V = 1, mean H 1.63399, |H R - 1| 0.01364,
  centroid within 2.2e-16 of (0.5, 0.5, 0.5); frame 4 |H R - 1| 0.0009021).
- Reviewer: agent (SE-FIT-EXPORT session 19), 2026-12-22.

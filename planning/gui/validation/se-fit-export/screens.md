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

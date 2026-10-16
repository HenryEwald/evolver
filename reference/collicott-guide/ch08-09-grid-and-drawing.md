# Ch. 8–9: Grid management and the drawing convention

Book pp. 95–105. Paraphrased notes. Book demo files `refine_face_demo.fe`,
`refine_face.fe` and `KV.fe` are not in this repository.

## Ch. 8 Grid management

Refinement and iteration are independent; alternate them early on. Keep:

1. edge-length range within **one order of magnitude**;
2. face aspect ratio near 1;
3. face-area range within **two orders of magnitude**.

Equal edge lengths do not rule out near-zero-area faces; watch both
histograms.

### Edge refinement

- `l` prompts for a threshold; answering `h` prints an edge-length histogram.
  `l 0.9` is the non-interactive form; it equals `refine edge where length >
  0.9`.
- `cube.fe` example: 24 diagonals (0.5–1) + 12 cube edges (1–2). Refining the
  12 long edges gives 72 edges, not 48: each face gains new edges from the face
  center to the new mid-edge vertices (`set edge color red where length > 0.6`
  shows which are which). Refinement retriangulates the faces touching a split
  edge.
- Targeted forms: `refine edge where id <= 12`,
  `refine edge where original <= 12` (includes children of those edges),
  `refine edge ee where sum(ee.vertex,z) > 1.5`, `mound.fe`'s
  `re := refine edge where on_constraint 1`.

### Face refinement (`refine_face_demo.fe`)

- `r` splits every edge at its midpoint and joins the midpoints: 4 similar
  triangles, aspect ratio preserved. It cannot be restricted to a subset (the
  demo cheats).
- `refine edge` on the three edges of one face: also 4 triangles, but two
  have higher aspect ratio; the edge order matters.
- `refine face` (demo: `refine face where color==lightgreen`) adds a centroid
  vertex and gives 3 triangles with higher aspect ratio.
- Clean-up of a skinny patch: `refine edge where id >= 7 and id <= 9`, `u`,
  `{vertex_average vertex[19];}3`.
- Prefer refining long edges over refining large faces:
  `refine edge where not fixed and length > 0.95` gives better triangles than
  `refine face where area > 0.45`. Dump before trying
  (`dump "refined1.dmp"`).
- To remove tiny features: `t` (trim short edges) and `w` (weed small faces).
  Both may refuse when a removal would make constraint membership ambiguous
  (e.g. neighbouring edges on different constraints).

### `vug`

- `vug := {{V 3; u 3; g3}3;}` (vertex average, equiangulate, iterate) is the
  book's standard grid tidier; it lives in the `skeleton.fe` template.
- Caution: near convergence `vug` perturbs the surface and can raise the
  energy. Use fewer `V` steps late, or skip it. Extra `u` is harmless.
- Vertices and bodies cannot be refined; only edges and faces.
- Exercise: compare uniform gridding of `KV.fe` (~50 faces) using `l`, `r`,
  `refine face`, `refine face where area > 0.25` and `K`. Watch for 9th-digit
  floating-point ties near curved walls when selecting by coordinate.

## Ch. 9 Drawing convention

Context: Fig. 9.1 defines a half-hemisphere spherical tank with two adjustable
vanes near the wall at different gaps: the author's 3-D critical-wetting
experiment on Blue Origin New Shepard (June 2016), grown out of Weislogel's
"Vane Gap" ISS work and Yongkang Chen's vane-wall gap PhD (Chen later wrote
SE-Fit). Half-tank modeling began in 2009 to save time; asymmetric filling
seen in flight shows the symmetry assumption was unwise. Today, model the full
tank.

### Symbols (Table 9.1)

| Item | Symbol |
|---|---|
| Outline vertex | small filled circle |
| Outline edge | blue line with direction arrow |
| Fluid vertex | filled circle |
| Fluid edge | black line with direction arrow |
| Fluid face | not drawn; number with a circular arrow |
| Edge number | number with underscore near the arrow |
| Constraint | `C#` or `C<name>` (e.g. `C5`, `Ctnk`) at the edge |
| Wetting constraint | `C#W` or `C<name>W` (e.g. `C5W`, `CtnkW`) |
| Nonnegative constraint | line from the boundary with an arrowhead at the other end |
| Double nonnegative | double line, arrowheads at both ends |

### Numbering

- Number outline vertices and edges first (N_Ov, N_Oe); fluid elements start
  at N_Ov + 1 and N_Oe + 1.
- **Do not leave gaps** in numbering: elements after a gap are renumbered at
  load. Query with `list vertex where original==37` instead of
  `list vertex[37]`, or put `keep_originals` at the top of the datafile
  (keyword confirmed in `src/datafile.lex`).
- Mark wetting constraints with `W` to avoid assigning the wrong constraint
  to an edge.

## Ambiguity in the scan

- Book p. 104 (Fig. 9.2, the initial top view of the Fig. 9.1 model) is
  cropped on the right in the scan; only the figure is lost.
- Fig. 9.1 constraint labels (C6–C34, C20 = wetting the wall) are legible
  only in part; the full constraint list for this model is not printed in the
  book.

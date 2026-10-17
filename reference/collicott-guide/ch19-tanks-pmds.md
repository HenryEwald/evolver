# Ch. 19: Tanks and PMDs (capsule tank, bubble, vanes)

Book pp. 161–171. Paraphrased notes. Book file `tank1.fe` is summarized
below; it is not in this repository. Compare `fe/tankex.fe`,
`fe/vanetank.fe` and `fe/vanetank-ring.fe`.

## History

- Brakke's `tankex.fe` has shipped since the early 1990s. Brakke applied the
  code to helium vapour bubbles in the rotating liquid-helium dewar of Gravity
  Probe-B (unpublished). Jim Tegart (Martin-Marietta) was the earliest
  aerospace user for propellant management device (PMD) analysis. Today PMD
  specialists use it routinely. Sponges and traps are treated as separate
  features.

## Tank outline (§19.1, `tank1.fe`)

Capsule: cylinder radius `rt`, length `2*zc` on the z axis, hemispherical
domes. Liquid has zero contact angle, so the **gas bubble** is faceted.

```
#define rt (1)   // tank radius
#define zc (1.2) // cylinder half-length
constraint tankout // tank outline only
formula: z > zc ? rt^2-(x^2+y^2+(z-zc)^2) = 0 : \
         z >= -zc ? rt^2-(x^2+y^2) = 0 : \
         rt^2-(x^2+y^2+(z+zc)^2) = 0
```

- One constraint covers top dome, cylinder and bottom dome with nested
  in-line conditionals (`?:`); named constraints (`tankout`) are allowed.
- 10 outline vertices (poles at z = ±(zc+rt), four at z = −zc and four at
  z = zc on the axes), 20 outline edges `fixed bare no_refine color blue`
  (dome and junction edges on `tankout`; the four cylinder edges 9–12 are
  straight so they have no constraint), then
  `read` `{refine edge where on_constraint tankout;}5` (each edge into 32).
- Notes: multi-character defined names with parenthesized values; `fixed`
  outline edges pass `fixed` to children; `bare` means no faces expected;
  `no_refine` blocks general refinement but an explicit refine command still
  works; colour outline edges (default black).

### Interior and bubble

- Because `tankout` is written as `rt^2 - (...) = 0`, the same formula works
  as a nonnegative "inside the tank" constraint:
  `constraint intank nonnegative` with the identical three-branch formula.
- Bubble: 6 vertices (octahedron: (0,0,±zc) and (±rt,0,0), (0,±rt,0)) on
  `intank`, 12 edges (book numbers them 21–32), 8 faces, body
  `1 1 2 3 4 5 6 7 8 density 0 volume 4*(PI/3)*rt^3` (gas, zero gravity).
- Run: `r;g;r;g50;r;g50`; the bubble becomes a sphere (Fig. 19.2).
- Orientation check: `set face backcolor red`, rotate, and confirm no red
  faces are visible; `v` should report 4π rt³/3.
- Double the bubble (`b` or `body[1].target *= 2`), refine once,
  `{vug;g200}10`: vertices now hit the wall. Mark dry wall contact:

  ```
  showdry := set face ff color lightgray where sum(ff.vertex,hit_constraint intank)==3
  showdry
  ```

  Then `show face where color == white` hides the dry patch (Fig. 19.3).
  Zero contact angle means dry wall and free surface cost the same, so a
  faceted bubble touching the wall is the correct model (see Ch. 4 notes).

## Vanes (§19.2)

- Vanes are zero-thickness constraints on fluid vertices (fine when vane
  thickness ≪ tank radius). Example: four central vanes along the axis
  reaching `WV` out in ±x and ±y. The bubble becomes annular.
- Outline per vane: wall-end vertices `WV 0 ±(zc+sqrt(rt^2-WV^2))` on
  `tankout`; one centreline edge for the vane intersection plus one edge per
  vane.
- Constraints:

  ```
  constraint xzero // vane plane
  formula: x = 0
  constraint yzero // vane plane
  formula: y = 0
  constraint xpvane nonnegative // between +x vane and wall
  formula: (x-WV)*(rt-x) = 0
  ```

- Fluid vertices in the +x half of y = 0: `WV 0 zc`, `WV 0 -zc`, `rt 0 0`
  on `yzero xpvane`; edges between them on the same constraints. Repeat for
  the other three vane planes (vertices 22–30, edges 29–37); edges 38–49
  span from one vane plane to the next; 12 faces, one body. Volume
  `5*rt^3`; refine and iterate with `vug; g20010` to get Fig. 19.5.
- Fig. 19.6: ullage bubble around the four central vanes (side and end
  views).

## Exercises (candidate template tests)

The repository's accepted zero-vane reference is
[PT2-ring-phaseA-V25-results.md](../../planning/fluid/validation/PT2-ring-phaseA-V25-results.md).
The implementation gate is [ZV1.txt](../../planning/fluid/validation/ZV1.txt);
the production workflow is [template 15](../../gui/user-guide.html#fluid-zero-vanes).
These cover specified states, not every fill. Unresolved fills, vertical pushes
and a complete mesh study remain separate work. Do not commit the source PDF.

- 2:1 elliptic domes (`#define rb` = rt/2): tank volume; cylinder length for
  equal volume to the hemispherical tank.
- Bubble volume `2*rt^3`: find a non-symmetric minimum (Fig. 19.6).
- Four vanes at the tank wall reaching inward distance `WV`.

## Ambiguities in the scan

- Book p. 167 contains raw LaTeX (`\end{verbatim}` … `\begin{verbatim}`)
  and a truncated sentence ("This does no…") around the `xpvane` constraint.
  A rescan confirmed this is in the printed book itself, so the missing text
  cannot be recovered.
- Fig. 19.2 (book p. 165) is cut off on the left; Fig. 19.5 (book p. 170) is
  printed rotated and partly cropped.
- The outline-edge listing for vanes (`21 1 10`, `22 7 18`) reuses numbers
  already used for bubble elements in §19.1; the vane model replaces the
  §19.1 bubble, so numbering restarts.
- The `xpvane` formula `(x-WV)*(rt-x)` keeps vertices between the vane tip
  x = WV and x = rt; for a central vane reaching out to WV this reads as
  "between the vane edge and the wall" as the book says, but confirm intent.

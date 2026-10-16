# Collicott, *A Practical Guide to Surface Evolver for Problems in Fluid Mechanics and Space Flight*

These are internal reference notes on Steven H. Collicott's book (Purdue
University, © 2026, dated August 24, 2026). The notes are paraphrased and
condensed from a 175-page scan, with short code listings reproduced for
reference. The book itself is not in this repository; do not add the PDF.

**What the book covers.** It shows how to model capillary fluid statics with
Surface Evolver for aerospace and microfluidics work: wetting by contact-line
energy integrals, volume and gravity methods, writing datafiles, mesh
management, curved walls, quantities, stability, critical wetting, and tanks
and PMDs. It is user-level: it does not describe the C engine internals.

**How to use these notes.**
- Fluid modeler (`gui/fluid/`, D-143): wall-integral derivations, physics-gate
  reference cases and pitfalls.
- Datafile authoring and debugging: worked `.fe` patterns.
- Physics gates: candidate known-answer cases are in
  [gates-and-gaps.md](gates-and-gaps.md).

Book files named in the notes (`veeplate_grav.fe`, `corner1.fe`,
`sphere_mi.fe`, `tank1.fe`, `good_cyl.fe`, …) are **not** in `fe/`. Where the
notes reproduce one, rebuild it from the listing and run it before you rely
on it; the scan has typos, recorded under "Ambiguities" in each file. The
author warns that AI-written `.fe` files must be verified (§1.3).

## Files

| File | Book chapters | Use it for |
|---|---|---|
| [ch01-03-foundations.md](ch01-03-foundations.md) | 1 Intro, 2 Low-g, 3 Capillary physics | Bond number, nondimensional energy, `cube.fe`/`mound.fe` lessons, spikes and `vug` |
| [ch04-wetting-energy.md](ch04-wetting-energy.md) | 4 Wetting and energy | Contact-line `energy` integrals, Green's theorem checks, wet vs dry, θ = 0 trap, cube corner, view transforms |
| [ch05-volume-gravity.md](ch05-volume-gravity.md) | 5 Volume and gravity | Default z-prism volume and gravity as quantities, when they fail, mesh vs reality |
| [ch06-creating-fe-files.md](ch06-creating-fe-files.md) | 6 Creating SE-files | Design workflow, folded plate, `#define` vs `PARAMETER`, curved outlines |
| [ch07-droplet-in-corner.md](ch07-droplet-in-corner.md) | 7 Droplet in a corner | `content` integrals, custom gravity quantity, edge-direction sign rule |
| [ch08-09-grid-and-drawing.md](ch08-09-grid-and-drawing.md) | 8 Grid management, 9 Drawing convention | Refinement commands, mesh-quality targets, numbering and `keep_originals` |
| [ch10-11-curved-walls-nonnegative.md](ch10-11-curved-walls-nonnegative.md) | 10 Curved walls, 11 Nonnegative constraints | `convex` gap energy vs explicit gap integrals, cylinder wetting, "between" constraints |
| [ch12-13-quantities.md](ch12-13-quantities.md) | 12 Quantities, 13 Center of mass | Quantity types, mass center, banded fill diagnostic, `method_instance` sums, sphere-tank verification |
| [ch14-16-stability-critical-wetting.md](ch14-16-stability-critical-wetting.md) | 14 Capillary stability, 15 Critical wetting, 16 Modified Concus–Finn | Critical Bond number (three methods), `corner1.fe`/`corner2.fe`, θ_crit = 45° |
| [ch17-18-capillary-advance-gravity-gradient.md](ch17-18-capillary-advance-gravity-gradient.md) | 17 Capillary advance, 18 Gravity gradient | Flow-regime scaling, SE vs CFD, orbital gravity-gradient energy |
| [ch19-tanks-pmds.md](ch19-tanks-pmds.md) | 19 Tanks and PMDs | Capsule tank with conditional constraint, bubble, dry-patch display, vanes |
| [appendices.md](appendices.md) | A–E | `skeleton.fe`, constants, defaults table, debugging checklist, axisymmetric shooting method |
| [gates-and-gaps.md](gates-and-gaps.md) | (synthesis) | Candidate physics gates, missing product features, pitfalls to check |

## Scan coverage

The scan holds book pages 1–187 on 175 PDF pages (blank pages removed).
Book p. 137 came from a separate rescan; the original scan had p. 136 twice.
Book pp. 132, 138, 150 and 178 are blank in the book itself (owner-confirmed).

These are defects in the printed book, not in the scan (a rescan confirmed
p. 167):

- Ch. 13 ends at an empty "13.1 Summary" heading.
- Ch. 16 (Modified Concus–Finn) has only its title page.
- §14.2 poses the two-hole cube but does not work it. Fig. 14.2 has a caption
  but no plot.
- Book p. 167 prints raw LaTeX and a truncated sentence ("This does no…").
  Figures 9.2, 19.2 and 19.5 are cropped.

## Key references cited by the book

- Abramson (ed.), NASA SP-106 (1966): the analytic meniscus in a spherical
  tank (Fig. 11.14).
- Concus and Finn, and Finn, *Notices AMS* 46(8), 1999: critical wetting.
  Chernous'ko (1968, in Russian) reached the same result independently.
- Collicott and Weislogel, *AIAA J.* 42:289–295, 2004: computing existence and
  stability of capillary surfaces with Surface Evolver.
- Chen and Collicott, *AIAA J.* 2004–2006, and Chen's PhD thesis, Purdue
  2003: vane–wall gap wetting.
- Weislogel et al., *Acta Astronautica* 65, 2009: the ISS Capillary Flow
  Experiments.
- Slobozhanin and Alexander, *Phys. Fluids* 15, 2003: stability of
  disconnected capillary surfaces.
- Veal, Master's thesis, Purdue, May 2026: gravity-gradient effects in large
  orbiting tanks.

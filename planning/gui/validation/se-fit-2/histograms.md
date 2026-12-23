# Histogram commands and existing plots (SE-FIT C5)

Read from the source on 2026-12-23. None of these selects the free surface, or
records scope, stage and revision.

| Where | What it counts | Bins | Limits |
|---|---|---|---|
| `histogram(generator, expression)` (`src/evaltree.c`) | any generator and expression | 21 from the smallest to the largest value of that call; the manual and the GUI say 20 | text with 5 digits; the bins move with the data; one line when all values are equal |
| `loghistogram(...)` | the same | one for values <= 0, then 20 logarithmic from the smallest positive value | as above |
| `l` and `t`, answer `h` (`edge_histogram`) | length of every edge | powers of two of the overall size | walls and fixed facets included; the end bins take everything beyond them; the size, and so the bins, can change |
| `w`, answer `h` (`area_histogram`) | area of every facet | powers of two of a reference area | as above |
| `K`, answer `h` (`skinny_histogram`) | smallest angle of every facet | powers of two of pi | wrong angles: FIX-284 |
| `n`, answer `h` | dihedral angle, by `histogram(vertex,dihedral)` or `ridge_histogram` | as the command, or powers of two | no length or area |
| Analysis, Print histogram (`gui/analysis.cpp`, action `analysis.histogram`) | sends `histogram` or `loghistogram` | as the command | prints to the console; no plot |
| Mesh target check (C1) | longest free edge and counts | none | no distribution before C5 |
| Sweep, limit family, regime and critical plots | results against a parameter | none | not distributions |

C5 therefore keeps the engine as the source of the selection, the values and the
count, and sorts the listed values into stated bins in `gui/fluid/meshdistribution.cpp`.
The existing commands and the Analysis button are unchanged.

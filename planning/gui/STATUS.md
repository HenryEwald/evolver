# Integrated GUI implementation status

Updated: 2026-09-27

## Current state

Phase **21 - Coverage closure batches** is **in progress** (2026-09-26).
The exact next task is card **[21q](sessions/21q.md)** (Legacy energy
declarations); its copy/paste prompt is in
[session 21](sessions/21.md). **Full release remains incomplete.** Phase 22
is blocked on phase 21: five phase-22 requests found the prerequisite
unmet, took no phase-22 measurement, and ran cards 21b, 21c, 21d, 21e and
21j instead ([session 22](sessions/22.md)).

Card [21p](sessions/21p.md) is closed (**D-095**). A compound quantity
(`function`, from the Expression builder under a new Quantity function
check context), a quantity's starting `lagrange_multiplier`, a method
instance's `element_modulus`, the three default method names and
`hessian_special_normal_vector` are typed fields, set with the Quantities
dock and the Model settings dock's Default methods and special normal
group. The method catalog gains generated gradient and Hessian columns
(14 rows have no gradient: info_only only, else error 1578), and the knot,
curvature and elastic families (74 methods) carry measured requirements
(2-D facets, the linear model, the elastic facet attributes, ackerman's
dimension). The rules are measured on the CLI (47 probes). Gate
`--verify-quantity-methods` 20/20: the browser equals basic_gen_methods[]
row by row; every family method in a soap-film cube, a string loop, without
its attributes and after `M 2` is refused by the author exactly where the
CLI refuses it (233/233); the compound and default-method fixtures built
with the widgets print and evolve like the handwritten files, and Apply
agrees. fe/mylarcube.fe without its define lines is now refused on open
(the engine refuses it too); the 21m route was adapted. Visual authoring
**56 of 80**, operational **140 of 196**. Regressions: 45 routes, 0 FAIL
(roundtrip KNOWN). `src/` and protocol v1 are unchanged. See [validation
summary](validation/21p-native/summary.txt).

### Closed phase-21 cards

| Card | Family | Decision | Gate | Visual authoring after |
| --- | --- | --- | --- | --- |
| [V13a](sessions/V13a.md) | Histogram form expression scope | D-078 | `--verify-analysis` 40/40 | 19 of 80 |
| [21a](sessions/21a.md) | Author model open, save, text/visual sync | D-079 | `--verify-model-text` 63/63 | 21 of 80 |
| [21b](sessions/21b.md) | Authoring identity and runtime binding | D-080 | `--verify-binding` 25/25 | 23 of 80 |
| [21c](sessions/21c.md) | Datafile lexical round trip, patch ownership | D-081 | `--verify-lexical` 55/55 | 28 of 80 |
| [21d](sessions/21d.md) | Datafile spelling aliases | D-082 | `--verify-aliases` 54/54 | 31 of 80 |
| [21e](sessions/21e.md) | Datafile macros, startup file references | D-083 | `--verify-macros` 49/49 | 33 of 80 |
| [21f](sessions/21f.md) | Internal variables, constants, named colors | D-084 | `--verify-internals` 18/18 | 36 of 80 |
| [21g](sessions/21g.md) | Matrix and special expression functions | D-085 | `--verify-special` 19/19 | 38 of 80 |
| [21h](sessions/21h.md) | String expressions | D-086 | `--verify-strings` 17/17 | 39 of 80 |
| [21i](sessions/21i.md) | Quantity values, attribute references | D-087 | `--verify-references` 21/21 | 41 of 80 |
| [21j](sessions/21j.md) | Constraint and boundary integrands | D-089 | `--verify-integrands` 32/32 | 43 of 80 |
| [21k](sessions/21k.md) | Element values and orientation preview | D-090 | `--verify-element-values` 27/27 | 47 of 80 |
| [21l](sessions/21l.md) | Element flags and qualifiers | D-091 | `--verify-element-flags` 19/19 | 48 of 80 |
| [21m](sessions/21m.md) | Extra attribute declarations | D-092 | `--verify-attributes` 20/20 | 49 of 80 |
| [21n](sessions/21n.md) | Parameters, tolerances and warning controls | D-093 | `--verify-tolerances` 17/17 | 52 of 80 |
| [21o](sessions/21o.md) | Evolution settings in datafiles | D-094 | `--verify-evolution-settings` 16/16 | 53 of 80 |
| [21p](sessions/21p.md) | Named quantity and method closure | D-095 | `--verify-quantity-methods` 20/20 | 56 of 80 |

Operational coverage has stayed at **140 of 196** through these cards. The
full closing paragraph of each card, the coordinator session and every
earlier phase (01 to 20, V01 to V14) are in
[STATUS-history.md](STATUS-history.md); read it only when a card names one of
them as background.

### Regressions for a phase-21 card

Run [validation/regressions.ps1](validation/regressions.ps1) (every route in
[validation/regression-routes.txt](validation/regression-routes.txt), four at
a time, about 90 s). Raw route evidence stays untracked under
`build-21-gui/regressions/`. Commit only the one-line-per-route result with
`-Summary planning/gui/validation/<card>-native/regressions.txt`, plus the
card's own gate directory. See the procedure in [session 21](sessions/21.md).

## Exact next task

Card **[21q](sessions/21q.md)** - Legacy energy declarations.

Copy/paste prompt: `Implement continuation 21q (Legacy energy declarations) from planning/gui/sessions/21q.md. Read the V14 evidence and the background card first; run its real-engine gate, update coverage/status, and stop.`

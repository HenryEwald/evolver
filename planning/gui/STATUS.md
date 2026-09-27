# Integrated GUI implementation status

Updated: 2026-09-26

## Current state

Phase **21 - Coverage closure batches** is **in progress** (2026-09-26).
The exact next task is card **[21o](sessions/21o.md)** (Evolution
settings in datafiles); its copy/paste prompt is in
[session 21](sessions/21.md). **Full release remains incomplete.** Phase 22
is blocked on phase 21: five phase-22 requests found the prerequisite
unmet, took no phase-22 measurement, and ran cards 21b, 21c, 21d, 21e and
21j instead ([session 22](sessions/22.md)).

Card [21n](sessions/21n.md) is closed (**D-093**). A parameter's
optimization is a typed field of the Author model: optimizing_parameter
with pdelta and pscale as constant expressions, empty for the engine
defaults 0.0001 and 1 (an optimizing parameter without pdelta now imports;
21d refused it), set with the Declarations dock's optimization row;
constraint_tolerance and scale_limit are model settings in the Model
settings dock's Tolerances and warnings group, written after the
parameters they may read; each suppress_warning / unsuppress_warning line
is an ordered warning control (warning table: number, Suppress, Unsuppress,
Change, Remove, each line's effect and the list the engine holds). The
target tolerance is a fixed quantity's own tolerance (Quantities dock); the
global target_tolerance is no datafile header keyword (SYNTAX ERROR 1106).
The rules are measured on the CLI (33 probes, the engine's dumped warning
list, WARNING 1639 printed or silenced). Gate `--verify-tolerances` 17/17:
an optimizing fixture authored with the widgets, its canonical emission and
the handwritten file print the same values and evolve identically (hh 1.2
to 0.9377 after r, g 10, g 5), and Apply agrees; kept text takes each change as
a byte patch. Visual authoring **52 of 80**, operational **140 of 196**.
Regressions: 43 routes, 0 FAIL (roundtrip KNOWN). `src/` and protocol v1
are unchanged. See [validation summary](validation/21n-native/summary.txt).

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

Card **[21o](sessions/21o.md)** - Evolution settings in datafiles.

Copy/paste prompt: `Implement continuation 21o (Evolution settings in datafiles) from planning/gui/sessions/21o.md. Read the V14 evidence and the background card first; run its real-engine gate, update coverage/status, and stop.`

# Integrated GUI implementation status

Updated: 2026-09-26

## Current state

Phase **21 - Coverage closure batches** is **in progress** (2026-09-25).
The exact next task is card **[21j](sessions/21j.md)** (Constraint and
boundary integrands); its copy/paste prompt is in
[session 21](sessions/21.md). **Full release remains incomplete.** Phase 22
is blocked on phase 21: four phase-22 requests found the prerequisite
unmet, took no phase-22 measurement, and ran cards 21b, 21c, 21d and 21e
instead at the user's choice ([session 22](sessions/22.md)).

Card [21i](sessions/21i.md) is closed (**D-087**). Quantity, method
instance and variable values (`name.value`, `total name`, `name.pdelta`) are
typed QuantityValue nodes; element paths through indexed subelements
(`ff.edge[1].vertex[2].x`, dotless spellings too) are ElementRef chains;
indexed attributes (`vv.newx[2]`, `x[i]`) are typed. The attribute catalog
is the grammar's getattrib rules with the element types measured on the CLI
for all five types (240/240 agree). The builder builds them with the picker
and a new Element path row, and knows the Program dock's element names at
the insertion point. Measured and refused: `.value` in a datafile value (the
CLI ends) or constraint formula (never finishes), an indexed extra attribute
with no element (silently reads element 1), a facetedge's valence (engine
internal error). The acceptance tally now parses each field in its element
scopes (the 183 quantity-value nodes were an out-of-scope artifact). Gate
`--verify-references` 21/21: a dock-built program prints the same lines in
the active engine, a separate engine and the CLI; fe/rewrap.cmd and
fe/knotty.fe fixtures agree with the engine. Visual authoring **41 of 80**,
operational **140 of 196**. Regressions pass except the known roundtrip
CRLF failures (same 11 lines). `src/` and protocol v1 are unchanged. See
[validation summary](validation/21i-native/summary.txt).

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

Card **[21j](sessions/21j.md)** - Constraint and boundary integrands.

Copy/paste prompt: `Implement continuation 21j (Constraint and boundary integrands) from planning/gui/sessions/21j.md. Read the V14 evidence and the background card first; run its real-engine gate, update coverage/status, and stop.`

# Integrated GUI implementation status - history

Moved out of [STATUS.md](STATUS.md) on 2026-09-26 so that each session reads
only the current state. Nothing here is current: it is the closing record of
phase-21 cards 21a to 21o, the phase-21 coordinator session, every earlier
phase in reverse order, and the gate summary of phases 01 to 18. The text is
unchanged except for this header and the 21i, 21j, 21k, 21l, 21m, 21n and
21o paragraphs, moved here when cards 21j, 21k, 21l, 21m, 21n, 21o and 21p
closed.

## Phase 21 cards 21a to 21o and the coordinator session

Card [21o](sessions/21o.md) is closed (**D-094**). The datafile header's
evolution settings are typed fields of the Author model: the toggles
autopop, autopop_quartic, area_normalization, effective_area, jiggle and
runge_kutta, the autochop length, the diffusion coefficient and the scale
with `fixed`, set with the Model settings dock's Evolution settings group
(titles, meanings and manuals from the phase-13 action registry where it
has the runtime control). The rules are measured on the CLI (38 probes): a
missing value, a repeated line and two settings on one line are refused;
a scale line directly after a parameter declaration is that parameter's
pscale, so the emission never writes one there; conj_grad is no header
keyword (SYNTAX ERROR 1106) and is refused with the read-section toggle
named. Gate `--verify-evolution-settings` 16/16: fe/100grain.fe imports
with no source-only region, and the engine reports the same toggle states
and scale after loading the original and the generated file, which evolve
identically (g 50: energy 19.269210353500032); the same settings made with
the widgets agree, kept text takes each change as a byte patch, and Apply's
state snapshot reports the fixed scale 5e-06 and area normalization. Measured
and not investigated: autochop on a soap film crashes the native engine at
the first `g`; the author warns. Visual authoring **53 of 80**, operational
**140 of 196**. Regressions: 44 routes, 0 FAIL (roundtrip KNOWN). `src/` and
protocol v1 are unchanged. See [validation summary](validation/21o-native/summary.txt).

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

Card [21m](sessions/21m.md) is closed (**D-092**). Extra attribute
declarations (`define <element> attribute NAME TYPE[n]...`) and element
initial values are typed fields of the Author model, declared with the
Declarations dock's Extra attributes form (element, name, numeric
datatype, sizes) and valued with the Author dock's entry grid (one cell per
entry, read back from the selection). The rules are measured on the CLI (56
probes): new names across every element type (1067; command keywords only
warn 2328 and cannot be read back), string/procedure 1068, at most 8
integer-literal sizes (2566, 1069), the reader's initializer forms (2511,
2133, 2134, 2587), uint and long_int values never read (2105), a value on
another element type's line misread, and every datafile function attribute
refused (2099). Gate `--verify-attributes` 20/20: the widget-built cube,
its canonical emission and the handwritten file print the same 18 values
(also after `r` and `g 5`) and Apply agrees; fe/mylarcube.fe's five
declarations made again with the form print identical CLI values; the 25
samples hold no data.attributes region. Visual authoring **49 of 80**,
operational **140 of 196**. Regressions: 42 routes, 0 FAIL (roundtrip
KNOWN). `src/` and protocol v1 are unchanged. See
[validation summary](validation/21m-native/summary.txt).

Card [21l](sessions/21l.md) is closed (**D-091**). Element flags are
typed fields of the Author model: bare, hit_partner, noncontent, no_display
and efixed (the edge spelling of fixed, its own lexer token) beside fixed
and no_refine, set and cleared from the Author dock's Element flag row
(one flag on the selection, a manual button for that flag's section of
doc/elements.htm); symmetric_content is a Model settings check box. The
rules are measured on the CLI (29 probes): a vertex takes fixed, bare and
hit_partner, an edge fixed, efixed, no_refine, bare and noncontent, a facet
fixed, no_refine, noncontent and no_display; any other flag is refused
with the reader's warning (2105, 2110, 2115; a body line takes none,
2119), and area_fixed is refused like the engine (2101). nodisplay stays a
21d alias that only kept text keeps. Gate `--verify-element-flags` 19/19:
the widget-built cube, its canonical emission and the handwritten file
print identical flags, dump, refined counts and energies, and Apply agrees;
fe/sphere.fe's SYMMETRIC_CONTENT and fe/mound.fe's facet flags set again
with the widgets print identical CLI values; the 25 samples hold no
data.element_qualifiers region. Visual authoring **48 of 80**, operational
**140 of 196**. Regressions: 41 routes, 0 FAIL (roundtrip KNOWN). `src/`
and protocol v1 are unchanged. See
[validation summary](validation/21l-native/summary.txt).

Card [21k](sessions/21k.md) is closed (**D-090**). Element values are
typed fields of the Author model: color, frontcolor, backcolor (an integer
or a color name), density/tension (a constant expression), tag and
original on edges and facets, original on vertices, and pressure, volconst,
density and original on bodies, set from the Author dock's value form
(color swatches, From builder). The rules are measured on the CLI: a color
is one token, a facet's color sets both sides and overrides earlier side
colors, values on an element type the reader ignores (2105/2110/2119) and
`opacity` are refused, pressure with a target volume is error 1203. The
orientation preview evaluates parameter-valued coordinates with the
declared values: the report shows every facet normal and the side of the
body it faces, Make body orients a closed shell outward, an inward body is
warning `inward_body`, Preview states the disposable engine's volume sign
and Apply is refused when a body loads with the opposite sign of its
target (V14's cube). Gate `--verify-element-values` 27/27: 30/30 CLI
probes; the V14 cube applied after Reverse body matches the handwritten
reference in two real engines (7/7 within 1e-12); fe/phelanc.fe's colors
(swatches) and fe/catbody.fe's volconst (builder) print identical CLI
values; the samples hold no source-only element value. Visual authoring
**47 of 80**, operational **140 of 196**. Regressions: 40 routes, 0 FAIL
(roundtrip KNOWN; internals passed on retry after its plain-CLI probe
stalled at `print memory_used`). `src/` and protocol v1 are unchanged. See
[validation summary](validation/21k-native/summary.txt).

Card [21j](sessions/21j.md) is closed (**D-089**). Constraint and boundary
energy (e1..eK) and content (c1..cK) integrands, content_rank and a
boundary's partner_hitting are typed fields of the Constraints and
boundaries dock, each component a V06 tree built in the Expression builder.
The rules are measured on the CLI: keyword case, colon and a component on
the keyword line read the same; the engine integrates only exactly N
components for a soap film (1 for a string), and the author document
refuses every other count with the engine's error or its silent behaviour
(1139 ignored, 1695 null expressions); `e1: p1` and `e1: y = 0` load
silently misread and are refused. A body rim on a constraint or boundary
with content is closed by it (fixed edges included, measured in
src/calcforc.c); Make body accepts rims on a constraint. Kept text takes
integrand blocks and content_rank as preserving patches. Gate
`--verify-integrands` 32/32: fe/mound.fe built with widgets matches the
handwritten file in two real engines at angles 90, 45 and 30 (11/11 within
1e-12); mound, qmound, tankex and column re-spelled through the dock print
identical CLI values; the samples hold no source-only region of the rows.
Visual authoring **43 of 80**, operational **140 of 196**. Regressions: 39
routes, 0 FAIL (roundtrip KNOWN). `src/` and protocol v1 are unchanged. See
[validation summary](validation/21j-native/summary.txt).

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

Card [21h](sessions/21h.md) is closed (**D-086**). Every `stringexpr` form
is a typed node: adjacent literals, sprintf (format, then values), the
keywords date_and_time, datafilename, warning_messages and transform_expr,
and string variables (typed by the program's assignments in parse order and
the engine's string symbols); the catalog is checked against the lexer, the
grammar and `src/evalmore.c`'s `%s` list. The builder makes them with Set as
text, sprintf (one empty value per conversion), joined texts and Add value;
the engine formats every text. Measured on the CLI and refused before any
engine: string operators and comparisons (2333), a parenthesized text
(2401), a text conditional (3824), `sprintf(...)` (3894), more conversions
than values (2044), `%s` of a number, warning_messages, transform_expr or an
sprintf with values (3111), `%d` of a text and `%i`/`%c` (wrong output, no
error), a text into a numeric variable (the CLI crashes) and `+=` of a text
(3988). Gate `--verify-strings` 17/17: a dock-built program prints the same
lines in the active engine, a separate engine and the CLI; the samples hold
101 typed string nodes and no source-only node of the row. Visual authoring
**39 of 80**, operational **140 of 196**. Regressions pass except the known
roundtrip CRLF failures (same 11 lines). `src/` and protocol v1 are
unchanged. See [validation summary](validation/21h-native/summary.txt).

Card [21g](sessions/21g.md) is closed (**D-085**). matrix_inverse,
matrix_determinant, the infix dot_product, sizeof, is_defined,
valid_element, valid_constraint, valid_boundary and this build's user
functions (usr1, usr2 from `src/userfunc.c`) are typed Special nodes whose
array operands are whole-array nodes; the catalog is checked against the
lexer and `src/command.yac`. Measured on the CLI: matrix_inverse returns 1
(0 if singular), dot_product binds like a primary, usr1/usr2 crash the CLI
(access violation) in a command, parameter value or aggregate, so they are
allowed only in constraint formulas and method integrands; usr0 is 1448 and
usr3+ is past the table. matrix_multiply is a built-in Program Call block
(additive JSON `verb` "builtin"); the dock refuses a result equal to an
input (3866/3867). Gate `--verify-special` 19/19: a dock-built program
prints the same lines in the active engine, a separate engine and the CLI;
builder refusals match engine codes; a usr datafile's generated file
matches the handwritten and explicit-formula files. The samples hold 20
typed special nodes and no source-only node of the two rows. Visual
authoring **38 of 80**, operational **140 of 196**. Regressions pass except
the known roundtrip CRLF failures (same 11 lines). `src/` and protocol v1
are unchanged. See [validation summary](validation/21g-native/summary.txt).

Card [21f](sessions/21f.md) is closed (**D-084**). The expression catalog
is the whole lexer `internal_variables` table (104 names, 7 aliases with
their spelling kept) and `colornames` table (22, integers from
`src/extern.h`; gray/grey are lightgray 7). Mutability was measured on the
CLI for every name: 58 read-only (SYNTAX ERROR 1414), 43 read-write,
gap_constant/spring_constant set-only (a read is ERROR 2385), corona_state
MPI-only (ERROR 1208). The builder picker shows mutability, color swatches
and a Manual link to each entry's doc anchor; a program assignment to an
internal variable is an Assignment block (additive JSON `internal`), and
the Program dock refuses a read-only or MPI-only target with the engine's
error. Gate `--verify-internals` 18/18: the catalog, the builder and the
dock agree with the CLI for all 104 names, and a dock-built program prints
the same line in the active engine, a separate engine and the CLI.
Catalog 104/104 and 22/22 typed. Visual authoring **36 of 80**,
operational **140 of 196**. Regressions pass except the known roundtrip
CRLF failures (same 11 lines). `src/` and protocol v1 are unchanged. See
[validation summary](validation/21f-native/summary.txt).

Card [21e](sessions/21e.md) is closed (**D-083**). `#define` macros are
source records of the kept text: every use is linked with the expansion the
lexer reads (measured on the CLI: exact lowercase `#define`, case-sensitive,
latest earlier definition wins, rescanned at the use, read-section uses only
with keep_macros; `#DEFINE`/`# define` are error 3681 and a self-expanding
macro never finishes, both refused). The Author dock lists each macro with
its uses and read-as text and edits a replacement's bytes only; a formula
using a macro names it. The read section is a program record, not
source-only; macros, a read section and includes block Format and
unpatchable regeneration. keep_macros, keep_originals and load_library are
Model settings and parameter_file a Declarations field; files resolve as the
engine opens them, and Preview/Apply refuse a load_library model (no
dynamic_libraries capability; CLI error 2204) or a missing parameter file
(error 1356). Gate `--verify-macros` 49/49: fe/mound.fe, fe/sphere.fe and
fe/tankex.fe load expanded in the CLI with the same counts and energy at
load and after `g 5`, and each replacement edit's file equals its expansion.
Corpus 25 of 25 import, 23 macros, no source-only region of the two rows;
9 of 25 samples now have no source-only region at all (21d: 0). Visual
authoring **33 of 80**, operational **140 of 196**. Regressions pass except
the known roundtrip CRLF failures (same 11 lines). `src/` and protocol v1
are unchanged. See [validation summary](validation/21e-native/summary.txt).

Card [21d](sessions/21d.md) is closed (**D-082**). One alias table
(`datafileKeywordAliases()`), checked by the gate against every
`datafile_keywords[]` token of `src/datafile.lex` spelled more than one way
(20 tokens, 44 spellings) plus gap_constant/spring_constant, drives every
keyword comparison of the importer and the preserving patcher; the text
keeps its spelling and the Author dock names each alias with its canonical
meaning. Colon spellings (`faces:`) and colon-optional `formula`/`function`
and integrand keywords follow the lexer (measured). EQUATION and sqgauss,
synonyms only in the manual, are refused like the engine (errors 1691,
1106). A soap film body may list fewer than four facets (fe/sphere.fe), with
the open_body warning. Gate `--verify-aliases` 54/54: fixtures per family,
fe/sphere.fe and fe/knotty.fe load in the plain CLI with the same counts and
energy as their canonical respelling, and Author edits keep every spelling.
Corpus **25 of 25** sample datafiles import. Visual authoring **31 of 80**,
operational **140 of 196**. Regressions pass except the known roundtrip CRLF
failures (same 11 lines). `src/` and protocol v1 are unchanged. See
[validation summary](validation/21d-native/summary.txt).

Card [21c](sessions/21c.md) is closed (**D-081**). The model importer now
follows the datafile lexer as measured against the plain CLI: a backslash
ending a line splices it, one inside a line is refused (error 3659), a line
without a leading integer continues the element above, an incomplete header
expression continues on the next line, commas are whitespace, case is
ignored; semicolons are not whitespace (measured, unlike the manual). An
open body is a warning, so 24 of 25 sample datafiles import as valid text
(V14: 18; fe/knotty.fe's singular `parameter` is card 21d). Every Author,
Declarations and Model settings edit of an opened datafile is a preserving
patch: changed field bytes, changed words of one line, removed lines with
their continuation lines and comments, inserted lines after their sibling
or in a new section. A subexpression edited through the builder's new To
builder / From builder changes only its own bytes. Gate `--verify-lexical`
55/55 on fe/cube.fe, fe/mound.fe, fe/cat.fe and fe/quad.fe: each patched
file loads in the plain CLI with the changed values and the same energy
strings. Visual authoring **28 of 80**, operational **140 of 196**. `src/`
and protocol v1 are unchanged. See
[validation summary](validation/21c-native/summary.txt).

Card [21b](sessions/21b.md) is closed (**D-080**). A for loop's initializer
and increment keep their AuthorIds through the header comment, so the V14
program reopens with 18 of 18 ids (16 before). An ambiguous re-import, or a
repeated `// @author` id, gives new ids and the Program or Author dock names
the changed blocks or nodes. After Apply, each author vertex, edge, facet
and body is bound to the engine elements whose `original` is its datafile
number (V14 blank cube: 8/12/6/1 bound, 24 engine triangles for the 6
squares, all edge ends and facet vertices agree). Selecting author facet 3
by keyboard selects and highlights its engine facet; `r` or a reload
invalidates the map and the dock says so. An inspector race that dropped
the newest selection during keyboard browsing is fixed. Gate
`--verify-binding` 25/25. Regressions pass except the known roundtrip CRLF
failures and the shell route's off-desktop work-area check; three routes
that hung on a pre-existing consent dialog now consent explicitly. Visual
authoring **23 of 80**, operational
**140 of 196**. `src/` and protocol v1 are unchanged. See
[validation summary](validation/21b-native/summary.txt).

Card [21a](sessions/21a.md) is closed (**D-079**). The Author dock now opens
a .fe or a saved author document (JSON) as the editable model. An opened
file's text is kept exactly in a model text pane; a coordinate, parameter,
formula or volume edit rewrites only its own token. Apply text, Discard,
Format, Reload from disk and Compare with disk work as in the Program dock;
Apply text and Format are Author history entries. A change on disk is
reported and a save over it asks first. The importer reads `// @author`
comments, so a generated .fe keeps its AuthorIds. Gate
`--verify-model-text` 63/63: for cube.fe, cat.fe and the V14 blank model the
saved file differs only in the edited tokens, AuthorIds persist, and Apply
prints the same energy strings as the plain CLI. Rows `sync.text_visual`
and `undo.document` are implemented: visual authoring **21 of 80**,
operational **140 of 196**. Remainder: structural edits of kept text that
has a source-only region (every sample's `read` section) are refused and
belong to card 21c. Regressions pass (roundtrip keeps V14's 11
CRLF-checkout failures); smoke, V01 1314/1314 and `git diff --check` pass.
`src/` and protocol v1 are unchanged. See
[validation summary](validation/21a-native/summary.txt).

Earlier in phase 21, the coordinator session (**D-078**) did two things:
- Generated the operational cards. The 56 outstanding rows of
  `gui/commands/coverage.csv` (25 partial, 31 not started) are split into 24
  cards, [21ad](sessions/21ad.md) to [21ba](sessions/21ba.md), one family
  each. The new column `continuation_card` maps every outstanding row to one
  card. `V14-coverage.py` and `V01-check-contracts.py` fail if a row has no
  card. The run order is in [session 21](sessions/21.md): V13a, 21a, 21b to
  21ac (21ab last), then 21ad to 21ba. Cards 21ag, 21ay, 21az and 21ba may
  propose scope exclusions; each needs a user decision.
- Closed card [V13a](sessions/V13a.md), the first batch. The histogram
  form's expression now has the generated element in scope, so
  `histogram(edges,length)` is sent and its bins are printed, and `area` over
  edges is still refused before sending. A CLI audit found seven more
  registry numbers that the engine evaluates on each element: body target,
  pressure and volconst, and the constraint and boundary numbers of set and
  unset. They take the same scope. A vertex parameter assignment has no
  element scope (engine error 1896) and is unchanged.

Coverage is unchanged by count: operational **140 of 196**, visual
authoring **19 of 80**. `--verify-analysis` passes 40/40. All 29 routes pass
on the new build, including acceptance 42/42. Roundtrip passes 69/69 with its
fixtures at LF bytes; this CRLF checkout keeps V14's 11 failures. Smoke
passes and `git diff --check` is clean. `src/` and protocol v1 are
unchanged. See [validation evidence](validation/21-native/checks.txt).

## Earlier phases

Phase **V14 - Authoring acceptance and gaps** is **complete** (2026-09-23).
The exact next task is **phase 21** ([session V14](sessions/V14.md),
next-session prompt there): the coordinator [session 21](sessions/21.md)
generates the operational cards from 21ad on, then one card per session,
V13a first. **Full release remains incomplete.**

V14 accepts the authoring sequence by measurement, not by new features
(**D-077**):
- Coverage is published as two separate reports:
  [visual authoring](coverage-authoring.md) **19 of 80** rows visual (38
  partial, 3 source-only, 20 not started; 1 classified non-action outside
  the denominator), and [operational UI](coverage-operational.md) **140 of
  196** rows implemented (25 partial, 31 not started; 2 reviewed exclusions
  and 2 language rows counted in authoring are outside it).
- Every outstanding authoring row names a numbered card, 21a to 21ac (new
  column `continuation_card` in `gui/authoring/coverage.csv`). The open
  scope of V06a, V06b, V07a, V08a-V08c, V08-02a, V10a, V11a, V12a and V12b
  moved into them. Card 21ab holds the authoring performance miss.
- Blank-document journeys run through the real docks. A cube from New empty
  (parameter, constraint, typed coordinates, edges, facets, body) matches a
  handwritten file within 9.99e-16 after Reverse body. A program from New
  program (procedure, function, for, if/else, while) runs and the plain CLI
  replays the session exactly (21 lines).
- Gaps measured and carded: the Author dock cannot open a .fe (21a);
  parameter-valued coordinates give no normals and an inward body without
  warning (21k); for-loop init/step blocks lose AuthorIds on reload (21b);
  10 valid sample programs are refused at indexed subelement generators
  (21v); a one-block patch of the largest sample program takes 373-394 ms
  against a 100 ms target (21ab).
- Corpus audit: 25 datafiles, 73 programs, 4 lexer catalogs imported by the
  real importers. A source-only label named no inventory row; the importer
  now labels header lines by their first word, and the missing family has
  row `data.evolution_settings` (21o).

The native gate `--verify-acceptance` passes **42/42** on five consecutive
runs. Regressions on the V14 build pass (26 routes, workflow, shell); the
analysis route keeps its 2 known V13a failures. Harness 41/41, ctest 2/2,
smoke, V01 inventory **986/986**, `git diff --check` clean. The roundtrip
route passes only when its byte-exact fixtures have their committed LF
bytes: this checkout's `core.autocrlf=true` makes them CRLF and 11 checks
fail (see [session V14](sessions/V14.md) findings; a `.gitattributes`
choice is left to the user). `src/` and protocol v1 are unchanged. See
[validation evidence](validation/V14-native/checks.txt).

Phase **V13 - Author/run integration** is **complete** (2026-09-23).
Its recorded next task, V14, is complete above. New card [V13a](sessions/V13a.md) holds a
pre-existing regression the V13 sweep found: the phase-16 histogram form
(2 `--verify-analysis` checks fail, the same at HEAD before V13). Cards
V12a, V12b, V11a and V10a still hold outstanding coverage. None is a V14
prerequisite.

V13 joins the Author model, the program and the simulation with explicit
transitions (**D-076**):
- Save model .fe gives the Author model a saved file; Apply loads it. The
  shell records where the simulation's model came from: a datafile, an
  Author Apply, or a snapshot (an evolved surface, never a generator).
- Run stays one whole-program `read`. It is refused unless the simulation
  holds the model the program was checked against.
- Stop program ends the whole program. Engine change (bridge builds only):
  a Stop inside a `read` command file takes the legacy interrupt route
  (error 2073), so the rest of the file does not run. Measured: before V13
  the rest of the file ran. Typed commands keep the D-024/D-046 behavior.
- Checkpoint before Run and Restore pre-run checkpoint. After a restore the
  CLI save and read-section import are refused.
- Engine errors from Run, Check and typed calls into program code select
  their block and its text line.
- History imports into blocks as one Program history entry, skipping
  errors, loads, Runs, checkpoints and prompt answers by name.
- Unsaved Author and Program documents are never replaced without consent.
- Save .fe + .cmd for CLI writes the model, the program and a session
  script that `evolver -f <base>-session.cmd <base>.fe` replays.

The real native gate passes **51/51** on five consecutive runs. A model and
a procedure-based program built with dock widgets run with typed commands
mixed in. The saved session replays in the plain CLI: 36 lines identical
with native `-p1` (the GUI engine's threading). Native unthreaded and WSL
give the same lines with energies within 3.09e-11 relative.

Regressions on the V13 build and engine pass: bridge 48, state 36,
geometry 28, viewport 46, actions 70, selection 84, evolution 97, mesh 101,
model 100, display 74, source 27, files 84, checkpoints 113, authoring 99,
expressions 68, constraints 74, quantities 62, models 68, periodic 65,
simplex 51, programs 41, control 56, procedures 63, roundtrip 68, workflow
62, shell 24. Analysis fails 2 checks (card V13a, pre-existing). Also
passing: real-engine protocol harness 41/41 native and WSL, ctest 2/2
native and WSL, smoke native and WSL, V01 inventory **727/727**. Protocol
v1 is unchanged. See [validation evidence](validation/V13-native/checks.txt).

Phase **V12 - Program text round trip** is **complete** (2026-09-23).
Its recorded next task, V13, is complete above.

V12 makes the program's text editable next to the blocks (**D-075**):
- **Open .cmd text**, **Import read section** and **Apply text** read
  command text into blocks. The exact bytes are kept: comments, blank
  lines, spacing, several commands on one line, CRLF newlines.
- A block edit rewrites only the bytes of the block it changes. A rename
  changes only the identifiers. Inserted, moved and deleted blocks carry
  their comments. Each patch is re-read and must equal the edited program.
- Invalid typed text is refused by Apply and stays exactly as typed. It
  saves byte for byte. Its problem is listed with the engine's error. The
  blocks show the last valid program read-only.
- A second procedure or function definition is a redefinition of the same
  entity. `name := { ... }` and `x :::= { ... }` are command blocks, run as
  `name` or `name N`. The rules come from 46 measured probes.
- Valid syntax without a block kind is kept as written. It is labelled
  with its coverage row and card, runs unchanged, and is not counted as
  visual coverage.

The real native gate passes **68/68** on five consecutive runs:
- The V09, V10, V11 and V12 handwritten scripts import with no opaque
  blocks and no errors. Each original and the canonical text of its blocks
  print the same output in separate real engines: 23, 25, 16 and 18 lines.
- Seven block edits on the commented V12 script each change only their
  own bytes. Undo restores the original bytes and AuthorIds. The edited
  text Run in the active engine equals its canonical form (19 lines).
- Six invalid texts are refused and kept. Fresh engines give 2333, 2334,
  2335 and 3988. An unclosed string is not sent, because the engine waits
  for more input (measured).
- The generated V11 file restores all 29 line-owning AuthorIds.
- fe/cube.fe's read section imports as command blocks gogo and gogo2 with
  23 operation blocks and no opaque text. Check accepts it.
- A runtime error in applied handwritten text maps to block 2.2.

CLI: in every pair, original = canonical byte for byte, native and WSL,
unthreaded, `-p1` and `-p2` (36 pairs). Native = WSL unthreaded. Threaded
native and WSL runs of V09/V10 differ in numbers only (at most 1.8e-4
relative on report lines). This is engine threading, not V12; `src/` is
unchanged.

Regressions pass:

| Route | Checks |
| --- | --- |
| procedures | **63/63** |
| control | **56/56** |
| programs | **41/41** |
| actions | **70/70** |
| authoring | **99/99** |
| expressions | **68/68** |
| constraints | **74/74** |
| quantities | **62/62** |
| models | **68/68** |
| periodic | **65/65** |
| simplex | **51/51** |
| viewport | **46/46** |
| selection | **84/84** |
| shell | **24/24** |

Also passing: smoke, ctest 2/2 and the V01 inventory **711/711** (V12b
added). `src/` and protocol v1 are unchanged. See
[validation evidence](validation/V12-native/checks.txt).

Phase **V11 - Procedures, functions and data** is **complete** (2026-09-23).
Its recorded next task, V12, is complete above. Card
[V11a](sessions/V11a.md) bounds the rest of the data and binding grammar.

V11 makes every name in a program an entity bound by AuthorId, with a role:
global, local, parameter, procedure or function (**D-074**). New blocks:
- procedure and function definitions with real/integer parameters (a
  function also has a return type), return, and procedure calls;
- local variables, array definitions (global or local), and assignment to an
  array element or a whole array.

Expressions gain user function calls and array elements as nodes. A
**Callables and arrays** browser lists the program's signatures and arrays,
the engine's published procedures, functions and arrays, and the math
functions. It prepares a call block or places a function call or array
element in the Expression builder with one gesture.

The validator resolves every name as the engine's parser does. The rules come
from 48 measured probes. A block's explicit binding must agree with the
engine's resolution. Renames are scope-aware: a local that shadows a global
keeps its name when the global is renamed.

The real native gate passes **63/63** on five consecutive runs. On
`fe/cube.fe`, the widgets built:
- `procedure fill_vals ( real base, integer nvals )` with a local loop over
  a global array;
- `function real sum_vals ( integer upto )` with a local that shadows a
  global, a local array and a return value;
- calls of both, from the browser and from builder gestures.

Its Run and a handwritten script in a separate engine print the same
**16/16** lines. The read-section Check prints them too. The CLI reproduces
them: generated = handwritten = read section, native and WSL, unthreaded,
`-p1` and `-p2`. Native and WSL are identical, and the GUI engine equals
native `-p1`.

Nine invalid bindings made with dock gestures are explained before any
engine, and a fresh engine confirms each one. A runtime error inside a
procedure body maps to the inner block.

An engine defect was found and not fixed: a local array with a non-constant
size fails (3209 or 2046). The GUI refuses it, and card V11a owns it.

Regressions pass:

| Route | Checks |
| --- | --- |
| control | **56/56** |
| programs | **41/41** |
| actions | **70/70** |
| authoring | **99/99** |
| expressions | **68/68** |
| constraints | **74/74** |
| quantities | **62/62** |
| models | **68/68** |
| periodic | **65/65** |
| simplex | **51/51** |
| viewport | **46/46** |
| selection | **84/84** |
| shell | **24/24** |

Also passing: smoke, ctest 2/2 and the V01 inventory **707/707**. `src/` and
protocol v1 are unchanged. See
[validation evidence](validation/V11-native/checks.txt).

Phase **V10 - Control flow and selectors** is **complete** (2026-09-23). Its
recorded next task, V11, is complete above. Card
[V10a](sessions/V10a.md) bounds the rest of the selector and mutation
grammar.

V10 makes the Program dock's document a tree (**D-073**). New blocks:
- control flow: compound and repeated blocks, if/else, while, do-while,
  for, foreach, break N and continue N;
- element blocks: set/unset, one element's attribute assignment, and 11
  element operations.

These blocks run over element generators: all elements of a type,
`type[index]`, or `name.type` of an enclosing foreach, which is bound by
AuthorId. Rows show labels such as 3.2 and 3.else.1. Blocks are placed
after, inside or in an else branch, and move into or out of blocks.

Emission is one line per block. The validator applies the parser's own
rules (measured) and cites the engine's error:
- `} else {` stays on one line (2335);
- break and continue outside a loop (1388) or leaving too many (1389); a
  repeated block is not a loop;
- element names out of scope (2381, 2404), equal to a variable (1893) or
  reused (3988);
- measured element-type rules for 11 operations and 14 attributes.

A runtime error inside a nested block maps to the inner block, from the
"(source file F, line N)" in the engine's message.

The real native gate passes **56/56** on five consecutive runs. A 16-block
nested program built through the widgets on `fe/cube.fe` runs in the active
engine. A handwritten script, with other spellings and layout, runs in a
separate engine. They print the same **25/25** lines in the same order, which
covers loop counts, continue, break 2, 5 vertex edits, 4 refined edges,
fix/unfix and 8 red facets. The read-section Check prints them too. The CLI
reproduces them: generated = handwritten = read section on native and WSL,
unthreaded, `-p1` and `-p2`. The GUI engine equals native `-p1`.

Nine invalid nestings and bindings made with dock gestures are explained
before any engine. The engine gives the cited error for each.

Fixes during V10:
- nested edits no longer corrupt Undo history (copy-on-write detach);
- hiding a form field no longer moves the block selection;
- the V09 gate held a dangling reference;
- stale pre-V08-04 `bin/` binaries were rebuilt from current `src/`
  (`build-v10-native`).

Regressions pass:

| Route | Checks |
| --- | --- |
| programs | **41/41** |
| actions | **70/70** |
| authoring | **99/99** |
| expressions | **67/67** |
| constraints | **74/74** |
| quantities | **62/62** |
| models | **68/68** |
| periodic | **65/65** |
| simplex | **51/51** |
| viewport | **46/46** |
| selection | **84/84** |
| shell | **24/24** |

Also passing: the harness, ctest 2/2 (fresh tree), smoke and the V01
inventory **707/707**. `src/` and protocol v1 are unchanged. See
[validation evidence](validation/V10-native/checks.txt).

Phase **V09 - Program IR and emitter** is **complete** (2026-09-23).
Its recorded next task, V10, is complete above.

V09 adds a **Program** dock to the Author workspace (**D-072**). A program
is an ordered list of blocks:
- operation blocks, filled in with the registry's own forms in block mode;
- assignments to variables bound by AuthorId (`:=`, `+=`, `-=`, `*=`, `/=`);
- `print` and `printf` report blocks.

Expressions come from the V06 builder or checked text. The emitter writes
deterministic `.cmd` files and datafile read sections, with a source map
from every line and field to its block. The document persists as JSON and
has its own Program Undo history. Check runs the whole program as a read
section in a disposable engine; Run sends the whole `.cmd` to the
simulation with `read`. The GUI evaluates nothing.

The real native gate passes **41/41**. A ten-block evolve/refine/report
program on `fe/cube.fe` was built through the widgets. Its Run in the active
engine and an independently handwritten command file in a separate engine
print the same **23/23** output lines in the same order. The read-section
Check prints the same lines. The original CLI reproduces it: generated =
handwritten = read section, native and WSL, unthreaded, `-p1` and `-p2`;
the GUI engine equals native `-p1`. Engine errors map to the block that
caused them in a Run and in a Check. Variable names the lexer reads as
something else are refused before any engine.

Regressions pass: actions **70/70**, authoring **99/99**, expressions
**67/67**, constraints **74/74**, V08-01..04 **62/62, 68/68, 65/65, 51/51**,
viewport **46/46**, selection **84/84**, shell **24/24**, the real-engine
harness, protocol 2/2, smoke and the V01 inventory **701/701**. `src/` and
protocol v1 are unchanged. Finding: results depend on the thread setting
(`-p2` native vs WSL 7.7e-6 relative); every comparison uses one platform
and one setting. See [validation evidence](validation/V09-native/checks.txt).

Phase **V08 - Quantities and advanced models** is **complete** (2026-09-22).
It was split into four family cards (**D-068**), all complete:
- [V08-01](sessions/V08-01.md) named quantities and method instances;
- [V08-02](sessions/V08-02.md) representation and model order;
- [V08-03](sessions/V08-03.md) periodic and symmetry models;
- [V08-04](sessions/V08-04.md) higher-dimensional coordinates and simplex
  incidence.

The V08 phase gate reran the four representative routes on one build: V08-01
**62/62**, V08-02 **68/68**, V08-03 **65/65** and V08-04 **51/51**. The
remaining declaration families stay on explicit cards: the V01 completion
cards V08a, V08b and V08c, and [V08-02a](sessions/V08-02a.md) (Lagrange point
lists, **D-069**). Like V06a, V06b and V07a, they are not V09 prerequisites.
Its recorded next task, V09, is complete above.

V08-04 makes simplex models and R^N coordinates first-class authoring cases
(**D-071**):
- `simplex_representation` with `surface_dimension` is a model setting.
- A simplex facet is an ordered vertex list with no edges. The Model settings
  dock shows its orientation as the sign of the permutation of its labels,
  and its oriented content when the coordinates are plain numbers.
- Reverse facet swaps the first two vertices. A simplex body is assembled so
  that every ridge cancels.
- Above R^3 the vertex table has one exact x1..xN column per axis. The author
  viewport shows a chosen projection (display state only), and workplane
  clicks place on the projected axes.
- A wrong vertex count, a repeated vertex, a wrong coordinate count, a bad
  surface dimension and a quadratic or periodic simplex are refused before any
  engine. The engine accepts the first three silently.

The real native gate passes **51/51**. The widgets built a bipyramid in R^4:
6 vertices, one x4 edited exactly in the table, 8 tetrahedral facets (one
turned with Reverse facet) and a body of volume 5/3. Preview accepted it and
Apply loaded it, and a separate real engine loaded a handwritten file. Both
published simplex, dimensions 4/3 and identical counts. All **12/12** values
are identical `%.17g` strings through `g 5; r; g 5` (energy
`12.757019150440028 -> 10.012776732209588`). `fe/simplex3.fe` imports, and its
re-emission prints **12/12** identical values to the original. Native CLI
equals the GUI engine, and WSL equals native with no difference.

One engine defect was fixed. `src/tmain.c` `thread_stage_setup()` walked each
facet's facetedges, which a simplex facet does not have, so every threaded
simplex `g` crashed. The GUI starts engines with `-p1`, so this blocked
evolving any simplex model. Soap-film, torus and quadratic results are
identical before and after in all thread settings
([thread-fix](validation/V08-04-native/thread-fix.txt)). Protocol v1 is
unchanged.

Regressions: authoring **99/99**, expressions **67/67**, constraints **74/74**,
actions **70/70**, viewport **46/46**, selection **84/84**, shell **24/24**, the
41-group harness, protocol 2/2, smoke (`6 -> 4.90465376266204`) and the V01
inventory **698/698**. See [card V08-04](sessions/V08-04.md) and
[validation evidence](validation/V08-04-native/checks.txt).

V08-03 adds a **Periodic and symmetry** section to the Model settings dock
(**D-070**). It holds `torus`/`torus_filled`, the period and display-period
matrices as N x N tables of exact expressions, and a symmetry group chosen only
from `src/registry.c` `sym_register[]` (reconciled at run time) with the
group's parameters as ordinary parameters. It also holds each edge's wrap (one
- * + per axis) or group wrap code. The edge table states the crossing each wrap
encodes. The author viewport draws a crossing to a labelled copy of the head
and draws the cell dashed. The importer reads the same declarations and keeps
`#define` lines as labelled source. In a torus or group model, a body may lie on
both sides of a facet (`fe/twointor.fe`).

The real native gate passes **65/65**. The widgets built a square tube in a
1 x 1 x 1.2 torus: 24 edges, 20 of which cross the x, y or z cell faces, 16
triangles and a body of volume 0.192. Preview accepted it and Apply loaded it,
and a separate real engine loaded a datafile written independently. All
**22/22** printed values (energy, counts, the nine `torus_periods` entries,
volume) are identical `%.17g` strings through `g 5; r; g 10`: energy
`1.9199999999999997 -> 1.7475450645589505`, volume 0.192 within 1e-8.
`fe/twointor.fe` imports with every period, wrap and body. Its canonical
re-emission and the original print **22/22** identical values in two real
engines. The engine rejections (torus wrap on a non-periodic model, non-N x N
periods 3903, unregistered group 1073, torus plus group, non-cancelling facet
wraps, duplicate crossings, 1618, 4008) are refused before any engine.

Cross-checks and regressions:
- Native CLI equals the GUI engine.
- WSL agrees with native within 2.3e-15 relative.
- V08-02 **68/68**, V08-01 **62/62**, authoring **99/99**, expressions
  **67/67**, constraints **74/74**, actions **70/70**, viewport **46/46**,
  selection **84/84** and shell **24/24** pass.
- The 41-group harness, protocol 2/2 and smoke (`6 -> 4.90465376266204`) pass.
- The V01 inventory passes **695/695**.

`src/` and protocol v1 were unchanged by V08-03. See
[card V08-03](sessions/V08-03.md) and
[validation evidence](validation/V08-03-native/checks.txt). V08-03 named card
V08-04 as its next task; that card and the V08 phase gate are now complete.

An earlier session was started as phase V09. Its prerequisite, V08, was incomplete,
and GUI_PLAN section 10 runs V01-V14 in order, so the user chose card V08-02
instead; V09 was not started ([session V09](sessions/V09.md)).

V08-02 adds a dockable **Model settings** panel to the Author workspace:
representation (`string`/`soapfilm`; `simplex_representation` is refused until
V08-04), element order (`linear`, `quadratic`, `lagrange` with
`lagrange_order`) and the three integration orders are author settings, one
Author entry each, with their own source spans. A quadratic edge lists its
midpoint as the engine requires (error 1131 without it, measured): an author
vertex for a curved or imported midpoint, or a generated vertex on the chord,
written as exact text with the edge's fixed flag and constraints. String faces
and bodies follow the engine's string rules (`fe/slidestr.fe`). Invalid
combinations are refused before any engine. A **Reverse selected edge** tool
lets the widgets author either edge direction.

The real native gate passes **68/68**. The widgets built the fe/cube.fe film
in the quadratic model with `integral_order_2d 6` (12 generated midpoints) and
a closed string in R^2 with a face, a body, `integral_order_1d 3` and the
V08-01 fixed quantity `enclosed` (global `edge_area`). Preview accepted and
Apply loaded each; separate real engines loaded handwritten equivalents. Both
published identical representation, model type, Lagrange order, dimension,
counts and quantities, and all **13/13 + 13/13** printed values are identical
`%.17g` strings through `g 5`, `r; g 10` (cube `5.9999999999999769 ->
4.8371633567188965`, volume within 6.1e-10 of 1; string length `4 ->
3.6407188844978187`, area 1). Native CLI = GUI engine for both; WSL generated =
handwritten, worst 1.1e-15 relative to native. `fe/quad.fe`, `fe/slidestr.fe`
and a Lagrange header import with their settings. Regressions: V08-01
**62/62**, authoring **99/99**, expressions **67/67**, constraints **74/74**,
actions **70/70**, viewport **46/46**, selection **84/84**, shell **24/24**,
the 41-group harness, protocol 2/2, smoke (`6 -> 4.90465376266204`) and the V01
inventory **692/692**. `src/` and protocol v1 are unchanged. See
[card V08-02](sessions/V08-02.md) and
[validation evidence](validation/V08-02-native/checks.txt). V08-02 named card
V08-03 as its next task; that card is now complete.

V08-01 adds a dockable **Quantities and methods** panel to the Author
workspace. Its method browser is generated from `src/quantity.c`
`basic_gen_methods[]` and reconciled with it at run time (**123/123** rows).
Named method instances and quantities (energy, fixed, conserved, info_only;
target, modulus, tolerance, volconst; inline or named methods, `global_method`)
are author IR. The integrand editor offers exactly the scalar, vector,
k-vector or 2-form fields the chosen method reads in the model's dimension,
filled from the Expression builder or checked text; the engine's datafile errors
are refused before any engine. The selection can name a quantity or instance.
Emission and import map every setting and integrand component to exact bytes.

The real native gate passes **62/62**. From the Cube wireframe template the
widgets built a film whose volume is held by `vol fixed = TARGETVOL` through
the named instance `cvol`, with an energy quantity `pot` (modulus `GRAV`), a
2-form `flux`, and edge and vertex integrals named on the top edges and
vertices. Preview accepted it and Apply loaded it; a separate real engine loaded
a handwritten datafile. Both published identical `quantities` and counts, and
all **44/44** energies, counts and quantity values are identical `%.17g`
strings through `g 5`, `r; g 10`, `r; g 10` (energy `6.2499999999999991 ->
4.9889975661045138`; fixed volume within `1.07e-10` of 1, threshold 1e-8).
Native CLI = GUI engine 44/44; WSL generated = handwritten 44/44, worst
4.3e-14 relative to native. Regressions: authoring **99/99**, expressions
**67/67**, constraints **74/74**, actions **70/70**, viewport **46/46**,
selection **84/84**, shell **24/24**, the 41-group harness, protocol 2/2, smoke
(`6 -> 4.90465376266204`) and the V01 inventory **687/687**. `src/` and
protocol v1 are unchanged; the missing engine binaries were rebuilt from the
unchanged source. See [session V08](sessions/V08.md) and
[validation evidence](validation/V08-native/checks.txt). Its recorded next
task, V08-02, is complete above.

Phase **V07 - Constraints and boundaries authoring** is **complete**. A
dockable **Constraints and boundaries** panel in the Author workspace declares
parameters, level-set constraints and parametric boundaries. Their formulas are
exact text from the V06 Expression builder or checked typed text. Every table
states the space a declaration lives in (a level set in R^N, codimension 1; a
k-parameter curve or surface mapped into R^N). The panel assigns the Author
selection to a constraint or boundary; a boundary vertex is stored by its
parameter values, as the datafile states it. Each declaration and assignment is
one Author history entry. Syntax, arity, dimension and boundary-parameter
mistakes, reserved names and constraint-plus-boundary elements are refused
before any engine starts; an undeclared name is a warning that the engine
decides (**D-067**). Generated source keeps one span per line and adds
zero-based field spans; the importer reads multi-line declarations with the same
roles.

The real native gate passes **74/74**. From a new empty document the widgets
built a catenoid-like film: `RMAX = 1`, `ZMAX = RMAX / 2`, constraints
`z = ZMAX` and `x^2 + y^2 = RMAX^2` on the upper ring and a one-parameter
boundary circle at `-ZMAX` for the lower ring. Preview accepted it and Apply
loaded it. A separate real engine loaded an independently handwritten datafile.
Both engines published identical declarations and counts, and all **44/44**
printed energies, counts and residuals are identical `%.17g` strings through
`g 5`, `r; g 10`, `r; g 20` (energy `6 -> 5.9831309474453516`; worst
constraint residual `5.1e-15` against a 1e-12 threshold). The native CLI
reproduces the GUI-engine values exactly; WSL keeps generated = handwritten and
differs from native by 2.1e-15 relative after the second refinement. The V02-V05
authoring gate **99/99**, V06 expressions **67/67**, actions **70/70**,
viewport **46/46**, selection **84/84**, shell **24/24**, the 41-group harness,
protocol 2/2, smoke (`6 -> 4.90465376266204`) and the V01 inventory
**672/672** pass. `src/` and protocol v1 are unchanged. See
[session V07](sessions/V07.md) and
[validation evidence](validation/V07-native/checks.txt). New card
[V07a](sessions/V07a.md) (constraint and boundary integrands) and V06a/V06b
remain open and are not V08 prerequisites. Its recorded next task, V08, is in
progress above.

Phase **V06 - Visual expressions** is **complete**. The Author workspace has a
dockable **Expression builder**. It builds a typed expression tree from a
symbol/function picker, exact literals, operator/conditional/aggregate gestures,
`element[index].attribute` insertion and imported text. The tree is shown as a
formula, a node tree with kinds and types, and canonical Evolver source. Numbers
keep their exact lexeme. Emission adds only the parentheses the
`src/command.yac` precedence table requires. Arity, type and attribute-scope
checks are guidance and nothing is evaluated in the GUI. A result is committed to
a parameter value or body target volume as one author-history entry, or placed
unexecuted in the console input (**D-066**). Families outside V06 import as
labelled Opaque nodes owned by their coverage rows.

The real native gate passes **67/67**. Its 63 expression cases include 6 built
through the widgets: parameterized arithmetic, indexed attributes, an aggregate
with a where predicate, boolean logic, and the parameter and target volume
committed to the model. The other cases cover a text import, aggregates with
bindings, a conditional, 16 grouping cases, 6 literal forms, all 29 math
functions and internal variables. A separate real engine prints all **63/63**
identically to handwritten text (`%.17g`, exact string equality) and matches all
26 recorded values. The native CLI reproduces every value. WSL reproduces 62/63:
`1.5D+2` evaluates to 150 on Windows and 1.5 under glibc, because the lexer
passes that lexeme to `atof`. The GUI keeps the lexeme and warns about it. The
V02-V05 authoring gate **98/98**, actions **70/70** after a harness wait fix for
a pre-existing timing flake, viewport **46/46**, selection **84/84**, shell
**24/24**, the 41-group harness, protocol 2/2, smoke (`6 -> 4.90465376266204`)
and the V01 inventory **668/668** all pass. `src/` and protocol v1 are unchanged.
See [session V06](sessions/V06.md) and
[validation evidence](validation/V06-native/checks.txt). Continuation cards
[V06a](sessions/V06a.md) (catalog closure) and new [V06b](sessions/V06b.md)
(string expressions and expression source maps) remain open and are not V07
prerequisites. Its recorded next task, V07, is complete above.

Phase **V05 - Facet and body tools** is **complete**. The Author workspace now
constructs one oriented facet loop from an unordered closed edge selection,
reverses facets explicitly, propagates consistent orientation while assembling a
closed body, and assigns exact target-volume text. Facet normals, oriented loop
and shell tables, and invalid red overlays expose author topology before any
simulation sees it. Broken loops and one reversed body incidence remain visible
as author errors and block Preview/Apply (**D-065**).

Preview performs local structural checks and then uses a disposable isolated
engine. Apply repeats that validation and only then reloads the active simulation
through its ordinary model route. The real native gate passes **98/98**: a cube
built from the V04 8/12 wireframe becomes a valid 8/12/6/1 author document,
loads as engine V/E/F/B **14/36/24/1**, evolves from energy **6** to
**5.1124931277273982**, and retains volume **1** (threshold **1e-10**). Runtime
refinement reaches **50/144/96/1** without changing the author source, IDs, or
history. The native and WSL CLIs reproduce the counts; WSL's evolved volume is
`0.99999999999999978`. Fresh native/WSL builds, both 41-group real-engine
harnesses, both protocol suites 2/2, both legacy smoke checks
(`6 -> 4.90465376266204`), viewport **46/46**, shared selection **84/84**,
shell **24/24**, and the V01 inventory **661/661** pass. The graphics regressions
used the real Intel OpenGL 4.6 driver. See
[session V05](sessions/V05.md) and
[validation evidence](validation/V05-native/checks.txt). Its recorded next task,
V06, is complete above.

Phase **V04 - Vertex and edge tools** is **complete**. A dockable **Author**
workspace now starts empty linear string or soap-film documents and offers
verified string-segment and cube-wireframe templates. Its X/Y workplane places
vertices with optional grid snapping; an exact editable coordinate table covers
all dimensions, including expression text and dimensions unavailable to a 3D
mouse. Two selected stable AuthorIds connect an edge, and selections/deletions
are author-document operations rather than engine element commands (**D-064**).

Every placement, committed coordinate cell, connection, and deletion is one
entry in a bounded document history that restores the exact model, emitted
source, AuthorIds, topology, and selection. The UI says **Author Undo/Redo** and
the editing object has no engine route. Switching back to Explore/Evolve retains
the author document without reloading the active simulation.

The real native gate passes **76/76**, including all V02/V03 checks. Disposable
engines accept a visually constructed string at V/E **2/1**, energy **1**, and a
cube wireframe at V/E/F/B **8/12/0/0**, energy **0**. Native and WSL CLI loads
print the same counts/energies exactly; active simulation PID/session/generation/
revision remain unchanged across author edits and undo. Native GPU viewport
**46/46**, shared selection **84/84**, shell **24/24**, protocol 2/2 on Windows
and WSL, native/WSL smoke (`6 -> 4.90465376266204`), and the V01 inventory
**661/661** pass. See [session V04](sessions/V04.md) and
[validation evidence](validation/V04-native/checks.txt). The exact next task is
**phase V05 - Facet and body tools**.

Phase **V03 - Source import foundation** is **complete**. The GUI-owned
`SourceDocument` retains exact bytes, decoded/newline observations and trivia
tokens, imports the V02 linear-soapfilm subset with generation-scoped source
links, represents includes without opening or executing them, and labels the
unconverted read program and unsupported suffixes as opaque coverage gaps
(**D-063**). A failed text import keeps its bytes and diagnostics while the whole
last-valid model remains unchanged; a visual coordinate patch commits source and
IR together only after complete reimport.

The native combined prerequisite/acceptance gate passes **59/59** against real
isolated engines. Its V03 portion proves a one-token edit preserves every comment
and untouched byte, saves and loads the result in the real engine, retains and
saves deliberately invalid text without partially replacing the eight-vertex
projection, refuses visual editing through stale invalid spans, and maps root and
include diagnostics. The numerical engine and protocol v1 are unchanged. See
[session V03](sessions/V03.md) and
[validation evidence](validation/V03-native/checks.txt). Its recorded next task,
V04, is complete above.

Phase **V02 - Model document and serialization** is **complete**. A GUI-owned
linear-soap-film `ModelDocument` now persists stable UUID AuthorIds in versioned
JSON, stores orientation independently on facet/body references, validates typed
incidence and basic declarations, and emits deterministic readable `.fe` source
with generated source spans. Candidate validation uses a private temporary file
and a fresh isolated engine, then shuts it down; it does not submit to or mutate
the active simulation (**D-062**).

The native **33/33** gate loads independently constructed generated and
hand-authored cubes in separate real engines. Both publish V/E/F/B
**14/36/24/1**, energy **6** (absolute comparison tolerance **1e-15**) and the
same body-volume state. Duplicate/missing references, open facet orientation and
reversed body incidence produce owner/field diagnostics; JSON round-trip retains
IDs and orientation; an emitted parameter, named constraint and assignment also
load in the engine. The active engine PID, session, generation and revision remain
unchanged. Native GUI and engine builds pass, as do native/WSL original-CLI loads
of the generated cube and native/cached-WSL smoke
(`6 -> 4.90465376266204`). A clean WSL GCC 15.2 build remains unavailable on
pre-existing legacy declaration errors in
`evalmore.c` and `knot1.c`; no partial modernization was retained. See
[session V02](sessions/V02.md) and [validation evidence](validation/V02-native/checks.txt).
Its recorded next task, V03, is complete above.

Phase **V01 - Authoring contracts** is **complete**. The GUI-owned authoring
state is now specified without creating a second interpreter (**D-061**): model
and program IR, stable author IDs distinct from generation-scoped engine IDs,
oriented references, exact source storage, source maps, preserving versus
canonical emission, text/visual transitions and author-document undo boundaries
are frozen in [the authoring contract](../../gui/authoring/README.md). Apply and
Run remain explicit ordinary source execution by the isolated Evolver engine;
protocol v1 is unchanged, and operation blocks foreign-key the accepted action
registry rather than copying it.

The visual-authoring inventory now has **77** rows, each with a nonempty visual
representation and a concrete fixture mapping. A separate **25-family** grammar
map accounts for lexer/trivia/literals, every datafile declaration/geometry
family, expressions, scope/control flow, selectors/aggregates, mutations,
definitions, I/O, dynamic/parallel constructs and source synchronization. The
audit read `src/datafile.lex`, `src/command.yac`, `src/lexinit.c`,
`src/lexinit2.c`, the manuals and both coverage inventories; it observed 179
datafile keywords, 270 command keywords, 115 toggles, 104 internal variables,
29 math-function spellings and 22 color spellings. Large families have bounded
cards V06a, V08a-V08c, V10a, V11a and V12a; an opaque region explicitly remains
incomplete coverage.

The V01 static acceptance gate passes **654/654 checks**. It checks the coverage
and fixture bijection, real paths, required contract rows, grammar-family foreign
keys, action-inventory uniqueness/size, lexer tables, grammar nonterminals and
continuation-card gates/prompts. No executable source, protocol schema or GUI code
changed, so the applicable gate is path/link/contract and whitespace validation;
phase 20's already-passing native/WSL engine, GUI, protocol and smoke evidence is
the prerequisite rather than a mock substitute. See [session V01](sessions/V01.md).
Its recorded next task, V02, is complete above.

Phase **20 - Checkpoints and recovery** is **complete**. A **Checkpoints**
dock adds the one thing D-010 always allowed and nothing wider: a *checkpoint*
is the engine's own `dump` of the live surface plus an `.evc` manifest of what
that dump was taken from, and a *restore* loads it back through the ordinary
model route and then says, in measured numbers, how close it came
(**D-060**). It is never called an Undo, and it never claims to have reversed
anything outside the surface.

Creation is refused unless the engine is at a ready main boundary with a model
and a published snapshot, and the manifest is written only after the dump has
been read back, hashed and identified as a real engine dump by its own bytes,
so an interrupted create leaves no checkpoint rather than one that lies. A
restore compares the engine's published counts and energy with the manifest's:
counts must be identical and the energy within **1e-12 relative**. The
measured figure on `fe/cube.fe` after `g 10; r; g 10` is **1.09e-15** -
`4.9046537626615123` to `4.9046537626615176` - which is the dump/reload bound
phase 19 audited, caused by `src/dump.c` writing a coordinate as `%17.15g`.

Rejection is by reading the files, not by trusting a name: a missing dump, a
wrong size, a wrong SHA-256, a manifest that is not JSON or is from an unknown
version, an incomplete manifest, or a data file whose bytes are not a dump.
Each is refused with its reason and moves no engine state, and a damaged
checkpoint left in the store stays listed as REJECTED rather than
disappearing. Autosave is bounded - at most one per interval, only when the
state revision has moved, at most a configured number kept, and a
user-labelled checkpoint never rotated out. Crash restart is a choice: a
recovery record marks a live session and is marked clean when the window
closes, so an unclean record or an engine that dies mid-session offers
restoring the newest valid checkpoint, reloading the recorded model, or
continuing.

The real native gate passes **113 checks, exit 0** on an NVIDIA GeForce RTX
4080 SUPER against the real isolated engine, and includes a real
`TerminateProcess` crash of the engine process: the pre-crash checkpoint
restores into a fresh engine at **1.45e-15** relative. The plain
command-line Evolver, in its own process, loads the checkpoint's own dump and
prints `4.9046537626615176`, and the committed CLI fixture prints
`CHECKPOINT 4.9046537626615123` and `RESTORED 4.9046537626615176` with counts
`50 144 96 1` in both runs. One claim this session made was measured and found
false and then corrected: the random stream is **not** restored, because
`kb_drand()`'s Mersenne-Twister state is a static in `src/utility.c` that no
dump writes and that a load does not reset. No engine source changed: `src/`
is untouched and protocol v1 is unchanged.

All earlier GUI gates (bridge 48, state 36, geometry 28, viewport 46,
workflow 62, actions 70, selection 84, evolution 97, mesh 101, model 100,
analysis 34, display 74, source 27, files 84, shell 24), both **41**-group
engine harnesses, both 2/2 protocol suites and native/WSL smoke
(`6 -> 4.90465376266204`) pass. See [session 20](sessions/20.md). Phase V01
above supersedes it as the completed work.

Phase **19 - Files, exports and reproducibility** is **complete**. A **Files**
dock separates the four things this window writes and keeps them from being
mistaken for one another (**D-058**): the *source* in the editor, which the
engine has not seen; a *runtime snapshot*, which is the engine's own `dump`; a
*workspace*, which is how the session was set up and contains neither surface
nor source; and an *export*, which is a picture - one of the engine's graphics
output formats or a screenshot of what this window drew. Each file is
identified from its own bytes, and a save refuses to overwrite a file of
another kind and names what it found.

All supported export forms are driveable. `postscript`, `ooglfile` and
`binary_off_file` carry their own file name; OFF, triangle and Softimage exist
only behind the engine's own `P` output menu, so the registry sends the quoted
letter `'P'` and the panel answers the engine's own prompts from a declared
plan. An unrecognised prompt ends the plan visibly rather than being guessed
at, and an answer too long for the engine's own prompt buffer is refused with
that limit named. `'P' 6` is deliberately never sent: a quoted letter is
`SINGLE_LETTER_`, so that form means "run P six times".

Reproducibility is recorded rather than described (**D-059**). The history
exports as a command file the plain CLI runs with `-f` - the exact commands
this session sent, in order, with the model and the engine option list in its
header - and a camera commit now goes through `Shell::dispatch` like every
other control, so the camera is part of it. A workspace records the engine's
own command-line options and build settings, and loading one restarts the
isolated engine with the recorded profile, reloads the model and commits the
recorded camera as ordinary `view_matrix` assignments.

The real native gate passes **84 checks, exit 0** on an NVIDIA GeForce RTX
4080 SUPER against the real isolated engine, and the plain command-line
Evolver, in its own process, replays the exported script to
**`5.1124931277273973`** - the same digits the GUI published, relative
difference **0**. Every export is read back and parsed as its real format: the
OFF file's 24 faces are the engine's own published facet count, the triangle
file's 24 lines are ten numbers each, `ooglfile` is confirmed to write the
given name plus `.quad`, and the same export at two cameras produces two
different pictures while a restored workspace reproduces the first one exactly.
The committed CLI fixture prints the same `FILES 5.1124931277273973`. No engine
source changed: `src/` is untouched and protocol v1 is unchanged.

The **dump/reload audit** that phase 20 needs is measured, not assumed
(`planning/gui/validation/19-dump-reload/audit.txt`): topology, counts, target
volume, `scale`, `scale_limit`, gravity, the view matrix and the saved toggles
return identical, while coordinates and everything derived from them - energy,
area, volume, pressure - move by about **1e-15 relative**, because `src/dump.c`
writes a coordinate as `%17.15g` and a double needs 17 significant digits. A
checkpoint built on `dump` is exact in structure and settings and equal to
about 1e-15 relative in geometry.

All earlier GUI gates (bridge 48, state 36, geometry 28, viewport 46,
actions 70, selection 84, evolution 97, mesh 101, model 100, analysis 34,
display 74, source 27, workflow 62, shell 24), both **41**-group engine
harnesses, both 2/2 protocol suites and native/WSL smoke
(`6 -> 4.90465376266204`) pass. See [session 19](sessions/19.md). Phase 20
above supersedes it as the completed work.

Phase **18 - Source editor and procedures** is **complete**. A **Source** dock
holds `.fe` and `.cmd` tabs with syntax colour, Ctrl-Space completion built
from the shipped keyword list plus the engine's live symbols, F1 help that
opens the local `doc/*.htm` manual, a procedure form generated from the
engine-published symbol table, Run selection, Run file, and a diagnostics list
that navigates to the file and line the interpreter itself reported. No second
Evolver parser was written: a saved file runs through the ordinary `read`
route of the shared registry (D-038, `Shell::dispatch`, D-031), a `.fe` tab
runs through the phase-11 model route, and a selection runs as ordinary
submitted input. Two additive v1 publications support it (**D-057**):
`diagnostic` may carry `source_file`, `line` and `source_kind`, captured in
`bridge_error()` from the interpreter's own source stack before `kb_error()`
unwinds it, and the state snapshot carries `symbols` with each callable's
argument names and types. Unsaved editor text stays a client document: it is
never auto-saved, never discarded by a run, and the tab and status line say
which text the engine has actually seen.

The real native gate passes **27 checks, exit 0** on an NVIDIA GeForce RTX
4080 SUPER against the real isolated engine. A nested `read` chain resolves
from the command file's own directory; the identical fixtures run in the plain
CLI and print the same `PHASE18 2.5`. A syntax error two levels down is
reported as `bad.cmd`, line **2**, `command_file`, and opens `bad.cmd` at line
2 in the editor - the same location the CLI prints (`bad.cmd Line 2: syntax
error`). After that failure the session is back at a ready boundary and
`phase18_value` is still `2.5`. All earlier GUI gates (display 74, model 100,
mesh 101, evolution 97, selection 84, actions 70, workflow 62, viewport 46,
bridge 48, state 36, geometry 28, analysis 34, shell 24), both **41**-group
engine harnesses, both 2/2 protocol suites and native/WSL smoke
(`6 -> 4.90465376266204`) pass. See [session 18](sessions/18.md). Phase 19
below supersedes it as the current task.

Phase **17 - Advanced display fidelity** is **complete**. A **Display** dock
closes the display families: clipping and slicing with their coefficient
arrays, periodic and symmetry copies, element visibility, oriented front and
back colours, element-number labels, projection, and the curved/higher-order
settings. Every control is one of the 42 new `display.*` entries of the shared
registry (D-038) sent through `Shell::dispatch` (D-031), and each previews an
exact Evolver command with a local manual target. The engine publishes a
`display` block that is read from the globals the graphics pipeline itself
branches on and computes nothing (**D-055**); the geometry encoding is revised
to `evolver-primitives-v2` so a facet record names the source edge of each of
its corner segments, which is what gives a soapfilm model's wireframe an
element identity for labels and picking (**D-056**). The transformation
boundary of D-026 is unchanged: clipping, wrapping, copy expansion and
tessellation still happen once, inside `graphgen()`.

The real native gate passes **74 checks, exit 0** on an NVIDIA GeForce RTX 4080
SUPER, OpenGL `4.6.0 NVIDIA 591.86`. Clipping `fe/cube.fe` at x = 0.5 moves the
published facet count 24 -> 28 with the greatest excursion past the plane
exactly **0**, and re-consuming the same bytes clips nothing further.
`fe/phelanc.fe` expands 276 -> 2760 facets for 16 transforms - an exact
multiple - and paints **552 = 276 + 276** triangles, one per facet side in its
own colour. A 400-pick sweep answers only with elements the engine published,
and one source facet is reached through **6** distinct copy indices while
selecting a copy selects the source. `fe/twointor.fe` wraps once and switches
to `clipped_cells` (72 -> 136 facets); `fe/quad.fe` tessellates 4 -> 16 facets
with every primitive still naming its source. `labelflag on` draws 168
interpreter-index labels. Unsupported behavior - `labelflag original`,
`colormap`, RGBA alpha, PostScript options, `facetshow_flag` - is listed in the
panel as unavailable rather than approximated. All earlier GUI gates, both
40-group engine harnesses, both 2/2 protocol suites and native/WSL smoke
(`6 -> 4.90465376266204`) pass. See [session 17](sessions/17.md).

Phase **16 - Quantities and advanced analysis** is **complete**. The Advanced
Analysis dock inspects named quantities and attached registered method
instances, edits supported runtime attributes, shows the engine's second-order
settings/factorizer, and runs Hessian, eigenvalue, histogram and consistency
forms from the shared registry. No numerical method was added. Snapshot
additions are inert and additive (D-053); METIS is one optional ordering
capability rather than a prerequisite for Hessian work (D-054).

The real native gate passes **34 checks, exit 0** on an NVIDIA GeForce RTX 4080
SUPER, OpenGL `4.6.0 NVIDIA 591.86`. Quantity and method-instance moduli on
`fe/knotty.fe` reconcile with typed commands and CLI (`1 -> 2`). The single-
thread `fe/cube.fe` workflow `g 5; r; g 5; hessian` produces exactly
**`4.9073652018126275`** through panel, typed bridge and native CLI (difference
0). Histogram bins remain visible and `check_count=0`. METIS is absent on both
builds; its control is accurately disabled while YSMP/minimal-degree Hessian
work remains available. All earlier GUI gates, both 38-group engine harnesses,
both 2/2 protocol suites and native/WSL smoke pass. See
[session 16](sessions/16.md).

Phase **15 - Parameters, bodies and constraints** is **complete**. A **Model**
panel now carries four structured editors - parameters, bodies, constraints and
boundaries - plus fix/unfix for the selection, and the one idea it exists to
make visible is that **runtime state is edited and declarations are shown**
(**D-052**). A constraint, a boundary and a parameter are *declared* in the
datafile; that declaration is shown read-only, as the interpreter's own printer
prints it. What the panel changes is runtime: a parameter's value, a body's
target volume, pressure or volconst, which elements are on a declared
constraint or boundary, a vertex's boundary parameters, and whether an element
is fixed. No phase-15 template writes a declaration, and the acceptance run
asserts it. Applied and pending stay distinct throughout: every field holds the
engine's published decimal string, a changed field is marked pending until the
engine publishes the new value, and committing an unchanged field sends no
command at all. All sixteen new controls are entries of the shared registry
(D-038) sent through `Shell::dispatch`, the single dispatcher (D-031); the
registry now holds 58 actions.

The engine gained optional additive fields (**D-051**): the `constraints` and
`boundaries` declaration lists with their `*_listed` counts, `constraints` and
`boundaries` in `counts`, the `constraints`, `boundaries` and `parameters`
capability keys, and `boundary_parameters` / `boundary_negative` on element
entries. Protocol v1 stays frozen. A formula is published as **source text**
printed by `print_express()` - never evaluated at a coordinate - so a snapshot
still perturbs no number, and what the panel shows is exactly what
`list constraint` prints.

The gate ran on real hardware: an NVIDIA GeForce RTX 4080 SUPER, OpenGL
`4.6.0 NVIDIA 591.86`. The acceptance run passes **100 checks, exit 0**. The
panel route and the typed route reach the same surface digit for digit -
`6.4062141665285486` after the same target-volume change and `g 40`, difference
0 rather than a tolerance - and a vertex moved by its boundary parameter lands
on the boundary's own coordinate functions within 1e-12 relative. A vertex
fixed from the panel published identical coordinate strings before and after
`g 20`. The engine's own rule that a prescribed pressure unfixes the volume is
stated by the panel and then confirmed by the published flags. The run found
four genuine defects - a panel that rebuilt itself from its own signal handler
and segfaulted, a harness assertion that compared a whole `counts` object for
equality, two acceptance checks that sampled stdout/stderr instantly instead of
waiting for them, and one check of its own that claimed more than it proved -
all recorded and repaired in [session 15](sessions/15.md). Named quantities,
Hessians and the second-order workflows are phase 16; declaring a constraint,
boundary or parameter is source authoring and belongs to V07; the model tree
stays a fixture.

Phase **14 - Mesh operations** is **complete**. Refinement, equiangulation,
averaging, deletion, dissolve, the edge swaps and the supported pop families
are all driveable from the window, and the one idea the panel exists to make
visible is that **scope is a property of the command, never of a mode**
(**D-050**): the whole-model group sends commands that carry no element
generator at all (`'r'`, `'u'`, `'V'`, `'O'`, `'o'`, `edgeweed x`,
`areaweed x`, `edge_divide x`), and the selected group sends commands whose
generator is the phase-12 selection's own reference (`refine edge[7]`,
`dissolve facet[2]`, `delete edge[3]`). A scoped operation is refused outright
while no selection is confirmed at the current revision and is never widened to
the whole model as a fallback. Every one of the twelve new controls is an entry
of the shared registry (D-038) sent through `Shell::dispatch`, the single
dispatcher (D-031); the registry now holds 42 actions.

The engine gained one optional additive field, `mesh_counts` (**D-049**), plus
the `refinement` and `equiangulation` capability keys; protocol v1 stays
frozen. It exists because the element counts are not a complete answer:
equiangulation and the edge swaps change no element count at all, so the
engine's own counter is the only published evidence that anything happened.
Nothing is computed or reset to publish it, and the honest converse is recorded
too - the whole-model `r` letter keeps no counter, so no counter is invented
for it and its report is the element counts.

The gate ran on real hardware: an NVIDIA GeForce RTX 4080 SUPER, OpenGL
`4.6.0 NVIDIA 591.86`. The acceptance run passes **102 checks, exit 0**. The
panel route and the typed route reach the same surface digit for digit -
`4.9208850831278861` for the whole-model refine plus `g 5`, and
`5.097746270417848` for `refine edge[1]` plus `g 5`, difference 0 rather than a
tolerance. Refining the flat cube moved the published area by **0** and the
oriented body volume by **0** against a 1e-12 threshold, and the engine's own
`check` reported `check_count` **0** after every operation the run performs. A
scoped refinement and a deletion each dropped the selection with a stated
reason instead of retargeting it. The run found four genuine defects - an
assumption that the `r` letter keeps a counter, the cube's real 14/36/24 counts,
an energy comparison that was trivially equal, and ten missing inventory rows -
all recorded and repaired in [session 14](sessions/14.md). Parameters, bodies
and constraints are phase 15; second-order and Hessian work is phase 16; the
model tree stays a fixture.

Phase **13 - Evolution controls** is **complete**. The first-order solver is now
driveable from the window without giving up a single number: the engine
publishes the settings `iterate()` itself reads as an optional additive `solver`
block (**D-045**, protocol v1 stays frozen), and every control is one entry of
the shared registry (D-038) sent through `Shell::dispatch`, the single
dispatcher (D-031). Each control sends the command that changes exactly the
setting it names - `set scale` moves the value and not the mode, `optimize off`
fixes the mode and not the value, `scale_limit := x` moves the bound and not the
mode (**D-047**). The panel's status column is the published block shown as
published; a field or check box refreshed from a snapshot sends nothing, and
committing a field that still holds the published value sends nothing either.

Convergence stopping is the interpreter's own test, not a GUI scheduler
(**D-046**): "Run to convergence" sends one braced `DO ... WHILE` whose body is
a plain `g`, deliberately rather than `g 1`, because a cancelled `g 1` clears
the break flag as it leaves its repetition and the loop would carry on. With a
plain `g` the break reaches `DO_END_` and Stop ends the run at the engine's own
safe point, recorded as `cancelled`. The history plot is a view of values
already published at owner boundaries (**D-048**): drawing it, switching series
or clearing its samples asks the engine nothing and changes no published value,
no revision and no setting.

The gate ran on real hardware: an NVIDIA GeForce RTX 4080 SUPER, OpenGL
`4.6.0 NVIDIA 591.86`. The acceptance run passes **97 checks, exit 0**. On
`cube.fe` the panel route and the typed route both publish
`5.1124931277273982` with the same volume and residual `0`; on `mound.fe` both
publish `4.0359009098887029`, volume `0.99999999978626941` and residual
`-2.1373058878282336e-10` - difference 0 on the decimal strings, not a
tolerance. A `1e-8` threshold stopped the loop after 4 iterations at
`5.1124931277273973`, and `go 4` on the same reloaded surface reaches exactly
that string. The run found four genuine defects - an engine binary missing five
published fields, a convergence threshold of zero that is actually reachable, a
manual anchor that does not exist, and a phase-12 pick check that compared a
fractional pixel against an integer one - all recorded and repaired in
[session 13](sessions/13.md). Second-order and Hessian work remains phase 16,
selection-scoped mesh operations phase 14, and the model tree a fixture.

Phase **12 - Selection and inspector** is **complete**. A pick in the viewport,
a row in the element browser and a typed command now all name the same thing:
the engine's own typed, oriented packed element ID inside one model generation,
stamped with the state revision it was last confirmed at (D-011, D-043). A pick
resolves through the packed source ID and the `view_transforms[]` copy index the
geometry snapshot already carries, using exactly the matrices the viewport draws
with, so a primitive from a periodic or symmetry copy selects the **source**
element and the copy it was clicked on is reported rather than hidden; a
primitive with `NULLID` is a synthetic display point and is refused as a
non-editable identity. Every property shown is an on-demand engine answer: a
`query_state` may carry an optional additive `elements` request and the snapshot
answers with an optional additive `element_page` (**D-042**, protocol v1 stays
frozen). Supported edits - vertex coordinates, edge and facet density, a body's
target volume - are built from the selection's own reference and sent through
`Shell::dispatch`, the single dispatcher of D-031 (**D-044**); committing an
unchanged field still sends nothing, and an edit is refused while the selection
is not confirmed at the current revision.

The gate ran on real hardware: an NVIDIA GeForce RTX 4080 SUPER, OpenGL
`4.6.0 NVIDIA 591.86`. The acceptance run passes **84 checks, exit 0**. A
deleted edge drops its selection and the engine confirms the packed ID is now a
free slot; a delete-and-reallocate in one execution drops it too, rather than
letting the slot's new occupant inherit it; a reload retires it outright. The
quadratic cube shows 96 tessellated primitives for 24 facets and a pick still
resolves to a real source facet, and `fe/phelanc.fe` with `transform_depth 2`
publishes 2760 primitives from copies where a pick on a copy selects the source.
The run found three genuine defects - a page that overran the protocol's token
ceiling, a query that stayed queued while the engine was busy, and a teardown
crash that made the exit code useless - all recorded and repaired in
[session 12](sessions/12.md). Selection-scoped mesh work remains phase 14, and
the model tree remains a fixture.

Phase **11 - Action registry and guided forms** is **complete**. Every
operation the GUI offers is described once, in `gui/actions.cpp`: title, menu,
summary, search keywords, manual page and anchor, capability key, whether it
needs a model, its single letter, its parameter schema and its command
template. The menus, the phase-10 toolbar controls, the action search
(Ctrl+Shift+A) and the generated forms all build from that one description, and
every one of them still ends in `Shell::dispatch`, the single dispatcher of
D-031. A form is generated from the parameter schema - repeat count, numeric or
expression, enum, file path, element generator - with per-field help, live
validation, the exact command shown before it is sent, a local manual link and a
Send button that stays disabled while any field is invalid. The contracts are
**D-037** to **D-041** in [DECISIONS.md](DECISIONS.md).

No control is bound to a bare single letter. The registry sends the word command
where the grammar has one (`go 10`, `set scale x`, `edgeweed x`, `quadratic`)
and the quoted form `'r'` where it does not; quoting is used only where the
action passes no argument, because `'y' 2` is a repetition of `y` rather than
`y` with an argument. The engine now publishes `redefined_letters` in its state
snapshot (D-037, an optional additive v1 field; protocol v1 stays frozen), so an
action bound to a letter says whether that letter is currently redefined instead
of claiming built-in semantics, and offers the bare letter only as a deliberate
choice it labels as such. Capability filtering has four answers - available, no
model, unavailable with the key named, and unknown - and unknown is never shown
as disabled.

The gate ran on real hardware: an NVIDIA GeForce RTX 4080 SUPER, OpenGL
`4.6.0 NVIDIA 591.86`. The acceptance run passes **70 checks, exit 0**. The
explicit spellings are numerically identical to the letters they replace: in the
CLI, `go 10` and `g 10` both print `5.1124931277273991`, and `'r'` and `r` both
give 96 facets and `4.9046537626620408` - difference 0, not a tolerance. The
first run found a genuine inventory mismatch, which is recorded and repaired in
[session 11](sessions/11.md). Selection and picking remain phase 12; the
element-selector field is a typed generator until then.

Phase **10 - First complete workflow** is **complete**, and it is the first
usable milestone: a user can open `fe/cube.fe`, evolve it with a button, refine
it by typing, inspect and edit a body's volume target, evolve again, watch the
energy and the volume residual move, save the surface, and reload that surface
in the unmodified legacy CLI. Open, Open recent, Save snapshot, Step, the run
count, Run, Stop, Refine, the energy/residual/counts status, History and the
busy/input-needed states are all ordinary Evolver commands submitted through one
dispatcher, `Shell::dispatch`, the same route and the same `Engine::submit` the
console uses - there is no second input path and no GUI-side command queue.
History records the command that was actually sent, its origin, and the outcome
and boundary the engine reported. The contracts are **D-031** to **D-036** in
[DECISIONS.md](DECISIONS.md). No protocol message, schema field or engine
source file changed in this phase; protocol v1 stays frozen.

The gate ran on real hardware: an NVIDIA GeForce RTX 4080 SUPER, OpenGL
`4.6.0 NVIDIA 591.86`. The journey passes **62 checks, exit 0**, and the saved
snapshot reloads in the legacy CLI with exact counts and an energy difference of
**1.95e-14** against the retained 1e-12 dump/reload tolerance; the edited target
of `1.2` survives the round trip, so the CLI reloaded the GUI's edit and not
only its mesh. The first run found one genuine defect - Stop was unavailable in
the real window between submitting an input line and the engine starting its
execution - which is recorded and repaired in [session 10](sessions/10.md). The
model tree remains a labelled fixture; selection and picking remain phase 12,
and the action registry that these controls will be converted onto is phase 11.

Phase **09 - Integrated viewport** is **complete**. The Qt viewport renders the
engine's own complete `evolver-primitives-v1` snapshots in the same window as
its console, and the camera it navigates *is* the engine's `view_matrix[][]`.
`graphgen()` stops before the interactive camera because every device backend
applies `view` itself, so the snapshot now publishes that camera
(`view_dimension`, `view_matrix`, row major REAL decimal strings) and the GUI is
that backend: its orbit, roll, zoom, pan and fit build the same matrices
`src/grapher.c` builds for the graphics letters `r l u d c C z s`, the arrow
keys and `resize()`, and its projection reproduces `src/glutgraph.c`'s axis
rotation and orthographic window. Dragging previews locally and commits once, at
the end of the gesture, as ordinary `view_matrix[i][j] := value` commands at a
ready boundary. Coordinates stay pre-camera, so a view change moves the picture
and never a published number. The contract is **D-029** and **D-030** in
[protocol.md](protocol.md) and
[schema.json](../../gui/protocol/schema.json); the v1 envelope is unchanged and
no message type was added.

The gate ran on real hardware: an NVIDIA GeForce RTX 4080 SUPER, OpenGL
`4.6.0 NVIDIA 591.86`. The cube loads, evolves and refines in the console
window; a typed `s`/`r`/`q` and a twelve-pixel drag reach the same camera to
**1.11e-16**, one double ULP, against a 1e-9 threshold, and a typed graphics `z`
matches one zoom notch **exactly**; the engine process owns **zero** visible
windows, so no GLUT window opens. The first real runs found four genuine
defects, including that a `view_matrix` assignment does not itself make the
engine redisplay; all are recorded and repaired in [session 09](sessions/09.md).
The model tree remains a labelled fixture, and selection and picking remain
phase 12.

Phase **08 - Geometry capture** is **complete**. The real engine captures one
complete display snapshot through the existing `graphgen()` pipeline
(`src/geomsnap.c`) and publishes it as the frozen `evolver-primitives-v1`
encoding at the same `READY_MAIN`/`NO_MODEL` owner boundary as the state
snapshot, directly after it. Coordinates are in model display space - after
every model-dependent step graphgen performs, including torus wrapping or
clipping, symmetry copy expansion, slice and clip planes, tessellation and the
homogeneous normalization, and before the interactive camera the device
backends apply themselves - so clipping, wrapping, symmetry and projection have
exactly one audited boundary and the GUI repeats none of them. Every primitive
carries its packed oriented source element ID, its corners' packed vertex IDs
and the `view_transforms[]` copy index; a non-finite coordinate drops the
primitive and is counted. The manifest declares the primitives a rendering
approximation, so authoritative numbers stay on the phase-07 state route.
`graphgen`'s device callbacks now live on a shared balanced stack that
`kb_error`'s recovery targets unwind, which both makes a partial capture
unpublishable and fixes a real pre-existing CLI defect where a recoverable
error left an exporter installed as the screen device. The geometry payload is
frozen in [protocol.md](protocol.md) and
[schema.json](../../gui/protocol/schema.json) as D-026 to D-028; the v1
envelope is unchanged and `opaque-v1` stays fixture-only. The Qt client
validates and retains the transaction but renders nothing: the viewport scene
and the model tree remain labeled fixtures. See [session 08](sessions/08.md).

Phase **07 - Authoritative state** is **complete**. The real engine publishes a
complete `state_snapshot` at its `READY_MAIN`/`NO_MODEL` owner boundaries and in
answer to a safe-boundary `query_state`: element counts, energy, area, scale,
per-body volume/pressure/target, parameter and named-quantity metadata, and
capability enablement derived from `web` and the compiled options. Every
authoritative REAL is a round-trippable decimal string with `real_format`
metadata and explicit `nan`/`+inf`/`-inf` spellings. The snapshot path reads
`web` through the ordinary accessors and never calls `recalc()` or
`calc_content()`; stale stored values are reported, not repaired. The state
payload is frozen in [protocol.md](protocol.md) and
[schema.json](../../gui/protocol/schema.json) as D-025; the v1 envelope is
unchanged. The Qt inspector now shows published values and marks unapplied edits
pending; four menu actions are enabled strictly from the published capability
map. The model tree and the central scene remain labeled fixtures. See
[session 07](sessions/07.md).

The earlier blocked attempt at phase 08 and
[its prerequisite check](validation/08-prerequisite-07.txt) are retained in
[session 08](sessions/08.md).

Phase **06 - Input modes, errors, and Stop** is **complete**. Real native Qt
and native/WSL engine checks cover continuation, value, graphics and nested
subshell prompts, nested READ, recoverable errors, Stop during a long run or
pending prompt, crash restart, and startup failure. Stop acknowledgment and
cancelled completion are distinct. See [session 06](sessions/06.md).

Phase **05 - Real command bridge** is **complete**. The native Qt console
executes startup/load, `g 10`, `r`, `g 10` through the real isolated C interpreter,
receives completion at verified owner boundaries and closes with acknowledged
engine exit. Three real Windows/Intel hardware OpenGL runs pass: supplied model,
NO_MODEL filename reply, and a Unicode working directory/model/search path.
Protocol v1 remains frozen; phases 01 through 04 retain passing evidence.

Native and supported WSL CLI build/smoke/cube checks pass without Qt. Energies,
counts, body volume and pressure match the retained p1 baseline at printed
precision. Real-engine harnesses pass multiline/chunk/MOREIN, READ, redirection,
error recovery, load, q boundaries and disconnect checks. A native LOAD recovery
crash was reproduced in the CLI and repaired within its pure C main boundary.
Actual forced GUI-parent termination also passes Windows engine job cleanup.

The model tree and scene remain labeled fixtures; the inspector now shows
authoritative published state (phase 07). Real model geometry arrived in phase 08.
See [session 05](sessions/05.md), [validation](validation.md) and
[coverage](../../gui/bridge-coverage.csv).

Repository baseline: `fefab06e250a6cf7f359af7e47152dabb0f53368`
(`fefab06`). Pre-existing untracked GUI planning files and Claude configuration
were preserved.

## Gate summary

| Gate item | Result |
| --- | --- |
| Phase-01 supported baseline | Pass after 01a; preserved binary and two raw runs of all seven fixtures are recorded. `simplex3` reproducibly exits 139 after its load capture and is explicitly retained as a baseline defect. Phase 07 loaded and evolved `simplex3.fe` cleanly on the native CLI and native engine, so that defect did not reproduce there; the phase-01 entry is retained as recorded and was not re-audited. |
| Pre-change native diagnostics | Pass; missing GLUT include/library and obsolete `alloc.h` were captured before edits. |
| Native headless build | Pass; TDM-GCC 10.3.0, `x86_64-w64-mingw32`, default `REAL=double` and 32-bit element IDs, no METIS. |
| Native cube load/evolve/refine | Pass; energies, counts, consistency checks, volume and pressure match the single-thread WSL baseline at printed precision. |
| Native dump/reload | Pass; reload energy differs from pre-dump by `5.3e-15`, below the `1e-12` absolute/relative tolerance; counts and body values match. |
| Headless dependency boundary | Pass; `nulgraph.c` supplies the only externally used GLUT-object symbols (`display`, `graph_new_surface`); the executable imports no GLUT/OpenGL DLL. |
| Native worker threading | Pass; a `-p2` cube run created two Win32 workers and completed checks. Its refined energy differs from `-p1` by `2.9e-12`, within the informational `1e-11` threaded tolerance. |
| Supported Unix CLI | Pass; clean GCC 13.3 build, smoke and cube sample pass without compatibility flags. |
| Whitespace/diff checks | Pass; see `validation.md`. |
| Phase-03 native shell | Pass; Qt 6.8.3, GCC 13.1.0, real Qt docks/input/focus and Intel hardware GL 4.6. |
| Phase-03 DPI and capture | Pass; native 150%, controlled 100%/225%, whole-window work-area fitting. See `validation/03-native/`, `03-100percent/`, `03-scaled/`. Mixed-monitor transitions unavailable. |
| Phase-04 native/WSL transport | Pass; direct C binary codec gate and 22 adversarial test groups on both platforms, no hangs. Raw CTest and fixture logs are under `validation/04-*`. |
| Phase-05 real console | Pass; three actual native Qt/Intel GL console runs, real startup/load/evolve/refine, structured completion and clean window/child close. |
| Phase-05 real interpreter semantics | Pass on native/WSL; multiline and 20 KiB MOREIN/chunks, READ, Unicode paths, redirection, syntax recovery, LOAD, two q boundaries, disconnect. |
| Phase-05 child cleanup | Pass; real GUI parent force-kill terminates its engine via the Windows job. |
| Phase-06 native/WSL input and Stop | Pass; real interpreter harnesses cover exact prompt contexts, nested error recovery, old-reply invalidation, safe Stop, source-tail discard, EOF/disconnect and a later valid command. |
| Phase-06 native GUI | Pass; actual Qt/Intel OpenGL console checks cover syntax recovery, prompt-looking output, graphics/subshell q, Stop/ack/completion, and command afterward. Separate forced worker crash/restart and startup-failure windows pass. |
| Protocol v1 contract | Frozen; schema and C required fields agree, bounded input/control/geometry, one owner, separate transcripts, cancellation mailbox and fresh-session recovery specified. |
| Phase-04 CLI/GUI revalidation | Pass; native/WSL build/smoke/cube and native hardware OpenGL shell. Real bridge/Stop/graphgen remain future gates. |
| Phase-07 authoritative state | Pass; 19 real-engine harness groups on native and WSL, and a real native Qt / Intel OpenGL run with 37 checks. Published counts, energies, body values, parameters and model type reconcile exactly (zero difference on the decimal strings) with the same commands in the CLI on `cube.fe`, `mound.fe`, `twointor.fe`, `simplex3.fe`, `slidestr.fe` and `cube.fe` + `quadratic`. |
| Phase-07 query inertness | Pass; a safe-boundary `query_state` repeats the same values, leaves `state_revision` unchanged and changes no printed energy. It is refused with a non-fatal `protocol_error` while executing, at a pending `NO_MODEL` prompt, and for a stale request or generation, and the session keeps working. |
| Phase-07 precision and pending edits | Pass; `real_format` declares `double`/8 bytes/17 digits/radix 2. Resubmitting a published decimal string is exact on the wire, and committing an unedited inspector field sends no command at all. Unapplied edits stay marked pending. |
| Phase-08 geometry capture | Pass; nine new real-engine harness groups on native and WSL cover cube, string, periodic, curved, simplex and transformed-copy samples, multi-chunk byte accounting, an induced mid-capture failure and model replacement. A real native Qt / Intel OpenGL `--verify-geometry` run passes 28 checks. |
| Phase-08 cleanup across recoverable errors | Pass; a show expression dividing by zero on facet 3 raises a recoverable error inside `graphgen()` after primitives are buffered. No `geometry_begin` is emitted, no transaction is left pending, `postscript` afterwards still writes a real `%!PS` file, and the next capture succeeds with a higher `geometry_revision`. The same check passes on the legacy CLI on both platforms. |
| Phase-08 regression of earlier phases | Pass; the phase-06 `--verify-bridge` (48 checks) and phase-07 `--verify-state` (36 checks) Qt acceptance runs both pass against the phase-08 engine. The first phase-08 Qt run failed and exposed a real client defect, which was repaired (D-028). |
| Phase-09 camera contract | Pass; `view_dimension` and `view_matrix` are required by `schema.json` and by `protocol.c` for the named encoding, the v1 envelope is unchanged, and three real-engine groups on both platforms show the published camera equals the interpreter's own `%.17g` print exactly and round-trips exactly. |
| Phase-09 integrated viewport | Pass; a real native Qt / NVIDIA RTX 4080 SUPER OpenGL 4.6 run passes 46 checks three times consecutively. The cube evolves and refines in the console window, typed graphics commands and pointer navigation agree to 1.11e-16 (zoom exactly), Fit frames the model inside the engine's own [-1,1] cube, and the engine process owns zero visible windows. |
| Phase-10 acceptance journey | Pass; the section-3 journey runs end to end in one real Qt window on an NVIDIA RTX 4080 SUPER against the real isolated engine, 62 checks, exit 0. Open at the file-name prompt, `g 10` from the button, a typed `r`, a body target edited from `1` to `1.2`, a second `g 10`, `g 1000000` stopped cooperatively, the graphics prompt entered and left, and `dump` - each one the exact command History shows. |
| Phase-10 CLI reload of the saved surface | Pass; counts (50/144/96/1) and the edited target `1.2` reload exactly, energy differs by 1.95e-14 absolute and 3.5e-15 relative against the retained max(1e-12, 1e-12) dump/reload tolerance, body volume by 4.2e-15 and pressure by 2.7e-15. |
| Phase-10 busy, input-needed and Stop | Pass; model actions are held while an execution runs and at the file-name and graphics prompts, the console stays usable, and a Stop pressed before `command_started` is held and delivered rather than refused. `cancel_ack` and the `cancelled` completion stay distinct. |
| Phase-10 regression of earlier phases | Pass; `--verify-bridge` (48), `--verify-state` (36), `--verify-geometry` (28), `--verify-viewport` (46) and `--verify` (24) all pass against the phase-10 build, native and WSL legacy smoke reproduce `6 -> 4.90465376266204` exactly, and `ctest --test-dir build-protocol` passes 2/2. |
| Phase-09 regression of earlier phases | Pass; the phase-06 `--verify-bridge` (48), phase-07 `--verify-state` (36), phase-08 `--verify-geometry` (28) and phase-03 `--verify` (24) runs all pass against the phase-09 build, and native and WSL CLI build/smoke/cube reproduce the retained baseline exactly. |

| Phase-11 acceptance gate | Pass; `--verify-actions` passes 70 checks, exit 0, in one real Qt window on an NVIDIA RTX 4080 SUPER against the real isolated engine. All five field kinds run as generated forms; a disabled and an unknown capability are each explained; a live `r :::=` redefinition is disclosed and does not capture the Refine control. |
| Phase-11 spelling equivalence | Pass, exact. `go 10` = `g 10` = `5.1124931277273991`; `'r'` = `r` = 96 facets and `4.9046537626620408`. Difference 0, not a tolerance. |
| Phase-11 manual links and inventory | Pass; all 16 registry actions resolve to a local `doc/*.htm` file and an existing anchor, and all 16 ids are rows in `gui/commands/coverage.csv` after `analysis.element_lists` was added. |
| Phase-11 regression of earlier phases | Pass; `--verify-bridge` (48), `--verify-state` (36), `--verify-geometry` (28), `--verify-viewport` (46), `--verify-workflow` (62) and `--verify` (24) all pass against the phase-11 build; native and WSL legacy smoke reproduce `6 -> 4.90465376266204`; the real-engine protocol harness passes on both platforms with a new redefined-letters group; `ctest` passes 2/2 on both protocol builds. |

| Phase-12 acceptance gate | Pass; `--verify-selection` passes 84 checks, exit 0, in one real Qt window on an NVIDIA RTX 4080 SUPER against the real isolated engine. Paged browsing of all five element types, a pick that resolves the nearest covering primitive to its engine source ID, property queries that match the interpreter's own `%.17g` print digit for digit, and inspector and typed edits that reconcile. |
| Phase-12 stale, deleted and recycled identities | Pass; deleting the selected edge drops the selection and the engine confirms that packed ID is now a free slot; a delete-and-reallocate in one execution drops it as well; a reload retires it with the generation reason. No edit is allowed while a selection is unconfirmed. The one undetectable case - a slot refilled by an element with the same lineage and the same neighbourhood - is recorded in D-043, not hidden. |
| Phase-12 copies and curved surfaces | Pass; `fe/phelanc.fe` with `transform_depth 2; transforms on` publishes 2760 copy primitives, and a pick on a copy selects the source element and reports the copy index; the picked depth equals the nearest candidate covering that pixel. The quadratic cube tessellates 24 facets into 96 primitives and a pick still resolves to a facet inside the engine's count. |
| Phase-12 regression of earlier phases | Pass; `--verify-bridge` (48), `--verify-state` (36), `--verify-geometry` (28), `--verify-viewport` (46), `--verify-workflow` (62), `--verify-actions` (70) and `--verify` (24) all pass against the phase-12 build; native and WSL legacy smoke reproduce `6 -> 4.90465376266204`; the real-engine protocol harness passes on both platforms with a new element-page group; `ctest` passes 2/2 on both protocol builds. |
| Phase-13 acceptance gate | Pass; `--verify-evolution` passes 97 checks, exit 0, in one real Qt window on an NVIDIA RTX 4080 SUPER against the real isolated engine. Published solver settings, control/typed equivalence on `cube.fe` and `mound.fe`, an interpreter-evaluated convergence threshold, Stop during a convergence run, and plotting that changes nothing. |
| Phase-13 control and typed equivalence | Pass, exact. `cube.fe`: both routes publish `5.1124931277273982`, same volume, residual `0`. `mound.fe`: both publish `4.0359009098887029`, volume `0.99999999978626941`, residual `-2.1373058878282336e-10`. Difference 0, not a tolerance. |
| Phase-13 published solver state | Pass; `scale`, `scale_limit`, `scale_scale` and `total_time` equal the interpreter's own `%.17g` print digit for digit, a query repeats them and moves no revision, and each command moves only the field it names. |
| Phase-13 threshold, Stop and plotting | Pass; a `1e-8` threshold stopped the loop after 4 iterations and `go 4` reaches exactly the same energy string; Stop ended a never-satisfied run as `cancelled at READY_MAIN` with every setting unchanged and `go 1` working afterwards; painting all three series and clearing the samples changed no published value, no setting, no revision and no generation, and sent no command. |
| Phase-14 acceptance gate | Pass; `--verify-mesh` passes 102 checks, exit 0, in one real Qt window on an NVIDIA RTX 4080 SUPER against the real isolated engine. Whole-model and selection-scoped refinement, equiangulation, averaging, deletion, dissolve, swaps and directed pops, each followed by the engine's own consistency check. |
| Phase-14 topology and orientation invariants | Pass; `check_count` is **0** after every operation the run performs. Refining the flat cube changed the published area by **0** and the published oriented body volume by **0** against a 1e-12 threshold. Equiangulation and `edgeswap edge[1]` changed no element count at all; `delete edge[1]` removed the facets on the edge (36/24 -> 33/22) while `dissolve facet[1]` kept every edge. |
| Phase-14 scope and selection refresh | Pass; every whole-model action carries zero element generators and every scoped action exactly one. With no selection the scoped buttons are disabled, the action is refused, History does not grow and no element count changes. A scoped refinement dropped the selection ("its storage slot now holds a different element") and a deletion dropped it ("its storage slot was freed"); neither was retargeted. |
| Phase-14 panel and typed equivalence | Pass, exact. Whole model: both routes publish `4.9208850831278861`. Selection scope: both publish `5.097746270417848`. Difference 0, not a tolerance. |
| Phase-14 published mesh counters | Pass; `mesh_counts` equals the interpreter's own `edge_refine_count`, `equi_count` and `edge_delete_count` on both platforms, two consecutive queries repeat it with no revision move, and the `r` letter - which keeps no counter - shows none moving. |
| Phase-14 regression of earlier phases | Pass; `--verify-bridge` (48), `--verify-state` (36), `--verify-geometry` (28), `--verify-viewport` (46), `--verify-workflow` (62), `--verify-actions` (70), `--verify-selection` (84), `--verify-evolution` (97) and `--verify` (24) all pass against the phase-14 build; native and WSL legacy smoke reproduce `6 -> 4.90465376266204`; the real-engine harness passes on both platforms with a new mesh-counter group; `ctest` passes 2/2 on both protocol builds. |
| Phase-15 acceptance gate | Pass; `--verify-model` passes 100 checks, exit 0, in one real Qt window on an NVIDIA RTX 4080 SUPER against the real isolated engine. Parameter, body target, pressure, volconst, constraint membership, boundary membership, boundary parameters and fix/unfix, on `fe/mound.fe`, `fe/cat.fe` and `fe/cube.fe`. |
| Phase-15 runtime against source | Pass; no phase-15 registry template writes a declaration - every one is a `set`, `unset` or assignment command - and the declaration itself is shown read-only, as the engine prints it: the published constraint formula for `fe/mound.fe` is the same text `list constraint 1` prints. |
| Phase-15 applied against pending | Pass; committing the published value of a parameter, of a body target and of a boundary parameter each sent no command and added no history row, and said so. A changed field is marked pending until the engine publishes the new value. |
| Phase-15 panel and typed equivalence | Pass, exact; target volume 1 -> 2 then `g 40` publishes `6.4062141665285486` by both routes. Difference 0, not a tolerance. |
| Phase-15 constrained behaviour | Pass; a fixed vertex published identical coordinate strings before and after `g 20` and moved again once unfixed; a constraint assignment projected the vertex onto the plane (published `z` below 1e-12); the volume converged on its new target below 1e-6; a vertex moved by `p1` landed on the boundary's own coordinate functions within 1e-12 relative. |
| Phase-15 capability and refusal | Pass; `constraints`, `boundaries` and `parameters` are published per model and the controls follow them. Two refusals stay distinct: the panel's own, naming the capability key with no command sent, and the engine's `ERROR 1212`, which History records as an error rather than a success. |
| Phase-15 regression of earlier phases | Pass; `--verify-bridge` (48), `--verify-state` (36), `--verify-geometry` (28), `--verify-viewport` (46), `--verify-workflow` (62), `--verify-actions` (70), `--verify-selection` (84), `--verify-evolution` (97), `--verify-mesh` (101) and `--verify` (24) all pass against the phase-15 build; native and WSL legacy smoke reproduce `6 -> 4.90465376266204`; the real-engine harness passes 38 groups on both platforms; `ctest` passes 2/2 on both protocol builds. |
| Phase-13 regression of earlier phases | Pass; `--verify-bridge` (48), `--verify-state` (36), `--verify-geometry` (28), `--verify-viewport` (46), `--verify-workflow` (62), `--verify-actions` (70), `--verify-selection` (84) and `--verify` (24) all pass against the phase-13 build; native and WSL legacy smoke reproduce `6 -> 4.90465376266204`; the real-engine harness passes on both platforms with two new solver groups; `ctest` passes 2/2 on both protocol builds. |

| Phase-V07 acceptance gate | Pass; `--verify-constraints` passes 74 checks, exit 0: a constrained, parameterized film built from an empty document through real widgets, previewed, applied, and compared with a handwritten datafile in a separate real engine - 44/44 energies, counts and residuals identical. |
| Phase-18 acceptance gate | Pass; `--verify-source` passes 27 checks, exit 0, in one real Qt window on an NVIDIA RTX 4080 SUPER against the real isolated engine. `.fe` and `.cmd` tabs, Run file, Run selection, a generated procedure form, local manual help, completion from live engine symbols, and diagnostics that navigate to the reported file and line. |
| Phase-18 includes and working directories | Pass; `main.cmd` reads `helper.cmd` by its bare relative name and resolves from the command file's own directory, with no path rewriting by the GUI. The same fixtures run unchanged in the plain CLI (`evolver -p1 -f source.cmd`) and print the same `PHASE18 2.5`. |
| Phase-18 source error navigation | Pass; a syntax error inside the nested `bad.cmd` publishes `source_file` `bad.cmd`, `line` **2** and `source_kind` `command_file` and opens that file at line 2. The CLI prints the same location. The parser follow-up (`stdin:7`) is a separate diagnostic and is not mistaken for the located one. |
| Phase-18 unsaved text against engine state | Pass; a modified buffer is marked `*` and stated as unsaved; Run file reads the saved file and neither writes nor discards the buffer; the engine's state and the editor text are reported separately. |
| Phase-18 published symbols | Pass; `procedure phase18_set(real amount)` publishes one `symbols` row with `kind` `procedure`, `arg_count` `1` and `arguments` `[{amount, real}]`, which is what the form's labels, placeholder and exact call preview are built from. |
| Phase-18 regression of earlier phases | Pass; `--verify-bridge` (48), `--verify-state` (36), `--verify-geometry` (28), `--verify-viewport` (46), `--verify-workflow` (62), `--verify-actions` (70), `--verify-selection` (84), `--verify-evolution` (97), `--verify-mesh` (101), `--verify-model` (100), `--verify-analysis` (34), `--verify-display` (74) and `--verify` (24) all pass against the phase-18 build; native and WSL legacy smoke reproduce `6 -> 4.90465376266204`; the real-engine harness passes **41** groups on both platforms with a new source-metadata group; `ctest` passes 2/2 on both protocol builds. |


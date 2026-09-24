# Authoring document contract (V01)

Status: frozen for the V02-V14 implementation sequence.  This contract describes
GUI-owned authoring state; it does not change the engine protocol or interpreter.

## Authority and boundaries

The authoring system has three deliberately different kinds of state:

1. An **author document** is editable source plus the last valid structured
   projection of that source.  It owns model/program structure, source trivia,
   authoring IDs and its own undo history.
2. A **simulation** is the isolated Evolver process and its published snapshots.
   The engine remains the sole execution and numerical authority.  Applying a
   model starts or reloads a simulation through `startup.load`; running a program
   submits ordinary Evolver source.  Preview/validation uses a disposable engine,
   never the active simulation.
3. A **checkpoint** is a measured runtime dump (D-060).  It neither saves an
   author-document transaction nor makes source execution reversible.

No authoring object is added to protocol v1.  Generated source uses the existing
bounded input route, and operation blocks refer to IDs in
`gui/commands/coverage.csv` and the registry in `gui/actions.cpp`.  A new protocol
message is justified only if a later phase proves ordinary source submission and
existing state/diagnostic events insufficient.

## Common records and stable identity

Every structured node has this logical header (field names are contractual;
storage syntax is selected in V02):

```text
Node {
  author_id: AuthorId
  kind: closed discriminator
  source_links: [SourceLink]
  annotations: user-facing metadata that does not alter Evolver semantics
}

AuthorId = canonical lower-case UUID, generated randomly once and persisted
OrientedRef = { target: AuthorId, reversed: bool }
```

Author IDs obey these rules:

- they identify authoring nodes, never an engine storage slot or ordinal;
- a node retains its ID across edits, moves, deterministic emission, save/load,
  text/visual switches and undo/redo;
- a clone gets new IDs; undo of deletion restores the old IDs; deleted IDs are
  not reused in that document;
- replacing text preserves an ID only when the importer can match the same node
  unambiguously by its source anchor and structural role.  Ambiguous matches get
  new IDs and a visible identity-change diagnostic;
- oriented topology stores a reference plus `reversed`; it never encodes
  orientation by negating an author ID;
- a successful apply records a separate ephemeral binding
  `(document_id, author_id) -> (session_id, model_generation, element_type,
  packed_engine_id)`.  Any reload/generation change invalidates the whole map.
  Refinement-created engine elements have no author ID unless explicitly imported
  into a new author document.

Document and source-file records also have AuthorIds.  Symbol references bind to
a declaration AuthorId when resolved and retain their spelling separately.  This
lets rename, shadowing and redefinition checks operate without confusing names
with identity.

## Model IR

`ModelDocument` contains, in source order:

```text
ModelDocument : Node {
  format_version, files: [SourceFile], root_file,
  representation: ModelSettings,
  declarations: [Declaration],
  geometry: {vertices, edges, facets, bodies},
  read_program: ProgramDocument?,
  opaque_regions: [OpaqueRegion], source_store, source_map
}
```

`ModelSettings` covers representation (string, soapfilm, simplex), surface and
space dimension, linear/quadratic/Lagrange order, periodic/symmetry data,
integration orders, metric, view/display defaults and typed physical/tolerance
settings.  It must not assume three coordinates.

`Declaration` is a closed union for parameters, typed extra attributes,
constraints, boundaries, named quantities, method instances, legacy energies,
method defaults, warning policy, macros, library/parameter-file references and
identity metadata.  Expressions are shared with the program IR.  Alias spelling
is retained by `SourceLink`; the semantic node uses the canonical kind.

Geometry records are:

```text
Vertex { source_label, coordinates: [Expr], properties, assignments }
Edge   { source_label, tail: AuthorId, head: AuthorId, wrap?, properties,
         assignments }
Facet  { source_label, boundary: [OrientedRef<Edge>], properties, assignments }
Body   { source_label, boundary: [OrientedRef<Facet>], properties, assignments }
```

Simplex and higher-order incidence is represented by an ordered incidence list
whose role and arity come from `ModelSettings`; it is not forced through a cube
or a three-dimensional mouse tool.  Facetedges are a derived, validated incidence
view rather than independent editable objects.  Source labels are preserved but
references use AuthorIds, so renumbering does not silently retarget topology.

### V02 storage and emission

The initial implementation is in `modeldocument.h/.cpp`. Author documents use
versioned UTF-8 JSON (`format_version: 1`) for structured persistence; UUIDs and
the `reversed` flag are separate JSON fields. Canonical `.fe` output is a derived
engine input and includes `@author` comments plus generated byte/line spans. The
V02 implementation deliberately began with only linear soap films. V04 adds
linear strings for vertex/edge construction without widening facet/body support.
It covers scalar
parameters, basic formula constraints and assignments, vertices, edges, oriented
facet loops, oriented closed body shells, target volume/density, `fixed` and
`no_refine`. The remaining properties and representations stay open in their
recorded later phases rather than being silently accepted.

### V03 source import foundation

`sourceimport.h/.cpp` implements the first concrete lossless association for the
V02 linear-soapfilm subset. `SourceDocument` owns the root file's exact bytes,
decoded UTF-8 observation, newline style and a token stream that includes comments
and whitespace. It imports settings, scalar parameters, formula constraints,
vertices, edges, oriented facets, bodies and the V02 basic properties, assigning
source links to the document, nodes and editable coordinate fields.

`#include` directives become explicit records with their spelling, source span
and a distinct referenced-file AuthorId. Import never opens, expands, executes or
rewrites the target. The `read` section and unsupported header/property suffixes
are byte-preserved `OpaqueRegion` records with coverage IDs and an explicit
"not visually editable" label; they do not count as converted syntax.

Text replacement always keeps the submitted bytes. Only a complete import with
no structural diagnostics replaces the last-valid `ModelDocument` and its maps.
An invalid replacement therefore exposes diagnostics while the last-valid
projection remains available read-only. The initial visual patch operation
replaces one unambiguous generation-current coordinate token and reparses the
whole candidate before committing; invalid buffers, stale links, ambiguous links
and multiline replacements are refused without changing source or IR. Saving
writes current bytes even when invalid. Located diagnostics resolve include-file
identity first and otherwise choose the smallest enclosing primary source link;
an invalid generation is never mapped through stale author spans.

This is deliberately an import adapter, not another Evolver parser. Expression
trees, read-program conversion, macros, advanced declarations and all opaque
coverage remain on V06-V12 and their continuation cards. The isolated real engine
continues to be the final acceptance authority for complete candidate source.

`validation.h/.cpp` writes canonical source to a private temporary directory and
starts a fresh bridge `Engine` with `-x`. It maps an engine diagnostic line to the
nearest preceding editable generated span (then the nearest smallest span) and
shuts the worker down at its first accepted ready boundary. It never receives or
calls the active simulation object.

Properties cover every element qualifier and scalar/vector/array extra attribute
listed in `coverage.csv`.  Boundary, constraint, quantity and method assignments
reference declaration AuthorIds.  Unknown or not-yet-converted syntax is an
`OpaqueRegion`, never a guessed property.

### V04 vertex and edge editing

`editordocument.h/.cpp` is the GUI-owned editing session for new documents. It
starts an empty linear string or soap-film document, or a small string-segment
or cube-wireframe template. Vertex placement may snap numeric values to a
declared grid. The coordinate table retains the user's exact expression text and
exposes every space dimension, including dimensions that cannot be placed on the
two-dimensional workplane. Edges connect stable vertex AuthorIds, never table
rows or engine IDs.

Each placement, committed coordinate cell, connection, or deletion is one
bounded history entry containing the complete model, canonical source bytes,
stable IDs, and author selection. New/template establishes a baseline. Buttons
and status use the explicit labels **Author Undo** and **Author Redo**; this
history has no engine pointer and never contains Apply, simulation commands,
checkpoints, or runtime state. The shared viewport switches to a separate X/Y
author overlay while retaining (but not mutating or reloading) the simulation.

### V05 facet, body, preview and apply tools

The editor turns an unordered selection of edges into one closed oriented loop
only when every selected vertex has incidence two and the traversal consumes the
whole selection. Facet reversal reverses loop order and every edge sign as one
author-history transaction. Numeric three-dimensional loops have a Newell normal
and centroid used only by the author overlay; expression-valued or degenerate
loops remain editable but have no invented numeric normal.

Body assembly requires every selected edge to occur in exactly two facets and
propagates facet signs over the connected shell. A conflict or disconnected/open
shell is refused with a reason. The explicit incidence path can retain a broken
loop or reversed body reference so the validity tables and red overlay identify
the owning facet/body before simulation. Basic target volume is exact expression
text and emits through the existing `volume` property.

Preview performs structural validation and then starts a disposable isolated
engine. Apply performs the same preview first, writes the exact generated source
to a private retained directory, and loads it through the ordinary active-engine
model route only after acceptance. Applying and later engine evolution/refinement
do not enter or rewrite author history. The author document merely records which
source bytes it last applied; runtime engine topology remains a different state.

### V06 visual expressions

`expression.h/.cpp` implements the shared expression tree. `Expr` nodes are
Hole, Number, String, Constant, Symbol, InternalVariable, Attribute, Unary,
Binary, Conditional, Call, Aggregate and Opaque; each has an AuthorId, its
canonical meaning and, separately, the source spelling (`and`, `mod`, `SIN`,
`vertex`/`vertices`). A Number keeps its exact lexeme and a lexer
classification (integer, real, hex, binary); nothing converts it to binary64.
The catalog lists the 22 unary and 7 binary lexer math functions with arity, the
operators with the `src/command.yac` precedence and associativity, built-in
attributes by element type, `pi`/`e`/`G`, the aggregates and a 17-variable subset
of the internal variables (V06a closes the rest).

The importer is a recognizer for this subset, not an evaluator. It follows the
yacc table exactly: `^` is left associative and binds tighter than unary minus
(`-2^2` is `-(2^2)`), comparisons are right associative and bind tighter than
`!`, and `?:` binds looser than `||`. In a command `=` is the comparison the
lexer returns as `EQ_`; in datafile values and constraint formulas it is the
lowest-precedence equation. Recognized families outside V06 (matrix operations,
`sizeof`/`is_defined`/`valid_*`, quantity members, indexed or relative
generators, user functions, arrays, backquotes, string builders) import as
Opaque nodes that keep their exact text and name the owning coverage row; they
are warnings, never guessed nodes. Invalid text is refused whole and leaves the
last valid tree unchanged.

Canonical emission inserts only the parentheses the grammar needs and keeps
every spelling; `listSafe` parenthesizes a value that would otherwise split a
whitespace-separated datafile list. Validation is guidance: holes, arity,
string operands, unknown symbols, attribute scope and element type, aggregate
and element references in datafile values, and a portability warning for a
`D` exponent (the lexer passes the lexeme to `atof`; measured in V06, Windows
reads `1.5D+2` as 150 and glibc as 1.5). The real engine remains the final
authority for acceptance and value.

`Builder` is the editing session for one expression: each gesture (replace,
literal, wrap in unary/binary/call/conditional/aggregate, clear, import) is one
entry in its own bounded history, like typing in a field before it is committed.
Committing a result to a parameter value (`EditorDocument::setParameter`) or a
body target volume is one author-history entry. Placing `print <expr>` in the
console input does not execute it. The action registry's `ParamSpec::Number`
schema uses the same parser and checker for syntax, arity and type messages.

### V07 constraints, boundaries and parameters

`ModelDocument` now holds `Boundary` records (label, parameter count k in
1..4 = MAXPARAM, one exact coordinate function per space dimension, convex,
nonwall), a `global` flag on constraints and `ElementProperties::boundary`. A
vertex on a boundary stores its k parameter values in `coordinates`, exactly as
the datafile states them; `vertexPosition()` states its point as the boundary
functions with `p1..pk` substituted, still unevaluated. JSON adds `boundaries`,
`global` and the element `boundary` reference; older documents read unchanged.

Validation imports each exact field as an expression tree in its own context:
parameter values see only earlier parameters, constraint formulas may use
`x1..xN` (or `x y z w`) up to the model dimension and one top-level `=`,
boundary functions may use only their own `p1..pk`, and no datafile value may
contain an equation, aggregate or element attribute. Those mistakes, a reserved
declaration name (coordinate, `p0..p9`, `pi`, `e`, `G`), a component count other
than N, a boundary vertex with the wrong number of values, and an element on
both a constraint and a boundary are errors. An undeclared name, an
over-constrained vertex and an edge on a boundary whose endpoints are not are
warnings; the engine decides them. Only errors block Preview, Apply and import.

`EditorDocument` declares, updates and removes constraints and boundaries,
commits one builder formula or component, assigns the selection on or off a
constraint, puts it on a boundary with parameter values, releases it (a vertex
keeps its point as the substituted expressions), and fixes/unfixes. Each is one
author-history entry, refused with the validation message when it would leave an
error on what it changes; removal is refused while anything still uses the
declaration.

Emission keeps one generated span per line and writes a boundary as a header
plus one line per coordinate function. `Emission::fields` adds zero-based field
spans: `value`, `formula`, `component_formula:i`, `coordinate:i`,
`boundary_parameter:i` and `properties`. The importer reads multi-line
`constraint` + `formula:` and `boundary N parameters k` + `x1:..xN:`
declarations, the element `boundary` property, `constraint(s)` label lists and
parenthesized values, and links the same roles to exact source bytes. Formula
text is taken from comment-free code. Energy and content integrands are opaque
regions owned by `data.constraints`/`data.boundaries` (card V07a).

### V08-01 quantities and method instances

`ModelDocument` holds named `MethodInstance` records (`method_instance`) and
`Quantity` records (role energy/fixed/conserved/info_only, fixed target,
modulus, tolerance, volconst, and methods). A quantity's method is an inline
instance, which the engine names `<quantity><n>_<method>`, or a reference to a
named instance with an optional `global_method` flag. An instance has a method
name, global, modulus, ignore_fixed, ignore_constraints, parameter_1,
k_vector_order and a scalar, vector or 2-form integrand of exact expression
text. `ElementProperties::quantities` lists the quantities and named instances
an element names. JSON adds `method_instances`, `quantities` and the element
`quantities` list as optional fields; `format_version` stays 1.

`methodcatalog.inc` is generated from `src/quantity.c` `basic_gen_methods[]` by
`generate_method_catalog.py`; `--check` compares it with the source, and the
V08-01 gate re-reads the source at run time. Validation checks each instance
against its catalog row and the model dimension as `read_instance_attr()` reads
it: a scalar integrand over x1..xN (x1..x2N for `SPEC_EXTRADIM`, context
`MethodIntegrand`), a vector q1..qN, a k-vector q1..q(N-k)N after
k_vector_order, a 2-form q1..qN(N-1)/2. The engine's datafile errors (unknown
method, missing or unexpected integrand, component counts, k-vector order,
fixed target, nonpositive tolerance) are errors; a quantity named on an element
none of its methods act on is a warning.

Emission writes named instances, then quantities: the head line carries the
settings and the first method, each further method starts its own line, and
each integrand is a line of its own with one `qK:` line per component. Field
spans: `name`, `role`, `target`, `modulus`, `tolerance`, `volconst`, and per
method `method:i:method`, `method:i:modulus`, `method:i:scalar_formula`,
`method:i:vector_formula:c`, `method:i:form_formula:c` (a named instance uses
the same roles without the `method:i:` prefix). Elements name a quantity by its
bare name and a named instance as `method NAME`; `quantity NAME` is imported but
not emitted, because the engine rejects it on vertex and facet lines. The
importer reads the same forms on the header or following lines and keeps a
declaration using `function`, `lagrange_multiplier` or `element_modulus` as an
opaque region owned by `data.quantities`/`data.methods` (card V08a).

### V08-02 representation, element order and integration

`ModelSettings` holds the representation (`string` or `soapfilm`;
`simplex` is refused until V08-04), the element order (`linear`, `quadratic`
or `lagrange` with `lagrangeOrder` 1..20) and the exact integer text of
`integral_order`, `integral_order_1d` and `integral_order_2d` (empty is the
engine default). JSON adds `lagrange_order`, the three integration orders and
an edge's `midpoint` as optional fields; `format_version` stays 1.

A quadratic datafile lists each edge's midpoint as a third vertex on the edge
line; a missing one is engine error 1131 (measured), although the manual calls
it optional. `Edge::midpoint` names an author vertex (a curved edge, or an
imported explicit midpoint). An edge without one gets a generated midpoint
vertex written after the author vertices, labelled from the largest numeric
vertex label upward in edge order, at `(tail + head)/2` per coordinate as exact
text, with the edge's `fixed` flag and level-set constraints, as
`linear_to_quad()` places it. `quadraticMidpoints()` lists both kinds and
`settingsDomain()` states the points per edge and facet. Validation refuses a
midpoint in a non-quadratic model, a midpoint that is an edge endpoint or is
shared, a quadratic boundary edge without an explicit midpoint, quadratic in
R^N>3 (1807), `lagrange_order` without `lagrange`, Lagrange order outside 1..20
(1799/3505), a Lagrange document with edges (card V08-02a) and a nonpositive or
non-integer integration order (the engine ignores those with warnings
1093-1098).

A string model's face is an area bounded by one or more edges and need not
close; its body is a set of faces (`fe/slidestr.fe`; `src/lexinit.c` errors
1158/1159 are soap-film only). The loop and closed-shell rules apply to soap
films only. Emission writes the representation before the order, because the
header's `lagrange_order` converts according to the representation already
read; the setting fields `representation`, `order`, `lagrange_order`,
`space_dimension` and each integration keyword are spans owned by the
document, and a generated midpoint's coordinates are `midpoint_coordinate:i`
spans owned by its edge. The importer reads `string`, `soapfilm`, `linear`,
`quadratic`, `lagrange`, `lagrange_order N` and the integration orders with the
same roles, an edge's third label in a quadratic model as its `midpoint`, and
keeps a Lagrange file's edge, facet and body lines as exact source owned by
`data.model_order` (card V08-02a).

### V08-03 periodic and symmetry models

`ModelSettings::periodic` is empty, `torus` or `torus_filled`; `periods` and
`displayPeriods` are empty (the engine's unit cell / no display cell) or N
rows of N exact expressions, row i being period vector a_i as `periods` lists
it; `symmetryGroup` is a name from `src/registry.c` `sym_register[]`, offered by
`symmetrycatalog.h` and reconciled with that file by `--verify-periodic`. The
globals a group's wrap function reads (`rotation_order`, `generator_power`,
`screw_height`, `screw_angle`, `quarter_turn_period`) are ordinary parameters.
`Edge::wrap` is one -1/0/+1 per axis (empty for no crossing); `Edge::wrapCode`
is a symmetry group's `wrap` value as exact text. JSON adds `periodic`,
`periods`, `display_periods`, `symmetry_group`, and an edge's `wrap` and
`wrap_code` as optional fields; `format_version` stays 1.

Emission writes the torus keyword and `symmetry_group "name"` after the
integration orders, then each matrix one vector per line (`period:i:j` and
`display_period:i:j` spans). A torus edge's `* + -` symbols follow its vertices
(and quadratic midpoint), one per axis with a `wrap:axis` span; a wrap code is
`wrap VALUE` (`wrap_code` span). A generated torus midpoint is halfway to the
wrapped head. The importer reads `torus`, `torus_filled`, `symmetry_group`,
`periods`/`torus_periods`/`display_periods` over any number of lines, wrap
symbols (`**` counts twice) and `wrap` codes with the same roles, and keeps
`#define` lines in any section as labelled source (`data.macros`).

Validation refuses a torus with a symmetry group, an unregistered group (1073),
a period matrix that is not N x N (3903/1670), a missing required group
parameter (4008), an odd `flip_rotate` order (1618), a wrap on a non-quotient
model (1133/1134), a wrong wrap count, a facet whose edge wraps do not cancel
and two edges with the same vertices and crossing. A wrap that does not join
the nearest copy of its head (|c_i + w_i| > 1/2 in period coordinates, plain
numbers only) is a warning. In a quotient model a body may list a facet twice
with opposite signs, and closure is checked as forward/backward edge-use
balance (decision D-070).

### V08-04 higher-dimensional coordinates and simplex incidence

`ModelSettings::representation` may be `simplex`, with
`ModelSettings::surfaceDimension` k (1..N; 2 for every other representation).
A simplex facet is `Facet::vertices`, its k + 1 vertices in datafile order,
and has no edge boundary; the order is its orientation, and an odd permutation
of it is the opposite facet. `simplexOrientationText()` states the sign of the
permutation that sorts the labels; `simplexContent()` and `bodyContent()` give
the advisory oriented content (cone from the origin, det / N!) when every
coordinate is a plain number and k = N - 1. JSON adds `surface_dimension` and a
facet's `vertices` as optional fields; `format_version` stays 1.

Emission writes `simplex_representation` (`representation` span) and
`surface_dimension k` after `space_dimension`, omits the edges section of a
simplex model, and writes each facet as its vertex labels with a `vertex:k`
span each. The importer reads `simplex_representation` and `surface_dimension`
in either order (without simplex, `surface_dimension 1` is a string model) and
a simplex facet line as ordered vertex labels with the same roles.

Validation refuses a surface dimension outside 1..N (1064) or above 2 without
simplex (1107), a simplex facet whose vertex count is not k + 1 (1153/1155), a
repeated or missing vertex, edges or a non-linear order or a torus/group in a
simplex model, vertex-list facets in any other representation, a simplex body
whose facets are not hypersurfaces (k != N - 1), and a simplex body whose
ridges do not cancel: removing vertex i of an oriented facet induces
(-1)^i times the permutation sign of the remaining labels, and every ridge's
induced signs must sum to zero. `EditorDocument::makeSimplexFacet()` keeps the
given order; Reverse facet swaps a simplex facet's first two vertices; and
`makeBody()` orients the selected simplex facets across shared ridges
(decision D-071). The engine reads too few vertices and a repeated vertex
without an error (measured), so these refusals are the only protection.

### V09 program IR and emitter

`ProgramDocument` (`programdocument.h`) is the first concrete program IR: an
AuthorId, the variables its assignments create and an ordered top-level block
of statements.  V09 statements are `Action` (registry `action_id` plus typed
argument values), `Assignment` (variable AuthorId, operator `:=`, `+=`, `-=`,
`*=` or `/=`, exact expression), `Print` (one exact expression) and `Printf`
(exact format text and one expression per conversion).  Order is execution
order; move, insert and delete change it only through Program history.

- **Variables** are records with AuthorIds.  An assignment binds its variable
  by ID, so rename rewrites every assignment and every symbol node that reads
  it.  A name the lexer resolves as something else (every entry of the
  `src/datafile.lex` keyword, toggle, color, internal-variable, math-function
  and constant tables, generated into `keywordcatalog.inc` by
  `generate_keyword_catalog.py --check`), a single letter (read as a
  single-letter command, engine error 3672) or a non-identifier is refused.
  Reading a program variable before an earlier block assigns it is an error
  (engine error 2381).  Other unknown names are warnings; the engine decides.
- **Operation blocks** are edited with the same `ActionForm` as the menus, in
  block mode: the button is "Use in block", it sends nothing, availability
  does not gate authoring and the bare-letter choice is hidden.  The emitted
  text is `Actions::preview` of the stored values.  `export.graphics_menu`
  (interactive prompts) and `startup.load` (replaces the model) are refused.
- **Emission** is canonical and deterministic.  A `.cmd` file starts with a
  two-line header naming the program AuthorId and a blank line.  Each block is
  one statement line with a trailing `// @author <id>` comment and one blank
  line.  The two lines are spans `statement` and `separator`, so block k owns
  lines 4+2(k-1) and 5+2(k-1).  Field spans are `action`, `argument:<id>`,
  `variable`, `operator`, `expression`, `format` and `value:i`.  The engine
  reports an error on the statement's line or, once it has read the newline,
  on the next one (measured for runtime and parse errors), so both land in
  the block.  A line outside every block maps to the nearest preceding block
  and is labelled approximate.
- **Read-section emission** appends the same block text to a datafile: after
  the datafile's own read commands when it has a `read` section, otherwise
  after a new `read` line.  Its spans carry datafile line numbers.
- **Execution** is always the whole program through Evolver.  Check writes the
  loaded datafile (or the Author model document) with the program as its read
  section and loads it in a disposable `-x` engine.  Run writes the `.cmd` to
  a private directory and sends the registry's `session.read` action to the
  active simulation.  The parser reports a syntax error as 2408 while the file
  is open and then its explanation (2381, ...) after it has closed the file,
  naming the outer input; in the same execution the explanation stays with
  the 2408 block.  A `-x` engine exits after the 2408.
- **Persistence** is UTF-8 JSON, `kind: "evolver-program"`,
  `format_version: 1`, with variables and `top_level` blocks.  An unknown
  version is refused.
- **Program Undo** is a bounded history (200 entries) separate from the model
  document's Author history, the console and the simulation.  Adding an
  assignment that creates a variable is one entry.

Out of scope for V09: compound blocks and repetition (V10), control flow and
selectors (V10), procedures, functions, locals and arrays (V11), and text
import of programs and read sections (V12).

### V12 program text round trip

`programsource.h/.cpp` implements the lossless layer for programs (D-075).

- **Import.** `importProgramText` lexes command text with every trivia token
  (whitespace, newlines, `//` and `/* */` comments, line splices) and reads
  it with the engine's measured boundaries: a newline ends a top-level
  command unless brackets are open, a procedure or function header is being
  read, or the line ends in an operator or control keyword; inside braces
  commands need `;`.  Every V09-V11 block kind is recognised, plus `Command`
  blocks (`name := { ... }`, `x :::= { ... }`) and their calls (`name`,
  `name N`).  Names bind through the validator's scopes; a later procedure
  or function definition of the same name is a redefinition of the same
  entity.  Registry actions import from any of their command forms and keep
  a bare-letter spelling.  Every expression keeps its exact bytes.
- **Opaque blocks.** Valid syntax without a block kind is an `Opaque` block
  with its exact text and coverage row (`opaqueCoverage`), whose card is
  `continuationCard` (V10a, V11a or V12a).  It is emitted unchanged and
  never counts as visual coverage.
- **Invalid text** (unclosed brackets, strings or comments; control
  statements without their keyword; the measured 2333, 2334, 2335 and 3988
  layouts) returns diagnostics and no document.  This is the
  `TEXT_INVALID` state: the text stays authoritative and the last valid
  program is shown read-only.
- **Syntax map.** Each block records its text, owned leading trivia (comment
  and blank lines above it; the file header up to the last blank line before
  the first block stays in place), terminator, same-line comment, field
  spans and inner-block regions.  The emission of imported text has one span
  per line (statement, else, close, separator) and field spans, so engine
  diagnostics map to blocks as they do for canonical emission.
- **Preserving emission.** `patchProgramText` writes a visual edit into the
  existing text: unchanged blocks keep their bytes, a changed field rewrites
  its span (a rename only its identifiers), inserted, moved and deleted
  blocks carry their comments, and a block whose shape changed is written
  canonically in place.  The result is re-imported and must equal the edited
  program; otherwise the edit falls back to the canonical emission and says
  so.  A program authored visually stays canonical; Format is an explicit
  history entry.
- **Identity.** `// @author` and `// @program` comments restore AuthorIds;
  with a hint document, identical structure keeps every block and entity id,
  and edited text keeps the ids of matching blocks.
- **Editor.** `ProgramEditor` history states hold the document and its text
  together; `importText` (one entry), `openText` (a baseline) and
  `formatText` are the text operations, and `source()`, `emission()` and
  `datafile()` feed Run, Check and export with the kept text.

Remaining datafile grammar is card V12b; unconverted program syntax is V12a.

### 21a model text, files and synchronization

The Author dock opens a datafile (Open .fe) or an author document (Open author
document) as the editable model and shows the model text in a pane with Apply
text, Discard text edits, Format, Reload from disk and Compare with disk
(D-079).  An opened datafile's text is kept exactly (`EditorDocument` state
`preserved`); a template, New empty or Format gives generated text.

- A widget edit of a field that the importer links to one token (roles
  `coordinate:k`, `boundary_parameter:k`, a parameter's `value`, a
  constraint's `formula`, a boundary's `component_formula:k`, a body's
  `volume`) rewrites only that token.  The patched text is imported again
  with the current model as the hint and must equal the edited model;
  otherwise the patch is not used.
- Any other edit of kept text regenerates the canonical text when the text
  has no source-only region.  With a source-only region the edit is refused
  with the reason (`takeRefusal()`), because the generated text would drop
  that source; a value the model itself rejects is refused as not valid.
  Structural patch ownership for kept datafile text belongs to card 21c.
- Open is the baseline entry of the Author history.  Apply text and Format
  are ordinary entries of the same bounded history as widget gestures;
  invalid text is refused, stays in the pane as typed and changes nothing.
  Saves wait until typed text is applied or discarded, as in the Program
  dock.
- The author document is `ModelDocument::toJson()` plus an optional
  `source` object (`encoding: base64`, `bytes`) holding kept text;
  `format_version` stays 1.  Opening it imports that text with the saved
  nodes as the label hint, so every AuthorId persists.  The model importer
  reads a trailing `// @author <uuid>` comment as its line's node ID (each ID
  once), so a generated .fe keeps its AuthorIds when opened again; a plain
  datafile carries none.
- The document remembers the bytes of the file it last opened or saved.  A
  change on disk is reported in the text state; Reload replaces the document
  (a new baseline, asking first when there are unsaved changes), Compare puts
  the file's text in the pane as typed text, and a save over the changed file
  asks first.
- Preview and Apply validate kept text as it is (`startDatafile`); an opened
  or saved file that is unchanged is applied from its own path.

## Program and expression IR

`ProgramDocument` owns ordered top-level statements and definition tabs.  Order
is semantic and is never inferred from drawing position or graph layout.

```text
ProgramDocument : Node { files, top_level: Block, definitions, source_store,
                         source_map, opaque_regions }
Block            : Node { statements: [Statement] }
Statement        := Action | Assignment | Declaration | If | While | DoWhile |
                    For | Foreach | Repeat | ElementOperation | Print |
                    FileOperation | Call | Return | Break | Continue | Abort |
                    Redirect | Pipe | Compound | OpaqueRegion
Definition       := Procedure | Function | SingleLetterRedefinition
```

An `Action` stores `action_id` as a foreign key to the accepted action registry,
plus typed argument values matching that action's parameter schema.  The emitter
uses the registry's Evolver spelling and submits it through the same executor as
the corresponding GUI action.  Syntax-only constructs (assignment, branching,
scope, definitions and expressions) are inventoried here rather than duplicated
as operational actions.

Scopes form an explicit parent tree.  Declarations have AuthorIds; references
record a resolved declaration ID when valid.  Procedure/function arguments,
locals, arrays, index expressions, permanent/global values and redefinitions keep
their actual Evolver binding and source order.  Side-effecting nodes carry an
effect classification for warnings and preview policy, but the GUI never executes
their semantics itself.  Backquoted commands, `exec`, shell/file operations, MPI
operations and extension calls remain ordered source operations.

Expressions are a typed tree with exact source spelling:

```text
Expr := Number | String | Color | SymbolRef | ElementRef | Attribute |
        Index | Unary | Binary | Conditional | Call | Aggregate |
        QuantityValue | ArrayValue | MatrixOperation | BackquotedCommand |
        OpaqueExpression
```

Number nodes retain the original lexeme and an engine-precision classification;
the GUI must not round through binary64 before emission.  Function nodes store
the lexer token/canonical name and arity.  Aggregates own an element generator,
optional binding and predicate.  Boolean/numeric/string/element/array types and
shape are checked for guidance, while the Evolver parser is the final authority.

## Sources, maps and losslessness

`SourceStore` retains each root/include/read file as exact bytes, its decoded
text, encoding/newline observations, a token stream including whitespace and
comments, and a recoverable concrete-syntax tree.  UTF-8 is the canonical
generated encoding.  Existing bytes are not normalized merely by opening,
switching view or validating.

```text
SourceLink {
  file_id: AuthorId
  byte_begin, byte_end: half-open offsets in the stored bytes
  token_begin, token_end: half-open stable token anchors
  role: primary | name | expression | property | trivia | generated
  generation: source revision at which offsets are valid
}
```

Line/column and Qt UTF-16 positions are derived views, not stored authority.
Diagnostics first use the engine's file/line information, then the closest
enclosing mapped span; ties choose the smallest primary span and are reported as
approximate.  One node may have several spans and one opaque region owns its full
contiguous span.  Maps are rebuilt atomically with a successful parse or visual
patch; stale generations are never used for navigation.

The lossless layer has two emission modes:

- **preserving emission** patches only the token spans owned by visually changed
  nodes.  Untouched bytes, comments, whitespace, aliases, numeric spellings,
  declaration order and opaque regions are copied byte-for-byte.  A patch that
  overlaps an unowned or ambiguous span is refused and offers a text edit.
- **canonical emission** is used for new documents or an explicit Format action.
  It has deterministic ordering/indentation and readable Evolver syntax.  Format
  is a visible, undoable whole-document change; it is never implicit on save.

Includes and `read` references are distinct source files with distinct IDs.  The
GUI does not inline, execute or rewrite them to discover their contents.  External
C extensions can be referenced and invoked, not synthesized.

## Text/visual state machine

```text
EMPTY/LOADED_VALID
  visual edit -> VALID_DIRTY (IR + source patch commit atomically)
  text edit   -> TEXT_PENDING -> VALID_DIRTY
                              -> TEXT_INVALID
                              -> VALID_WITH_OPAQUE

TEXT_INVALID retains edited text + diagnostics + LAST_VALID_IR
  further edit/undo -> TEXT_PENDING
  discard text      -> previous valid source/IR (explicit confirmation)

VALID_WITH_OPAQUE retains opaque bytes but those nodes do not count as visual
coverage.  Apply/Run is explicit and goes through disposable validation first.
```

Switching editor views never changes source, reloads a simulation or creates an
undo entry.  A valid supported text parse replaces the visual projection
atomically.  Invalid text stays authoritative in the text editor while visual
controls are read-only against `LAST_VALID_IR`; the UI never rewrites it back.
Valid but unsupported built-in syntax becomes a labeled opaque node and an open
coverage item.  Saving writes the current text, including invalid text, after the
usual warning; Apply/Run requires a valid whole document.

External file changes offer Reload, Keep or Compare.  Reload is an explicit
baseline replacement; there is no silent merge.  Importing a runtime dump creates
a new document and new AuthorIds after validation and does not claim to recreate
construction history.

## Author-document undo boundaries

Each document has one bounded `QUndoStack`-style history, separate from console
history, engine checkpoints and simulation state.

- one completed visual gesture, one committed field edit, one block move, or one
  multi-selection property application is one atomic entry;
- source edits use the text editor's normal typing coalescence.  Parse/reparse and
  diagnostic updates are derived work and add no entry;
- a visual edit's IR mutation and preserving source patch are one entry and undo
  restores both plus the same AuthorIds and selection;
- paste/import into the current document is one entry only after a complete valid
  conversion.  Open/New/Reload establish a named baseline and clear history;
- explicit Format is one whole-document entry.  Save and view switching are not
  entries.  Apply, Run, Stop, engine commands, checkpoint create/restore and
  external file effects are never put on the author undo stack;
- memory is bounded by entry count and retained bytes.  Dropping oldest entries is
  visible in history; it never changes the saved/dirty marker calculation.

A failed edit has no partial IR/source commit.  Undoing source into an invalid
revision is allowed and faithfully restores that text and its last-valid visual
fallback; Undo is not advertised as making executed source side effects reversible.

## Coverage and continuation policy

`coverage.csv` is the visual-authoring inventory.  `fixtures.csv` gives every row
a concrete fixture and expected evidence.  Operation blocks additionally use the
complete action inventory rather than copying it.  An `opaque` representation is
temporary and never changes a row to implemented.

The lexer tables in `src/datafile.lex`, grammar families in `src/command.yac`,
datafile readers in `src/lexinit.c`/`lexinit2.c`, manuals and both inventories were
reviewed for V01.  Large families are split into bounded cards V06a, V06b (added
by V06), V07a (added by V07), the V08 family cards V08-01..V08-04 (added by
V08) and V08-02a (added by V08-02), V08a-V08c,
V10a, V11a and V12a.  Their gates must close the rows they name or create smaller
numbered cards; they may not replace them with a generic raw-source block.

V14 (D-077) reviewed every row against the sample corpus and split the open
scope of those cards into numbered phase-21 cards `21a`-`21ac`.  The column
`continuation_card` names the card that closes each outstanding row (empty for
implemented and classified rows); `planning/gui/coverage-authoring.md` publishes
the denominator separately from the operational inventory.  Every source-only
region the importer keeps names a row of this file: an unconverted datafile
header line is labelled by its first word (`headerCoverage` in
`sourceimport.cpp`), falling back to `roundtrip.opaque`.

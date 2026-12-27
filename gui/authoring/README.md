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
attributes by element type, `pi`/`e`/`G`, the aggregates and the internal variables
(card 21f closed the table: all 104, see below).

The importer is a recognizer for this subset, not an evaluator. It follows the
yacc table exactly: `^` is left associative and binds tighter than unary minus
(`-2^2` is `-(2^2)`), comparisons are right associative and bind tighter than
`!`, and `?:` binds looser than `||`. In a command `=` is the comparison the
lexer returns as `EQ_`; in datafile values and constraint formulas it is the
lowest-precedence equation. Recognized families outside V06 (indexed or
relative generators, backquotes; quantity members and relative element paths
until card 21i; string builders until card 21h;
matrix operations, `sizeof`/`is_defined`/`valid_*` and `usrN` until card 21g,
user functions and arrays until V11) import as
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
engine default). JSON adds `lagrange_order`, the three integration orders,
an edge's `midpoint`, and Lagrange edge and facet `lagrange_points` as
optional fields; `format_version` stays 1.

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
(1799/3505), a Lagrange film facet with other than three edges and a nonpositive or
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
imports a Lagrange edge's interior point labels in tail-to-head order and
a film facet's complete `vertices` lattice list as author-vertex references.
When the widgets leave these lists empty, emission generates chord points,
shared facet-edge points and strict facet-interior points in the engine's
triangular lattice order. A kept linear file changing order gains the
generated vertex lines while retaining its read section.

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

21t1: `ModelSettings::torusDisplay` is empty (the engine default), `raw_cells`,
`clipped` or `connected`. The engine has these only as commands
(`src/evalmore.c`), so emission writes the mode as the first line after `read`
(`startup_display` span, `torus_display` field). The importer takes a first
read-section line that holds only one of these words (`clipped_cells` and
`connected_cells` are read as `clipped` and `connected`). A later mode command
stays in the program. In kept text, the patch adds, rewrites or removes only
that line. `connected` with no body is refused (engine warning 1234). `clipped`
without a torus or display periods warns (1254).

21t2: in kept text, a view matrix's color value is a field, and its
`swap_colors`/`color c` (link `view_transform_mode:k`) is added, changed or
dropped in front of the matrix. A change of kind or count replaces the
declaration's lines with the generated ones. `color` 0/black and 1/blue warn:
the engine stores them in its `SAME_COLOR`/`SWAP_COLORS` slots. A vertex
`double_axial_point` (named in doc/model.htm, not an engine keyword; warning
2105) is kept as exact text with guidance to use `axial_point`.

21u: `ModelSettings::metricView` (`MetricViewSettings`) holds the background
metric and the header's view and display defaults as exact text: `metricKind`
empty, `metric` (an N x N formula grid, `metric:i:j` fields) or
`conformal_metric` (one formula), `kleinMetric`, the (N+1) x (N+1)
`viewMatrix`, the N-value `displayOrigin`, up to 10 `clipCoeff` planes and one
`sliceCoeff` plane of at most N+1 values, `interpBdryParam`, `zoomVertex` (a
vertex label) and `zoomRadius`. JSON adds an optional `metric_view` object;
`format_version` stays 1. Emission writes them after the special normal
block, each value a field span (`view_matrix:i:j`, `display_origin:k`,
`clip_coeff:i:j`, `slice_coeff:k`, `zoom_vertex`, `zoom_radius`). The importer
reads `metric`/`view_matrix`/`display_origin` values over any number of lines
(a comment between rows is kept), `conformal_metric` with its formula on the
same or the next line, and `clip_coeff = {{..}}`/`slice_coeff = {..}` on one
line (a brace list over several lines stays source text). In kept text a
value is a field; a metric or view matrix that is added, removed or changes
kind replaces its keyword line through its last value line. Validation
refuses a mis-shaped grid (1072, 1861, 3861), more than 10 clip planes (2539),
metric with conformal_metric, klein_metric with either (the engine's Klein
branch ignores them) and a plain Klein vertex outside the unit ball (2087). A
`zoom_vertex` that names no vertex warns (warning 1640 at the zoom command).
`high_boundary`/`high_constraint` are refused (SYNTAX ERROR 1106): they are
read-only numbers the engine derives.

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

### 21v selectors and aggregates

`ElementSelector` gains facetedge generators and `Source::Path`: a chain of
`SelectorStep`s (element, optional index) that starts at an enclosing
foreach's element (`parent`, bound by AuthorId) or at `steps[0]`, which is
then indexed (`edge[e].vertex[2].edge`, `ff.vertex[k].facet`,
`edge[e].vertex[1]`).  Every step but the last is indexed; a last index
makes the generator one element (`single()`), which an element attribute
assignment needs.  `normalized()` turns a path the V10 forms express into
`Index` or `Relative`, so text and dock agree on one form.  JSON adds
`"source":"path"` and a `steps` array; field spans are `step:i` and
`step_index:i`, so a step index edit of kept text rewrites only its bytes.
`histogram`/`loghistogram` are `ElementVerb`s written
`histogram(<generator>, <value>)` with the value in `expression`; text the
`analysis.histogram` registry form reads stays that block (V13a), and the
dock stores such a histogram as that block.  `subelementProblem()` holds the
measured pair table (1214-1217, 1403-1410, 3755, 3914, and with a simplex
target 1402/1404/1405/1407/1408; `validate()` takes the model
representation).  The importer's kept-text scan stops at an `else` it did
not open, so `if a then kept(...) else b` keeps its else branch.

In expressions an `Aggregate` with `hasOrigin` runs through the subelements
of its last child, an `ElementRef` read outside the aggregate's scope
(`sum(ff.edges, length)`, `max(edge[1].vertex[2].facets, area)`), or over
that one element when `generator` is empty.  The Expression dock's Of named
element, Of element[index] and Through subelement act on a selected
aggregate.  The where-predicate membership tests `on_constraint`,
`hit_constraint`, `on_boundary`, `on_quantity` and `on_method_instance` are
`Special` nodes (argument, then with `hasOrigin` the element tested),
binding between the comparisons and `+` as the engine's precedence table
does; element types follow the measured 1272-1274 and a facetedge
`on_quantity` (which ends the CLI) is refused.  Measurements:
`planning/gui/validation/21v-selectors/engine-rules.txt`.

### 21w element mutations

`ElementAttributeInfo` now covers every `set_attrib`, `setattrib` and
`unsetattrib` keyword of `src/command.yac`, with the measured element types
for `set` (`elements`, `code`), `unset` (`unsetElements`, `unsetCode`,
`unsetValue` for constraint N and boundary N) and the assignment
`name.attr := value` (`assignElements`, `assignCode`), the number of indexes
(`x[2]`) and `setRefused` for a measured engine failure.
Point flags support set and unset on all five element types. Direct
assignment gives 3574. Any other name
that `extraAttributeName()` accepts is a user extra attribute.

- `Statement::attributeIndices` holds an array attribute's indexes, one
  exact expression each (`set vertex newx[2] 0`, `vv.newx[1] := x`,
  `ff.split_bonnet[1][k][2] := ...`); JSON `attribute_indices`, field spans
  `attribute_index:i`.
- A set, unset or element operation may act on the enclosing element itself
  (`Source::Bound`: `set ff color red`, `fix ff`); a named element may come
  before an extra attribute (`set edge ee key min(ee.vertex, key)`: the first
  name is the attribute when the rest reads as its value); the dotted form
  `set ff.attr value` reads as the plain form.
- `set/unset ... quantity q` and `... method_instance m` keep the name in
  `callee`; the bare form `set facet q` is `spelling` "bare" (the engine's
  token decides which kind; a bare extra attribute name is 3988/2532).
- `Kind::FixNamed` is fix/unfix of a named quantity or optimizing parameter
  (`verb`, name in `callee`); a method instance is ERROR 2398.
- New element operations: show_expr, pop_edge_to_tri, pop_tri_to_edge,
  pop_quad_to_quad, t1_edgeswap (string model only: `ElementVerbInfo::model`,
  3910), raw_vertex_average and rawest_vertex_average.  `show element_gen`
  is refused (`refusedElementVerb()`): it enters the graphics prompt, which
  reads the program's next line; kept text of it is `program.action_blocks`.
- The validator reads a program's own `define <type> attribute` lines and,
  when the engine publishes them, the model's extra attributes for the
  measured 1479/3678 element errors; set of an indexed extra attribute with
  a where clause is refused (the CLI exits, measured).
- `new_vertex(...)`, `new_edge(t, h)`, `new_facet(...)` and `new_body` are
  `Special` nodes (`creationFunctions()`), commands only, with the measured
  2217/2387-2390/2333 forms; the Expression dock's `create` entries build
  them with the selection as the first operand.
- `list topinfo`, `list procedures` and the other whole-model reports are
  registry reports (analysis.element_lists, analysis.info_queries); their
  kept text is labelled `program.action_blocks`.

Measurements: `planning/gui/validation/21w-elementops/engine-rules.txt` on
`probe.fe` (fe/cube.fe with a constraint, a boundary, extra attributes, a
quantity, a method instance and an optimizing parameter).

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

### 21b identity and runtime binding

- **Blocks that share a line.**  A for loop's initializer and increment sit
  on its header line, so the canonical emission writes their AuthorIds on the
  header's comment: `// @author <for> init <uuid> step <uuid>`.  The importer
  reads both forms; a program saved before 21b keeps 16 of the V14 program's
  18 ids and Format writes the new form.  A `} else {` line carries its `if`'s
  own id and needs nothing more.
- **Ambiguous re-imports.**  With a hint document, blocks between two
  content-equal matches pair by kind only when both sides hold the same number
  of blocks of that kind; otherwise which block is which is ambiguous, and
  they get new AuthorIds.  A `// @author` id that another block or node
  already took is never reused.  Both are reported as `identity_changed`
  (a program import warning; `SourceDocument::identityChange()` for model
  text, which stays valid), and the Program and Author docks name the blocks
  or nodes that changed.
- **Runtime binding** (`gui/authorbinding.cpp`).  After Apply the shell reads
  the loaded model's `element_page`s (protocol phase 12) behind the
  selection's own queries and binds each author vertex, edge, facet and body
  to the engine elements whose `original` is its datafile number:
  `(document, AuthorId) -> [(model_generation, type, packed ID)]`.  The
  original's own ordinal follows from `original - id + ordinal`, so no mask
  is decoded, and the load's renumbering does not matter.  One author facet
  of more than three edges names several engine facets: the load splits it
  into triangles around a new centre vertex, and each triangle keeps its
  `original`; the centre vertex and the new edges have no original and are
  bound to nothing.  The map is checked against the engine's structure
  (every bound edge joins the engine vertices of its author tail and head;
  a facet's engine triangles have exactly its author vertices plus unbound
  ones), and a mismatch leaves it invalid with the first difference.
- One selected author element selects and highlights the first engine
  element bound to it, with the binding-time fingerprint, so a replaced slot
  is caught on re-confirmation and invalidates the map.  A reload (new
  generation), a change in element counts or mesh operation counters
  (`r`, delete, pop, equiangulation, ...) and a restarted engine invalidate
  the whole map; the dock's binding line says why and Apply binds again.
  Elements the engine makes later never get an AuthorId.

### 21c datafile lexical round trip and patch ownership

- **Lexer rules the importer follows** (each measured against the native
  CLI; see `planning/gui/validation/21c-lexical/checks.txt`).  A backslash
  that ends a line's code, with or without trailing spaces, splices the next
  physical line into it, in LF and CRLF files; one ending a `//` comment
  splices nothing; one inside a line is refused as the engine refuses it
  (error 3659).  The lexer reads newlines as whitespace and `lexinit.c`
  starts an element at a line's leading integer, so a line in an element
  section that does not start with an integer, a section keyword or `#`
  continues the element above it (a `fixed` on its own line, even after a
  comment line), and a header line whose expression is incomplete (an open
  parenthesis or a trailing operator) continues on the next code line.
  Commas outside parentheses are whitespace.  Keywords and declaration
  names (constraints, boundaries, quantities, parameters) ignore case.
  `doc/syntax.htm#whitespace` also lists semicolons, but `2  1.0; 0.0; 0.25`
  reads as (1, 0, 0), so a semicolon is not whitespace and the value is
  refused rather than guessed.  Joined lines keep their bytes; only the
  joined code reads them as spaces.
- **Open bodies.**  A body edge used by only one of its facets is an
  `open_body` warning, not an orientation error: the engine accepts it and
  computes the volume from the listed facets (fe/mound.fe's drop is open on
  the plane z = 0).  An edge used twice the same way, or more than twice, is
  still `invalid_body_orientation`.
- **Preserving patches** (`SourceDocument::patchModel`).  Every Author and
  Declarations edit of kept text becomes the smallest byte change that
  imports as exactly the edited model:
  1. a linked field (parameter value, constraint formula, boundary
     component, vertex coordinate or boundary parameter, body volume, method
     integrand) is rewritten by its differing middle bytes only;
  2. an element or declaration whose first line changes is patched word by
     word against the canonical emission: the file's words are matched to
     the old node's canonical words (keyword and value units such as
     `boundary 1` or `density 0`, case ignored, properties in any order),
     the canonical old and new words are diffed, and only the matched words
     are deleted (with the whitespace before them) or new words inserted
     after the nearest kept word.  Words the model does not convert (mound's
     `density 0` on facet 7) are never touched, and the line's label
     spelling, spacing and comments stay;
  3. a removed node takes its lines, the code lines that continue it (a
     constraint's `formula:` and `energy:` lines) and the comment lines
     directly above it; a section header's comments and a file's opening
     comments are not a node's;
  4. an inserted node is written after its previous sibling, else before its
     next sibling, else into its section, which is created before the next
     section or `read` when missing; a first declaration of its kind goes
     after the last declaration of an earlier kind, else before the first
     section.  Inserted lines carry `// @author` comments only when the
     text already uses them, and use the text's newline.
  The result is imported again and must equal the edited model, or nothing
  changes.  Not patched (refused with the reason while the text keeps a
  source-only region, regenerated otherwise): model settings, a reordering,
  a change on a continuation line of a multi-line declaration.
- **Labels.**  A new element takes one more than the largest numeric label
  of its kind, so a file with gaps (mound's faces 1-5 and 7) or a deletion
  never repeats a label.
- **Expression spans with file links.**  `Builder::importText` records the
  text of each imported node; `Builder::preservingSource()` writes a node
  equal to an imported one as its imported text and changed nodes
  canonically around it.  The Declarations dock's Constraint/Component **To
  builder** sends a field to the builder, **From builder** writes it back, and
  the field patch then changes only the edited subexpression's bytes.

### 21d datafile spelling aliases

- **One table** (`datafileKeywordAliases()` in `sourceimport.cpp`) lists
  every `datafile_keywords[]` token of `src/datafile.lex` that has more than
  one spelling, with the canonical spelling the emission writes, its
  coverage row and its meaning: vertex/vertices, edge/edges,
  face/faces/facet/facets, body/bodies, the facet_edge spellings,
  boundary/boundaries, constraint/constraints, formula/function,
  parameter/parameters, area_fixed/fixed_area, no_display/nodisplay,
  scale/pscale, density/tension, optimizing_parameter/optimising_parameter,
  integral_order(_1d/_2d)/integration_order(_1d/_2d) and the legacy energy
  names (approx_curvature, squared_curvature, squared_gaussian_curvature).
  gap_constant/spring_constant are two tokens with one case in
  `src/lexinit.c`.  `--verify-aliases` checks the table against the lexer
  table, so a new lexer spelling without a row fails the gate.
- **Canonical comparison.**  `canonicalKeyword()` lower-cases a word and
  replaces an alias with its canonical spelling.  The importer, the patcher's
  word units, the section finder and the settings groups compare keywords
  through it; the text keeps its spelling, so a patch never rewrites an
  alias.  A colon is whitespace to the datafile lexer: `vertices:` and
  `faces:` open their sections, and `formula`/`function` and the integrand
  keywords take their value with or without a colon (measured equal).
- **Shown in the editor.**  `SourceDocument::aliasSpellings()` links each
  alias occurrence (before `read`) to its bytes with its canonical keyword
  and meaning; the Author dock's text state names each spelling and its
  meaning next to the Datafile manual button.
- **Manual-only synonyms.**  doc/datafile.htm also calls `EQUATION` a
  synonym of `FORMULA` and `sqgauss` one of `squared_gaussian_curvature`;
  the datafile lexer knows neither (CLI errors 1691 and 1106), and the
  importer refuses both.
- **Bodies.**  A soap film body may list fewer than four facets when
  constraint content integrals close it (fe/sphere.fe's liquid lists one);
  the importer and the model follow the engine and give the `open_body`
  warning.  The Author dock's Make body still asks for four.

### 21e datafile macros and startup files

- **Macro records.**  Each `#define NAME replacement` is a
  `MacroDefinition` of the `SourceDocument` (name, replacement as the lexer
  records it, byte links of the line, name and replacement), not a
  source-only region.  The importer does not expand: a converted field keeps
  the macro name, and every identifier token that names an earlier
  definition is a `MacroUse` with its expansion.  The rules were measured on
  the CLI: only lowercase `#define` written as one word defines a macro
  (`#DEFINE`, the manual's spelling, and `# define` are error 3681); names
  are case-sensitive; the latest earlier definition wins; a replacement is
  rescanned at the use with the definitions in force there; a backslash
  continues it and `//` ends it; uses in the read section expand only with
  `keep_macros`.  A macro that expands to itself never finishes in the CLI
  and is refused (`macro_recursive`).
- **Editing.**  The Author dock lists each macro with its replacement, the
  lines and owners of its uses and what a use reads as.
  `EditorDocument::setMacroBody()` rewrites only the replacement bytes (one
  Author entry; the text must import again).  A validation warning about a
  name the model does not declare becomes `macro_binding` when the name is a
  macro used in that node's text, saying its replacement and line.
- **Kept source.**  `SourceDocument::keptSource()` names what the canonical
  emission cannot write back: macros, a read section, `#include` lines.
  While it is not empty, Format and a structural edit that cannot be
  patched are refused, as they are for source-only regions.  The patcher
  treats macro lines and converted setting lines as units of their own.
- **Read section.**  `readSection()` records where the read program starts;
  the Program dock imports its contents.  It is not a source-only region
  of the model.
- **Startup files.**  `keep_macros`, `keep_originals` and `load_library`
  lines are `ModelSettings` (`keepMacros`, `keepOriginals`,
  `loadLibraries`; one header line each, patched as settings).
  `parameter NAME parameter_file "FILE"` is `Parameter::valueFile` (empty
  `value`).  `resolveEngineFile()` finds a file as the engine would
  (`path_open()`: as given from the working directory, EVOLVERPATH, then the
  same with `.fe`; `load_library()`: the name, then EVOLVERPATH) or says why
  not.  Preview/Apply refuse a model with a `load_library` unless the engine
  reports a `dynamic_libraries` capability (this build does not; CLI error
  2204, preview engine error 5904 because it runs with `--data-only`), and a `parameter_file` the engine would not find (CLI error 1356).
  JSON adds optional `keep_macros`, `keep_originals`, `load_libraries` and
  a parameter's `value_file`; `format_version` stays 1.

### 21f internal variables, constants and named colors

- **Internal variables.**  `Expressions::internalVariables()` is the whole
  `src/datafile.lex` `internal_variables` table (104 rows, lexer order).
  Each row has a `mutability` measured on the CLI (`print name`, then
  `name := name`): `read_only` (SYNTAX ERROR 1414), `read_write`, or
  `set_only` for gap_constant/spring_constant, which lex as the
  GAP_CONSTANT setting token and cannot be read (ERROR 2385).  corona_state
  has the guard `MPI_EVOLVER` (ERROR 1208 in this build).  An alias
  (eigenpos, integration_order*, spring_constant) is an InternalVariable
  node of its canonical variable with the spelling kept.  Measured warnings
  (1413 for integral_order, 2429 for scrollbuffersize on Windows) and
  volatile values (random, clock, cpu_counter, memory_*) are noted.  Each
  row names its doc anchor.
- **Colors.**  `Expressions::colors()` is `colornames` with the integer
  `src/extern.h` gives each name; a color name imports as a Constant node
  of its canonical name (gray/grey are lightgray 7, transparent is clear
  -1) with the spelling kept, and `describe()` shows `[color N]`.
- **Programs.**  An assignment to an internal variable is an Assignment
  statement with `internal` set (JSON `internal`) instead of a bound
  variable.  The validator refuses a read-only target with the engine's
  1414 text and a guarded one with 1208; an assignment the action registry
  names (scale_limit := v, ...) still imports as that action.
- **UI.**  The builder picker lists every internal variable with its
  mutability and every color with a swatch and its integer; its Manual
  button opens the entry's local doc anchor.  The Program dock's variable
  list offers the internal variables after the program's own.

### 21g matrix and special expression functions

- **Nodes.**  `Kind::Special` is one built-in function of
  `Expressions::specialFunctions()` (the lexer rows and `src/command.yac`
  tokens of matrix_inverse, matrix_determinant, dot_product, sizeof,
  is_defined, valid_element, valid_constraint, valid_boundary and
  matrix_multiply) or a `usrN` user function; `Kind::ArrayName` is a whole
  array as its operand (the grammar's `arraylvalue`) and is an error
  anywhere else.  Keyword spelling is kept (any case); valid_element keeps
  its element word in `generator` and the canonical type in `element`.
  dot_product accepts only arrays on each side, so the importer reads it as
  a primary (`-a dot_product b` is -(a.b), measured); it is emitted with the
  precedence of `*`.  An element array attribute operand (`vertex[1].vat`)
  stays labelled for `expr.attributes`.
- **Checks** cite measured engine errors: array dimensions (3219
  determinant, 3870/3871 inverse, 3329 dot product), sizeof of a number
  3816, is_defined without a string 3814, usr0 1448.  matrix_inverse
  returns 1, or 0 for a singular matrix.  User functions are this build's
  `src/userfunc.c` table (`userFunctions()`: usr1, usr2), lower-case only;
  usr3 and above are refused as past the table, and usr1/usr2 are allowed
  only in constraint formulas and method integrands because the CLI
  crashes evaluating them anywhere else.
- **Programs.**  `matrix_multiply(A, B, C)` is a command, so it is a Call
  statement with `verb` "builtin" (JSON `verb`) whose values are whole
  array names; the validator checks each is an array defined earlier,
  C differs from A and B (3866, 3867) and the dimensions (3869).
- **UI.**  The picker lists the special functions, the user functions (with
  their formulas) and a "whole array" entry per array in scope, each with a
  Manual link; valid_element takes the element type from the element
  choice, and "Set as text" places the literal field as a quoted string.
  The Program dock's call target list has the built-in matrix_multiply.

### 21h string expressions

- **Nodes.**  Every `stringexpr` form of `src/command.yac` is typed.  A
  quoted literal stays `Kind::String`; `Kind::StringExpr` is one of
  `Expressions::stringForms()`: `concat` (adjacent literals, which the lexer
  joins; its children are the literals), `sprintf` (children: the format,
  then the values), and the keywords date_and_time, datafilename,
  warning_messages, transform_expr and evolver_version (spelling kept).  `Kind::StringVariable`
  is a variable that holds a text; the parser makes one for a name in
  `Context::strings`.  The program validator and `ProgramDocument::
  stringVariables()` track which globals hold a text in parse order (`:=`
  of a text makes one, assigning a number gives 6002 and keeps the text) and add the engine's
  published string symbols.
- **Grammar as measured.**  sprintf's format is any string expression and is
  never parenthesized (`sprintf("%d", 3)` is ERROR 3894); its value list is
  right-recursive, so the importer gives an sprintf every value after it.
  A text is never in parentheses (2401), in a conditional (3824) or beside an
  operator or comparison (2333).  The tokenizer ends a literal at the first
  quote not preceded by a backslash, as the lexer does.
- **Checks.**  `formatConversions()` reads a fixed format as
  `src/evalmore.c` does (`%%` is a percent sign; `%` runs to the first
  letter; `%0.0s`/`%.0s` are dropped).  For fixed formats with arguments,
  count mismatches give 1926 for sprintf, 1933 for printf and 1934 for
  errprintf. All string expressions work with `%s` in text output. A number
  passed to `%s` gives 3111. Use `%c` for a character code.  A numeric conversion of
  a text and an unrecognized conversion (`%i`, `%ld`) are refused
  although the engine prints a wrong value without an error.  A computed
  format is a warning: the engine checks it when it runs.  In programs, a
  text assigned to a numeric variable gives 6003 and preserves the value.
  The reverse gives 6002 and `+=` with text gives 3988.
- **UI.**  The picker lists the seven string forms and the string variables in
  scope, each with a Manual link.  "Set as text" quotes the literal field
  (`\q` for a quote, `\\` for a backslash; a text ending in a backslash is
  refused); sprintf takes the selection as its format and adds one empty
  value per conversion of a fixed format; "Add value" appends a value to the
  selected sprintf or joined texts.  The GUI never formats: the engine
  prints every text.  print/printf blocks stay `program.io` (21z); a printf
  whose sprintf value is followed by other values stays a labelled block.

### 21i quantity values and attribute references

- **Nodes.**  `Kind::QuantityValue` is `name.attribute` of a named quantity,
  a method instance or a variable, or `total name` (`generator` keeps the
  `total` spelling); the attributes are `Expressions::quantityAttributes()`,
  checked against the grammar's `QUANTITY_NAME_ '.'`, `METHOD_NAME_ '.'` and
  `IDENT_ '.'` rules.  `Kind::ElementRef` is
  one element as the grammar's `single` names it: an element name, a
  `type[index]` or a subelement `parent.type[index]`; an attribute of a
  subelement has the ElementRef as its child (`ff.x` and `vertex[1].x` keep
  their V06/V10 forms).  `Kind::IndexedAttribute` is an attribute with its
  indexes (`x[2]`, `vv.newx[1]`, `edge[1].ebox[2][1]`).  The grammar's
  dotless paths (`edge[1] vertex[2] id`, `ff area`) import as the same nodes;
  canonical text writes the dots.
- **Catalog.**  `attributes()` is every `getattrib` rule with its lexer
  spellings plus the predefined array extras (vertexnormal, the constraint
  lists, __force, __velocity), each with the element types the CLI accepts
  (measured for all five types), the engine error for the others, its index
  count and a manual anchor.  `sq_mean_curvature` is not an
  attribute (3458); the lexer word is `sqcurve`.  `subelementIndexProblem()`
  is `src/yexparse.c` INDEXED_SUBTYPE_ (1418-1423).
- **Names.**  `Context::quantities`, `methodInstances` and `extraAttributes`
  come from the Author model (its quantities, named instances and `define
  ... attribute` lines, `extraAttributesIn()`), the program's text and the
  engine's published quantities.  A known quantity or instance name inside
  an element scope is the element's own share; a name the builder does not
  know is a warning, and the engine checks it.
- **Checks (measured).**  Quantity 3819, instance 3907, variable 3817,
  `total` of an instance 2385, a quantity name alone 1896; `.value` in a
  datafile value ends the CLI and in a constraint formula never finishes, so
  both are refused; `total` is not a datafile word (2381).  Index counts
  above the array rank give 1909, a scalar's index 1498, a coordinate's one index 2568, index 0 2238,
  a subelement index 0 2229, a facet's third body 1287, an array in a scalar
  addition 1922, a generator such as `vertex[1].edges` as a value 3574, an
  element name out of scope 2381.  An indexed extra attribute with no element
  is refused: the engine silently reads element 1.  `midv` warns that it
  needs the quadratic model (2066).
- **UI.**  The picker lists every attribute with its elements, each known
  extra attribute, quantity and instance (as an element's share, `name.attr`
  and `total name`) and each variable's pdelta/pscale/fixed/p_force/p_velocity, with Manual
  links.  The Element path row gives the selected attribute an element
  without syntax: Of named element (the names in scope), Of element[index],
  Through subelement (adds `.type[ ]`), Add attribute index.  The builder's
  element names are the Program dock's at the insertion point
  (`ProgramPanel::builderScopes()`, including the form's own foreach or set
  element for its where condition), and the program check uses them too.
- **Program text.**  `ProgramDocument::expressionFields()` lists each
  expression field with its element scopes; `--verify-acceptance` now tallies
  expression nodes that way (before 21i, `name.attr` of an enclosing foreach
  was parsed out of scope and counted as a quantity value).

### 21m extra attribute declarations

- **Declarations.**  `ModelDocument::attributes` holds each `define
  <element> attribute NAME TYPE[n]...` as an `ExtraAttribute` (element,
  name, one of the nine numeric datatypes, integer sizes). The importer resolves supported constant expressions, including
  earlier parameters, and truncates toward zero before checking the sign.
  Canonical output uses resolved sizes. A name the
  datafile reader cannot take is refused with its engine error: the
  datafile keywords come from `datafilekeywords.inc`, generated with
  `keywordcatalog.inc` by `generate_keyword_catalog.py` (`--check` compares
  both with `src/datafile.lex`).  The `function` form is refused, as this
  engine refuses it in a datafile (2099).
- **Values.**  `ElementProperties::extras` and `Body::extras` hold each
  initializer as written (`AttributeValue`), linked as `extra:<id>`.
  `parseAttributeInitializer()` reads it with the reader's rules and
  `attributeInitializerText()` writes the Author dock grid's entries as
  nested braces.
- **Patches.**  An attribute is a patch kind written above every other
  declaration; a value is a linked field or a word unit inserted with its
  own bytes; consecutive constraint units in a kept line are one list, so
  `constraint 1,2` matches the emission's `constraint 1  constraint 2`.

### 21n parameters, tolerances and warning controls

- **Parameters.**  `Parameter::optimizing`, `delta` and `scale` hold
  optimizing_parameter, pdelta and pscale; empty `delta`/`scale` are the
  engine defaults and are not emitted.  pdelta and pscale values are linked
  fields (`delta`, `scale`).
- **Tolerances.**  `ModelSettings::constraintTolerance` and `scaleLimit`
  are written after the parameters (their values may read one); a new line
  in kept text goes after the last parameter line.
- **Warning lines.**  `ModelDocument::warningControls` holds each
  suppress_warning / unsuppress_warning line in order (a patch kind above
  every declaration); `suppressedWarnings()` replays the engine's list.

### 21o evolution settings

- **Model.**  `ModelSettings::evolution` (`EvolutionSettings`) holds the
  six header toggles, the autochop length, the diffusion coefficient and
  the scale as constant expressions (empty = absent; the scale's default
  is 0.1) and `scaleFixed`.  Links: each toggle's keyword, the values
  (`autochop`, `diffusion`, `scale`) and the `fixed` word (`scale_fixed`).
- **Order.**  The emission writes them after the parameters and
  tolerances, scale last.  A scale line directly after a parameter is that
  parameter's pscale in the engine, so `scaleLeadsHeader()` writes a lone
  scale that reads no parameter above the parameters and
  `scaleFollowsParameter()` refuses one that reads a parameter.  In kept
  text a new line goes before the first later setting line, else after the
  last parameter or setting line, else at the end of the header.
- **Refused.**  A missing value, a repeated line, two settings on a line,
  `fixed` on its own line, scale directly after a parameter, a value that
  reads a parameter declared below it, and `conj_grad` (no header keyword).

### 21p named quantity and method closure

- **Catalog.**  `methodcatalog.inc` has two more generated columns: whether
  a row's gradient and Hessian are real functions (`null_q_grad` /
  `null_q_hess` or NULL mean none).  `MethodInfo::gradient`/`hessian` hold
  them.  `methodNotes()` is a measured table for the knot, curvature and
  elastic families (74 methods): the engine error in a string model (the
  method needs 2-D facets, or the soapfilm representation), the error
  outside the linear model (`M 2`), the facet or edge extra attributes the
  init looks up (with sizes and errors) and ackerman's largest dimension.
- **Model.**  `Quantity::function` (a compound quantity, no method list),
  `Quantity::lagrangeMultiplier`, `MethodInstance::elementModulus` (an
  attribute name), `ModelSettings::lengthMethodName`, `areaMethodName`,
  `volumeMethodName` and `hessianNormal` (c1..cN).  Links: `function`,
  `lagrange_multiplier`, `[method:i:]element_modulus`, each method name
  inside its quotes, `hessian_normal` (the keyword) and
  `hessian_normal_formula:k`.
- **Checks.**  A function is parsed in the `QuantityFunction` context: no
  coordinates, the values of method instances and of quantities declared
  above.  A method without a gradient is refused in an energy, fixed or
  conserved quantity (error 1578 at the first iteration).  element_modulus
  names a real scalar attribute of the method's element, declared above.
  A default method name is a compiled method or instance name of the
  element the default sums over.  The special normal has exactly N
  components.
- **Order.**  The function ends the quantity's head line.  The method names
  follow symmetric_content in the header; the special normal block follows
  the evolution settings, since its expressions may read parameters.  Kept
  text patches the function, lagrange_multiplier, element_modulus and
  normal components as fields and a method name line as words.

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

### 21y definitions and command lifetime

The Program dock has procedure and function prototype kinds. They use the same
name, type and parameter fields as body definitions and emit a semicolon in
place of the body. The importer keeps them as typed blocks with AuthorIds;
the validator refuses a direct call after a prototype and before its body
(engine error 2622). A later body shares the callable entity. The editor's
Manual control opens the procedure or function section of `doc/commands.htm`.

An ordinary command `name := { ... }` is cleared by `load`; a permanent command
`name ::= { ... }` survives it. A single-letter `x :::= { ... }` override is
also cleared. The dock offers a permanent command kind and shows this rule by
the kind chooser. Its Manual control opens `doc/commands.htm#permload`; the
single-letter form opens `doc/single.htm#redefinition`. Engine-published
zero-argument procedures and macros have the same symbol shape, so the call
picker offers both `name()` and bare `name` and Check lets the engine decide.

### 21z output and flow control

`errprintf` and `binary_printf` are printf blocks with a `verb`; the importer
keeps the spelling and the Program dock offers both as kinds. printf and
errprintf conversions get the sprintf checks of the 21h string expressions
(one `src/evalmore.c` routine formats all three), reported as the block's
`format_*` diagnostics; binary_printf conversions are checked as its own loop
reads them (`%c`, `%d`/`%ld`, `%f`/`%lf`, `%s`; engine errors 3212 and 5624).
A printf whose sprintf value takes the rest of the list is one typed value.

A print may use leading indexes for a slice. Scalar reads and indexed writes
require the declared rank. The checker compares literal indexes with fixed
bounds and checks direct named array products against the destination and
contracted dimensions. The engine resolves dynamic sizes. Direct products
can overwrite an operand. The separate matrix_multiply alias checks still apply.

A print or printf block may redirect its output: `redirect` is `>>`, `>>>`
or `|` and `target` the exact string expression after it. The dock writes a
file or command named as plain text as a quoted literal, or takes a string
expression from the builder. errprintf is not redirected (the file stays
empty) and a pipe runs a shell command; both are warnings. Redirection of any
other command is typed by 21aa; a second redirection stays kept text on
`program.files`.

`eprint` is a unary Expression node that binds tighter than every operator.
It prints and passes on its numeric operand. The checker keeps it out of
datafile expressions. Loop tests, repeat counts and redirected prints take it
since the engine keeps its stack there (FIX-413).

`abort` and `quit` (spelled quit, exit or bye) are flow blocks. The dock states
the measured effect: abort ends the whole run with ERROR 3234, mapped to the
block, and keeps the model; quit drops the model (the engine waits at
NO_MODEL, the CLI exits), and the check warns. The measurements are in
`planning/gui/validation/21z-output/engine-rules.txt`.

### 21aa files, dynamic commands and action blocks

File blocks (`Kind::File`) hold read, load, permload, addload, dump, logfile
and keylogfile (a file, or `off`/`on` in `spelling`), system, chdir,
postscript, ooglfile, binary_off_file and shell, with the file, directory or
command text in `expression` as an exact string expression; `target` stays
the redirection's. exec (`Kind::Exec`) holds its command text the same way.
The dock names the argument as plain text (written as a quoted literal) or
takes a string expression from the builder. A redirection (`>>`, `>>>`, `|`)
now follows any simple command and a braced block's closing brace.

Whole-model reports are `Kind::Report` (`list topinfo`, `bottominfo`,
`attributes`, `procedures`, `constraint N`, `boundary N`, `quantity q`,
`method_instance m`). The graphics output menu is `Kind::GraphicsMenu`: its P
line (or `'P'`, or `P 6`) is followed by the menu choice and the answers its
prompts read, one per line, emitted without indentation or AuthorId comment
(role `answer`) because the prompt would read a comment as part of the answer.
The subcommand prompt is the compound `Kind::Subcommand`: its commands are
read one line each until a line `q`. Both read the program's next lines, so
the importer types them only at the top level (or inside a subcommand); a
menu or subcommand inside braces stays kept text and one built there is
refused.

Backquoted commands before an assignment's value (``vv := `ww := 3`, ww*2``)
are the assignment's `init` slot, labelled `N.init.K`; the dock inserts them
with "before the selected assignment's value", and their AuthorIds ride on
the assignment's comment as `init <uuid>` each. The checker applies the
measured limits: only `:=` of a program variable, a numeric value, and the
last command of its block (the rest of the command runs twice otherwise).
Backquotes anywhere else stay kept text on `program.exec`.

A Run whose load block ran changes the model generation; the Program dock
then records the model origin as an Apply does (`noteRunLoad`): the datafile
resolved as the engine's `path_open` does, the Run's History record and the
file's bytes. A load named by an expression, inside exec text, or relative
after a chdir makes the origin `Program` (unresolved), which Save for CLI
refuses. The measurements (143 CLI probes) are in
`planning/gui/validation/21aa-files/engine-rules.txt`.

### 21ac1 runtime command forms

Built-in runtime commands that no registry operation types are
`Kind::Runtime`, from the catalog `ProgramDocument::runtimeCommands()`: `g`
(one iteration), `U` and `U N` (flip conjugate gradient), `r N` (refine N
times), `recalc`, `quiet`, `quiet on` and `quiet off`, and the bare forms
`autodisplay`, `conj_grad`, `hessian_seek`, `reorder_storage` and `clipped`, and
`solve` with an optional step limit.
`verb` keeps the engine's spelling, `condition` the repeat count of U and r,
and `spelling` quiet's on or off. Forms the action registry types (`g 5`,
`r`, `conj_grad on`, `autodisplay off`, `hessian_seek 2`) stay operation
blocks; a letter the program redefines stays a call of its definition, and
the check warns when a Runtime letter block meets such a definition. The
Program dock kind "Runtime command" shows the form, its count or state, the
measured effect (`fileEffect`) and the local manual section (`fileManual`).
The measurements are in
`planning/gui/validation/21ac1-runtime/engine-rules.txt`.

### 21ac2 geometry command calls

`wrap_vertex(v, w)`, `vertex_merge(v1, v2)`, `edge_merge(e1, e2)` and
`facet_merge(f1, f2)` (src/command.yac vcommand) are Call blocks with `verb`
"builtin", the keyword as spelled in `callee` and the two argument
expressions in `values`, from the catalog `ProgramDocument::geometryCommands()`
(the 21g `matrix_multiply` route). Arguments are any numeric expression,
including element paths such as `ee.vertex[2].id` and `wrap_inverse(ee.wrap)`.
Another argument count is invalid text with the rule's syntax error (3808,
3885, 3637, 3607), and in an expression the call is ERROR 2385. The checks
refuse a literal vertex number below 1 (the engine silently acts on vertex
|v-1|+1, or reports 3886/3916) and a literal element 0 (3878, 3912, 3880,
3879). They warn on wrap code 0, a fractional number, the same element twice
or an edge with its own reverse, and an `x.id` of another element type. The
Program dock offers the four commands as built-in call targets. It shows the
argument roles, the measured effect (`fileEffect`) and the local manual
section (`fileManual`). The measurements are in
`planning/gui/validation/21ac2-geometry/engine-rules.txt`.

### 21ac3 transform command definitions

A definition without braces, `name := command` (src/command.yac
`newlvalue vcommand`), is a Command block with `spelling` "bare" and exactly
one inner block. The importer reads it for the view commands of the sample
corpus: `show` or `show_expr` of an element generator (an ElementVerb block),
`transform_expr "word"` and `transforms on|off` (the registry operations
`display.transform_expr` and `display.transforms`). The engine accepts any
vcommand there; the editor keeps other commands in braces, which the engine
reads the same (`ProgramDocument::bareCommandProblem()`). The definition is
emitted on one line, its inner block's fields and AuthorId on that line
(`// @author <command> body <uuid>`). A patch that changes its inner block
rewrites the line whole, so it never gains braces. Measured and refused:
`::=` without braces (3988) and a name that is already a variable (2376) are
invalid text, a single letter is 3660. `show` keeps its top-level refusal (the
graphics prompt eats the next program line); in a definition it warns
(`show_prompt`), because running the command prompts only without
autodisplay. The Program dock has a "Define command without braces" kind and
the `show` element operation, refuses a second or other inner command, and
shows the measured effect (`fileEffect`) and manual section (`fileManual`:
commands.htm#command definition, #show, #show_expr, #transform_expr,
toggle.htm#transforms). The measurements are in
`planning/gui/validation/21ac3-transforms/engine-rules.txt`.

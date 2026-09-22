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
by V06), V07a (added by V07), V08a-V08c,
V10a, V11a and V12a.  Their gates must close the rows they name or create smaller
numbered cards; they may not replace them with a generic raw-source block.

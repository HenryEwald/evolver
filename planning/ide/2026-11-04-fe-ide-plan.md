# Editor workspace: a built-in IDE for `.fe` and `.cmd` files

Prepared 2026-11-04. Task cards: [2026-11-04-fe-ide-tasks.md](archive/2026-11-04-fe-ide-tasks.md).
Execution prompts: [fe-ide-prompts.md](archive/fe-ide-prompts.md). Approved mockup:
[mockup-v1.html](mockup-v1.html), with its rendered capture
[mockup-v1.png](mockup-v1.png).

## 0. Approval record

The user approved mockup v1 on 2026-11-04 with no changes and made three
choices:

- **U-1. Editor component: QScintilla.** The project will be open source, so
  QScintilla's GPL v3 license is acceptable. The distributed `evolver-gui.exe`
  then becomes GPL-3.0 as a whole. The engine and CLI are separate programs
  and keep their license.
- **U-2. Remove the Author tables and builders completely.** No Insert
  wizards or dialogs survive. The mockup's Insert group (Snippet, Constraint,
  Quantity, Elements) becomes snippet shortcuts that insert text with tab
  stops (section 5.6).
- **U-3. The mockup is the visual contract.** Layout, panel order, colours by
  token class, hint wording and card behaviour A-L follow
  `mockup-v1.html`. A deviation needs a reason in the card report and the
  user's approval at the next checkpoint. The mockup's line numbers are
  illustrative: it leaves out line 3 of `fe/mound.fe` and reformats the
  edge rows. Tests use the real file, where the sections start on lines 18,
  32, 50, 58 and 61.

## 1. Goal and scope

Replace the **Author** workspace (index 1 of the `workspaceMode` selector and
of the Design ribbon's workspace menu) with an **Editor** workspace. Editor
is a source-first IDE for Evolver datafiles (`.fe`) and command scripts
(`.cmd`). It keeps the 3D preview, the inspector and the engine session
connected to the text.

In scope:

- Code editing: syntax and semantic highlighting, completion, auto-indent,
  formatting, bracket matching and auto-close, snippets with tab stops,
  multi-cursor and column editing, folding, comment toggling, split view,
  minimap.
- Navigation and search: go to definition, find references, file, symbol and
  element search (Ctrl+P), project-wide find and replace with grammar scopes,
  outline, breadcrumbs, bookmarks, Back and Forward.
- Evolver-specific help (section 6).
- Removal of every Author dock, table, builder and the Phase 18 Source dock,
  plus retirement or porting of the verify routes that drive them.

Out of scope:

- No engine, bridge or protocol change. Everything the IDE needs is already
  published: `values.symbols` (D-057), diagnostics with `source_file` and
  `line` (D-057), `values.parameters` and `values.bodies` (phase 07), and
  `values.breakpoints` (21ax).
- The Design workspace (`gui/fluid/`) stays as it is, except the two calls
  that open or run its output (Task 30).
- `gui/authoring/` stays as a library. The fluid generator emits
  `Authoring::ModelDocument`, and the IDE reuses `SourceDocument`,
  `DisposableValidation`, the keyword catalog and the method catalog.
- No language server process and no web engine. QtWebEngine is not available
  for MinGW.

## 2. Decisions

Task 1 records these as one decision entry (the next free D number, D-238 at
plan time) in `planning/gui/DECISIONS.md`.

- **IDE-1. QScintilla is vendored, built from source and linked statically.**
  The newest QScintilla 2.x GPL source release that supports Qt 6 (2.14.1 at
  plan time) goes under `gui/third_party/qscintilla/` with its license, a
  `VERSION` file (URL, version, SHA-256) and the unmodified sources. A CMake
  static library target `evolver-qscintilla` is built with the pinned kit
  (Qt 6.8.3, GCC 13.1.0). Local patches are not allowed. If a fix is needed,
  it goes in a subclass in `gui/ide/`.
- **IDE-2. The engine stays the only execution and numerical authority**
  (D-003). The IDE never evaluates an Evolver expression. Local checks read
  only the integer labels, keyword spellings and block shapes in the text.
  Numbers shown as "session" values come from published state and are hidden
  when the text differs from what the session loaded (IDE-6).
- **IDE-3. Two analysis layers.**
  - (a) `Ide::FeLexer` is a fast per-line tokenizer that carries state across
    lines. It drives highlighting, folding and bracket matching
    synchronously on every edit.
  - (b) `Ide::FeIndex` is a debounced background analysis of the whole file.
    It runs `Authoring::SourceDocument::importRoot` plus the IDE's own section
    scan, and drives semantics: symbols, elements, references, topology hints,
    outline and diagnostics.
  - A result from (b) carries the document revision it was built from. A
    result from an older revision is dropped, never shown.
- **IDE-4. Keyword knowledge comes from the engine's tables.** Keyword
  spellings and lexer tables come from `gui/authoring/keywordcatalog.inc`
  (generated from `src/datafile.lex`). Methods come from
  `methodcatalog.inc` (generated from `src/quantity.c`). Which keyword is
  allowed in which context comes from one curated table,
  `gui/ide/contexts.csv`, whose rows cite `doc/datafile.htm` anchors. A unit
  test fails if a context keyword is missing from the generated catalog.
- **IDE-5. One route to the engine.** Apply loads the saved file through the
  existing startup load. Run procedure, Run selection and Run script send
  ordinary text through `Shell::dispatch(command, "editor")` and are recorded
  in History. Breakpoints use the engine's own `breakpoint` command.
  Validation uses `Authoring::DisposableValidation::startDatafile` in a
  throwaway engine, never the session.
- **IDE-6. Text versus session.** A document records the SHA-256 of the bytes
  it last applied and the `model_generation` that the load produced.
  "In sync" means both match: the current bytes hash to the applied hash, and
  the session's `model_generation` is still the recorded one. Out of sync:
  - session-value hints are hidden;
  - element-to-viewport highlighting falls back to the last valid parse with
    the label "text differs";
  - the status bar says "text differs".
- **IDE-7. Edits are text edits.** The inspector buttons (Reverse
  orientation, quick fixes, Renumber, Rename, Format) change the text through
  one `Ide::TextEdit` list applied as a single undo step. There is no second
  document model and no structured editing state.
- **IDE-8. Byte-exact files.** Open, edit and save keep the file's encoding
  (UTF-8, or the local 8-bit codepage when the file is not valid UTF-8, shown
  in the status bar), its newline style (LF, CRLF or mixed, preserved per
  line), its trailing newline and every untouched byte. Format refuses a
  result whose token stream (kinds and spellings, ignoring whitespace) differs
  from the input.
- **IDE-9. Large-file mode.** A file over 2 MiB or 40,000 lines opens in
  large-file mode:
  - lexer highlighting only;
  - element sections folded;
  - no inlay hints;
  - `FeIndex` runs only on request (Validate, Outline refresh), and the
    status bar says "large file".
- **IDE-10. Retirement over porting.** A verify route that only proves an
  Author builder emits correct source is retired, with its evidence kept in
  history. A route that also proves engine behaviour through real-engine or
  CLI comparison is ported. It types or opens the same source in the Editor
  and keeps its engine and CLI checks. Task 1 classifies every route
  (section 7.3).

## 3. Architecture

New directory `gui/ide/`. "Pure" files have no widget dependency and are
unit tested in `evolver-gui-unit`. The other files are widgets.

| File | Kind | Content |
|---|---|---|
| `fekeywords.h/.cpp` | pure | Keyword lookup over `keywordcatalog.inc`, context table loaded from `contexts.csv` (compiled in through a generated `.inc`), edit-distance suggestion |
| `contexts.csv` | data | `context,keyword,kind,manual_anchor,note`, curated (Task 5) |
| `felexer.h/.cpp` | pure | `FeLexer`: line-state tokenizer, token classes, bracket pairs, fold levels |
| `feindex.h/.cpp` | pure | `FeIndex`: sections, symbols, element rows, references, topology, outline tree |
| `fetopology.h/.cpp` | pure | Edge, face and body resolution, loop closure, vertex chains |
| `fecompletion.h/.cpp` | pure | Completion context detection and candidate lists |
| `fehover.h/.cpp` | pure | Hover content model (markup-free records) |
| `felint.h/.cpp` | pure | Local diagnostics and quick-fix edits |
| `feformat.h/.cpp` | pure | Formatter and token-stream guard |
| `ferename.h/.cpp` | pure | Rename symbol, renumber element, preview edits |
| `fesearch.h/.cpp` | pure | Project search with grammar scopes |
| `snippets.h/.cpp` + `snippets/*.json` | pure + data | Snippet parser (tab stops, mirrors, `${dim}` expansion), built-in library |
| `manualindex.h/.cpp` | pure | Parses `doc/*.htm` anchors into topic records |
| `textedit.h` | pure | `struct TextEdit { qsizetype begin,end; QByteArray replacement; }`, apply and merge |
| `documentstate.h/.cpp` | pure | Bytes, encoding, newline map, revision, applied hash, generation, dirty state, on-disk stamp |
| `feeditor.h/.cpp` | widget | `FeEditor : QsciScintilla`: margins, indicators, markers, multi-cursor keys, inlay hint painter, dwell |
| `festyler.h/.cpp` | widget | `FeStyler : QsciLexerCustom`: maps `FeLexer` tokens and `FeIndex` semantic overlays to styles from `Theme::tokens` |
| `completionpopup.h/.cpp`, `hovercard.h/.cpp`, `structurehelp.h/.cpp` | widget | Popups shown in the mockup cards A-C, I |
| `gotobox.h/.cpp` | widget | Ctrl+P box (card H) |
| `findpanel.h/.cpp` | widget | In-file find bar, project Search panel (card G) |
| `problemspanel.h/.cpp`, `referencespanel.h/.cpp` | widget | Bottom panels |
| `projecttree.h/.cpp`, `outlinepanel.h/.cpp`, `bookmarkspanel.h/.cpp` | widget | Left side panels |
| `previewpanel.h/.cpp`, `inspectorpanel.h/.cpp` | widget | Right side (preview reuses the scene renderer, not a second GL stack) |
| `editorworkspace.h/.cpp` | widget | Builds the workspace, the ribbon tab and the status bar, owns documents, connects Shell |
| `verify_ide*.cpp` (in `gui/`) | route | Real-window gates |

The `Shell` additions are a single member, `Ide::EditorWorkspace *editor`,
and the calls listed in Task 8. Shell's author members are removed in
Task 33.

Data flow: an edit goes to `FeLexer` (synchronous restyle of changed lines)
and to `DocumentState.revision++`. After 250 ms of idle, `FeIndex` runs on a
worker `QThread` and publishes `{revision, index}`. If the revision is still
current, the outline, breadcrumbs, hints, Problems and the preview update.
After 1200 ms of idle, or on save, or on Validate, the preview engine runs.
It never runs on a file in large-file mode unless Validate is pressed.

## 4. The `.fe` language model the IDE needs

The rules come from `src/datafile.lex`, `src/lexinit.c` and the measured
importer rules recorded in `gui/authoring/coverage.csv` rows `lex.*` (21c).
The IDE must match them:

- Comments `//` to end of line and `/* ... */` across lines. A backslash
  ending a line's code splices the next line, but not inside `//`. A
  semicolon is not whitespace in element rows. Commas are whitespace.
  Keywords are case-insensitive. A colon after a keyword is whitespace
  (`faces:` is the faces section).
- Section words and aliases: `vertices`, `edges`, `faces`/`facets`, `bodies`,
  `read`. Before the first section is the **header** (declarations). After
  `read` is **command language** (the `command.yac` grammar) up to the end of
  file. A `.cmd` file is command language throughout.
- Element rows begin with an integer label. A line in an element section
  without a leading integer continues the element above (21c).
- References:
  - an edge row has `tail head` vertex labels;
  - a face row lists signed edge labels, or vertex labels in the simplex
    model;
  - a body row lists signed face labels.
  - Torus wrap signs (`* + -` after an edge's vertices) are attributes of
    the edge, not references.
- Header blocks with a shape:
  - `constraint n` with `formula:`/`function:`, optional `energy:`/`content:`
    and `e1..eN`/`c1..cN` (N = space dimension);
  - `boundary n parameters k` with `x1..xN` and optional
    `energy:`/`content:`;
  - `quantity name energy|info_only|fixed = v method m` and
    `method_instance`, where integral methods take
    `scalar_integrand:`/`vector_integrand:`/`form_integrand:`;
  - `periods` with N rows of N values;
  - `#define NAME text` (header only: `#define` does not work after `read`,
    a recorded pitfall);
  - `parameter`/`PARAMETER name = value`, optionally with `optimizing_parameter`;
  - extra attribute definitions (`define vertex attribute name real[3]`).
- Space dimension comes from `space_dimension n` (default 3, or 2 under
  `string` plus `space_dimension 2`). The model comes from `string`,
  `soapfilm` (default) or `simplex_representation`, and the order from
  `quadratic` or `lagrange n`. `FeIndex` reports all three, and the
  breadcrumb bar shows them on the right (mockup).

Where `SourceDocument::importRoot` already produces a node with
`SourceLink`s (declarations, elements, macros, read section, includes), the
index uses those links for definition ranges. The IDE's own section scan
covers what import refuses or leaves opaque, so a file with errors still has
an outline and highlighting.

## 5. Interaction specification

### 5.1 Layout and object names

Routes find widgets by these names. Names are contractual.

| Region | Widget | Object name |
|---|---|---|
| Workspace root | `EditorWorkspace` | `ideWorkspace` |
| Workspace selector entry | index 1 text "Editor" | (existing `workspaceMode`, `ribbonWorkspace`) |
| Ribbon tab | page | `ribbonPage_Editor` |
| Activity bar | tool buttons Files, Search, Outline, Bookmarks, Settings | `ideActivity_<name>` |
| Project tree | `QTreeView` | `ideProjectTree` |
| Outline | `QTreeView` | `ideOutline` |
| Bookmarks | `QListView` | `ideBookmarks` |
| Editor tabs | `QTabWidget` | `ideTabs` |
| Editor | `FeEditor` per document | `ideEditor` (the current one), property `path` |
| Breadcrumbs | `QWidget` with buttons | `ideBreadcrumbs` |
| Minimap | `QWidget` | `ideMinimap` |
| Bottom panel | `QTabWidget` | `ideBottom` with tabs `ideProblems`, `ideReferences`, `ideEngineOutput`, `ideSearch`, `ideConsole` |
| Right panel | splitter | `idePreview`, `ideInspector` |
| Status bar fields | `QLabel`s | `ideStatusProblems`, `ideStatusPosition`, `ideStatusContext`, `ideStatusPreview`, `ideStatusSession`, `ideStatusIndent`, `ideStatusEncoding`, `ideStatusNewline`, `ideStatusLanguage` |
| Popups | completion, hover, structure help, go-to box, rename preview | `ideCompletion`, `ideHover`, `ideStructureHelp`, `ideGoTo`, `ideRenamePreview` |
| Find bar | in-editor | `ideFindBar` |

Default sizes at 1600x960: left 262 px, right 330 px, bottom 196 px, minimap
62 px. Each splitter remembers its size in `QSettings` key `ide/layout`.

### 5.2 Keys

| Key | Action |
|---|---|
| Ctrl+S / Ctrl+Shift+S | Save / Save all |
| Ctrl+Z / Ctrl+Y, Ctrl+Shift+Z | Undo / Redo (editor's own stack) |
| Ctrl+Space | Completion |
| Ctrl+Shift+Space | Structure help (block shape checklist) |
| Tab / Shift+Tab | Next and previous snippet stop; otherwise indent and outdent |
| Esc | Close popup, leave snippet, clear extra carets |
| Ctrl+/ | Toggle `//` line comment |
| Shift+Alt+A | Toggle `/* */` block comment |
| Alt+click / Alt+drag | Add caret / column selection |
| Ctrl+Alt+Up/Down | Add caret above/below |
| Ctrl+D | Add next occurrence of the selection |
| Ctrl+Shift+L | Caret at every occurrence |
| Ctrl+Shift+[ / ] | Fold / unfold block; Ctrl+K Ctrl+0 fold all sections, Ctrl+K Ctrl+J unfold all |
| Ctrl+Shift+\\ | Jump to matching bracket |
| Shift+Alt+F | Format document; Ctrl+K Ctrl+F format selection |
| F12 / Shift+F12 / Alt+F12 | Go to definition / Find references / Peek |
| F2 | Rename symbol or renumber element (preview first) |
| Alt+Left / Alt+Right | Back / Forward |
| Ctrl+P | Go to anything; Ctrl+Shift+O symbols in file; Ctrl+T symbols in project; Ctrl+G line |
| Ctrl+F / Ctrl+H | Find / Replace in file; Ctrl+Shift+F / Ctrl+Shift+H in project |
| Ctrl+F2 / F2 in bookmarks | Toggle bookmark; F3/Shift+F3 next/previous match |
| F1 | Manual page for the keyword at the caret |
| Ctrl+Enter | Run selection (or current line) in the session |
| Ctrl+F5 | Run procedure at the caret |
| F5 | Apply (save, then load into the session) |
| Ctrl+Shift+V | Validate in the preview engine |
| F9 | Toggle breakpoint (read procedures and `.cmd` lines only) |
| Ctrl+. | Quick fixes at the caret |

QScintilla defaults that conflict (Ctrl+D duplicate line, Ctrl+L line cut,
Ctrl+T line transpose, Ctrl+/ unbound) are rebound. Its other defaults stay.

### 5.3 Mouse and gutter

- Gutter columns, left to right: change bar (3 px; blue for modified, green
  for added since the last save), marker column (16 px: error ✖, info ⓘ,
  bookmark, ▶ run, breakpoint ●), line numbers, fold column.
- Clicking ▶ opens the Run menu of card J. Clicking the marker column
  without a marker toggles a bookmark. Clicking it on a read-procedure or
  `.cmd` line with Ctrl held toggles a breakpoint.
- Hovering a token for 450 ms opens the hover card. Moving into the card
  keeps it open, and leaving it closes it after 300 ms.
- Ctrl+click goes to the definition.
- In the preview, a click selects the element under the cursor and moves
  the caret to its row. A double-click also folds every other section.

### 5.4 Completion

- It opens automatically after 2 identifier characters, or after a space
  where the context expects a keyword or a reference. It also opens on
  Ctrl+Space. It closes when the caret leaves the word.
- Ranking: an exact context match first, then this file's symbols, then
  published engine symbols (`values.symbols`), then all keywords legal in
  the context. Equal-rank items are ordered by edit distance, then
  alphabetically.
- Each item shows: a kind tag (attr, kw, method, param, macro, constraint,
  boundary, quantity, proc, element, file, user), the label, a detail (the
  right column) and a documentation pane (manual excerpt with its anchor
  link).
- Context rules are the rows of `contexts.csv`. Required examples:
  - In `edges`, after two vertex labels: edge attributes, the file's edge
    extra attributes, then after `constraint`, `boundary` or `quantity` the
    defined numbers or names with their formulas (card A).
  - After `method` in a quantity or method_instance: `methodcatalog.inc`
    rows with the element type tag and ∇/H marks (card B).
  - In a face row's reference columns: edge labels with their `tail→head`,
    and their negatives.
  - In `read` and `.cmd`: command keywords, toggles, the file's procedures,
    published symbols and math functions.
  - After `read "` or `#include "`: file names relative to the file's folder
    and `EVOLVERPATH`.
- Budget: popup within 50 ms on `mound.fe`-sized files and within 150 ms on
  `fe/channel-stadium-sector.fe`.

### 5.5 Hover, structure help and manual

- Hover records (from `fehover`):
  - **element:** label, line, ends or loop, orientation in this use, other
    uses, attributes, session value when IDE-6 is in sync;
  - **symbol:** kind, declaration line, declared value text, session value;
  - **macro:** expansion text only;
  - **keyword:** manual excerpt;
  - **method:** catalog row.
- The footer shows the actions with their keys (mockup).
- Structure help (card C) lists the parts a block shape needs for the
  current dimension and model, marked ✓ (present) or ○ (missing). A missing
  part becomes a warning diagnostic when the caret leaves the block.
- The manual index reads the same `doc/*.htm` files that
  `install.cpp` resolves. A topic is an anchor (`<a name>` or `id`) plus the
  following text up to the next anchor or heading, with tags stripped, capped
  at 600 characters. F1 opens the full page in the existing help viewer at
  that anchor.

### 5.6 Snippets

- Format: JSON, one object per snippet with `id`, `title`, `prefix`,
  `context`, `body` (an array of lines) and optional `dimension_repeat`.
- Body syntax:
  - `${1:placeholder}` is a tab stop; the same number again mirrors it, and
    `$0` is the final stop;
  - `${dim}` is the space dimension;
  - `${next:constraint}`, `${next:boundary}`, `${next:vertex}` and so on
    insert the next free label;
  - `${repeat:i}` ... `${end}` repeats once per coordinate `i` = 1..dim.
- The built-in library has at least:
  - level-set constraint;
  - contact-angle wall (card L);
  - parametric boundary;
  - quantity with each integral method family;
  - fixed-volume body;
  - torus `periods`;
  - `define` extra attribute;
  - vertex, edge, face and body rows;
  - refine loop;
  - new procedure;
  - new function;
  - `foreach` with `where`;
  - `printf` report line.
- The ribbon's Insert buttons insert these snippets: Constraint is the
  level-set constraint, Quantity is the quantity menu, Elements is the row
  menu.
- User snippets live in `%APPDATA%/SurfaceEvolver/evolver-gui/snippets/*.json`
  and are listed after the built-in ones.

### 5.7 Diagnostics

| Source | When | Examples |
|---|---|---|
| Local lint (`felint`) | after each index | unknown keyword for this context with nearest spelling (edit distance ≤ 2); undefined constraint, boundary, quantity or element reference; duplicate label; broken face loop (card D) with "flip sign" and "reverse loop" fixes; body faces that do not close; edge used by no face (info); skipped labels (info, with Renumber); block shape incomplete; `hessian` in read while a quantity uses a method without Hessian (warning); `#define` after `read` (error, recorded pitfall); single-letter or keyword-clashing names (warning) |
| Preview engine | 1200 ms idle, save, Validate | engine diagnostic text exactly as published, at `line` when the engine published one; engine stdout and stderr in Engine output |
| Session | after Apply or a run | diagnostics from `Shell`'s engine with `source_file` matching the document's path |

Severity marks follow the mockup (✖ error, ⚠ warning, ⓘ info). Problems
filters by severity and source. The editor shows squiggles through
QScintilla indicators: wavy red, wavy amber, and dotted blue for info.

### 5.8 Apply, run and debug states

| State | Apply (F5) | Run procedure | Run selection | Breakpoint |
|---|---|---|---|---|
| No session engine | Starts the engine and loads | disabled, reason "no simulation" | disabled | disabled |
| Text in sync | Reload (asks if the session has unsaved runtime changes, existing prompt) | enabled | enabled | enabled |
| Text differs, saved | Apply loads the saved file | menu offers "Apply, then run" | enabled, with a "text differs" note in History | disabled until Apply |
| Text dirty | Save, then load (asks to save) | "Save, apply, then run" | enabled for `.cmd`, and for a `.fe` only in the read section | disabled |
| Engine busy | queued as the existing Explore load is | disabled, Stop enabled | disabled | toggling allowed, sent when ready |

While the engine waits at a breakpoint's debug prompt, the Console tab gains
focus, and answers use the ordinary prompt reply route (21ax).

### 5.9 Budgets

These budgets apply to the pinned kit in a Release build on the user's
machine:

- keystroke to restyle: under 8 ms for a visible screen;
- `FeIndex`: under 150 ms for `mound.fe`, and under 600 ms for the largest
  file in `fe/`;
- opening a 30 kB file: under 300 ms to the first paint;
- the preview engine never blocks the UI thread.

A route records the measured times. A budget miss is reported as a concern,
not a failed gate, unless it exceeds the budget by 3x.

## 6. Evolver-specific features (mockup letters)

1. Section-aware completion (A), method catalog (B), block shape help (C).
2. Element labels as symbols: hover (main window ⑪), go to definition,
   references through topology (K), renumber with preview.
3. Face loop vertex-chain hints and closure checks with quick fixes (main
   window ⑨, D); body closure; orientation shown with signed colours.
4. Section folding with summaries (⑦): counts, constraint and fixed tallies.
5. Session values from published state only (⑥), gated by IDE-6.
6. Preview engine validation and verbatim engine text (⑫).
7. Run gutter for read procedures and `.cmd` lines (⑩, J); breakpoints
   through the engine's `breakpoint` command.
8. Model preview and inspector synchronized with the caret (⑬). The binding
   uses the existing label-based author binding (21b), rebased onto the
   Editor document.
9. Manual hover and F1 from `doc/*.htm` (I).
10. Grammar-scoped project search (G) and rename that refuses keyword
    clashes.
11. Formatter that aligns element tables and keeps every token (F).
12. Multi-cursor "select rows where…" filters over element rows (E). Filters
    use the index's labels and literal coordinate text only. They never
    evaluate an expression.
13. Snippets that know the dimension and the next free label (L).
14. `read "file"` and `#include` links that open the target, and the project
    tree note "read by mound.fe".

## 7. Removal scope

### 7.1 Files removed (Task 33)

`gui/author.cpp`, `gui/expressions.cpp`/`.h`, `gui/declarations.cpp`/`.h`,
`gui/quantities.cpp`/`.h`, `gui/modelsettings.cpp`/`.h`,
`gui/programs.cpp`/`.h`, `gui/sourceeditor.cpp`, and the viewport's author
overlay and workplane placement (`viewport->authorMode`,
`clearAuthorOverlay`, author projection). Shell members in `shell.h` under
"V04: author vertex and edge workspace", "V13: author/run integration" and
the expression, declaration, quantity, settings, program and source dock
blocks are removed.

### 7.2 Kept and rebased

- `gui/authorbinding.cpp`, renamed in place (no file move) to bind the
  Editor's applied document. `inspector.cpp` keeps using it.
- `gui/authoring/*` entirely.
- `Shell::detachDesignStudy` now opens the generated source in the Editor as
  an untitled document. `Shell::solveDesignStudy` and the MCP `design_solve`
  path use a new `Ide::ProgramRunner` (Task 30). The runner is extracted from
  `ProgramPanel::runProgram`/`dispatchRun`, keeps its guards
  (validation, busy, checkpoint-first, Stop) and has no widgets.
- `session.cpp` unsaved-work prompts name "the Editor documents".

### 7.3 Routes

Task 1 writes `planning/ide/route-triage.csv` with
`route,file,decision,reason,replacement_route`. `decision` is one of:

- `retire`: the route only proves a builder's emitted text or widget
  behaviour;
- `port`: the route has real-engine or CLI equivalence checks that remain
  meaningful when the same source is opened or typed in the Editor;
- `adjust`: the route touches `authorDocument` or `workspaceMode`
  incidentally (for example `designworkspace`, `fluidphysics`, `metricview`,
  `physicalsettings`, `torusdisplay`, `viewtransforms`, `source`).

At plan time 67 route files reference Author or Program docks (list in
Task 1). Retired route names leave `regression-routes.txt`, and their
`verify_*.cpp` files and `main.cpp` registrations are deleted in Task 34.
Their old evidence directories stay committed as history.

### 7.4 Coverage

- `gui/authoring/coverage.csv` (81 rows): each row either points to its
  Editor evidence (the IDE route that shows the construct can be written,
  highlighted, completed and applied), or gets `implementation_status`
  `reviewed_exclusion` with the reason "visual builder removed by D-238;
  source is edited in Editor".
- `author.*` and `sync.text_visual` rows are rewritten to the Editor
  contract.
- `gui/commands/coverage.csv` rows whose `ui_location` names Author or
  Program are re-pointed.
- `V14-coverage.py` regenerates the reports. The totals stay complete: no
  row is left unclassified.

## 8. Phases and checkpoints

| Phase | Tasks | Checkpoint (stop for the user's screenshots) |
|---|---|---|
| IDE0 Scaffold | 1-3 | none (spike findings reported) |
| IDE1 Editor core | 4-9 | **A**: Editor workspace with highlighting, folding, multi-cursor, bracket matching |
| IDE2 Language service | 10-12 | none (unit tests) |
| IDE3 Writing help | 13-17 | **B**: completion, hover, structure help, snippets, manual |
| IDE4 Navigation and search | 18-22 | **C**: go to, references, project search, rename preview |
| IDE5 Diagnostics and format | 23-26 | **D**: Problems, quick fixes, preview engine, format |
| IDE6 Session | 27-31 | **E**: Apply, run, breakpoints, session hints, preview sync, Design hand-off |
| IDE7 Removal and release | 32-38 | **F**: final Editor tour; then the full regression batch, numerics and package |

Each checkpoint route writes full-window captures at 1600x960 in dark and
light themes, plus a side-by-side of the mockup regions it covers. The
controller stops until the user approves.

## 9. Risks

- **QScintilla build on GCC 13.1 with Qt 6.8.3.** Task 2 proves it first. If
  it fails, stop and report; do not switch component without the user.
- **Scintilla feature gaps** in the vendored version: end-of-line
  annotations, "add next occurrence", or the multi-paste behaviour. Task 3
  measures each. Fallbacks: inlay hints painted over the viewport from
  `SCI_POINTXFROMPOSITION`, and add-next built from `SCI_ADDSELECTION` plus a
  target search.
- **Route churn.** Removal touches about 45 routes. Task 1's triage and
  Task 34's split keep each card small, and the full regression runs once at
  the end.
- **Byte exactness against QScintilla's UTF-8 buffer.** `DocumentState`
  owns the original bytes and newline map. Save rebuilds the bytes and is
  checked by a round-trip unit test over every `fe/*.fe` and `fe/*.cmd`.
- **Theme.** All styles come from `Theme::tokens`, plus a fixed syntax
  palette per scheme defined in `festyler.cpp`. Each syntax colour must reach
  WCAG contrast 4.5 against the editor background (`Theme::contrast`), and a
  unit test checks it.

# Editor math view: implementation plan

Prepared 2026-11-25. Adds a rendered, editable math view for expressions in
the Editor workspace (D-238). Decision D-242 (written by Task 1) records it.
Prompts and the execution contract are in
[math-view-prompts.md](archive/math-view-prompts.md).

## Goal

In `.fe` files, expressions such as `formula: x^2 + y^2 = R^2`,
`x1: R*cos(p1)` and `scalar_integrand: z^2/2` can display as typeset math in
place, Desmos-style. The user can edit an expression in that typeset form and
use equation tools. The source text stays the only document: the math view
never changes a byte unless the user edits.

One setting, `ide/math`, has three values:

| Value | Name in the UI | Behaviour |
|---|---|---|
| `off` | Off | Plain text. This is today's editor. Default. |
| `preview` | Rendered, raw at caret | Expressions render in place. The caret line shows raw text for editing. |
| `edit` | Rendered editing | Expressions render in place. When the caret enters an expression, a math field opens over it with the equation tools. |

`Ctrl+Alt+M` turns the math view off, or back on to the last non-off value.
The Settings panel and the command palette set all three values.

## Design decisions (D-242)

1. **Own math model, no TeX library.** One expression tree serves parsing,
   layout, hit testing, structured editing and printing back to Evolver
   syntax. A LaTeX renderer (MicroTeX, JKQtMathText) only draws. It would need
   an Evolver-to-LaTeX translation and cannot map a caret back to source, so
   it cannot support editing in the typeset form. The own model also keeps
   the theme palette and editor fonts, and adds no dependency (D-238 allows
   QScintilla only). LaTeX remains available as an output: "Copy as LaTeX"
   prints the tree.
2. **Text is the only model (IDE-7).** The tree is rebuilt from text. Every
   math-field edit prints the tree and applies the result as one
   `FeEditor::applyTextEdits` call. Undo is the editor's undo. After an edit
   or an undo the field re-parses and restores its caret by structural path.
3. **Lossless printing.** An unedited node prints its exact source slice.
   Only edited nodes print canonically, with the fewest parentheses that keep
   Evolver's meaning. Turning the math view on or off never changes the text.
4. **Unsupported means raw.** A span that does not parse fully, or that holds
   a construct the model does not know, stays raw text. The view never
   guesses.
5. **Evolver grammar, not standard math.** Precedence follows
   `src/command.yac` lines 198-213: `^` is `%left`, so `a^b^c` is `(a^b)^c`
   and renders with visible parentheses. Unary minus binds weaker than `^`,
   so `-x^2` is `-(x^2)`. Task 1 measures these rules on the CLI.
6. **Overlay painting.** Scintilla 3.x cannot hide text or place images
   inside a line (Task 3 of the fe-ide plan). The math view paints over the
   viewport after the base paint, as the inlay hints do
   (`FeEditor::paintEvent`). For a rendered expression, the overlay owns the
   line from the span start to the line end: it fills the background, draws
   the math, then redraws the rest of the line (for example a trailing
   comment) in its style colours. A formula taller than one line reserves
   blank annotation lines below it (`SCI_ANNOTATIONSETTEXT`, annotation style
   with the editor background).
7. **The GUI never evaluates (IDE-2).** Layout reads structure only. No
   number is computed or simplified.

## Display rules

| Source | Display |
|---|---|
| `a/b` | stacked fraction |
| `a^b` | superscript; `(a^b)^c` keeps its parentheses |
| `a*b` | `a·b`; juxtaposition only for number times identifier (`2·x` shows `2x`) |
| `sqrt(a)` | radical |
| `abs(a)` | `\|a\|` |
| `exp(a)` | `exp(a)` (not `e^a`, so the printed source stays obvious) |
| `pi`, `alpha`…`omega` | Greek letters (identifier names only, never inside a longer name) |
| `x1`, `x2`, `p1`, `e1`… | subscript digits: `x₁` |
| `<=`, `>=`, `!=`, `==` | `≤`, `≥`, `≠`, `=` |
| `c ? a : b` | piecewise brace with two rows |
| `sin(a)` and other math functions | upright name, then parentheses |
| explicit `( )` in source | kept, sized to content |
| `x[1]`, `.` attributes, `sum(...)` and other aggregates | not in v1: the span stays raw |

## Expression spans (v1)

Single-line spans in the datafile header only:

- `formula:`, `function:` and `= ` relations in a `constraint` block;
- boundary parameterizations `x1:` to `x9:`;
- constraint components `e1:`… (energy), `c1:`… (content), `convex`
  components;
- `scalar_integrand:`, `vector_integrand` components `q1:`… and
  `form_integrand` components;
- `parameter name = expr` values that are not a bare number.

Out of v1: expressions that continue on the next line (backslash or open
bracket), `#define` bodies, element-row attributes, `read` sections and
`.cmd` scripts. They stay raw. Task 9 lists them as follow-ups.

## Equation tools (edit mode)

A strip above the math field: fraction, power, square root, absolute value,
parentheses, `π`, a Greek picker, a function menu (from
`tableWords(KeywordTable::MathFunction)`), comparison operators,
conditional `?:`, "Raw text" (opens this span as text) and "Copy as LaTeX".
Keys follow Desmos: `/` makes a fraction with the previous operand as
numerator, `^` opens a superscript, `(` pairs, typing `sqrt` makes a radical,
arrows move through the structure, Backspace deletes structurally, Tab or
right arrow at the end leaves the field, Esc returns to raw text for that
span.

## Files

| File | Kind | Card |
|---|---|---|
| `gui/ide/mathtree.h/.cpp` | pure | 2 |
| `gui/ide/mathspans.h/.cpp` | pure | 3 |
| `gui/ide/mathlayout.h/.cpp` | QtGui only (fonts, no widgets) | 4 |
| `gui/ide/feeditor.h/.cpp` | widget, changed | 5, 6 |
| `gui/ide/mathfield.h/.cpp` | widget | 7, 8 |
| `gui/ide/editorworkspace.cpp` | widget, changed | 6 |
| `gui/verify_idemath.cpp` | route | 9 |
| `gui/tests/test_mathtree.cpp`, `test_mathspans.cpp`, `test_mathlayout.cpp`, `test_mathedit.cpp` | unit | 2-4, 7 |

## Global Constraints

**Scope and branch.**

- Work on the branch the user names (suggested: `ide-math`, from
  `engine-2.70`). Do one card per session and make one commit per card, with
  the card's message. Never push, merge, publish, install or uninstall. The
  user owns any dirty baseline: never commit, stash or revert files you did
  not create.
- Do only what the card says. Do not refactor, reformat or rename outside it.
  If the card is wrong about an interface, stop and report NEEDS_CONTEXT with
  the path, the symbol and the diagnostic. Do not redesign D-238, D-242, IDE-n
  or U-n.

**Reading limits (small context).**

- Read only the card's listed files, in batches of at most 600 lines.
- Never read these whole: `gui/ide/feeditor.cpp`,
  `gui/ide/editorworkspace.cpp`, `gui/main.cpp`, `gui/CMakeLists.txt`,
  `gui/shell.cpp`, `src/*.c`, `src/command.yac`, the QScintilla sources. Find
  the place with `rg -n '<anchor>' <file>` and read about 80 lines around it.
- Line numbers in cards may have moved. Search for the quoted anchor text.
- Send build logs to a file, then show the errors and the last 40 lines.
  Keep exit codes.

**Rules from the repository (do not break).**

- The GUI never evaluates an Evolver expression (D-003, IDE-2). Layout and
  printing read structure only.
- Text is the only document model (IDE-7). Every change goes through
  `FeEditor::applyTextEdits` as one undo step. Files keep their bytes
  (IDE-8): turning the math view on, off, or moving the caret through a
  rendered span changes no byte.
- Protocol v1 is frozen. This plan adds no protocol field, no engine change
  and no bridge change. No engine command is sent.
- No new third-party code (D-238, D-242).
- C++17, Qt 6.8.3, the style of `gui/theme.cpp`: brief comments that cite
  the decision or engine source a behaviour reproduces.
- Pure files include no widget header. `mathlayout.cpp` may include QtGui
  (`QFont`, `QFontMetricsF`, `QPainterPath`) but no QtWidgets header. Pure
  and QtGui files go in both targets with one line each next to the
  `ide/felexer.cpp` anchor in `gui/CMakeLists.txt`:
  `target_sources(evolver-gui PRIVATE ide/<name>.cpp)` and
  `target_sources(evolver-gui-unit PRIVATE ide/<name>.cpp tests/test_<name>.cpp)`.
  Widget files and routes go in `evolver-gui` only.
- Colours come from `syntaxPalette(scheme)` (`gui/ide/festylerpalette.h`).
  Add a palette entry rather than a literal colour.

**Builds (PowerShell, repository root).**

Engine and CLI (TDM-GCC 10.3 on PATH, separate cache), needed by Tasks 1
and 9 only:

```powershell
cmake -S . -B build-native -G 'MinGW Makefiles' '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_ENGINE=ON' '-DEVOLVER_BUILD_GUI=OFF'
cmake --build build-native --parallel 2 *> build-native/build.log; $LASTEXITCODE
```

GUI and unit tests (Qt kit, separate cache):

```powershell
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
cmake -S . -B build-math-gui -G "MinGW Makefiles" "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" "-DEVOLVER_BUILD_CLI=OFF" "-DEVOLVER_BUILD_GUI=ON" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64" "-DCMAKE_C_COMPILER=C:/Qt/Tools/mingw1310_64/bin/gcc.exe" "-DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe" "-DCMAKE_MAKE_PROGRAM=C:/Qt/Tools/mingw1310_64/bin/mingw32-make.exe"
cmake --build build-math-gui --parallel 4 *> build-math-gui/build.log; $LASTEXITCODE
```

- One suite while iterating: `build-math-gui/gui/bin/evolver-gui-unit.exe <suite>`.
- All suites before the commit:
  `ctest --test-dir build-math-gui -R gui-unit --output-on-failure`.
- Tests use `UNIT_SUITE(name)` and `u.check(condition, "message")` from
  `gui/tests/unit.h`.
- A route:
  `build-math-gui/gui/bin/evolver-gui.exe -qwindowgeometry 1600x960+-4000+-4000 --engine build-native/bin/evolver-engine.exe --model fe/mound.fe --directory . --verify-<route> <DIR>`.
  Never use the offscreen or minimal Qt platform for a real-graphics check.

**Status words.** DONE, DONE_WITH_CONCERNS, NEEDS_CONTEXT, BLOCKED. Report to
`.sdd/ide-math/task-N-report.md` with the files changed, the checks run with
their results, and anything not run and why. A check not run is NOT RUN,
never PASS. Compact evidence goes to
`planning/ide/validation/math-task-N/checks.txt`.

## Cards

### Task 1: Decision D-242, status and grammar measurement

Tier C. Size: docs and evidence only, no code.

Read:

- this plan, sections "Goal" to "Equation tools";
- `planning/gui/DECISIONS.md`: `rg -n '^## D-24' planning/gui/DECISIONS.md`
  and the D-238 entry (about 35 lines);
- `src/command.yac` lines 185-216 (precedence);
- `rg -n '"\*\*"|POW' src/datafile.lex` (does `**` lex as `^`?).

Do:

1. Append `## D-242 - Editor math view (2026-11-25)` to
   `planning/gui/DECISIONS.md`: decisions 1-7 of this plan, one short
   paragraph each, citing D-238, IDE-2, IDE-7 and IDE-8.
2. Run the CLI (`build-native/bin/evolver.exe`, 20 s timeout, send `q`
   twice) on `fe/cube.fe` with these `print` lines and record each result in
   `planning/ide/validation/math-task-1/checks.txt`: `2^3^2`, `-2^2`,
   `2**3` (if `**` lexes), `2*3^2`, `8/2/2`, `1 ? 2 : 3`, `2 < 3`,
   `abs(-2)`, `sqrt(4)`. State the associativity of `^` and `/` and the
   binding of unary minus that the results prove.
3. List every distinct expression keyword in the header sections of
   `fe/*.fe` that ends in `:` or is followed by `=`
   (`rg -o -i '^\s*(formula|function|x[0-9]|e[0-9]|c[0-9]|q[0-9]|scalar_integrand|form_integrand)\s*[:=]' fe`)
   with counts, in the same file. Task 3 uses this list.
4. Add one line under the current focus in `planning/gui/STATUS.md` naming
   this plan.

Commit: `docs(ide): decide the Editor math view (D-242)`

### Task 2: `MathTree`, parse and lossless print

Tier C. Size: about 400 lines.

Read: `gui/ide/felexer.h`; `gui/ide/felexer.cpp` lines 1-120;
`planning/ide/validation/math-task-1/checks.txt`; `gui/tests/unit.h`.

Write `gui/ide/mathtree.h/.cpp` (pure) in `namespace Ide`:

```cpp
struct MathNode {
    enum class Kind { Number, Name, Call, Unary, Binary, Relation, Conditional, Group };
    Kind kind; QString text;          // number or name spelling, operator, function name
    QVector<int> children;            // indices into MathTree::nodes
    int begin=0, end=0;               // UTF-16 slice of the source span
    bool edited=false;                // print canonically instead of the slice
};
struct MathTree {
    QString source; QVector<MathNode> nodes; int root=-1;
    bool ok() const { return root>=0; }
    static MathTree parse(QStringView expression);   // root -1 when any part is unsupported
    QString print() const;                           // == source when nothing is edited
    QString printNode(int index) const;
    QString latex() const;                           // for "Copy as LaTeX"
};
int precedence(const QString &op);                   // from src/command.yac 198-213
```

Rules: precedence and associativity exactly as Task 1 measured. `Group` is an
explicit source parenthesis and stays in the tree. Calls take the function
names of `KeywordTable::MathFunction` and `MathFunction2`, plus any
identifier followed by `(`. Anything else (brackets `[`, `.`, strings,
assignments, `:=`, aggregates) makes `parse` return `root=-1`. Canonical
printing of an edited node adds parentheses only where precedence needs them.

Tests `gui/tests/test_mathtree.cpp`, suite `mathtree`: the Task 1
expressions parse with the measured shape; `a^b^c` is `(a^b)^c`; `-x^2` is
`-(x^2)`; `print()` returns the input byte for byte, spaces and comments
excluded, for 30 expressions taken from `fe/*.fe`; an edited node that
changes `a+b` inside `(a+b)*c` keeps the parentheses; unsupported input gives
`root=-1`; `latex()` of `sqrt(x^2+1)/2` is `\frac{\sqrt{x^{2}+1}}{2}`.

Commit: `feat(ide): parse and print Evolver expressions for the math view`

### Task 3: `MathSpans`, where expressions are

Tier B. Size: about 250 lines.

Read: `gui/ide/felexer.h`; `planning/ide/validation/math-task-1/checks.txt`
(the keyword list); `gui/ide/mathtree.h`; `gui/ide/contexts.csv` lines 1-40.

Write `gui/ide/mathspans.h/.cpp` (pure):

```cpp
struct MathSpan { int line=0, begin=0, end=0; QString context; };  // UTF-16 columns, end exclusive
// Expression spans of one line, from its tokens and the state at its start.
QVector<MathSpan> mathSpans(QStringView line, const LexedLine &lexed, const LineState &begin, int lineNumber);
```

A span starts after the `:` or `=` of a keyword in section "Expression
spans (v1)", ends before a trailing comment or the line end, has trailing
spaces trimmed, and is kept only if `MathTree::parse` succeeds and it is not
a bare number. Header region only. A line whose end state has
`parenDepth>0` or `spliced` gives no span.

Tests `gui/tests/test_mathspans.cpp`, suite `mathspans`: one case per
context keyword; a trailing `//` comment is excluded; a continued line gives
none; `.cmd` text gives none; every span found in `fe/mound.fe`,
`fe/cube.fe` and three files that Task 1 lists as having boundaries round
trips through `MathTree::print`.

Commit: `feat(ide): find expression spans for the math view`

### Task 4: `MathLayout`, boxes and painting

Tier C. Size: about 400 lines.

Read: `gui/ide/mathtree.h`; `gui/ide/festylerpalette.h`; this plan,
section "Display rules".

Write `gui/ide/mathlayout.h/.cpp` (QtGui only):

```cpp
struct MathBox { QRectF rect; int node=-1; qreal baseline=0; };      // rect relative to the origin
struct MathCaretStop { QPointF top; qreal height; int node; int offset; };  // offset into the node's text, or 0/1 before/after
struct MathLayout {
    QVector<MathBox> boxes; QVector<MathCaretStop> stops;
    qreal width=0, ascent=0, descent=0;
    static MathLayout build(const MathTree &, const QFont &base);
    void paint(QPainter &, QPointF baselineOrigin, const QColor &ink, const QColor &faint) const;
    int stopAt(QPointF point) const;                // nearest caret stop, for clicks
    int sourceColumnAt(QPointF point, const MathTree &) const;  // for preview-mode clicks
};
```

Implement the display rules table. Script size 0.7 of the base, fractions
with a rule of 1 px at the math axis, radicals as `QPainterPath`.
Identifiers italic, function names and numbers upright, as the editor
monospace font family's companion (`QFont` from the caller).

Tests `gui/tests/test_mathlayout.cpp`, suite `mathlayout`: a fraction is
taller than its numerator; `x^2` is narrower than `x^(2+y)`; `(a^b)^c` has
paren boxes; every leaf node has at least one caret stop; `stopAt` of a
stop's own point returns that stop; `sourceColumnAt` maps the `y` in
`x^2+y` to its source column.

Commit: `feat(ide): lay out and paint Evolver expressions`

### Task 5: Preview overlay in `FeEditor`

Tier C. Size: about 300 lines in 2 files.

Read: `gui/ide/feeditor.h` whole; `gui/ide/feeditor.cpp` around
`rg -n 'void FeEditor::paintEvent' gui/ide/feeditor.cpp` (80 lines) and
around `rg -n 'SCI_SETLINESTATE|lexLine' gui/ide/festyler.cpp`;
`gui/ide/mathspans.h`; `gui/ide/mathlayout.h`.

Do in `FeEditor`:

1. `enum class MathMode { Off, Preview, Edit }; void setMathMode(MathMode);`
   Off removes every overlay and annotation.
2. Keep a per-line cache of spans, trees and layouts, invalidated for the
   lines a modification touches (`trackModification`).
3. In `paintEvent`, after the inlay hints, for each visible line that has
   spans and is not the caret line: fill from the first span start to the
   line end with the line's background (current-line band, selection), draw
   each span's layout, then redraw the text between and after spans in its
   style colours (`SCI_GETSTYLEAT` and `lexerObject` style colours). The
   inlay hint of that line moves to the end of the painted tail.
4. A layout taller than `SCI_TEXTHEIGHT` reserves annotation lines:
   `ceil((ascent+descent-textHeight)/textHeight)` blank lines with a style
   whose background is the editor background. Set them only when the count
   changes; never in `paintEvent`.
5. A mouse press on a rendered span (Preview) moves the caret to
   `sourceColumnAt` and repaints, so that line turns raw.

Add palette entries `mathInk` and `mathFaint` for both schemes.

No unit test (widget). Evidence: Task 9 route. Build must pass and all
suites stay green.

Commit: `feat(ide): render expressions in place in the Editor`

### Task 6: Setting, toggle and Settings panel

Tier B. Size: about 120 lines in 2 files.

Read: `rg -n 'ide/minimap' gui/ide/editorworkspace.cpp` (80 lines around
each hit); `rg -n 'editor.bookmark' gui/ide/editorworkspace.cpp` (the
command list); `rg -n '"settings"' gui/ide/editorworkspace.cpp`.

Do: read `QSettings().value("ide/math","off")` and apply it to every open
and new `FeEditor` (split views too). Add commands `editor.math_toggle`
("Toggle math view", `Ctrl+Alt+M`: off to the last non-off value
`ide/math_last`, default `edit`), `editor.math_preview` and
`editor.math_edit` to the command list, next to `editor.bookmark`. Add a
"Math view" combo (Off / Rendered, raw at caret / Rendered editing) to the
Settings panel, following the minimap control. Store changes immediately.

Commit: `feat(ide): toggle the math view and choose its mode`

### Task 7: `MathField`, structured editing

Tier C. Size: about 400 lines.

Read: `gui/ide/mathtree.h`; `gui/ide/mathlayout.h`; `gui/ide/feeditor.h`;
`gui/ide/textedit.h`; this plan, decision 2 and section "Equation tools".

Write `gui/ide/mathedit.h/.cpp` (pure: the edit operations on a tree and a
caret path) and `gui/ide/mathfield.h/.cpp` (widget):

```cpp
struct MathCaret { QVector<int> path; int offset=0; };   // child indices from the root, offset in a leaf
struct MathEditResult { QString text; MathCaret caret; bool ok=false; };
MathEditResult mathInsert(const MathTree &, const MathCaret &, QStringView typed);   // digits, names, operators, ( ) / ^
MathEditResult mathBackspace(const MathTree &, const MathCaret &);
MathCaret mathMove(const MathTree &, const MathCaret &, int dx, int dy);
MathCaret caretFromColumn(const MathTree &, int column);
int columnFromCaret(const MathTree &, const MathCaret &);
```

Rules: `/` wraps the previous operand as numerator; `^` opens an exponent
(an empty slot prints as nothing and the field shows a dotted box until
filled; a field with an empty slot does not commit); typing `sqrt` or
`abs` then `(` makes the structure. Each result's `text` is the whole span
printed by `MathTree::print`.

`MathField` (child of `FeEditor::viewport()`): opens over a span in Edit
mode when the caret enters it, paints the layout and caret, and on every
successful edit calls `applyTextEdits` with one edit for the span, then
re-parses from the new text and restores the caret by path. Ctrl+Z and
Ctrl+Y go to the editor, then the field re-parses. Esc closes the field with
the caret at `columnFromCaret` and suppresses the field until the caret
leaves the line. Leaving the span closes it.

Tests `gui/tests/test_mathedit.cpp`, suite `mathedit`: typing `x`, `^`, `2`,
right, `+`, `1` gives `x^2+1`; `1`, `/`, `2` gives `1/2`; Backspace into a
fraction removes it and keeps its numerator; caret column round trip for
every stop of 10 expressions; an untouched tree prints its source.

Commit: `feat(ide): edit expressions in typeset form`

### Task 8: Equation tools and Copy as LaTeX

Tier B. Size: about 250 lines.

Read: `gui/ide/mathfield.h`; `gui/ide/mathedit.h`; `gui/ide/popupstyle.h`;
`rg -n 'tableWords' gui/ide/fecompletion.cpp` (20 lines).

Do: a tool strip shown above an open `MathField` (below it on the first
visible line), styled by `popupstyle.h`. Buttons as in section "Equation
tools", each implemented as a `mathedit` template insertion at the caret
(add `mathInsertTemplate(tree, caret, MathTemplate)` to `mathedit` with
tests in suite `mathedit`). "Raw text" behaves like Esc. "Copy as LaTeX"
copies `MathTree::latex()` of the span. Add "Copy as LaTeX" to the editor
context menu when the caret is on a span, in Preview and Edit modes.

Commit: `feat(ide): equation tools for the math view`

### Task 9: Route `ide-math`, docs and checkpoint

Tier C. Size: 1 route, docs.

Read: `gui/verify_layout.cpp` lines 1-60 (route shape);
`rg -n 'verifyChannelAuthoringDir' gui/main.cpp` (each hit, 20 lines);
`rg -n -i 'editor' gui/README.md` (the Editor section).

Write `gui/verify_idemath.cpp`, route `--verify-ide-math DIR`. It opens a
fixture `gui/tests/data/math-view.fe` (a copy of `fe/mound.fe` plus one
boundary, one integrand, one fraction, one `?:` and one unsupported
`x[1]` expression) in the Editor and records in `DIR/checks.txt`:

1. Off: the grab equals a grab with the math view never enabled.
2. Preview: each supported span's pixels differ from Off; the unsupported
   span's pixels do not; the caret line shows raw text.
3. Toggling Off, Preview, Edit, Off leaves `text()` byte-identical and the
   undo stack empty.
4. Edit: placing the caret in `formula` and typing `+1` through `MathField`
   changes the text to the expected string in one undo step; Ctrl+Z restores
   it exactly.
5. A fraction line reserves annotation lines; Off removes them.
6. Full-window captures `preview.png` and `edit.png`, dark and light.

Register the route at the four `main.cpp` anchors, list it in
`gui/CMakeLists.txt`, and append `ide-math` to
`planning/gui/validation/regression-routes.txt`. Document the math view in
`gui/README.md` (Editor section) and add the follow-ups (multi-line
expressions, `#define`, scripts, `[ ]` and attributes) to
`planning/gui/STATUS.md`. Stop for the user's approval of the captures.

Commit: `test(ide): gate the Editor math view`

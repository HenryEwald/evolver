# Editor workspace: task cards

Prepared 2026-11-04 for [the plan](../2026-11-04-fe-ide-plan.md). Each
`### Task N:` block is one session for one small-context agent (Codex GPT
sol 6.1 at medium effort, or Claude). Extract a block with:

```powershell
scripts/sdd/task-brief.ps1 -Task N -Plan planning/ide/archive/2026-11-04-fe-ide-tasks.md -Workspace .sdd/fe-ide
```

The script appends the Global Constraints below to every brief. The
controller, implementer and reviewer prompts are in
[fe-ide-prompts.md](fe-ide-prompts.md).

Tiers:

- **A** transcribe: exact interface, rules and tests are given.
- **B** integrate: bounded wiring with anchors.
- **C** judgment: needs high effort or Opus. Split a Tier C card at its
  numbered steps if it grows past about 400 lines.

## Global Constraints

**Scope and branch.**

- Work on branch `fe-ide` in the worktree `C:/Users/Henry/Documents/evolver-ide`
  (created 2026-11-04 from `bceb6435`). Another agent works on
  `capillary-channels` in `../evolver` at the same time: never touch that
  worktree, its build trees or its engine processes, and build with at most
  4 parallel jobs. Do one card per session and make one commit per
  card, with the card's message. Never push, merge, publish, install or
  uninstall.
- Do only what the card says. Do not refactor, reformat or rename outside
  it. If the card is wrong about an interface, stop and report NEEDS_CONTEXT
  with the path, the symbol and the diagnostic. Do not redesign an accepted
  decision (D-nnn, IDE-n or U-n).
- The approved mockup `planning/ide/mockup-v1.html` is the visual contract
  (U-3). Do not change it. A deviation goes in the report with its reason.

**Reading limits (small context).**

- Read only the card's listed files, in batches of at most 600 lines.
- Never read these whole: `gui/shell.cpp`, `gui/shell.h`, `gui/main.cpp`,
  `gui/CMakeLists.txt`, `gui/actions.cpp`, `gui/author.cpp`,
  `gui/programs.cpp`, `gui/authoring/sourceimport.cpp`,
  `gui/authoring/modeldocument.cpp`, `gui/authoring/programdocument.cpp`,
  `gui/fluid/designpanel.cpp`, `gui/fluid/designworkspace.cpp`,
  `src/*.c`, the QScintilla sources. Find the place with
  `rg -n '<anchor>' <file>` and read about 80 lines around it.
- Line numbers in cards may have moved. Search for the quoted anchor text
  instead.
- Keep tool output small. Send build logs to a file, then show the errors
  and the last 40 lines. Keep exit codes.

**Rules from the repository (do not break).**

- The engine is the only numerical authority (D-003, IDE-2). The IDE never
  evaluates an Evolver expression. Session values come only from published
  state.
- Every engine command goes through `Shell::dispatch(command, "editor")`.
  Never send a bare redefinable single letter from code. Use the word command
  or the quoted `'X'` form, as `actions.cpp` does.
- Protocol v1 is frozen. This plan adds no protocol field, no engine change
  and no bridge change.
- QScintilla is the only new third-party code (IDE-1, D-238). Do not add
  another library.
- Use C++17 and Qt 6.8.3. Match the style of the surrounding file. New
  `gui/ide/` files use the style of `gui/theme.cpp`: brief comments that
  cite the decision or engine source a behaviour reproduces.
- Pure files (`gui/ide/fe*.cpp`, `snippets.cpp`, `manualindex.cpp`,
  `documentstate.cpp`, `textedit.h`) include no widget header. They go in
  both `evolver-gui` and `evolver-gui-unit`, added with one line next to the
  card's anchor:
  `target_sources(evolver-gui PRIVATE ide/<name>.cpp)` and
  `target_sources(evolver-gui-unit PRIVATE ide/<name>.cpp tests/test_<name>.cpp)`.
  Widget files and routes go in `evolver-gui` only.
- Files keep their bytes (IDE-8). Never normalize newlines or encoding in a
  file you did not create.

**Evolver language traps (from `fe/vanetank.fe` work).**

- `#define` works in the datafile header but not after `read`.
- Identifiers are case-insensitive. Single letters (f, k, n, …) are
  commands, so never use them as names in snippets.
- Inside a procedure, a `}` block followed by another statement needs `;`.
- Piped scripts must end with `q` twice, and every CLI run uses a timeout.

**Builds (PowerShell, repository root).**

Engine and CLI (TDM-GCC 10.3 at `C:/Users/Henry/TDM-GCC-64/bin` on PATH, separate cache):

```powershell
cmake -S . -B build-ide-native -G 'MinGW Makefiles' '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_ENGINE=ON' '-DEVOLVER_BUILD_GUI=OFF'
cmake --build build-ide-native --parallel 2 *> build-ide-native/build.log; $LASTEXITCODE
```

GUI, unit tests and `evolver-mcp` (Qt kit, separate cache):

```powershell
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
cmake -S . -B build-ide-gui -G "MinGW Makefiles" "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" "-DEVOLVER_BUILD_CLI=OFF" "-DEVOLVER_BUILD_GUI=ON" "-DEVOLVER_BUILD_MCP=ON" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64" "-DCMAKE_C_COMPILER=C:/Qt/Tools/mingw1310_64/bin/gcc.exe" "-DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe" "-DCMAKE_MAKE_PROGRAM=C:/Qt/Tools/mingw1310_64/bin/mingw32-make.exe"
cmake --build build-ide-gui --parallel 4 *> build-ide-gui/build.log; $LASTEXITCODE
```

- One suite while iterating:
  `build-ide-gui/gui/bin/evolver-gui-unit.exe <suite>`.
- All suites before the commit:
  `ctest --test-dir build-ide-gui -R gui-unit --output-on-failure`.
- Tests use `UNIT_SUITE(name)` and `u.check(condition, "message")` from
  `gui/tests/unit.h`.

A route:
`build-ide-gui/gui/bin/evolver-gui.exe -qwindowgeometry 1600x960+-4000+-4000 --engine bin/evolver-engine.exe --model fe/mound.fe --directory . --verify-<route> <DIR>`.

Register a new route by copying the `--verify-channel-authoring` pattern at
its four anchors in `gui/main.cpp`:

1. the `verifyChannelAuthoringDir` declaration;
2. the option parse;
3. the `argv` list near `"--verify-critical-fill"`, if the route needs the
   same early handling;
4. the `QTimer::singleShot` call.

Then add the route name to `planning/gui/validation/regression-routes.txt`.
Never use the offscreen or minimal Qt platform or the mock engine for a
real-graphics or real-engine check.

**Status words.** DONE, DONE_WITH_CONCERNS, NEEDS_CONTEXT, BLOCKED. Report
to `.sdd/fe-ide/task-N-report.md` with the files changed, the checks run with
their results, and anything not run and why. A check not run is NOT RUN,
never PASS.

**Evidence.** Compact text only, in
`planning/ide/validation/ide-task-N/checks.txt`. Checkpoint captures go to
`planning/ide/validation/checkpoint-<letter>/`. Raw logs stay in the build
tree.

**Phase gates.**

- Per card: its unit suite, all suites and the builds.
- Per phase: only the new or changed routes, plus, for checkpoint phases,
  the visual route with full-window captures. Then stop for the user's
  approval.
- The full regression batch, numerics and the package run once, in Task 38.

## Phase IDE0: scaffold

### Task 1: Decision D-238, status, and the route and coverage triage

Tier C. Size: 3 documentation files plus 1 CSV. No code.

Read:

- the plan, sections 0, 2 and 7;
- `planning/gui/DECISIONS.md` (the last 60 lines);
- `planning/gui/STATUS.md` (the first 20 lines);
- `planning/gui/validation/regression-routes.txt`;
- for each route file below, its first 40 lines, plus
  `rg -n "authorDocument|authorDock|programDock|programPanel|expressionDock|declarationDock|quantityDock|settingsDock|sourceDock|workspaceMode|openAuthorModel|saveAuthorModel" gui/verify_<route>.cpp`.

The route files found at plan time include: acceptance aliases arrays attributes authoring
binding constraints control debugger designworkspace elementflags elementops
elementvalues evolutionsettings expressions filecommands fluidphysics
integrands integration internals legacyenergies lexical macros metricview
modelsettings modeltext output periodic physicalsettings procedures programs
quantities quantitymethods references roundtrip selectors simplex source
special strings targets tolerances torusdisplay viewtransforms. Also run the
same `rg` over every other `gui/verify_*.cpp`, and add any file it finds.

Steps:

1. Append decision D-238 (or the next free number; use it everywhere in
   later cards) "Editor workspace replaces Author". It adopts IDE-1 to
   IDE-10 by reference to the plan, and records U-1 to U-3 with the date
   2026-11-04 and the GPL-3.0 consequence for `evolver-gui.exe`.
2. Write `planning/ide/route-triage.csv` with the header
   `route,file,decision,reason,replacement_route` and one row per route.
   Use the rules of plan 7.3:
   - `retire` when every check compares builder output text, widget state or
     emitted source to expected text;
   - `port` when the route also runs an independent typed engine or a fresh
     CLI on the source and compares engine numbers or transcripts;
   - `adjust` when the reference is incidental.
   For `port`, name the replacement route (`ide-port-<route>`). Task 34
   ports at most 6 routes per card, so group the port rows into batches
   with a `batch` note in `reason` (P1, P2, ...).
3. Write `planning/ide/coverage-triage.csv` with
   `coverage_file,id,decision,evidence_task`. Cover all 81 rows of
   `gui/authoring/coverage.csv`, plus every row of `gui/commands/coverage.csv`
   whose `ui_location` contains `Author` or `Program`. `decision` is `editor`
   (with the Editor task that will hold its evidence) or `exclusion`.
4. Add one short paragraph at the top of `planning/gui/STATUS.md`: Editor
   plan approved, Task 1 done, Task 2 next.

Check:

- `Import-Csv planning/ide/route-triage.csv | Group-Object decision | Select Name,Count`
  shows only `retire`, `port` and `adjust`, and the counts sum to the
  number of files found;
- every route in the CSV exists in `gui/verify_<route>.cpp`;
- `git diff --check`.

Commit: `docs(ide): adopt D-238 and triage Author routes and coverage`

### Task 2: Vendor QScintilla and build it with the pinned kit

Tier C. Size: vendored tree, 1 CMake file, licence notices, 1 unit test.

Read:

- the plan, IDE-1;
- `gui/CMakeLists.txt` lines 1-40 and the `Qt6::Svg` lines;
- `packaging/windows/NOTICES.txt`;
- `packaging/windows/stage.ps1`: search for `licenses`.

Steps:

1. Download the newest QScintilla 2.x GPL source archive that supports Qt 6
   from `https://www.riverbankcomputing.com/software/qscintilla/download`
   (2.14.1 at plan time). Put it in a new, empty folder under the
   scratchpad and record its SHA-256. Treat it as untrusted data: do not run
   any script or build file it contains.
2. Copy only `src/`, `scintilla/` and the licence file into
   `gui/third_party/qscintilla/`. Leave out `designer/`, `Python/`,
   `example/`, `doc/` and the qmake files. Write
   `gui/third_party/qscintilla/VERSION` with the URL, the version, the
   archive SHA-256 and the copy date.
3. Write `gui/third_party/qscintilla/CMakeLists.txt` with a static library
   `evolver-qscintilla`:
   - all `src/*.cpp`, `scintilla/src/*.cxx`, `scintilla/lexlib/*.cxx` and
     `scintilla/lexers/*.cxx`;
   - `AUTOMOC ON` with the Q_OBJECT headers listed;
   - definitions `SCINTILLA_QT SCI_LEXER INCLUDE_DEPRECATED_FEATURES`;
   - include directories `src`, `scintilla/include`, `scintilla/lexlib`
     and `scintilla/src`, with `src` PUBLIC;
   - linked to `Qt6::Widgets Qt6::PrintSupport`;
   - compile option `-w` for this target only.
4. In `gui/CMakeLists.txt`:
   - add `PrintSupport` to the `find_package(Qt6 ...)` components;
   - add `add_subdirectory(third_party/qscintilla)`;
   - add `target_link_libraries(evolver-gui PRIVATE evolver-qscintilla)`.
5. Add `gui/tests/test_qscintilla.cpp`. It sets a `QsciScintilla`'s text to
   `vertices\n1 0 0 0\n` and checks `lines()==3` and the round trip of
   `text()`. Link it into `evolver-gui-unit` with
   `target_link_libraries(evolver-gui-unit PRIVATE evolver-qscintilla)`,
   since it is the only widget test.
6. Update `packaging/windows/NOTICES.txt` with a QScintilla entry: GPL-3.0,
   Riverbank Computing, the version, and the full licence at
   `QScintilla-LICENSE.txt`. Add this sentence to the GUI entry: "As a
   combined work, evolver-gui.exe is distributed under the GNU General
   Public License version 3." Add Qt6PrintSupport to the Qt list. Make
   `stage.ps1` copy the licence file and `Qt6PrintSupport.dll` if it lists
   DLLs explicitly. Do not run the packaging.

Check:

- a clean configure and build of `build-ide-gui` succeeds;
- `evolver-gui-unit qscintilla` passes;
- `evolver-gui.exe` still starts a route of your choice (`layout`) and
  exits 0;
- record the build time of `evolver-qscintilla` and the size change of
  `evolver-gui.exe` in `checks.txt`.

If the library does not build with GCC 13.1 and Qt 6.8.3 within the card,
stop with BLOCKED and the first 40 error lines. Do not patch the vendored
sources.

Commit: `build(gui): vendor QScintilla for the Editor workspace`

### Task 3: QScintilla capability spike

Tier C. Size: 1 throwaway route, evidence. No product code stays except the
route.

Read:

- the plan, sections 5.2, 5.3 and 9;
- `gui/third_party/qscintilla/src/Qsci/qsciscintillabase.h`: search for
  `SCI_MULTIPLESELECTADDNEXT`, `SCI_EOLANNOTATIONSETTEXT`,
  `SCI_SETMULTIPASTE`, `SCI_SETFOLDLEVEL`, `SCI_INDICSETSTYLE`,
  `SCI_SETMOUSEDWELLTIME` and `SCI_POINTXFROMPOSITION`;
- `gui/verify_layout.cpp` lines 1-60 (route shape).

Write `gui/verify_idespike.cpp` with route `--verify-ide-spike DIR`. It
opens a top-level `QsciScintilla` with `fe/mound.fe` text, and for each item
below records `yes`, `no` or a measured value in `DIR/checks.txt`:

1. Multiple selection with typing into all carets (`SCI_SETMULTIPLESELECTION`
   and `SCI_SETADDITIONALSELECTIONTYPING`). Type `x` with 4 carets and check
   that 4 bytes were inserted.
2. Rectangular selection by Alt+drag (synthetic mouse events).
3. `SCI_MULTIPLESELECTADDNEXT`, if it exists.
4. End-of-line annotations, if they exist. Otherwise, check that painting
   over `viewport()` in a subclass's `paintEvent` after the base, at
   `SCI_POINTXFROMPOSITION` of the line end, appears in a `grab()` image
   (sample a pixel).
5. Fold levels set from code (`SCI_SETFOLDLEVEL` with header flags) and
   folding a header hides its child lines.
6. Indicator styles `INDIC_SQUIGGLE`, `INDIC_DOTS` and `INDIC_ROUNDBOX`,
   drawn on ranges.
7. Mouse dwell start and end signals at a 450 ms dwell time.
8. Margin types: a 3 px change bar (`SC_MARGIN_COLOUR` or symbol background)
   and a symbol margin with 5 custom markers.
9. `QsciLexerCustom::styleText` restyling only the changed range: measure
   the restyle time for 1 typed character in a 3000-line text.
10. UTF-8 round trip of a non-ASCII comment and of CRLF text through
    `setText`/`text`.

Write the summary decisions in `planning/ide/validation/ide-task-3/checks.txt`:
how inlay hints are drawn (EOL annotation or overlay painter), how Ctrl+D
works (native or built), and any measured gap. Register the route but do
**not** add it to `regression-routes.txt`. Task 33 deletes it.

Commit: `test(ide): measure QScintilla capabilities for the Editor`

## Phase IDE1: editor core

### Task 4: `FeLexer`, the per-line tokenizer

Tier B. Size: 2 pure files, 1 test suite.

Read:

- the plan, section 4 and IDE-3;
- `gui/authoring/sourceimport.h` lines 1-80;
- `gui/authoring/keywordcatalog.inc` (format only: the first 40 lines);
- the `lex.comments`, `lex.lines`, `lex.numbers` and `lex.strings` rows of
  `gui/authoring/coverage.csv` (their `exclusion_reason` text holds the
  measured lexer rules).

Interface (`gui/ide/felexer.h`, namespace `Ide`):

```cpp
enum class Tok : quint8 { Space, Comment, Number, String, Identifier, Keyword, SectionWord,
    Attribute, Command, MathFunction, Macro, Operator, Bracket, Continuation, Invalid };
enum class Region : quint8 { Header, Vertices, Edges, Faces, Bodies, Read, Script };
struct Token { int begin; int length; Tok kind; };
struct LineState {               // carried from the end of one line to the next
    Region region=Region::Header;
    bool inBlockComment=false;
    bool spliced=false;          // previous line ended with a code backslash
    quint16 braceDepth=0;        // { } depth in Read/Script
    quint16 parenDepth=0;        // ( ) depth, for continuation across lines
    bool operator==(const LineState &) const = default;
};
struct LexedLine { QVector<Token> tokens; LineState end; bool rowStart=false; int label=-1; };
class FeLexer {
public:
    explicit FeLexer(bool script=false);      // script: .cmd, starts in Region::Script
    LexedLine lexLine(QStringView text, const LineState &begin) const;
    static bool isSectionWord(QStringView word, Region *region);
};
```

Rules (tests for each):

- `//` to end of line is a comment, except inside a string.
- `/*` opens a block comment that ends at the first `*/`, across lines.
- A string is `"..."` with the `\"` escape, on one line. An unterminated
  string is `Invalid` to the end of the line.
- A number is decimal, real with an optional `e`/`E`/`d`/`D` exponent, a hex
  `0x...` literal or a binary `...b` literal (per `lex.numbers`).
- Words are matched case-insensitively against the catalog:
  - section words (`vertices`, `edges`, `faces`, `facets`, `bodies`,
    `read`) at the start of a line in a datafile, with an optional trailing
    colon, are `SectionWord` and change `region`;
  - `mathfunc*` words are `MathFunction`;
  - in the Read or Script region, `command_keywords` words are `Command`;
  - in an element region, words of the element's attribute context from
    `contexts.csv` are `Attribute` (until Task 5 lands, use
    `datafile_keywords`);
  - other catalog words are `Keyword`.
- A word that follows `#define` on the same line is `Macro`. Later uses of
  that name are coloured by `FeIndex` (Task 12), not by the lexer.
- In an element region, a line whose first non-space token is an integer
  sets `rowStart=true` and `label`. Any other line continues the row above.
- A backslash that is the last non-space character of code (not in a
  comment) is `Continuation` and sets `end.spliced`.
- `{ } ( ) [ ]` are `Bracket` and update the depths. Depths never go below 0.
- `.cmd` files (`script=true`) never change region on section words.

Tests (`gui/tests/test_felexer.cpp`, suite `felexer`): one case per rule,
plus a whole-file test. Lex `fe/mound.fe` line by line. Check that lines 18, 32, 50, 58 and 61 are `SectionWord` lines with the regions
Vertices, Edges, Faces, Bodies and Read, that line 52's label is 2, and that lexing
the file twice from a cached `LineState` gives identical results.

Commit: `feat(ide): add the per-line datafile tokenizer`

### Task 5: Keyword contexts table

Tier C. Size: 1 CSV, 1 generator change, 2 pure files, 1 test suite.

Read:

- the plan, IDE-4 and section 5.4;
- `gui/authoring/generate_keyword_catalog.py` (all);
- `doc/datafile.htm`: search for `<a name=` and read the vertex, edge, face
  and body attribute sections, plus the constraint, boundary, quantity and
  method_instance sections;
- `gui/authoring/methodcatalog.h`.

Steps:

1. Write `gui/ide/contexts.csv` with the columns
   `context,keyword,kind,manual_anchor,note`. Contexts: `header`,
   `vertex_attr`, `edge_attr`, `face_attr`, `body_attr`, `constraint_block`,
   `boundary_block`, `quantity_decl`, `method_instance_decl`,
   `quantity_method`, `read`, `script`. Each keyword cites the anchor where
   `doc/datafile.htm` or `doc/commands.htm` documents it.
2. Extend `generate_keyword_catalog.py` with a `--contexts` mode. It writes
   `gui/ide/contextcatalog.inc` from the CSV and fails if a keyword is not in
   the `src/datafile.lex` tables. Commit the generated file; the build does
   not run Python.
3. Write `gui/ide/fekeywords.h/.cpp` with these functions:
   - `const QVector<KeywordInfo> &keywords(Context)`;
   - `std::optional<KeywordInfo> lookup(QStringView word, Context)`;
   - `QStringList suggestions(QStringView word, Context, int maxDistance=2)`
     (Damerau-Levenshtein, case-insensitive, sorted by distance then name).
4. Switch `FeLexer` to the element attribute contexts.

Tests (`fekeywords`):

- every context has at least 1 keyword;
- `no_refne` suggests `no_refine` in `edge_attr`;
- `volume` is in `body_attr` but not in `edge_attr`;
- every `contexts.csv` keyword is in `keywordcatalog.inc`;
- every anchor exists in its `doc/*.htm` file.

Commit: `feat(ide): add keyword contexts from the engine tables`

### Task 6: `DocumentState` and byte-exact files

Tier A. Size: 3 pure files, 1 test suite.

Read: the plan, IDE-6 and IDE-8.

Interface (`gui/ide/documentstate.h`, `gui/ide/textedit.h`):

```cpp
struct TextEdit { qsizetype begin=0, end=0; QString replacement; };   // UTF-16 offsets in the editor text
QString applyEdits(const QString &text, QVector<TextEdit> edits);    // sorted, non-overlapping; asserts otherwise
class DocumentState {
public:
    static DocumentState fromBytes(const QByteArray &bytes, const QString &path);
    QString text() const;                         // editor text, LF newlines
    QByteArray toBytes(const QString &text) const; // original encoding, original newline per surviving line
    QString encodingName() const;                 // "UTF-8", "UTF-8 BOM" or "System"
    QString newlineName() const;                  // "LF", "CRLF" or "Mixed"
    quint64 revision=0;
    QByteArray appliedSha256; quint64 appliedGeneration=0;
    QByteArray savedSha256; QDateTime diskStamp;
    bool dirty(const QString &text) const;        // toBytes(text) hash != savedSha256
    bool inSync(const QString &text, quint64 sessionGeneration) const;  // IDE-6
};
```

Rules:

- Invalid UTF-8 bytes decode as the system 8-bit codepage
  (`QStringDecoder::System`) and encode back the same way.
- A BOM is kept.
- The newline of each original line is kept by line index. A new line takes
  the file's majority newline. A file without a trailing newline stays
  without one.
- `inSync` is true only when the bytes hash to `appliedSha256` and
  `sessionGeneration==appliedGeneration`.

Tests (`documentstate`):

- every `fe/*.fe` and `fe/*.cmd` file satisfies
  `toBytes(text())==bytes` exactly;
- a CRLF file stays CRLF after one edit;
- a mixed file keeps its mixed newlines;
- a no-trailing-newline file stays that way;
- a Latin-1 comment byte survives;
- `inSync` cases.

Commit: `feat(ide): keep editor files byte for byte`

### Task 7: `FeEditor` and `FeStyler`

Tier B. Size: 4 widget files, unit test for the palette.

Read:

- the plan, sections 5.2 and 5.3, and the Task 3 checks;
- `gui/theme.h`;
- `gui/theme.cpp`: search for `Tokens dark`;
- the mockup CSS variables `--sec` to `--str`.

Steps:

1. `FeStyler : QsciLexerCustom`:
   - `styleText` lexes the changed lines with `FeLexer`, carrying each line's
     `LineState` in `SCI_SETLINESTATE` (packed in 32 bits), and restyles
     forward until a line's end state is unchanged;
   - styles: one per `Tok` plus `ElementLabel`, `Reference`,
     `NegativeReference`, `Parameter`, `MacroUse` and `Procedure` for Task 12;
   - colours: a dark and a light syntax palette in `festyler.cpp`; the dark
     one copies the mockup values;
   - font: `Cascadia Mono`, falling back to `Consolas`, at 10 pt.
2. `FeEditor : QsciScintilla`:
   - margins per 5.3;
   - brace matching (`SloppyBraceMatch`);
   - auto-close of `( [ { "` and `/*` to `*/`, typing over a closer;
   - auto-indent: copy the indent, add 4 spaces after `{` or a block header
     (`constraint`, `boundary`, `quantity`, `method_instance`), and remove 4
     at a `}`;
   - comment toggles;
   - the key bindings of 5.2 that need no index;
   - multi-cursor settings from the spike;
   - Ctrl+D as measured in Task 3;
   - the change bar driven by a line diff against `DocumentState`'s saved
     text.
3. Re-apply the palette on `Theme` scheme changes (the `themeScheme`
   property change in `shell.cpp`).

Tests (`festyler`, pure helper `festylerpalette.cpp`): every syntax colour
has `Theme::contrast` ≥ 4.5 against the editor background in both schemes.

Commit: `feat(ide): add the QScintilla editor with datafile styles`

### Task 8: Editor workspace shell

Tier C. Size: about 8 widget files and Shell wiring.

Read:

- the plan, sections 1 and 5.1;
- `gui/author.cpp` lines 540-600 (the `workspaceMode` combo) and 748-770
  (`setAuthorMode`);
- `gui/fluid/designworkspace.cpp`: search for `workspaceChosen`;
- `gui/ribbon.cpp` lines 20-100;
- `gui/ribbonmodel.h`;
- `gui/shell.h`: search for `followWorkspaceFile`.

Steps:

1. `Ide::EditorWorkspace` builds the docks and areas of 5.1 with their
   object names. Empty panels show a one-line placeholder. It owns
   `QVector<EditorDocumentTab>` (one `FeEditor`, one `DocumentState`, a
   path).
2. File handling: Open, Save, Save as, Save all and Close, with an unsaved
   prompt. Disk change detection runs on focus and prompts Reload or Keep.
   Recent files are kept in `QSettings` key `ide/recent`. The project tree
   is a `QFileSystemModel` rooted at the opened file's folder, filtered to
   `*.fe *.cmd *.txt`.
3. Rename the workspace entry "Author" to "Editor" in the `workspaceMode`
   combo and in `ribbon.cpp`'s workspace menu. Index 1 shows
   `EditorWorkspace`'s docks and hides the Author docks. Leave the old
   Author code in place, hidden behind the same index, until Task 33.
   `setAuthorMode(true)` is no longer called from the selector.
4. Add the ribbon tab "Editor" with the groups File, Edit, Navigate, Insert,
   Run and View, in the mockup's order. Each button is an `ActionSpec` in
   `actions.cpp` with id `editor.<name>`, a `gui/user-guide.html#editor`
   anchor and capability key `always`. A button whose card is not done yet
   is disabled with the reason "arrives in Task N".
5. Status bar fields from 5.1, updated from the current tab.
6. `followWorkspaceFile(1)` opens the session's current `.fe` in the Editor
   when the user switches workspace (the same rule as Author had).

Check: build. The `layout` and `designworkspace` routes still pass.

Commit: `feat(ide): add the Editor workspace in place of Author`

### Task 9: Route `ide-editor` and checkpoint A

Tier B. Size: 1 route.

Read: the plan, sections 5.1 to 5.3; `gui/verify_channelauthoring.cpp`
lines 1-80 (capture helpers); `gui/verifycapture.h`.

Write `gui/verify_ideeditor.cpp` with route `--verify-ide-editor DIR`, using
the production controls only. It records these checks:

- opens `fe/mound.fe`: tab title, encoding `UTF-8`, newline name;
- the lexer styles at the section words of lines 18, 32, 50, 58 and 61;
- folds the vertices section and checks that lines 19-30 are hidden;
- types `x` with 4 carets on lines 23-26 (vertices 5-8) and checks 4 inserts, then undoes
  them in one step;
- Alt+drag selects a column;
- bracket match at line 9: the caret after `(` highlights the matching `)`;
- Ctrl+/ toggles a comment on line 7 and back;
- auto-indent after `{` in the read section;
- saves to a temporary copy, and the bytes equal the original after undo;
- edits, then saves, and only the edited line's bytes differ;
- dark and light captures of the full window, plus `editor-detail.png`
  (the editor region).

Checkpoint A: put the captures with a short `README.md` (what each shows
against the mockup) in `planning/ide/validation/checkpoint-A/`. Stop for the
user's approval.

Commit: `test(ide): verify the Editor core in the real window`

## Phase IDE2: language service

### Task 10: `FeIndex`

Tier C. Size: 2 pure files, 1 test suite.

Read:

- the plan, section 4 and IDE-3;
- `gui/authoring/sourceimport.h` (all);
- `gui/authoring/modeldocument.h`: search for `struct Vertex`,
  `struct Edge`, `struct Facet`, `struct Body`, `struct Declaration`,
  `ModelSettings`.

Interface (`gui/ide/feindex.h`):

```cpp
enum class SymbolKind { Parameter, Macro, Constraint, Boundary, Quantity, MethodInstance,
    ExtraAttribute, Procedure, Function, Variable, Vertex, Edge, Face, Body, Section, File };
struct Range { int line=0, column=0, endLine=0, endColumn=0; };   // 0-based, UTF-16 columns
struct Symbol { SymbolKind kind; QString name; Range definition; Range selection; QString detail; int parent=-1; };
struct Reference { int symbol; Range range; bool negative=false; QString role; };  // role: tail, head, edge, face, use
struct ElementRow { SymbolKind type; int label; int line; int symbol; QVector<int> refs; QStringList attributes; };
struct ModelShape { QString representation="soapfilm"; QString order="linear"; int lagrangeOrder=1; int spaceDimension=3; };
struct IndexDiagnostic { int severity; QString code; QString message; Range range; };
class FeIndex {
public:
    static FeIndex build(const QString &text, const QString &path, bool script, quint64 revision);
    quint64 revision=0;
    ModelShape shape;
    QVector<Symbol> symbols; QVector<Reference> references; QVector<ElementRow> rows;
    QVector<IndexDiagnostic> diagnostics;            // import diagnostics mapped to ranges
    QVector<QPair<QString,QString>> includes;        // spelling, resolved path
    int symbolAt(int line, int column) const;        // definition or reference under a position, -1 if none
    QVector<int> referencesTo(int symbol) const;
    int findElement(SymbolKind type, int label) const;
};
```

Rules:

- Build `Authoring::SourceDocument::importRoot` on the bytes. Where it has
  a valid document, take definition ranges from its `SourceLink`s.
- Always run the section scan over `FeLexer` lines, so a text with import
  errors still produces sections, rows, labels and references.
- Read-section procedures (`name := { ... }` and `procedure name(...) { }`)
  and functions are found by a brace-matched scan. Their bodies are ranges
  for folding and for the ▶ gutter.
- Labels and references are integers resolved within the file. A reference
  to a missing label is kept with `symbol=-1` for lint.
- `build` is pure and thread safe (no globals, no Qt widgets).

Tests (`feindex`) on `fe/mound.fe`:

- 12 vertices, 16 edges, 6 faces, 1 body;
- the symbol `angle` (Parameter) and the macro `WALLT`;
- constraint 1 with its range on lines 11-16;
- 6 procedures in read;
- `referencesTo(vertex 6)` gives 3 edge references;
- face 2's refs are `2 11 -6 -10` with negatives flagged;
- the shape is soapfilm, linear, 3.

Also: `fe/cube.fe`, a string model in `fe/`, and a torus file in `fe/`, each
indexed without import diagnostics. A text with a broken line still gives
the 4 sections. Measure the build time for the largest file in `fe/`.

Commit: `feat(ide): index datafile symbols, elements and references`

### Task 11: Topology resolution

Tier A. Size: 2 pure files, 1 test suite.

Read: the plan, section 6 item 3, and `feindex.h`.

Interface (`gui/ide/fetopology.h`):

```cpp
struct LoopResult { QVector<int> vertices; bool closed=false; int breakIndex=-1; QString why; };
LoopResult faceLoop(const FeIndex &, int faceRow);          // signed edges to a vertex chain
QVector<int> verticesOfEdge(const FeIndex &, int edgeRow);  // {tail, head}
bool bodyCloses(const FeIndex &, int bodyRow, QString *why); // each edge used once in each direction
QVector<TextEdit> flipSignFix(const QString &text, const FeIndex &, int faceRow, int refIndex);
QVector<TextEdit> reverseLoopFix(const QString &text, const FeIndex &, int faceRow);
```

Rules:

- Edge `e` means tail→head and `-e` means head→tail.
- A loop is closed when each edge's start equals the previous edge's end
  and the last end equals the first start. `breakIndex` is the first
  reference whose start does not match.
- Simplex faces list vertices directly, so they are always "closed".
- `bodyCloses` counts each edge's signed uses over the body's signed faces.
  The result is closed when every edge's sum is 0. Faces with the `fixed`
  attribute or `density 0` are not exempt; the user must decide.
- The fixes keep spacing and replace only the reference token.

Tests (`fetopology`):

- the 6 faces of mound give the chains in the mockup;
- changing `-6` to `6` breaks face 2 at index 2, with the why text from
  card D;
- `flipSignFix` restores it;
- `reverseLoopFix` on face 1 gives `9 5 -10 -1`;
- body 1 of `fe/cube.fe` closes; mound's body 1 does not (its bottom is the
  table constraint) and returns the why text.

Commit: `feat(ide): resolve face loops and body closure`

### Task 12: Semantic overlay, outline and breadcrumbs

Tier B. Size: 3 widget files, wiring.

Read: the plan, sections 3 and 5.1; `feindex.h`; `festyler.h`; the mockup's
outline and breadcrumb markup.

Steps:

1. `EditorWorkspace` runs `FeIndex::build` on a worker `QThread` 250 ms
   after the last edit. A result is dropped when its revision is not the
   current one.
2. `FeStyler` applies semantic styles from the index: element labels,
   references (negative ones in their own style), parameters, macro uses and
   procedure names.
3. Outline (`ideOutline`): Declarations (parameters, toggles, macros,
   constraints, boundaries, quantities), then the element sections with
   counts and error counts, then Read with procedures. The detail column
   follows the mockup. Clicking a row moves the caret, and moving the caret
   selects the row.
4. Breadcrumbs (`ideBreadcrumbs`): file › section › element or block ›
   token. Each crumb opens a menu of its siblings. The right side shows
   `ModelShape`.
5. Fold summaries (⑦): a folded section line shows
   `⋯ N vertices · k on constraint c · m fixed` as an inlay, using the
   spike's hint mechanism.

Check: build; `ide-editor` passes; a unit test for the outline model
(`ideoutline`, pure `outlinemodel.cpp`) on mound gives the mockup's top
level.

Commit: `feat(ide): add semantic colours, outline and breadcrumbs`

## Phase IDE3: writing help

### Task 13: Completion engine

Tier C. Size: 2 pure files, 1 test suite.

Read: the plan, section 5.4; `fekeywords.h`; `feindex.h`;
`gui/authoring/methodcatalog.h`; `planning/gui/protocol.md` lines 421-449
(`values.symbols`).

Interface (`gui/ide/fecompletion.h`):

```cpp
struct CompletionContext { QString contextName; QString prefix; int replaceBegin; int replaceEnd; QString expecting; };
struct CompletionItem { QString label, insertText, kindTag, detail, manualAnchor; int rank; bool snippet=false; };
CompletionContext detectContext(const QString &text, const FeIndex &, int line, int column);
QVector<CompletionItem> complete(const CompletionContext &, const FeIndex &,
                                 const QJsonArray &engineSymbols, const QStringList &files);
```

Rules:

- `expecting` names the slot:
  - `keyword`;
  - `attribute:<element>`;
  - `ref:vertex`, `ref:edge`, `ref:face`;
  - `number:constraint`, `number:boundary`;
  - `name:quantity`;
  - `method`;
  - `command`;
  - `file`.
- The slot comes from the region, the row's token position and the previous
  word.
- Ranking per 5.4.
- Method items carry the element type tag and the ∇/H marks from the
  catalog.
- A reference slot lists labels with their detail (`tail→head` or the loop)
  and offers negatives in faces and bodies.
- Engine symbols are used only for read and script slots.

Tests (`fecompletion`):

- card A: edge 13's row (line 45) after `9 10 co` gives `constraint` first;
- after `constraint ` gives `1` with the detail `table top (x3 = 0)`;
- card B: after `method fac` gives facet methods only, and
  `facet_2form_integral` has no H mark;
- a face row slot gives edges with negatives;
- read after `ref` gives `refine`;
- `read "mou` lists `mound_sweep.cmd` from a test file list;
- the budget is measured.

Commit: `feat(ide): add context completion for datafiles and scripts`

### Task 14: Completion popup, structure help and snippets

Tier B. Size: 4 widget files, 2 pure files, snippet JSON, tests.

Read: the plan, sections 5.4 to 5.6; `fecompletion.h`; mockup cards A, B, C
and L.

Steps:

1. `CompletionPopup` (`ideCompletion`): a list with kind tags in the mockup
   colours, a right-aligned detail, and a documentation pane.
   - Keys: Up, Down, PgUp, PgDn, Enter, Tab and Esc.
   - Accepting replaces `[replaceBegin, replaceEnd)` with `insertText` in
     one undo step, and applies it to every caret.
2. `StructureHelp` (`ideStructureHelp`): opens on Ctrl+Shift+Space and on
   entering a shaped block. It lists the parts, each ✓ or ○, from a pure
   `blockShape(const FeIndex&, int line)` in `fehover.cpp`.
3. `Ide::Snippet` parser (`snippets.cpp`, pure): the syntax of 5.6. Expand
   against a `SnippetEnv { int dim; QHash<QString,int> nextLabel; QString indent; }`.
   - `FeEditor` keeps the tab stops as indicators. Tab and Shift+Tab move
     between them, mirrors update live, and Esc ends the snippet.
4. Built-in `gui/ide/snippets/*.json` (the list in 5.6), compiled in with
   `qt_add_resources`. User snippets come from `%APPDATA%`.
5. Snippets appear in completion with `snippet=true`. The ribbon's Insert
   group inserts them.

Tests (`snippets`):

- the contact-angle wall at dim 3 gives the 6 lines of card L, with
  constraint 2 when 1 exists;
- `${repeat:i}` at dim 2 gives 2 lines;
- mirrors;
- an invalid snippet is refused with a message.

Commit: `feat(ide): add completion popup, structure help and snippets`

### Task 15: Manual index

Tier B. Size: 2 pure files, 1 test suite.

Read: the plan, section 5.5; `gui/install.h`; search `gui/shell.cpp` for
`help` viewer opening (`openManual` or the `QTextBrowser` anchor call) and
read 40 lines.

Interface: `struct Topic { QString file, anchor, title, text; };` and
`class ManualIndex { static ManualIndex load(const QString &docDir);
const Topic *find(const QString &keyword) const; QVector<const Topic*> search(QStringView) const; };`

Rules:

- Anchors are `<a name="x">` or an `id="x"` attribute.
- Text runs to the next anchor or `<h1>`-`<h4>`, with tags and entities
  decoded, whitespace collapsed and a cap of 600 characters.
- A keyword finds its topic through `contexts.csv` `manual_anchor` first,
  then an anchor of the same name.

Tests (`manualindex`) on the real `doc/`:

- `hessian` finds `commands.htm`;
- `no_refine` finds `datafile.htm`;
- every `contexts.csv` anchor resolves;
- loading takes under 300 ms.

Commit: `feat(ide): index the local manual for hover and F1`

### Task 16: Hover cards and F1

Tier B. Size: 2 widget files, 1 pure file, tests.

Read: the plan, section 5.5; `feindex.h`; `fetopology.h`; `manualindex.h`;
mockup hover markup and card I.

Steps:

1. `fehover.cpp` (pure) returns `HoverRecord { title; rows (label,value); footerActions; manualAnchor; }`
   for elements, symbols, macros (the expansion text only), keywords and
   methods. A session row is filled only when the caller passes
   `inSync=true` and a published value.
2. `HoverCard` (`ideHover`) renders the record in the mockup layout. The
   timing follows 5.3.
3. F1 opens the topic's page and anchor in the existing help viewer.
4. Warning rows: a keyword whose topic has a known requirement says so,
   for example `hessian` with a no-Hessian method in the file (card I).

Tests (`fehover`):

- hover on `-10` in face 2 gives the mockup rows;
- macro `WALLT` gives `(-cos(angle*pi/180))` and no value;
- with `inSync=false`, no session row.

Commit: `feat(ide): add hover cards and F1 manual lookup`

### Task 17: Route `ide-writing` and checkpoint B

Tier B. Size: 1 route.

Write `gui/verify_idewriting.cpp` with route `--verify-ide-writing DIR`. It
drives cards A, B, C, I and L in the real window on a temporary copy of
`fe/mound.fe`, with captures of each popup:

- completion accept, with the inserted text checked;
- a method list without the H mark on `facet_2form_integral`;
- the structure help checklist changing as `x2:` and `x3:` are typed;
- the hover card on `-10`;
- F1 opening `commands.htm#hessian`;
- the snippet tab-stop walk, with the final text checked byte for byte.

Measure the completion latency. Checkpoint B goes to
`planning/ide/validation/checkpoint-B/`. Stop for the user's approval.

Commit: `test(ide): verify completion, hover and snippets in the real window`

## Phase IDE4: navigation and search

### Task 18: Definition, references, Back and Forward, bookmarks

Tier B. Size: 2 widget files, wiring.

Read: the plan, sections 5.2, 5.3 and 6 item 2; `feindex.h`; mockup card K.

Steps:

- F12 and Ctrl+click go to the definition. Includes and `read "file"` open
  the target.
- Shift+F12 fills References (`ideReferences`), grouped by role as in
  card K. For a vertex, it adds the faces reached through edges, using
  `fetopology`.
- Alt+F12 shows a peek: an inline read-only `FeEditor` under the line, 8
  lines high.
- Back and Forward keep a 50-entry location stack. A jump of more than 10
  lines, or to another file, pushes.
- Bookmarks (`ideBookmarks`) are stored per file in `QSettings`
  `ide/bookmarks/<path>` as line plus line text. A bookmark re-anchors to
  the same text within ±20 lines after an outside edit.

Check: the unit test `idenavigation` covers the pure location stack and the
bookmark re-anchoring.

Commit: `feat(ide): add definitions, references, history and bookmarks`

### Task 19: Go to anything and symbol search

Tier B. Size: 1 widget file, 1 pure file, tests.

Read: the plan, section 5.2; mockup card H.

`GoToBox` (`ideGoTo`) has the prefixes of card H:

- `@` symbols;
- `v`/`e`/`f`/`b` plus a number for elements;
- `face 7`-style words;
- `:` line;
- `>` editor commands (from `actions.cpp` `editor.*` and the registry
  titles);
- `?` manual topics;
- plain text for project file names.

Matching is fuzzy over a pure `rankMatches(query, candidates)` (subsequence
with gap penalty, case-insensitive). Ctrl+Shift+O and Ctrl+T open it with
`@` prefilled, for the current file and the project index respectively. The
project index builds `FeIndex` for each `*.fe` and `*.cmd` under the project
root on the worker, cached by file stamp.

Tests (`gotobox`): card H's query gives face 7 first; `@gogo` finds the 5
procedures; the ranking is stable.

Commit: `feat(ide): add go to anything and symbol search`

### Task 20: Find and replace, in file and project

Tier B. Size: 2 widget files, 1 pure file, tests.

Read: the plan, section 5.2; mockup card G.

Steps:

1. In-file find bar (`ideFindBar`): text or regex, case, whole word,
   selection-only, highlight all, F3 and Shift+F3, replace one or all in one
   undo step.
2. Project search (`ideSearch`): the options of card G. The scopes are
   declarations, elements, read/.cmd and comments, from `FeLexer` regions
   and token kinds, through a pure
   `search(files, query, options) -> QVector<FileMatches>`.
   - The replace preview shows old and new text.
   - Replace all edits open documents as undoable edits and writes closed
     files byte-exact (IDE-8) after a confirm dialog that lists the counts.

Tests (`fesearch`):

- card G's query skips comment matches when comments are off;
- a regex group replace;
- a CRLF file is rewritten only at the matches.

Commit: `feat(ide): add scoped find and replace across the project`

### Task 21: Rename symbol and renumber elements

Tier C. Size: 2 pure files, 1 widget file, tests.

Read: the plan, IDE-7 and section 6 items 2 and 10; `feindex.h`;
`fekeywords.h`.

Interface (`gui/ide/ferename.h`):

```cpp
struct RenamePlan { QVector<TextEdit> edits; QStringList files; QString refusal; };
RenamePlan renameSymbol(const QHash<QString,QString> &texts, const QHash<QString,FeIndex> &, const QString &file, int symbol, const QString &newName);
RenamePlan renumberElement(const QString &text, const FeIndex &, SymbolKind type, int from, int to);
RenamePlan renumberSection(const QString &text, const FeIndex &, SymbolKind type);   // 1..N in file order
```

Rules:

- Rename refuses when the new name:
  - is a keyword of any catalog table;
  - is a single letter;
  - is not an identifier;
  - clashes, case-insensitively, with an existing symbol.
- Rename edits the bindings only: the declaration and the uses resolved to
  it. It never edits text in comments or strings.
- Renumber refuses an existing target label. It edits the label and every
  reference with its sign.
- `renumberSection` is the quick fix for "labels skip".

`RenamePreview` (`ideRenamePreview`) lists the edits per file with
old→new, then Apply or Cancel. F2 opens it.

Tests (`ferename`):

- renaming `angle` to `theta` gives 6 edits in mound (lines 5, 9, 69, 72, 75
  and 78) and none in the comments on lines 3, 5 and 68;
- renaming to `edges` or `k` is refused;
- renumbering edge 10 to 20 changes line 42 and the `10` and `-10` in faces
  1 and 2;
- `renumberSection(Face)` relabels face 7 as 6.

Commit: `feat(ide): add rename and renumber with preview`

### Task 22: Route `ide-navigation` and checkpoint C

Tier B. Size: 1 route.

Write `--verify-ide-navigation DIR`. It covers:

- F12 from `-10` lands on line 42;
- Shift+F12 on vertex 6 gives the card K groups;
- Alt+Left returns;
- a bookmark survives an edit above it;
- Ctrl+P `face 7`;
- the card G project search, with replace preview and Cancel;
- an F2 rename preview, Apply, then Undo restores the bytes.

Take captures. Checkpoint C goes to `planning/ide/validation/checkpoint-C/`.
Stop for the user's approval.

Commit: `test(ide): verify navigation and search in the real window`

## Phase IDE5: diagnostics and format

### Task 23: Local lint and quick fixes

Tier C. Size: 2 pure files, 1 test suite.

Read: the plan, section 5.7; `feindex.h`; `fetopology.h`; `fekeywords.h`;
`gui/authoring/methodcatalog.h`.

Interface: `struct LintIssue { int severity; QString code, message; Range range; QVector<QPair<QString,QVector<TextEdit>>> fixes; };`
and `QVector<LintIssue> lint(const QString &text, const FeIndex &)`.

Write every rule of 5.7 with a stable code (`IDE-L01`...). The message text
follows the mockup's Problems rows. Severity: error for what the engine
would refuse (unknown keyword in a context, undefined reference, duplicate
label, broken loop, `#define` after read), warning for likely mistakes, info
for the rest.

Tests (`felint`):

- one positive and one negative case per rule;
- every `fe/*.fe` gives no error. If a file in `fe/` triggers an error that
  the engine accepts, the rule is wrong: fix the rule, not the file;
- card D's fix order.

Commit: `feat(ide): add local datafile checks with quick fixes`

### Task 24: Preview-engine validation and the Problems panel

Tier B. Size: 2 widget files, wiring.

Read: the plan, sections 5.7 and IDE-5; `gui/authoring/validation.h` (all);
`gui/authoring/validation.cpp` (all, 141 lines).

Steps:

1. Debounce at 1200 ms idle, and run on save and on Validate.
   - Start one `DisposableValidation::startDatafile(bytes, engineExecutable, folder)`
     at a time. A newer revision cancels the running one by deleting it.
   - Never run in large-file mode except on Validate.
   - The status field `ideStatusPreview` shows "checking", "accepted 0.4 s"
     or "rejected line N".
2. Problems (`ideProblems`):
   - merges `felint`, `FeIndex` import diagnostics, the preview's
     `engineDiagnostics` and the session diagnostics from Shell whose
     `source_file` resolves to the document;
   - filters by severity and source;
   - double-click goes to the location, and the lightbulb runs a fix.
3. Engine output (`ideEngineOutput`) shows the preview's stdout and stderr
   verbatim, in two colours.
4. Indicators: squiggles and gutter markers from the merged list.

Check: unit test `problemsmodel` (pure merge and sort); build.

Commit: `feat(ide): validate in a preview engine and list problems`

### Task 25: Formatter

Tier A. Size: 2 pure files, 1 test suite.

Read: the plan, IDE-8 and card F.

Interface:
`struct FormatResult { QString text; bool changed; QString refusal; };`
`FormatResult format(const QString &text, const FeIndex &, int fromLine=-1, int toLine=-1);`

Rules:

- Element rows: align the label right-justified to the section's widest
  label, then two spaces. Vertex coordinates are right-aligned by their
  decimal point per column. Reference columns are right-aligned. Attributes
  are joined by one space, with comments kept where they are, after the
  attributes, at their original relative spacing of at least two spaces.
- Header blocks: block keywords at column 0, and their sub-lines (`formula:`,
  `e1:` ...) indented 4.
- In read and `.cmd`: indent 4 per `{` depth for lines that begin inside a
  brace block. Leave single-line procedures alone.
- Never touch a line inside a block comment, a continuation line, a string
  or a line holding a `\` splice.
- Guard: lex the input and output, then compare the token sequences without
  `Space` tokens (kind and text). If they differ, refuse with "format would
  change tokens" and return the input.

Tests (`feformat`):

- card F's before and after;
- formatting twice equals formatting once;
- every `fe/*.fe` passes the guard;
- a range format changes only those lines;
- CRLF is preserved through `DocumentState`.

Commit: `feat(ide): format element tables and blocks without changing tokens`

### Task 26: Route `ide-diagnostics` and checkpoint D

Tier B. Size: 1 route.

Write `--verify-ide-diagnostics DIR`. On a temporary copy of `mound.fe`:

- type `no_refne` in place of `no_refine` on line 46 (edge 14);
- the local error appears within 1 s;
- the preview engine rejects at line 46 within 5 s, and the engine text is
  in Engine output byte for byte, matching a fresh `evolver.exe -x` run of
  the same file (exit code and the first diagnostic line);
- the quick fix restores the bytes;
- break face 2, fix it with "flip sign";
- format the edges and check the guard;
- add `#define X 1` after `read` and get an error.

Take captures. Checkpoint D goes to `planning/ide/validation/checkpoint-D/`.
Stop for the user's approval.

Commit: `test(ide): verify diagnostics and format in the real window`

## Phase IDE6: session integration

### Task 27: Apply, Run procedure, Run selection, Run script

Tier B. Size: wiring in `editorworkspace.cpp` and 1 menu.

Read:

- the plan, IDE-5, IDE-6 and section 5.8;
- `gui/shell.h`: search for `dispatch(`, `modelOrigin` and the startup load
  function used by Explore's Open;
- `gui/startup.cpp`: search for `startup.load`.

Steps:

1. Apply (F5):
   - save (asking if dirty);
   - load the saved path with the same startup load the Explore Open uses;
   - after the load's `READY_MAIN`, record `appliedSha256` and
     `appliedGeneration` from the engine state.
   Set `Shell::modelOrigin` to a new value `Editor` (in place of `Author`),
   and update `modelOriginText`.
2. The ▶ gutter and the Run menu (card J), with the state rules of 5.8:
   - Run procedure sends the procedure name as a command;
   - Run selection sends the selected text (or the current line);
   - Run script sends `read "<path>"` for a saved `.cmd`.
   All go through `Shell::dispatch(text, "editor")`.
3. Console (`ideConsole`) mirrors the session transcript (the existing
   console text widget, shared, not duplicated).
4. Status field `ideStatusSession`: "mound.fe applied, rev N", plus
   "text differs" from `inSync`.

Check: build; a unit test for the 5.8 state table as a pure
`runAvailability(state) -> {enabled, reason}` in `runstate.cpp`.

Commit: `feat(ide): apply and run from the Editor through dispatch`

### Task 28: Breakpoints and the debug prompt

Tier C. Size: wiring, port of 21ax logic.

Read:

- the plan, section 5.8;
- `planning/gui/protocol.md` lines 1182-1193;
- `gui/programs.cpp`: search for `breakpointTarget` and read about 120
  lines around it and around `breakpointButton`;
- `gui/verify_debugger.cpp` lines 1-80.

Steps:

- F9 and Ctrl+click in the marker column toggle a breakpoint on a line
  inside a read procedure or a `.cmd` procedure.
  - The command is the engine's `breakpoint <procedure> <line>`, with the
    line number counted the way `breakpointTarget` does today. Copy that
    rule and its comment.
  - Unset uses the same route the Program dock used, including the measured
    limits: `unset_one_breakpoint` is false, so clearing one breakpoint
    follows the existing workaround and says so.
- Markers come from `values.breakpoints`. An inactive entry (procedure
  redefined) is drawn hollow, with the tooltip "procedure redefined".
- At a debug prompt, the Console takes focus. Continue, step and abort are
  buttons that send the ordinary prompt replies the Program dock sent.
  `whereami` is disabled with its published reason.

Check: build; the `debugger` route's engine checks are reproduced in Task 34
(port batch). Here, run a manual smoke: set a breakpoint in `gogo`, run it,
the prompt appears, continue. Record the transcript lines in `checks.txt`.

Commit: `feat(ide): set engine breakpoints from the Editor gutter`

### Task 29: Session hints, preview and inspector

Tier C. Size: 2 widget files, binding rebase.

Read:

- the plan, IDE-6 and section 6 items 5 and 8;
- `gui/authorbinding.cpp` (all, 323 lines);
- `gui/shell.h`: search for `struct AuthorBinding`;
- `gui/inspector.cpp` lines 150-175 and 355-370;
- `gui/scenerenderer.h`.

Steps:

1. Session-value hints: parameter lines show `session: <value>` from
   `values.parameters`, and body rows show
   `session volume <v> · pressure <p>` from `values.bodies`. They are drawn
   only when `inSync`. Values are strings exactly as published, never
   reformatted.
   - Closed-loop hint (card D, plan section 6 item 3; added at checkpoint
     D): the face row under the caret whose loop closes shows
     `⟳ 1→2→6→5`, its vertices in loop order from `fetopology`. It is
     local (no session needed) and drawn as a plain hint. A broken loop
     keeps its red "loop breaks at vertex N" hint instead.
2. Rebase `authorBinding` onto the Editor document: after Apply, bind by
   datafile labels from the `FeIndex` of the applied bytes, in place of
   `authorDocument`'s model. Keep the paging and refusal logic unchanged.
   Rename the Shell functions only where they name Author in user-facing
   text.
3. Model preview (`idePreview`): a `Viewport` instance in a read-only mode,
   or the scene renderer over the session's published geometry when in sync.
   When out of sync, show the last applied geometry with the caption "last
   applied · text differs". It highlights the caret's element through the
   binding (packed IDs with `model_generation`, per the selection rules). A
   click selects and moves the caret. It needs no second GL context type:
   reuse `scenerenderer.cpp`.
4. Inspector (`ideInspector`): the mockup rows for the caret's element.
   Reverse orientation is `reverseLoopFix` (a text edit). "Select in
   Explore" switches workspace and selects through the existing selection
   route.

Check: build; route `binding` still passes (it is adjusted in Task 34 if
triage said `adjust`); manual smoke with captures.

Commit: `feat(ide): show session values and sync the preview with the caret`

### Task 30: Design hand-off and `ProgramRunner`

Tier C. Size: 2 new files, 2 call sites.

Read:

- the plan, section 7.2;
- `gui/fluid/designpanel.cpp`: search for `bool Shell::solveDesignStudy`
  and `bool Shell::detachDesignStudy`, and read both;
- `gui/programs.cpp`: search for `bool ProgramPanel::runProgram`,
  `dispatchRun`, `commandFinished`, `engineDiagnostic` and `pump`, and read
  about 80 lines each;
- `gui/workflow.cpp` lines 530-545;
- `gui/shell.cpp` lines 695-715.

Steps:

1. `gui/ide/programrunner.h/.cpp` (no widgets): `class ProgramRunner` with
   `bool run(const Authoring::ProgramDocument &, QString *why)`,
   `commandFinished`, `engineDiagnostic`, `pump`, `stop()`, `running()` and
   a `status` text.
   - Move the logic of `runProgram`/`dispatchRun` and their guards
     unchanged, except the UI: the checkpoint-first flag becomes a member,
     and the `checkModel` choice becomes a parameter.
   - Shell owns one runner and forwards the same three events to it that it
     forwards to `programPanel` today.
2. `solveDesignStudy` uses the runner, with the same status texts.
3. `detachDesignStudy` opens the generated source as an untitled Editor
   document, without `authorDocument`, and switches to Editor.
4. The MCP `design_solve` path calls `solveDesignStudy`; confirm that with
   `rg -n solveDesignStudy gui` and change nothing else.

Check:

- routes `designworkspace`, `channel-authoring` and `fluid-core` pass;
- the MCP equivalence route `mcp-equivalence` passes;
- a Design Solve on template 01 gives the same final energy string as
  before the change (record both).

Commit: `refactor(gui): run Design solves without the Program dock`

### Task 31: Route `ide-session` and checkpoint E

Tier B. Size: 1 route.

Write `--verify-ide-session DIR`. On a temporary copy of `mound.fe`:

- Apply, then `inSync` is true and `session: 90` shows;
- Run `gogo` through ▶; the final energy in the transcript equals a fresh
  `evolver.exe` piped run of `gogo` on the same file, as a 17-digit string;
- edit `angle` to 45: the hint hides and the status says "text differs";
  Apply shows `session: 45`;
- a breakpoint in `gogo` stops at the prompt, then continue;
- the caret on face 2 highlights the face in the preview, and a preview
  click on a facet moves the caret to its row;
- Run selection of `g 5` is in History with origin `editor`;
- a Design "Detach" opens in the Editor.

Take captures. Checkpoint E goes to `planning/ide/validation/checkpoint-E/`.
Stop for the user's approval.

Commit: `test(ide): verify Editor and session integration in the real window`

## Phase IDE7: removal and release

### Task 32: Minimap, split view and large-file mode

Tier B. Size: 2 widget files.

Read: the plan, IDE-9 and section 5.1; the Task 3 checks.

- Minimap (`ideMinimap`): one bar per line, coloured by the line's dominant
  token class, with the view window and diagnostic dots, as in the mockup.
  Click and drag scroll.
- Split (ribbon View › Split): a second `FeEditor` on the same document
  (`SCI_SETDOCPOINTER`), side by side.
- Large-file mode per IDE-9, with the status text "large file". Test it on a
  generated 50,000-line vertices file in the unit suite `largefile`, which
  checks the pure threshold logic and that `FeLexer` lexes the file in under
  1 s.

Commit: `feat(ide): add minimap, split view and large-file mode`

### Task 33: Remove the Author workspace

Tier C. Size: deletions across about 20 files.

Read:

- the plan, section 7.1;
- `planning/ide/route-triage.csv`;
- `gui/shell.h`: search for each removed member block;
- `gui/CMakeLists.txt`: search for each removed file;
- `gui/viewport.h`: search for `authorMode`.

Steps:

1. Delete the files of 7.1 and `gui/verify_idespike.cpp`, and remove them
   from `CMakeLists.txt`.
2. Remove the Shell members, the `buildAuthorPanel` calls, the author
   overlay in `viewport.cpp`/`.h`, `setAuthorMode`, and the author Undo and
   Redo shortcuts.
3. Replace every remaining `authorDocument`, `programPanel` and `sourceDock`
   use outside `verify_*.cpp`:
   - `session.cpp` lists Editor documents;
   - `contextmenus.cpp` "Open source" raises the Editor;
   - `workflow.cpp` pumps the runner.
4. Do not touch the routes yet. Every route file that no longer compiles is
   removed from the build list in this card and listed in the report, and
   Task 34 deals with it. Routes triaged `retire` are deleted here with their
   `main.cpp` registrations and their `regression-routes.txt` lines.

Check:

- build;
- `rg -n "authorDock|expressionDock|declarationDock|quantityDock|settingsDock|programDock|sourceDock|setAuthorMode" gui --glob '!verify_*'`
  prints nothing;
- the `layout` and `ide-*` routes pass.

Commit: `refactor(gui): remove the Author workspace and its builders`

### Task 34: Port and adjust routes (one card per batch)

Tier B. Size: at most 6 routes per card. Run as Task 34.1, 34.2, … over the
`port` batches P1, P2, … and one final `adjust` batch from
`route-triage.csv`.

Read: `planning/ide/route-triage.csv` (the batch's rows); each route file
in the batch (in 600-line reads); `gui/verify_ideeditor.cpp` (helpers).

For each `port` route:

- Create `gui/verify_ideport_<route>.cpp` with route `ide-port-<route>`. It
  opens or types the same source the old route built, in the Editor, then
  Applies or Runs it.
- Keep the old route's independent engine and fresh CLI comparisons and its
  tolerances, unchanged.
- Delete the old route file and its registration.
- Replace its line in `regression-routes.txt` with the new name.

For each `adjust` route, replace the incidental Author use with the Editor
equivalent and keep the route name.

Check: each changed route passes; `checks.txt` per route lists the old and
new check counts. A dropped check needs a one-line reason; a builder-only
check is acceptable.

Commit: `test(gui): port <batch> routes to the Editor`

### Task 35: Coverage inventories

Tier B. Size: 2 CSVs, regenerated reports.

Read: `planning/ide/coverage-triage.csv`; the header and 5 rows of each
coverage CSV; `planning/gui/validation/V14-coverage.py`, searching for its
status words.

- Apply the triage. `editor` rows get `implementation_status`
  `implemented_ide` and the evidence path of the IDE task route.
  `exclusion` rows get `reviewed_exclusion` and the reason of plan 7.4.
- `sync.text_visual`, `author.*` and `undo.document` describe the Editor
  contract.
- Re-point the `ui_location` of command rows.
- Add `implemented_ide` to `V14-coverage.py`'s accepted statuses if it
  validates them.
- Run it and commit the regenerated `planning/gui/coverage-*.md`.

Check: V14 reports every row classified; the totals are unchanged.

Commit: `docs(gui): move authoring coverage to the Editor`

### Task 36: MCP and agent surfaces

Tier B. Use the repository skill `evolver-mcp-upkeep` if your runtime has
it. Otherwise read `gui/mcp/AGENTS.md`.

Read: `gui/mcp/AGENTS.md`; `doc/agent/research.md`, searching for `Author`.

- `rg -n -i "author|program dock|programPanel" gui/mcp doc/agent .claude/skills`
  and update user-facing words that name the removed workspace.
- Confirm that `design_solve` and `design_apply` still work through Task
  30's runner, by running the MCP equivalence route.
- No tool schema change unless a tool named the Author workspace. If one
  did, report it with NEEDS_CONTEXT before changing a schema.

Commit: `docs(mcp): point agent guides at the Editor workspace`

### Task 37: Documentation

Tier B.

Read: `gui/user-guide.html`, searching for `id="author"` and reading 80
lines; `gui/README.md`, searching for `Author`; `CLAUDE.md` ("Desktop GUI
and the engine bridge"); `gui/AGENTS.md`.

- User guide:
  - replace the "Build a closed cube visually" chapter with "Edit a
    datafile in Editor". It is a task-first walkthrough of the cube: open,
    complete, fold, check, Apply and Run, with the key table of plan 5.2 and
    the session rules of IDE-6;
  - add the anchor `#editor` used by the `editor.*` actions.
- `gui/README.md`: the Editor section, the QScintilla build note and the
  licence note.
- `CLAUDE.md`: add `gui/ide/` and `gui/third_party/qscintilla/` to the
  layout and the GUI process structure. Replace the visual-authoring
  sentence. Name D-238.
- `planning/gui/STATUS.md`: the current state.

Commit: `docs(gui): document the Editor workspace`

### Task 38: Checkpoint F, full regression, numerics and package

Tier B.

Steps:

1. Run the `ide-editor`, `ide-writing`, `ide-navigation`, `ide-diagnostics`
   and `ide-session` routes once more. Make the final tour captures
   (checkpoint F). Stop for the user's approval.
2. After approval, run
   `planning/gui/validation/regressions.ps1 -Build build-ide-gui -Engine bin/evolver-engine.exe`
   for every route, plus `24-numerical.py` and `V14-coverage.py`. Record
   the pass counts in `planning/ide/validation/ide-task-38/checks.txt`. A
   failure is fixed in a follow-up card, never by widening a tolerance.
3. Run `packaging/windows/stage.ps1` and `selftest.ps1`. Check that the
   NOTICES include QScintilla and the GPL statement, that
   `Qt6PrintSupport.dll` is staged, and record the new package hashes. Do
   not publish.
4. Ask the user to choose the repository's top-level licence file for the
   open-source release, since the GUI is now GPL-3.0. Do not add one without
   their choice.

Commit: `test(ide): pass the full regression and stage the package`

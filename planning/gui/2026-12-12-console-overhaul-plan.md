# Console overhaul plan (proposed D-274)

Status: proposed 2026-12-12, revised 2026-12-13. Not started. Allocate the
decision number against the merged branch before Task 1 lands.

Revision 2026-12-13: Task 24 now says how the history popup bolds the
matching text (the shared completion delegate drew labels plain, so "bold"
had no implementation path). New Phase 6 (Tasks 26-30) adds motion for
folding, panels, popups and card state, plus general polish. The old Phase 6
is now Phase 7 (Tasks 31-34).

The GUI Console (bottom dock, `consoleDock`) is the user's direct line to the
engine. It works, but it reads like a debug log: a proportional font breaks
the engine's column output, every local note is bracketed text, warnings can
flood thousands of identical lines, and the command line is a bare
single-line field. This plan makes the Console look and behave like a modern
terminal while keeping every rule that makes it safe: one input path
(`Shell::dispatch`), a plain-text document that verify routes and AI help
read unchanged, and the engine as the only authority.

## Findings that drive the plan

Read from the code on 2026-12-12.

| # | Finding | Where |
|---|---|---|
| F1 | Transcript and command line use the UI's proportional font. `v`, `list`, `histogram` and quantity tables lose their columns. | `gui/shell.cpp:270`, no `setFont` |
| F2 | Highlighting colours whole lines by class only. Keywords, numbers, strings and names inside a line are plain. The command line colours lint issues but not syntax. | `gui/console/consoleinput.cpp` `TranscriptHighlighter::highlightBlock`, `applyFormats` |
| F3 | Local notes (`[help]`, `[Console]`, `[AI help]`, `[... not sent ...]`) are bracketed text, styled only muted or accent. `help console` dumps 11 lines of `[Console]` text. | `gui/console/shellconsole.cpp:210-227` |
| F4 | Repeated warnings flood the view: 2229 "Zero area for facet" lines in one fluid solve (fix ledger, line 492). With the 2000-block cap they also evict the useful lines. | `gui/shell.cpp:272`, `engine->output` |
| F5 | The hint label under the command line appears and disappears, so the layout jumps. The code works around the scroll jump instead of preventing it. | `gui/console/shellconsole.cpp:90-108`, `gui/shell.cpp:337` |
| F6 | The prompt is a fixed `>` label. When the engine waits for a reply (`engine->inputContext()` not empty) only the placeholder changes. | `gui/shell.cpp:320` |
| F7 | Command cards show outcome and, after `g N`, Area/Energy/Scale. They show no duration, no live progress, no copy or rerun, and no Stop for a running card. | `gui/console/transcriptview.cpp:601-716` |
| F8 | No find in the transcript, no filter for errors, no font zoom, no wrap toggle, no export. Clear and fold live only in the right-click menu. | `gui/shell.cpp:278-315` |
| F9 | Paths, manual anchors (`doc/x.htm#y`) and error numbers in output are not clickable. | — |
| F10 | `TranscriptView::cardAt` walks blocks backwards and forwards on every paint, for every card in view. Cost grows with card length (a 2000-line `g 1000`). | `gui/console/transcriptview.cpp:476-502, 620-636` |
| F11 | The command line is one line. Procedure bodies and `{ ... }` blocks must be typed on one line or sent from the Editor, though `Engine::submit` already accepts multi-line text up to 1 MB. | `gui/engine.cpp:153-183` |
| F12 | History is prefix-filtered with Up/Down only. No search inside history. | `gui/console/consoleinput.cpp:132-151` |
| F13 | An empty Console shows nothing useful before the first command. | — |
| F14 | `--verify-console` did not finish in 240 s off-desktop on the 2026-12-12 `bin/` build (`checks.txt` empty, only `ghost.png` and `lint.png` written). Check before Phase 1. | `gui/verify_console.cpp` |

## Goals

1. Engine output reads as it does in a real terminal: monospace, aligned, coloured by token.
2. The Console tells the user what happened at a glance: per-command cards with outcome, duration, live progress and values.
3. Noise collapses: repeated lines group, notes look like notes, and errors stand out with an Explain action.
4. Common terminal habits work: Ctrl+F, Ctrl+R, Ctrl+wheel zoom, Shift+Enter for multi-line, clickable links, copy and rerun.
5. No regression in safety, latency or the plain-text contract.
6. State changes move, not jump: folds open and close, bars and popups slide and fade, card status changes cross-fade. Motion never delays a command or hides the true state from a route.

## Non-goals

- No ANSI escape parsing. The engine emits none.
- No second input path, no local command execution, no change to protocol v1.
- No change to the CLI `evolver.exe` terminal. A later plan can add readline colours there.
- No rich-text document. All visuals are display-only on a plain-text `QTextDocument`.

## Global Constraints

These apply to every task. The task-brief script prepends this section.

- Read `gui/AGENTS.md` and `gui/ARCHITECTURE.md` before editing anything in `gui/`.
- Every engine command leaves through `Shell::dispatch`. Never call `Engine::submit` from new code. Never add a second parser or input path.
- The transcript document stays plain text. Visual changes go in `TranscriptView::paintEvent`, `QSyntaxHighlighter` formats, block visibility or `QTextBlockUserData`. `transcript->toPlainText()` must return the same text as before the change for the same session. Verify routes, AI help (`askConsoleAi` reads the last 40 blocks) and `Assist::addConsoleMenuItems` depend on it.
- Local notes keep their bracket prefix in the document (`[help]`, `[Console]`, `[AI help`, `[execution `). Rendering may hide or restyle the prefix; it must not delete it.
- Colours come from `Theme::tokens(Theme::current())` only. No literal colours in widget code. Text colours on their background must reach 4.5:1 (`Theme::contrast`); add a unit check for each new token pair.
- Motion uses `gui/motion.h` and `gui/motionwidgets.h` helpers and honours reduced motion (`Motion::duration` returns 0 when motion is off). Never write a literal millisecond count. Tasks 3-25 apply state changes instantly; Phase 6 adds the motion in one place per mechanism, so do not hand-roll animations in earlier tasks. Earlier tasks must route every fold or unfold through `TranscriptView::setFolded` (no direct `setVisible` on card blocks elsewhere) so Task 26 can animate them all.
- Motion is presentation only. The document, block visibility, hotspots and object state reach their final value in the same event-loop turn as the click or key; only the picture catches up. Verify routes run with motion Off (`Motion::lockForVerification` in `gui/main.cpp:374`), so existing checks stay deterministic.
- Settings keys go under `console/` through `appSettings()`. Verify runs must not read or write them: gate on `persistentHistory()` in `gui/console/shellconsole.cpp:65`.
- Object names given in a task are exact. Verify routes and the agent UI inventory (`gui/assist/uiinventory.cpp`) find widgets by them.
- Code style: match the file. Qt 6.8, C++17; `gui/console/*` uses a compact style (no spaces around `=` or after `if`, four-space indent). Comments explain why, at the density of the surrounding code.
- New `.cpp` files must be added to `gui/CMakeLists.txt` next to the existing console line (`gui/CMakeLists.txt:600-603`); pure logic also goes into `evolver-gui-unit`.
- Per task: build `evolver-gui` and `evolver-gui-unit`, run `evolver-gui-unit` filtered to the console tests, and run only the route named in the task. Run GUI routes off-desktop: `Start-Process bin\evolver-gui.exe -ArgumentList '--verify-console',$dir,'-qwindowgeometry','1400x900+-4000+-4000'`. Never use an offscreen or headless Qt platform.
- Copy each rebuilt executable into `bin/` and check it with `cmp` (root `CLAUDE.md`).
- Record any broken control you meet in `planning/gui/fix-ledger.md`.
- Commit per task with a message naming the task: `console: Task N <title>`.

Tiers: **A** transcribe (code given), **B** integrate (clear spec, judgment on placement), **C** judgment (needs high effort or Opus).

## Phase overview

| Phase | Theme | Tasks | Gate |
|---|---|---|---|
| 0 | Baseline and route health | 1-2 | `--verify-console` passes; baseline captures saved |
| 1 | Typography and colour | 3-6 | Screenshot review: light and dark |
| 2 | Cards that report | 7-11 | Screenshot review: running, finished, failed, cancelled cards |
| 3 | Noise control | 12-15 | Fluid solve flood test; screenshot review |
| 4 | Terminal habits | 16-21 | Interaction table walk-through |
| 5 | Command line | 22-25 | Screenshot review of prompt states |
| 6 | Motion and polish | 26-30 | Slow-motion frame strips in Full, Reduced and Off; frame-time budget |
| 7 | Performance, accessibility, finish | 31-34 | Full regression batch, numerics, package once |

Stop for the user's screenshot approval at the end of Phases 1, 2, 3, 5 and 6.
Run the full regression batch only in Phase 7.

## Visual target

```
┌ Console ─────────────────────────────── [⌕] [≡ errors] [⤓] [A- A+] [⋯] ┐
│ ┃ ▾ g 50                    50 iterations · Energy 4.2147 · 1.8 s  ✓ ok │
│ ┃    1. area: 4.98213 energy: 4.98213 scale: 0.2                         │
│ ┃   ...                                    ▁▂▃▅▆▇█ (energy sparkline)    │
│ ┃ ▸ r                                               0.1 s  ✓ ok · 3 lines│
│ ┃ ▾ print nonsense                                          ✗ error      │
│ ┃   Error 2034: Undefined variable nonsense       [Explain] [Copy]       │
│ ┃   Zero area for facet 12                        ×2229                  │
│ ⓘ  help refine — Subdivide facets and edges. Manual: refine  ↗          │
├──────────────────────────────────────────────────────────────────────────┤
│ evolver ❯ refine edges where length > 0.3▏                               │
│ refine — subdivide edges and facets                    Ctrl+R history    │
└──────────────────────────────────────────────────────────────────────────┘
```

---

## Phase 0: Baseline and route health

### Task 1: Make `--verify-console` finish and record a baseline

Tier: C

Read:
- `gui/verify_console.cpp` (whole file, about 390 lines)
- `gui/main.cpp:600-640` (route option parsing)
- `planning/gui/validation/regressions.ps1` and `regression-routes.txt`
- `planning/gui/fix-ledger.md` open entries mentioning the Console

Problem: on 2026-12-12 the route ran 240 s off-desktop and wrote only `ghost.png` and `lint.png`; `checks.txt` stayed empty (F14).

Steps:
1. Run the route off-desktop with a 600 s limit and capture stderr. Find the check where it stalls (add `qInfo()` progress lines if needed, then remove them).
2. Fix the cause in the route or the product, whichever is wrong. If the product is wrong, add a fix-ledger entry.
3. Add a final capture: after the last check, save `shell.grab()` as `window.png` and `shell.consoleDock->grab()` as `console.png` (the latter exists at line 383; keep it).
4. Save the passing route output to `planning/gui/validation/console-overhaul/baseline/` (`checks.txt`, `console.png`, `window.png`, `transcript.txt`).

Accept: route exits 0 in under 180 s; baseline folder committed.

### Task 2: Add the console fixture script used by every later capture

Tier: B

Read: `gui/verify_console.cpp`, `fe/cube.fe`, `doc/commands.htm` (iteration output section).

Add a function `void runConsoleFixture(Shell &shell)` in `gui/verify_console.cpp` that, on `fe/cube.fe`, dispatches with origin `"Console"` and waits for each to finish:

```
g 5
v
list vertices
print nonsense_thing_19
help refine
help console
g 50
```

Then produce one repeated-line burst of 1800 near-identical lines (cube has 6 facets, so 300 passes):

```
for (inx := 1; inx <= 300; inx++) { foreach facet ff do printf "Zero area for facet %d\n", ff.id }
```

Check the line in the CLI first (`bin/evolver.exe`); fix the syntax there if the engine rejects it. Save `fixture.png` (console dock) and `fixture.txt` (plain text).

Write the exact first three iteration lines that `g 5` prints into `gui/tests/data/console-iterations.txt`. Later tasks parse them.

Accept: route option `--verify-console-fixture <dir>` runs only this function and exits 0; the two files exist.

---

## Phase 1: Typography and colour

### Task 3: Monospace transcript and command line with font zoom

Tier: B

Read: `gui/shell.cpp:266-345`, `gui/session.cpp:236-244` (existing Consolas use), `gui/appsettings.h`.

Behaviour:
- Font family: first available of `Cascadia Mono`, `Cascadia Code`, `Consolas`, `DejaVu Sans Mono`, then `QFontDatabase::systemFont(QFontDatabase::FixedFont)`. Put the choice in a new function `QFont Console::terminalFont(int pointSize)` in a new file `gui/console/consolefont.cpp` (+ `.h`).
- Default size: the application font's point size. Range 7-24.
- Apply the same font to `transcript`, `consoleInput` and `consoleHint`.
- Persist size in `console/fontPoint` (not in verify runs).

| Input | Result |
|---|---|
| Ctrl+= or Ctrl++ (focus in console dock) | size +1 |
| Ctrl+- | size -1 |
| Ctrl+0 | default size |
| Ctrl+wheel over transcript | ±1 per notch; plain wheel scrolls as before |

Shortcut context `Qt::WidgetWithChildrenShortcut` on the console widget. Changing size keeps the reader's position: remember the first visible block before, scroll it back to the top after.

Tests: unit test `terminalFont` returns `fixedPitch()` true and clamps size.

Accept: `v` output columns line up in `fixture.png`.

### Task 4: Console colour tokens

Tier: A

Read: `gui/theme.h:17-24`, `gui/theme.cpp:26-37`, `gui/tests/` (find the existing theme contrast test with `grep -ln contrast gui/tests`).

Add to `Theme::Tokens`, after `agentAccent`, in this order:

```cpp
    QColor termBase,      // transcript background
           termKeyword,   // command keywords
           termNumber,    // numeric literals in output and input
           termString,    // "quoted" text
           termName,      // names defined by the loaded model
           termComment;   // // and /* */ comments
```

Values:

| Token | Dark | Light |
|---|---|---|
| termBase | `#15181d` | `#fbfbfc` |
| termKeyword | `#79b8ff` | `#0550ae` |
| termNumber | `#f2cc60` | `#8a5a00` |
| termString | `#a5d6a7` | `#1a7f37` |
| termName | `#d2a8ff` | `#6f42c1` |
| termComment | `#8b949e` | `#57606a` |

Append the six strings to both initialisers in `gui/theme.cpp`. Set the transcript palette `QPalette::Base` to `termBase` in `Theme::apply` through the style sheet rule `QPlainTextEdit#consoleTranscript { background: <termBase>; }`.

Test: for each of `termKeyword`, `termNumber`, `termString`, `termName`, `termComment`, `text`, `error`, `warning`, assert `Theme::contrast(token, termBase) >= 4.5` in both schemes. If one fails, darken or lighten it until it passes and record the final value in this plan.

Accept: unit test passes.

### Task 5: Token-level highlighting in the transcript

Tier: B

Read: `gui/console/consoleinput.cpp:236-290` (`TranscriptHighlighter`), `gui/console/assist.h` (`Vocabulary`, `classifyLine`), `gui/ide/` lexer for `.fe` (`grep -ln "class .*Lexer" gui/ide`).

Pure function in `gui/console/assist.cpp`:

```cpp
struct Span { int start, length; enum Kind { Keyword, Number, String, Name, Comment } kind; };
// Tokens of one command line (an echoed "> " line without its prefix, or the
// typed line). Words are judged against vocabulary; nothing is evaluated.
QVector<Span> tokenize(const QString &line,const Vocabulary &vocabulary);
```

Rules: `"..."` with `\"` escapes is String; `//` to end and `/* */` within the line are Comment; a number is `[-+]?(\d+\.?\d*|\.\d+)([eE][-+]?\d+)?` not preceded by a letter or `_`; an identifier whose `vocabulary.category` is `command`, `toggle`, `function`, `variable` or `constant` is Keyword, and `user` is Name.

Highlighter changes:
- `> ` lines: keep the accent bold on the `> ` prefix only; colour the rest by `tokenize`.
- Plain output lines: colour numbers with `termNumber` only. Do not judge words in output.
- Error and warning lines keep their whole-line colour.
- The highlighter needs the vocabulary: pass `const Console::Vocabulary *` in the constructor (`shellconsole.cpp:110`) and call `rehighlight()` when `refreshConsoleVocabulary` reports a change.

Tests: unit tests for `tokenize` on `g 5`, `refine edges where length > 0.3`, `print "a // b" // note`, `set facet color red where id < 3`, `x := 1e-3`.

Accept: `fixture.png` shows coloured keywords and numbers; `fixture.txt` unchanged from Task 2.

### Task 6: Syntax colouring on the command line

Tier: B

Read: `gui/console/consoleinput.cpp:204-226` (`applyFormats`).

Extend `applyFormats` so it first adds a foreground format for each `Console::tokenize` span (same tokens as Task 5), then the lint underline formats on top. Error lint keeps its red foreground. The ghost text stays `PlaceholderText` colour.

Accept: typing `refine edges where length > 0.3` shows `refine`, `edges`, `where` and `length` as keywords and `0.3` as a number; `refien` keeps its wave underline. Capture `input.png` in the route.

**Phase 1 gate:** run `--verify-console` and `--verify-console-fixture` in light and dark (`--theme light|dark` if the route supports it; otherwise set `Theme::setOverride`). Put the four captures in `planning/gui/validation/console-overhaul/phase1/` next to the baseline and stop for the user's screenshot approval.

---

## Phase 2: Cards that report

### Task 7: Cache card boundaries

Tier: C

Read: `gui/console/transcriptview.h`, `gui/console/transcriptview.cpp:476-600` (F10).

Store in each head block's `CardData` the block number of the card's last line, `finished`, `error`, `outcome` and `lines`, updated incrementally in `blocksChanged()` as blocks arrive. `cardAt` uses the cache when the head has it and falls back to the scan otherwise. Invalidate the whole cache when the document is cleared or blocks are evicted from the top (`maximumBlockCount`): listen to `QTextDocument::contentsChange` with `position==0 && charsRemoved>0`.

Test: a unit test fills a `TranscriptView` with 1500 lines across 20 cards and asserts `cardAt` returns the same `Card` from cache and from a forced scan for every block. Measure `paintEvent` time for a 1900-line single card before and after with `QElapsedTimer` and record both numbers in the commit message.

Accept: paint time for the long card under 2 ms on the dev machine; existing route checks pass.

### Task 8: Duration and timestamp on every card

Tier: B

Read: `gui/console/transcriptview.cpp:578-716`.

- When a head block is first seen in `blocksChanged`, store `QDateTime::currentDateTime()` and start an `QElapsedTimer` in `CardData`.
- When its `[execution N completed` line arrives, store the elapsed milliseconds.
- Header right side order: `summary · duration  status · N lines`. Duration format from a pure function:

```cpp
// 0.04 s, 1.8 s, 12 s, 3 min 05 s, 1 h 02 min
QString formatDuration(qint64 ms);
```

- Running cards show the live duration, refreshed by one 250 ms timer in the view that runs only while a running card is in view.
- Tooltip on the badge adds `Started 14:02:31`.

Tests: `formatDuration` at 40, 1800, 12000, 185000, 3720000 ms.

Accept: fixture capture shows durations on all cards.

### Task 9: Live progress and energy sparkline for iteration commands

Tier: C

Read: `gui/console/shellconsole.cpp:113-146` (`showConsoleRunResult`), `gui/tests/data/console-iterations.txt` (Task 2).

Pure functions in `gui/console/assist.cpp`:

```cpp
struct Iteration { int number; double area, energy, scale; };
// One engine iteration report line, or nullopt. Match the lines saved in
// gui/tests/data/console-iterations.txt; tolerate "length:" for strings.
std::optional<Iteration> parseIteration(const QString &line);
// The N of "g N" / "go N" (with optional ';'), or 0.
int requestedIterations(const QString &command);
```

Reuse `requestedIterations` in `showConsoleRunResult` in place of its local regex.

Card behaviour (display only):
- While running, a card whose command has N>0 shows `k / N` in the header and a 2 px progress bar under the header in `accent`, width `k/N`.
- After it finishes, a card with at least 3 parsed iterations draws an energy sparkline (polyline, 48×10 px, `mutedText`, last point a dot in `finish`) left of the summary. Hover shows first and last energy.
- Keep the last 200 energies per card in `CardData` (decimate by 2 when full).

Tests: parse the saved lines; reject a line from `v` output and an error line; `requestedIterations` on `g 5`, `go 10;`, `g`, `gg 5`.

Accept: fixture `g 50` card shows the sparkline; a capture taken mid-run (route sends `g 2000` on `fe/mound.fe` and grabs at 0.5 s) shows `k / 2000` and the bar.

### Task 10: Card actions on hover: Copy, Rerun, Stop

Tier: B

Read: `gui/console/transcriptview.cpp:601-752`, `gui/workflow.cpp:360-375` (`stopAction`), `gui/workflow.cpp:1085-1100`.

When the pointer is over a card header, draw up to three 16 px icon buttons at the header's right, before the badge: `copy` (Lucide), `rotate-ccw`, and for a running card `square` (stop). Use `Theme::icon(name, tokens.mutedText)`; hover colour `tokens.text`.

| Button | Action | Tooltip |
|---|---|---|
| Copy | Copies the command and its output as plain text. Shift+click copies the command only. | "Copy command and output (Shift: command only)" |
| Rerun | Puts the command on the command line and focuses it; does not send. | "Edit and run again" |
| Stop | Triggers the shell's `stopAction` (`findChild<QAction *>("stopAction")`). | "Stop this command" |

The view does not know the shell. Add `std::function<void(const QString &)> rerun; std::function<void()> stop;` members, set in `Shell::setupConsoleAssist`. Buttons are hotspots like the chevron (`hotspots` list), so clicks do not start a text selection.

Accept: route checks that Copy puts exactly the card's text on the clipboard, Rerun fills the input without a dispatch (History count unchanged), and Stop on a running `g 2000` returns the engine to ready.

### Task 11: Failed and cancelled cards: Explain and jump

Tier: B

Read: `gui/assist/` `addConsoleMenuItems` (`grep -rn addConsoleMenuItems gui/assist`), `gui/console/transcriptview.cpp`.

- Error lines inside a card get a hover button `Explain` (text button, `help` role colours) that runs the same action as the context-menu Explain error item.
- A failed card's header badge becomes a hotspot: click opens the card and scrolls its first error line into view.
- Status text: `✗ error`, `■ cancelled` (warning colour), `✓ ok`. Replace the Unicode marks with Lucide icons `circle-x`, `circle-stop`, `circle-check` drawn at text height.

Accept: route clicks Explain on `print nonsense_thing_19` and checks the same request the menu item sends.

**Phase 2 gate:** captures of running, finished, failed and cancelled cards in both schemes; stop for screenshot approval.

---

## Phase 3: Noise control

### Task 12: Group repeated lines

Tier: C

Read: `gui/console/transcriptview.cpp` (folding via `setVisible`/`setLineCount`), fix ledger line 492 (the 2229-warning solve).

A run is 3 or more consecutive blocks whose text is equal after replacing every digit run with `#` (`Zero area for facet 12` and `Zero area for facet 13` group). Pure function:

```cpp
QString repeatKey(const QString &line);   // digits -> '#', trailing spaces trimmed
```

Display: the first line of a run stays visible; the rest are hidden like folded output. The first line shows a badge `×N` at its right in `mutedText` on a `raised` pill. Clicking the badge expands the run; clicking again collapses it. Grouping updates incrementally as lines arrive; the badge count is live. Grouping never crosses a card boundary or a `> ` line. Error lines group too, but the badge uses `error` colour.

Accept: `fixture.png` shows one `Zero area for facet #` line with `×1800`; `fixture.txt` still has all 1800 lines.

### Task 13: Keep useful lines when the cap evicts

Tier: C

Read: `gui/shell.cpp:1050-1105` (`engine->output`), `gui/shell.cpp:272`.

Problem: 2000-block cap plus floods evict the start of the run, including the command header (F4).

Change: raise `setMaximumBlockCount` to 20000 now that long runs are grouped (Task 12) and painting is cached (Task 7). Measure appending 12000 lines in one chunk (the Phase 22 case in the comment) before and after; the event-loop block must stay under 600 ms, else lower the cap until it does and record the value. Keep the 2 MiB character cap.

Accept: measurement recorded in the commit message; `--verify-console` passes.

### Task 14: Note cards for local text

Tier: B

Read: `gui/console/shellconsole.cpp` (all `[help]`, `[Console]`, `[AI help` lines), `gui/console/consoleinput.cpp:236-290`.

A note block is a run of consecutive lines with the same bracket prefix kind: `[help]`, `[Console]`, `[AI help ... ]` through `[end AI help]`, or `[... not sent ...]`. Draw each run as a soft card: `raised` fill at 40 %, 3 px left stripe (`accent` for help and console, `agentAccent` for AI help, `warning` for not sent), and a 14 px Lucide icon in the gutter (`info`, `terminal`, `sparkles`, `circle-alert`). Hide the bracket prefix by giving it a transparent foreground format in the highlighter; the text stays in the document.

Rewrite `showConsoleTips` output as a two-column aligned table (key column padded to the widest key, monospace now aligns it). Keep the `[Console]` prefix on each line.

Accept: route asserts `toPlainText()` still contains `[Console]   Ctrl+Space`; capture shows the note card.

### Task 15: AI answer cards with insertable commands

Tier: B

Read: `gui/console/shellconsole.cpp:302-340`, `Console::codeSpans`.

Inside an AI answer card, each inline `` `code` `` span becomes a hotspot with a dotted underline. Click: put the span on the command line (same as `setSuggestion` + accept), focus it, do not send. Hover tooltip: "Insert on the command line (not sent)". The first span the lint accepts gets a small `Insert` button at the card's top right as well.

Accept: the route's verification AI endpoint (`EVOLVER_AI_ENDPOINT`) answer with two spans; clicking the second fills the input with it.

**Phase 3 gate:** run the fluid solve flood (Liquid bridge template, Scripts > Run generated fluid solve) and capture the console at the end. Stop for screenshot approval.

---

## Phase 4: Terminal habits

### Task 16: Console toolbar in the dock title

Tier: B

Read: `gui/docktitle.h`, `gui/docktitle.cpp`, `gui/shell.cpp:278-315` (context menu actions).

Add `QAction`s on the console widget and show them with `DockTitle::addControl` on `consoleDock`:

| Object name | Icon | Action | Shortcut |
|---|---|---|---|
| `consoleFindAction` | `search` | open find bar (Task 17) | Ctrl+F |
| `consoleErrorsAction` | `filter` | checkable: show errors and warnings only (Task 18) | Ctrl+Shift+E |
| `consoleWrapAction` | `wrap-text` | checkable: wrap long lines; `console/wrap`, default on | Alt+Z |
| `consoleClearAction` | `eraser` | clear view, as the menu item | Ctrl+K |
| `consoleMoreAction` | `ellipsis` | menu: Fold all, Show all, Auto fold, Copy all, Save transcript…, Font size | — |

Shortcuts use `Qt::WidgetWithChildrenShortcut` on the console widget. The context menu keeps its items and reuses these actions. Check Ctrl+K and Ctrl+F do not collide with window-level shortcuts (`grep -rn "Key_K\|Key_F)" gui/*.cpp`); if one does, keep the window shortcut and choose another, recording it here.

Accept: route triggers each action by object name.

### Task 17: Find in transcript

Tier: B

Read: `gui/ide/findbar.h` (API is editor-bound: `open(FeEditor *, bool)`), `gui/ide/popupstyle.h`.

`FindBar` takes an `FeEditor`. Do not generalise it. Add `gui/console/transcriptfind.cpp/.h`, a small bar (`objectName consoleFindBar`) above the command line with a field, case and regex toggles (same `popupstyle.h` classes), a count label `3 of 41`, and up/down buttons.

| Input | Result |
|---|---|
| Ctrl+F | open, select field text |
| Enter / F3 | next match, opening a folded card or repeat group that holds it |
| Shift+Enter / Shift+F3 | previous |
| Esc | close, focus command line |

All matches get `selection`-blend extra selections; the current match gets `accent`.

Accept: route finds `energy` in the fixture, checks the count equals a plain-text count, and checks a match inside a folded card opens it.

### Task 18: Errors-only filter

Tier: B

When `consoleErrorsAction` is on, hide every block that is not an error or warning line (`classifyLine`) and not a card header of a card that holds one. Headers stay so the reader knows which command failed. A thin banner above the transcript reads `Showing errors and warnings · Show all` (link turns the filter off). Turning it off restores the previous fold state per card.

Accept: route toggles it on the fixture and counts visible blocks.

### Task 19: Clickable links in output

Tier: B

Pure function:

```cpp
struct Link { int start, length; enum Kind { File, Manual, Url, ErrorNumber } kind; QString target; };
// Paths ending .fe .cmd .txt .dmp that exist relative to the model's folder or
// EVOLVERPATH, doc/<page>.htm#anchor, http(s) URLs, and "Error NNNN".
QVector<Link> findLinks(const QString &line,const QStringList &searchPaths);
```

Underline links on hover only (Ctrl held: always), pointing-hand cursor. Click: File opens in the Editor workspace (find the open-file entry point with `grep -n "openInEditor\|openFile" gui/ide/editorworkspace.h`); Manual opens Help > Command help at the anchor; Url uses `QDesktopServices`; ErrorNumber runs Explain. Existence checks are cached per line so painting does not touch the disk.

Accept: unit tests for `findLinks`; route clicks the manual link printed by `help refine`.

### Task 20: Save and copy transcript

Tier: A

`consoleMoreAction` menu items:
- `Copy all` (`consoleCopyAll`): whole plain text to clipboard.
- `Save transcript…` (`consoleSave`): `QFileDialog::getSaveFileName`, filters `Text (*.txt)` and `Markdown (*.md)`. Markdown wraps each card as a fenced block headed by `### > command`, with `outcome · duration` under it. Notes become blockquotes.

Pure function `QString transcriptMarkdown(const QString &plain)` in `assist.cpp`, unit tested on a two-card sample.

Accept: unit test; manual check of a saved file.

### Task 21: Sticky header for long cards

Tier: B

When the top of the viewport is inside a card whose header is scrolled out of view, draw that header pinned at the top of the viewport (same paint as the real header, with a 1 px `border` bottom line and a soft shadow). Clicking the pinned chevron folds the card and scrolls its header into view.

Accept: route scrolls into the middle of the `g 50` card and checks the pinned header hotspot exists.

---

## Phase 5: Command line

### Task 22: Prompt chip and stable hint row

Tier: B

Read: `gui/shell.cpp:316-345`, `gui/console/shellconsole.cpp:86-110`, `engine->inputContext()` and `engine->promptMessage` users (`grep -n promptMessage gui/engine.h`).

- Replace the `>` label (`commandLabel`, keep the object name and buddy) with a chip that reads `evolver ❯` in `accent` at the main prompt and `reply ❯` in `warning` when the engine waits for an answer. While waiting, the hint row shows the engine's prompt message.
- While a command runs, the chip shows a small Motion spinner and `running ❯`; typing is still allowed (the engine queues nothing; `dispatch` refuses and notes it, as now).
- The hint row (`consoleHint`) always reserves one line of height. Empty hint shows nothing but keeps the space. Remove the scroll-jump workaround at `shellconsole.cpp:92-102` once the height is fixed.
- Right end of the hint row: a quiet key legend `Ctrl+R history · Shift+Enter new line` in `mutedText`, hidden below 520 px dock width.

Accept: route checks `consoleHint->height()` is the same with and without a hint, and checks the chip text in both states. For the reply state, use a command that makes the engine prompt for input; find one in the existing routes (`grep -rn inputContext gui/verify*.cpp`) and reuse it.

### Task 23: Multi-line input with Shift+Enter

Tier: C

Read: `gui/console/consoleinput.h/.cpp`, `gui/engine.cpp:153-190` (multi-line submit is supported), `gui/workflow.cpp:516-560`.

`ConsoleInput` is a `QLineEdit` and `input` is typed `QLineEdit *` across the shell and verify code. Do not change that type. Instead:

- Shift+Enter in the line opens an expanding editor (`QPlainTextEdit`, `objectName consoleMultiline`) in place of the line, 2-10 lines tall, with the current text and a new line. Same font, tokenizer colours and completions (reuse `Ide::CompletionPopup`).
- In the editor: Enter inserts a new line while brackets or braces are open (`lint` reports an unclosed bracket), else sends. Ctrl+Enter always sends. Esc returns to the single line if the text has no newline, else asks nothing and keeps the editor.
- Send goes through `submitConsoleLine` with the multi-line text placed in `input` (set `input->setText` with `\n` intact; QLineEdit keeps it in `text()` even though it shows one line) so `dispatch` and History get exactly one entry.
- The echoed `> ` line: `dispatchInput` appends `"> "+command`, which creates several blocks. Make the card start at the first and treat following lines up to the first engine output as part of the header (store the header line count in `CardData`). Draw continuation lines with a `…` gutter mark.

Accept: route sends a two-line procedure definition, checks History gained one entry, the engine defined it (`print` the procedure), and `toPlainText()` contains both lines.

### Task 24: Reverse history search (Ctrl+R)

Tier: B

Read: `gui/console/consoleinput.cpp:110-151`, `gui/ide/completionpopup.h`, `gui/ide/completionpopup.cpp:34-70` (`ItemDelegate::paint`).

Ctrl+R opens `Ide::CompletionPopup` above the line listing history entries that contain the typed text (case-insensitive substring, newest first, 12 rows). Typing filters; Up/Down moves; Enter or Tab puts the entry on the line without sending; Esc closes. Ctrl+R again moves to the next older match. Popup accessible name `Console history search`.

Bold matches. `ItemDelegate::paint` draws the label with one `drawText` call, so it cannot bold part of it. Change it:

- Pure function in `gui/console/assist.cpp`, unit tested:

```cpp
// Every case-insensitive occurrence of query in entry, as (start, length),
// left to right, non-overlapping. Empty query gives no ranges.
QVector<QPair<int,int>> matchRanges(const QString &entry,const QString &query);
```

- Add `MatchRole` next to `TagRole`/`DetailRole` in `completionpopup.h`. Its value is the `QVector<QPair<int,int>>` above. The history popup sets it on every row, recomputed on each keystroke.
- In `ItemDelegate::paint`, when `MatchRole` holds ranges, draw the label in runs: plain runs with `option.font`, matched runs with the same font set bold and pen `accent` (`Theme::tokens`; selected rows keep `HighlightedText`). Advance x by `QFontMetrics(runFont).horizontalAdvance(run)` per run, since bold glyphs can be wider even in a monospace face. Elide only the last visible run when the label overflows. Rows without `MatchRole` paint exactly as before, so Editor and Console completion are unchanged (the completion checks in `--verify-console`, `gui/verify_console.cpp:136`, must still pass).
- Update the `used` width for the detail column from the run widths, not from the plain label width.

Tests: `matchRanges("refine edges","E")` gives `(1,1),(5,1),(7,1),(10,1)`; overlapping `"aaa"`/`"aa"` gives one range; empty query gives none; the unit test paints one row into a `QImage` with and without `MatchRole` and checks the matched glyph columns differ while the unmatched prefix is pixel-identical.

Accept: route seeds history with three entries and checks filtering and insertion; it reads `MatchRole` on each shown row and checks the ranges against `matchRanges`; `history-search.png` shows the bold accent matches in both schemes.

### Task 25: Empty-state welcome

Tier: B

When the transcript is empty (start, after Clear), paint a centered block in the viewport, not in the document:

```
            Surface Evolver console
   Type a command, or try one of these:
      [ g 10 ]   [ r ]   [ help console ]
   Ctrl+L focuses here · Ctrl+R searches history
```

The three chips are hotspots: click puts the command on the line (not sent). When a model is loaded, the first chip is `g 10`; with no model, it is `help`. Hidden as soon as the document has text.

Accept: route clears the console, checks three hotspots, clicks one and checks the input text.

**Phase 5 gate:** captures of main prompt, reply prompt, running chip, multi-line editor, history search (matches bold) and welcome, both schemes. Stop for screenshot approval.

---

## Phase 6: Motion and polish

Durations come from the five `Motion` tokens (Fast 120, Standard 200, Emphasis 280, Flash 700 ms at scale 1; `gui/motion.cpp:35`). Opening uses `Motion::duration`, closing `Motion::exitDuration`, curves `Motion::out()` for things that arrive and `Motion::inOut()` for things that travel. Pass `movement=true` for height or position changes so Reduced mode turns them into a short fade and Off makes them instant. Loops (shimmer, pulses) run only when `Motion::loops()`.

For each task, the route sets `Motion::setMode(Full)` for its motion checks and restores Off afterwards (pattern: `gui/verify_controlhelp.cpp:400-408`). Every route ends with `Motion::liveCount()==0`. Slow-motion captures use `EVOLVER_MOTION_SCALE=4` and grab frames at 0, 25, 50, 75 and 100 % of the duration into a strip PNG.

### Task 26: Animated fold and unfold

Tier: C

Read: `gui/console/transcriptview.cpp:118-150, 180-330` (`setFolded`, `foldAll`, chevron and badge hotspots), `gui/motionwidgets.h` (`crossfade`), `gui/motion.h` (`animate`, `finish`).

A `QPlainTextEdit` cannot lay out a block at a fractional height, so animate a picture, not the layout:

1. On a fold or unfold of a card in view, grab the viewport (`viewport()->grab()`), apply `setFolded` at once (document truth, hotspots and routes see the final state), then grab again.
2. Show `FoldOverlay`, a child of the viewport with `WA_TransparentForMouseEvents`, that composites the two grabs: everything above the card body from the after-grab; the body region (height H, clipped to the viewport bottom) revealed top-down to height h(t), with its opacity going 0→1 on open and 1→0 on close; everything below the body taken from the matching grab and translated so it sits at body top + h(t).
3. Animate h with `Motion::animate(view,"fold",…)`, Standard, `inOut()`, movement. Close uses `exitDuration`.
4. The chevron rotates between 0° and 90° on the same timing (store the angle per head block number in a `QHash<int,qreal>`; paint reads it, defaulting to the resting angle).

Rules:
- A second click on the same card mid-animation reverses from the current h (the `animate` retarget), reusing the two grabs with roles swapped.
- Anything that changes the picture under the overlay calls `Motion::finish(view,"fold")` first: scroll, wheel, resize, font zoom, new output when following the bottom, selection drag, find, filter, Clear.
- Body taller than the viewport: H is the visible part only, so a 2000-line card costs the same as a 20-line one.
- Cards out of view fold instantly.
- `foldAll` and Auto fold: when more than 6 cards in view change, run one `Motion::crossfade` of the whole viewport (Standard) instead of per-card overlays.
- Repeat-group badges (Task 12), find opening a folded card or group (Task 17) and the sticky-header chevron (Task 21) call the same path.
- Reduced: no travel; the body cross-fades at Fast and the chevron turns instantly. Off: as today.

Test: unit test for the pure geometry `foldFrame(qreal t,int bodyTop,int bodyHeight,int viewportHeight)` returning the three source and target rectangles at t = 0, 0.5, 1 for open and close, including a body cut off by the viewport bottom.

Accept: route in Full clicks a chevron and checks, in the same turn, that the body blocks are hidden and the overlay exists; after the duration the overlay is gone. A frame strip of open and close on the `g 50` card is saved. Measure paint time per animation frame on a 2000-line card; budget 4 ms.

### Task 27: Panels, bars and popups

Tier: B

Read: Tasks 17, 18, 22, 23, 24, 25 code; `gui/motionwidgets.h`.

| Element | Open | Close |
|---|---|---|
| Find bar (`consoleFindBar`) | Height 0 to `sizeHint` plus fade, Standard, movement. When the transcript follows the bottom, keep the last line in place. | `exitDuration`; Esc focuses the command line at once, not after the animation |
| Errors banner (Task 18) | Same as the find bar. Toggling the filter cross-fades the transcript viewport (Standard) | Same |
| Multi-line editor (`consoleMultiline`) | Line and editor swap with `Motion::crossfade` at Fast; editor height grows from one line to its size, Standard, movement; later height changes as lines are added animate at Fast | Shrinks back, exit |
| History search and completion popups | Fade in plus `SlideDistance` upward travel, Fast | Fade out, exit. Filtering rows does not animate |
| Prompt chip (Task 22) | Text and colour cross-fade at Fast between `evolver`, `reply` and `running`. The running spinner uses the existing busy indicator (`gui/feedback.cpp`), looping only when `Motion::loops()` | — |
| Hint row text | Cross-fade at Fast on change; the row height never changes (Task 22) | — |
| Welcome (Task 25) | Fades in at Standard after Clear | Fades out at Fast when the first text arrives, without delaying that text |
| Clear (Ctrl+K) | Viewport cross-fades out, exit Standard, then the welcome fades in | — |
| Sticky header (Task 21) | Fades in with its shadow at Fast; no slide | Fades out, exit |
| Jump to error (Task 11), find next (Task 17), Ctrl+Up/Down (Task 32) | Smooth scroll: animate the vertical scroll bar value, Standard, `inOut()`, movement. Over 3 viewport heights away, jump to one viewport short of the target, then animate | — |

Keyboard focus and widget state change at once; only the picture animates. Font zoom and wrap toggle do not animate (reflow cost).

Accept: route in Full opens and closes the find bar and checks focus lands on the field in the same turn; frame strips for find bar, multi-line editor, history popup and Clear-to-welcome.

### Task 28: Card state motion

Tier: B

Read: Tasks 8-11 code in `gui/console/transcriptview.cpp`.

- Progress bar (Task 9): width animates to each new `k/N` at Fast, `out()`. Unknown N: a 30 % shimmer travels the bar, only when `Motion::loops()`; else a static 30 % bar.
- Finish: the status icon cross-fades from the running spinner to `circle-check`, `circle-x` or `circle-stop` at Fast. A failed card's left stripe flashes `error` once (Flash token, one pulse, no loop). A finished `ok` card gets no flash.
- Sparkline (Task 9): draws in left to right over Standard when the card finishes in view; drawn complete when scrolled into view later.
- Header hover: `raised` fill fades in at Fast and out with exit. The Copy, Rerun and Stop buttons (Task 10) fade in with it; hotspots are live at once.
- Explain button (Task 11) and link underline (Task 19) appear at once (text affordances).
- Repeat badge (Task 12): the live count changes without motion; the pill width animates at Fast when the digit count grows.
- New output never animates line by line: 2000-line chunks must stay inside the Task 31 budget.

Store per-card animation values in a `QHash<int,CardMotion>` keyed by head block number, cleared with the card cache (Task 7). Paint reads them; they never enter `CardData` fields that routes check.

Accept: route in Full sends `print nonsense_thing_19` and checks the stripe pulse channel is live then ends; frame strip of a `g 50` card finishing (bar, icon, sparkline).

### Task 29: Visual polish pass

Tier: B

- Scroll bar markers: thin ticks on the transcript's vertical scroll bar groove for error lines (`error`), warning lines (`warning`) and, while the find bar is open, matches (`accent`). Paint them in a `QScrollBar` subclass or an overlay on the groove; recompute on `blocksChanged`, throttled to once per 100 ms. Click on a tick scrolls there (smooth scroll, Task 27).
- Consistent geometry: card stripe, note cards, pills and find bar use the 4 px corner radius of the control style sheet (`gui/theme.cpp:123-141`). Add one shared constant for it in `gui/theme.h` rather than repeating the literal.
- Cursor shapes: pointing hand on every hotspot, I-beam on text, arrow on the gutter.
- Selection inside a card stops at the card edge in paint (no highlight bleeding into the stripe or gutter).
- Focus ring (Task 32 draws it) fades in at Fast.
- Empty hint row and toolbar disabled states use `mutedText` at the contrast floor from Task 4.
- Dark and light scheme switch while the Console is visible repaints every custom paint (stripes, pills, sparklines, ticks) with no stale colour; check with a route that switches scheme and compares a capture to a fresh start.

Accept: route checks tick count equals the error plus warning line count on the fixture; scheme-switch capture matches a fresh-start capture within the route's existing image tolerance.

### Task 30: Motion review

Tier: B

- Run every Phase 6 route in Full, Reduced and Off. Off: no overlay or animation is ever created (`Motion::liveCount()` stays 0 throughout). Reduced: no channel with movement runs longer than Fast.
- Frame budget: during a fold of a 2000-line card and during a find-bar open with output streaming, no frame over 16 ms (`QElapsedTimer` around `paintEvent`, worst of 3 runs). Record in `planning/gui/validation/console-overhaul/motion.txt`.
- Interrupt matrix: for each animation, start it and immediately (a) repeat the trigger, (b) scroll, (c) send a command, (d) Clear. Each ends with the correct final state and `liveCount()==0`.
- Save all frame strips in `planning/gui/validation/console-overhaul/motion/`.

**Phase 6 gate:** frame strips and one slow-motion screen recording (fold, find bar, history popup, finishing card) for the user's review. Stop for approval.

---

## Phase 7: Performance, accessibility, finish

### Task 31: Output throughput budget

Tier: C

Measure with the fixture flood and a 20000-line `list vertices` on `fe/100grain.fe`: time in `engine->output` per chunk and paint time per frame. Budgets: no event-loop block over 50 ms at 2000 lines per chunk; paint under 8 ms with 30 cards in view. Fix what misses (likely: highlighter `tokenize` cost on long output, link scanning, repeat grouping). Record numbers in `planning/gui/validation/console-overhaul/perf.txt`.

### Task 32: Accessibility pass

Tier: B

- Every hotspot (chevron, badge, card buttons, repeat badge, links, welcome chips) is reachable by keyboard: Ctrl+Up/Down moves between card headers, Space folds, Enter on a focused header opens the action menu.
- The focused header draws a 2 px `accent` focus ring.
- `QAccessible` updates: when a card finishes, announce `"<command>: <outcome>, <duration>"` through `QAccessibleAnnouncementEvent` (Qt 6.8).
- High-contrast check: all Phase 1 tokens at 4.5:1 (done in Task 4); the stripe and badge colours at 3:1 against `termBase`.

Accept: route walks cards by keyboard.

### Task 33: Help, tips and documentation

Tier: A

- Update `showConsoleTips` with the new keys (Ctrl+F, Ctrl+R, Shift+Enter, Ctrl+K, Ctrl+= / Ctrl+-, card buttons, repeat badges).
- Update `gui/help/controls.json` entries for every new object name.
- Add a "Console" section to the GUI manual page that documents the console (`grep -ln "Console tips" doc gui/help`).
- Add the decision record D-274 to `planning/gui/DECISIONS.md`: display-only rendering, plain-text contract, grouping rules, cap change.

### Task 34: Final validation

Tier: B

Run once: the full regression batch (`planning/gui/validation/regressions.ps1`), the GUI numerics check, `evolver-gui-unit`, and the package build. Update `planning/gui/STATUS.md` and copy executables to `bin/` with `cmp`. Save the before/after captures side by side in `planning/gui/validation/console-overhaul/final/`.

## Risks

| Risk | Mitigation |
|---|---|
| Display-only tricks (hidden blocks, transparent prefixes) break copy or selection | Copy actions use document text, not selection rendering; route checks clipboard text in Tasks 10, 14, 20 |
| Highlighter cost on 20k lines | Output lines get numbers only; Task 31 budget |
| Raised block cap slows eviction | Task 13 measures and lowers the cap if needed |
| Multi-line echo breaks card detection | Task 23 stores header line count; Tier C |
| Shortcut collisions (Ctrl+K, Ctrl+F, Ctrl+R) with window actions | Task 16 checks and records |
| Verify routes depend on exact text | Global constraint: plain text unchanged; each task compares `fixture.txt` |

## Estimate

34 tasks: 3 Tier A, 23 Tier B, 8 Tier C. Rough effort 58-76 agent-hours
(Phase 6 adds about 13-16), plus five screenshot reviews.

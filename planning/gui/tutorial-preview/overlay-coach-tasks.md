# Tutorial overlay coach: implementation cards (D-251)

Approved by the user on 2026-12-02 together with
[the plan](overlay-coach-plan.md) and [the mockup](overlay-coach-mockup.html).
Each `### Task N:` card is one implementer session and one commit. Extract a
brief with `scripts/sdd/task-brief.ps1 -Task N -Plan
planning/gui/tutorial-preview/overlay-coach-tasks.md -Workspace .sdd/coach`.

Cards are ordered. A card names the cards it depends on. Sizes are new or
changed lines, not counting generated files.

## Global Constraints

- **Rules.** Read `CLAUDE.md`, `AGENTS.md`, `gui/AGENTS.md` and
  `gui/README.md` ("Pinned Windows kit", "Guided tutorials") before the first
  card of a session. They override anything here.
- **Branch.** Work on `feat/tutorial-coach`, branched from `main`. Commit once
  per card with the message the card gives. End each commit message with the
  attribution lines the session's system reminder gives. Do not push or open a
  PR unless the user asks.
- **Player never acts (D-246).** The tutorial code sends no engine command and
  no `print`/`recalc`. Every change to the model, the design or a document is a
  learner action through the owning UI and `Shell::dispatch`. Allowed: reading
  published state (`Host::publishedState`), reopening a practice or checkpoint
  copy through `Host::openModel` when the learner clicks Start, Retry or
  Predict again, and typing into the console input **without sending** (Show me).
- **Numbers.** The engine is the numerical authority (D-003). Derived values
  are display arithmetic on published values only. A value the engine reports
  as not current gives "could not check", never a pass.
- **Protocol v1 is frozen.** No change to `gui/protocol/` or `src/`. Do not
  edit or regenerate `src/lexyy.c` or `src/ytab.c`.
- **Lesson format.** Version 2 is additive. Every version 1 lesson and every
  saved progress record keeps loading and playing. The catalog in
  `gui/tutorial/lesson.cpp` (`targets()`, `events()`, `checkers()`, the field
  lists) is the single source. After any catalog or field change, regenerate
  `gui/tutorials/tutorial.schema.json` and the README catalog listing:
  run `build-gui/gui/bin/evolver-gui-unit.exe` with
  `EVOLVER_WRITE_TUTORIAL_SCHEMA=gui/tutorials/tutorial.schema.json` and
  `EVOLVER_WRITE_TUTORIAL_CATALOG=<scratch file>`, then paste that file between
  `<!-- catalog:begin -->` and `<!-- catalog:end -->` in `gui/tutorials/README.md`.
  The `tutorialSchema` suite must pass.
- **Listeners.** Every listener records `Session::token()` when it starts. A
  reply with an older token never completes a step. Cancel pending listeners on
  step exit, session close and workspace replacement.
- **Settings.** Use the named store `QSettings("SurfaceEvolver", "evolver-gui")`,
  never a bare `QSettings()`.
- **Style.** Qt 6.8, C++17. `Tutorial::Player` is a plain `QObject` without
  `Q_OBJECT`; keep that and use `std::function` callbacks like `Player::Host`.
  New widgets that need signals may use `Q_OBJECT` in their own header (add the
  header to the target sources so AUTOMOC sees it). Colours come from the
  widget palette plus one accent token (`palette().color(QPalette::Highlight)`),
  so light, dark and high-contrast themes all work. No literal colour that
  reads in one theme only.
- **Object names.** Give every new control a stable object name starting with
  `tutorial` (or `workspaceLessonChip`). Routes find controls by object name.
- **Large files: never read whole.** `gui/tutorial/player.cpp` (1880 lines),
  `gui/shell.cpp`, `gui/shell.h`, `gui/main.cpp`, `gui/workspaces.cpp`,
  `gui/viewport.cpp`, `gui/fluid/designpanel.cpp`,
  `gui/fluid/designworkspace.cpp`, `planning/gui/STATUS.md`,
  `planning/gui/DECISIONS.md`, `gui/fluid/templates/*.fe`, the fixtures over
  200 lines. Use `rg -n` with the anchors each card gives, then read 40-120
  lines around a hit.
- **Builds (PowerShell, repository root).** GUI, exactly as `gui/README.md`:
  ```powershell
  $env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
  cmake --build build-gui --parallel 4
  ```
  (configure `build-gui` with the README's command if it does not exist). Engine
  and CLI only if a card says so: TDM-GCC 10.3, `build-native-270`. Never mix
  the two toolchains.
- **Checks.** Units: `build-gui/gui/bin/evolver-gui-unit.exe` (0 failures; the
  suite list is printed). Routes:
  `planning/gui/validation/regressions.ps1 -Build build-gui -Engine build-native-270/bin/evolver-engine.exe -Routes <list>`.
  Real windows only: never use an offscreen or minimal Qt platform. Routes must
  not move the cursor or cover the user's desktop (memory: no desktop
  interference); follow how the existing tutorial routes post events.
  CLI smoke: `cmake -P scripts/smoke.cmake`.
- **bin/.** After every card that builds, copy the changed executables into
  repository-root `bin/` (`evolver-gui.exe`, `evolver-gui-unit.exe`; engine and
  CLI only if their bytes changed) and verify each with `cmp`. Say in the card
  report which files were copied.
- **Evidence.** Record each card's commands, counts and failures in
  `planning/gui/validation/tutorial-coach/checks.txt` (create in Task 2). Keep
  failed first attempts with their cause. Report failures with the decisive
  output line.
- **Stop and ask** when a card needs a protocol change, an engine change, a
  change to a fluid generator or template, or a design choice the plan does
  not settle.

## Phase C0: native baseline

### Task 1: Record the native milestone-5 baseline

Depends on: none. Size: records only.

The native matrix for milestones 2-5 already ran
(`planning/gui/validation/tutorial-practice/regressions-native.txt`,
untracked): all five tutorial routes pass, `tutorial` only on retry (first run
58/59). The records were never written.

Read: `planning/gui/archive/tutorial-windows-finalize-handoff.md` (steps 3-8
and "Records to update"); the first 40 lines of
`planning/gui/validation/tutorial-practice/checks.txt`;
`rg -n "Guided tutorials" planning/gui/STATUS.md`.

Do:

1. Build GUI, engine and CLI as the handoff says. Run units.
2. Run `tutorial` five times serially. If any run fails, find the failing
   check in its route output and say whether it is timing or product. Fix a
   product bug in product code; fix only a route that is wrong about the
   product, and say which.
3. Run `tutorial,tutorial-exercise,tutorial-tube,tutorial-practice,tutorial-author`
   once at 100% and once with `QT_SCALE_FACTOR=2`.
4. Add a "Native Windows" section at the top of
   `planning/gui/validation/tutorial-practice/checks.txt`: build ids, kits,
   unit counts, each route with pass/total, the `tutorial` retry finding, and
   the failing non-tutorial routes from `regressions-native.txt` grouped by
   cause (the `ide-port-*` and `actions` failures predate the tutorials; compare
   with `planning/gui/validation/engine-270/checks.txt`). Commit
   `regressions-native.txt` beside it.
5. Replace "Checked only in a Linux cloud container ... Blocked on Windows ..."
   in the STATUS tutorial paragraph with the native result in two sentences.
   The package and DPI moves stay listed as open if not run.

Check: `git diff --check`.

Commit: `docs(tutorial): record native milestone 5 results`

## Phase C1: coach foundation (milestone 6)

### Task 2: Card placement and settle geometry

Depends on: 1. Size: about 250 lines, 4 files.

Read: `gui/tutorial/placement.h`, `gui/tutorial/placement.cpp`, the
`placeTags` tests (`rg -n "placeTags" gui/tests/test_tutorial.cpp`), and the
`place()` function of `planning/gui/tutorial-preview/overlay-coach-mockup.html`
(`rg -n "function place" ...`), which is the reference behaviour.

Create `gui/tutorial/coachplace.h` and `.cpp` (namespace `Tutorial`), pure
geometry, no widgets:

```cpp
struct CardRequest {
    QRect bounds;            // window rect minus a 12 px margin
    QRect target;            // null: centre the card
    QSize card;              // the card's size hint
    QString placement;       // "auto" (right, below, left, above), a side, or "inside-tr"
    int gap = 18;            // card to target
    int pad = 6;             // ring outset around the target
};
struct CardPlacement { QRect rect; QString side; bool overlaps = false; };
CardPlacement placeCard(const CardRequest &);
// Keeps the previous placement while the target moved < 4 px and the card
// height changed < 4 px.
bool keepPlacement(const QRect &prevTarget, const QSize &prevCard,
                   const QRect &target, const QSize &card, int hysteresis = 4);

class SettleTracker {    // feed one rectangle per frame
public:
    void reset(qint64 nowMs);
    bool feed(const QRect &r, qint64 nowMs);  // true once stable for 2 frames or 300 ms passed
    bool settled() const;
};
// Where a ring marker goes when the target is outside `bounds`: the nearest
// point on the bounds edge, with the side it points to.
QPoint edgeMarker(const QRect &bounds, const QRect &target, QString *side);
```

Rules: first candidate that fits inside bounds and does not intersect the
target grown by `pad` wins; vertical candidates centre on the target and are
clamped into bounds; when none fits, use the lower right corner and set
`overlaps`. "inside-tr" puts the card inside the target's top right corner
(12 px inset).

Add `tutorialCoachPlace` to `gui/tests/test_tutorial.cpp` (or a new
`gui/tests/test_tutorialcoach.cpp`, then add it to the unit target in
`gui/CMakeLists.txt`): each side, clamping, corner fallback, centring,
inside-tr, hysteresis keep/move, settle after two equal frames, settle at
300 ms, edge marker on each side. Add `coachplace.cpp` to both targets
(`rg -n "tutorial/placement.cpp" gui/CMakeLists.txt`).

Create `planning/gui/validation/tutorial-coach/checks.txt` with the build and
unit result.

Commit: `feat(tutorial): card placement and settle geometry`

### Task 3: Coach overlay widget

Depends on: 2. Size: about 380 lines, 3 files.

Read: `Overlay` in `gui/tutorial/player.cpp` (lines 46-188, `rg -n "class
Overlay"`), `gui/tutorial/placement.h`, the mockup's `#spot` CSS
(`rg -n "#spot" overlay-coach-mockup.html`).

Create `gui/tutorial/coach.h` and `.cpp`: `class Coach : public QWidget`, a
child of one top-level window, covering its rect (track Resize with an event
filter, as `Overlay` does).

- `struct Ring { QRect rect; int number = 0; bool primary = false; };`
- `void setScene(const QList<Ring> &, const QList<Overlay::Note>-equivalent notes, ScrimPolicy, double dim)`.
  Move the tag drawing and `layoutTags()` from `Overlay` into `Coach` so both
  the old outline and the new ring come from one class. Keep `Overlay`'s public
  surface (`primary()`, `placements()`, `notes()`) on `Coach` under the same
  names, because the existing routes call them through `Player::overlay()`.
  Make `Player::overlay()` return the main window's `Coach`, and remove
  `Overlay`. Keep the object name `tutorialOverlay`.
- `enum class ScrimPolicy { Dim, Block, None };` Dim: paint the scrim
  (`QPalette::Shadow` colour at `dim` alpha, default 0.55) with a rounded
  cutout (radius 12) around the primary ring; the widget is
  `WA_TransparentForMouseEvents`. Block: the same paint, not transparent, with
  `setMask(rect() - cutout)` so clicks inside the cutout reach the control; a
  click on the scrim emits `scrimClicked` (callback) and pulses the ring once.
  None: no scrim, rings only, transparent. Keyboard focus is never taken
  (`Qt::NoFocus`).
- Ring: 2 px accent line plus a soft glow (three widening strokes of falling
  alpha) at `pad` 6 outside the target. In high contrast
  (`QGuiApplication::styleHints()->colorScheme()` is not enough; use
  `qApp->palette()` contrast or the Windows high-contrast flag
  `SystemParametersInfoW(SPI_GETHIGHCONTRAST)` under `Q_OS_WIN`) use a 3 px
  line and no glow.
- Motion: `QVariantAnimation` on the primary ring rect, 180 ms,
  `QEasingCurve::OutCubic`; scrim alpha fades in 120 ms. `bool reduceMotion()`
  in `coach.cpp`: true if the setting `tutorials/reduceMotion` is true, or the
  environment variable `EVOLVER_TUTORIAL_REDUCE_MOTION=1`, or under `Q_OS_WIN`
  `SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION)` reports false. With
  reduced motion every change is immediate.
- Off-screen target: draw an edge marker from `edgeMarker()` instead of the
  ring.

Player: construct a `Coach` for `host_.window` where `Overlay` was built
(`rg -n "new Overlay" gui/tutorial/player.cpp`) and feed it from `refresh()`
(`rg -n "void Player::refresh" -A50`) with the same rectangles. In this card
the scrim policy is `None` (behaviour unchanged): the card comes in Task 5.

Add `tutorial/coach.cpp` to the GUI target. Run the five tutorial routes:
they must pass unchanged.

Commit: `feat(tutorial): coach overlay replaces the outline layer`

### Task 4: Coach card widget

Depends on: 3. Size: about 380 lines, 3 files.

Read: the mockup's card markup and CSS (`rg -n "id=\"coach\"|\.chead|\.cfoot|\.primary\b|\.fb\b" overlay-coach-mockup.html`),
`gui/announce.h`.

Create `gui/tutorial/card.h` and `.cpp`: `class Card : public QFrame`
(object name `tutorialCard`), a child of the same top-level window, raised
above the `Coach`.

- Parts, top to bottom: progress bar (`tutorialCardProgress`, 4 px, value
  0-1000), header row (kind icon `QLabel`, step label `tutorialCardStep` in the
  fixed-pitch system font, uppercase, letter spacing 12%, "STEP 4 OF 12 ·
  TRY IT"; lesson map button `tutorialCardMap`; pause button
  `tutorialCardPause`), title `tutorialCardTitle` (bold, 1.45x body size),
  body text `tutorialCardText` (rich text, word wrap), a body slot
  (`setActivity(QWidget *)`, owned by the card, replaced per step), feedback
  strip `tutorialCardFeedback` (states `Correct`, `TryAgain`, `CouldNotCheck`,
  `Info`, empty hides it), footer (`tutorialCardBack`, a row for up to three
  link buttons `tutorialCardHelp0..2`, stretch, primary `tutorialCardPrimary`).
- `setPrimary(QString text, bool enabled)`, `setHelp(QStringList)`, callbacks
  `onPrimary`, `onBack`, `onHelp(int)`, `onMap`, `onPause`.
- Look: radius 16, 1 px accent border at 55% alpha, palette `Window` darkened
  10% (or lightened for a light theme), drop shadow via
  `QGraphicsDropShadowEffect` (blur 40, offset 0/12). Primary button: accent to
  a second accent (accent hue + 60°) horizontal gradient, white bold text,
  radius 12. Width 360 dp, clamped 300-420 (`setFixedWidth`), height from
  `sizeHint()`.
- Icon + text spacing (all roles): icon and label form one centred group with a 6 px gap; never
  stretch them apart. Padding 0 12 on the text side and 0 10 on the icon side. Buttons in rows
  keep their natural width (QSizePolicy::Fixed / Maximum horizontally); only list-row commands
  stretch, and those align left. A trailing icon (Continue →) uses a QToolButton with
  ToolButtonTextBesideIcon and setLayoutDirection(Qt::RightToLeft), or a QPushButton with the
  icon placed after the text by the same layout direction. Use the Lucide "arrow-right" /
  "arrow-left" icons (`gui/resources/icons/lucide/`, through `Theme::icon`), not → / ← glyphs.
- Drag by the header (not by its buttons). Remember the dragged position per
  target id until the target changes workspace (`draggedFor()`,
  `clearDrag()`).
- Accessibility: `setAccessibleName("Tutorial step")`; feedback changes call the
  helper in `gui/announce.h`.
- Keyboard: Enter or Return on any card control that is not a text field runs
  the primary action; Alt+Left runs Back; Esc runs Pause.

No Player wiring in this card. Add a unit-free smoke check to the route in
Task 7; here build and run the five tutorial routes (unchanged).

Commit: `feat(tutorial): coach card widget`

### Task 5: The player presents steps in the card

Depends on: 4. Size: about 400 lines, 4 files.

Read: `rg -n "void Player::render|void Player::refresh|void Player::build|Context::" gui/tutorial/player.cpp`
and 80 lines after `render`; `Player::Host` in `gui/tutorial/player.h`; the
mockup's `renderBody` (`rg -n "function renderBody"`).

- Presentation setting `tutorials/presentation`: `coach` (default) or `panel`.
  View menu item "Tutorial panel" (checkable, object name
  `tutorialPanelAction`, next to the other dock toggles; find them with
  `rg -n "toggleViewAction" gui/shell.cpp`). In `panel` mode the dock shows as
  today and the card is hidden. In `coach` mode the dock is created but hidden;
  `keepDockShown()` keeps it hidden.
- `Player::renderCard()`, called at the end of `render()`, fills the card from
  the same session state the dock uses. The card calls the same Player methods
  as the dock buttons (`continueStep`, `showHint`, `openManual`,
  `showSolution`, `checkAnswer`, `nextBlank`, `restoreExercise`, `predict`,
  `retryPrediction`, `showProblem`, `togglePause`, `reviewStep`). Map version 1
  steps to kinds: `exercise` with blanks is `blank`, with `repair` is `repair`;
  `predict`; `challenge`; `complete == "continue"` is `read`; any other is
  `action` (a "Waiting for <target label>" line and a disabled primary).
  Activity widgets for predict choices, exercise check and challenge progress
  are new small widgets built per step inside the card's slot; do not reparent
  the dock's widgets.
- Hop: when the current step's `workspace` is not `host_.workspace()`, the
  ring goes on that workspace's button (`workspace.evolve` etc.), the text is
  "This step is in <W>. Switch with the ringed button, or here." and the
  primary is "Go to <W>" (calls `host_.selectWorkspace`, the learner's click).
  The existing context button logic (`Context::Workspace`) decides when.
- Placement: on each `refresh()`, compute the primary rect, feed a
  `SettleTracker` from a 16 ms timer until settled, then `placeCard` (respect
  `keepPlacement` and a dragged position). The card and ring move together.
  Scrim policy for version 1 steps: `Dim` 0.55 for read, 0.30 for action,
  exercise and challenge; `None` while paused.
- Route compatibility: run the five tutorial routes. A route that fails only
  because it clicks a dock control that is now hidden: set
  `tutorials/presentation=panel` at that route's start and add one line to
  `checks.txt` saying why. The coach itself is tested in Task 7.

Commit: `feat(tutorial): present lesson steps in the coach card`

### Task 6: Pills, lesson chip and lesson map

Depends on: 5. Size: about 380 lines, 5 files.

Read: `gui/workspacebar.cpp` (`rg -n "setObjectName|addWidget|addStretch"`),
`rg -n "stopAction|evolve.stop" gui/*.cpp`, the mockup's pill and map
(`rg -n "#pill|#map|mapRender"`).

- `gui/tutorial/lessonmap.{h,cpp}`: a side sheet (`tutorialLessonMap`) child of
  the main window, slides in from the right below the workspace bar (180 ms,
  or at once with reduced motion). Rows grouped by workspace (steps with no
  workspace under "Start" or "Finish"): number, kind icon, title, state chip
  (done, with help, retried, current). A row calls `reviewStep(index)` and
  closes the sheet. Esc closes it.
- Pause pill (`tutorialPill`, label `tutorialPillText`, button
  `tutorialPillAction`): lower right, 18 px from the window edges. Paused:
  "Paused · Step n of m" and Resume. Ring and scrim hidden.
- Running pill: when a command the learner sent during an active step is
  still running 600 ms after `commandSent`, hide the card and show "Running
  <first word of the command> · m:ss" with Stop. Stop triggers the existing
  Stop action (resolve `evolve.stop` with `Player::resolve` and `trigger()` it;
  that is the learner's click). The card returns on `commandFinished`.
- Lesson chip (`workspaceLessonChip`) in the workspace bar, before the search
  field: a progress ring and "<lesson title, 24 chars> · n/m". Visible only
  while a lesson is open. Click toggles the map. Expose it from
  `WorkspaceBar` with a setter; the Player reaches it through a new
  `Host::lessonChip` callback set in `gui/tutorial/tutorialshell.cpp`
  (`rg -n "host.manualUrl" gui/tutorial/tutorialshell.cpp`).
- Add `workspace.lessonChip` to `targets()` in `lesson.cpp` and regenerate the
  schema and listing.

Commit: `feat(tutorial): pause and running pills, lesson chip and map`

### Task 7: Coach route

Depends on: 6. Size: about 400 lines, 4 files.

Read: `gui/verify_tutorial.cpp` (its helpers and how it posts clicks:
`rg -n "static |QTest::|record\(" gui/verify_tutorial.cpp`), the registration
of `--verify-tutorial-author` in `gui/main.cpp` (`rg -n "verifyTutorialAuthor"`),
`$serial` in `planning/gui/validation/regressions.ps1`.

Create `gui/verify_tutorialcoach.cpp` (`int verifyTutorialCoach(Shell&,
Engine&, const QString &dir)`), register `--verify-tutorial-coach` in
`gui/main.cpp` the same way as `--verify-tutorial-author` (all four places),
add it to the GUI target and to `$serial` as `tutorial-coach`.

Checks (each a numbered evidence line):

1. Open `design-tour.json`, `evolve-first-run.json` and
   `editor-first-datafile.json` in coach mode; on every step the card is
   visible, inside the window, and does not intersect the primary target
   grown by 6 px (unless `overlaps` is reported, which must be logged).
2. A workspace hop: the ring is on the workspace button and the primary is
   "Go to <W>"; clicking it shows W and moves the card next to the target
   within 400 ms; the ring rect stays constant for the last 2 frames before
   the card moves (settle).
3. Hysteresis: a 2 px resize of a panel does not move the card; a 40 px move
   does.
4. Reduced motion (`EVOLVER_TUTORIAL_REDUCE_MOTION=1` child run): the card
   reaches its final rect in the first frame after a step change.
5. Pointer and keyboard input reach a ringed control under `Dim` (a click on
   `evolve.step` completes the step).
6. Pause shows the pill and hides ring and scrim; Resume restores them.
7. The running pill appears for `go 200` on the practice cube and Stop stops
   it (the engine reports the stop); the card returns.
8. The lesson map lists every step under the right workspace and Review works.
9. A floating dock target (float the Inspector) gets a ring in its own
   window.
10. Keyboard only: Ctrl+Alt+T focuses the primary; Enter, Alt+Left and Esc work.
11. Scales: run the route with `QT_SCALE_FACTOR=1.5` and `2`.

Write captures of a hop, a placed card at 100% and 200% into the route
directory. Record results in `checks.txt`. Run the five older tutorial routes
too.

Commit: `test(tutorial): coach route`

## Phase C2: tours, quizzes and blanks (milestone 7)

### Task 8: Lesson format version 2: kind, tour, quiz, card, scrim

Depends on: 7. Size: about 400 lines, 5 files (plus generated).

Read: `gui/tutorial/lesson.h`; `rg -n "stepFields|parseStep|FormatVersion|predict" gui/tutorial/lesson.cpp`
and the step parser around the hits; `gui/tutorial/practice.h` (how
`PredictDef` is declared and parsed); plan section 3.

- `FormatVersion` becomes the newest version (2); `Lesson::valid()` accepts 1
  and 2. A version 1 file with a version 2 field is an error naming the field
  and "needs format_version 2".
- New header `gui/tutorial/activity.h` (and `activity.cpp`), namespace
  `Tutorial`:
  ```cpp
  struct TourStop { QString target, title, text; QList<Annotation> annotations; };
  struct QuizChoice { QString text, feedback; bool correct = false; };
  struct QuizRegion { QString id, feedback; bool correct = false; };   // hotspot
  struct QuizValueFeedback { double near = 0, tolerance = 0; QString text; };
  struct QuizDef {
      QString type;          // single | multi | numeric | hotspot
      QString question, explanation, units, in = "card";
      QList<QuizChoice> choices;
      double answer = 0, tolerance = 0;
      QList<QuizValueFeedback> valueFeedback;
      QString hotspotTarget;   // the target the regions belong to
      QList<QuizRegion> regions;
      bool present() const { return !type.isEmpty(); }
  };
  struct CardHints { QString placement = "auto"; int width = 0; };
  ```
- `Step` gains `QString kind; QList<TourStop> stops; QuizDef quiz;
  CardHints card; QString scrim;` Kind inference for version 1 as in Task 5;
  version 2 requires `kind`. Validation: `tour` needs 1+ stops each with a
  known target; `quiz` needs `quiz`; single needs exactly one correct choice,
  multi at least one; numeric needs `tolerance > 0`; hotspot needs a target and
  1+ regions with exactly one correct; `scrim` is dim, block or none;
  `card.placement` is a placement name or `inside-tr`.
- New events `tour.finished`, `quiz.passed` (with `needs` "stops" and "quiz").
- Pure checker functions in `activity.cpp`:
  `QuizResult checkQuiz(const QuizDef &, const QList<int> &chosen, const QString &numeric, const QString &region)`
  returning `{bool correct; QString feedback;}` (wrong-choice feedback, value
  feedback by nearest match, "Enter a number" for a non-number).
- Units: version 1 inference for every bundled lesson; each validation error;
  each checker branch. Regenerate schema and listing; update the README "Steps
  and modules" table and add a "Format version 2" section (fields, kinds,
  example quiz and tour from the plan).

Commit: `feat(tutorial): lesson format 2 with kinds, tours and quizzes`

### Task 9: Tours and quizzes in the card

Depends on: 8. Size: about 400 lines, 5 files.

Read: `gui/tutorial/session.h`, `rg -n "StepHelp|Assistance" gui/tutorial/*.h`,
`recapLines` in `session.cpp`; the mockup's quiz and tour code
(`rg -n "kind==='quiz'|kind==='tour'"`).

- Session: `int stop() const`, `bool nextStop()`, `bool previousStop()`; a tour
  step completes with `tour.finished` after the last stop. Quiz attempts:
  `void noteAttempt()`, counted in `StepHelp` and in progress records (old
  records restore with 0). "Reveal answer" on a quiz is `revealSolution()`.
- `gui/tutorial/quizview.{h,cpp}`: the card activity for single (radio
  buttons styled as the mockup's choices), multi (check boxes) and numeric (a
  line edit with units and "± tolerance"). Check runs `checkQuiz`; the card
  feedback strip shows Correct with the explanation or Try again with the
  feedback; the primary becomes Next after a correct answer (then
  `quiz.passed` fires with the current token).
- Tours: the ring follows the current stop's target; dots above the title;
  primary "Next" or "Finish tour"; Back moves one stop first.
- Recap: add "n tries" for quizzes with more than one attempt and a
  per-workspace line "Design 4/4 on your own · Editor 3/3, one hint".
- Units for session stops, attempts, recap lines, progress round trip.
- Extend `verify_tutorialcoach.cpp`: a test lesson (written by the route into
  its directory) with a 3-stop tour, a single, a multi and a numeric quiz; answer
  each wrong once, then right; check feedback text, attempts and recap.

Commit: `feat(tutorial): tours and quizzes in the coach card`

### Task 10: Hotspot quizzes and new targets

Depends on: 9. Size: about 400 lines, 5 files.

Read: `targets()` in `lesson.cpp`; `Player::resolve` and `targetRect`
(`rg -n "Player::resolve|Player::targetRect" -A35 gui/tutorial/player.cpp`);
`Viewport::pickAt` and `Pick` (`rg -n "pickAt|struct Pick" gui/viewport.h`);
`gui/snapshot.h`; `rg -n "CONSTRAINT_EDGE|FIXED_EDGE|BARE_EDGE" src/extern.h`.

New parameterised targets, resolved in `Player::targetRect`:

- `design.parameter:NAME`: the Properties row editing design parameter NAME.
  Find how the Design properties panel builds parameter rows
  (`rg -n "parameters" gui/fluid/designpanels.cpp`), give each row's editor
  the object name `designParameter_<NAME>`, resolve by that name.
- `evolve.inspector:KEY`: the Inspector row whose key label is KEY (find the
  row widgets with `rg -n "setObjectName" gui/inspector.cpp`; add
  `inspectorRow_<KEY>` names if absent).
- `evolve.consoleInput`: the console line edit (`rg -n "setObjectName" gui/console/consoleinput.cpp`).
- `editor.line:N`: the rectangle of line N of the step's practice document in
  its `Ide::FeEditor` (use the same position-to-rect code as `ExerciseView::rect(int)`:
  `rg -n "::rect\(" -A25 gui/tutorial/exerciseview.cpp`).
- Viewport regions for hotspots, through a new `Host::regionAt(QString
  viewportTarget, QPoint windowPos) -> QString`, implemented in
  `tutorialshell.cpp` with `Viewport::pickAt` on the current snapshot:
  `contact-line` = a picked edge, or the facet edge nearest the pick, whose
  edge-type bits include `CONSTRAINT_EDGE` (0x20, `src/extern.h`, mirrored as a
  constant next to `EvolverDisplay` in `gui/snapshot.h`); `free-surface` = a
  picked facet with `constraintNumber < 0`; `wall` = a picked constraint
  display facet or a fixed edge; `none` otherwise. Pick tolerance 6 px.
- Hotspot quiz: the step's scrim is `Block` with the cutout on the hotspot
  target; a click inside the cutout is handled by the coach (not forwarded),
  mapped by `regionAt`, and checked with `checkQuiz`. The model is never
  selected or changed by this click.
- Catalog rows for each new target form; units for parsing the parameterised
  ids; route checks: each target resolves in the bundled tube fixture or the
  practice cube; a hotspot quiz on the cube passes on an edge click and
  explains a facet click. (The cube has no constraint edges; give the route
  lesson the `free-surface` region as correct there.)

Commit: `feat(tutorial): hotspot quizzes and parameter, inspector, console and line targets`

### Task 11: Choice blanks and card blanks

Depends on: 10. Size: about 300 lines, 4 files.

Read: `gui/tutorial/exercise.h` (`Blank`, `BlankCheck`), `exerciseview.cpp`,
README "Editor exercises".

- `blanks[].choices` (list of strings): the Editor slot shows a small combo
  box overlay in the blank's range (an `ExerciseView` child widget positioned
  with the blank rect). Choosing writes the text into the document through the
  editor (so Undo works). Checked with the blank's `token` check.
- Card blanks: a quiz `type` `blank` with `text` holding `{{blank:ID}}` markers
  and `blanks` with `token`/`integer` checks, shown as inline line edits in the
  card (no document). Reuse the blank checkers (`checkBlank` or its
  equivalent in `exercise.cpp`; `rg -n "^CheckReport|^BlankResult|check" gui/tutorial/exercise.h`).
- Units and route checks (wrong then right choice; card blank with feedback).
  Regenerate schema and listing; README section.

Commit: `feat(tutorial): choice blanks and blanks in the card`

## Phase C3: try it yourself (milestone 8)

### Task 12: Try definitions and the criteria evaluator

Depends on: 11. Size: about 400 lines, 4 files.

Read: `stateValue` in `gui/tutorial/exercise.h` and its implementation
(`rg -n "QString stateValue" -A40 gui/tutorial/exercise.cpp`); plan section
2 "Try it yourself".

In `activity.h/.cpp`:

```cpp
struct Criterion {
    QString label;
    QString value;          // expression over value paths, or a design: path
    QString text;           // for string criteria: the expected text
    double equals = 0, tolerance = 0;
    QString event, command; // event criterion: an outcome seen during the step, command regex
    QString source, wrong;  // reference note; wrong text with {value}
};
struct TryDef { QString goal; QList<Criterion> criteria; QString checkpoint; bool present() const; };
struct CriterionResult { enum State { Pass, Fail, CouldNotCheck } state; QString measured, message; };
using ValueSource = std::function<std::optional<QString>(const QString &path)>;
CriterionResult evaluate(const Criterion &, const ValueSource &, const QStringList &seenEvents);
std::optional<double> evaluateExpression(const QString &expr, const ValueSource &, QString *error);
```

- Expression grammar: numbers, value paths (`total_energy`,
  `bodies[1].volume`, `parameters[aa].value`, `design:parameters.AR`),
  `+ - * / ^`, unary minus, parentheses, `sqrt(...)`. Recursive descent, no
  other functions. A path that resolves to nothing or to a non-number gives
  CouldNotCheck with the path named. A body volume the published state marks
  not current gives CouldNotCheck (the flag is `volumes_current`:
  `rg -n "volumes_current" gui/tutorial/exercise.cpp`).
- Lesson: `checkpoints` (name to fixture path, resolved and checked like
  `practice.model`), step `try`, kind `try`, event `try.passed`.
  Validation: each criterion has `value` (+`equals`/`tolerance` or `text`) or
  `event`; `checkpoint` names a declared checkpoint.
- Units: the parser (precedence, `^` right-associative, errors), each source,
  CouldNotCheck cases, `{value}` substitution. Regenerate schema and listing.

Commit: `feat(tutorial): try-it criteria and checkpoints`

### Task 13: Design values and design events

Depends on: 12. Size: about 200 lines, 4 files.

Read: `Shell::applyDesignEdit` (`rg -n "void Shell::applyDesignEdit" -A30 gui/fluid/designpanel.cpp`),
`Shell::replaceDesignDocument` (`gui/fluid/designworkspace.cpp`),
`DesignParameter` and `Feature` in `gui/fluid/fluiddesign.h`.

- `Host::designValue(QString path) -> std::optional<QString>` in
  `tutorialshell.cpp`, reading `Shell::design` (the open Design document):
  `parameters.NAME` = the parameter's expression, trimmed;
  `activeShape` = the name of the only `FeatureKind::FluidShape` feature that is
  not suppressed (empty if none or several; check the rule against
  `gui/tutorials/fixtures/elliptic-tube.fe`, which is template 17:
  `rg -n "\"suppressed\"" gui/tutorials/fixtures/elliptic-tube.fe`);
  `features.NAME.suppressed`. The criteria `ValueSource` routes `design:`
  paths here.
- `Player::designChanged()` called from both Shell functions after the edit is
  committed; it emits `design.valueChanged` and clears a stale try result.
- Units for the path parsing; route check in Task 15.

Commit: `feat(tutorial): read Design values for try-it checks`

### Task 14: Try-it view: check, pass, not yet, retry

Depends on: 13. Size: about 400 lines, 4 files.

Read: the mockup's try code (`rg -n "kind==='try'|checkTry|cRetry"`);
`Player::retryPrediction` and `resetPractice` (they reopen a fresh copy);
`Player::commandSent` and `commandFinished`.

- `gui/tutorial/tryview.{h,cpp}`: goal text, criteria list (pending, pass,
  fail, could not check, each with the measured value), result strip. Footer:
  Hint and Show me as help links; primary "Check my result"; after a Fail,
  primary "Retry from <checkpoint>" when the step has one, otherwise "Check
  again"; after Pass, Next (fires `try.passed`).
- Check reads the latest published snapshot and design values only; it is
  refused (with "A command is still running") while a command the learner sent
  is running. Event criteria use the outcomes seen during the step (record
  `commandFinished` successes with their command text and token).
- Retry from checkpoint: copy the checkpoint fixture fresh into the practice
  root (`freshCopy` in `player.cpp`) and open it with `host_.openModel`;
  increment the retry count; clear the result and the seen events; a snapshot
  older than the reopened model's generation is ignored.
- Show me: pulse the ring; for a step whose target is
  `evolve.consoleInput` or `evolve.console`, set the console input text to the
  step's `solution` first line without sending it (find the console's input
  setter with `rg -n "class|setText|QLineEdit" gui/console/consoleinput.h`).
- Recap marks retried try steps.

Commit: `feat(tutorial): try it yourself with pass and retry`

### Task 15: Try-it route checks

Depends on: 14. Size: about 300 lines, 2 files.

Extend `gui/verify_tutorialcoach.cpp` with a route lesson on the practice cube
(`gui/tutorials/fixtures/cube.fe`, a checkpoint `seed` of the same file):

1. A Design try on the elliptic tube fixture: AR and th criteria fail with the
   template values and name them; after editing Properties (through the real
   editors), pass.
2. An Evolve try: criteria `total_energy` below a bound and an event
   criterion `engine.runSucceeded`. Check before running: Fail with measured
   values. Retry from seed reopens a fresh copy (path and generation change).
   Run 10, check: Pass.
3. Late snapshot: start a run, Retry before it finishes (Stop first through
   the pill), make sure the old run's final snapshot does not pass the step.
4. Show me fills the console input and sends nothing (History unchanged).
5. Compare the passing energy with a fresh CLI replay of the same commands
   (`bin/evolver.exe`), 10 digits, as the existing predict checks do.

Commit: `test(tutorial): try-it route checks`

## Phase C4: the Problem 5 lesson (milestone 9)

### Task 16: Problem 5 fixtures and CLI reference

Depends on: 15. Size: fixtures plus about 60 lines of evidence.

Source: `C:/Users/Henry/Documents/AAE518-Project5/submission/p5_AR1.5_th40_enddrop.fe`
(1764 lines; read only lines 1-75 and 1686-1764).

- `gui/tutorials/p5-elliptic/fixtures/p5-enddrop-seed.fe`: the source with
  its header line naming the team removed (line 1), otherwise byte-identical.
  Keep its CRLF/LF convention as the source has it.
- `gui/tutorials/p5-elliptic/fixtures/p5-enddrop-exercise.fe`: the seed with
  four markers: line 45 `parameter th = {{blank:th}}`, line 51
  `gap_constant {{blank:gap}}`, `Lref := sqrt({{blank:lref}});` and
  `vstar := {{blank:vstar}};` (`rg -n "^Lref :=|^vstar :=" ...`).
- CLI reference (TDM build `bin/evolver.exe`, no `-p`): load the seed, run
  `quiet on`, `fluid_solve`, `report`, `q`, `q`; record the wall time and the
  V*, E*, P* lines to 10 digits in
  `planning/gui/validation/tutorial-coach/p5-reference.txt` with the SHA-256 of
  the source and both fixtures. Run at Idle priority. If |E* − 0.2935| > 2e-3,
  stop and report.
- Also record the seed's V* (expected 0.4905058) and facet count (508) from a
  plain load and `report`.

Commit: `test(tutorial): Problem 5 fixtures and CLI reference`

### Task 17: The Problem 5 lesson

Depends on: 16. Size: about 300 lines of JSON plus resources.

Read: plan section 6 (the step table and failure paths); the mockup's
`STEPS` array (`rg -n "const STEPS" -A80 overlay-coach-mockup.html`) for the
exact wording; `gui/tutorials/tube-first-step.json` for a cross-workspace
lesson in version 1.

Create `gui/tutorials/p5-elliptic/lesson.json` (format version 2, id
`p5-elliptic-end-drop`, title "Problem 5: an end drop in an elliptic tube"),
with `practice.design` = `../fixtures/elliptic-tube.fe` (the existing bundled
copy of template 17), `checkpoints.seed` = `fixtures/p5-enddrop-seed.fe`, and
the 12 steps of plan section 6, using the mockup's text. Notes:

- Step 4 criteria: `design:parameters.AR` equals 1.5, `design:parameters.th`
  equals 40, `design:activeShape` text "End drop".
- Step 5 completes on `design.detachedDocumentOpened`; step 6 is an exercise
  on `fixtures/p5-enddrop-exercise.fe` with `gap` as a choice blank (0, 1)
  and engine check `parameters[th].value` = 40.
- Step 8 completes on `evolve.appliedPracticeShown`.
- Step 9 criteria: V* =
  `bodies[1].volume / (parameters[aa].value*parameters[bb].value)^1.5`
  equals 0.5 ± 1e-3; E* = `total_energy / (parameters[aa].value*parameters[bb].value)`
  equals the Task 16 reference ± 2e-3, `source` naming
  `research/jaron-2008/reports/problem5.html` and the reference file; event
  criterion `engine.commandSucceeded` with command `^\s*fluid_solve\b`;
  checkpoint `seed`; `solution` "fluid_solve".
- Step 10 numeric 0.9700707 ± 1e-3 with value feedback for 0.941 and 0.99.
- Step 11 hotspot on `evolve.viewport` with regions `contact-line` (correct),
  `free-surface`, `wall`.
- Add the lesson and both fixtures to `EVOLVER_TUTORIAL_FILES` in
  `gui/CMakeLists.txt` and to the Help > Tutorials list (the bundled list is in
  `gui/tutorial/tutorialshell.cpp`: `rg -n "tube-first-step" gui/tutorial/tutorialshell.cpp`).
- `tutorialBundled` units: the lesson loads with no diagnostics.

Commit: `feat(tutorial): Problem 5 end-drop lesson`

### Task 18: Problem 5 route

Depends on: 17. Size: about 400 lines, 3 files.

Create `gui/verify_tutorialp5.cpp`, `--verify-tutorial-p5` in `gui/main.cpp`,
`tutorial-p5` in `$serial`. Play the lesson from Start against the native
engine with real controls:

1. Tour, quiz (one wrong answer first), Design try (fail with th 30, then set
   AR 1.5 and th 40 in Properties and pass), Detach.
2. Exercise: `gap_constant 0` first (the gap explanation appears), then the
   correct four answers; the disposable engine check passes.
3. Quiz on line 1700; Apply and open Evolve with the checked copy.
4. Try: `g 10` first, Check gives Not yet with V* 0.4905 named; Retry from seed
   reopens a fresh copy; `fluid_solve` (allow 10 minutes), `report`, Check gives
   Pass; the measured E* equals `p5-reference.txt` to 1e-9.
5. Numeric quiz (0.941 then 0.97007); hotspot (a free-surface click, then a
   contact-line click found by projecting a published constraint edge's
   midpoint with `Viewport::projectPoint`).
6. Recap lists every step with the help used.

Run at 100% and with `QT_SCALE_FACTOR=2`. Captures of steps 2, 4, 6, 9 and 11
into the route directory.

Commit: `test(tutorial): Problem 5 lesson route`

### Task 19: Documentation, records and release checks

Depends on: 18. Size: docs and records.

- `gui/tutorials/README.md`: kinds, tours, quizzes (all four types), choice and
  card blanks, try it yourself with checkpoints, the coach and panel modes,
  reduced motion; regenerate the listing.
- `gui/user-guide.html` tutorials section (`rg -n "utorial" gui/user-guide.html`):
  the coach card, pills, map, panel mode, the Problem 5 lesson.
- `planning/gui/DECISIONS.md` D-251: add a "Built" paragraph listing what
  shipped and any deviation from the plan.
- `planning/gui/STATUS.md`: replace the coach paragraph with the result and
  open items.
- Full native regression matrix (`regressions.ps1 ... -Summary
  planning/gui/validation/tutorial-coach/regressions-native.txt`); compare with
  Task 1's matrix; every new failure needs a cause.
- CLI smoke; package (`packaging\windows\stage.ps1`, then `selftest.ps1`) and
  the hash updates the packaging docs require; confirm the installed GUI lists
  the Problem 5 lesson.
- `bin/` copies verified with `cmp`.

Commit: `docs(tutorial): coach, activities and the Problem 5 lesson`

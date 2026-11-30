# Handoff: finish the guided tutorial plan (milestone 5) in a cloud session

Paste the prompt below into a cloud Claude Code session started on this
repository at branch `feat/tutorial-player`. Milestones 2-4 must be pushed to
that branch first.

---

You are finishing the guided tutorial system for the Surface Evolver desktop
GUI. The plan is `planning/gui/tutorial-preview/tutorial-system-plan.md`.
Milestones 2, 3 and 4 are built on branch `feat/tutorial-player` (decisions
D-246, D-247 and D-248 in `planning/gui/DECISIONS.md`; state in
`planning/gui/STATUS.md`). Your job comes in two parts. First, close the
three open milestone-4 failures listed under "Known state at handoff" at the
end of this prompt. Then build **milestone 5: independent practice and author
tools**. Work on a new branch `feat/tutorial-authoring` from
`feat/tutorial-player`.

## Read first, in this order

1. `CLAUDE.md`, `AGENTS.md`, `gui/AGENTS.md`. These are the rules: one
   dispatcher (`Shell::dispatch`), the engine is the only numerical authority
   (D-003), protocol v1 is frozen, every feature needs a real-window
   `--verify-<name>` route, and pure logic needs unit suites in `gui/tests/`.
2. The plan, all of it. Milestone 5's row and the "Teaching activities",
   "Authoring contract" and "Delivery and acceptance" sections are your spec.
3. D-246, D-247 and D-248, then `gui/tutorials/README.md` (the current lesson
   format, the events and the target catalog).
4. The code: `gui/tutorial/lesson.{h,cpp}` (loader, validator, catalog),
   `session.{h,cpp}` (step state and tokens), `exercise.{h,cpp}` (blanks,
   edits, checkers), `exerciseview.{h,cpp}`, `player.{h,cpp}` (dock, overlay,
   observers), `tutorialshell.cpp` (the Shell host and feature pins). Read
   `gui/verify_tutorial*.cpp` to see how the three routes drive production
   controls. Read `gui/tests/test_tutorial*.cpp`.

## What to build (milestone 5)

Use the plan's wording as the acceptance spec. In short:

1. **Prediction activity** ("Predict, run, explain"). A step records the
   learner's prediction (for example, the direction of the energy change)
   before Run is enabled for the step. It then shows the actual before and
   after values from that run's published state, and explains them. A wrong
   prediction offers discussion and a retry. The values come from published
   state only. Never send a `print` or `recalc` to read them.
2. **Diagnose and repair activity**. Use a practice datafile with an authored
   fault, such as an invalid vertex reference. The step offers the relevant
   Problems entry, lets the learner edit, then rechecks with the disposable
   preview engine. Reuse the Editor's Problems panel and
   `Authoring::DisposableValidation`. Do not add a second validator.
3. **Independent challenge and transfer**. Run a guided sequence with the tags
   hidden, and complete it from observed operations and their successful
   results (fresh cube, refine once, ten iterations). Hints are on demand.
4. **Assisted and independent recap**. The closing recap says which steps
   were done independently and which with a hint, a solution or a revealed
   answer. Session already tracks `assisted`. Extend it; do not replace it.
5. **Progressive help stage**. Add a local manual link between the hint and
   Show solution (the plan's "first a conceptual hint, then a local manual
   link or worked example, then Reveal solution"). Use the `doc/` HTML manual
   anchors that `actions.cpp` already uses.
6. **Schema and catalog for authors**. Ship a JSON Schema for the lesson and
   module files beside `gui/tutorials/`. Add a target and event catalog view
   that lists control names, owning workspace, outcome events and checker
   types. The catalog in `lesson.cpp` is the single source, so generate both
   from it. Add a unit test that the schema and the catalog agree.
7. **Validate and preview**. An author can open a lesson, validate it (with
   diagnostics that name the file, module, step and field, as now), and jump
   straight to any step with its declared practice fixture.
8. **Author guide**. Extend `gui/tutorials/README.md` so that a second author
   can build a lesson from reusable modules and a fixture with no C++ edits.
9. **New bundled lessons** for prediction, repair and transfer, using shared
   modules from `common.json` where they fit.

Keep everything additive. Existing lessons, events and saved progress must
keep working, and a lesson file stays `format_version` 1 unless a decision
entry says why it must change. A lesson starts engine activity only through an
explicit learner operation.

## Exit check (from the plan)

- A second author builds a lesson from reusable modules and a fixture, with
  no C++ edits, for supported targets and checks. Prove this with a route that
  loads a lesson written only from the guide's examples.
- Replay that lesson using only the keyboard and at 200% display scale
  (`QT_SCALE_FACTOR=2`). Tagged controls must still take pointer and keyboard
  input.
- Unit suites for every new pure function: schema/catalog agreement, the
  prediction record, repair recheck outcomes and recap classification.
- New real-window routes (`--verify-tutorial-practice` or similar, wired in
  `gui/main.cpp`, `gui/CMakeLists.txt` and appended once to
  `planning/gui/validation/regression-routes.txt`). Also rerun `tutorial`,
  `tutorial-exercise` and `tutorial-tube`.

## Environment limits in the cloud, and how to report them

The pinned toolchain is Windows-only: Qt 6.8.3 with MinGW-w64 GCC 13.1.0 for
the GUI, and TDM-GCC 10.3 for the engine. A cloud container is Linux, so:

- Build with GCC on Linux against Qt 6.8.3 (conda-forge or aqtinstall), and
  build the headless `evolver-engine` from this checkout. The Unix commands
  are in `AGENTS.md`. See `planning/gui/validation/workspace-redesign/README.md`,
  "Environment", for how an earlier cloud session did it: Xvfb, the xcb
  platform, 1600x960, and Mesa llvmpipe.
- Run the real-window routes under Xvfb with the xcb platform. Never use the
  offscreen or minimal Qt platform for a route. Record llvmpipe as a
  diagnostic, not as real desktop OpenGL.
- `regressions.ps1` is Windows PowerShell. Run the same route list through an
  equivalent shell loop: one route per process, with the `$serial` routes run
  alone.
- Report every Windows-native gate as **blocked, not passed**, with the exact
  rerun command. This covers the native build, native routes, per-monitor DPI,
  `bin/` copies and the package. Follow the "Blocked: Windows-native gates"
  section of the workspace-redesign README. CLAUDE.md requires builds to be
  copied into `bin/`. That needs a native Windows build, so list it as a
  follow-up for the next Windows session.
- Do not edit or regenerate `src/lexyy.c` or `src/ytab.c`. Milestone 5 needs
  no engine change. If a checker seems to need an unpublished engine value,
  scope it to an explicit supported read or defer it, as the plan says.

## Records to update when done

- `planning/gui/DECISIONS.md`: a D-249 entry (or more) for the design choices.
- `planning/gui/STATUS.md`: the tutorial paragraph. Say that milestone 5 is
  done, list what was checked where, and list what is still blocked on Windows.
- `gui/README.md` "Guided tutorials", `gui/user-guide.html` (the `tutorials`
  section) and `gui/tutorials/README.md`.
- Evidence in `planning/gui/validation/tutorial-practice/checks.txt` (compact
  text; keep failed first attempts; raw captures stay untracked).
- Commit on `feat/tutorial-authoring`, push, and open a PR into
  `feat/tutorial-player` (or into `main` if milestones 2-4 have merged by
  then). Follow the attribution rules in the session's system prompt.

## Known state at handoff (2026-11-29). Finish milestone 4 first

Milestone 4 is code-complete but **uncommitted**, and three route checks still
fail. None of milestones 2-4 is committed yet. Commit the working tree on
`feat/tutorial-player` before you start, or ask the user to.

Native Windows results (build `build-gui-main`, engine `bin/evolver-engine.exe`):

- Units: 293 suites, 10,397 passed, 0 failed. These include the new
  `tutorialExerciseEdits` and `tutorialTubeLesson` suites.
- `tutorial-tube`: 60/61. These pass: feature pins checked by the Design
  pick (including after a resize, and withdrawn on suppress), the refused
  wrong-design Detach, the matched Detach, the detached exercise (2 rejected,
  3 passed by the disposable engine), the refused Apply of another document,
  the failed load, the Apply interrupted by Pause, the matched Apply, the
  paused late Step reply, and the energy against a fresh CLI. The energy after
  two Steps is 13.089088235986978 in both, a relative difference of 0.
  - **FAIL "Show target opens the Study panel and outlines Detach".** After
    Show target, the Study dock and the Detach button are both visible, yet
    `Player::targetRect("design.detach")` stays null. The dock says "The
    control for this step, Detach, is not visible." The suspect is
    `Player::resolve`. It takes the first `findChildren<QWidget*>("designStudy_detach")`
    match that is visible, and `renderDesignPanels` rebuilds the button, so a
    stale twin or a zero `visibleRegion()` from a not-yet-laid-out widget is
    likely. Fix it in `player.cpp` (`resolve` and `targetRect`), not in the
    route.
- `tutorial`: 58/59. **FAIL "both annotated Design controls resolve"**
  (Properties). The new catalog rows `design.study` and `design.detach` make
  the route's catalog sweep open the Study dock, which is tabbed over
  Properties. Hiding `designStudyDock` after the sweep
  (`verify_tutorial.cpp`) did not fix it. Raise `propertiesDock` too, or make
  Show target and the sweep raise the tab that holds the target.
- `ide-session`: 58/59. **FAIL "Where am I is off with the published reason:
  Print the stack trace".** This is probably unrelated to tutorials (the
  2.70a engine merge). Check it against `main` before you touch it.
- `tutorial-exercise` 64/64 and `workspace-navigation` 177/177 each passed
  only on retry. `workspace-navigation`'s first run crashed with exit
  -1073740286. `fluid-physics` passed 170/170.
- Not written yet: `planning/gui/validation/tutorial-tube/checks.txt` (copy
  the route's `checks.txt` in once it passes) and the milestone-4 paragraph in
  `planning/gui/STATUS.md`. D-248, `gui/README.md`, `gui/user-guide.html` and
  `gui/tutorials/README.md` are written.
- Milestone-4 files: `gui/tutorial/*` (lesson, exercise, player and
  tutorialshell edits), `gui/fluid/designpanel.cpp` (the Detach report),
  `gui/workspaces.cpp` (the Apply begin and resolve reports), `gui/shell.h`,
  `gui/main.cpp`, `gui/CMakeLists.txt`, `gui/verify_tutorialtube.cpp`,
  `gui/tutorials/tube-first-step.json`, `gui/tutorials/fixtures/elliptic-tube.fe`,
  `gui/tests/test_tutorialexercise.cpp`, and `regression-routes.txt` and
  `regressions.ps1` (the `tutorial-tube` route, run serially).
- Gotcha: `QTest::keyClicks` with a `"\n"` in the string crashed the GUI
  (exit -1073740286). Send `Qt::Key_Return` with `keyClick` instead.
- The milestone-1 mockup (`guided-tutorial.html`) still waits for the user's
  review. Do not block on it, but do not delete it.
- Known gaps you may close if they fit: engine-element pins (generation,
  revision, oriented source ID) and local manual links as a help stage
  (item 5 above).

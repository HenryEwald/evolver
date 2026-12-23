# Overlay coach: Windows handoff (D-251)

Branch `feat/tutorial-coach`. Tasks 2-15 of
[overlay-coach-tasks.md](../tutorial-preview/overlay-coach-tasks.md) are implemented and committed,
one commit per card. They were built and checked only in a Linux cloud container
with Ubuntu's Qt 6.4.2 under Xvfb (llvmpipe), which is diagnostic, not the pinned
kit. Evidence, failed first attempts included, is in
`planning/gui/validation/tutorial-coach/checks.txt`.

Still open:

- Task 1 (native milestone-5 records) was not run. Its input,
  `planning/gui/validation/tutorial-practice/regressions-native.txt`, exists
  only on the Windows machine.
- Tasks 16-18 (the Problem 5 lesson) are blocked. They need
  `C:/Users/Henry/Documents/AAE518-Project5/submission/p5_AR1.5_th40_enddrop.fe`,
  which is not in the repository.
- Task 19's native parts (full matrix, package, `bin/`) are not run.

Nothing in `src/`, `gui/protocol/`, the fluid generators or the templates
changed. `src/lexyy.c` and `src/ytab.c` are untouched. No engine or CLI bytes
changed.

## 1. Build with the pinned kits

Run in PowerShell at the repository root (commands from `gui/README.md`, "Pinned
Windows kit"):

```powershell
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
cmake --build build-gui --parallel 4
```

Code that only the Windows build compiles: `gui/tutorial/coach.cpp` calls
`SystemParametersInfoW` (`SPI_GETCLIENTAREAANIMATION`, `SPI_GETHIGHCONTRAST`,
`HIGHCONTRASTW`) under `Q_OS_WIN`. Watch that file's warnings.

The engine (`build-native-270`, TDM-GCC 10.3) is unchanged. Rebuild it only if
the build tree is missing. Never mix the two toolchains.

The Linux build needed local edits to six files for Qt 6.4: `theme.cpp`,
`main.cpp`, `announce.cpp`, `authoring/sourceimport.cpp`, `fluid/profiles.cpp`
and `mcp/tools_export.cpp`. Those edits were never committed. The branch keeps
the Qt 6.8 code as it was, so no reverting is needed on Windows.

## 2. Units

```powershell
& build-gui/gui/bin/evolver-gui-unit.exe
```

Expected: 0 failures. Linux had 28 failures, all fluid baselines recorded on
Windows. The tutorial suites (Linux counts) are `tutorialCoachPlace` 31,
`tutorialFormat2` 57, `tutorialTourQuiz` 18, `tutorialParameterTargets` 15,
`tutorialCardBlanks` 16, `tutorialCriteria` 40, `tutorialDesignValues` 9,
`tutorialTryHelp` 5 and `tutorialSchema` 19. If `tutorialSchema` fails on CRLF,
regenerate as the Global Constraints say and diff before committing.

## 3. Routes

```powershell
planning/gui/validation/regressions.ps1 -Build build-gui -Engine build-native-270/bin/evolver-engine.exe `
  -Routes tutorial,tutorial-exercise,tutorial-tube,tutorial-practice,tutorial-author,tutorial-coach
```

Linux results: `tutorial` 61/61, `tutorial-exercise` 64/64, `tutorial-tube`
61/61, `tutorial-author` 29/29, `tutorial-coach` 122/122 (also at 150% and
200%) and `tutorial-practice` 69/70. The `tutorial-practice` failure was
environmental: it runs `<repo>/bin/evolver`. On Windows that check should pass.

Then:

- Run `tutorial-coach` with `QT_SCALE_FACTOR=1.5` and `2`. Then run it once at
  each desktop scale (100/125/150/200%) without `QT_SCALE_FACTOR`.
- Run `tutorial-author` with `QT_SCALE_FACTOR=2`, as milestone 5 did.
- Neighbouring routes touched by this branch: `workspace-navigation`,
  `workspace-visual` (lesson chip in the workspace bar), `design-workspace`,
  `design-layout` and `fluid-templates` (Design edits now notify the tutorial),
  `ide-session`, `control-ledger`, `shell` and `workflow`. Linux results are in
  `checks.txt`, "Task 19".
- Then the full matrix with `-Summary planning/gui/validation/tutorial-coach/regressions-native.txt`.
  Compare it with Task 1's `tutorial-practice/regressions-native.txt` and give
  every new failure a cause.

Points that may differ natively:

- The running pill appears only for a command still running 600 ms after it was
  sent. The route uses `go 1000000` because `go 200` on the coarse cube finished
  sooner in Linux.
- The coach route measures the hop's 400 ms budget from the moment the target
  workspace is shown, not from the click. Under llvmpipe, building Design took
  576-673 ms at 150% and 200%.
- Reduced motion is tested in-process (`qputenv`), not in a child run.

## 4. bin/ copies

Copy `evolver-gui.exe` and `evolver-gui-unit.exe` into `bin/` and check each
with `cmp`. Engine and CLI bytes did not change.

## 5. Task 1, unchanged

Follow its card: `tutorial` five times serially, the five tutorial routes at
100% and 200%, the "Native Windows" section of
`tutorial-practice/checks.txt`, and committing `regressions-native.txt`.

## 6. Tasks 16-18 (blocked on the source file)

Follow the cards as written. Task 16: copy the source without its first line
(team names) to `gui/tutorials/p5-elliptic/fixtures/p5-enddrop-seed.fe`, make
the exercise copy with the four markers, run the CLI reference at Idle priority,
and stop if |E* − 0.2935| > 2e-3. What the code already provides:

- Format version 2 has everything the lesson needs: `tour`, quiz `single`,
  `numeric` (value feedback) and `hotspot` (`evolve.viewport`; regions
  `contact-line`, `free-surface`, `wall`), `try` with `design:` criteria and the
  `checkpoints.seed` Retry, choice blanks (`gap`), and `editor.line:1700` for
  step 7's quiz.
- On the real fixture the hotspot's `contact-line` is an edge with the
  `CONSTRAINT_EDGE` bit (`Shell::tutorialRegionAt`). The cube route could only
  test `free-surface` and a miss.
- Add the lesson and fixtures to `EVOLVER_TUTORIAL_FILES` in `gui/CMakeLists.txt`
  and to the Help > Tutorials list in `gui/tutorial/tutorialshell.cpp`.
- The Task 18 route can copy the coach route's helpers: `setParameter`
  (Properties edits through the browser), the visible-control lookups, the
  pill's Stop and the CLI replay beside the engine.

## 7. Task 19, native part

Then do the rest of Task 19:

- Package: `packaging\windows\stage.ps1`, then `selftest.ps1`, and the hash
  updates the packaging docs require. Confirm the installed GUI lists the
  Problem 5 lesson once Task 17 exists.
- Update the STATUS coach paragraph and the "Built" paragraph of D-251 with the
  native results.

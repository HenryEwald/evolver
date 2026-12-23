# Handoff: finalize the guided tutorials (milestones 2-5) on native Windows

Paste the prompt below into a **local** Claude Code session on the Windows 11
machine with the pinned kits (D-139), at the repository root, on `main` at or
after the commit that adds this file. Milestones 2-5 are merged into `main`
(merge `bbd19b65`, PRs HenryEwald/evolver#2 and the milestone 2-4 commits).

---

You are finalizing the guided tutorial system of the Surface Evolver desktop GUI
on native Windows. Milestones 2-5 are code-complete and merged into `main`
(decisions D-246, D-247, D-248, D-249 in `planning/gui/DECISIONS.md`). Milestone 5
was built and checked only in a Linux cloud container, so every Windows-native gate
is still open. Your job is to run those gates, fix what fails, copy the builds into
`bin/`, rebuild the package, and record the results. Work on a new branch
`feat/tutorial-windows` from `main`.

## Read first

1. `CLAUDE.md`, `AGENTS.md`, `gui/AGENTS.md`, `gui/README.md` ("Pinned Windows kit",
   "Guided tutorials"). These are the rules; in particular: builds land in `bin/`
   (verify each copy with `cmp`), never use the offscreen/minimal Qt platform for a
   route, and report failures with their output.
2. D-249, then `planning/gui/validation/tutorial-practice/checks.txt`. Its last section
   ("Blocked: Windows-native gates") is your checklist; its "Failed first attempts"
   explain what was already fixed and why.
3. `planning/gui/STATUS.md`, the tutorial paragraph.

## What changed that Windows has never run

- New code: `gui/tutorial/practice.{h,cpp}`, `schema.{h,cpp}`, `catalogview.{h,cpp}`;
  large edits to `player.{h,cpp}`, `lesson.cpp`, `session.cpp`, `exercise.cpp`,
  `tutorialshell.cpp`; new routes `gui/verify_tutorialpractice.cpp` and
  `gui/verify_tutorialauthor.cpp`; unit suite `gui/tests/test_tutorialpractice.cpp`.
- **`gui/engine.cpp`** (`Engine::~Engine`): disconnects the control socket and server
  and clears its callbacks before members are destroyed. Valgrind showed a
  use-after-destruction whenever a running Editor preview was replaced (heap
  corruption, intermittent aborts in `tutorial-tube`). This touches every engine
  session, so **every engine-backed route must be rerun**, not only the tutorial ones.
  It may also be the cause of the native `workspace-navigation` crash
  (exit -1073740286) seen before milestone 5; confirm or refute that.
- Route edits for timing: `tutorial-exercise` and `tutorial-tube` now read
  `checkRunning()` right after clicking Check, before the event loop runs.
- Ctrl+Alt+T (application shortcut) focuses the Tutorial dock. Check it does not
  collide with anything on Windows (AltGr is Ctrl+Alt on some keyboard layouts:
  try a German or Polish layout, where AltGr+T may be a character).

## Steps

1. **Builds** (PowerShell, repository root, the exact commands in `gui/README.md`):
   engine and CLI with TDM-GCC 10.3 (`build-native-270`, `-G "MinGW Makefiles"`,
   `-DEVOLVER_HEADLESS=ON -DEVOLVER_BUILD_ENGINE=ON -DEVOLVER_BUILD_GUI=OFF`), and the
   GUI with `C:/Qt/Tools/mingw1310_64` and `C:/Qt/6.8.3/mingw_64` (`build-gui`).
   The engine source (`src/`) did not change in milestone 5; rebuild it anyway so the
   GUI routes run against a matching engine, and say whether its bytes changed.
2. **Unit suites**: `build-gui/gui/bin/evolver-gui-unit.exe`. Expect 0 failures.
   - The Linux run had 28 failures in `fluidSiEmissionCompatibility`,
     `generatorGradient` and `fluidZeroVaneEquivalence` (byte/SHA-256 baselines
     recorded on Windows). They should pass natively; if not, that is a regression to
     investigate, not to re-baseline.
   - `tutorialSchema` compares `gui/tutorials/tutorial.schema.json` and the README's
     catalog listing with what the code generates (CRLF-tolerant). If it fails, the
     catalog changed without regenerating: run the unit binary with
     `EVOLVER_WRITE_TUTORIAL_SCHEMA=gui/tutorials/tutorial.schema.json` and
     `EVOLVER_WRITE_TUTORIAL_CATALOG=<file>` and paste the listing between the
     `<!-- catalog:begin -->` markers in `gui/tutorials/README.md`.
3. **Tutorial routes, native, 100%**: `planning/gui/validation/regressions.ps1 -Build
   build-gui -Engine build-native-270/bin/evolver-engine.exe -Parallel 4 -Routes
   tutorial,tutorial-exercise,tutorial-tube,tutorial-practice,tutorial-author`.
   All five are expected to pass (Linux: 59/59, 64/64, 61/61, 70/70, 29/29).
   `tutorial-tube`, `tutorial-exercise`, `tutorial-practice` and `tutorial-author`
   are in `$serial`. Run `tutorial-tube` at least three times (it was intermittent
   before the Engine fix).
4. **200% and DPI**: the same five routes with `QT_SCALE_FACTOR=2`, then
   `tutorial-author` and `tutorial-practice` at Windows desktop scale 100, 125, 150 and
   200%, including a move between monitors of different scale if two are available.
   `tutorial-author` is the milestone-5 exit check: a lesson written only from the
   author guide's examples, replayed keyboard-only, with pointer and keyboard input on
   tagged controls under the overlay.
5. **Full regression matrix** (Engine change):
   `planning/gui/validation/regressions.ps1 -Build build-gui -Engine
   build-native-270/bin/evolver-engine.exe -Parallel 4 -Summary
   planning/gui/validation/tutorial-practice/regressions-native.txt`. Compare with the
   last native matrix in `planning/gui/validation/`; every new failure needs a cause.
   Two known items to settle:
   - `ide-session` failed natively before milestone 5 on "Where am I is off with the
     published reason: Print the stack trace" (probably the 2.70a engine merge, not
     tutorials). It passed on Linux. Check it against a `main` build from before the
     tutorial merge (`e444db20`) before you change anything.
   - `workspace-navigation` crashed natively once (exit -1073740286). Run it several
     times and say whether the Engine fix removed the crash.
6. **Manual checks in a real window** (a few minutes, record what you saw):
   Help > Tutorials lists seven lessons, Validate and preview lesson..., Author catalog.
   Run "Predict, run, explain" end to end: Manual opens `doc/single.htm#g` in the
   default browser (the routes replace the browser with a recorder), and Predict again
   reopens a fresh cube. Run "Diagnose and repair": Show the problem selects the
   Problems row and moves to line 26. Run "Refine and run on your own" using File >
   Open recent for the fresh cube.
7. **`bin/` copies** (CLAUDE.md): copy `build-gui/gui/bin/evolver-gui.exe` and
   `evolver-gui-unit.exe` into `bin/`; copy `evolver-engine.exe` and `evolver.exe`
   only if their bytes changed. Verify every copy with `cmp`. Note: the cloud session
   left nothing in `bin/`; if a stray Linux `bin/evolver`, `bin/evolver-engine` or the
   symlink `bin/evolver.exe -> evolver` appears in your checkout, it is not tracked
   (`bin/*` is ignored) and must not be used.
8. **Package**: `packaging\windows\stage.ps1`, then `powershell -ExecutionPolicy Bypass
   -File packaging\windows\selftest.ps1 -Installer <out>\SurfaceEvolver-<version>-win64-setup.exe`.
   The executable changes invalidate the recorded installer hashes; update them as the
   packaging docs say. Confirm the installed GUI finds the bundled lessons (they are
   Qt resources) and that Manual links resolve against the installed `doc/`.

## Fixing failures

- Fix product bugs in product code, not in the route, unless the route is wrong
  about the product; say which in the evidence (as the milestone-5 evidence does).
- Keep lesson files at `format_version` 1 and protocol v1 frozen; the engine stays the
  numerical authority (D-003); the tutorial player still sends no engine command.
- Do not edit or regenerate `src/lexyy.c` or `src/ytab.c`.
- Gotcha: `QTest::keyClicks` with `"\n"` crashed the GUI natively; use
  `QTest::keyClick(..., Qt::Key_Return)`.

## Records to update

- `planning/gui/validation/tutorial-practice/checks.txt`: add a "Native Windows"
  section at the top (build ids, kits, unit counts, every route with pass/total, the
  DPI runs, the package self-test), keeping the Linux section below it and any failed
  first attempts.
- `planning/gui/validation/tutorial-tube/checks.txt`: the native tube result.
- `planning/gui/STATUS.md`: replace "Checked only in a Linux cloud container ... Blocked
  on Windows ..." with the native results, and list anything still open.
- D-249: add one line only if a native fix changed a design choice.
- The milestone-1 mockup (`planning/gui/tutorial-preview/guided-tutorial.html`) still
  waits for the user's review; do not delete it.

Commit on `feat/tutorial-windows`, push, and open a PR into `main`. In the final report
list which `bin/` files were updated (verified with `cmp`), every gate as passed or
failed with its output, and anything left blocked.

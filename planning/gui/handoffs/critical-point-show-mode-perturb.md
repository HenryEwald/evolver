# Handoff: fix Show mode and Perturb in the Stability tools (2.70a engine)

Written 2026-11-30 during the Windows tutorial finalization (branch
`feat/tutorial-windows`). Nothing here is fixed yet.

## Symptom

In RESULTS > STABILITY, two of the four tools no longer work:

- **Modes > Show mode** ends with "Show mode did not finish: the mode was not
  computed. Restore surface puts the saved copy back."
- **Perturb > Perturb and relax** ends with "Perturb did not finish: no side was
  relaxed". As a result, Load + and Load − stay disabled.

Classify point, the mode list and Track λ_min still work.

The failure is the same on the route fixture and on a real model:

- **Route:** in the native regression matrix (`build-gui-main`, engine
  `build-native-270`, 2026-11-30), `--verify-critical-point` fails 5 checks
  (`build-gui-main/regressions/critical-point/checks.txt`):
  - `FAIL Show mode moves the surface and reports it`
  - `FAIL Perturb finds the saddle along mode 1`
  - `FAIL stabilityLoadMinus enabled`
  - `FAIL Load the - side`
  - `FAIL the - side is the lower-energy relaxed surface`

  The route's own screenshots show both messages: `mode-1.png` and
  `perturb.png` in that folder.
- **Real model:** the solved AR 1.5 plug from AAE518 Project 5
  (`C:\Users\Henry\Documents\AAE518-Project5\build\verify\p5_AR1.5_th40_plug.dmp`).
  Classify point gives inertia 0 / 0 / 5650 and lists five modes, then Show mode
  fails. The console shows the GUI's generated command
  `foreach vertex gui_cp_v do { gui_cp_v.__velocity[1] := ...` ending in
  `[execution 12 completed: error at READY_MAIN]`.

## Root cause

Both tools build their move with `moveAlong()`, in
`gui/criticalpoint.cpp:145-158`. Show mode calls it at line 409 and Perturb at
line 481. `moveAlong()` runs `eigenprobe(λ, 100)`, which leaves the
eigenvector in `__force`. It then copies that vector into `__velocity` and
calls `move`:

```
gui_cp_v.__velocity[i] := gui_cp_v.__force[i]      (criticalpoint.cpp:150)
... move gui_cp_s                                  (criticalpoint.cpp:156)
```

The 2.70a engine refuses that assignment. Reproduced in the terminal CLI:

```
$ bin/evolver.exe fe/cube.fe   (g 10; r; g 20; eigenprobe(0.1,100); then)
Enter command: foreach vertex vv do { vv.__velocity[1] := vv.__force[1] }
ERROR 3017: v_velocity is a read-only attribute.
```

Why this used to work:

- `src/storage.c:1068-1072` marks `V_FORCE_ATTR` and `V_VELOCITY_ATTR` as
  `READ_ONLY_ATTR`.
- In 2.70a, `check_readonly_attr()` (`src/yexparse.c`, near line 4980) honours
  that flag for every attribute.
- In 2.30c, the same function only blocked `__vertex_normal` (2.30c
  `src/yexparse.c:4511-4515`), so writing `__velocity` was allowed.

The critical-point tools (D-243, commits 3f49ff6b, 2faaaa2f, baa2b04e) were
written and verified on the 2.30c engine. That branch did not contain the 2.70a
merge `ad8af94f`. The break appeared when both landed on `main`.

The unit tests (`gui/tests/test_criticalpoint.cpp`) did not catch it. They only
check the generated command text and the parsers, not engine acceptance. Only
the real-engine route does.

## Fix options (choose one, then record it as a decision)

**A. Engine: let scripts write `__velocity` again.** Drop `READ_ONLY_ATTR` for
`V_VELOCITY_ATTR` at `src/storage.c:1072`, keeping its `FIXED_SIZE_ARRAY` flag.

- For:
  - It restores exactly the behaviour the tools were built and verified on.
  - It is a one-line change, and the GUI stays as it is.
- Against:
  - It makes the fork differ from stock 2.70a.
  - Before changing it, check why Brakke made velocity read-only. Does any
    iteration step assume nothing outside the engine writes velocity between
    `g` and `move`?
- `__force` can stay read-only, because the GUI only reads it.

**B. GUI: move the vertices without writing `__velocity`.**

- Store the scaled eigenvector in a new GUI vertex attribute, for example
  `gui_cp_d real[3]`. Declare it with the other `gui_cp_*` attributes at
  `criticalpoint.cpp:186-193`; it does not exist yet.
- Then set the coordinates directly: `x := x + s*gui_cp_d[1]`, and the same
  for y and z.
- Then project onto the constraints. Plain coordinate assignment does not
  project. Find the right step and verify it on a constrained model: for
  example a `g 0`-style recalc, or the projection the engine applies after
  `move`. The plug has vertices on constraints 1 and 2, and constraint 2 is
  one-sided.
- For:
  - It works on stock 2.70a, and the engine stays untouched.
- Against:
  - The projection is new behaviour, so the step-size logic (the largest move
    is a fraction of the mean edge) has to be re-checked against `move`.

Recommendation: **A**, unless the read-only flag guards something real. It is
the smaller change, and it puts back the verified D-243 behaviour. If A is
rejected, do B, and add a unit test that the generated text contains no
assignment to `__velocity` or `__force`.

Whichever option is chosen, also do these:

- Add a real-engine check that fails on ERROR 3017. One way is to scan the
  route's console transcript for `ERROR` after each Stability command, so this
  kind of break shows as a clear check instead of "did not finish".
- Make the panel show the engine's error line, not just "the mode was not
  computed".
- Record the decision as a new D-nnn in `planning/gui/DECISIONS.md`, and update
  D-243's "engine stays frozen" note if A is chosen.

## Rules

- Do not edit `src/lexyy.c` or `src/ytab.c`.
- Protocol v1 stays frozen.
- Fix this in product code. Do not weaken the route checks.
- New engine `.c` code follows `src/AGENTS.md`: `ARGS` prototypes, `REAL`,
  `kb_error`.

## Gates (all must pass)

1. Build:
   - Engine and CLI with TDM-GCC 10.3 in `build-native-270`.
   - GUI with Qt 6.8.3 and MinGW 13.1 in `build-gui-main`.
   - See `gui/README.md` "Pinned Windows kit".
2. For option A, run the engine smoke check (`cmake -P scripts/smoke.cmake`).
   Also check that the `fe/cube.fe` energy after `g 10` is unchanged:
   `4.90465376266204`.
3. Run the terminal repro above with `bin/evolver.exe`. For option A it must
   print no ERROR 3017. For option B it must not use `__velocity` at all.
4. Run `evolver-gui-unit.exe`: all suites, 0 failures. On 2026-11-30 the result
   was 300 suites, 10484 passed.
5. Run the real-window route `--verify-critical-point <dir>` with the
   `build-native-270` engine. Every check must pass, including the five FAILs
   listed above. Never use the offscreen Qt platform.
6. Manual check on the AAE518 plug dump:
   1. `convert_to_quantities`, `k 0`, `g 5`.
   2. Classify point.
   3. Show mode 1: the surface moves and the facets are coloured.
   4. Restore.
   5. Perturb and relax with both sides: both relax back, so it is a minimum.
   6. Restore.
7. Run the full regression matrix
   (`planning/gui/validation/regressions.ps1 -Build build-gui-main -Engine build-native-270/bin/evolver-engine.exe`)
   and compare it with the 2026-11-30 native run. That run is in progress; its
   summary goes to
   `planning/gui/validation/tutorial-practice/regressions-native.txt`.
8. Copy every rebuilt exe to `bin/`, verify each copy with `cmp`, and list them
   in the report.

## Evidence locations

- Route output: `build-gui-main/regressions/critical-point/` (`checks.txt`,
  `mode-1.png`, `perturb.png`).
- Real-model screenshots: `C:\Users\Henry\Documents\AAE518-Project5\build\gui\b_classify.png`
  and `b_mode.png`.
- Console transcript: `C:\Users\Henry\Documents\AAE518-Project5\build\gui\b_console.txt`.
- Generator: `gui/criticalpoint.cpp` (`moveAlong`, `modeCommand`, `perturbCommand`).
- Engine flags: `src/storage.c:1068-1131`. Check: `src/yexparse.c`, `check_readonly_attr()`.

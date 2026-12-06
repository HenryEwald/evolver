# UI sweep triage table

Source: `--verify-ui-sweep` (`gui/verify_uisweep.cpp`). Baseline run
2026-12-06: 2113 PASS, 75 FAIL, 27 SKIP (`baseline-checks.txt`). Rows are
grouped by root cause, not by control. "Fix" is the commit that fixed it.

| # | Control(s) | State | Symptom | Root cause | Fix | Status |
|---|---|---|---|---|---|---|
| 1 | Analysis > Report quantities (`analysis.quantity_report`) | cube | sent bare `Q` | Registry template was the bare redefinable letter; a model that redefines `Q` with `:::=` ran its own definition | 1a37b347 | fixed |
| 2 | Section plane options X/Y/Z/Align/Flip; Edit > Design Undo/Redo; Agent Pause/Stop job/Revoke; Critical fill Stop; Results Export CSV; Editor Select in Explore | all | disabled without a reason | Enable wiring set `setEnabled` with no tooltip for the disabled condition | 4a1b9f27 | fixed |
| 3 | Help information row | all | text "Author vertex/edge tools ... under development" | Stale text from before the Editor replaced Author (D-238, D-244) | 1f0fc54a | fixed |
| 4 | `fluid.solve`, `fluid.sweep`, `fluid.report`, `fluid.virtual_work`, `fluid.stability` | cube | `fluid_solve` syntax error; others silent no-ops | Availability checked only `model_loaded`; the procedures exist only in generated fluid models | 14e87e08 | fixed |
| 5 | `display.transform_expr` | cube | ERROR 2602 No generator 'a' | Enabled with `transform_generator_count` 0 | 14e87e08 | fixed |
| 6 | `display.colormap` on, then any command | cube | engine stops at "Enter name of colormap file" after every command | graphgen prompts for a backend palette file at each redraw; the GUI redraws after each command | 14e87e08 | fixed |
| 7 | `debug.breakpoint`, `debug.exprint` | cube | ERROR on `breakpoint pp 1` / `exprint pp` | Form accepted a procedure name the model does not define | 202fbf1e | fixed |
| 8 | `mesh.pop_modes` | cube | ERROR 2804 Can pop_tri_to_edge only facets | Default mode/elements mismatch; no pairing check | 202fbf1e | fixed |
| 9 | `display.slice_view` on, `display.slice_coeff` | cube | ERROR 1900 on every later redraw | slice_view on with zero normal; slice_coeff default 0 zeroed the default normal | 202fbf1e | fixed |
| 10 | `analysis.hessian`, `hessian_seek`, `eigenprobe`, `ritz`, `saddle*`, `lanczos*`, every `hessian_menu.*` (21 rows) | cube (fresh load) | ERROR 1606 Pressures invalid. Do regular iteration before Hessian | The engine publishes no "pressures valid" fact; the GUI cannot gate without a new optional state field | D-257 | fixed: engine publishes the precondition; action disabled with a reason |
| 11 | `hessian.special_normal` on | cube | ERROR 3835 hessian_special_normal_vector not set | Vector setting is not published | D-257 | fixed: engine publishes the precondition; action disabled with a reason |
| 12 | `hessian.finite_difference` on | cube | ERROR 3902 Hessian_diff not implemented for constrained quants | Gate needs the engine's constrained-quantity condition | D-257 | fixed: engine publishes the precondition; action disabled with a reason |
| 13 | `diag.reorder_storage` | cube | ERROR 2188 vertex_order_key attribute not defined | Needs all five `*_order_key` extra attributes; attribute names are not published | D-257 | fixed: engine publishes the precondition; action disabled with a reason |
| 14 | `model.new_facet` | cube | ERROR 2013 edge loop inconsistent for default `1,2,3` | Form cannot check edge endpoints without an element query | - | open: engine message is clear; low impact |
| 15 | First-run crash at `flow.deturck` | cube | GUI access violation | Harness: form walk held a deleted top-level window | eb7a9ad2 | fixed (harness) |
| 16 | `display.open` (show) | cube | 20 s busy then Stop | Harness: a pending Graphics prompt counted as busy | eb7a9ad2 | fixed (harness, false positive) |
| 17 | display.* block after an error | cube | cascading engine errors | Harness drift: state left by a failed command | eb7a9ad2 | fixed (harness, false positive) |
| 18 | `actions` route: file form preview | - | exact path mismatch | Check compared `c:` with Qt's `C:` drive spelling | 24ccd285 | fixed (check) |

## Pre-existing route failures seen while validating (not caused by this work)

Confirmed identical on the pre-session `bin/evolver-gui.exe` or on the
tree with the fixes stashed:

- `ide-port-debugger` 3: `abort` output differs from a fresh CLI; `whereami`
  at a breakpoint terminates the engine abnormally (engine behaviour,
  `debug.whereami` is already disabled with that reason).
- `agent` 1 (verification settings path), `ide-editor` 1 (layout fits
  911x512), `critical-fill` 10, `ide-preview` 11.

## Later rows

| # | Control(s) | State | Symptom | Root cause | Fix | Status |
|---|---|---|---|---|---|---|
| 19 | Advanced Analysis Apply quantity setting / Apply method modulus | fluid | disabled without a reason | Enable wiring without tooltip | 64f4cfe6 | fixed |
| 20 | Regression routes ide-editor, navigation, qa-pairwise | - | moved the user's real cursor | `QTest::mouseMove(QWidget*)` with no button calls `QCursor::setPos` in Qt 6.8 | 43e19b93 | fixed (test input) |
| 21 | Design edits made before the Design workspace exists (action, agent, tutorial) | - | edits and Undo silently replaced by the loaded datafile | `buildDesignWorkspace` marked the Undo stack clean, so the shared-datafile sync saw no unsaved work (critical-fill: 10 failures) | 73327b9e | fixed |
| 22 | Routes ide-preview (11 checks), agent (1) | - | path mismatches | Runner started from a `c:` shell; Qt spells the drive `C:` | 5989b025 | fixed (runner) |
| 23 | critical-fill remaining 5 | - | typed value committed; Copy as JSON; probe table | The route needs the Windows foreground (a QLineEdit commits on window deactivation) and the clipboard; unchanged by any fix here | - | open: environment, needs an attended run |
| 24 | Monkey seeds 1-4 (819 steps) | - | only Hessian-before-iteration errors | Same class as row 10 | D-257 | fixed (row 10) |

## Sweep counts

| Run | PASS | FAIL | SKIP | Time |
|---|---|---|---|---|
| Baseline (before fixes) | 2113 | 75 | 27 | 792 s |
| After rows 1-18 | 2173 | 25 | 27 | 541 s |

The 25 remaining after rows 1-18 are rows 10-14 (23 rows, open) and row 19
(2 rows, fixed afterwards).

# Next session: finish the UI-sweep bug fixes

Paste this into a new Claude Code session at the repository root.

---

Continue the GUI bug hunt that the 2026-12-06 session started with the
`--verify-ui-sweep` route. Read first: `CLAUDE.md`, `gui/AGENTS.md`,
`gui/ARCHITECTURE.md`, `planning/gui/validation/ui-sweep/bugs.md` (the
triage table) and `PROGRESS.md` in the same folder, and your memory notes on
no-desktop-interference and Windows shell gotchas.

## What is already done (do not redo)

The route `gui/verify_uisweep.cpp` exercises every registry action, menu
item, viewport context entry and main-window widget in three states (no
model, `fe/cube.fe`, a fluid template in Design). It also has a seeded
monkey mode, `--monkey SEED --steps N`. The sweep went from 75 FAIL to 23
FAIL. Fixed and committed, one commit per root cause:

| Commit | Fix |
|---|---|
| 1a37b347 | Report quantities sends `'Q'`, not bare `Q` |
| 4a1b9f27, 64f4cfe6 | Disabled controls carry a reason tooltip |
| 1f0fc54a | Help row names the Evolve / Editor / Design workspaces |
| 14e87e08 | fluid.*, transform_expr and colormap gated on published state |
| 202fbf1e | Forms check procedure names, pop mode vs element, slice plane; valid defaults |
| 73327b9e | Design edits made before the workspace is built are no longer marked saved and lost |
| 43e19b93 | Routes hover through `VerifyInput::mouseMove` (no real cursor movement) |
| 5989b025, 24ccd285 | Runner and actions route handle the `c:` vs `C:` drive spelling |
| eb7a9ad2, 18c7d3ef | Harness fixes, triage aids, monkey continues past known failures |

`bin/evolver-gui.exe` and `bin/evolver-gui-unit.exe` hold this build
(verified with `cmp`). `bin/evolver-gui.exe.old` is the previous GUI,
renamed because it was open. Delete it once that window is closed.

## Tasks, in order

### 1. Engine state for the Hessian family (bugs.md rows 10-13). ASK THE USER FIRST.

21 sweep rows: `analysis.hessian`, `hessian_seek`, `eigenprobe`, `ritz`,
`saddle`, `saddle_limit`, `lanczos`, `lanczos_count` and every
`hessian_menu.*` are enabled on a freshly loaded `fe/cube.fe`. The engine
then refuses with ERROR 1606 "Pressures invalid. Do regular iteration before
Hessian". Related rows: `hessian.special_normal` on (ERROR 3835, the vector
is not set), `hessian.finite_difference` (ERROR 3902,
`!web.pressure_flag && count_fixed_vol()`, `src/evalmore.c`) and
`diag.reorder_storage` (ERROR 2188, needs all five `*_order_key` extra
attributes, `src/storage.c`).

The GUI cannot gate these from today's published state. The likely fix is
a set of optional, additive state fields from `src/bridge.c`: pressures
valid, `hessian_special_normal_expr` set, the fixed-volume or pressure
condition, and extra attribute names. `Actions::availability` would then
read them, following the existing published-state rules there (the
`fluid.*` rule from 14e87e08 is the pattern). This is a protocol addition:
the user asked to be asked before any protocol, registry-schema or physics
tolerance change. Get approval. Then follow the additive-field procedure in
`gui/AGENTS.md`: `planning/gui/protocol.md`, `protocol/schema.json`, a
decision entry, the protocol tests, and an engine rebuild in
`build-native` copied to `bin/evolver-engine.exe`.

`model.new_facet` (row 14): the default `1,2,3` is not a closed edge loop
on the cube. The engine message is clear. Fix it only if a cheap default
from the published state exists.

### 2. Pre-existing failing regression routes (not caused by this work)

The 2026-12-06 batch (139 routes; `qa-*`, bridge, shell and workflow
excluded) left 36 routes with failures. A sample of 9 (acceleration-ui,
critical-point, output-settings, selection, ide-port-strings,
ide-port-targets, ide-math, ide-port-element-ops, usability) fails
identically on the pre-session build, so they predate the sweep fixes.
Raw evidence is in `build-gui-main/batch/<route>/checks.txt` (untracked,
may be gone). Triage by root cause, not by route:

- **ide-port-\* (24 routes, 1-6 failures each).** These are catalog and
  CLI-comparison checks against `src/datafile.lex` and `src/command.yac`.
  Examples: internal variables 114 lexer rows vs 104 catalog rows;
  `double_axial_point` missing; torus display spellings;
  `MATRIX_MULTIPLY_` undeclared. They almost certainly reflect the engine
  2.70 merge (branch `engine-2.70`, see the memory note) changing the
  lexer and grammar. Decide per catalog: update the GUI catalog to 2.70,
  or record a reviewed difference. Do not weaken a check to pass it.
- **visual-styles 202/294.** 90 "(d) QToolButton gap/offset" rows for
  Step/Run/Refine in every Evolve panel, plus 2 "no baseline for this
  platform and scale" (this machine runs at DPR 1.5). Check whether D-254
  (Evolve toolbar row) is the cause; STATUS says it was never built or
  verified on Windows.
- **ide-port-chrome** layout "zero elided tabs" at scales 1, 1.5 and 2;
  **ide-editor** "fits a 911x512 window"; **usability** (4); **navigation**
  (1, passes alone: load flake).
- **acceleration-ui** (7), **critical-point** (5), **output-settings** (2),
  **selection** (1), **ide-math** (1): read the failing lines and fix
  real bugs.
- **critical-fill** (5 left after 73327b9e): the typed-value check needs
  the window to hold the Windows foreground (QLineEdit commits on
  deactivation; traced with a focus spy). Copy as JSON uses the clipboard.
  Rerun attended before treating these as bugs.
- **agent-attach and mcp-capture** hang after "real user engine ready" (in
  the Automation Preferences / consent step), also on the pre-session
  build. Add a timeout so they fail instead of hanging, then find the
  cause.
- **channel-physics** passed 3256 checks with no failure but ran over
  4.75 h, which blocks the batch. Find out why it is so slow, or split it.

### 3. Runner robustness

`regressions.ps1` has no per-route timeout. Add one (fail and kill after N
minutes, configurable), so a hung route cannot stall the batch.

## Rules that bit last time

- Never move the cursor or steal focus. Use `VerifyInput::mouseMove`
  (`gui/verify_input.h`) for moves with no button held. Do not run `qa-*`
  routes or bridge, shell or workflow without the user's approval.
- Launch the runner from an upper-case `C:` path (the runner now fixes
  this itself) and patch CRLF sources with Python scripts written by the
  Write tool, not heredocs.
- Commit after each root-cause fix. Rerun `--verify-ui-sweep` (triage
  subsets: `EVOLVER_UI_SWEEP_ONLY`, `EVOLVER_UI_SWEEP_STATES`) and the
  affected routes. Compare against `build-base/gui/bin/evolver-gui.exe`
  (the pre-session GUI) before you call a failure new.
- Copy every rebuilt executable to `bin/`, verify with `cmp`, and say
  which files changed. `evolver-mcp` also compiles `actions.cpp`; `.mcp.json`
  runs it from `build-mcp-s2b9`, which was not rebuilt.

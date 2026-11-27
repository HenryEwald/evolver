# Workspace redesign (D-244): validation evidence

Specification: [workspace-design.md](../../workspace-design.md), mockup
[workspace-design.html](../../workspace-design.html). Base revision
`a4986533f5d0933559cc2f5010fe4638a0790229` (origin/main on 2026-11-27).

## Environment and what it can and cannot show

All runs below are on a Linux container: conda-forge Qt 6.8.3, GCC, the
headless `evolver-engine` built from this checkout, and real Qt windows on an
Xvfb X server (xcb platform, 1600x960, device pixel ratio 1) with Mesa
llvmpipe software OpenGL. That exercises the production widgets, the real
engine process and the shared dispatcher, but it is **not** the pinned
Windows kit (Qt 6.8.3 + MinGW-w64 GCC 13.1.0, TDM-GCC 10.3 for the engine
and CLI) and **not** real desktop OpenGL. Pixel and drawing claims are not
made from these runs, and every Windows-native gate is reported as blocked
in the final section of this file.

## Stage 1: baseline capture

Two new real-window routes run against the base revision with only the
route sources added (`gui/verify_controlledger.cpp`,
`gui/verify_workspacenavigation.cpp`, `gui/verify_workspacecommon.h`).

### Control ledger (`--verify-control-ledger DIR`)

[checks](baseline/control-ledger-checks.txt): **38/38 PASS**. The route
starts without a model and walks the real window in seven states: empty,
loaded (`fe/cube.fe` through the Open route), selected (a facet picked under
the viewport centre and confirmed by the engine), sketch (untitled design,
XY sketch), busy (`g 1000000` through the dispatcher, then Stop), debug (a
breakpointed procedure at the engine's `Debug` prompt, then Continue) and
disconnected (engine process ended). In each state it enters every
workspace and records one row per registry action, menu item (dynamic menus
included), toolbar action, button or field, tab, dock, shortcut (with its
Qt scope) and viewport context-menu entry: workspace, container, stable ID
or object name, label, shortcut and scope, enabled state, the availability
explanation from the action registry, the click path and its click count.
A dock behind a dock tab counts the tab click plus any scroll-button presses
needed to bring a clipped tab into view. The raw `ledger.tsv` (32,538 rows)
and the paired screenshots stay outside the repository.

[Summary](baseline/ledger-summary.txt) from
`compare_ledger.py summary ledger.tsv`: 5,320 unique identities, 4,182 of
them reachable in at least one state. Measured access costs in the loaded
Evolve arrangement (default layout at 1600x960):

| Panel | Clicks | Path |
| --- | --- | --- |
| Inspector, Console, Model tree | 0 | shown |
| Evolution, Mesh, History | 1 | dock tab |
| Model | 2 | clipped dock tab, 1 scroll press |
| Advanced Analysis | 3 | clipped dock tab, 2 scroll presses |
| Display | 4 | clipped dock tab, 3 scroll presses |
| Files | 5 | clipped dock tab, 4 scroll presses |
| Checkpoints | 6 | clipped dock tab, 5 scroll presses |
| Selection | 7 | clipped dock tab, 6 scroll presses |

In Design every Evolve panel costs 2 clicks (Window menu), the six Design
task panels cost 1 (task tab) and Datafile costs 2 (STUDY > Show datafile).
Every workspace switch costs 2 clicks: the `workspaceMode` combo in the
Evolve and Editor toolbars, the ribbon's workspace menu in Design.

### Model continuity (`--verify-workspace-navigation DIR`)

[checks](baseline/workspace-navigation-checks.txt): **58 PASS, 7 FAIL**;
[boundaries](baseline/workspace-navigation-boundaries.txt) logs workspace,
live model, generation, revision, command-history length, Design document
and ID, its clean state, the current Editor document and its dirty state,
the visible viewport owner, busy state and pending prompt at every step.

Reproduced on the base revision (user gesture, then the captured state):

1. **Evolve to Editor opens a document.** The first passive switch opens
   the live `cube.fe` in the Editor (open documents `-> cube.fe`). No
   command is sent.
2. **Editor (or Evolve) to Design replaces the Design document.** A clean
   untitled design is replaced by an import of the live datafile (new
   design ID). No command is sent.
3. **Dirty Design to Evolve loads a model.** With a saved, then renamed
   (dirty) design, choosing Explore / Evolve sends
   `load "…/handoff-design.fe"`: model `cube.fe -> handoff-design.fe`,
   generation 1 -> 2, history 1 -> 2. Classified as an **incorrect model
   load**, not stale geometry: the engine publishes the new generation and
   the History gains the load.
4. **Saved design to Evolve re-applies it.** After `g 3` on the embedded
   design and a saved edit, switching to Evolve reloads it: generation
   4 -> 5, history 6 -> 7, discarding the evolved state (implicit apply).
5. **Dirty Editor buffer loses focus and the model changes.** An unsaved
   edit to `cube.fe` survives the Evolve -> Design -> Editor round trip, but
   the trip loads `handoff-design.fe` (history 8 -> 9) and the Editor comes
   back on `handoff-design.fe` instead of the dirty buffer.
6. **An external load then Design replaces the design.** After opening
   `other-model.fe` through the Open route, entering Design swaps the clean
   drop design for an import of that model (new design ID, no command).

Passing on the base revision: the idle six-switch cycle on an ordinary
`.fe` sends no command; the caret survives; Editor "select in Explore"
selects `face:1` in Evolve without a command; Design's generated file opens
in the Editor without a load.

Root cause (read from the code, matching the captures): the combo's
`activated` signal and the Design ribbon's workspace menu both call
`Shell::followWorkspaceFile`, which makes the destination follow the source
workspace's file: it loads the Design document's saved path into the engine,
imports the live datafile into Design, or opens it in the Editor.

### GUI unit suite on the base revision

`ctest -R gui-unit` (pure-logic suite): [10,057 pass, 32 fail](baseline/gui-unit-failures.txt).
The failures are platform-dependent and unrelated to the shell: exact
SHA-256 of generated templates and SI emissions (formatting differs from the
pinned MinGW build), and three hand-reference tests that look for the
repository root and Node relative to the Windows checkout. They are the
known baseline failures for comparison with the candidate.

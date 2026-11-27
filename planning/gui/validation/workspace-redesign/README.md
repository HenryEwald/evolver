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
`compare_ledger.py summary ledger.tsv`: 5,320 unique identities, 4,198 of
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

## Stage 2: shared workspace bar

### What changed

- The window header (`setMenuWidget`) holds the native menu bar and a fixed
  workspace bar (`gui/workspacebar.*`, `gui/workspaces.cpp`): Evolve, Editor
  and Design buttons in that order, then the live model's file name. The
  name elides in the middle; its tooltip and accessible description carry
  the full path, and Ctrl+C copies it. Saved dock and toolbar state cannot
  move, hide or reorder the bar.
- Keyboard: Tab reaches the bar; Left and Right (wrapping), Home and End
  move between the buttons; Enter, Return or Space chooses, and focus stays
  on the bar. Returning to a workspace by mouse restores the keyboard focus
  it had when it was left.
- `Shell::selectWorkspace(Workspace, WorkspaceReason)` is the one entry
  point for a workspace change. It only changes which tools and documents
  are shown. `Shell::followWorkspaceFile` is removed, so a switch no longer
  loads the Design file into the engine, imports the live datafile into
  Design or opens it in the Editor. Documents move between workspaces only
  through explicit actions (Open source, Show datafile, Apply).
- The `workspaceMode` combo is gone from the Evolve and Editor toolbars.
  Design's unsaved marker moves from the combo item ("Design *") to the
  bar's Design button. The Design ribbon's workspace menu stays until
  Stage 4 and now calls `selectWorkspace`.
- The Editor hides the session toolbar under the header, as Design already
  did. With the header row added, the Editor's minimum-size check (911x512
  window) needed 528 px of height where 497 px were available. The
  toolbar's five actions stay in the Window menu with their shortcuts
  (Search actions Ctrl+Shift+A, Refresh state Ctrl+Shift+R, Restart engine
  Ctrl+Shift+N, Startup options Ctrl+Shift+O, Focus console Ctrl+L), and the
  Editor ribbon keeps its Search actions button.

### Model continuity

[checks](stage2/workspace-navigation-checks.txt): **91/91 PASS**
([boundaries](stage2/workspace-navigation-boundaries.txt)). The route now
also drives the bar by keyboard and measures it.

- All six directed switches pass by mouse (one click each) and by keyboard
  (arrows and Enter). Each sends no command (history unchanged), keeps the
  live model, generation and revision, the Design document and the Editor's
  open documents.
- The three buttons have identical window coordinates in Evolve, Editor and
  Design: `8,30 107x25 | 119,30 107x25 | 230,30 107x25`.
- The bar names `cube.fe`, with its full path in the tooltip.

The six base-revision defects above are fixed:

1. Evolve to Editor leaves the Editor's open documents unchanged.
2. Editor or Evolve to Design keeps the Design document (same ID).
3. Dirty Design to Evolve keeps `cube.fe` loaded (history 1 -> 1).
4. Saved design to Evolve keeps the evolved model (generation 2 -> 2,
   history 3 -> 3).
5. The dirty Editor buffer keeps its text, caret (4:1) and current
   document across Evolve -> Design -> Editor, and the trip sends no
   command.
6. After an external load, entering Design keeps its document
   (`e4f4004b -> e4f4004b`).

### Control ledger

[checks](stage2/control-ledger-checks.txt): **38/38 PASS**;
[summary](stage2/ledger-summary.txt). `compare_ledger.py compare` over the
4,198 baseline-reachable identities ([totals](stage2/ledger-compare-totals.txt),
[changed rows](stage2/ledger-changes.tsv)): 4,185 same, 11 cheaper,
2 replaced, 0 costlier, 0 missing.

- Every workspace switch costs 1 click from every workspace (2 before).
- The `workspaceMode` combo in the Evolve and Editor toolbars is replaced
  by the bar.
- In the Editor, the five session toolbar actions are reached by their
  shortcuts (0 clicks) or the Window menu instead of the hidden toolbar.

The comparison script now matches a control that moved within the same
workspace by its label (marked `moved:`), and counts a pre-redesign
selector as replaced only once the candidate no longer has it.

### Existing routes, base and candidate

Every real-window route that touches the shell, Design, the Editor or the
fluid workflow ran on both builds in the same container
([comparison](stage2/route-comparison.tsv)): 66 routes, 4,665 candidate
passes. Of the 64 routes that also exist on the base revision, 21 pass on
both and 43 fail the same checks on both (89 failing checks each side, none
new). The shared failures are environmental: pixel and font measurements
under Xvfb and llvmpipe, Windows paths, the MinGW-built CLI's formatting,
and three routes (fluid-templates, fluid-vanes, regime-map) that reach the
900 s timeout on both builds. The `ide-port-references` messages differ
only in the hash order of one alias pair.

Routes changed for D-244 (the test expectations, not the product):

- Twenty-eight route sources chose a workspace with the removed `workspaceMode`
  combo. They now use `WorkspaceEvidence::selector`, which drives the bar's
  buttons and still accepts the old "Explore / Evolve" label in route data.
- `design-save-follow` asserted the removed follow behaviour. It now checks
  that a switch after Save sends no command and that an explicit Open loads
  the saved file with exactly one load.
- `sketch` clicked canvas points that the 31 px shorter Design viewport put
  under the grid HUD (a crash on null dimensions, then lost focus). The
  points moved, the click helper now checks that the click reaches the
  viewport, and a missing dimension is a failed check instead of a crash.
- `channel-authoring` grows the window by the added chrome
  (`WorkspaceEvidence::addedDesignChrome`) so its calibrated blob pick lands
  on the same Design-viewport pixel.

Found and not fixed: with the Design viewport 31 px shorter, that blob pick
lands one pixel lower, and the clip mesher refuses the radius-0.4 blob at
(0.6278, 0.8585, 0.9886) on the AR 2 tube ("minimum facet angle 4.674
degrees is below 5"). The base revision refuses the same blob when its
window is 31 px shorter (1600x929), so this is an existing mesher
limitation, not a D-244 regression.

### GUI unit suite

`QT_QPA_PLATFORM=offscreen ctest -R gui-unit` on the candidate: 279 suites,
10,057 pass, 32 fail. The 32 failing checks are exactly the baseline's
(compared line by line); the suite has no shell or workspace tests, so it
guards only against collateral breakage.

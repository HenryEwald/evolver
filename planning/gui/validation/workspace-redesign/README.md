# Workspace redesign (D-244): validation evidence

Specification: [workspace-design.md](../../archive/workspace-design.md), mockup
[workspace-design.html](../../archive/workspace-design.html). Base revision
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


## Stage 3: Evolve panel rail and drawer

### What changed

- Evolve's right-hand docks are chosen from a fixed panel rail
  (`gui/workspacechrome.*`) at the right edge of the central area:
  Inspector, Evolution, Mesh and Selection first, then Model, Display,
  Advanced Analysis, Files and Checkpoints in a list that scrolls on its own.
  Each row is labelled, has the panel's icon and keeps its window position
  while panels change. Up and Down move between rows; Enter opens the
  focused one.
- A strip on the window's bottom edge (`evolveDrawer` toolbar) holds the
  Console and History selectors and the two collapse controls (Collapse
  panel / Show panel, Collapse drawer / Show drawer).
- The rail and the strip drive the existing `QDockWidget`s and their
  actions. One docked panel and one docked drawer pane are open at a time;
  the others are parked (hidden by the rail, not closed by the user), so
  Qt's dock tab bars and their scroll arrows no longer appear in Evolve.
  `raise()` on a parked dock opens it, as `raise()` on a background tab did,
  so every existing caller (Checkpoints, Files, analysis results) keeps
  working.
- Floating panels stay floating. A rail click on a floating panel shows it
  where it floats and leaves the docked panel open. After a layout restore,
  a floating panel that lies off every screen is moved back onto the
  nearest one.
- Layouts: `restoreState` is followed by `WorkspaceChrome::restored`. A
  layout saved before the rail (every panel open in one tab group) restores
  its current tab as the open panel. Workspace documents now also store
  `evolve_panels` (the remembered panel and drawer choices); older readers
  ignore the key. Reset layout opens Inspector and Console and keeps the
  command history.
- Ctrl+L (Focus console) opens the Console from a collapsed drawer, replaces
  History and focuses the input.
- The strip's four controls are actions, also listed under
  Window > Drawer. Checking a panel or pane under Window > Panels (its
  toggle view action) opens it through the rail or the strip, so it
  replaces the open one instead of being parked behind it.
- The rail and the strip are shown in Evolve only; the Editor and Design
  are unchanged.
- Dock icons: History uses `history`, Mesh `ev-mesh`, Selection `target`,
  Evolution `step-forward` (seven lucide icons added).

### Model continuity and the rail

[checks](stage3/workspace-navigation-checks.txt): **120/120 PASS**
([boundaries](stage3/workspace-navigation-boundaries.txt)).

- From the default, collapsed-panel, collapsed-drawer and restored-old
  layouts, one click opens each of Inspector, Evolution, Mesh, Selection,
  Console and History.
- Collapsing the panel area widens the viewport from 851 to 1,187 px at
  1600x960.
- An old all-tabs layout with Checkpoints floating restores with Evolution
  docked open and Checkpoints still floating; one rail click shows the
  floating Checkpoints panel where it is.
- Double-clicking `g 3` in History sends that one command (history 5 -> 6).
- Opening, collapsing and closing panels sends no command.

### Control ledger

[checks](stage3/control-ledger-checks.txt): **38/38 PASS**;
[summary](stage3/ledger-summary.txt). Over the 4,198 baseline-reachable
identities ([totals](stage3/ledger-compare-totals.txt),
[changed rows](stage3/ledger-changes.tsv)): 3,892 same, 302 cheaper,
2 replaced, 2 other workspace, 0 costlier, 0 missing.

- Every Evolve panel is 1 click from the default arrangement (`Panels > X`),
  and History is 1 click (`Drawer > History`). Before, panels behind the
  tab bar's scroll arrows took up to 7 clicks (Selection; Checkpoints 6,
  Files 5).
- The two "other workspace" rows are Qt's dock tab-bar scroll arrows
  (`ScrollLeftButton`, `ScrollRightButton`). Evolve no longer has a dock tab
  bar, so they exist only on the Design ribbon's tab bar.

### Existing routes, base and candidate

Each route ran once on the base build (`a4986533`) and once on this stage,
under Xvfb with llvmpipe at 1600x960
([per-route table](stage3/route-comparison.tsv)). Routes touched by the
fixes made during this stage were rerun on the final build.

- 83 routes: 24 pass on both builds and 52 fail the same checks on both.
  `fluid-templates`, `fluid-vanes` and `regime-map` time out on both builds
  with the same failures.
- `control-ledger` (38/0) and `workspace-navigation` (120/0) are new here.
- `ide-port-references` fails the same five checks on both builds; one
  check's text differs only in the order of an alias pair, which comes from
  a hash.
- `usability` reads 67/1 here and 66/2 on base. The extra pass is the
  "orbit at 30 frames/s" timing check, which depends on llvmpipe speed;
  it is not counted as a fix.
- Two routes needed migrating, not product fixes. VF-23 in `visual-fixes`
  expected Selection tabbed with Inspector; it now clicks the Selection row
  and checks that Selection opens in the Inspector's place. `selection`
  opened its dock by assuming it was a visible tab; it now opens it from
  the rail first.
- `qa-pairwise` fails the same six cases on both builds.
- Pass counts differ where a route checks every icon or dock it finds:
  `presentation` renders the seven new icons, `ide-port-chrome` no longer
  meets dock tab bars in Evolve, and `design-save-follow` leaves Design
  through the Stage 2 workspace bar.

## Stage 4: Design document strip, task row and the Editor under the header

### What changed

- The Design ribbon's workspace menu (`ribbonWorkspace`) is removed; the
  header's workspace bar is the only workspace selector in every workspace.
- The Design ribbon's first row is now a document strip
  (`designDocumentStrip`, 30 px): the document's file name (or its design
  name, or Untitled), elided in the middle with the full path in its tooltip,
  keyboard focus and Ctrl+C; its disk state, Saved or Unsaved (warning tone);
  and Save, Undo and Redo.
- The second row is the task row (`designTaskRow`, 28 px): the task tabs
  still come from `Ribbon::build` (DESIGN, FLUID, MESH, STUDY, RESULTS,
  RESEARCH and the contextual SKETCH), and task/dock synchronization is
  unchanged. While a sketch is open, Finish sketch stands at the row's right
  on every task, not only on the SKETCH task's FINISH group.
- The ribbon is 124 px tall (96 before); the Design viewport is 28 px
  shorter at the same window size.
- On a window under 650 px tall the command row is compact: group captions
  are hidden (each group's buttons and its folded menu stay), the
  two-row SKETCH > CONSTRAINTS grid folds into its menu, and the strip loses
  2 px, so the ribbon is 96 px again. Without this the Stage 4 ribbon
  raised Design's minimum height with the Console to 538 px, and a
  1366x768 screen at 150% (911x512) no longer fit it (QA-023,
  `design-layout`). With it the minimum is 510 px, as in Stage 3.
- The Editor needed no product change: since Stage 2 its ribbon sits
  directly under the header, and its groups, shortcuts and Console routing
  are as before.
- Fixed, reproduced on the base revision too: visit FLUID, return to
  DESIGN, then press Float panel on Properties twice. Properties docked back
  behind its tab group (no visible region; Qt parks the hidden tab at
  -830,-1276), so the DESIGN task showed another panel. A panel that Float
  panel docks back is now raised as the current tab (1270,190 here).

### Navigation route (Stage 4 section)

[checks](stage4/workspace-navigation-checks.txt): **141/141 PASS**
([boundaries](stage4/workspace-navigation-boundaries.txt)). The Stage 2 and
3 checks still pass; the 21 added here cover the Stage 4 gate.

- The Design ribbon has no workspace selector. The workspace bar
  (y 27, 31 px), the document strip (y 62, 30 px) and the task row (y 92,
  28 px) stack in that order at 1600x960.
- The strip shows Handoff drop, Unsaved, and Save, Undo and Redo. Its name
  keeps the full path in its tooltip and takes keyboard focus. An edit
  shows Unsaved, and one click on the strip's Undo restores it.
- The task row is `Ribbon::build`'s six tasks. One click on each opens it
  and raises its panel, and raising each task's panel selects that task.
  Research shows its panel and 9 enabled commands.
- Sketch: Finish sketch is hidden with no sketch open. Create sketch on XY
  opens the SKETCH task and shows Finish sketch; it stays one click away on
  every task, and one click closes the sketch and the SKETCH task.
- The feature history sits under the Design viewport, and Evolve's command
  History does not. One click on a feature opens its edit dialog; Cancel
  leaves the document unchanged.
- Properties detaches with Float panel, its task shows it while floating,
  and Float panel docks it again as the raised tab.
- The strip, the tasks, the sketch and the feature history send no engine
  command.
- The Editor's ribbon sits directly under the header (y 58), and all six
  groups are reachable at 1280x800, whole or folded into their menu (Run
  folds). At the Debug prompt the Editor's Console tab shows the debug
  replies and the command input, and one click on Continue (q) returns the
  engine to its main prompt.

### Control ledger

[checks](stage4/control-ledger-checks.txt): **38/38 PASS**;
[summary](stage4/ledger-summary.txt). Over the 4,198 baseline-reachable
identities ([totals](stage4/ledger-compare-totals.txt),
[changed rows](stage4/ledger-changes.tsv)): 3,891 same, 302 cheaper,
3 replaced, 2 other workspace, 0 costlier, 0 missing.

- The third replaced row is new here: the Design ribbon's `ribbonWorkspace`
  menu, now the header's workspace bar, like the two Evolve and Editor
  `workspaceMode` combos replaced in Stage 2.
- The 302 cheaper rows and the two "other workspace" rows (the Design tab
  bar's scroll arrows) are the Stage 3 ones; no Design control got further
  away.

### Existing routes, base and candidate

Each route ran on the base build (`a4986533`) and on this stage under
Xvfb with llvmpipe at 1600x960 ([per-route table](stage4/route-comparison.tsv)).
Routes touched by fixes made during this stage were rerun on the final build.

- 83 routes: 24 pass on both builds and 52 fail the same checks on both.
  `fluid-templates`, `fluid-vanes` and `regime-map` time out on both builds
  with the same failures.
- `control-ledger` (38/0) and `workspace-navigation` (141/0) are new.
- `ide-port-references` and `usability` read as in Stage 3: hash order in
  one message, and the llvmpipe frame-rate check.
- `design-layout` fails the same five checks as base; its 911x512 Console
  case fits again with the compact command row.
- `qa-pairwise` fails the same six cases on both builds.
- One route helper was migrated for robustness, not a product fix:
  `channel-authoring`'s type helper waited 200 ms for a Properties field to
  show, and under load the Stage 3 build failed it too (124/6). It now
  waits up to 3 s for the rebuilt row.

## Stage 5: Apply and open Evolve

### What changed

- Design's document strip and the Editor's tab row offer **Apply and open
  Evolve**. It runs the existing Apply route unchanged: Design validates the
  saved design in the disposable engine (`previewDesignStudy`), writes the
  datafile and loads it through the shared dispatcher; the Editor uses its
  own Apply (save prompt, availability rules, `applyEditorFile`). Evolve is
  shown only once that load has produced a new engine generation.
- `gui/handoff.*` holds the request logic, with its own unit test
  (`gui/tests/test_handoff.cpp`, 25 checks). A request carries its id, the
  engine instance, the generation and live load at the click, the user's
  workspace choices at the click, the bytes it validated and the History
  record of its load. Every asynchronous completion (validation, the load's
  History record, a published state) is resolved against that identity, at
  most once:
  - **Applied:** the load's record finished ok, the engine published a new
    generation and holds the applied bytes: Evolve is shown.
  - **Applied, stay:** the same, but the user chose a workspace while it
    ran; the user's choice is kept and the message says Evolve was not
    opened.
  - **Failed:** validation refused, the write failed, or the load failed;
    nothing else changes and the draft stays open.
  - **Cancelled:** Cancel, Stop, an engine restart or exit. During
    validation the disposable engine is dropped and nothing is loaded.
  - **Superseded:** another model was loaded while the request ran. A late
    validation then loads nothing.
- While a request runs, Apply is disabled and Cancel is shown; a second click
  submits nothing ("an Apply is already running"). The outcome goes to the
  status bar and the transcript.
- The strip separates the disk state (**Saved** / **Unsaved**) from the
  source binding: **Not applied**, **Applied**, or **Changed since apply**,
  read from the design id and hash carried by the live datafile. Evolving
  the applied model keeps it Applied. Beside it the strip names the live
  model's relation: this design, an earlier version of it, another file, an
  evolved surface, or no live model.
- When the live model is another file, the strip offers **Open design...**
  and **New design**, and **Open its design** when that datafile carries a
  design of its own (the ordinary `openDesign` path, dirty check included).
  New design leaves Apply disabled until the design is saved. While a sketch
  is open, Finish sketch stands in Apply's place.
- The Editor's row names a different live model and offers **Open live
  source**, which opens the live datafile, or shows its buffer if it is
  already open. It reads **Applied source**, **Unsaved, changed since
  apply** or **Changed since apply** for the current buffer.

### Navigation route (Stage 5 section)

`--verify-workspace-navigation` keeps its Stage 2 to 4 sections and adds
Stage 5's ([checks](stage5/workspace-navigation-checks.txt)); 177 of 177
pass on the final Stage 5 build, 36 of them in the new section. It drives
the real engine through each outcome with real clicks:

- **Applied:** from Saved / Not applied with `cube.fe` live, a double click
  on Apply and open Evolve starts one request (Apply disabled, Cancel shown,
  the second request refused), loads `apply-drop.fe` once and shows Evolve
  with it live. Back in Design the strip reads Saved / Applied and names the
  live model as this design; evolving keeps it Applied; an edit reads
  Unsaved / Changed since apply, and after Save, Saved / Changed since apply.
- **Failed:** a design whose datafile the disposable engine rejects loads
  nothing; Design keeps its document, `apply-drop.fe` stays live and the
  strip offers Open its design and Apply again.
- **Cancelled:** Cancel and Stop during validation end the request at once,
  send nothing and leave Design shown.
- **Superseded:** opening `cube.fe` while the design validates leaves
  Design shown and `cube.fe` live; the late validation loads nothing.
- **Applied, stay:** choosing the Editor while it validates keeps the
  Editor; the design is applied once and the message says Evolve was not
  opened.
- **Editor:** the row names the different live model; Open live source
  opens it, or shows it if it is already open; one double click on the
  Editor's Apply and open Evolve loads the file once and shows Evolve; the
  row reads Applied source, Unsaved, changed since apply, then Changed since
  apply after Save.
- New design starts Untitled with Apply waiting for Save, and Finish sketch
  stands in Apply's place while a sketch is open.

The stale-callback cases the route cannot time by hand are in
`gui/tests/test_handoff.cpp` (25 checks): a failure for another request id
is ignored; the load is sent once; a state published after the request has
resolved does nothing, and a late load notice for it is refused; a load that
has not produced a new generation resolves nothing; other bytes in the
engine than the applied document fail the request; a restarted or ended
engine cancels it; a later model load supersedes it, during validation or
during its load.
Captures: `apply-open-evolve-applied.png`, `design-applied.png` and
`design-changed-since-apply.png` (raw run directory, copied to the project
files).

None of these scenarios exists on base: base has no Apply and open Evolve,
so this section is new behaviour, not a base defect fixed.

### Control ledger

Over the 4,198 baseline-reachable identities
([totals](stage5/ledger-compare-totals.txt),
[changed rows](stage5/ledger-changes.tsv),
[summary](stage5/ledger-summary.txt)): 3,891 same, 302 cheaper, 3 replaced,
2 other workspace, 0 costlier, 0 missing; the route itself passes 38 of 38
([checks](stage5/control-ledger-checks.txt)). The counts are Stage 4's. The
two "other workspace" rows are base Evolve's dock-tab scroll arrows: Stage 3
replaced that tab bar with the rail, and on this build Design's own dock
tabs fit, so no copy of the arrows is shown anywhere. Apply and open Evolve,
Open live source, Open its design and the strip's Cancel are new controls,
so they have no baseline row.

### Existing routes, base and candidate

Each route ran on the base build (`a4986533`) and on this stage under Xvfb
with llvmpipe at 1600x960 ([per-route table](stage5/route-comparison.tsv)).

- 83 routes: 24 pass on both builds and 55 fail the same checks on both
  (`fluid-templates`, `fluid-vanes` and `regime-map` time out on both with
  the same failures).
- `control-ledger` (38/0) and `workspace-navigation` (177/0) are new.
- `ide-port-references` differs only by hash order in one message, as in
  Stages 3 and 4; `usability` passes its frame-rate check here and fails
  only `large_long_solve` (base fails both on llvmpipe).
- `qa-pairwise` fails the same 6 of 262 cases as base (PW-evolve-005,
  PW-file-005, -008, -038, -041, -046).

### Found and not fixed

- **The engine crashes loading a datafile while a breakpoint is listed.**
  After the Stage 4 debug check (`break` at a procedure, then `q`), a
  `load` ends the bridge engine with signal 11. The plain CLI is not
  affected. `src/` is unchanged on this branch, so main's engine does the
  same; the state the engine publishes after the load most likely still
  reads the replaced procedure's breakpoint (`src/bridge.c`,
  `add_breakpoints`). The route clears breakpoints (`unset breakpoints`)
  before its Stage 5 section.
- The Study panel's own Apply button keeps its base behaviour: if another
  model is opened while it validates, the design still loads afterwards.
  Only the combined action is superseded in that case.


## Stage 6: visual pass, keyboard, scaling and documentation

### What changed

- **Icons:** 16 px on selectors (rail rows, drawer selectors, Browser rows,
  the Editor's activity bar), 20 px on the viewport HUD, 22 px on ribbon
  actions in Design and the Editor. Inspector, Evolution, Mesh, Selection and
  History have distinct icons.
- **Names:** every icon-only control has a tooltip and an accessible name.
  Two had a tooltip but no accessible name: the Properties and Browser
  collapse buttons in Design (now `Collapse Properties` and `Collapse
  Browser`; the Browser's name follows its tooltip when it expands again). The Editor's activity bar buttons are
  named after their views.
- **Focus:** a tool button that has keyboard focus draws a 1.5 px accent
  border (`FocusRing` in `gui/theme.cpp`); before, nothing showed focus on
  the flat tool buttons of the header, the strip and the HUD. Rail rows and drawer
  selectors keep the style sheet's focus border. Controls with their own
  focus style (the workspace bar, primary actions, the Evolve drawer) are
  left alone.
- **Task row and strip:** the task row (`TaskTabBar`) wraps onto further
  lines at the tabs' measured widths and never shows scroll arrows; the
  document strip moves its buttons onto a second line before Apply would be
  clipped. Row heights are measured from what they show, so larger text makes
  the lines taller instead of clipping them; at the usual text size the
  ribbon stays 124 px, or 96 px compact.
- **Short windows:** on a window or screen under 650 px tall
  (`Responsive::shortWindow`) Design's command row is compact as before, and
  now Evolve's rail rows tighten (24 px rows, 4 px margins) and its secondary
  list may shrink to one whole row. See the first fixed defect below.
- **Announcements:** `gui/announce.*` sends Qt's accessibility announcement
  for the selected task, the active document (Save as, Open design) and the
  outcome of Apply and open Evolve. A refusal is assertive, the rest polite.
- **Documentation:** D-244 in `planning/gui/DECISIONS.md`; the chrome
  specification (rows, states, icon sizes, focus, form widths, announcements);
  the user guide (a Workspaces and keyboard section, the rail, the strip, the
  task row and Apply and open Evolve); `gui/README.md`; `STATUS.md`; six
  `gui/shell-coverage.csv` rows with their evidence. The new route is in
  `regression-routes.txt` and in the serial lists of `regressions.ps1`.

### Visual, keyboard and scaling route

`--verify-workspace-visual` ([checks](stage6/workspace-visual-checks.txt))
passes 231 of 231 on the final build. The parent run is at 100% (device
pixel ratio 1, 63 checks); it starts three child runs of the same build with
`QT_SCALE_FACTOR` 1.25, 1.5 and 2 (56 checks each). Each run, in dark and
light:

- At a desktop size (1600x960, or the screen bounded: 1536x960, 1280x800,
  960x600) and at a laptop size (1280x720 at 100%, 1024x576 = 1280x720 at
  125%, 911x512 = 1366x768 at 150%, 960x540 = 1920x1080 at 200%), each
  workspace keeps the window's size, is shown by one click, and every
  permanent target is whole: the bar's three buttons, the four rail rows and
  the Console and History selectors in Evolve, the six Editor ribbon groups
  (whole or folded), the six Design tasks and Apply and open Evolve. Ctrl+L
  focuses the visible command input in all three workspaces. In Evolve one
  click opens each primary panel, and History after the drawer is collapsed,
  and the window keeps its size; then no dock tab bar shows.
- Icon sizes (16/20/22 px), every visible icon-only control with a tooltip
  and an accessible name (84 at 100%, fewer where less fits), keyboard focus drawn on 20 chrome controls and on Apply
  once it is enabled, and the four primary panels with no form-level
  horizontal scroll at 300 px, labels stacked below 360 px.
- With 15.75 pt text (1.75 times the usual), every Design task stays whole
  and one click selects it, and Apply stays whole, at the laptop size and at
  the narrowest window. There the strip takes two lines and the task row
  one, with no scroll arrows; at the task row's own minimum width it wraps
  onto 6 lines. With the usual text at the desktop size the strip and the
  task row take one line each and the ribbon is 124 px (96 px compact at
  200%, whose 600 px screen is short).
- A saved layout whose detached Checkpoints panel lies off every screen
  restores with the panel moved onto the window's screen, still floating;
  Reset layout and the workspace bar stay reachable.

The parent run also drives the keyboard: Tab reaches the workspace bar, the
panel rail and the Console/History selectors in Evolve; Right moves from
Console to History and Enter opens it; in Design, Tab reaches the task row
and Right selects FLUID, which is announced; Space opens a viewport menu,
Escape closes it and focus returns to its button; letters typed in the
command input stay there and send nothing; F10 (Step), F5 (Run), Shift+F5
(Stop) and Ctrl+R (Refine) are still bound. Saving the design under a new
name announces the active document, and Apply and open Evolve announces
"Applied visual-drop.fe." and shows it live.

Captures: `evolve-*` and `design-*` at each size and scheme, and
`design-large-text-*`, in the run directory and in each `scale-*` child
directory (copied to the project files).

This route needs the D-244 chrome, so it cannot run on the base build. Its
findings below are therefore candidate defects found and fixed during this
stage, or base defects identified by reading the base code; none is paired
with a base run.

### Found and fixed in this stage

- **Evolve did not fit 1366x768 at 150%.** Since Stage 3 Evolve with the
  Console needed 558 px of window height where the base build fits 512: the
  rail's minimum (215 px: four 28 px rows, the divider and the scroll area's
  own 68 px minimum) set the height of the dock row, 58 px more than the
  Inspector beside it. The route's 911x512 cases found it once they checked
  that the window keeps its size; a probe at 911x512 on a 150% screen
  measured base 512 px and Stage 5 558 px. Now the secondary list may shrink
  to one row and the rows tighten on short windows, so Evolve's minimum is
  500 px and every workspace keeps 911x512 and 960x540.
- **Opening a panel grew a short window.** The rail showed the new panel
  and then closed the old one. Showing a dock lays the window out at once,
  and for that moment both panels shared the dock area, so at 911x512
  (150%) opening Evolution grew the window to 526 px and it stayed that
  tall (measured with a probe build of the route). The rail now closes the
  panel or drawer pane it replaces first, and the route checks the window's
  size after every click. Base has no rail (its panels are dock tabs), so
  this was introduced in Stage 3; base was not measured for it.
- **The strip was 1 px too tall at 200%.** With measured heights the strip
  took its tallest control plus 2 px, 29 px where the compact line is 28, so
  the ribbon was 97 px. It now takes the tallest control.
- **Larger text clipped the Design tasks.** With 15.75 pt text the task row
  kept its fixed 28 px lines and the bottom of every task was cut off at the
  narrowest window. The strip and task lines now grow to what they show.
- **No visible keyboard focus on flat tool buttons** (header, strip, HUD,
  Browser), found by the route's focus check. Base's style sheet has no
  focus rule for tool buttons either, so base has the same gap (read from
  the base code, not run). `FocusRing` draws one.
- **Two icon-only controls without an accessible name** (the Design
  Properties and Browser collapse buttons); base has only their tooltips.

### Found and not fixed

- The command row's buttons are 36 px tall, so with very large text a
  caption can be cut at its bottom edge; the route checks the tasks and
  Apply, not every command caption.
- In wrapped mode assistive technology still receives `QTabBar`'s own
  single-line tab rectangles for the task row; clicks and the keyboard use
  the wrapped ones.
- A window first shown at 911x512 on a screen taller than 650 px opens at
  518 px (the non-compact minimum) and then accepts 512 px once resized. On
  a real 1366x768 screen at 150% the screen itself is short, so the rows are
  compact before the window is shown.

### Unit suite, CLI smoke and whitespace

`QT_QPA_PLATFORM=offscreen ctest -R gui-unit` on the final build: 280
suites, 10,082 pass, 32 fail; the 32 failing checks are exactly the
baseline's, compared line by line ([list](stage6/gui-unit-failures.txt)).
The CLI smoke test (`cmake -DEVOLVER_EXECUTABLE=<engine build>/bin/evolver -P
scripts/smoke.cmake`) passes, and `git diff --check` is clean. `src/` is
unchanged on this branch.

### Control ledger

Over the 4,198 baseline-reachable identities
([totals](stage6/ledger-compare-totals.txt),
[changed rows](stage6/ledger-changes.tsv),
[summary](stage6/ledger-summary.txt)): 3,891 same, 302 cheaper, 3 replaced,
2 other workspace, 0 costlier, 0 missing, as in Stages 4 and 5; the route
passes 38 of 38 ([checks](stage6/control-ledger-checks.txt)). One row
changed its reading: base Evolve's two dock-tab scroll arrows, which the
rail replaced in Stage 3, are now matched to a Design control instead of
nothing. A probe build of the route showed where: Qt parks an unused
one-tab dock bar at -600,-530 (100x30), outside the 1600x960 window, and
the Properties tab on it is now 105 px wide, so Qt enables that hidden
bar's scroll buttons. The route counts a widget as shown when it and its
window are visible and does not test whether it lies inside the window, so
it counts them. Nothing is on screen (`sketch-design.png` in the run).

### Production verification matrix

All 135 routes in `regression-routes.txt` ran on the final build under
Xvfb with llvmpipe at 1600x960, one route per process with the serial routes
alone, and on the base build (`a4986533`) where the route exists there
([per-route table](stage6/route-comparison.tsv)):

- 54 pass on both builds.
- 76 fail the same checks on both. `agent-attach`, `fluid-templates`,
  `fluid-vanes`, `mcp-capture` and `regime-map` reach the 15-minute timeout
  on both with the same failures; `qa-pairwise` fails the same 6 of 262
  cases.
- `usability`: the candidate passes the orbit frame-rate check that base
  fails on llvmpipe; both fail `large_long_solve`. This is timing on a
  software renderer, not a fix.
- `ide-port-references` differs only by hash order in one message, as in
  Stages 3 to 5.
- `control-ledger` (38/0), `workspace-navigation` (177/0) and
  `workspace-visual` (231/0) are this branch's routes. The control ledger
  also passes 38 of 38 on base with only its source added (Stage 1).

No route fails a check on this build that passes on base.

## Blocked: Windows-native gates

None of these can run in this container (Linux, no Windows kits, no desktop
OpenGL, no installer tooling). Each needs a Windows 11 machine with the
pinned kits (D-139) and is reported as blocked, not passed:

- **Native builds with the pinned kits.** Diagnostic: no MinGW-w64 GCC 13.1.0
  or TDM-GCC 10.3.0 here; the GUI and engine were built with GCC on Linux
  against conda-forge Qt 6.8.3. Rerun (PowerShell, repository root): the
  `build-native-270` and `build-gui` commands in `gui/README.md` (engine and
  CLI with TDM-GCC 10.3, `-G 'MinGW Makefiles'`; GUI with
  `C:/Qt/Tools/mingw1310_64` and `C:/Qt/6.8.3/mingw_64`).
- **Real desktop OpenGL.** Diagnostic: Mesa llvmpipe on Xvfb only, so the
  `real hardware OpenGL` and `real window exposed off desktop` checks fail on
  both builds (`design-layout` and others). Rerun: the regression runner
  below on a desktop with a hardware GL driver.
- **Native regression runner.** Diagnostic: `regressions.ps1` needs Windows
  PowerShell and `evolver-gui.exe`; the matrix above ran the same route list
  through an equivalent Linux script (one route per process, serial routes
  alone). Rerun: `planning/gui/validation/regressions.ps1 -Build build-gui
  -Engine build-native-270/bin/evolver-engine.exe -Parallel 4 -Summary
  planning/gui/validation/workspace-redesign/stage6/regressions-native.txt`.
- **Native DPI and multi-monitor.** Diagnostic: scaling was emulated with
  `QT_SCALE_FACTOR` on one X screen; Windows per-monitor DPI and moves
  between screens were not exercised. Rerun: the route above at desktop
  scale 100, 125, 150 and 200% (`-Routes workspace-visual,design-layout`).
- **Package and installed self-test.** Diagnostic: no Inno Setup or
  windeployqt here. Rerun: `cmake --build build-native --parallel 8`,
  `cmake --build build-gui --parallel 8`, `packaging\windows\stage.ps1`, then
  `powershell -ExecutionPolicy Bypass -File packaging\windows\selftest.ps1
  -Installer <out>\SurfaceEvolver-<version>-win64-setup.exe`.

# Fix ledger

Tools, controls and features found non-functional or unusable, recorded for
a later session (D-258). Agents add entries with the MCP tool
`issue_record` or, while working in the repository, by editing this file.
Users add entries with Report broken on a control's help card. Recording
does not mean fixing in the same session. Each agent session lists the
entries it added under "Recorded for fixing" in its session summary.

The next session reads the open entries first. A fix sets `Status` to
`fixed` and adds the commit and the validation link.

The [desktop architecture review](2026-12-11-architecture-review.md) groups
the production risks into implementation cards with validation steps.

Open rows of the UI sweep stay in
[validation/ui-sweep/bugs.md](validation/ui-sweep/bugs.md) and are not
copied here.

## Entry format

```
### FIX-nnn: <control or tool id>: <one-line symptom>

- Date: YYYY-MM-DD
- Build: <executable and build date or commit>
- Kind: broken | unusable | wrong-doc
- Tried: <what was done, exact command or clicks>
- Observed: <what happened, with exact error text>
- Expected: <what should happen, and the source that says so>
- Error text: <exact error message, when there is one; optional>
- Workaround: <what was used instead, or none>
- Session: <agent session or "user">
- Build hash: <SHA-256 of GUI executable; optional>
- Capture: <test capture path; optional>
- Card: <workflow card ID; optional>
- Repro steps: <JSON array of step strings; required for test MCP reports>
- Triage: unconfirmed | open | reproduced
- Seen again: <date>, <build>, <session> (one line per later report of the same target and symptom)
- Status: open | fixed (<commit>, <validation link>)
```

## Entries

### FIX-001: tutorial tour stop `editor.projectTree`: lesson stalls when the Project pane is hidden

- Date: 2026-12-07
- Build: bin/evolver-gui.exe built 2026-12-07 from build-gui-main
- Kind: broken
- Tried: Help > Tutorials > Project 5 course, step 13 (Editor tour), stop 2 targets `editor.projectTree`.
- Observed: The coach card shows "The control for this step, Project, is not visible." Show target does not reveal it, so the tour cannot advance. `editor.problems` (`ideBottom`) has no reveal path either.
- Expected: Show target raises the Editor side panel on Project (or the bottom drawer on Problems), as `Player` already does for docks and `editor.line:N` (gui/tutorial/player.cpp, parameterised-target reveal). gui/tutorials/README.md lists both as catalog targets.
- Workaround: Removed both stops from research/aae518-project5/project5-lesson.json.
- Session: agent (Project 5 course authoring)
- Status: implemented in the shared working tree, pending commit ([F checks](validation/architecture-f/checks.txt)).


### FIX-002: regression routes `ide-editor`, `ide-math`, `ide-port-debugger`: fail before and after the Editor lag fix

- Date: 2026-12-08
- Build: build-gui-main/gui/bin/evolver-gui.exe built 2026-12-08 (main 4846e200 plus working tree), engine bin/evolver-engine.exe
- Kind: broken
- Tried: `planning/gui/validation/regressions.ps1 -Build build-gui-main -Routes ide-editor,ide-math,ide-port-debugger -Retry 0`, with and without the Editor session-refresh fix (cached text hash, unchanged hints and breakpoints skipped).
- Observed: ide-editor 81/82, "FAIL the Editor workspace with the History and Console docks fits a 911x512 window". ide-math 61/62, "FAIL at 1280x800 every Editor ribbon label fits, the Math button included". ide-port-debugger 89/92, "FAIL abort: identical stdout and stderr", "FAIL whereami at a breakpoint terminates the engine abnormally", "FAIL abort: every printed line (8) also printed by fresh CLI". The same failures appear without the fix.
- Expected: every check passes (planning/gui/validation/regression-routes.txt).
- Workaround: none; the other IDE routes (ide-writing, ide-navigation, ide-diagnostics, ide-session, ide-preview, ide-port-chrome) pass.
- Session: agent (Editor large-file lag fix)
- Status: fixed in the route audit ([validation](validation/route-audit/checks.txt)).

### FIX-003: regression route `selection`: intermittent focus check failure

- Date: 2026-12-09
- Build: build-gui-main/gui/bin/evolver-gui.exe built 2026-12-09 (4846e200 plus working tree, latency section 1), engine bin/evolver-engine.exe
- Kind: broken
- Tried: `planning/gui/validation/regressions.ps1 -Build build-gui-main -Engine bin/evolver-engine.exe -Routes ide-preview,selection,model-tree,analysis,ide-session,mcp-equivalence,live-geometry -Parallel 1 -Retry 0`
- Observed: selection 89/90, "FAIL the rebuilt field keeps the typed text, caret and focus, and sends nothing (0.12)" (gui/verify_selection.cpp:419). Two serial reruns of `selection` alone passed 90/90. The change under test touched only the ide-binding-latency route.
- Expected: the check passes on every run.
- Workaround: rerun the route.
- Session: agent (latency section 1 page split)
- Audit: The shared runner now schedules this focus-sensitive route alone.
  The first audit batch passed 90/90. [Evidence](validation/route-audit/checks.txt).
- R2 disposition (2026-12-12, build-r): selection passed 90/90 on the first attempt in the R2 batch, scheduled alone. No change; keep open until repeated runs stay clean.
- Seen again: 2026-12-15, build-h1, [workflow integration](validation/development-workflow/checks.txt), 89/90 with the same 0.12 assertion.
- Seen again 2026-12-18 on 4531e6d6 plus local SE-FIT changes. The [session 22 integration run](validation/se-fit-1a/checks.txt) scored 89/90 on the same 0.12 assertion. No retry or baseline change.
- Status: open
### FIX-004: regression route `files`: Softimage export fails when the output directory path is long

- Date: 2026-12-09
- Build: build-gui-main/gui/bin/evolver-gui.exe built 2026-12-09 (latency section 2), and the pre-change bin/evolver-gui.exe; engine bin/evolver-engine.exe
- Kind: broken
- Tried: `planning/gui/validation/regressions.ps1 -Build build-gui-main -Engine bin/evolver-engine.exe -Routes files -Parallel 1 -Retry 0 -Out "build-gui-main/latency-section2-regressions"`, then the same with `-Out build-gui-main/s2f`, and the pre-change GUI with each.
- Observed: with the long `-Out`, 83/85: "FAIL the Softimage export answers the menu with a base name" and "FAIL Softimage writes both .mdl and .def, and the .mdl carries its header". `Shell::exportGeometryFile` refuses the answer before dispatch because the absolute base name exceeds the engine's 95-byte room (src/softimag.c `char name[100]`). With the short `-Out` both builds pass 85/85.
- Expected: the route passes for any `-Out` the runner accepts; its Softimage base name should be placed in a short directory, or the check should allow for the documented refusal.
- Workaround: use a short `-Out` directory.
- Session: agent (latency section 2)
- Status: fixed in the route audit ([validation](validation/route-audit/checks.txt)).

### FIX-005: regression route `visual-fixes`: VF-24 narrow Analysis and Display scroll sideways

- Date: 2026-12-09
- Build: build-gui-main/gui/bin/evolver-gui.exe built 2026-12-09 (latency section 2), and the pre-change bin/evolver-gui.exe; engine bin/evolver-engine.exe
- Kind: broken
- Tried: `planning/gui/validation/regressions.ps1 -Build build-gui-main -Engine bin/evolver-engine.exe -Routes visual-fixes -Parallel 1 -Retry 0`, twice, and once with the pre-change GUI.
- Observed: 509/511 on all three runs: "FAIL VF-24 narrow analysis has no form-level horizontal scroll" and "FAIL VF-24 narrow display has no form-level horizontal scroll".
- Expected: both checks pass (planning/gui/validation/regression-routes.txt).
- Workaround: none.
- Session: agent (latency section 2)
- Status: fixed in the route audit ([validation](validation/route-audit/checks.txt)).

### FIX-006: regression route `ide-port-file-commands`: two measured-failure checks fail

- Date: 2026-12-09
- Build: build-gui-main/gui/bin/evolver-gui.exe built 2026-12-09 (latency section 2), and the pre-change bin/evolver-gui.exe; engine bin/evolver-engine.exe
- Kind: broken
- Tried: `planning/gui/validation/regressions.ps1 -Build build-gui-main -Engine bin/evolver-engine.exe -Routes ide-port-file-commands -Retry 0` on both builds.
- Observed: 25/27 on both: "FAIL the author refuses all 15 measured engine failures as typed blocks with the engine's error" and "FAIL the 5 measured failures without an engine error are refused or warned with the measured effect".
- Expected: every check passes (planning/gui/validation/regression-routes.txt).
- Workaround: none.
- Session: agent (latency section 2)
- Status: fixed in the route audit ([validation](validation/route-audit/checks.txt)).

### FIX-007: regression route `ide-binding-latency`: commands dispatched during the idle Evolve window

- Date: 2026-12-09
- Build: build-gui-main/gui/bin/evolver-gui.exe built 2026-12-09 (latency section 3, before the dispatch-origin tally); engine bin/evolver-engine.exe
- Kind: broken
- Tried: five serial runs of `planning/gui/validation/regressions.ps1 -Build build-gui-main -Engine bin/evolver-engine.exe -Routes ide-binding-latency -Parallel 1 -Retry 0 -Out build-gui-main/latency-section3-r<N>`.
- Observed: in one of the five runs (kept as build-gui-main/latency-section3-a-r4) the "five idle seconds in Evolve" window counted `Shell::dispatch 2`, `engine commandFinished 2` and 564 tool-tip changes, and the route ended with "FAIL Project 5 source counts, topology and dedicated page delivery" although the binding had completed with 7219 rows and full edge and facet agreement. The model generation changed after the binding, so the final generation check failed. The stdout and stderr logs were empty. Four immediate repeats and the five later runs showed no idle dispatch.
- Expected: an idle window dispatches nothing (D-260), and every run passes.
- Workaround: rerun. `Shell::dispatch` now also tallies "Shell::dispatch from <origin>", so the route report names the sender if this recurs.
- Session: agent (latency section 3)
- R2 disposition (2026-12-12, build-r): ide-binding-latency passed; both five-second idle windows counted no refresh or dispatch. Not reproduced in one run; keep open.
- Status: open

### FIX-008: generator (Cylindrical tank): rotation round-off written into constraint formulas

- Former number: FIX-001 on branch claude/wizardly-edison-7uvaz8 (renumbered at the merge into main, 2026-12-09)
- Date: 2026-12-06
- Build: evolver-gui-unit, Linux scratch harness, branch cad-import (D-259 Task 8)
- Kind: broken
- Tried: generate `09-tank-ring.fe` and run `g 200` with the CLI (`gui/tests/test_cadgate1.cpp`, raw template run)
- Observed: `constraint 1 convex formula: 0*x+1*y+6.123233995736766e-17*z=...` (cos 90 degrees); the same datafile with that coefficient written as 0 ends `g 200` at energy 1.6079892709 instead of 1.6044707226 (0.22 percent), because this start is unstable
- Expected: a rotation by a multiple of 90 degrees writes exact 0 and 1 coefficients, so the datafile does not depend on floating-point round-off
- Workaround: G-CAD1 writes coefficients below 1e-15 as 0 in both datafiles before the engine runs
- Session: D-259 cad-import session
- Status: open

### FIX-009: recognise (thin extrusions): arc walls fitted as spheres, fillet strips absorbed by planes

- Former number: FIX-002 on branch claude/wizardly-edison-7uvaz8 (renumbered at the merge into main, 2026-12-09)
- Date: 2026-12-07
- Build: evolver-gui-unit, pinned Windows kit, branch claude/wizardly-edison-7uvaz8 (D-259 Task 15)
- Kind: broken
- Tried: `Cad::recognise` on `gui/tests/data/cad/bracket-binary.stl` (the bracket outline extruded 10 mm, arcs every 5 degrees), default options, mesh in metres
- Observed: the R 30 top arc wall is recognised as `sphere|30000,190000,5000|30414` and the R 14 fillet as two spheres R 14.866 plus two cones; the y = 38 and x = 60 planes take part of the fillet (residual 2.2e-5 m). With only two vertex rings, a sphere centred at mid-thickness passes through every vertex of a short cylinder, and the triangle normals stay within the 8 degree region test
- Expected: two cylinders (R 30 and R 14, axis +z) and planes that stop at the tangent lines, as for the vessel shell (plan 4.3: the simplest surface under the tolerance; normals should separate a cylinder from a sphere)
- Workaround: Section to sketch snaps only exact (STEP/IGES) faces, so the section follows the tessellation
- Session: D-259 cad-import session, Task 15
- Previous status: partly fixed (CAD import review session: a sphere fit whose triangle normals are all perpendicular to one direction is a ruled region and is dropped, so the R 30, R 14 and R 10 arcs are cylinders; unit suite recogniseThinExtrusion. Planes taking part of the fillet are not rechecked)
- Class: application
- 2026-12-15: The old ruled-sphere exclusion left two 10-triangle R14 fragments. Prioritize ruled cylinders spanning more than one plane can accept. Bracket walls, tangent boundaries, vessel dish, import and section passed. Separate FIX-069 remains open.
- Evidence: main 75933a6e plus local changes, [S03 through S05](validation/stabilization-s03-s05/checks.txt).
- Follow-up: S04 initially split a dome into 29 faces. Preserve stronger sphere candidates. Dome and bracket now pass together. [Evidence](validation/stabilization-s08-s09/checks.txt)
- Status: Verified

### FIX-010: --verify-design-commands: crashes when INSPECT > Section is not on the ribbon

- Former number: FIX-003 on branch claude/wizardly-edison-7uvaz8 (renumbered at the merge into main, 2026-12-09)
- Date: 2026-12-08
- Build: evolver-gui, pinned Windows kit, branch claude/wizardly-edison-7uvaz8 (D-259 Task 30)
- Kind: broken
- Tried: `evolver-gui.exe -qwindowgeometry 1600x960+-4000+-4000 --engine bin/evolver-engine.exe --model fe/cube.fe --directory . --verify-design-commands <dir>` with the DESIGN ribbon folding INSPECT into its menu
- Observed: "FAIL visible enabled ribbon action viewport.section", then the process ends with a segmentation fault (exit 139) and no RESULT line: `gui/verify_designcommands.cpp` reads `shell.designSectionPanel->section()` without checking that the panel exists
- Expected: the route records the failure and goes on (or returns 1) without dereferencing a null panel
- Workaround: the ribbon now keeps INSPECT expanded at 1600 px (D-259 Task 30), so the route passes
- Session: D-259 cad-import session, Task 30
- Status: fixed (the null check in `gui/verify_designcommands.cpp`, CAD import review session)

### FIX-011: Design Save and Apply: an imported part alone saves as an empty .fe and Apply ignores it

- Former number: FIX-004 on branch claude/wizardly-edison-7uvaz8 (renumbered at the merge into main, 2026-12-09)
- Date: 2026-12-08
- Build: evolver-gui, pinned Windows kit, branch claude/wizardly-edison-7uvaz8 (after D-259 Phase W)
- Kind: broken
- Tried (user): import `whole-sans-barbs.stl` into a new design, Save as `Downloads/Untitled.fe`, Apply and evolve
- Observed: `Untitled.fe` is 0 bytes (only `Untitled.refs/` was written); reopening loses the reference. Apply said only "This design is empty", and Convert body refused the part ("neither axisymmetric nor prismatic") even with Prismatic chosen. Re-importing the same file gave 250 to 266 recognised faces from run to run. A liquid that touches no converted wall generated a free drop with no message
- Expected: Save keeps the reference; Apply and Checks say a reference is display only until converted; recognition is repeatable; a chosen class converts the main part; a wall the liquid never touches is reported
- Workaround: none
- Session: CAD import review session
- Status: fixed (see the commit "CAD import: save references, repeatable recognition, Convert body fallbacks"; unit suites designReferencesOnlySaves, recogniseDeterministic, curveFitStraightRuns, bodyConvertTrough)

### FIX-012: Convert body (axisymmetric): no way to put liquid against the converted Revolve wall

- Former number: FIX-005 on branch claude/wizardly-edison-7uvaz8 (renumbered at the merge into main, 2026-12-09)
- Date: 2026-12-08
- Build: evolver-gui, pinned Windows kit, branch claude/wizardly-edison-7uvaz8
- Kind: unusable
- Tried: Convert body on `vessel-binary.stl`, then Place fluid; `--verify-cad-body` adds a Sphere drop R 20 at z = 80 inside the R 60 vessel
- Observed: Place fluid offers only Tube walls (Extrude), so a Revolve wall gets no drop, plug or fill. The route's drop touches no wall: generation now warns "the liquid Drop does not touch Converted wall", and the route passes with the wall absent from the model. A fill needs a Revolve liquid whose profile shares the wall's curve (as `13-spline-tank.fe` does), and the R 12 knuckle is a torus face, which exact walls cannot wet
- Expected: a Fill command for a converted Revolve wall (fill height or volume), with the wall as a level-set representation where it has torus faces, and the route solving with the liquid against the wall (G-CAD3 Apply half)
- Workaround: Prismatic parts convert to Tube or solid Extrude walls; place a primitive (for example a Spherical cap) exactly on a converted plane face
- Session: CAD import review session
- Status: fixed (FIX-012 session). Fill tank accepts a 360 degree Revolve wall of an open profile: the fill is a Revolve liquid on the wall's sketch (`fill_of`, `fill_height`, `fill_fraction`) whose profile is the wall's own chain up to the fill height, so every wetted face lies on a wall face; editing it reopens Fill tank. Torus faces are wetted through their profile (Level-set; Exact is refused). Found on the way: seam integrals of revolved (patch) faces used the two-ring tank sign and straight chords, which put the vessel fill's start volume 26 % off; they now follow the patch orientation and curve (start volume within the mesh's chord error, 5e-4). Convert body no longer leaves the shell a cone with k 1e-9: arc ends are put on their circle and near axis-parallel or axis-normal lines are made exact. Validation: unit suite bodyConvertFill (pi R^2 dh between shell heights to 1e-12; engine half with EVOLVER_CAD_GATE_CLI: shell level at the fill height with energy pi R^2, knuckle start volume and torus wetted area equal to the analytic zone area to 1e-5); `--verify-cad-body` now fills the converted vessel through Fill tank and fails on a "does not touch" warning. Not validated: a level free surface on the knuckle is not a stable minimum at zero gravity (the meniscus climbs at lower energy), so the knuckle has no converged known-solution gate

### FIX-013: `design.sketch_constraint`: registry action does nothing

- Date: 2026-12-09
- Build: source of branch agent-assist at 787eff34 (found while writing D-258 Task 5 help text; not run)
- Kind: unusable
- Tried: read `Shell::runSketchAction` (`gui/fluid/designworkspace.cpp`) for the id `design.sketch_constraint`, registered in `gui/actions.cpp` with the other `design.sketch_*` ids
- Observed: the id is not one of the `sketchConstraintActions` names, so `runSketchAction` finds no constraint kind and returns false; the action has no ribbon placement, but it is in the action registry (and so in action search and MCP action lists) with the summary "Edit the local constrained sketch with Design Undo."
- Expected: either a generic constraint chooser, or no registry entry; each specific constraint already has its own `design.sketch_constraint_<kind>` action
- Workaround: use a specific constraint action (Horizontal, Coincident and so on)
- Session: D-258 Task 5
- Status: open

### FIX-014: Editor ribbon Symbol, Element, Hints and Settings: buttons always disabled

- Date: 2026-12-09
- Build: source of branch agent-assist at 159b1c65 (found while writing D-258 Task 6 help text; not run)
- Kind: unusable
- Tried: read `ribbonGroups()`, `buildRibbon` and `refreshRunButtons` in `gui/ide/editorworkspace.cpp`
- Observed: the four items carry a task number (19, 19, 12, 32), so `buildRibbon` disables them with the tooltip "<title> arrives in Task <n>", and the enable pass skips any item with a task number. Symbol (`openGoTo("@")`, Ctrl+Shift+O) and Element (`openGoTo("")`, Ctrl+P) already have working handlers in `ribbonAction`; Settings has a working menu on the activity bar; Hints has no handler at all
- Expected: Symbol, Element and Settings enabled with their handlers (Settings opening the activity bar's menu); Hints either implemented or removed from the ribbon
- Workaround: Ctrl+Shift+O, Ctrl+P and the activity bar's Settings button
- Session: D-258 Task 6
- D-275 Task 11 (2026-12-13, settings-overhaul): Settings fixed. The ribbon item has no task number; `editor.settings` in `ribbonAction` opens `ideSettingsMenu` beside the ribbon button through the new `EditorWorkspace::openSettingsMenu`, which the activity bar's Settings button also uses. Symbol, Element and Hints are unchanged.
- Status: open (Settings fixed; Symbol, Element and Hints remain)

### FIX-015: regression route `qa-pairwise`: 23 of 262 cases fail before and after D-258 Task 7

- Date: 2026-12-09
- Build: `evolver-gui.exe` of D-258 Task 6 (3d71b8ea, in `bin/`) and of Task 7 (build-cad); same result
- Kind: broken
- Tried: `regressions.ps1 -Build build-cad -Routes qa-pairwise` (off-desktop, twice), then `--verify-qa-pairwise` with the Task 6 `bin/evolver-gui.exe`, full matrix and `QA_PAIRWISE_CASES` subsets
- Observed: the same 23 cases fail in every full run. PW-preferences-001 "Preferences > Theme > Light | FAIL enabled control did nothing visible", then 17 more Preferences > Theme > Light cases "(submenu did not open)"; PW-editor-001 "FAIL warning: QObject::connect(QsciScintilla, QWidget): unique connections require a pointer to member function of a QObject subclass" and PW-editor-047..049 `ribbon_editor_find` "enabled control did nothing visible"; PW-view-030 View > Standard views > Top "(submenu did not open)". Run alone, PW-view-030, PW-editor-001 and PW-editor-047 pass; the Theme > Light cases fail alone too
- Expected: every case passes (`gui/verify_qapairwise.cpp`)
- Workaround: none; compare the failure list against this entry
- Session: D-258 Task 7
- R2 disposition (2026-12-12): superseded in scope by FIX-070. The full route now exceeds the 30-minute runner timeout, and engine-exited cases fail "engine restart failed" on base and candidate. PW-view-030 passed alone on both builds. The Theme > Light cases were not reached before the timeout.
- D-275 Task 1 re-run (2026-12-13, cc4c531a sources, `QA_PAIRWISE_FAMILIES=preferences`, off-desktop with `fe/cube.fe`): 23 cases, 22 pass. The earlier "did nothing visible" and "(submenu did not open)" Theme > Light failures no longer occur. One case still fails: `PW-preferences-008	preferences	keyboard	fluid	busy	Design	themeScheme2	yes	repaint+focus+transcript	FAIL	menu Edit did not open | FAIL path: menu Edit did not open` (keyboard path, Design workspace, busy engine). Not fixed here; the Settings window work (D-275 Phase 4) moves the Theme menu.
- Status: open

### FIX-016: control help catalog: widget entries have no command, toolbar Step, Run and Refine shadow the ribbon entries, `evolve.hud_` matches several buttons

- Date: 2026-12-09
- Build: `evolver-gui.exe` of D-258 Task 8 (build-cad, agent-assist after 8f788b8d)
- Kind: unusable
- Tried: `--verify-control-help`, which lists every visible Evolve button and the entry it resolves to (`HelpFilter::entryFor`)
- Observed: none of the 46 visible Evolve buttons with an entry has a `command`. The toolbar's Step, Run and Refine resolve by object name to the tutorial-target entries `evolve.step`, `evolve.run` and `evolve.refine`, which have no command, so their card's Copy command is disabled; the entries that hold the commands (`evolve.ribbon.refine` with `'r'`, `evolve.ribbon.run` with `go {count}`, objects `mesh.refine` and `evolve.go`) are never reached from a widget. The Mesh panel's buttons (`evolve.meshRefineWhole` and the rest) also have a manual page but no command. Four viewport HUD buttons have no object name and resolve to `evolve.hud_` (object `hud_`), one entry for different buttons; six more Evolve buttons have no object name and no entry
- Expected: every control that sends an engine command shows it on its card (plan section 4.1), and each object name names one control
- Workaround: none; the card shows what, how and the manual page
- Session: D-258 Task 8
- Status: open

### FIX-017: agent overlay (`Assist::AgentOverlay`): markers clip at the window edge and tags cover neighbouring controls

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 12, branch agent-assist)
- Kind: unusable
- Tried: route `--verify-agent-overlay`: `ui_highlight` with `numbered` on the Display HUD buttons and the Console dock, then `ui_callout` on the console command field (evidence `callout.png` in the route output).
- Observed: the number marker of a target at the window's left edge (the console command field) is drawn half outside the window. The numbered tags for the HUD buttons Constraint surfaces and Section plane are laid over the neighbouring HUD buttons, and the markers 1 and 2 overlap each other between them.
- Expected: markers and tags stay inside the window and clear of other controls, as the tutorial coach's tag placement does with `setTagContext` (plan section 4.2).
- Workaround: highlight without `numbered`, or one target at a time.
- Session: agent (D-258 Task 12)
- Status: implemented in the shared working tree, pending commit ([F checks](validation/architecture-f/checks.txt)).

### FIX-018: Agent dock Chat tab: the transcript shows about four lines at the default dock size

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 16, branch agent-assist)
- Kind: unusable
- Tried: route `--verify-agent-chat` in a 1600 x 960 window: the agent posted a reply and a session summary (evidence `summary.png` and `revoke.png` in the route output).
- Observed: the client and project lines, the Agent may row, the context chips, a three-line message box and two button rows take most of the dock. The transcript (`agentChatTranscript`) is about 130 px tall, so only the last three or four lines of a summary are visible without scrolling.
- Expected: the transcript gets most of the dock height, so a reply or a session summary can be read without scrolling (plan section 4.3).
- Workaround: undock or enlarge the Agent dock, or scroll the transcript.
- Session: agent (D-258 Task 16)
- Status: implemented in the shared working tree, pending commit ([F checks](validation/architecture-f/checks.txt)).

### FIX-019: Agent dock Chat tab: context chips squeeze to unreadable text when three or more are shown

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 17, branch agent-assist)
- Kind: broken
- Tried: route `--verify-tutorial-coach`: Ask agent on a running lesson opens the Chat tab with Workspace, Lesson and Step chips (evidence `ask-agent.png` in the route output).
- Observed: with the Agent dock at its default width the chip row does not wrap; Qt shrinks each chip below its text, so they read "Worksp...lve", "Lesson...zes" and "Step: ...wer". In a wider run of the same route the chips read in full.
- Expected: every chip shows its label and a readable value, wrapping to a second row when the dock is narrow (plan section 4.3).
- Workaround: hover a chip for its tooltip, or widen the Agent dock.
- Session: agent (D-258 Task 17)
- Status: implemented in the shared working tree, pending commit ([F checks](validation/architecture-f/checks.txt)).

### FIX-020: Editor find bar: match highlights use indicator 21, the error squiggle indicator

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 18, branch agent-assist)
- Kind: broken
- Tried: code reading while choosing a free indicator for agent marks: `gui/ide/findbar.cpp` sets `MatchIndicator=21`; `gui/ide/feeditor.h` reserves 21-23 for the error, warning and info squiggles (`DiagnosticIndicator=21`). Not reproduced in a running window.
- Observed: `FindBar::setEditor` restyles indicator 21 as a yellow round box and clears indicator 21 over the whole document when the find bar leaves an editor; `FindBar` refreshes fill and clear the same indicator.
- Expected: find matches use their own indicator, so error squiggles keep their wavy red style and survive Find (plan 5.7 problem indicators).
- Workaround: edit or Validate after a find to redraw the problem squiggles.
- Session: agent (D-258 Task 18)
- Status: implemented in the shared working tree, pending commit ([F checks](validation/architecture-f/checks.txt)).

### FIX-021: Editor keyword hover: 38 lexyy.c keywords have no manual topic, so hovering them shows nothing

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 19, branch agent-assist)
- Kind: wrong-doc
- Tried: `--verify-editor-assist` section 4 hovers every keyword of the `src/lexyy.c` `datafile_keywords[]` and `command_keywords[]` tables on a one-line document.
- Observed: every keyword with a manual topic shows it (178 of 197 datafile, 270 of 289 command keywords), but these have no anchor in `doc/*.htm` and no `manual_anchor` in `gui/ide/contexts.csv`: datafile `bodies_predicted calculate_in_3d centerofmass content_rank edges_predicted facet_edge facet_edges facetedges facetedges_predicted facets_predicted method_instances_predicted mpi_local_bodies no_transform on_assign_call parameter_2 partner_hitting quantities_predicted value_of_constraint vertices_predicted`; command `centerofmass detorus facet_crosscut facet_edge facet_edges facetedges is_constraint make_thread_lists mpi_task no_dump no_hessian_normal no_transform normal normal_vector on_assign_call p_force p_velocity replace_load value_of_constraint`.
- Expected: each keyword hover and F1 reaches the manual section that documents it (a `manual_anchor` row in `contexts.csv` where the manual covers it under another anchor, or a short manual entry).
- Workaround: search the manual (Help > Manual, or `manual_lookup`) for the word.
- Session: agent (D-258 Task 19)
- Status: implemented in the shared working tree, pending commit ([F checks](validation/architecture-f/checks.txt)).

### FIX-022: design.checks: the Design Checks dock stays visible in the Evolve workspace

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 22, branch agent-assist)
- Kind: unusable
- Tried: `--verify-agent-drive`: Design > Checks (through `ui_act`), then switch to Evolve (screenshot `history-agent.png`)
- Observed: the dock "Checks" with "No issues: the design can generate." stays docked in the Evolve right column, under the Agent dock, and takes its height
- Expected: Design-only docks hide outside Design, as Properties does (gui/AGENTS.md, Fluid modeler; `designChecksDock` is created in `gui/fluid/checkspanel.cpp`)
- Workaround: close the dock with its X
- Session: agent (D-258 Task 22)
- Status: fixed (D-258 Task 22 follow-up; `--verify-agent-drive` check 20)

### FIX-023: evolve.ribbon.run: the agent pointer does not go to the visible Run button

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 22, branch agent-assist)
- Kind: unusable
- Tried: `--verify-agent-drive` section 4: `ui_act` `{target: evolve.ribbon.run, action: trigger, value: {count: 10}}` in Evolve
- Observed: `go 10` runs and History shows `[agent]`, but the agent pointer stays on the Evolve workspace tab: the entry's object `evolve.go` resolves to no visible widget, so the action runs from the registry without moving the pointer; the toolbar Run button (object `runAction`, entry `evolve.run`) has no command (see FIX-016)
- Expected: before each operation the pointer moves to the control the user would use (plan section 4.4)
- Workaround: none; History and the Console show the command
- Session: agent (D-258 Task 22)
- Status: fixed (D-258 Task 22 follow-up; `--verify-agent-drive` check 19)

### FIX-024: workspace-navigation route: the process sometimes ends with exit -1073740286 (0xC0000602, fail fast)

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 22 follow-up, branch agent-assist)
- Kind: broken
- Tried: `regressions.ps1 -Routes design-workspace,workspace-navigation`, then `-Routes workspace-navigation` alone
- Observed: the first run stopped after check 43 (43 of 43 passed so far) with exit -1073740286; the rerun passed 180/180 with exit 0. The same exit was seen before tutorial milestone 5 (planning/gui/tutorial-preview/windows-finalize-handoff.md)
- Expected: the route finishes every time with exit 0
- Workaround: rerun the route
- Session: agent (D-258 Task 22)
- Root cause (2026-12-12, D-273): not an application lifetime fault. After check 43 the route presses keys on `QApplication::focusWidget()`. When the off-desktop window has lost Qt activation that is null, QTest::keyClick fails QTEST_ASSERT, and Qt's qAbort on MinGW calls RaiseFailFastException: exit 0xC0000602 with no message, because a GUI-subsystem process sends qFatal to the debugger, not to stderr. A five-line Qt program calling `QTest::keyClick(QApplication::focusWidget(),Qt::Key_Right)` with no focus widget exits 0xC0000602 with `ASSERT: "widget" in file qtestkeyboard.h, line 194`. Three historical first attempts all stopped after check 43. Fix: `WorkspaceEvidence::keyOnFocus` restores the focus fixture and counts it; workspace-navigation adds a deterministic regression that deactivates the window first; workspace-visual uses the helper. Uncommitted, so the status stays open. See planning/gui/validation/architecture-r/checks.txt.
- Status: open

### FIX-025: engine_command: engine_command on attached session "gui" returns only the bare string "Command error" for a faili...

- Date: 2026-12-10
- Build: evolver-gui.exe built 2026-12-10
- Kind: unusable
- Tried: engine_command {session:"gui", command:"hessian; hessian"}; engine_command {session:"gui", command:"hessian"}; engine_command {session:"gui", command:"eigenprobe 0"}; history_get {session:"gui", last:5}
- Observed: engine_command on attached session "gui" returns only the bare string "Command error" for a failing engine command. It gives no stdout_tail, stderr_tail or engine error message. history_get shows outcome "error", also with no message. The agent cannot tell why the command failed. In this case `hessian`, `hessian; hessian` and `eigenprobe 0` all failed on a refined mound-like model (322 vertices, 1 body). `g` and `print total_energy` succeeded on the same model.
- Expected: A failed command returns the engine's error text (the kb_error message and number) in the result, the way a success returns stdout_tail.
- Error text: Command error
- Workaround: Ask the user to read the error in the GUI Console.
- Session: agent (Claude Code)
- Cause: the error text was in structuredContent `stderr_tail`, but the text summary was only "Command error", and Claude Code shows only the text of an error result. The command itself failed with ERROR 1604, and with ERROR 1571 after conversion to named quantities: gap energy has no Hessian. That incompatibility is engine behaviour and is kept; the workaround (`convert_to_quantities`, `set gap_quant info_only`) is documented in `doc/agent/research.md` and the `engine_command` description.
- Status: fixed (`gui/mcp/tools_core.cpp` puts the workspace error or the last engine stderr line in the summary and in a new history `error` field, catalog 1.44.0; `mcpCoreTools` unit checks; a headless sphere.fe probe returns the ERROR 1604 text and the documented workaround runs `hessian`, `eigenprobe 0` and `ritz(0,3)`)

### FIX-026: ui_act: an approved plan step with partial args approves any value for the left-out keys, without limit

- Date: 2026-12-10
- Build: build-gui/gui/bin/evolver-gui.exe from branch agent-assist 8142efd8 (D-258 Task 24 audit)
- Kind: broken
- Tried: read `Assist::ConsentGate::check` (gui/assist/consentgate.cpp) and the `ui_plan_propose` step schema
- Observed: a step matches when every key in its `args` equals the call's argument; keys the step leaves out match any value, and a step with no `args` approves every `ui_act` call. An approved step can be used any number of times. The plan card shows the step's `text` and `command`, not its `args`
- Expected: at Ask, each change runs only as the user approved it (plan section 4.4): the step should pin target, action and value, show them on the card, and be used once
- Workaround: none; the agent guide (doc/agent/ui-assist.md) tells agents to pass full args
- Session: agent (D-258 Task 24)
- Evidence: c3464bdc verified on main 75933a6e in [S01 and S02](validation/stabilization-s01-s02/checks.txt).
- Status: Verified

### FIX-027: design_edit, action_run, engine_command: the Agent may level is not enforced

- Date: 2026-12-10
- Build: build-gui/gui/bin/evolver-gui.exe from branch agent-assist 8142efd8 (D-258 Task 24 audit)
- Kind: broken
- Tried: `rg -n "gate.check" gui` after Task 23 set the server instructions
- Observed: only `ui_act` calls `ConsentGate::check`. At Only explain or Ask, an attached agent can still change the design with `design_edit`, run registry actions with `action_run` and send commands with `engine_command`; only the existing attached-control consent applies
- Expected: the server instructions say "explain" allows no change and "ask" requires an approved plan, for `ui_act`, `design_edit` and `action_run`
- Workaround: none in the application; the instructions ask agents to respect the level
- Session: agent (D-258 Task 24)
- Test-mode coverage: D-263 routes these three tools through the consent gate
  in test profiles. Normal-mode enforcement remains open.
- Evidence: c3464bdc verified on main 75933a6e in [S01 and S02](validation/stabilization-s01-s02/checks.txt). D-226 excludes advanced actions from attachment. Enabled action coverage uses the unit registry.
- Status: Verified

### FIX-028: Critical fill search: run folders land next to the design file, so `fe/` holds 103 `critical-fill-*` folders

- Date: 2026-12-11
- Build: bin/evolver-gui.exe built 2026-12-10 22:48 (build-gui-main, commit f30a3e20)
- Kind: unusable
- Tried: opened the Editor workspace on `fe/cube.fe` (approval capture `build-gui-main/approval-dpr-1/editor-light.png`) during `/impeccable critique`
- Observed: the Project pane opens on rows of `critical-fill-<uuid>` folders and the sample `.fe` files sit below them; `ls -d fe/critical-fill-*` counts 103 untracked folders. `search()` in `gui/fluid/criticalfillpanel.cpp` uses `QFileInfo(s.designPath).absolutePath()` when `criticalFillDirectory` is unset, so every search started from a sample design writes into `fe/`
- Expected: run output goes to a per-user or per-project work folder (or the research project's `runs/`), never into the shipped sample folder, and the Project tree hides or groups generated folders
- Workaround: delete the folders by hand; the critique mockup F9 groups them under one "Generated runs" node
- Session: agent (impeccable critique, 2026-12-11)
- Seen again: 2026-12-11, same build, the regime map (`fluid/regimepanel.cpp` `regime()`) does the same: 116 `regime-map-*` folders in `fe/`
- Status: open (fix in the working tree, not committed: critical fill and regime map runs write under the application data folder, and the Editor Project tree hides `critical-fill-*` and `regime-map-*` folders; the existing 103 + 116 folders in `fe/` are untouched)

### FIX-029: agent-drive and agent-overlay routes: cursor-position assertions failed on the shared desktop

- Date: 2026-12-11
- Build: build-gui-main/gui/bin/evolver-gui.exe, D-263 catalog 1.50.0
- Kind: broken
- Tried: Ran native agent-drive and agent-overlay serially with foreground activation disabled.
- Observed: agent-drive reported `FAIL 25. the OS cursor did not move`. agent-overlay reported `FAIL 82. the OS cursor did not move`. Each check compares two desktop-wide position samples. The source of the movement is undetermined.
- Expected: Agent actions deliver Qt events to Evolver widgets and leave the OS cursor where the user controls it (D-263).
- Workaround: Rerun and inspect the short real-input fixture, which passed its cursor and active-window check.
- Session: D-263 MCP test-mode implementation
- Seen again: 2026-12-11, rebuilt D-263 GUI, agent-drive failed the same check on both attempts and agent-overlay passed on retry. [Evidence](validation/mcp-test-mode/checks.txt).
- R2 disposition (2026-12-12, D-273): agent-drive now counts synthesized mouse input with a low-level hook (gui/verify_osinput.h) and allows a moved cursor only when hardware events explain it. First run: hook on, injected 0, hardware 0, passed 25/25. No application code calls SendInput, SetCursorPos or QCursor::setPos. agent-overlay still compares cursor samples, because its verifier was being edited by another session; it passed 83/83 in the same batch. Uncommitted; status stays open.
- Status: open

### FIX-030: evolve.runCount: The visible Run count is an enabled QSpinBox, but its catalog binding rejects set because it decl...

- Date: 2026-12-11
- Build: evolver-gui.exe built 2026-12-11
- Kind: unusable
- Tried: ui_act with target evolve.runCount, action set, value 10 and input real
- Observed: The visible Run count is an enabled QSpinBox, but its catalog binding rejects set because it declares trigger.
- Expected: GUI user guide, Open, evolve, refine and save, step 5: “Set the Workflow toolbar's Run count to 10.” The control's ui_describe entry says “Typing here sends nothing.” Setting the count should edit the spin box without running the solver.
- Error text: evolve.runCount takes act trigger, not set
- Workaround: Use real input with the enabled Run count QSpinBox inventory object path and action set.
- Session: agent (evolver-mcp relay)
- Build hash: c4d5901440786ef15a702b3df91a3b87f902130274186471d669d93db89b4482
- Capture: C:/Users/Henry/Documents/evolver/build-cad/cube-tester-1797016269778/profile-retry/workspace/captures/93739aaafe5b4638929cc8009af06d3d.png
- Card: cube-evolve
- Repro steps: ["Start a fresh TEST MODE GUI and attach in the lean profile.","In Evolve, click Try the cube and wait for the model to load.","Locate evolve.runCount with ui_snapshot, then read its ui_describe entry.","Call ui_act with target evolve.runCount, action set, value 10 and input real."]
- Triage: reproduced
- Status: fixed in 4190ea40 ([validation](validation/desktop-debugging/checks.txt)).

### FIX-031: history_get: Both calls returned {"history":[]} while the History drawer displayed the cube load and one go 10...

- Date: 2026-12-11
- Build: evolver-gui.exe built 2026-12-11
- Kind: broken
- Tried: history_get with session "gui" and last 5 after the toolbar load and Run, before and after opening the History drawer
- Observed: Both calls returned {"history":[]} while the History drawer displayed the cube load and one go 10 row from Run, both marked Succeeded.
- Expected: The history_get description says “Read recent commands, their origins and engine outcomes” and identifies History as the UI location. The GUI user guide and cube-evolve card direct the tester to inspect the completed Run in History.
- Workaround: Read the History drawer directly.
- Session: agent (evolver-mcp relay)
- Build hash: c4d5901440786ef15a702b3df91a3b87f902130274186471d669d93db89b4482
- Capture: C:/Users/Henry/Documents/evolver/build-cad/cube-tester-1797016269778/profile-retry/workspace/captures/f6cf4b9e815c44f9b8356539cedd7d60.png
- Card: cube-evolve
- Repro steps: ["Start a fresh TEST MODE GUI and attach in the lean profile.","Open Evolve and use Try the cube to load cube.fe.","Set the toolbar Run count to 10 and click Run once.","Open History and verify the succeeded go 10 row.","Call history_get with session gui and last 5."]
- Triage: reproduced
- Status: fixed in 4190ea40 ([validation](validation/desktop-debugging/checks.txt)).

### FIX-032: Checkpoint cleanup can remove a dump without proving ownership

- Date: 2026-12-11
- Build: source review at 4425d6eb plus local work, no executable run
- Kind: broken
- Tried: Compare readCheckpoint, deleteCheckpoint and automatic rotation in gui/checkpoints.cpp.
- Observed: Cleanup uses the recorded dump path even for invalid pairs. Rotation selects automatic entries before checking validity or ownership.
- Expected: Delete only verified, exclusively owned checkpoint pairs. Allow explicit removal of a bad manifest without deleting unverified data.
- Workaround: Preserve the store before cleanup.
- Session: GUI architecture review 2026-12-11
- Evidence: c3464bdc verified on main 75933a6e in [S01 and S02](validation/stabilization-s01-s02/checks.txt).
- Status: Verified

### FIX-033: Autosave can stall after model replacement or engine restart

- Date: 2026-12-11
- Build: source review at 4425d6eb plus local work, no executable run
- Kind: broken
- Tried: Compare src/bridge.c generation reset with Shell::pumpAutosave and the workflow wake timer.
- Observed: The bridge resets revision to zero. Both GUI comparisons retain the previous model's scalar autosaveRevision.
- Expected: Track the autosave mark by engine session and generation, then compare revisions within that identity.
- Workaround: Create a manual checkpoint.
- Session: GUI architecture review 2026-12-11
- Evidence: c3464bdc verified on main 75933a6e in [S01 and S02](validation/stabilization-s01-s02/checks.txt).
- Status: Verified

### FIX-034: Recovery can offer a checkpoint from a different session

- Date: 2026-12-11
- Build: source review at 4425d6eb plus local work, no executable run
- Kind: broken
- Tried: Trace writeRecoveryRecord, scanForRecovery and the crash branch of updateWorkflow.
- Observed: Each window uses the same recovery.json and selects the newest valid entry across the store without matching its recorded session or model.
- Expected: Distinguish live, clean and interrupted owners. Offer only matching recovery candidates automatically.
- Workaround: Inspect model and checkpoint details manually before choosing a restore.
- Session: GUI architecture review 2026-12-11
- Evidence: c3464bdc verified on main 75933a6e in [S01 and S02](validation/stabilization-s01-s02/checks.txt).
- Status: Verified

### FIX-035: Session evidence exhaustion interrupts the live engine

- Date: 2026-12-11
- Build: source review at 4425d6eb plus local work, no executable run
- Kind: broken
- Tried: Trace Engine::event, Engine::failure and callers of releaseEventRecords. See D-216.
- Observed: The desktop evidence count or byte limit invokes failure and kills the child even for valid traffic. D-216 addressed headless reads only.
- Expected: Bound diagnostic storage while keeping healthy sessions usable and retaining protocol limits.
- Workaround: Checkpoint frequently.
- Session: GUI architecture review 2026-12-11
- Seen again: 2026-12-11, evolver-gui build-b-cards, fluid-statics MCP test loop. Template "Zero-thickness vane tank", Run generated fluid solve: the console received over 8000 lines, 2229 of them "Zero area for facet" warnings. After about 7 minutes the status read "FAILED: engine exit 62097; unfinished requests abandoned" (62097 = 0xF291, the QProcess::kill code). The CLI ran the same schedule to completion in 511 s.
- Status: fixed (uncommitted, 2026-12-11). Engine::event keeps the newest 10000 records within 4 MiB, counts evicted records in droppedRecords and no longer calls failure. Validation: the vane-tank solve completes in the test GUI in 7.7 min. Total area 5.6139116789 and 3746 facets match the CLI. gui-unit passes.

### FIX-036: History script includes disposable seed commands

- Date: 2026-12-11
- Build: source review at 4425d6eb plus local work, no executable run
- Kind: broken
- Tried: Compare fluid/sweeppanel.cpp historyCommand and gui/files.cpp exportHistoryScript with ShellWorkspace::commandHistory.
- Observed: The script appends nonempty commands except engine errors, including successful disposable rows that the drawer excludes from applied replay.
- Expected: Keep private runs visible in the audit trail. Never execute them in applied-model replay (D-208).
- Workaround: Inspect exported scripts before replay.
- Session: GUI architecture review 2026-12-11
- Status: open

### FIX-037: MCP command stderr disappears after raw retention fills

- Date: 2026-12-11
- Build: source review at 4425d6eb plus local work, no executable run
- Kind: broken
- Tried: Compare Engine::drain with finishCommand in HeadlessWorkspace and finished in ShellWorkspace.
- Observed: Both compute stderr from an offset in the first 2 MiB retained for the whole session. Once full, later slices are empty.
- Expected: Capture bounded per-command output independently with explicit truncation and attribution status.
- Workaround: Consult the live transcript while available.
- Session: GUI architecture review 2026-12-11
- Class: application
- 2026-12-15: Independent tails survived prefix saturation but the desktop 100 ms reply left queued reads in the next two results. Allow bounded continuation and flag unfinished streams. Both MCP workspaces retained successive markers after a 2257200-byte burst.
- Evidence: main 75933a6e plus local changes, [S03 through S05](validation/stabilization-s03-s05/checks.txt).
- Status: Verified

### FIX-038: Project Go To can accept obsolete worker results

- Date: 2026-12-11
- Build: source review at 4425d6eb plus local work, no executable run
- Kind: broken
- Tried: Trace refreshProjectIndex and goToSources in gui/ide/editorworkspace.cpp.
- Observed: The queued project result inserts all built entries after pruning without checking the current root, latest scan or current file stamps.
- Expected: Reject superseded project results as for revision-checked document indexing.
- Workaround: Reopen project Go To after outstanding scans finish.
- Session: GUI architecture review 2026-12-11
- Status: implemented in the shared working tree, pending commit ([F checks](validation/architecture-f/checks.txt)).

### FIX-039: Routes still assume the Evolve panel rail and the Editor's own status row (stale after e3fed1b2)

- Date: 2026-12-11
- Build: build-cad/gui/bin/evolver-gui.exe (4425d6eb plus control-sweep A1-A5 working tree)
- Kind: broken
- Tried: regressions.ps1 -Build build-cad over 23 routes (results in build-cad/regressions-sweepfix5).
- Observed: e3fed1b2 made the Evolve panel rail optional and off by default (critique F6) and moved the Editor status row `ideStatus` into the window status bar (critique F19). Routes not updated for either change fail: ide-editor 80/85 (`object ideStatusPosition exists`, encoding/newline/large-file status read from `EditorWorkspace` children); tutorial 60/61 (`every catalog target resolves to a visible control in its workspace: missing evolve.panelRail`); tutorial-coach 140/142 (checks 88-89, Show target reveals an Inspector row); motion 43/46 (`rail edge travels on a panel change`, rail retarget, `Ctrl+End scrolls to the end and clears the pill`); workspace-visual 192/231 (one-click panel checks miss inspector, evolution, mesh, selection at every scale). The user's registry has no `workspace/evolve/rail` key, so the default (off) applied before and after the appSettings change.
- Expected: Routes enable the rail where they test it (`WorkspaceChrome::setRailEnabled(true)`, as verify_motion's film section already does) and find the status labels through the shell. The tutorial catalog target `evolve.panelRail` points at a control that is hidden by default; retarget it to the panel title switch (`panelSwitch_<dock>`) or show the rail during that step.
- Workaround: Enable Window > Panel rail before following the tutorial step.
- Session: control-sweep continuation 2026-12-11
- Status: open

### FIX-040: Test mode: Editor Save and Format rewrote fe/cube.fe outside the test profile

- Date: 2026-12-11
- Build: bin/evolver-gui.exe before D-266
- Kind: broken
- Tried: control sweep with `--test-mode <profile> --model fe/cube.fe`, Editor ribbon Format then Save / Save all.
- Observed: fe/cube.fe in the repository was rewritten in place. Test mode also wrote recent models, console history, theme, tutorial and viewport settings to the user's registry.
- Expected: Test mode keeps test data and output in the profile (doc/agent/testing.md).
- Workaround: The sweep launcher passes a copy of the datafile from `<profile>-data/`.
- Session: control sweep 2026-12-11
- Status: fixed in the working tree (D-266 test write policy and appSettings; `--verify-test-mode` 12/12 checks an Editor Save of an outside file; registry diff around a test-mode run is empty)

### FIX-041: state_get, history_get: no answer and no busy while a Design command dialog is open

- Date: 2026-12-11
- Build: bin/evolver-gui.exe before D-266
- Kind: unusable
- Tried: Design > Create Box (and Cylinder, Sphere, Plate, Cylindrical tank, Extrude, Revolve, Domed tank, Move, Place, Rotate), then state_get and history_get on session gui.
- Observed: Both calls waited up to 30 s in `ShellWorkspace::beforeTool`, because busy() counted any open dialog. UI tools still answered.
- Expected: Reads answer or return busy at once.
- Workaround: Leave the workspace to close the dialog.
- Session: control sweep 2026-12-11
- Status: fixed in the working tree (D-266 dialog reads; agent-attach 68/68 checks an answer or busy within 2 s; live probe with Domed tank open returned busy with the dialog named in 16 ms)

### FIX-042: ui_act real input: Design command dialog OK/Cancel, wide check boxes and scrolled panels refused or missed

- Date: 2026-12-11
- Build: bin/evolver-gui.exe before D-266
- Kind: broken
- Tried: Unattended real input at 1280x800 off-desktop (DPR 1.5): Design > Create Domed tank > Cancel; Evolve > Display check boxes (Sampling box, Automatic sampling box, Surface outlines); Display panel controls below the fold.
- Observed: Cancel returned `covered` with an empty `covered_by` (hit test used the window's visibleRegion, which had a hole under the dialog over the OpenGL viewport). Check boxes returned no_effect with no `clicked` signal (the click went to the widget centre, past the label). Controls below the fold returned target_not_visible.
- Expected: A user can press each of these controls.
- Workaround: none
- Session: control sweep 2026-12-11
- Status: fixed in the working tree (D-266 real-input targeting; ui-real-input 18/18 with wide check box and scroll fixtures, the check box check fails without the fix; live probe Cancel closes the dialog; stub sweep blocked 10 to 0, flagged 6 to 1)

### FIX-043: Notices: a repeated warning stacks three identical cards over the Design command dialog's OK and Cancel

- Date: 2026-12-11
- Build: bin/evolver-gui.exe (D-266 working tree), 1280x800 off-desktop test window
- Kind: covered
- Tried: control sweep (devstral, sweep-20261212-003802): Editor ribbon actions on the open datafile with an unsaved Design, then Design > Create Domed tank, then OK and Cancel.
- Observed: `Shell::syncDesignDatafile` posted "Design has unsaved changes. Open the live datafile after saving them." on each call. Warnings stay until dismissed, so three identical cards stacked bottom-right and `ui_act` returned `covered` by `notice` for `design.commandDialogOk` and `design.commandDialogCancel` (before.png in the pack).
- Expected: One notice per message; dialog buttons stay reachable.
- Workaround: Dismiss the notices.
- Session: control sweep 2026-12-11
- Triage: reproduced (sweep capture shows the three cards over the buttons; `--verify-motion` posts the same warning three times)
- Status: fixed in the working tree (`NoticeHost::post` replaces a shown card with the same kind and text; motion route check "a repeated notice shows once" passes). A single notice can still overlap a dialog placed bottom-right; not changed.

### FIX-044: ui_act real input: list and tree rows cannot be selected, so the Design template library is unreachable

- Date: 2026-12-11
- Build: evolver-gui, build-b-cards, working tree after 4425d6eb
- Kind: unusable
- Tried: File > New design from template, then `ui_act` `select` on `/QMainWindow[0]/designTemplateDialog/designTemplateList` with input real
- Observed: "object path does not name a visible interactive control"; `ui_inventory` listed only the list's scroll bars. Only the default first template (Sessile drop) could be opened.
- Expected: a tester can select any row a user can click (doc/agent/testing.md: "Use ui_snapshot and ui_describe to find the controls a user would use").
- Workaround: none
- Session: fluid-statics MCP test loop 2026-12-11
- Triage: reproduced
- Status: fixed (uncommitted, 2026-12-11). interactiveWidget includes QAbstractItemView. A real `select` finds the row by display text, opens folded tree parents, scrolls the row into view and clicks it. A missing row returns the first 20 row names. Validation: `--verify-ui-real-input` adds "a list row out of view is scrolled to and selected by a click" and passes. Ten templates (Sessile drop through Spline tank) opened by name in the test loop.

### FIX-045: results_get, design_solve, topology_get, stability_check: a design applied with the window's Apply is "not applied"

- Date: 2026-12-11
- Build: evolver-gui and evolver-mcp, build-b-cards, working tree after 4425d6eb
- Kind: broken
- Tried: attached session `gui`; Design > Apply and open Evolve on Elliptic tube, Scripts > Run generated fluid solve, then `results_get {"session":"gui"}`
- Observed: "Apply this design before requesting results", while the document strip read "Applied" and "Live model ell.generated.fe is this design"
- Expected: an attached agent can read results for the design the user applied (doc/agent/fluid-statics.md, Solve and verify).
- Workaround: call design_apply through MCP, which reloads the model
- Session: fluid-statics MCP test loop 2026-12-11
- Triage: reproduced
- Status: fixed (uncommitted, 2026-12-11). New Workspace::adoptHostApply. ShellWorkspace adopts the window's Apply under the same guard as the window's own Solve: generated study, design hash and engine generation. Validation: results_get answered on UI-applied Elliptic tube, Liquid ring, Liquid bridge between two spheres, Double bubble, Two-layer and Spline tank.

### FIX-046: Console: output stops following after Apply from Design ("↓ N new lines" without scrolling)

- Date: 2026-12-11
- Build: evolver-gui, build-b-cards, working tree after 4425d6eb
- Kind: broken
- Tried: Apply and open Evolve, then Scripts > Run generated fluid solve, without touching the console
- Observed: the console stayed on lines from early in the solve and showed "↓ 2269 new lines". The final lines never came into view.
- Expected: the console follows the tail while the reader has not scrolled back (D-252 S11)
- Workaround: click the new-lines pill
- Session: fluid-statics MCP test loop 2026-12-11
- Triage: reproduced
- Status: fixed (uncommitted, 2026-12-11). TranscriptView::followTail records the reader's own scrolling, and the output path uses it. A following view stays at the end when the range grows. Showing the console scrolls to the end if it was following. Validation: after Apply and solve on Liquid bridge between two spheres and Double bubble, the console showed the final report line and no pill. gui-unit passes.

### FIX-047: Save design: a typed suffix other than .fe or .evfd writes a file that Open design does not list

- Date: 2026-12-11
- Build: evolver-gui, build-b-cards, working tree after 4425d6eb
- Kind: broken
- Tried: Save design, file name `sessile.evdesign`
- Observed: the design was written as `sessile.evdesign`, which the Open design filter (*.fe *.evfd) hides
- Expected: the saved file takes the selected file type's suffix
- Workaround: the All files filter
- Session: fluid-statics MCP test loop 2026-12-11
- Triage: reproduced
- Status: fixed (uncommitted, 2026-12-11). Save and Save As append the selected filter's suffix and ask before replacing an existing file. Not yet exercised through the dialog after the change.

### FIX-048: Fluid results: wetted area and normal force omit the face area enclosed by a wetted wall corner

- Date: 2026-12-11
- Build: evolver-gui, build-b-cards, working tree after 4425d6eb
- Kind: broken
- Tried: templates "Liquid ring in a cylindrical tank" and "Spline tank": Apply, Run generated fluid solve, then results_get (and Results > Update report)
- Observed: Ring: the floor row "Tank / Ring liquid" reports wetted area -7.29e-06 m^2 and normal force -3.10e-04 N. Spline: "Floor / Fill" reports wetted area 0 although the fill covers the whole floor. The floor quantity is the contact-line integral of (0,0,x). It gives minus the disk inside the inner contact circle and nothing for the area out to the wall corner. For the ring that missing area is about pi R^2 = 23.4 mm^2, so the true floor area is about 16.1 mm^2. Energy omits the same constant (energy_constant 0).
- Expected: the wetted area is the area of the face under the liquid, and the normal force uses that area.
- Workaround: add the face area inside the corner by hand
- Session: fluid-statics MCP test loop 2026-12-11
- Triage: reproduced
- Status: open

### FIX-049: Save design review warns "centroid not available ... (open boundary)" on every bundled drop template

- Date: 2026-12-11
- Build: evolver-gui, build-b-cards, working tree after 4425d6eb
- Kind: unusable
- Tried: New design from template (Sessile drop, Elliptic tube, Liquid ring), then Save design
- Observed: the "Check these warnings" dialog opens for each template with only "centroid not available for <body> (open boundary)". The user guide documents this as expected for open bodies.
- Expected: documented, expected limits do not interrupt every save as warnings (at most info), so real warnings stand out
- Workaround: "Don't show this when there are only warnings"
- Session: fluid-statics MCP test loop 2026-12-11
- Triage: reproduced
- Status: open

### FIX-050: Evolve viewport: the "N facets, M edges" notice has no backdrop and is unreadable over light geometry

- Date: 2026-12-11
- Build: evolver-gui, build-b-cards, working tree after 4425d6eb
- Kind: layout
- Tried: Apply Liquid bridge between two spheres or Elliptic tube, then view Evolve
- Observed: at the top left only "ts, 0 edges" can be read, where the text runs past the grey sphere or tube wall. The camera mini-icons at the top right are just as faint.
- Expected: overlay text is readable over any scene
- Workaround: none
- Session: fluid-statics MCP test loop 2026-12-11
- Triage: unconfirmed (seen in ui_capture grabs only)
- Class: application
- S08: c3464bdc removed the count. Reproduced with the remaining warning and camera buttons. Added painted backings and checked geometry picks at both scales.
- Evidence: [Elliptic tube and cube](validation/stabilization-s08-s09/checks.txt)
- Status: Verified

### FIX-051: Study rebuild commits a partially typed convergence limit

- Date: 2026-12-12
- Build: build-c-cards and pre-C build-a-cards, Qt 6.8.3 Windows, hardware GL at DPR 1.5
- Kind: data
- Tried: Run the critical-fill route. Set maximum convergence iterations to 6000, type 7 without accepting the edit and dispatch print 3+3.
- Observed: The Study panel rebuilt from revision 3 to 6. The field lost its modified flag and the document limit became 7. Copy as JSON and convergence checks then failed.
- Expected: The modified field keeps the pending text and the document retains 6000 until the user accepts the edit.
- Workaround: Finish editing before submitting an engine command.
- Session: architecture C1 and C2, planning/gui/validation/architecture-c/checks.txt
- Triage: reproduced
- Status: open

### FIX-052: Zero-thickness vane reference fails preview checks

- Date: 2026-12-12
- Build: build-c-cards and pre-C build-a-cards with build-native engine
- Kind: display
- Tried: Run the constraint-surfaces route with fe/vanetank-zero-thickness.fe.
- Observed: The selection and clipping defaults, vane extent and patch containment checks fail on both builds. The local opacity and command checks pass.
- Expected: Verify the fixture and defaults against the intended guard and vane patches before relying on this preview.
- Workaround: none verified
- Session: architecture C1 and C2, planning/gui/validation/architecture-c/checks.txt
- Triage: reproduced
- Status: open

### FIX-053: Stop on the run pill does not stop a procedure such as fluid_solve

- Date: 2026-12-12
- Build: bin/evolver-gui.exe with the 2026-12-10 build-native engine
- Kind: engine
- Tried: Run fluid_solve from a Project 5 design and press Stop on the run pill (or the toolbar Stop) during a `go 300` stage.
- Observed: The cancel was acknowledged, but only the current counted loop ended. The REPEAT node cleared breakflag, so the procedure went on to its next stage and the run continued.
- Expected: Stop ends the whole typed command.
- Workaround: Force terminate after 10 seconds.
- Session: Claude Code, 2026-12-12
- Triage: reproduced with a protocol client against the real engine
- Status: fixed. src/evaltree.c: when a bridge Stop is consumed by a counted repetition or a loop test and the outermost command has more to do, the evaluator takes BREAKFULL (error 2073), as D-076 does for command files; the outcome stays cancelled. A typed g N or the D-046 convergence loop that ends the command still stops quietly. Checked with gui/protocol/test_real_engine.py (exit 0) and a fluid_solve Stop on research/aae518-project5/submission/p5_AR1.5_th40_plug.fe (cancelled in 0.01 s).

### FIX-054: Design Results: an explicit report or stability result is cleared at once ("Results cleared after revision")

- Date: 2026-12-12
- Build: bin/evolver-gui.exe (2026-12-12 01:36) in test mode, unattended
- Kind: broken
- Tried: Liquid bridge between two spheres and Drop on an inclined plate: Apply, Solve (or Run), then Results > Update report, then Check stability.
- Observed: The report table stayed empty and the status read "Results cleared after revision; Update report explicitly." History showed the report at revision 8 and the engine at revision 9 with no visible command. Model History dumps a hidden "History state" after any command it cannot replay (the redirected report), and Autosave dumps also advance the revision; `retireFluidResults` cleared the report on any revision change.
- Expected: A report stays until the model changes.
- Session: Claude Code, 2026-12-12 (evolver-e2)
- Repro steps: ["Open a template, save it inside the test profile and Apply.","Solve.","Results > Update report."]
- Triage: reproduced on two designs
- Status: fixed (uncommitted, 2026-12-12). `modelStateSignature` (moved public from modelhistory.cpp) is stored with the report; `retireFluidResults` keeps the report when only the revision moved and the signature is unchanged. Validation: report and stability retained on bridge2, ell, plates, rod designs in the test GUI.

### FIX-055: Design Results: Update report is disabled under a historical report, with tooltip "Explicit fluid_report() through History"

- Date: 2026-12-12
- Build: build-e2 GUI in test mode
- Kind: unusable
- Tried: After a report on one template, create, save, Apply and Solve another template, then Update report.
- Observed: ui_act refused "it is disabled: Explicit fluid_report() through History" (the enabled tooltip). The user had to find Dismiss first.
- Expected: The applied open design can report; a new report replaces the historical one (finishFluidResults already resets it).
- Session: Claude Code, 2026-12-12 (evolver-e2)
- Repro steps: ["Report on Liquid bridge between two spheres.","New design from template Liquid ring in a cylindrical tank; save, Apply, Solve.","Results > Update report."]
- Triage: reproduced
- Status: fixed (uncommitted). Update report no longer requires the absence of a historical report; the next-step note says Update report reads the open design's own results when it is applied. Validation: Elliptic tube report replaced the historical one through the UI.

### FIX-056: Design Results: a Stability row widens Value until every value scrolls out of view

- Date: 2026-12-12
- Build: build-e2 GUI in test mode
- Kind: layout
- Tried: Liquid bridge between parallel plates: Update report, Check stability.
- Observed: The Value column grew to the width of the Stability summary and its Ritz list; the table showed only Quantity, with a horizontal scroll bar.
- Expected: Values remain readable at the default dock width.
- Session: Claude Code, 2026-12-12 (evolver-e2)
- Triage: reproduced
- Status: fixed (uncommitted). ResultsTable caps section width at 3/5 of the viewport so long values wrap. Also: a non-numeric value ("unavailable") no longer gets the unit appended in the stacked layout, and dimensionless area and volume units show as 1, not 1^2 and 1^3 (fluidCentroidResults updated). Validation: rod-plate bridge capture shows wrapped Stability text beside its values.

### FIX-057: Design STUDY ribbon Stop is enabled when nothing is running

- Date: 2026-12-12
- Build: bin/evolver-gui.exe in test mode
- Kind: broken
- Tried: ui_snapshot on the STUDY ribbon of an idle applied design.
- Observed: design.ribbon_design_study_stop enabled while the Study panel's Stop was disabled.
- Expected: Both follow designFacts().running.
- Session: Claude Code, 2026-12-12 (evolver-e2)
- Triage: reproduced
- Status: fixed (uncommitted). renderDesignPanels sets the ribbon Stop with the panel Stop. Validation: idle snapshot shows disabled_reason "No solve or sweep is running."

### FIX-058: Test tooling: misleading disabled reasons, unnamed modal blocks and unreadable control values

- Date: 2026-12-12
- Build: bin/evolver-gui.exe in test mode
- Kind: wrong-doc
- Tried: Drive Save design, the Evolve toolbar and the Sweep dialog through ui_snapshot, ui_inventory, ui_act and ui_capture.
- Observed: (1) disabled_reason for evolve.stop was "Stop (Shift+F5)" and for evolve.forceTerminateAction "Force terminate (Window menu)", the tooltips. (2) After the file picker's Save, the Save review opened once the picker's loop returned, so the reply had no effect.opened, and the next press failed with a bare "window_blocked". (3) ui_inventory text was empty for combo boxes, line edits, spin boxes and item views. (4) A missed combo select listed no items, unlike list views. (5) evolve.runCountLabel value was " Run &count ". (6) ui_capture reported off_window for controls in a dock parked behind another dock tab and below a scroll area's fold.
- Expected: Agents can read what a user sees and recover from a blocking window.
- Session: Claude Code, 2026-12-12 (evolver-e2)
- Triage: reproduced
- Status: fixed (uncommitted). assisthostimpl.cpp (reasons for Stop and Force terminate, shown values in inventory, buddy label mnemonics), agentdrive.cpp (`blocked_by` on window_blocked, combo items on a miss), tools_assist.cpp (summary names the open window), uilayout.cpp (scroll-area and parked-dock exemptions; two uiLayout checks). Validation: uiLayout 10/10, assistTools 36/36, live probes in the test GUI.

### FIX-059: Stability: near-zero sliding modes on plate walls are not counted as neutral

- Date: 2026-12-12
- Build: build-e2 GUI with bin engine
- Kind: broken
- Tried: Check stability on Liquid bridge between parallel plates and Liquid bridge between a rod end and a plate.
- Observed: "Stable: no negative eigenvalues; 0 neutral; lambda_min 5.35767e-06" (plates) and 4.57212e-05 (rod), each a pair of equal Ritz values about 1e-3 of the next one: the bridge sliding along the plate. parseStability counts a value as neutral only when |lambda| <= 1e-6, an absolute threshold that depends on mesh scale.
- Expected: Rigid sliding modes on unbounded plates are reported as neutral, or the summary says the threshold is absolute.
- Session: Claude Code, 2026-12-12 (evolver-e2)
- Triage: unconfirmed (physics ruling needed before changing the classification)
- Status: open

### FIX-060: Applying a second design ends the engine with exit 3 (ghost study generated on the GUI thread during the load)

- Date: 2026-12-12
- Build: build-e2 GUI (working tree) with bin/evolver-engine.exe, test mode, unattended
- Kind: crash
- Tried: Liquid bridge between a rod end and a plate: Apply, Solve, Update report, Check stability. Then New design from template Two-layer liquid in a box tank, save inside the profile and Apply and open Evolve.
- Observed: History showed the `load` as "Command interrupted"; the status bar read "FAILED: engine exit 3; unfinished requests abandoned" and the agent relay later lost the session. Reproduced three times, also with no MCP calls during the load. The same commands in the CLI and over a scripted protocol client did not fail. A temporary stall probe showed one `engine stateChanged` call taking 4.1 s, all of it `refreshDesignGhosts` running `Fluid::generate(design)` for the newly loaded design. The engine's writer has a 2 s deadline for a frame that cannot progress (planning/gui/protocol.md, Deadlines); the GUI reads the socket on its main thread, so the stall failed the bridge and `bridge_input` exited with code 3.
- Expected: Applying a design never ends the engine.
- Session: Claude Code, 2026-12-12 (evolver-e2)
- Repro steps: ["Apply and solve Liquid bridge between a rod end and a plate.","Check stability.","New design from template Two-layer liquid in a box tank; save; Apply and open Evolve."]
- Triage: reproduced (3 of 3)
- Status: fixed (uncommitted). refreshDesignGhosts defers the generation while the engine is busy or not ready (`ghostGeneratePending`); updateWorkflow runs it once the engine is idle, then refreshes the Results buttons. Validation: the same sequence loads Two-layer (2 bodies, 3084 facets) and the 4.4 s generation now runs after command_finished. Remaining risk: any other GUI-thread stall of 2 s or more while the engine streams can end the engine the same way; reading the socket off the GUI thread would remove the class.

### FIX-061: Restart engine ends the attached MCP session with no message

- Date: 2026-12-12
- Build: build-e2 GUI and relay, test mode
- Kind: unusable
- Tried: ui_act on evolve.restartEngineAction from an attached relay.
- Observed: The relay exited (code 2) and the client saw a closed stream with nothing on stderr. Shell::attachEngine resets the AutomationRuntime for every new engine, which aborts the peer socket and publishes a new discovery record.
- Expected: The client learns why the session ended, or the session survives an engine restart.
- Session: Claude Code, 2026-12-12 (evolver-e2)
- Triage: reproduced
- Previous status: partly fixed (uncommitted). gui/mcp/relay.cpp prints "The window closed the attached session: Automation stopped or the engine was replaced. Attach again to continue." before exiting. Keeping the session across an engine restart needs a decision (sessions hold the engine).
- Class: application
- 2026-12-15: Verified c3464bdc relay exit 2 with replacement cause and attach-again advice on stderr, fresh consent, print 73 and Revoke. Automatic reconnection still requires a session lifetime decision.
- Evidence: main 75933a6e plus local changes, [S03 through S05](validation/stabilization-s03-s05/checks.txt).
- 2026-12-16 [Follow-up](validation/stabilization-finish/checks.txt) merged at 2a81d194. The relay explains replacement and exits 2. The same client name must obtain fresh consent before print 73. S03 requires explicit reattachment. Automatic reconnection remains outside this fix.
- Status: Closed

### FIX-062: Design Results buttons stay disabled after History's hidden state dump; fluid-results route fails

- Date: 2026-12-12
- Build: build-c-cards and build-e2 (both fail before the fix)
- Kind: broken
- Tried: regressions.ps1 -Routes fluid-results and visual-fixes.
- Observed: fluid-results FAIL 180/200 ("fluidResultsUpdate production control enabled" for sessile, pendant, inclined, bridge) on the peer build and on this one; visual-fixes VF-9 and VF-14 failed intermittently. After a solve, Model History dispatches a hidden "History state" dump; the Results panel was built while that dump ran and its buttons were never re-evaluated.
- Expected: Update report becomes available as soon as the engine is idle.
- Session: Claude Code, 2026-12-12 (evolver-e2)
- Triage: reproduced on two builds
- Status: fixed (uncommitted). `Shell::fluidReportReady` and `refreshFluidResultsButtons` (called from updateWorkflow) re-enable Update report, Check stability and Virtual work with their tooltips. verify_fluidresults waits for a control to enable before clicking; verify_visualfixes `settle` waits for History's dump. Validation: fluid-results 206/206, visual-fixes 511/511.

### FIX-063: results_get on a film design sends fluid_report anyway and leaves a syntax error in History

- Date: 2026-12-12
- Build: bin/evolver-gui.exe (build-e2), test mode
- Kind: broken
- Tried: Apply and solve the Catenoid film template, then results_get on session gui.
- Observed: The tool dispatched `{ fluid_report(); } >>> ...`; the engine answered "syntax error", History recorded an error and the error banner stayed over the next design. The Results panel already refuses ("The loaded model defines no fluid_report").
- Expected: results_get refuses before dispatching.
- Session: Claude Code, 2026-12-12 (evolver-e2)
- Triage: reproduced
- Status: fixed (uncommitted). tools_study.cpp refuses when the applied study has no fluid body. Validation: the live catenoid call returns the refusal and History has no report command.

### FIX-064: Cylindrical tank fill with a wetting angle tangles its contact line and reports wrong values silently

- Date: 2026-12-12
- Build: bin/evolver-gui.exe (build-e2), test mode
- Kind: broken
- Tried: New design; Create Cylindrical tank (radius 0.5, height 2); Fill tank 0.8; contact angle 30; gravity direction (0.5, 0, -1), Bond 3; Save, Apply, Solve, Update report.
- Observed: Contact length 10.85 for a 3.14 circumference, angle min 0.0001 and max 94 for a 30 degree input, crumpled rim in the viewport. The CLI reproduced it from the saved datafile; at 90 degrees the line stayed clean. Two causes: the tank wall was not CONVEX, so contact-line vertices bunched to exploit chord gaps and the line wound around the wall; and the dimensionless design kept water tension 72.75 while the Bond number multiplied gravity directly (effective Bond 3/72.75).
- Expected: A stable meniscus with the input contact angle and the typed Bond number (doc/energies.htm, gap energy; D-186).
- Session: Claude Code, 2026-12-12 (desktop MCP test pass)
- Triage: reproduced
- Status: fixed (uncommitted, D-270). A direct dimensionless Bond number is scaled by the liquid tension; new Cylindrical and Domed tanks start CONVEX; CONVEX curved walls evolve at gap constant 4 and report at 1; Checks warns on a non-CONVEX tank wall. Validation: same UI steps give contact length 3.148, edges at most 0.017, measured angle 30.5 to 32.4 degrees, no guard warning.

### FIX-065: ui_act real set inside a dialog presses Return and closes it

- Date: 2026-12-12
- Build: bin/evolver-gui.exe (build-e2), test mode
- Kind: unusable
- Tried: Create Cylindrical tank, then real `set` on design.commandField_height.
- Observed: The value was typed and Return accepted the command dialog, so the next field and OK reported "not on screen; it is in Design".
- Expected: Each field can be set before OK.
- Session: Claude Code, 2026-12-12 (desktop MCP test pass)
- Triage: reproduced
- Status: fixed (uncommitted). agentdrive.cpp commits a field in a QDialog or the Design command dialog with Tab. Validation: height then radius then OK created the tank.

### FIX-066: Test tooling gaps: ribbon tabs unbound, open modal invisible to ui_snapshot, engine_command text hides output

- Date: 2026-12-12
- Build: bin/evolver-gui.exe (build-e2), test mode
- Kind: unusable
- Tried: ui_act select on design.ribbonTabs; ui_snapshot while Save's review dialog was open; engine_command `print ...`.
- Observed: "design.ribbonTabs has no catalog act binding"; ui_snapshot listed main-window controls with no hint of /QMainWindow[0]/saveReview; engine_command's text item said only "Command completed" (stdout only in structuredContent).
- Expected: Controls a user clicks are operable; the snapshot names what holds the input; printed output is readable.
- Session: Claude Code, 2026-12-12 (desktop MCP test pass)
- Triage: reproduced
- Status: fixed (uncommitted, catalog 1.53.0). ribbonTabs act select; ui_snapshot adds `open_window` with its buttons and names it in the summary; engine_command's summary appends up to 2000 characters of stdout. Validation: live calls in the test GUI.

### FIX-067: Results wording after Apply and duplicate wall row names

- Date: 2026-12-12
- Build: bin/evolver-gui.exe (build-e2), test mode
- Kind: layout
- Tried: Apply and Solve a tank fill, open Results.
- Observed: Status read "Design changed; Apply and Update report explicitly." while the strip said Applied; the tank's flat and curved faces both appeared as "Cylindrical tank 1 / Cylindrical tank 1 fill".
- Expected: Status names the next step; rows are distinguishable.
- Session: Claude Code, 2026-12-12 (desktop MCP test pass)
- Triage: reproduced
- Status: fixed (uncommitted). An applied design shows "This design is applied. Update report reads the engine's current results."; rows read "(face 1, flat)" and "(face 2, curved)". Validation: results_get rows in the test GUI.

### FIX-068: Fluid setup, Results and save review controls are uncatalogued

- Date: 2026-12-12
- Build: bin/evolver-gui.exe (build-e2), test mode
- Kind: uncatalogued
- Tried: ui_snapshot with the Fluid setup and Results docks open, and with the save review dialog open.
- Observed: Only the dock ids appear; contact angle, gravity, Bond, fill fields, Update report and saveReview buttons are reachable only by inventory path. The Fill tank dialog also exposes only `height` (catalog label "Height"), not its tank, fluid and fraction fields.
- Expected: Visible interactive controls have help catalog entries (gui/mcp/AGENTS.md).
- Session: Claude Code, 2026-12-12 (desktop MCP test pass)
- Triage: reproduced
- Status: open

### FIX-069: CAD convert viewport picks select nothing

- 2026-12-16 [S13 replay](validation/stabilization-s13/checks.txt) reproduced the dish, list and two Ctrl-pick failures in both parent and scale-2 child. 46/51 overall. Architecture R2 retains ownership.

- Date: 2026-12-12
- Build: build-e (architecture E, no OCCT) and pre-E build-d/checked, Qt 6.8.3 Windows, hardware GL
- Kind: broken
- Tried: Run the cad-convert route serially with -Retry 0.
- Observed: "a viewport pick on the dish selects it alone", "the list follows the viewport: Cylinder 1", both Ctrl-pick checks and the QT_SCALE_FACTOR 2 child run fail. The other 46 checks pass. Both builds fail the same five checks.
- Expected: A viewport pick on a recognised face selects it and the face list follows (D-259).
- Seen again: 2026-12-15 build-h1 with OCCT, [46/51 at S04](validation/stabilization-s03-s05/checks.txt). Same picks fail at both scales. Architecture R2 owns this issue.
- Session: architecture E1-E4, planning/gui/validation/architecture-e/checks.txt
- Triage: reproduced
- Status: open

### FIX-070: regression route `qa-pairwise`: engine-exited cases cannot restart the engine, and the full run exceeds 30 minutes

- Date: 2026-12-12
- Build: build-r (architecture R, OCCT on) and pre-R build-e, Qt 6.8.3 Windows, hardware GL, engine bin/evolver-engine.exe
- Kind: broken
- Tried: `regressions.ps1 -Build build-r -Routes qa-pairwise -Retry 0`, then `QA_PAIRWISE_CASES=PW-file-005,PW-evolve-005,PW-docks-050,PW-docks-051,PW-view-030` on build-r and build-e.
- Observed: the full run reached 196 of 262 cases in 30 minutes and was killed by the runner's default timeout. 39 of the 196 failed, almost all with "FAIL engine restart failed" after an engine-exited case (`restartIfGone`, gui/verify_qapairwise.cpp). In the five-case subset, PW-file-005, PW-evolve-005 and PW-docks-051 fail the same way on both builds; PW-view-030 and PW-docks-050 pass. This is a different failure from the 23 Theme > Light cases in FIX-015.
- Expected: Restart engine after an engine-exited case reaches a ready or file-name prompt within 30 s, and the whole route finishes within the runner timeout.
- Session: architecture R1-R2, planning/gui/validation/architecture-r/checks.txt
- Triage: reproduced on base and candidate
- Status: open

### FIX-071: regression route `files`: "a Unicode workspace path commits" fails intermittently under parallel load

- Date: 2026-12-12
- Build: build-r (architecture R, OCCT on)
- Kind: broken
- Tried: `regressions.ps1 -Build build-r -Retry 0 -Parallel 3` with 20 other routes, then `-Routes files` alone three times.
- Observed: 104/105 in the parallel batch: `Shell::saveWorkspace` on `save-λ.evw` returned false right after the deliberate short-write check left that file in place. Three serial runs passed 105/105. The pre-R build passed in its own two-route batch. The route logs no reason for the refusal.
- Expected: The commit succeeds every time (A4 atomic replacement), or the route logs why it was refused.
- Session: architecture R1-R2, planning/gui/validation/architecture-r/checks.txt
- Triage: intermittent, 1 of 4 runs
- Status: open

### FIX-072: regression route `channel-authoring`: blob placement, Solve and Update report fail; the route was outside the matrix

- Date: 2026-12-12
- Build: build-r (architecture R, OCCT on) and pre-R build-e
- Kind: broken
- Tried: `regressions.ps1 -Routes channel-authoring -Retry 0` on both builds. The route was not in regression-routes.txt until review R1 added it.
- Observed: both builds 114/120 with the same six failures: "seed preview for blob" (empty), "only the bridge may be refused on this AR 2 ellipse (blob)", "blob placed", "Solve returns to a ready boundary", "control fluidResultsUpdate visible and enabled", "Update report shows Interface shape". The route log reads "A blob needs a centre and a radius: click the wall" after the single wall click (gui/fluid/placefluid.cpp:98). The route passed when checkpoint B was approved on 2026-11-03.
- Expected: The checkpoint B journey passes as approved (gui/verify_channelui.cpp, Task 40), or the route follows the current blob placement gesture.
- Session: architecture R1-R2, planning/gui/validation/architecture-r/checks.txt
- Triage: reproduced on base and candidate
- Status: open

### FIX-073: History startup cleanup can remove another live window’s saved states

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Traced ModelHistory construction, ensureFolder and reset in gui/modelhistory.cpp.
- Observed: The constructor recursively removes every directory under the shared temp root older than two days. It checks neither ownership nor a live lock. Test profiles also enter this sweep.
- Expected: Only expired, positively owned, inactive History storage is eligible. Test profiles stay isolated (D-263, D-265 precedent, D-269).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: H1
- Triage: confirmed by source trace; fixed with unit and route evidence
- Status: fixed in working tree 2026-12-13, uncommitted. See [H1 checks](validation/architecture-h1/checks.txt).

### FIX-074: Restart can remove its own History dump before launching the engine

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Followed the Redo assertion in gui/verify_modelhistory.cpp:176 through the restart action and Shell::replaceEngine.
- Observed: The loaded path can be an anchor. attachEngine resets History and retires the dump before the new process opens that path.
- Expected: Keep the requested source alive through the replacement load, and report failure without losing the last usable copy (D-269, D-272).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: H2
- Triage: reproduced in model-history after Redo. The verified input disappeared during attach.
- Status: fixed in working tree 2026-12-13, uncommitted. See [H2 checks](validation/architecture-h2/checks.txt).

### FIX-075: History skips a compound edit and can repeat a parameter callback

- Date: 2026-12-13
- Build: source 36138779, [native engine probes](validation/architecture-2026-12-13/checks.txt)
- Kind: broken
- Tried: Ran the scale_limit and on_assign_call engine probes in the review evidence. Compared the results with ModelHistory::completed and replayCommand.
- Observed: The compound print changed the limit from 1 to 0.123 with equal comparison fields. An assignment after reload ran the procedure again with equal final fields. GUI classification inspected only.
- Expected: Record compound effects and avoid automatic repetition of model procedures (D-268, D-269).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: H3
- Triage: confirmed. The real-window test now restores the compound limit and counts one callback across assignment, Undo and Redo.
- Status: fixed in working tree 2026-12-14, uncommitted. See [H3 checks](validation/architecture-h3/checks.txt).

### FIX-076: History script can execute temporary or reused inputs

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Traced Restore state, ProgramRunner::dispatchRun, recordHistory and CommandHistory::script.
- Observed: A READY_MAIN restore can emit load of a temporary dump whose writer was excluded. Program runs reuse one temporary program.cmd, so two read rows can refer to the last bytes and neither survives exit.
- Expected: Provide durable inputs for executable replay, or explain where faithful replay ends (D-271).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: H4
- Triage: confirmed. After GUI exit the CLI reads two distinct companions and stops before the private restore and branch.
- Status: fixed in working tree 2026-12-14, uncommitted (D-277). See [H4 checks](validation/architecture-h4/checks.txt).

### FIX-077: History double-click can answer an active interpreter prompt

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Compared makeHistoryList double-click, Run again, dispatchInput and Engine::submit.
- Observed: Double-click passes stored text directly to dispatch. Engine uses any pending input context as a reply. The menu’s ready check is absent on this path.
- Expected: Require explicit matching prompt intent, keeping normal rerun at READY_MAIN (D-031, D-032).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: I1
- Triage: History handlers and the shared dispatcher guard input in the working tree.
  [I1 checks](validation/architecture-i1/checks.txt). Accepted rows and transport
  settlement verified in the working tree. Tutorial still fails on FIX-039.
- Status: open

### FIX-078: Editor can mark a failed script applied and continue to a procedure

- Date: 2026-12-13
- Build: source 36138779, [native engine probes](validation/architecture-2026-12-13/checks.txt)
- Kind: broken
- Tried: Ran the bad.cmd engine probe and traced EditorWorkspace::finishPending.
- Observed: The failed read returned error at READY_MAIN with the model present. scriptPending alone satisfies loaded, and thenRun can proceed without checking the command outcome. GUI sequence inspected only.
- Expected: Only a matching successful read or load can update applied identity and release the continuation (D-238, D-244).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: I2
- Triage: Fixed in the working tree. Editor reads follow their own terminal
  callback and Apply checks the load record or fresh session. The real engine
  rejected the broken read without a second procedure call. See
  [I2 checks](validation/architecture-i2/checks.txt).
- Status: open

### FIX-079: Interrupted Design Solve can leave ProgramRunner running across restart

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Traced Shell status and attachEngine, ProgramRunner::commandFinished and runPending.
- Observed: The interrupted History record settles outside the runner’s normal completion path. The runner retains its pending outcome and rejects later runs. A new session cannot satisfy the old completion guard.
- Expected: Settle the interrupted run once on loss or replacement and retire queued pre-run work (D-272).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: I3
- Triage: unconfirmed
- Status: open

### FIX-080: Checkpoint completion can use evidence unrelated to its dump or load

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Compared beginCheckpoint, pumpCheckpoint, pumpRestore and the Engine diagnostic cap.
- Observed: A full 512-entry buffer cannot increase in size. A trailing warning can also mask an error. Restore uses generation movement and reopens a manifest without checking validity at settlement. Neither relies on the exact execution outcome.
- Expected: Bind checkpoint and restore to their successful execution, pinned pair and correct engine (D-060, D-265, D-267).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: I4
- Triage: unconfirmed
- Status: open

### FIX-081: A later save can overwrite external edits or an unrelated generated file

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Traced EditorWorkspace::checkDisk/saveAs and Shell::saveDesign/previewDesignStudy.
- Observed: Declining reload consumes the observed timestamp. Save has no final comparison to the editing baseline. Design Apply accepts an existing plain datafile at a derived .generated.fe path by kind.
- Expected: Require fresh conflict handling for a changed document or unowned generated target while preserving Save As (D-238, D-244).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: F1
- Triage: unconfirmed
- Status: open

### FIX-082: Project Replace and Rename can apply preview offsets to changed files

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Traced replaceInProject, replaceInBytes, applyRenamePlan and Ide::applyEdits.
- Observed: Offsets are checked for range and overlap against current content. A same-length change after preview can leave valid offsets over different text. Files are committed sequentially.
- Expected: Preflight every participating document version and report exactly which edits committed (D-238).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: F2
- Triage: unconfirmed
- Status: open

### FIX-083: Results can stay current across a change outside the History comparison fields

- Date: 2026-12-13
- Build: source 36138779, [native engine probes](validation/architecture-2026-12-13/checks.txt)
- Kind: broken
- Tried: Traced retireFluidResults and modelStateSignature, then ran the scale_limit engine probe.
- Observed: An equal projection promotes the report to a new revision for any command. Quantities, solver state and freshness flags are absent from that projection. The probe establishes a collision, not a measured wrong physical result.
- Expected: Only carry results over a proven compatible transition, with explicit provenance and stale handling (D-269, FIX-054).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: N1
- Triage: unconfirmed
- Status: open

### FIX-084: An unrelated state notification can clear the Inspector’s pending page identity

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Compared applyElementPage with Engine::queryState, queryElements and src/bridge.c query refusal.
- Observed: The ready-without-new-page branch resets elementQueryRequest without matching stateRequest. A subsequent requested page can be treated as foreign. No dedicated desktop page timeout was found.
- Expected: Only a matching response, explicit invalidation, refusal or deadline retires the read (D-272).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: T1
- Triage: unconfirmed
- Status: open

### FIX-085: Editor can mark a lossy legacy save clean

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Traced ide/documentstate.cpp:85-110 and ide/editorworkspace.cpp:775-793 with an unrepresentable edit.
- Observed: Encoding errors go unchecked. The saved hash can agree with the lossy output while the buffer still shows the original edit.
- Expected: Block lossy writes before commit and offer an explicit encoding choice (D-238).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: F3
- Triage: unconfirmed
- Status: open

### FIX-086: CAD Save As can copy a different reference or lose the destination

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Traced cad/cadshell.cpp:219-240 and fluid/designpanel.cpp:980 with two loaded caches sharing a basename.
- Observed: Lookup uses the basename and removes the destination before copying. A failed copy can leave a clean design with no usable reference.
- Expected: Resolve the document's own reference, stage it safely and report incomplete saves (D-259).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: F4
- Triage: unconfirmed
- Status: open

### FIX-087: Dimensionless pair tension depends on the first liquid

- Date: 2026-12-13
- Build: bin/evolver-mcp.exe 0dfa4989, engine 2ed5c5bb, CLI f72dd92e, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Ran probe 2 on 10-two-layer with pair tension 50 and three first-liquid tensions.
- Observed: The CLI read 0.6872852233676976, 50 and 0.5 for inputs 72.75, 1 and 100. fluid/generator.cpp:1355 divides by the first liquid tension.
- Expected: Keep the pair at 50 with dimensionless reference tension 1 (D-186, D-270).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: N3
- Triage: reproduced
- Status: open

### FIX-088: Spline tank report fails on a rounding difference

- Date: 2026-12-13
- Build: bin/evolver-mcp.exe 0dfa4989, engine 2ed5c5bb, CLI f72dd92e, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Applied 13-spline-tank and requested full results twice without solving in probe 3.
- Observed: Both reads rejected the report. Mean angle 82.030389605678678 exceeded the maximum 82.030389605678636 by three floating-point steps at fluid/report.cpp:102.
- Expected: Accept demonstrated rounding noise while rejecting genuinely inconsistent bounds.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: N4
- Triage: reproduced
- Status: open

### FIX-089: Generate and Results use the same Bond key for different quantities

- Date: 2026-12-13
- Build: bin/evolver-mcp.exe 0dfa4989, engine 2ed5c5bb, CLI f72dd92e, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Ran probe 1 with 01-sessile-drop, dimensionless tension 72.75 and input Bond number 0.3.
- Observed: bond.Water reports 21.79867558 in Generate and 0.2996381523 in Results.
- Expected: Distinguish the gravity coefficient and signed density-adjusted Bond number while preserving compatibility (D-270).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: N3
- Triage: reproduced
- Status: open

### FIX-090: Cached solve returns superseded replay status

- Date: 2026-12-13
- Build: bin/evolver-mcp.exe 0dfa4989, engine 2ed5c5bb, CLI f72dd92e, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Ran probe 4, verified the run with replay_cli and repeated the solve.
- Observed: The same run returned not_run on a cache hit while status and ledger recorded pass.
- Expected: Return the applicable current replay evidence for the same immutable run (D-215).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: N5
- Triage: reproduced
- Status: open

### FIX-091: A stale picture can identify a different facet after a failed command

- Date: 2026-12-13
- Build: source 36138779, engine 2ed5c5bb, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Submitted refinement and a syntax error together on cube with autodisplay on. Traced inspector.cpp:250-301 and ideshell.cpp:97.
- Observed: Engine changed 24 facets to 96 without geometry. ID 1342177280 remained valid with a changed corner. Qt pick handling lacks a demonstrated picture revision check. No click tested.
- Expected: Require current geometry or proven correspondence before using a pick (D-011, D-204, D-272).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: T4
- Triage: unconfirmed
- Status: open

### FIX-092: Exit consent can outlive the edits it covered

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Traced session.cpp:86-133 and shell.cpp:1615 through delayed engine termination.
- Observed: A boolean carries discard consent across the wait without checking for newer edits at termination.
- Expected: Revalidate the set and versions of dirty documents before closing.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: I5
- Triage: unconfirmed
- Status: open

### FIX-093: Package self-test can overwrite fixed names in Documents

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Inspected verify_package.cpp:93-99,153-157 without running the package.
- Observed: The write probe and Unicode dump use predictable names under Documents/Surface Evolver and cleanup can remove existing files.
- Expected: Create exclusive test paths and remove only owned files. Test with sentinels in a disposable profile.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: R0
- Triage: unconfirmed
- Status: open

### FIX-094: Test mode may write ordinary native math preferences

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Compared test and verify paths in ide/editorworkspace.cpp:2182-2198.
- Observed: The explicit organization and application QSettings constructor can reach the normal native store during test mode. Verify skips this path.
- Expected: Resolve the isolated store before constructing preferences and check the native store remains unchanged (D-263, D-273).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: S5
- Triage: unconfirmed
- Status: open

### FIX-095: Recursive project searches can silently omit rename targets

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Traced ide/editorworkspace.cpp:1951-1977,2044-2055 with more than 2000 matches.
- Observed: Enumeration caps paths across patterns before deduplication. Rename consumes the partial script set without a completeness signal.
- Expected: Identify skipped paths and require a complete or explicitly scoped preview before mutation.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: F2
- Triage: unconfirmed
- Status: open

### FIX-096: Reusing a regression output path can erase prior evidence

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Inspected validation/regressions.ps1:112-119 without reusing an output directory.
- Observed: An existing route tree under Out is deleted recursively without proving ownership.
- Expected: Reserve an exclusive attempt directory and preserve earlier runs and foreign sentinels.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: R0
- Triage: unconfirmed
- Status: open

### FIX-097: regression routes `visual-styles` and `motion` fail on the settings-overhaul base

- Date: 2026-12-13
- Build: build-settings (settings-overhaul Task 9) and bin/evolver-gui.exe from Task 8 (de073855)
- Kind: broken
- Tried: `regressions.ps1 -Routes visual-styles,motion` on both builds (build-settings/routes-task9 and routes-task9-base, not committed).
- Observed: both builds give the same failures. visual-styles: 30 checks "(d) QToolButton '<unnamed>' (Undo) gap 7.3 px, group offset 4.3 px" in light and dark (Evolve stability pages, show_expr dialog, tutorial player); "(e) Design ribbon pixel-identical ... (no baseline for this platform and scale)" for design-ribbon dark and light @1.5; "show_expr facet where id <= 6 dispatched through production form"; "98304 facet model prepared"; "98304 displayed". motion 43/47: the two rail-edge checks (FIX-039) and "busy line shows after 300 ms for a long command (at 2 ms)".
- Expected: Both routes pass, or their checks follow the current Undo button layout and busy-line timing.
- Session: settings-overhaul relay session 6
- Triage: reproduced on base and candidate
- Status: open

### FIX-098: regression route `ide-editor`: ribbon folding checks fail at 1600 px

- Date: 2026-12-13
- Build: `evolver-gui.exe` of D-275 Task 10 (c5de51ad, in `bin/`) and of Task 11 (build-settings); same result
- Kind: broken
- Tried: `regressions.ps1 -Build build-base -Routes ide-editor -Minimized` and the same with `-Build build-settings`
- Observed: 83 of 85 checks pass on both builds. "FAIL no Editor ribbon group folds at 1600 px" and "FAIL the folded groups expand again at 1600 px"
- Expected: every check passes (`gui/verify_ideeditor.cpp`)
- Workaround: none; compare the failure list against this entry
- Session: D-275 Task 11
- Class: harness
- 2026-12-15 S06: Minimized startup omitted the runner geometry. Both wide assertions measured 1280 px. The route now requests and checks 1600, 1024 and 1600 px and operates Minimap twice from folded View. No production layout change.
- Evidence: [S06 and S07](validation/stabilization-s06-s07/checks.txt).
- Status: Verified

### FIX-099: regression route `evolution`: optimize, ribiere and History checks fail on the settings-overhaul base

- Date: 2026-12-13
- Build: `evolver-gui.exe` of the Phase 2 gate (afb3d42d, in `bin/`) and of D-275 Task 12 (build-settings); same result
- Kind: broken
- Tried: `regressions.ps1 -Build build-base -Routes evolution -Minimized` and the same with `-Build build-settings`
- Observed: 92 checks pass and 5 fail on both builds: "it sent `optimize off`", "it sent `optimize 1`", "clicking the box sent `ribiere off` and the engine agrees", "History records the exact command and the engine's own outcome", "and the Stop request itself is recorded"
- Expected: every check passes (`gui/verify_evolution.cpp`)
- Seen again: 2026-12-15, build-h1, [workflow integration](validation/development-workflow/checks.txt), identical five failures.
- Workaround: none; compare the failure list against this entry
- Session: D-275 Task 12 (relay session 13)
- Class: stale-expectation
- 2026-12-15: Hidden D-269 dumps displaced the visible receipt. Verify one visible action against its own command and outcome plus a separate Stop request. Both routes passed twice after also correcting the toggle count.
- Evidence: main 75933a6e plus local changes, [S03 through S05](validation/stabilization-s03-s05/checks.txt).
- Status: Verified

### FIX-100: regression route `motion`: workspace, rail, drawer and underline transition checks fail on the settings-overhaul base

- Date: 2026-12-13
- Build: `evolver-gui.exe` of D-275 Task 21 (64afbe89, in `bin/`) and of Task 22 (build-settings); same failures
- Kind: broken
- Tried: `regressions.ps1 -Build <base> -Routes motion -Minimized` against both builds
- Observed: 10 checks fail on both: "workspace pill travels on a switch", "workspace page crossfade overlay shown", "workspace crossfade runs its full 200 ms once started (0 ms)", the three "a second click mid-transition" checks, "rail edge travels on a panel change", "drawer line travels on a pane change", "Design task underline rests within 300 ms", "a changed published energy switches to the published text and flashes". "busy line shows after 300 ms for a long command" failed once on the Task 22 build only (timing, at 3 ms)
- Expected: every check passes (`gui/verify_motion.cpp`)
- Workaround: none; compare the failure list against this entry
- Session: D-275 Task 22 (relay session 22)
- Status: open

### FIX-101: regression route `settings`: page popover checks are timing-sensitive when the route window is not minimized

- Date: 2026-12-14
- Build: `evolver-gui.exe` of D-275 Task 25 (build-settings)
- Kind: flaky
- Tried: `regressions.ps1 -Build build-settings -Routes settings` (Normal window at -4000,-4000) twice, and with `-Minimized` three times
- Observed: minimized, 123/123 pass every time. In a Normal off-desktop window, Task 23 popover checks fail and the failing set changes from run to run: once "All settings › opens the Settings window at Solver"; after its waits were made predicate-based, "gear displayPanel opens 0 rows" and "gear evolution opens 0 rows". The gear popover seems to close or not open within the route's short waits when the window can take activation. The usability route shows the reverse: minimized it fails 6 keyboard checks ("main window active for keyboard input" and the shortcut checks after it); Normal it passes 70/70
- Expected: the settings route passes in both window modes (`gui/verify_settings.cpp`, Task 23 section)
- Workaround: run the settings route with `-Minimized` and the usability route without it
- Session: D-275 Task 25 (relay session 25)
- Class: intermittent
- 2026-12-15 S07: Three fresh normal and three minimized runs each passed 173/173 on main with focus and visibility diagnostics. All four pages and the Solver link worked on first attempts. No timing change or proven cause. Retain for recurrence.
- Evidence: [S06 and S07](validation/stabilization-s06-s07/checks.txt).
- 2026-12-16 [S13 settings](validation/stabilization-s13/checks.txt) passed 172/172 normal and minimized. All 18 focus samples showed the popover. Cause still unknown.
- 2026-12-16 [Timing follow-up](validation/stabilization-timing/checks.txt) passed 172/172 in each of six fresh windows. Shell activation changed between Display and Evolution in all three normal runs. All 54 samples retained the expected popup and focus. Keep open.
- 2026-12-16 [Event traces](validation/stabilization-events/checks.txt) Six windows passed 172/172 with 54 matching popup samples, all with inactive shell. Still open.
- 2026-12-16 [Follow-up](validation/stabilization-finish/checks.txt) merged at 2a81d194. Synchronized native window transitions before gear clicks. All six first-attempt windows passed 173/173 with exact instance and page checks at both samples. Historical cause unconfirmed. Reopen on recurrence.
- Status: Closed

### FIX-102: History refuses every Undo on models whose snapshot detail is truncated

- Date: 2026-12-14
- Build: `evolver-gui.exe` of checkpoint 5c2e40e9 (build-h1)
- Kind: broken feature
- Tried: Undo or a History menu state on a model with many parameters, quantities or symbols
- Observed: toast "History paused. The engine omitted model details needed to check this state." on every restore. The H-card guard read the engine's global `detail_truncated`, which `src/bridge.c` sets when any list overflows the 2048-token snapshot budget, including symbols and quantities that the History signature never uses. About 34 parameters plus 6 quantities on cube.fe already trip it
- Expected: History refuses only when the bodies or parameters it compares are incomplete
- Fix: `gui/modelhistory.cpp` `signature()` marks the signature truncated only when `bodies_listed` or `parameters_listed` differs from `counts`. Verified with `--verify-model-history` on fe/cube.fe and on cube.fe with 34 parameters and 6 quantities (planning/gui/validation/history-truncation-2026-12-14), all checks pass; unit suite 13964 passed
- Class: data-integrity
- S09: Local code matches architecture a78bd330. Verified complete and incomplete parameters in both route starts. Integrated on main at d565cf32 with modelhistory.cpp blob 84254743.
- Evidence: [History budget tests](validation/stabilization-s08-s09/checks.txt)
- Status: Closed

### FIX-103: display route fails the exact edge visibility command assertion

- Date: 2026-12-15
- Build: build-h1 GUI F6911817B658, bin engine 2ED5C5BBC3FD
- Kind: verifier reads a later saved state
- Class: harness
- Origin: unknown
- Tried: `tools/regression/check.ps1 -Build build-h1 -Profile Integration`
- Observed: display 80/81. Both edge visibility changes took effect. The check of `shell.lastDispatched` after the second change failed.
- Expected: verify_display.cpp expects `show_trans "e"`. Trace intervening commands and the actual submission before changing either dispatch or the check.
- Workaround: none for the check
- Session: [development workflow validation](validation/development-workflow/checks.txt)
- Card: S12
- Triage: reproduced
- Status: Verified
- Verification: Both display.edges calls submit exactly `show_trans "e"`. History then saves a state. The verifier records each submission before processing other requests and checks both renderer states and a later print. [S12 evidence](validation/stabilization-s12/checks.txt)

### FIX-104: In-session regression wrapper loses the digest function

- Date: 2026-12-15
- Build: main 75933a6e plus local workflow scripts, Windows PowerShell 5.1
- Class: harness
- Origin: feature
- Tried: In an existing PowerShell session run `tools/regression/check.ps1 -Build build-h1 -Routes automation`.
- Observed: GetNewClosure could not resolve script-local Get-FileDigest when recording a result. Launching with powershell -File masked this.
- Expected: Every completed attempt has a digest and journal entry in either invocation.
- Card: Regression tooling
- Evidence: [In-session fixture and real windows](validation/stabilization-s01-s02/checks.txt)
- Status: Verified

### FIX-105: Elliptic tube drag and typed rotation differ in translation

- Date: 2026-12-15
- Build: main 75933a6e with local changes, build-h1
- Class: stale-expectation
- Origin: existing
- Tried: Run `--verify-viewport` with gui/fluid/templates/17-elliptic-tube.fe at DPR 1.5 and 2.25.
- Observed: Off-model 12 px drag and its subsequent sync differ from typed r by 0.00833447 in translation before and after S08. Cube passes.
- Expected: Determine whether the bounds centre used by navigation matches the engine rotation pivot on this model before applying the cube equivalence criterion.
- Card: S12
- Evidence: [S08 camera comparisons](validation/stabilization-s08-s09/checks.txt)
- Diagnosis: VP2.3 keeps the bounds centre fixed on a miss. Typed r rotates around the view origin. The measured q-Rq translation accounts for the full difference.
- Verification: [S12 controls](validation/stabilization-s12/checks.txt) compare preview and sync with the pivot-adjusted typed matrix at 1e-9. Elliptic and cube passed at both scales, with picked orbit and cursor zoom controls.
- Status: Verified | Local 75933a6e plus edits

### FIX-106: Workspace visual check misses keyboard focus on Apply and open Evolve

- Date: 2026-12-15
- Build: main 75933a6e with local changes, build-h1
- Class: risk
- Origin: unknown
- Tried: Run `workspace-visual` off desktop on the native 150% display.
- Observed: The enabled Apply button failed the combined hasFocus and changed image check. Applying the model succeeded.
- Expected: Tab focus reaches the enabled button and visibly changes its rendering. Distinguish lost window activation from missing focus paint.
- Card: Architecture R2
- Evidence: [S08 workspace run](validation/stabilization-s08-s09/checks.txt)
- 2026-12-16 [S13 replay](validation/stabilization-s13/checks.txt) 231/231 including native Apply focus and all three scale children. S08 remains unexplained. Keep under R2.
- Status: Reported

### FIX-107: Evolve History completion check intermittently fails after rebuilding the list

- Date: 2026-12-15
- Build: main 75933a6e with local changes, build-h1
- Class: intermittent
- Origin: unknown
- Tried: Run evolve-history in the S09 two-worker group, then twice alone.
- Observed: 18/19 in group, 19/19 twice alone. The combined synchronous acceptance and completion check for print 123 failed. The prior reentrant Step check passed.
- Expected: The accepted row has its request before RUNNING and keeps its execution, READY_MAIN boundary and outcome across a rebuild. Record individual predicates and intervening requests on recurrence.
- Card: S12, continued in S13
- Evidence: [S09 attempts](validation/stabilization-s08-s09/checks.txt)
- Follow-up: [S12 grouped replays](validation/stabilization-s12/checks.txt) passed the History check. Trace outgoing requests, synchronous acceptance, execution and rebuilt row identity. No causal failure trace yet.
- 2026-12-16 [S13 grouped replay](validation/stabilization-s13/checks.txt) passed 19/19. Request 11 followed reentrant Step 10 without intervening traffic. Row 10 retained execution 11 and READY_MAIN ok on rebuild. Keep tracing.
- 2026-12-16 [Timing follow-up](validation/stabilization-timing/checks.txt) found the same untraced failure under architecture-review FIX-125 at 156f6261. Both fresh main runs passed 19/19 with no intervening request. The architecture runner also serialized this route. Cause unresolved.
- 2026-12-16 [Event traces](validation/stabilization-events/checks.txt) Grouped 19/19. Requests 9 through 11 matched their completed rows without an intervening dump or query. Still open.
- 2026-12-16 [Follow-up](validation/stabilization-finish/checks.txt) merged at 2a81d194. Reproduced a false failure with an intervening execution. Correlate RUNNING, started, finished and rebuilt records by request. Grouped 20/20 with a private dump and a second print. Original untraced cause unconfirmed. Reopen on recurrence.
- Status: Closed

### FIX-108: Create facet submits an arbitrary open boundary

- Date: 2026-12-15
- Build: main 75933a6e with local changes, build-h1
- Class: application
- Origin: existing
- Tried: Accept Model → Create facet on cube.fe, UI sweep row 14.
- Observed: The default 1,2,3 sent an open loop, ERROR 2013.
- Expected: Require an explicit boundary. D-121 leaves connectivity with the engine.
- Card: S10
- Evidence: [Fresh form, refusal and oriented triangle](validation/stabilization-s10-s11/checks.txt)
- Status: Verified

### FIX-109: IDE parity checks count private History dumps as script output

- Date: 2026-12-15
- Build: main 75933a6e with local changes, build-h1
- Class: harness
- Origin: existing
- Tried: Run ide-port-file-commands and ide-port-output with History enabled.
- Observed: An extra saved-state line follows the script and abort output.
- Expected: Compare all script output including user dump lines. Account for successful History saves in this request only.
- Card: S11
- Evidence: [Three assertions corrected](validation/stabilization-s10-s11/checks.txt). Output still fails FIX-111/112.
- Verification: Both History routes passed together. [S11 evidence](validation/stabilization-s11/checks.txt)
- Status: Verified

### FIX-110: Array authoring and parity checks retain older CLI restrictions

- Date: 2026-12-15
- Build: main 75933a6e with local changes, build-h1
- Class: application
- Origin: existing
- Tried: Run ide-port-arrays on cube.fe.
- Observed: 2.70a prints a slice, assigns string elements and multiplies matrices. Authoring explicitly rejects the product.
- Expected: Match supported forms and check resulting values, invalid shapes, types and indices.
- Card: S11
- Evidence: [Nonzero controls](validation/stabilization-s10-s11/checks.txt)
- Verification: Typed slice, string and aliased product results match the CLI. [S11 evidence](validation/stabilization-s11/checks.txt)
- Status: Verified

### FIX-111: Author rejects eprint operands accepted by 2.70a

- Date: 2026-12-15
- Build: main 75933a6e with local changes, build-h1
- Class: application
- Origin: existing
- Tried: Run ide-port-output with arithmetic, sqrt and unary minus.
- Observed: eprint_operand rejects all three. CLI emits no ERROR 3711.
- Expected: Preserve expression binding and side effects for accepted operands. Retain the redirected print crash guard.
- Card: S11
- Evidence: [Output probes](validation/stabilization-s10-s11/checks.txt)
- Verification: Numeric operands retain their output and precedence. [S11 evidence](validation/stabilization-s11/checks.txt)
- Status: Verified

### FIX-112: Output format checks expect obsolete diagnostic codes

- Date: 2026-12-15
- Build: main 75933a6e with local changes, build-h1
- Class: stale-expectation
- Origin: existing
- Tried: Run ide-port-output format argument failures.
- Observed: 2.70a gives 5624, 1926 and 1934 for the three invalid forms.
- Expected: Preserve exact diagnostic checks against the pinned engine and matching author guidance.
- Card: S11
- Evidence: [Output probes](validation/stabilization-s10-s11/checks.txt)
- Verification: Exact parser diagnostics match author errors, including extra arguments. [S11 evidence](validation/stabilization-s11/checks.txt)
- Status: Verified

### FIX-113: Assigning an empty warning buffer crashes the engine

- Date: 2026-12-15
- Build: main 75933a6e plus local edits, build-h1
- Class: application
- Origin: existing
- Tried: On a fresh -p1 fe/cube.fe run w21 := warning_messages then print 1.
- Observed: Access violation 0xC0000005 before print. The Editor and independent engine both stop.
- Expected: An empty buffer must be safe to read and assign. Preserve real warning text and ownership.
- Card: S11
- Evidence: [S11 evidence](validation/stabilization-s11/checks.txt)
- Verification: Empty warnings return empty text. Self-assignment, populated copies, later warnings and reload passed on the isolated pair. See the December 16 run above.
- Status: Verified

### FIX-114: String and reference catalog probes use legacy token names

- Date: 2026-12-15
- Build: main 75933a6e plus local edits, build-h1
- Class: harness
- Origin: existing
- Tried: Compare string forms and attribute catalogs with datafile.lex, command.yac and evalmore.c.
- Observed: Lexer and grammar suffixes changed. The formatter probe omits datatype checks.
- Expected: Check exact current spellings and node semantics. Keep missing and extra entry checks.
- Card: S11
- Evidence: [S11 evidence](validation/stabilization-s11/checks.txt)
- Verification: Matched lexer tokens, grammar, typed nodes and storage aliases. Both catalogs passed. See the December 16 run above.
- Status: Verified

### FIX-115: String formatting rejects valid string expressions

- Date: 2026-12-15
- Build: main 75933a6e plus local edits, build-h1
- Class: application
- Origin: existing
- Tried: Pass nested sprintf, transform_expr and warning_messages separately to %s.
- Observed: The author expects 3111 while the CLI prints the values.
- Expected: Match supported string nodes. Preserve 3111 for a number and test after FIX-113.
- Card: S11
- Evidence: [S11 evidence](validation/stabilization-s11/checks.txt)
- Verification: Text %s accepts every string form. Numeric 3111, arity 1926 and outer command diagnostics remain covered. Rejected numeric reassignment keeps the string (6002). See the December 16 run above.
- Status: Verified

### FIX-116: Extra attribute declarations and initializers disagree with the reader

- Date: 2026-12-15
- Build: main 75933a6e plus local edits, build-h1
- Class: application
- Origin: existing
- Tried: Replay the 56 ide-port-attributes CLI probes.
- Observed: Eight results differ, including dimension expressions and rejected datafiles.
- Expected: Validate declarations and stored values against successful reads. Distinguish errors from ignored input.
- Card: S11
- Evidence: [S11 evidence](validation/stabilization-s11/checks.txt)
- Verification: 57/57 probes and 33/33 canonical CLI comparisons passed. The importer resolves constant sizes and reports failed reads. [Final S11 run](validation/stabilization-s11/checks.txt)
- Status: Verified

### FIX-117: Relaxed fixture assumes a four-coordinate build

- Date: 2026-12-15
- Build: main 75933a6e plus local edits, build-h1
- Class: stale-expectation
- Origin: existing
- Tried: Open fe/relaxed.fe and compare the Editor reconstruction.
- Observed: The pinned CLI loads the file while the check expects 1061.
- Expected: Check real engine values for both files on supported builds.
- Card: S11
- Evidence: [S11 evidence](validation/stabilization-s11/checks.txt)
- Verification: Both files matched all six reference components, dimension 5 and zero energy. The Editor reconstruction matched the original text. [Final S11 run](validation/stabilization-s11/checks.txt)
- Status: Verified

### FIX-118: Element attribute catalog disagrees on tag and bare

- Date: 2026-12-15
- Build: main 75933a6e plus local edits, build-h1
- Class: application
- Origin: existing
- Tried: Run the 240 element probes.
- Observed: All five tag checks and facet/body bare differ.
- Expected: Match supported element kinds and exact refusals.
- Card: S11
- Evidence: [S11 evidence](validation/stabilization-s11/checks.txt)
- Verification: 260/260 including all five tag refusals and both bare refusals. See the December 16 run above.
- Status: Verified

### FIX-119: Indexed extra attribute and unknown attribute checks differ

- Date: 2026-12-15
- Build: main 75933a6e plus local edits, build-h1
- Class: application
- Origin: existing
- Tried: Run the quantity and reference refusal probes.
- Observed: Partial ebox reads, newx diagnostics and sq_mean_curvature differ.
- Expected: Check slice values and exact rank, type and unknown-name refusals.
- Card: S11
- Evidence: [S11 evidence](validation/stabilization-s11/checks.txt)
- Verification: 81/81 quantity and attribute probes, ordered slice { 7, 9}, scalar addition 1922, excess rank 1909 and unknown attribute 3458. See the December 16 run above.
- Status: Verified

### FIX-120: Assigning a string to an existing numeric global crashes the CLI

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-native
- Class: application
- Origin: existing
- Tried: On fe/cube.fe run n21 := 3 then n21 := sprintf "%d", 4 and print n21.
- Observed: CLI exit 0xC0000005. The Editor blocks this with string_into_number. The reverse assignment gives 6002.
- Expected: Reject safely with a recoverable error, preserve the number and accept the next command. Retain the Editor guard.
- Card: S11
- Evidence: [Separate CLI control](validation/stabilization-s11/checks.txt)
- Verification: The grammar refuses typed numeric destinations with 6003 before retyping. CLI and real engine kept the original number and executed the next command. [Final S11 run](validation/stabilization-s11/checks.txt)
- Status: Verified

### FIX-121: Vertex qualifiers fail to load instead of being ignored

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and build-native engine
- Class: application
- Origin: unknown
- Tried: Run ide-port-element-flags ide-port-element-values with the pinned root CLI.
- Observed: efixed, no_refine, noncontent, no_display and density on vertex rows yield 2105 then 1325. The Editor still describes ignored input.
- Expected: Distinguish failed loads from warnings and preserve accepted element owners.
- Card: S11
- Evidence: [Two stable runs](validation/stabilization-s11/checks.txt)
- Status: Verified
- Verification: Vertex flags and density fail with 2105 and 1325, without load energy. Valid owners pass. [Local S11 checks](validation/stabilization-s11/checks.txt)

### FIX-122: The Editor accepts a facet tag the reader discards

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and isolated pair
- Class: data-integrity
- Origin: unknown
- Tried: Replay ide-port-element-values ftag and ftagreal, then print facet[1].tag.
- Observed: Both load with warnings 2115 and readback error 3458. The Editor accepts tag 3. Matching energies conceal the ignored value.
- Expected: Preserve the text and diagnose the ignored qualifier. Check actual readback before claiming a round trip.
- Card: S11
- Evidence: [Two stable runs and isolated replay](validation/stabilization-s11/checks.txt)
- Status: Verified
- Verification: The Editor preserves and rejects both undeclared tags. Readback fails 3458. A declared integer tag retains 3. [Local S11 checks](validation/stabilization-s11/checks.txt)

### FIX-123: Variable member writes accept an invalid scale alias

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and build-native engine
- Class: application
- Origin: unknown
- Tried: Run ide-port-targets with the pinned root CLI.
- Observed: Handwritten opt21.scale stops at 3384. Generated pscale succeeds. Two invalid members predict 3380 instead of 3384.
- Expected: Keep pdelta and pscale writes, refuse invalid members and cover the original spelling as a negative control.
- Card: S11
- Evidence: [Two stable runs](validation/stabilization-s11/checks.txt)
- Status: Verified
- Verification: All 12 refusal codes agree, including 3384 for scale, modulus and delta. Invalid scale leaves 1 unchanged. Writing pscale sets 5. [Local S11 checks](validation/stabilization-s11/checks.txt)

### FIX-124: Two more script comparisons include private History output

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and build-native engine
- Class: harness
- Origin: unknown
- Tried: Run ide-port-element-ops ide-port-selectors with the pinned root CLI.
- Observed: Each output-compare.txt ends with one private state dump after matching script lines. Related to FIX-109.
- Expected: Compare all script output, excluding only confirmed private dumps for this execution.
- Card: S11
- Evidence: [Two stable runs](validation/stabilization-s11/checks.txt)
- Status: Verified
- Verification: Only matching successful SavedState dumps from the current execution are excluded. All 9 operation lines and 66 selector lines agree. Visible file dumps and stderr checks pass. [Local S11 checks](validation/stabilization-s11/checks.txt)

### FIX-125: Mutation grammar inventory finds zero attribute keywords

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and build-native engine
- Class: harness
- Origin: unknown
- Tried: Run ide-port-element-ops with the pinned root CLI.
- Observed: The gate counts 0/51 attributes and 17/17 verbs.
- Expected: Match the current grammar and retain explicit coverage or refusals for every keyword.
- Card: S11
- Evidence: [Two stable runs](validation/stabilization-s11/checks.txt)
- Status: Verified
- Verification: The inventory reads _TOK names and covers 51/51 productions and 17/17 verbs. Added no_transform, no_hessian_normal and body-only centerofmass. Invalid no_transform owners give 3033. [Local S11 checks](validation/stabilization-s11/checks.txt)

### FIX-126: Editor refuses setting triple_point without the expected engine error

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and build-native engine
- Class: application
- Origin: unknown
- Tried: Run ide-port-element-ops with the pinned root CLI.
- Observed: The real engine reports no 1235 for the vertex mutation.
- Expected: Verify stored flags and topology before deciding which element types support this write.
- Card: S11
- Evidence: [Two stable runs](validation/stabilization-s11/checks.txt)
- Status: Verified
- Verification: All three point flags set and clear on five element types with unchanged topology. Direct assignment still gives 3574. [Local S11 checks](validation/stabilization-s11/checks.txt)

### FIX-127: wetfoam2 procedure comparison differs at the hivalence assignment

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and build-native engine
- Class: application
- Origin: unknown
- Tried: Run ide-port-selectors with the pinned root CLI.
- Observed: Nine of ten scripts agree. The first difference includes an extra opening brace in the canonical listing.
- Expected: Check actual scope and statement grouping before normalizing any text.
- Card: S11
- Evidence: [Two stable runs](validation/stabilization-s11/checks.txt)
- Status: Verified
- Verification: Both inputs failed 1933 on an extra bod.target argument. Removed it from the ID print. The volume print is unchanged. All ten scripts agree, including the single-statement vertest loop. [Local S11 checks](validation/stabilization-s11/checks.txt)

### FIX-128: Equivalent constraint listings differ in unary minus spacing

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and build-native engine
- Class: stale-expectation
- Origin: unknown
- Tried: Run ide-port-integrands with the pinned root CLI.
- Observed: base, nocolon and sameline print the same energy but the listed E1 contains additional spaces.
- Expected: Preserve signs, grouping, energy and the no-integrand control.
- Card: S11
- Evidence: [Two stable runs](validation/stabilization-s11/checks.txt)
- Resolution: Match the complete E1 line with whitespace at the two unary signs. All three energies agree and differ from the control.
- Verification: [Final S11 run](validation/stabilization-s11/checks.txt), local main 75933a6e plus edits.
- Status: Verified

### FIX-129: Integrand component and parameter probes differ from 2.70a

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and build-native engine
- Class: application
- Origin: unknown
- Tried: Run ide-port-integrands with the pinned root CLI.
- Observed: e7 loads with warning 1139. ep and bep list p1 and evolve.
- Expected: Measure dimension and parameter semantics before changing validation.
- Card: S11
- Evidence: [Two stable runs](validation/stabilization-s11/checks.txt)
- Resolution: Corrected the constraint and boundary reader limits to e9 and e6. Constraint e7 warns 1139 and contributes nothing in R3. Boundary e7 gives 1106. Both p1 cases change energy and stay refused.
- Verification: [Final S11 run](validation/stabilization-s11/checks.txt), local main 75933a6e plus edits.
- Status: Verified

### FIX-130: Manual lookup expects content_rank to be missing

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and build-native engine
- Class: stale-expectation
- Origin: unknown
- Tried: Run ide-port-physical-settings with the pinned root CLI.
- Observed: The identity metadata lookup lists no missing words.
- Expected: Verify the actual indexed topic and constraint declaration link.
- Card: S11
- Evidence: [Two stable runs](validation/stabilization-s11/checks.txt)
- Resolution: The Editor resolves content_rank to commands.htm#content_rank. The gate also requires datafile.htm#constraint decl and every other identity keyword.
- Verification: [Final S11 run](validation/stabilization-s11/checks.txt), local main 75933a6e plus edits.
- Status: Verified

### FIX-131: Family checks disagree on eight method and model combinations

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and build-native engine
- Class: application
- Origin: unknown
- Tried: Run ide-port-quantity-methods with the pinned root CLI.
- Observed: 222/230 agree. See family-probes.txt for sq_mean_curv_cyl, mean_curvature_integral_A, levine_energy, dihedral_hooke and ackerman.
- Expected: Separate load, iteration and conversion outcomes with exact codes and unchanged numerical controls.
- Card: S11
- Evidence: [Two stable runs](validation/stabilization-s11/checks.txt)
- Resolution: Allow ackerman in R3 and retain 1580 in R4. Check Windows (NaN), iteration diagnostics and value evaluation after M 2 separately. All 234 family comparisons agree. Three existing knot normalizers verified conversion only before value timeouts.
- Verification: [Final S11 run](validation/stabilization-s11/checks.txt), local main 75933a6e plus edits.
- Status: Verified

### FIX-132: Facet colors accept constant expressions

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and isolated pair
- Class: application
- Origin: unknown
- Tried: Run ide-port-element-values and read the stored facet values on the isolated CLI.
- Observed: color 1+2 reads 3 and color 2.5 reads 2. The Editor rejects both.
- Expected: Verify front, back and combined color readbacks including canonical emission.
- Card: S11
- Evidence: [Two stable runs and isolated replay](validation/stabilization-s11/checks.txt)
- Status: Verified
- Verification: Both sides read 3 for 1+2 and 2 for 2.5. Side overrides and refinement pass. [Local S11 checks](validation/stabilization-s11/checks.txt)

### FIX-133: The Editor treats facet opacity as display-only

- Date: 2026-12-16
- Build: main 75933a6e plus local edits, build-h1 and isolated pair
- Class: application
- Origin: unknown
- Tried: Run ide-port-element-values and read the stored facet values on the isolated CLI.
- Observed: opacity 0.5 stores 0.5 in facet[1].opacity. The Editor rejects it.
- Expected: Preserve the value, distinguish unsupported owners and verify unchanged defaults on other facets.
- Card: S11
- Evidence: [Two stable runs and isolated replay](validation/stabilization-s11/checks.txt)
- Status: Verified
- Verification: Opacity 0.5, neighbor default 1, refinement, invalid owners, JSON and source edits pass. [Local S11 checks](validation/stabilization-s11/checks.txt)

### FIX-134: Display entry, Model and Section confuse a private History save with the requested command

- Date: 2026-12-16
- Build: main 75933a6e plus local work, build-h1 with isolated 2.70a
- Class: harness
- Origin: existing
- Tried: Run display-entry model section in real windows.
- Observed: display-entry 85/91, model 96/102 and section 52/63. A hidden History state dump follows the submitted command. Model history.txt contains the correct angle assignment and failed constraint command.
- Expected: Match the action in its own interval, preserve command counts, refusal, focus and geometry checks.
- Card: S12
- Evidence: [S12 attempts](validation/stabilization-s12/checks.txt)
- Status: Verified
- Verification: Only hidden SavedState records are excluded from the command slices. Model reads the visible receipt. Display-entry 91/91, model 102/102 and section 64/64.

### FIX-135: Section angle drag previews and commits the previous slider value

- Date: 2026-12-16
- Build: main 75933a6e plus local work, build-h1 with isolated 2.70a
- Class: application
- Origin: existing
- Tried: Run section viewport in real windows.
- Observed: The 60 degree drag restored 15 degrees during sliderMoved. The preview refreshed the controls before valueChanged.
- Expected: Preview the thumb position locally and submit one plane on release.
- Card: S12
- Evidence: [S12 attempts](validation/stabilization-s12/checks.txt)
- Status: Verified
- Verification: Both angle controls use sliderPosition. The 60 degree preview leaves History unchanged, release commits once and the engine cut agrees.

### FIX-136: Try the cube counts display setup as a second load

- Date: 2026-12-16
- Build: main 75933a6e plus local work, build-h1 with isolated 2.70a
- Class: stale-expectation
- Origin: existing
- Tried: Run evolve-start evolve-drop in real windows.
- Observed: evolve-start 12/13. One successful cube load is followed by a successful hidden System autodisplay on.
- Expected: Require exactly one startup load and allow only the documented display setup, as in evolve-drop.
- Card: S12
- Evidence: [S12 attempts](validation/stabilization-s12/checks.txt)
- Status: Verified
- Verification: Verified the path, origin and outcome and constrained the optional second row. Evolve-start 13/13, evolve-drop 28/28.

### FIX-137: Action search sends a setting while building the results list

- Date: 2026-12-16
- Build: main 75933a6e plus local work, build-h1 with isolated 2.70a
- Class: application
- Origin: existing
- Tried: Run sketch settings display in real windows.
- Observed: Typing Sketch perpendicular submitted show_trans "e" from Settings and triggered a saved state. The runtime revision changed without an explicit edit.
- Expected: Typing must leave the engine and store alone. Explicit activation must still apply the selected setting.
- Card: S12
- Evidence: [S12 attempts](validation/stabilization-s12/checks.txt)
- Status: Verified
- Verification: Block item notifications during setting row construction. Verify no dispatch while typing and preserve the original generation, revision and camera comparison.

### FIX-138: Sketch samples solve completion during the History save

- Date: 2026-12-16
- Build: main 75933a6e plus local work, build-h1 with isolated 2.70a
- Class: harness
- Origin: existing
- Tried: Run sketch in real windows.
- Observed: The solve completion check failed while both independent replays matched the production energy exactly.
- Expected: Wait for a quiet ready boundary within the same timeout before reading results.
- Card: S12
- Evidence: [S12 attempts](validation/stabilization-s12/checks.txt)
- Status: Verified
- Verification: Wait through pending History saves. Require ready, no prompt and no active work for 150 ms. Standalone solve and both energy controls passed.

### FIX-139: An origin guide intercepts a sketch pick on a solid face

- Date: 2026-12-16
- Build: main 75933a6e plus local work, build-h1 with isolated 2.70a
- Class: application
- Origin: existing
- Tried: Run design-interaction design-layout in real windows.
- Observed: Clicking the box top created the wrong sketch plane. The subsequent end-on extrusion failed too. 50ddc276 gave an overlapping guide priority against D-179.
- Expected: Give the Design face priority for hover and click. Keep origin guides usable over the datafile overlay.
- Card: S12
- Evidence: [S12 attempts](validation/stabilization-s12/checks.txt)
- Status: Verified
- Verification: The original box pick and end-on drag pass. The new hover check covers the same point. The separate origin test covers a displayed datafile.

### FIX-140: Design layout fails ribbon and Browser checks across scales

- Date: 2026-12-16
- Build: main 75933a6e plus local work, build-h1 with isolated 2.70a
- Class: risk
- Origin: existing
- Tried: Run design-layout in real windows.
- Observed: The R2 review records 163/170. The ribbon collapse checks at 1366 and 1600, restored start card, Browser tree bounds and scale children need separate review.
- Expected: Check the actual responsive layout, Browser bounds and start card at all three scales under R2.
- Card: Architecture R2
- Evidence: [S12 attempts](validation/stabilization-s12/checks.txt)
- 2026-12-16 [S13 replay](validation/stabilization-s13/checks.txt) 163/170 again. The same five ribbon, card and tree assertions failed in all three windows. XZ sketch creation passed.
- Status: Reproduced

### FIX-141: Limit search charges settled attempts again at host shutdown

- Date: 2026-12-18
- Build: claude/admiring-dirac-vdqef6 4531e6d6 plus local SE-FIT changes
- Kind: broken
- Class: data-integrity
- Origin: feature
- Session: SE-FIT 14
- Card: SE-FIT 1b
- Tried: Set EVOLVER_VERIFY_LIMIT_RETRY=1 for the native limit-search regression. Inspect the private runs after ROUTE-EXIT 0.
- Observed: limit-search.json records cancelled with six attempts charged 371.423 s. The seven status.json records total 723.003 s. The search parent, p03.a1 and p04.a1 remain queued until normal shutdown marks them interrupted. The failed worker accrues 81.429 s against 0.511 s measured.
- Expected: Under D-228 and D-229, publish terminal statuses for settled runs before shutdown. Charge actual engine time once across failure, replacement and Stop. Preserve genuinely interrupted runs for explicit recovery.
- Workaround: None. Preserve the original records.
- Evidence: [Sessions 14 and 15](validation/se-fit-1a/checks.txt), fit14-native/retry and fit15/native. Local candidate at 4531e6d6 plus edits. Six probes and seven statuses both total 350.602 s after shutdown. Native retry 43/43 and agent-attach 84/84.
- Status: Verified

### FIX-142: Package verification rejects the startup filename answer

- Date: 2026-12-18
- Build: claude/admiring-dirac-vdqef6 4531e6d6 plus local SE-FIT changes
- Kind: broken
- Class: harness
- Origin: unknown
- Session: SE-FIT 20
- Card: SE-FIT packaging
- Tried: Staged evolver-gui.exe off desktop with --verify-package, no EVOLVERPATH and Windows-only PATH.
- Observed: NO_MODEL file_name prompt passes. Bare cube.fe dispatch returns false. verify_package.cpp calls Shell::dispatch while workflow.cpp requires a matching prompt target.
- Expected: Answer the exact startup prompt through the shared dispatcher, load cube.fe at energy 6 and finish verification. Preserve stale answer refusal.
- Workaround: None. Use a writable scratch working directory separate from stage to avoid Documents.
- Evidence: [Session 20](validation/se-fit-1a/checks.txt), fit20/staged-test/checks.txt. No baseline comparison.
- Session 21: In progress then Implemented with prompt-targeted reply, mismatched id rejection and private temporary files. [Verification](validation/se-fit-1a/checks.txt) staged 25/25, startup 170/170 after fixture correction, files 116/116 and workflow 79/79. Installed verification pending.
- Status: Verified

### FIX-143: Undo after typed refine leaves 96 facets in model-history verification

- Date: 2026-12-19
- Build: claude/admiring-dirac-vdqef6 4531e6d6 plus local SE-FIT changes
- Kind: broken
- Class: intermittent
- Origin: unknown
- Session: SE-FIT 25
- Card: Model History
- Tried: Run model-history off desktop in the scoped integration matrix. After fresh load submit g 1 and r from Console, then trigger Undo.
- Observed: Typed go and refine pass. Typed Step reconstructed fails at 96 facets with Undo enabled and Redo disabled. Only System autodisplay on appears after the trigger.
- Expected: Return to Step at 24 facets with Redo enabled.
- Workaround: None verified.
- Evidence: [Session 25](validation/se-fit-1a/checks.txt). Candidate routes/model-history/checks.txt line 85. Prior fit24 GUI at the same HEAD with earlier local edits passes 88/88 in isolation with templates. Concurrency differs. Cause unknown.
- Status: Reproduced

### FIX-144: Cold sweep replacement exceeds remaining worker time

- Date: 2026-12-19
- Build: claude/admiring-dirac-vdqef6 4531e6d6 plus local SE-FIT changes
- Kind: broken
- Class: risk
- Origin: unknown
- Session: SE-FIT 25
- Card: B2
- Tried: Run check-grid-budget.py with --retry in the disposable grid directory. Allow five seconds, kill first solve and let the replacement reach deadline.
- Observed: 0.831 + 4.386 = 5.217 seconds. Strict fixture 0.788 + 4.461 = 5.249. Replacement enters cleanup at 4.271 seconds with only 4.212 seconds available at launch. Further allocation is denied before and after host restart.
- Expected: Stop with room for teardown. Combined actual charges stay within five seconds. Never truncate reported charges.
- Workaround: Leave unattended execution gated.
- Evidence: [Session 25](validation/se-fit-1a/checks.txt), budget-strict.log and balance.log. Prior build has no replacement option. Single-attempt hard lane also charged 4.150 against 4 seconds.
- Verification: [Session 26](validation/se-fit-1a/checks.txt) local 4531e6d6 plus edits. Strict retry 4.677/5 s, pair 3.284/4, single 1.566/2 and suspended Stop 2.581/3. Cleanup Stop timing remains a separate open test.
- Status: Verified

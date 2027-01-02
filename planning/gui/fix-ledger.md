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

The [December 23 static review](validation/static-review/checks.txt) indexes
130 reports across the engine, desktop application, MCP, Windows packaging
and regression tools. It lists the suggested first checks and separates
source analysis from runtime evidence.

Open rows of the UI sweep stay in
[validation/ui-sweep/bugs.md](validation/ui-sweep/bugs.md) and are not
copied here.

The architecture-review branch numbered its entries FIX-103 to FIX-139 while
main used the same numbers for stabilization entries. Before the merge on
2026-12-18 the branch entries became FIX-141 to FIX-177 (old number plus
38). Branch commit messages up to c1820712 still use the old numbers.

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
- Status: Verified | (c3464bdc, [early fix checks](validation/fix-ledger/early-fixes/checks.txt))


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
- Cause (2026-12-16, review R2 session 25): the check printed "active 1, focus 1, caret 4, records +2". Focus held; the extra record was the hidden saved-state dump row that follows a model-changing edit (as in FIX-149). The route counted hidden rows. Fix: verify_selection.cpp counts visible rows and names each part of the check; window-local focus is accepted only when the window lost activation. selection 101/101 on three runs. [Evidence](validation/architecture-r2/checks.txt).
- Status: fixed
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
- R2 (2026-12-16, session 25): four more runs counted no refresh or dispatch in either idle window. Not reproduced in nine runs since the origin tally; the tally names any sender if it recurs. [Evidence](validation/architecture-r2/checks.txt).
- Status: Fixed in 9758022f. Keys or clicks from the desktop reached the route window: two posted F10 keys (Step) give the recorded counts and the recorded failure. Verification runs now drop key and button messages from Windows, and the route posts the two keys itself. The input of 9 December was not recorded, so its part is inferred from that match. [checks](validation/fix-ledger/intermittent-routes/checks.txt)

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
- Status: fixed (architecture review N2c, 2026-12-16: `Fluid::cosSin` in `fluid/vecmath.h` snaps whole quarter turns to exact 0 and +-1 in geometry, film, seed mesh, obstacle and feature patterns; the ring constraint now reads `0*x+1*y+0*z`. The plane offset `-1.5e-17` on that line comes from a sampled loop, not rotation, and stays. Exposed and fixed an unstable circle-extent width in `generator.cpp` that refused 12-double-bubble. Golden hashes for templates 02, 05, 09 and 12 updated after CLI comparison; evidence in `planning/gui/validation/architecture-n2/checks.txt`. The G-CAD1 snap workaround is kept and is now a no-op for these coefficients)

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
- Fix: the generic id is removed from the action registry (gui/actions.cpp) and the control help catalog (gui/help/controls.json); each constraint keeps its own design.sketch_constraint_<kind> action. evolver-gui-unit 419 suites, 14228 passed, 0 failed; actions 71/71 (architecture review session 22, build-arch/fix013).
- Status: fixed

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
- Architecture review R2 (2026-12-16): Symbol and Element lose their task numbers in `ribbonGroups()` and enable with their existing `ribbonAction` handlers (`openGoTo("@")`, `openGoTo("")`). Hints had no handler and no planned behaviour (inlay hints already show without a button), so it is removed from the ribbon and from `gui/help/controls.json`; the Symbol, Element and Settings help entries no longer say the buttons are disabled. Unit 419 suites 14228/0; ide-editor 104/104, ide-navigation 84/84, ide-session 67/67, ide-port-chrome 187/187, control-help 54/54, control-ledger 38/38.
- Status: fixed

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
- R2 full scale-1 run (2026-12-16, build-arch/r2-qa-s1): 261 of 262 pass, PW-preferences-008 and every Theme case included. Only PW-view-030 failed "(submenu did not open)", and it passed three reruns with PW-view-017 and PW-view-026 before it. Open as an intermittent mouse-opened submenu miss; the route now logs the open popup on the next occurrence.
- Status: Fixed in 14217df2. Test driver: one mouse move did not count as a hover in a menu, so a click on a submenu item closed it (PW-view-030, PW-view-043, probably Theme > Light), the Find bar stayed open between cases (PW-editor-047 to 049), and a status message could go unseen (PW-editor-035). The warning of PW-editor-001 was fixed in fff3d333. PW-preferences-008 was not reproduced. All 603 cases of the four scales pass. [checks](validation/fix-ledger/pairwise-route/checks.txt)

### FIX-016: control help catalog: widget entries have no command, toolbar Step, Run and Refine shadow the ribbon entries, `evolve.hud_` matches several buttons

- Date: 2026-12-09
- Build: `evolver-gui.exe` of D-258 Task 8 (build-cad, agent-assist after 8f788b8d)
- Kind: unusable
- Tried: `--verify-control-help`, which lists every visible Evolve button and the entry it resolves to (`HelpFilter::entryFor`)
- Observed: none of the 46 visible Evolve buttons with an entry has a `command`. The toolbar's Step, Run and Refine resolve by object name to the tutorial-target entries `evolve.step`, `evolve.run` and `evolve.refine`, which have no command, so their card's Copy command is disabled; the entries that hold the commands (`evolve.ribbon.refine` with `'r'`, `evolve.ribbon.run` with `go {count}`, objects `mesh.refine` and `evolve.go`) are never reached from a widget. The Mesh panel's buttons (`evolve.meshRefineWhole` and the rest) also have a manual page but no command. Four viewport HUD buttons have no object name and resolve to `evolve.hud_` (object `hud_`), one entry for different buttons; six more Evolve buttons have no object name and no entry
- Expected: every control that sends an engine command shows it on its card (plan section 4.1), and each object name names one control
- Workaround: none; the card shows what, how and the manual page
- Session: D-258 Task 8
- Architecture review R2 (2026-12-16): the toolbar entries `evolve.step`, `evolve.run` and `evolve.refine` now carry `go 1`, `go {count}` and `'r'` and a manual page, so their cards copy the command they send. 213 widget entries whose `how` says they run the same action as a registry entry now carry that entry's command (matched by title; no title maps to two commands; every quoted `Sends` in `how` agrees). The HUD's Standard views, Visual style, Lighting and Display options menu buttons had no action name and all resolved to one `evolve.hud_` entry; they are now named `hud_viewport.standard_views`, `.visual_style`, `.lighting` and `.display_options` with an entry each. `--verify-control-help` checks the three toolbar commands (control-help 57/57). The visible Evolve buttons without an entry (dock float/close/settings, Inspector toggles, `stateRecalculate`, `restartPendingChip`, `modelUndo`, `modelTreeCollapse`, `panelSwitch_inspector`) are uncatalogued chrome, tracked under FIX-068. Unit 14228/0; control-help, control-ledger, viewport, visual-fixes, workspace-visual, constraint-surfaces pass.
- Status: fixed

### FIX-017: agent overlay (`Assist::AgentOverlay`): markers clip at the window edge and tags cover neighbouring controls

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 12, branch agent-assist)
- Kind: unusable
- Tried: route `--verify-agent-overlay`: `ui_highlight` with `numbered` on the Display HUD buttons and the Console dock, then `ui_callout` on the console command field (evidence `callout.png` in the route output).
- Observed: the number marker of a target at the window's left edge (the console command field) is drawn half outside the window. The numbered tags for the HUD buttons Constraint surfaces and Section plane are laid over the neighbouring HUD buttons, and the markers 1 and 2 overlap each other between them.
- Expected: markers and tags stay inside the window and clear of other controls, as the tutorial coach's tag placement does with `setTagContext` (plan section 4.2).
- Workaround: highlight without `numbered`, or one target at a time.
- Session: agent (D-258 Task 12)
- Status: Fixed (c3464bdc for the markers, 130a78cc for the tags, [early fix checks](validation/fix-ledger/early-fixes/checks.txt))

### FIX-018: Agent dock Chat tab: the transcript shows about four lines at the default dock size

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 16, branch agent-assist)
- Kind: unusable
- Tried: route `--verify-agent-chat` in a 1600 x 960 window: the agent posted a reply and a session summary (evidence `summary.png` and `revoke.png` in the route output).
- Observed: the client and project lines, the Agent may row, the context chips, a three-line message box and two button rows take most of the dock. The transcript (`agentChatTranscript`) is about 130 px tall, so only the last three or four lines of a summary are visible without scrolling.
- Expected: the transcript gets most of the dock height, so a reply or a session summary can be read without scrolling (plan section 4.3).
- Workaround: undock or enlarge the Agent dock, or scroll the transcript.
- Session: agent (D-258 Task 16)
- Status: Verified | (c3464bdc, [early fix checks](validation/fix-ledger/early-fixes/checks.txt))

### FIX-019: Agent dock Chat tab: context chips squeeze to unreadable text when three or more are shown

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 17, branch agent-assist)
- Kind: broken
- Tried: route `--verify-tutorial-coach`: Ask agent on a running lesson opens the Chat tab with Workspace, Lesson and Step chips (evidence `ask-agent.png` in the route output).
- Observed: with the Agent dock at its default width the chip row does not wrap; Qt shrinks each chip below its text, so they read "Worksp...lve", "Lesson...zes" and "Step: ...wer". In a wider run of the same route the chips read in full.
- Expected: every chip shows its label and a readable value, wrapping to a second row when the dock is narrow (plan section 4.3).
- Workaround: hover a chip for its tooltip, or widen the Agent dock.
- Session: agent (D-258 Task 17)
- Status: Verified | (c3464bdc, [early fix checks](validation/fix-ledger/early-fixes/checks.txt))

### FIX-020: Editor find bar: match highlights use indicator 21, the error squiggle indicator

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 18, branch agent-assist)
- Kind: broken
- Tried: code reading while choosing a free indicator for agent marks: `gui/ide/findbar.cpp` sets `MatchIndicator=21`; `gui/ide/feeditor.h` reserves 21-23 for the error, warning and info squiggles (`DiagnosticIndicator=21`). Not reproduced in a running window.
- Observed: `FindBar::setEditor` restyles indicator 21 as a yellow round box and clears indicator 21 over the whole document when the find bar leaves an editor; `FindBar` refreshes fill and clear the same indicator.
- Expected: find matches use their own indicator, so error squiggles keep their wavy red style and survive Find (plan 5.7 problem indicators).
- Workaround: edit or Validate after a find to redraw the problem squiggles.
- Session: agent (D-258 Task 18)
- Status: Verified | (c3464bdc, [early fix checks](validation/fix-ledger/early-fixes/checks.txt))

### FIX-021: Editor keyword hover: 38 lexyy.c keywords have no manual topic, so hovering them shows nothing

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 19, branch agent-assist)
- Kind: wrong-doc
- Tried: `--verify-editor-assist` section 4 hovers every keyword of the `src/lexyy.c` `datafile_keywords[]` and `command_keywords[]` tables on a one-line document.
- Observed: every keyword with a manual topic shows it (178 of 197 datafile, 270 of 289 command keywords), but these have no anchor in `doc/*.htm` and no `manual_anchor` in `gui/ide/contexts.csv`: datafile `bodies_predicted calculate_in_3d centerofmass content_rank edges_predicted facet_edge facet_edges facetedges facetedges_predicted facets_predicted method_instances_predicted mpi_local_bodies no_transform on_assign_call parameter_2 partner_hitting quantities_predicted value_of_constraint vertices_predicted`; command `centerofmass detorus facet_crosscut facet_edge facet_edges facetedges is_constraint make_thread_lists mpi_task no_dump no_hessian_normal no_transform normal normal_vector on_assign_call p_force p_velocity replace_load value_of_constraint`.
- Expected: each keyword hover and F1 reaches the manual section that documents it (a `manual_anchor` row in `contexts.csv` where the manual covers it under another anchor, or a short manual entry).
- Workaround: search the manual (Help > Manual, or `manual_lookup`) for the word.
- Session: agent (D-258 Task 19)
- Status: Fixed (c3464bdc, and 30d3789e for six keywords without text, [early fix checks](validation/fix-ledger/early-fixes/checks.txt))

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
- Observed: the first run stopped after check 43 (43 of 43 passed so far) with exit -1073740286; the rerun passed 180/180 with exit 0. The same exit was seen before tutorial milestone 5 (planning/gui/archive/tutorial-windows-finalize-handoff.md)
- Expected: the route finishes every time with exit 0
- Workaround: rerun the route
- Session: agent (D-258 Task 22)
- Root cause (2026-12-12, D-273): not an application lifetime fault. After check 43 the route presses keys on `QApplication::focusWidget()`. When the off-desktop window has lost Qt activation that is null, QTest::keyClick fails QTEST_ASSERT, and Qt's qAbort on MinGW calls RaiseFailFastException: exit 0xC0000602 with no message, because a GUI-subsystem process sends qFatal to the debugger, not to stderr. A five-line Qt program calling `QTest::keyClick(QApplication::focusWidget(),Qt::Key_Right)` with no focus widget exits 0xC0000602 with `ASSERT: "widget" in file qtestkeyboard.h, line 194`. Three historical first attempts all stopped after check 43. Fix: `WorkspaceEvidence::keyOnFocus` restores the focus fixture and counts it; workspace-navigation adds a deterministic regression that deactivates the window first; workspace-visual uses the helper. Uncommitted, so the status stays open. See planning/gui/validation/architecture-r/checks.txt.
- Committed in c3464bdc. Session 25: the same null-focus key press in verify_tutorialcoach.cpp step 10 now restores activation only when lost, counts it, and presses only the primary button; tutorial-coach 148/148 x3, workspace-navigation 181/181. [Evidence](validation/architecture-r2/checks.txt).
- Status: fixed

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
- B3 reconciliation (2026-12-16, relay session 37): committed in c3464bdc; ConsentGate::check (gui/assist/consentgate.cpp) now matches a step only when its tool and full args equal the call (plan_id removed, prepare() normalises), checks the target binding, and consumes the step on use. Checked in source at 73a49ddb. [Evidence](validation/architecture-b3/checks.txt).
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
- B3 reconciliation (2026-12-16, relay session 37): committed in c3464bdc; the attached host (gui/automation.cpp) sends every Mcp::protectedCall (effect Document, Engine or Write: design_edit, action_run, engine_command and exporting mixed tools) through ConsentGate::check at admission and again before commit, outside test profiles too. Checked in source at 73a49ddb. [Evidence](validation/architecture-b3/checks.txt).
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
- Status: Verified | (e3fed1b2, [early fix checks](validation/fix-ledger/early-fixes/checks.txt))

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
- agent-drive hook committed in c3464bdc. Session 25: agent-overlay step 11 now uses the same VerifyOsInput::Watch; "hook on, injected 0, hardware 0", 83/83 x3. [Evidence](validation/architecture-r2/checks.txt).
- Status: fixed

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
- B3 reconciliation (2026-12-16, relay session 37): committed in c3464bdc; removePair (gui/checkpoints.cpp) deletes only after ownership() proves the pair and refuses uncertain or changed pairs; H1 (FIX-073, 5c2e40e9) extended this to rotation and foreign owners. Checked in source at 73a49ddb. [Evidence](validation/architecture-b3/checks.txt).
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
- B3 reconciliation (2026-12-16, relay session 37): committed in c3464bdc; the autosave mark records engine id, stateGeneration and stateRevision (gui/checkpoints.cpp autosave), so a replaced engine or reset generation restarts the comparison. Checked in source at 73a49ddb. [Evidence](validation/architecture-b3/checks.txt).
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
- B3 reconciliation (2026-12-16, relay session 37): committed in c3464bdc; each window owns a locked recovery-<session>.json; scanForRecovery skips live (locked) owners and records of other formats, and nothing is restored without the user's choice. Checked in source at 73a49ddb. [Evidence](validation/architecture-b3/checks.txt).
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
- B3 reconciliation (2026-12-16, relay session 37): committed in c3464bdc; Engine::event bounds retained records, counts droppedRecords and no longer calls failure. Checked in source at 73a49ddb. [Evidence](validation/architecture-b3/checks.txt).
- Status: fixed

### FIX-036: History script includes disposable seed commands

- Date: 2026-12-11
- Build: source review at 4425d6eb plus local work, no executable run
- Kind: broken
- Tried: Compare fluid/sweeppanel.cpp historyCommand and gui/files.cpp exportHistoryScript with ShellWorkspace::commandHistory.
- Observed: The script appends nonempty commands except engine errors, including successful disposable rows that the drawer excludes from applied replay.
- Expected: Keep private runs visible in the audit trail. Never execute them in applied-model replay (D-208).
- Workaround: Inspect exported scripts before replay.
- Session: GUI architecture review 2026-12-11
- B3 reconciliation (2026-12-16, relay session 37): committed in c3464bdc; historyscript.h excludes disposable (private engine) rows from applied replay and the exported script, keeping them in the audit entries (files.cpp owner private). Checked in source at 73a49ddb. [Evidence](validation/architecture-b3/checks.txt).
- Status: fixed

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
- B3 reconciliation (2026-12-16, relay session 37): committed in c3464bdc; each command keeps its own bounded stdout and stderr capture with explicit truncation (gui/mcp/workspace.h err.truncated, stderr_truncated in tools_core.cpp). Checked in source at 73a49ddb. [Evidence](validation/architecture-b3/checks.txt).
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
- B3 reconciliation (2026-12-16, relay session 37): committed in c3464bdc; refreshProjectIndex drops a queued project result whose scan generation is not the current one and re-reads the sources at the current root. Checked in source at 73a49ddb. [Evidence](validation/architecture-b3/checks.txt).
- Status: fixed

### FIX-039: Routes still assume the Evolve panel rail and the Editor's own status row (stale after e3fed1b2)

- Date: 2026-12-11
- Build: build-cad/gui/bin/evolver-gui.exe (4425d6eb plus control-sweep A1-A5 working tree)
- Kind: broken
- Tried: regressions.ps1 -Build build-cad over 23 routes (results in build-cad/regressions-sweepfix5).
- Observed: e3fed1b2 made the Evolve panel rail optional and off by default (critique F6) and moved the Editor status row `ideStatus` into the window status bar (critique F19). Routes not updated for either change fail: ide-editor 80/85 (`object ideStatusPosition exists`, encoding/newline/large-file status read from `EditorWorkspace` children); tutorial 60/61 (`every catalog target resolves to a visible control in its workspace: missing evolve.panelRail`); tutorial-coach 140/142 (checks 88-89, Show target reveals an Inspector row); motion 43/46 (`rail edge travels on a panel change`, rail retarget, `Ctrl+End scrolls to the end and clears the pill`); workspace-visual 192/231 (one-click panel checks miss inspector, evolution, mesh, selection at every scale). The user's registry has no `workspace/evolve/rail` key, so the default (off) applied before and after the appSettings change.
- Expected: Routes enable the rail where they test it (`WorkspaceChrome::setRailEnabled(true)`, as verify_motion's film section already does) and find the status labels through the shell. The tutorial catalog target `evolve.panelRail` points at a control that is hidden by default; retarget it to the panel title switch (`panelSwitch_<dock>`) or show the rail during that step.
- Workaround: Enable Window > Panel rail before following the tutorial step.
- Session: control-sweep continuation 2026-12-11
- Cause: confirmed. The remaining failures were route expectations: motion checked the rail edge with the rail hidden (and an earlier R2 batch ran it with -Minimized, where SelectionIndicator never travels), and tutorial required the hidden rail without the documented way back. ide-editor and tutorial-coach had already been updated.
- Fix: verify_motion.cpp shows the rail for the rail-edge checks and restores it; verify_tutorial.cpp turns on Window > Panel rail when the catalog target evolve.panelRail is missing and restores it. No lesson targets the rail. Off-desktop run (architecture review session 22): motion 47/47, tutorial 61/61, ide-editor 104/104, tutorial-coach 148/148, workspace-visual 231/231, workspace-navigation 181/181.
- Status: fixed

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
- Status: fixed in d3a543ab on branch architecture-review (N2a slice 1, 2026-12-16): Results adds each contact's fixed-curve region (corner integral of the same wet field, pinned disk or polygon) to the wetted area and normal force. See [N2 checks](validation/architecture-n2/checks.txt). Route fluid-walls 38/39 is pre-existing (FIX-146). Analytic annulus, dry floor and shared-corner controls still open.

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
- Status: fixed (2026-12-16, architecture N2d). The predicate is right: a wetted or pinned body is open and has no enclosed centroid. The advisory was the fault. bodymoments.cpp keeps the reason in bodyMomentUnavailable and Results still names it (centroidresults.cpp), but only an incomplete boundary adds a generation warning now. Unit fluidBodyMoments checks every bundled template generates without a centroid warning; template hashes unchanged.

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
- R2 rerun (2026-12-16, session 21, build-arch at b37dba02): the critical-fill route passes 39/39 on the pinned CAD build, including "an engine-driven Study rebuild keeps the value being typed and changes no design (7 sent 1 oldGone 1 rev 3->7 modified 1 cap 6000)". The current Study panel rebuild carries a modified field across the rebuild (designPanelsKeepTyped in gui/fluid/designpanels.cpp), so the historical failure is not reproduced. The general draft lifetime stays with U1.
- Status: fixed (not reproduced on b37dba02; [R2 checks](validation/architecture-r2/checks.txt))

### FIX-052: Zero-thickness vane reference fails preview checks

- Date: 2026-12-12
- Build: build-c-cards and pre-C build-a-cards with build-native engine
- Kind: display
- Tried: Run the constraint-surfaces route with fe/vanetank-zero-thickness.fe.
- Observed: The selection and clipping defaults, vane extent and patch containment checks fail on both builds. The local opacity and command checks pass.
- Expected: Verify the fixture and defaults against the intended guard and vane patches before relying on this preview.
- Workaround: none verified
- Session: architecture C1 and C2, planning/gui/validation/architecture-c/checks.txt
- Triage: reproduced; the cause is in the route, not the preview: the check hard-coded constraint numbers 6 and 7, but the 2.70a engine numbers the named vane planes xzero and yzero 7 and 8.
- Status: fixed. gui/verify_constraintsurfaces.cpp reads the xzero and yzero numbers from the engine preview catalog by name. The constraint-surfaces route passes 55/55 on build-arch (2026-12-16, N2d).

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
- Triage: reproduced on 05-plate-bridge at three mesh levels (pair 2.0e-3, 1.0e-5, 9.1e-7, crossing the absolute threshold at the finest mesh); see [N2 checks](validation/architecture-n2/checks.txt)
- Status: Fixed (fd343ddb, [stability evidence checks](validation/fix-ledger/stability-evidence/checks.txt)): the summary says the threshold is absolute, the second alternative under Expected. The counts themselves are unchanged.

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
- Architecture review R2 (2026-12-16, session 24): 86 catalog entries added in gui/help/controls.json for the static controls: Fluid setup units, Length scale, Fill tank section, Selected role, Bubble model, Ambient pressure, Materials table and library buttons, the acceleration panel (model radios, uniform gravity, Bond number, gravity and settling direction, orbit, axis, CM, normal, coefficient, tidal, field arrows, generated energy), Mesh dock fields, Study dock buttons, sweep mode and solver settings, the Fill tank dialog fields `commandField_tank`, `commandField_fluid` and `commandField_fraction`, the Results dock (tabs, table, copy actions, Update report, Export CSV, wall choice, Virtual work, Check stability, Dismiss) and the save review buttons. Buttons that run a registered action copy that action's entry. Slice 2: the per-pair fields `design_interface_<a>_<b>` and `design_theta_<wall>_<fluid>` carry a `helpObject` property (`Help::HelpObjectProperty`, gui/help/controlhelp.h) naming the entries `design.design_interface` and `design.design_theta`; the help filter (`entryFor`) and the agent overlay (`findControl`, `exposedEntries`, first exposed field of a family) honour it after the object name. `--verify-control-help` checks a generated contact angle field resolves (58/58); agent-overlay 83/83, agent-drive 27/27 pass. Still uncatalogued: the Evolve chrome listed under FIX-016. Unit 14228/0; control-help 57/57, control-ledger 38/38, fluid-core 102/102, fluid-results 215/215, design-workspace 128/128 pass; fluid-multiphase 19/25 is FIX-143 (pre-existing).
- Relay session 44 (2026-12-17): the R3 control-help run listed 16 visible Evolve buttons without an entry (36 of 52 with one). New entries in gui/help/controls.json: `modelUndo` (History Undo), `dockFloat`, `dockClose`, `dockSettings_inspector`, `dockSettings_console`, `panelSwitch_inspector`, `modelTreeCollapse`, `restartPendingChip`, `stateRecalculate` (command `recalc`), and the Inspector section toggles Topology, Parameters, Quantities and Body. Every Body N toggle carries `helpObject` `inspectorBodyToggle` (gui/shell.cpp).
- Status: fixed (control-help: 52 of 52 visible Evolve buttons resolve; control-ledger 38/38, agent-overlay 83/83, research-ui 27/27, unit 14469/0)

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
- R2 diagnosis (2026-12-16, session 21, build-arch): the route now logs each missed pick. All 1656 dish triangles were in view, but the product pick at every centroid hit face 0 (the shell). The vessel stands on its dish, so from the default view the dish lies behind the shell; the pick was right and the route expectation was stale. gui/verify_cadconvert.cpp now turns the Design view to look from below (standard view 1, 1, -1) for the four pick checks, then animates back to the saved camera. cad-convert passes 51/51, including the QT_SCALE_FACTOR 2 child (build-arch/r2-cad3).
- Status: fixed (route expectation; no product change; [R2 checks](validation/architecture-r2/checks.txt))

### FIX-070: regression route `qa-pairwise`: engine-exited cases cannot restart the engine, and the full run exceeds 30 minutes

- Date: 2026-12-12
- Build: build-r (architecture R, OCCT on) and pre-R build-e, Qt 6.8.3 Windows, hardware GL, engine bin/evolver-engine.exe
- Kind: broken
- Tried: `regressions.ps1 -Build build-r -Routes qa-pairwise -Retry 0`, then `QA_PAIRWISE_CASES=PW-file-005,PW-evolve-005,PW-docks-050,PW-docks-051,PW-view-030` on build-r and build-e.
- Observed: the full run reached 196 of 262 cases in 30 minutes and was killed by the runner's default timeout. 39 of the 196 failed, almost all with "FAIL engine restart failed" after an engine-exited case (`restartIfGone`, gui/verify_qapairwise.cpp). In the five-case subset, PW-file-005, PW-evolve-005 and PW-docks-051 fail the same way on both builds; PW-view-030 and PW-docks-050 pass. This is a different failure from the 23 Theme > Light cases in FIX-015.
- Expected: Restart engine after an engine-exited case reaches a ready or file-name prompt within 30 s, and the whole route finishes within the runner timeout.
- Session: architecture R1-R2, planning/gui/validation/architecture-r/checks.txt
- Triage: reproduced on base and candidate
- R2 rerun (2026-12-16, session 19, build-arch at 337d60a0 sources): the five IDs pass together (build-arch/r2-qa5). The unfiltered scale-1 partition ran 262 of 262 cases in 14 minutes with no "engine restart failed" (build-arch/r2-qa-s1); one case failed, PW-view-030 "(submenu did not open)", which then passed in three reruns with its two predecessors (FIX-015). No source change was needed here; the restart failure was not reproduced. The route now names the active popup and the parent menu's active item when a submenu does not open.
- Status: fixed (not reproduced on 337d60a0; [R2 checks](validation/architecture-r2/checks.txt))

### FIX-071: regression route `files`: "a Unicode workspace path commits" fails intermittently under parallel load

- Date: 2026-12-12
- Build: build-r (architecture R, OCCT on)
- Kind: broken
- Tried: `regressions.ps1 -Build build-r -Retry 0 -Parallel 3` with 20 other routes, then `-Routes files` alone three times.
- Observed: 104/105 in the parallel batch: `Shell::saveWorkspace` on `save-λ.evw` returned false right after the deliberate short-write check left that file in place. Three serial runs passed 105/105. The pre-R build passed in its own two-route batch. The route logs no reason for the refusal.
- Expected: The commit succeeds every time (A4 atomic replacement), or the route logs why it was refused.
- Session: architecture R1-R2, planning/gui/validation/architecture-r/checks.txt
- Triage: intermittent, 1 of 4 runs
- Progress: 2026-12-15 F1 slice 2 instrumented the stage: AtomicWrite::replace names open, incomplete write (n of m bytes) or commit; Shell::lastWorkspaceFailure records overwrite-policy and History refusals; the route logs stage, path and sizes ([F1 checks](validation/architecture-f1/checks.txt)). Committed in a parallel-2 batch with 6 other routes (build-arch/f1-s5-d); not yet reproduced with the reason logged.
- Status: Fixed in 9758022f. Windows refuses to rename over a file that another program has open. AtomicWrite::replace now tries again for up to a second and stops if that program changed the file. Which program held the file in the recorded run is not known. [checks](validation/fix-ledger/intermittent-routes/checks.txt)

### FIX-072: regression route `channel-authoring`: blob placement, Solve and Update report fail; the route was outside the matrix

- Date: 2026-12-12
- Build: build-r (architecture R, OCCT on) and pre-R build-e
- Kind: broken
- Tried: `regressions.ps1 -Routes channel-authoring -Retry 0` on both builds. The route was not in regression-routes.txt until review R1 added it.
- Observed: both builds 114/120 with the same six failures: "seed preview for blob" (empty), "only the bridge may be refused on this AR 2 ellipse (blob)", "blob placed", "Solve returns to a ready boundary", "control fluidResultsUpdate visible and enabled", "Update report shows Interface shape". The route log reads "A blob needs a centre and a radius: click the wall" after the single wall click (gui/fluid/placefluid.cpp:98). The route passed when checkpoint B was approved on 2026-11-03.
- Expected: The checkpoint B journey passes as approved (gui/verify_channelui.cpp, Task 40), or the route follows the current blob placement gesture.
- Session: architecture R1-R2, planning/gui/validation/architecture-r/checks.txt
- Triage: reproduced on base and candidate
- Status: fixed (2026-12-16, R2). Blob: the wall-side clip left a sliver below the 5 degree gate for about one click position in five (unit sweep 36 of 180 refused on the AR 2 ellipse, radius 0.4, edge 0.25); gui/fluid/fluidshape.cpp clippedSphere retries a quality-only refusal with fixed rotations of the icosphere (threshold unchanged; shapes that already mesh are unchanged). Sweep 0 of 180 refused; full unit 419 suites pass; route blob checks now pass. Earlier open item: Solve was still busy after about 417 s (route build-arch/r2-ca4 logs solve ms, engine state and the Update report tooltip "Wait for the run to finish, or Stop it."); the Update report checks follow from that. Fixed 2026-12-16 (session 18): Solve passed after the route waited for a boundary that stays ready (677161bc). The last failure was in the GUI: after the explicit report, the History checkpoint dump took the engine first, and the deferred interface read (gui/fluid/resultspanel.cpp) found the engine busy and was dropped without a message. Shell::chainInterfaceRead now retries every 100 ms for up to 30 s while the report stays current (same session, generation and design, revision carried over by settleFluidResults), and names the case when it gives up. Route channel-authoring 130/130 (build-arch/r2-ca8), unit 419 suites 14166/0. See [R1 checks](validation/architecture-r1/checks.txt).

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
- Status: Fixed (5c2e40e9, checks in 1822e043, [prompt and script checks](validation/fix-ledger/prompt-and-scripts/checks.txt))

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
- Status: Fixed (5c2e40e9, checks in 1822e043, [prompt and script checks](validation/fix-ledger/prompt-and-scripts/checks.txt))

### FIX-079: Interrupted Design Solve can leave ProgramRunner running across restart

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Traced Shell status and attachEngine, ProgramRunner::commandFinished and runPending.
- Observed: The interrupted History record settles outside the runner’s normal completion path. The runner retains its pending outcome and rejects later runs. A new session cannot satisfy the old completion guard.
- Expected: Settle the interrupted run once on loss or replacement and retire queued pre-run work (D-272).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: I3
- Triage: confirmed 2026-12-15 by the extended `worker-crash` route
- Fix: `ProgramRunner::engineEnded` settles a sent Run once as "interrupted" and retires a Run queued behind its pre-run checkpoint (checkpoint kept); `pump` also checks the queued Run's engine session. `Shell::attachEngine` and the failed/finished status branch call it, clear a held Stop, and settle vertex inspection and Fluid Results on replacement. The workflow wake ignores a pending workspace load while the engine is dead. Evidence: [I3 checks](validation/architecture-i3/checks.txt)
- Status: fixed

### FIX-080: Checkpoint completion can use evidence unrelated to its dump or load

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Compared beginCheckpoint, pumpCheckpoint, pumpRestore and the Engine diagnostic cap.
- Observed: A full 512-entry buffer cannot increase in size. A trailing warning can also mask an error. Restore uses generation movement and reopens a manifest without checking validity at settlement. Neither relies on the exact execution outcome.
- Expected: Bind checkpoint and restore to their successful execution, pinned pair and correct engine (D-060, D-265, D-267).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: I4
- Triage: confirmed 2026-12-15 by source reading (size test cannot grow at the 512 cap; a trailing warning hides an error); the injected case was run only against the fixed build
- Fix: typed CheckpointRequest/RestoreRequest. A checkpoint publishes only after its own `dump` history row settles "ok" in the same engine session, with no error diagnostic of that execution (counted as it arrives, independent of the 512 cap). A restore pins the validated manifest and dump hashes and values, revalidates the pair and engine capabilities immediately before the load, requires its own load row to settle "ok" in the same session and compares with the pinned values; a changed pair is named and never resolves recovery. Evidence: [I4 checks](validation/architecture-i4/checks.txt)
- Status: fixed

### FIX-081: A later save can overwrite external edits or an unrelated generated file

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Traced EditorWorkspace::checkDisk/saveAs and Shell::saveDesign/previewDesignStudy.
- Observed: Declining reload consumes the observed timestamp. Save has no final comparison to the editing baseline. Design Apply accepts an existing plain datafile at a derived .generated.fe path by kind.
- Expected: Require fresh conflict handling for a changed document or unowned generated target while preserving Save As (D-238, D-244).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: F1
- Triage: confirmed 2026-12-15 by source reading (Save never compared the target with the edited baseline; Apply replaced any datafile at the .generated.fe path)
- Progress: F1 slice 1 (Editor Save and Design Apply preconditions) and slice 2 (Design Save onto its own file; route cases for the generated-sibling refusal and the Design Save conflict), see [F1 checks](validation/architecture-f1/checks.txt). Open: compare/reload/copy choices beyond Yes/No, shared-datafile handoff, CAD sidecar reporting (F4), cooperating windows
- Status: Fixed (4fe70335, bed9e36e, [document save checks](validation/fix-ledger/document-saves/checks.txt))

### FIX-082: Project Replace and Rename can apply preview offsets to changed files

- Date: 2026-12-13
- Build: source 36138779
- Kind: broken
- Tried: Traced replaceInProject, replaceInBytes, applyRenamePlan and Ide::applyEdits.
- Observed: Offsets are checked for range and overlap against current content. A same-length change after preview can leave valid offsets over different text. Files are committed sequentially.
- Expected: Preflight every participating document version and report exactly which edits committed (D-238).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: F2
- Triage: confirmed 2026-12-15 by source reading (equal-length change keeps offsets valid; sequential commits; planned count reported)
- Fix: preview digests per file; commitProjectEdits preflights the whole batch (changed, duplicate, unwritable, test-policy) and refuses all on conflict; closed files re-read before an atomic write; exact changed/failed counts; Replace all commits the preview shown. Residuals in the checks. Evidence: [F2 checks](validation/architecture-f2/checks.txt)
- Status: fixed

### FIX-083: Results can stay current across a change outside the History comparison fields

- Date: 2026-12-13
- Build: source 36138779, [native engine probes](validation/architecture-2026-12-13/checks.txt)
- Kind: broken
- Tried: Traced retireFluidResults and modelStateSignature, then ran the scale_limit engine probe.
- Observed: An equal projection promotes the report to a new revision for any command. Quantities, solver state and freshness flags are absent from that projection. The probe establishes a collision, not a measured wrong physical result.
- Expected: Only carry results over a proven compatible transition, with explicit provenance and stale handling (D-269, FIX-054).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: N1
- Triage: confirmed (source)
- Progress: N1 slice 1 2026-12-15: a report keeps its revision only over a settled compatible command (HistoryPolicy::resultsNeutral) with an unchanged resultsSignature (quantities, freshness, solver included); per-operation availability for report, stability and virtual work; the deferred interface read carries its report identity. Open: immutable report request, shared field validity (step 3). Evidence: [N1 checks](validation/architecture-n1/checks.txt) N1 step 3 2026-12-16 (D-278): Fluid::stateFields is the one reading of published quantities and volumes for toPhysical, centroids and MCP moments; stale wall quantities and outdated volumes are unavailable and named, truncation removes entries only. Open: step 1 immutable report request; tools_export raw tables.
- N1 step 3 slice (2026-12-16, relay session 37): toPhysical names a missing tension, a truncated state detail, and leaves the normal force unavailable when the wall's Bond parameter is missing. [N1 checks](validation/architecture-n1/checks.txt).
- N1 step 1 (2026-12-16, relay session 39): Shell::FluidResultsRequest captures path, operation, session, generation, revision, design and generated hashes, units and the generated study at submit. finishFluidResults refuses a reply whose engine or design no longer matches (named reason) and converts with the request's study and units. Route fluid-results 220/220 covers an edit while pending. Residual: tools_export raw tables refuse a truncated state whole (accepted). [N1 checks](validation/architecture-n1/checks.txt).
- Status: fixed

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
- Progress: 2026-12-16 T1 step 1 (session 19): gui/elementread.h ElementRead::settle decides from the request IDs; Shell::applyElementPage retires the Inspector read only on its own page, its own reply without a page, engine stop, a new generation (with or without a selection, which also clears the browser page and queue) or a 10 s deadline (QTimer, late reply expired in Engine). Unit engineFrames covers an unrelated ready snapshot, an untagged refusal, missing page, foreign page and a late reply after the deadline. Steps 2-3 (one read slot per connection, owner scheduler, settle-once accounting) open. [T1 checks](validation/architecture-t1/checks.txt)
- Progress: 2026-12-16 T1 step 2 (session 20): Engine holds one read slot per connection (readPending, pendingReadRequest). queryState, queryElements (retained and binding) and queryNumericalState are refused locally while a read is in flight and consume no request ID. The slot is settled by its own reply, its own tagged refusal, its consumer's retirement (expireElementRequest), the binding deadline or the 10 s read deadline (expireOverdueRead, from the frame timer); an untagged refusal is left to the deadline. Retired IDs are bounded at 64. ShellWorkspace treats a pending read as busy so attached reads wait. Inspector queue keeps one queued browser page and one queued selection check. Unit 14229/0; state, mesh, actions, ide-binding-latency, agent-attach, model pass; selection 100/101 (FIX-003 baseline).
- Progress: 2026-12-16 T1 step 3 (session 25): settle-once audit of every read consumer. Engine::retireRead frees the slot for any abandoned read (state, element page, numerical profile) and ignores answered or already retired IDs. ShellWorkspace and HeadlessWorkspace record the numerical request ID, retire every abandoned read (before, numerical timeouts held the slot until the Engine deadline and the next agent read was refused), and name the read in the timeout ("Numerical state query timed out after 10 s", "Element query ...", "State query ..."). Refresh names a read in flight as the reason it waits. Inspector (ElementRead) and binding pages already settled once. Unit 419 suites 14239/0 (engineFrames: state and numerical consumer timeouts, answered and repeated retirement). Routes state 37, selection 101, mesh 101, actions 71, ide-binding-latency 1, agent-attach 81, model 102, mcp-equivalence 81 (build-arch/t1s3). [Evidence](validation/architecture-t1/checks.txt).
- Status: fixed

### FIX-085: Editor can mark a lossy legacy save clean

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Traced ide/documentstate.cpp:85-110 and ide/editorworkspace.cpp:775-793 with an unrepresentable edit.
- Observed: Encoding errors go unchecked. The saved hash can agree with the lossy output while the buffer still shows the original edit.
- Expected: Block lossy writes before commit and offer an explicit encoding choice (D-238).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: F3
- Triage: confirmed 2026-12-15 by source reading (encoder errors ignored; BOM with non-UTF-8 bytes decoded lossy; newlines assigned by line index)
- Fix: checked serialization names the unstorable character; save refuses unless the user converts to UTF-8, keeping the file, dirty mark and Undo; preview, sync, Rename and Replace All on closed files refuse the same text; a malformed BOM file stays legacy byte for byte; mixed newlines follow their lines. Evidence: [F3 checks](validation/architecture-f3/checks.txt)
- Status: fixed

### FIX-086: CAD Save As can copy a different reference or lose the destination

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Traced cad/cadshell.cpp:219-240 and fluid/designpanel.cpp:980 with two loaded caches sharing a basename.
- Observed: Lookup uses the basename and removes the destination before copying. A failed copy can leave a clean design with no usable reference.
- Expected: Resolve the document's own reference, stage it safely and report incomplete saves (D-259).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: F4
- Triage: confirmed 2026-12-15 by the cad-import route (a reopened Save As copy resolved the older start.refs cache)
- Progress: F4 slice 1 2026-12-15: resolveCache prefers <design>.refs; Save As resolves each cache from the design's own file, checks it, writes caches atomically before the design, never deletes a destination first, and refuses the save on a failed cache. Open: import hash race, MCP resolver, cache bound. Evidence: [F4 checks](validation/architecture-f4/checks.txt)
- F4 slice 2 (2026-12-16, relay session 37): the mesh import hashes the source before reading and after recognition and refuses a changed source; refCacheImportJob and four CAD routes pass. Residual listed in [F4 checks](validation/architecture-f4/checks.txt).
- F4 slice 3 (2026-12-16, relay session 39): one cache resolver, Cad::resolveCachePath (cad/refcache.cpp), for the desktop and MCP; MCP reference_faces and design_convert now find a saved design's own <design>.refs cache (Workspace::designPath). mcpCadTools covers it; unit 14465/0; cad-import, cad-reimport, cad-convert, cad-body, design-save-follow, agent-attach pass. Residual unchanged otherwise. [F4 checks](validation/architecture-f4/checks.txt).
- F4 slice 4 (2026-12-16, relay session 39): the STEP/IGES helper path hashes the source before and after the helper and refuses a change or a cache hash that differs; cadHelperStub covers it; four CAD routes pass. Open: cache byte bound, staged sidecars and retry dialog.
- Phase 2 (relay session 45, 2026-12-17): the rest is skipped on this branch. The cache byte bound, staged sidecars and a retry dialog are new features with no failing reproduction; the data-loss part (own-cache resolution, no delete before copy, refused save on a failed cache, source hash checks) is fixed by slices 1-4.
- Status: Fixed (bed9e36e, [document save checks](validation/fix-ledger/document-saves/checks.txt)). Cache bound and all-or-nothing copies added; no retry dialog, because a failed save writes nothing and Save is the retry.

### FIX-087: Dimensionless pair tension depends on the first liquid

- Date: 2026-12-13
- Build: bin/evolver-mcp.exe 0dfa4989, engine 2ed5c5bb, CLI f72dd92e, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Ran probe 2 on 10-two-layer with pair tension 50 and three first-liquid tensions.
- Observed: The CLI read 0.6872852233676976, 50 and 0.5 for inputs 72.75, 1 and 100. fluid/generator.cpp:1355 divides by the first liquid tension.
- Expected: Keep the pair at 50 with dimensionless reference tension 1 (D-186, D-270).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: N3
- Triage: reproduced; fixed in N3 slice 1: `fluid/generator.cpp` interfaceTension divides by the study reference `out.scales.sigma0`. Probe 2 rerun reads pair 50 for Water 72.75, 1 and 100, and the engine energy rises by exactly the interface area per unit pair tension (7.7e-15 relative). See [N3 checks](validation/architecture-n3/checks.txt).
- Status: fixed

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
- Progress: N4 2026-12-15: the mean may leave [min, max] only by the derived binary64 bound gamma(12V+2)*max (V contact vertices); conflicting duplicate quantity and guard lines refused; report body IDs checked as a set in Desktop and MCP. Probe 3 rerun 2026-12-16 at 88082365 (MCP headless, template 13, Apply, results_get full before Solve): accepted, Spline wall mean 82.030389605678678, min = max 82.030389605678636 kept raw; agent-attach 81/81, mcpStudyTools 55/55, fluidReport 46/46, reportresults 11/11. Desktop path shares parseReport and fluid-templates 332/332 already passed at N4. Evidence: [N4 checks](validation/architecture-n4/checks.txt)
- Status: fixed

### FIX-089: Generate and Results use the same Bond key for different quantities

- Date: 2026-12-13
- Build: bin/evolver-mcp.exe 0dfa4989, engine 2ed5c5bb, CLI f72dd92e, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Ran probe 1 with 01-sessile-drop, dimensionless tension 72.75 and input Bond number 0.3.
- Observed: bond.Water reports 21.79867558 in Generate and 0.2996381523 in Results.
- Expected: Distinguish the gravity coefficient and signed density-adjusted Bond number while preserving compatibility (D-270).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: N3
- Triage: reproduced; fixed in N3 step 2: design_generate and results_get keep `bond` (coefficient and signed Bo respectively) and add `bond_detail` (coefficient, tension, signed per body) plus `bond_requested` on Generate; catalog 1.54.0. Probe 1 rerun names the same three numbers in both tools. See [N3 checks](validation/architecture-n3/checks.txt).
- Status: fixed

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
- Fix: N5 2026-12-15: a cache hit projects RunStore::replayEvidence (status.json joined with the latest ledger row, explicit conflict when they differ) over the frozen result; research readers too; replay_cli records and retires its owner and work ID; the final replay marker must be finite. Evidence: [N5 checks](validation/architecture-n5/checks.txt). Open: Python conformance not run (no interpreter), no automatic status/ledger reconciliation.
- Status: fixed

### FIX-091: A stale picture can identify a different facet after a failed command

- Date: 2026-12-13
- Build: source 36138779, engine 2ed5c5bb, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Submitted refinement and a syntax error together on cube with autodisplay on. Traced inspector.cpp:250-301 and ideshell.cpp:97.
- Observed: Engine changed 24 facets to 96 without geometry. ID 1342177280 remained valid with a changed corner. Qt pick handling lacks a demonstrated picture revision check. No click tested.
- Expected: Require current geometry or proven correspondence before using a pick (D-011, D-204, D-272).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: T4
- Triage: confirmed in a real window (route selection section 10): 276 -> 1104 facets, no new picture, the old facet pixel still picks an ID.
- Status: fixed on branch architecture-review (T4, 2026-12-16). Engine::pictureStaleReason judges the shown picture by generation, state revision and a counts-plus-energy fingerprint (provisional frames carry none); both views label it "Earlier picture"; viewport and Editor preview picks are refused; the viewport context menu is bound to its opened target and retires on change. See [T4 checks](validation/architecture-t4/checks.txt).

### FIX-092: Exit consent can outlive the edits it covered

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Traced session.cpp:86-133 and shell.cpp:1615 through delayed engine termination.
- Observed: A boolean carries discard consent across the wait without checking for newer edits at termination.
- Expected: Revalidate the set and versions of dirty documents before closing.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: I5
- Triage: confirmed 2026-12-15 by source reading (consent was one boolean, never rechecked before the final close)
- Fix: consent binds the unsaved documents' identity and revision keys; pumpExit and closeEvent ask again for any later change, refusing cancels Exit, re-enables the window and keeps the recovery marker; document areas are suspended and the exit pump is armed only while Exit runs. Evidence: [I5 checks](validation/architecture-i5/checks.txt)
- Status: fixed

### FIX-093: Package self-test can overwrite fixed names in Documents

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Inspected verify_package.cpp:93-99,153-157 without running the package.
- Observed: The write probe and Unicode dump use predictable names under Documents/Surface Evolver and cleanup can remove existing files.
- Expected: Create exclusive test paths and remove only owned files. Test with sentinels in a disposable profile.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: R0
- Triage: confirmed by reading the source
- Status: fixed in source, installed check pending for the user. verify_package.cpp creates the write probe with QTemporaryFile and saves the Unicode snapshot in a new private QTemporaryDir under Documents/Surface Evolver, logging its path; selftest.ps1 hashes any existing files with the old fixed names and checks they keep their bytes, and -RemoveTestFiles removes only the logged snapshot and its empty directory. Compiles on build-arch (2026-12-16); selftest.ps1 parses. The package harness needs a clean account, because an existing per-user installation blocks it here.

### FIX-094: Test mode may write ordinary native math preferences

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Compared test and verify paths in ide/editorworkspace.cpp:2182-2198.
- Observed: The explicit organization and application QSettings constructor can reach the normal native store during test mode. Verify skips this path.
- Expected: Resolve the isolated store before constructing preferences and check the native store remains unchanged (D-263, D-273).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: S5
- Triage: checked; the source was already isolated by D-275: in test mode main.cpp makes INI the default format and points it into the test profile before the Editor builds mathStore(), which uses QSettings::defaultFormat().
- Status: fixed. Routes test-mode 21/21, automation 41/41, critical-fill 39/39, regime-map 53/53 and ide-math 62/62 pass on build-arch (2026-12-16, S5, [checks](validation/architecture-s5/checks.txt)). A disposable-account registry check is left for the user.

### FIX-095: Recursive project searches can silently omit rename targets

- Date: 2026-12-13
- Build: source 36138779, [second-pass evidence](validation/architecture-2026-12-13/second-pass.txt)
- Kind: broken
- Tried: Traced ide/editorworkspace.cpp:1951-1977,2044-2055 with more than 2000 matches.
- Observed: Enumeration caps paths across patterns before deduplication. Rename consumes the partial script set without a completeness signal.
- Expected: Identify skipped paths and require a complete or explicitly scoped preview before mutation.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md)
- Card: F2
- Triage: confirmed 2026-12-15 by source reading
- Fix: searchPaths limit counts distinct files (5000) for every pattern; unreadable files and the limit are named in a manifest; the panel discloses a partial search; Replace all and Rename refuse an incomplete scan. Evidence: [F2 checks](validation/architecture-f2/checks.txt)
- Status: fixed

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
- Triage: confirmed 2026-12-16 by source reading (regressions.ps1 removed an existing route directory and moved failed attempts)
- Fix: the runner creates every attempt directory exclusively, never deletes or moves, refuses links and junctions, records each child command line in <dir>.argv.txt and quotes arguments; stage.ps1 removes only stage directories it recorded in stage-owner.txt. Evidence: [R0 checks](validation/architecture-r0/checks.txt)
- Status: fixed

### FIX-097: regression routes `visual-styles` and `motion` fail on the settings-overhaul base

- Date: 2026-12-13
- Build: build-settings (settings-overhaul Task 9) and bin/evolver-gui.exe from Task 8 (de073855)
- Kind: broken
- Tried: `regressions.ps1 -Routes visual-styles,motion` on both builds (build-settings/routes-task9 and routes-task9-base, not committed).
- Observed: both builds give the same failures. visual-styles: 30 checks "(d) QToolButton '<unnamed>' (Undo) gap 7.3 px, group offset 4.3 px" in light and dark (Evolve stability pages, show_expr dialog, tutorial player); "(e) Design ribbon pixel-identical ... (no baseline for this platform and scale)" for design-ribbon dark and light @1.5; "show_expr facet where id <= 6 dispatched through production form"; "98304 facet model prepared"; "98304 displayed". motion 43/47: the two rail-edge checks (FIX-039) and "busy line shows after 300 ms for a long command (at 2 ms)".
- Expected: Both routes pass, or their checks follow the current Undo button layout and busy-line timing.
- Session: settings-overhaul relay session 6
- Triage: reproduced on base and candidate
- Status: Fixed | 6d171255: Evolve toolbar icons are drawn at 16 px and centred, and both routes wait for the engine and the busy line. 5342d733: the Design ribbon captures show the ribbon after D-259 and exist for 150 % too (approved by the user). motion passes 48/48, visual-styles 235/235 at 100 and 150 %. [checks](validation/fix-ledger/motion-focus-layout/checks.txt)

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
- Status: Fixed in 3a035e58. The ten failures come from a minimized window, which neither paints nor animates. The runner now always starts this route off the desktop. The busy-line failure was a test fault, fixed in 6d171255. [checks](validation/fix-ledger/motion-focus-layout/checks.txt)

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
- Status: Fixed in 3a035e58. Another program had the foreground, so Windows refused to activate the route window. The route now sets Qt's active window itself. [checks](validation/fix-ledger/motion-focus-layout/checks.txt)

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
- Status: Fixed in af993436, before this branch: the route followed older rules for the ribbon, start card and Browser tree. 170/170 in this task. [checks](validation/fix-ledger/motion-focus-layout/checks.txt)

### FIX-141: regression route `workspace-navigation`: rail keyboard check fails on architecture-review builds

- Date: 2026-12-15
- Build: `evolver-gui.exe` of the F1 working tree on branch architecture-review (build-arch, base 51b06a2e)
- Kind: broken
- Tried: `regressions.ps1 -Build build-arch -Minimized -Routes workspace-navigation` twice (Parallel 2 batch and alone), then the same route with the main checkout's `bin/evolver-gui.exe` (main 93d20f1e era) copied into a scratch build tree
- Observed: 180/181 on the branch build both times: "FAIL Down moves between rail rows and Enter opens the focused panel". The main exe passes 181/181. F1 changes only Editor save, checkDisk and Design Apply, so the regression probably entered earlier on the branch (H1-I5 or F3); not bisected
- Expected: 181/181 (`gui/verify_workspacenavigation.cpp`, keyboard rail block)
- Workaround: none
- Session: [Desktop architecture review](2026-12-13-architecture-review.md), relay session 4
- Progress: 2026-12-15 session 5: the F1 slice 2 build passed 181/181 in a parallel-2 batch (build-arch/f1-s5-d), so the failure is intermittent, not a steady branch regression
- Status: Fixed in 3a035e58. A minimized window has no keyboard focus. The route now sets Qt's active window itself and passes minimized. [checks](validation/fix-ledger/motion-focus-layout/checks.txt)

### FIX-142: replay_cli cancels a replay that outlasts its first reply

- Date: 2026-12-15
- Build: `evolver-gui.exe` of branch architecture-review at 5afbdbc8 plus the N5 working tree (build-arch), engine and CLI from `bin/`
- Kind: broken
- Tried: The N5 `agent-attach` route ran design_solve, then replay_cli on the recorded run (build-arch/n5-a/agent-attach).
- Observed: The replay took longer than the 15 s first reply and ended "error cancelled" with no client cancel. The replay watch kept polling the request context after the reply, and McpServer reports a finished call as cancelled (`call->finished`, mcpserver.cpp), so the watch cancelled the job.
- Expected: A replay longer than the first reply keeps running for job_wait, as design_solve does.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md), relay session 8
- Card: N5
- Fix: `gui/mcp/tools_replay.cpp` stops the cancellation watch when the first reply is sent, like design_solve. Evidence: [N5 checks](validation/architecture-n5/checks.txt)
- Status: fixed

### FIX-143: regression route `fluid-multiphase`: tank solve fails through the dispatcher

- Date: 2026-12-16
- Build: `evolver-gui.exe` c8d539da (branch architecture-review 9d79c398 plus the uncommitted N3 slice 1 generator change), build-arch, engine `bin/evolver-engine.exe`
- Kind: broken
- Tried: `regressions.ps1 -Build build-arch -Minimized -Routes fluid-multiphase`, in a batch of four (build-arch/n5-b) and alone (build-arch/n5-c).
- Observed: 19 pass, 6 fail both times: "tank generated solve through dispatcher", the FM4_CONVERGENCE_tank and FM4_HEIGHT prints, "tank converges before iteration limit", "bubble applied provenance". The tank is single-liquid; its tank.fe has only `tension_Water`, so the N3 pair-tension change cannot reach it.
- Expected: The route passes (`gui/verify_fluidmultiphase.cpp`, `install` lambda: `command("fluid_solve",600000)`).
- Session: [Desktop architecture review](2026-12-13-architecture-review.md), relay session 8
- Card: N3 (exit route)
- Triage: pre-existing on main: the same route on the main build of 75933a6e (main checkout bin/evolver-gui.exe, built 14 December 23:11, same engine) fails the same 6 checks, 19/25 (evidence build-arch/base-fm, not committed). Not caused by this branch.
- Status: Fixed in 1d209f80. The Solve had ended. History then dumped the new state through the same engine, and the route took that for an unfinished Solve. It now waits for History as well (gui/verifysettle.h). The tank, bubble, double and wall models each showed this cause and solve to their known values. Route fluid-multiphase itself was not run again: it is serial and needs the user's permission. [checks](validation/fix-ledger/solve-routes/checks.txt)

### FIX-144: regression route `critical-point`: stability Show mode or Restore leaves the panel saying the engine is busy

- Date: 2026-12-16
- Build: `evolver-gui.exe` from build-arch (branch architecture-review 4d82bc6c plus N3 slice 1) and the main build of 75933a6e (main checkout `bin/evolver-gui.exe`), engine `bin/evolver-engine.exe`
- Kind: broken
- Tried: `regressions.ps1 -Minimized -Routes critical-point -Retry 0`, three runs: build-arch/n3-a (with agent-attach), build-arch/n3-b and build-arch/base-cp (main build) run side by side.
- Observed: 68/69, 65/69 and 68/69 (main). Each time a stability control "did not come back: panel says \"The engine is running a command.\", engine ready yes, busy no, input \"\"" (stabilityRestore twice, stabilityShowMode once, which then also left Restore disabled). Each run took 606 s.
- Expected: The route passes (`gui/verify_criticalpoint.cpp`, `press("stabilityRestore")` around line 158); the panel's busy text clears once the engine is ready and idle.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md), relay session 9
- Card: N3 (exit route)
- Triage: pre-existing on main (base-cp); the failing step varies between runs, so likely a panel refresh that misses the engine's idle transition. Not bisected further.
- Status: Fixed (fe945348, [Stability page checks](validation/fix-ledger/stability-busy/checks.txt))

### FIX-145: regression route `channel-physics`: the solid-free study Solve does not settle

- Date: 2026-12-16
- Build: `evolver-gui.exe` from build-arch (branch architecture-review 3a322005 plus N3 step 3) and the main build of 75933a6e (main checkout `bin/evolver-gui.exe`), engine `bin/evolver-engine.exe`
- Kind: broken
- Tried: `regressions.ps1 -Minimized -Routes channel-physics`, three runs: build-arch/n3-s3, build-arch/n3-s3b and build-arch/base-chp (main build), the last two side by side.
- Observed: 371/372 each time. "solid-free Solve: Solve submitted through Program" passes, then "solid-free Solve ready" fails (`gui/verify_channelphysics.cpp` line 152, `solved&&settle()`). The study uses 200 iterations, conjugate gradient, tolerance 1e-8 and 3000 convergence iterations.
- Expected: The Solve finishes or reports why it stopped within the route's settle time, and the route passes.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md), relay session 10
- Card: N3 (exit route)
- Triage: pre-existing on main (base-chp); not caused by N3. Not bisected; the settle limit against the 3000-iteration convergence loop is the first thing to check.
- Status: Fixed in 1d209f80 and ac953a8e. The Solve had ended. History then dumped the new state through the same engine, and the route took that for an unfinished Solve. It now waits for History as well (gui/verifysettle.h). Groups solid-free 535/535 and solid-vessel 519/519 pass with the recorded energy and pressure. The groups after them now run, and shape-sleeve fails for another reason (FIX-441). [checks](validation/fix-ledger/solve-routes/checks.txt)

### FIX-146: regression route `fluid-walls`: tank-boundary Solve fails its ready-boundary check

- Date: 2026-12-16
- Build: `evolver-gui.exe` from build-arch (branch architecture-review d3a543ab) and the main build of 75933a6e (main-baseline junction), engine `bin/evolver-engine.exe`
- Kind: broken
- Tried: `regressions.ps1 -Minimized -Routes fluid-walls`: build-arch/n2a (branch) and build-arch/n2a-base (main build).
- Observed: 38/39 on both. "tank-boundary Solve reaches the engine" passes, then "tank-boundary Solve returns to a ready boundary" fails (`gui/verify_fluidwalls.cpp` line 261). The whole route takes 30 s although the settle limit is 1200 s, so the first wait in `settle` (line 106) succeeds and the second test, 120 ms later, finds the engine busy or not ready again.
- Expected: The route passes once the generated Solve program has finished all its steps.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md), relay session 11
- Card: N2a (exit route)
- Triage: pre-existing on main (n2a-base); not caused by FIX-048. Likely the Program runner submits its next step after a short idle gap, so `settle` sees a momentary ready boundary. Check `shell.programRunner` running state in `settle` first.
- Status: Fixed in 1d209f80. The Solve had ended. History then dumped the new state through the same engine, and the route took that for an unfinished Solve. It now waits for History as well (gui/verifysettle.h). All four models of the route showed this cause and solve. tank-boundary ends 1.1e-4 above its October energy and is stationary there. Route fluid-walls itself was not run again: it is serial and needs the user's permission. [checks](validation/fix-ledger/solve-routes/checks.txt)

### FIX-147: generator (dimensionless, gravity on): sessile drop at tension 1 diverges to infinite energy

- Date: 2026-12-16
- Build: `evolver-mcp.exe` from build-arch (branch architecture-review, N2c FIX-008 tree) and `bin/evolver.exe`
- Kind: broken
- Tried: template `01-sessile-drop`, `design_edit` set_units system dimensionless and update_fluid Water tension 1, `design_generate`, then the CLI `g 100` (`planning/gui/validation/architecture-n2/d270-ops/dim1.json`)
- Observed: emitted `tension_Water = 1`, `bond_Water = 9777.2888899` (rho*g, not divided by the tension); `g 100` prints "WARNING 1864: Motion would cause infinite energy. Restoring coordinates." and ends at total_energy -2.74e184. The same design at tension 72.75 (effective Bo 134) converges to 3716.6.
- Expected: either a bounded equilibrium (a flat puddle on the plate) or a refusal or warning before Solve that the effective Bond number 9777 is outside what the seed mesh and contact constraint can follow; an energy below any physical bound means the liquid leaves the plate constraint or the volume constraint.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md), relay session 12
- Card: N2c (D-270 fixtures)
- Triage: not traced. Check whether the gravity integrand or the plate constraint lets vertices cross the plate first; the dimensionless bond coefficient itself matches D-186 (sigma0 = 1).
- Status: Fixed (f29cb4bf, [solve stop checks](validation/fix-ledger/solve-stop/checks.txt))

### FIX-148: regression route `display`: the edge-visibility flip check reads a later dispatch

- Date: 2026-12-16
- Build: build-arch at 677161bc plus T4, and the baseline `../evolver/build-h1`; engine `bin/evolver-engine.exe` 2ed5c5bb
- Kind: broken
- Tried: `regressions.ps1 -Routes display -Minimized` on both builds
- Observed: display 80/81 on both: "FAIL the control sent exactly the engine's own graphics command" (gui/verify_display.cpp:422). The flip itself passes (edges_shown toggled and restored); `shell.lastDispatched` is not `show_trans "e"` after settle.
- Expected: the route reads the command the Edges control sent, not whatever the shell dispatched afterwards.
- Session: [Desktop architecture review](2026-12-13-architecture-review.md), relay session 17
- Card: T4 (found while running its routes; not caused by T4)
- Triage: not traced. Likely a follow-up display request or query overwrites lastDispatched during settle(); check History's last record instead.
- Status: Fixed in 09770005 and 7c05d48e. The check read lastDispatched after the dump that History sends. 09770005 records what the control submits. 7c05d48e waits for the engine before the first Open, which failed in 1 of 9 loaded runs. [checks](validation/fix-ledger/intermittent-routes/checks.txt)

### FIX-149: regression route `model`: six History and panel-command checks fail

- Date: 2026-12-16
- Build: build-arch at 337d60a0 plus T1, the pre-T1 GUI in this worktree's bin/ (abf50827) and the main checkout's bin/evolver-gui.exe; same six failures on all three
- Kind: broken
- Tried: `regressions.ps1 -Routes model -Parallel 1` with each GUI (build-arch/t1-model, t1-model-base, t1-model-main)
- Observed: model 96/102. FAIL "History records the typed command the panel sent", "the rebuilt parameter field keeps the typed 45 and focus, and sends nothing", "the panel sent the engine's own set command", "the panel sent `set <element> fixed`", "the panel sent the engine's own parameter assignment", "and History records that command as an error, not as a success". The engine received and published each edit. Five checks read the last History drawer row (verify_model.cpp lastHistory); a likely cause is a later row such as a saved-state checkpoint row after the command, so the route may hold a stale expectation. Not confirmed.
- Expected: the route passes, or its History checks find the command row by kind rather than position
- Session: architecture review relay session 19
- Triage: reproduced on base and candidate
- Cause: confirmed. Each edit that changes the model is followed by a hidden `[History state] dump` row (Kind::SavedState, hidden by design in workflow.cpp recordHistory). The route counted hidden drawer rows and read the last row by position, so it saw the checkpoint row instead of the command row. Product behaviour is correct; the route expectation was stale.
- Fix: verify_model.cpp historyCount and lastHistory count and read only visible rows; the error-outcome check reads the last visible record; history.txt marks hidden rows. `model` 102/102 (build-arch/fix111-model).
- Status: fixed

### FIX-150: qa-pairwise PW-design-004 at scale 2: the folded Browser does not expand, so the Design tree context case has no target

- Date: 2026-12-16
- Build: build-arch at 2f40b62a plus T1 step 2 (GUI and route diagnostics)
- Kind: broken
- Tried: `QT_SCALE_FACTOR=2`, `QA_PAIRWISE_CASES=PW-design-004`, `regressions.ps1 -Routes qa-pairwise -Parallel 1`; three runs (full scale-2 partition and two reruns) plus one with the new diagnostic
- Observed: Design workspace, no model, window 594x391 logical pixels. The Browser is folded. The route clicks `browserCollapse`; afterwards its tooltip still reads "Expand Browser" and `designTree` is hidden (visible 0, region 0x0). Fails every run. Screenshot build-arch/r2-qa-s2-re1/qa-pairwise/PW-design-004.png (not committed).
- Expected: Expand Browser unfolds the tree at this window size, or the overlay states why it cannot and the case records it as a below-minimum note
- Session: architecture review relay session 20, R1 step 4
- Triage: reproduced 4 of 4; owner undetermined (product refold at small height or route click on a minimized window)
- Fix (relay session 44, 2026-12-17): product. The collapse button set the Browser unfolded before it recorded the user's choice. `setCollapsed` lays the overlays out at once (`updateMask`, `layoutRequested`), so the QA-024 height rule still saw no choice and folded the Browser again in the same click (room 73 px, one row needs 122 px). The button now records the choice first (gui/fluid/browseroverlay.cpp). The route names the widget under the button and the tooltip after the click when the tree stays hidden. Evidence build-arch/fix112c..g (not committed).
- Status: fixed (scale-2 PW-design-004 PASS; design-layout 171/171, visual-fixes 511/511, workspace-visual 231/231)

### FIX-151: Building the Editor workspace leaves 180-195 ms of deferred GUI work that lands in the next live run

- Date: 2026-12-16
- Build: build-arch at 79a3445b plus T2 step 2 (Editor preview live label)
- Kind: slow
- Tried: `live-geometry` route with `shell.buildEditorWorkspace()` called before the measured `g 300` run on cube.fe refined to 6144 facets; three runs, `regressions.ps1 -Routes live-geometry -Retry 0`
- Observed: longest event-loop gap 195, 181 and 185 ms with the Editor workspace built (not shown); 54-72 ms without it. Evidence build-arch/t2-step2b, t2-step2c1, t2-step2c2 (not committed). `Viewport::setSnapshot` on the hidden preview is cheap, so the cost is elsewhere in the Editor's reaction to each frame or boundary.
- Expected: opening the Editor does not hold the event loop for more than 100 ms, at once or deferred
- Session: architecture review relay session 26, T2 step 2
- Triage: reproduced 3 of 3. T3 diagnosis (session 26): refresh probes are identical with and without the Editor (build-arch/t3-lg-base, t3-lg-editor); with a 3 s settle after `buildEditorWorkspace` the run gap is 67 ms (t3-lg-settle). So the cost is one-time deferred Editor initialization, not per live frame. Next: time the deferred work after `Shell::buildEditorWorkspace` (route switch `EVOLVER_LIVE_GEOMETRY_EDITOR_FIRST=1`, `EVOLVER_LIVE_GEOMETRY_EDITOR_SETTLE=ms`). Owner T3.
- Fix (session 27, partial): the deferred 104 ms was `EditorWorkspace::manualIndex` building the whole manual index (52 files, 1294 topics) in one queued call. `ManualIndex::begin`/`loadNext` and `EditorWorkspace::manualIndexStep` now build it one file per event-loop turn (slowest step 17-22 ms). The live-run gap with the Editor built and no settle fell from 181-195 ms to 106-138 ms. Remaining: the first window repaint after the build costs 86-109 ms; not the hidden preview, the hidden Editor ribbon or a viewport resize. Evidence [T3 checks](validation/architecture-t3/checks.txt).
- Recheck (relay session 44, 2026-12-17, build-arch at 275caa14): `EVOLVER_LIVE_GEOMETRY_EDITOR_FIRST=1` with `EVOLVER_LIVE_GEOMETRY_EDITOR_TRACE=1`, four runs: Editor build 81-85 ms, then one gap of 85-90 ms about 190 ms later, 74-77 ms of it in the viewport's Resize event (type 14, framebuffer rebuild when the Editor layout resizes the viewport). The measured live run's longest gap is 25-27 ms (was 106-138 ms). No hold exceeds 100 ms, at once or deferred. Evidence build-arch/fix113, fix113-2..4 (not committed).
- Status: fixed (live-geometry 35/35 four times with the Editor built first)

### FIX-152: research-ui Figures Reject intermittently leaves the earlier approval in place

- Date: 2026-12-16
- Build: build-arch at 63a0de68 plus T5 (MCP storage write groups; no change to `gui/figurespanel.cpp` or `gui/research/`)
- Kind: flaky
- Tried: `regressions.ps1 -Routes research-ui,critical-fill,regime-map,agent-attach -Retry 0` (four routes in parallel), then `research-ui` alone
- Observed: first run 26/27, `FAIL Reject clears prior human approval` (`gui/verify_researchui.cpp:62`); rerun alone 27/27. `FiguresPanel::approve(false)` reports a failed `Research::saveProject` only in the dialog message, which the route does not read. Evidence build-arch/t5-routes, t5-routes2 (not committed).
- Expected: Reject always clears `approved_by`, or the route reports why the save failed
- Session: architecture review relay session 28, T5 exit routes
- Triage: reproduced 1 of 2. Suspect a transient project save failure under parallel load, like the fixture saves retried in ea791622. Next: log `figureMessage` text on that check and rerun under `-Parallel 4`.
- Triage (relay session 44, 2026-12-17): not reproduced; it passed in the R3 matrix. The Reject check now appends the Figures message and any project load error, so the next miss names the failed save. Kept open as intermittent.
- Status: Fixed in 9758022f and 7c05d48e. The project save now waits for a program that has research.json open, as in FIX-071. A second race on the shared clipboard failed 3 of 9 loaded runs and is fixed too. [checks](validation/fix-ledger/intermittent-routes/checks.txt)

### FIX-153: design-interaction face-click sketch and end-on extrusion arrow checks fail

- Date: 2026-12-16
- Build: build-arch at 5f009fcb (baseline) and with U1 slice 1; same result on both
- Kind: broken
- Tried: `regressions.ps1 -Routes design-interaction -Retry 0`, three runs (one parallel with three other routes, two alone)
- Observed: 118/120, `FAIL clicking box face starts a supported planar sketch directly` and `FAIL end-on screen arrow changes extrusion length`. Evidence build-arch/u1-routes, u1-routes2, u1-base (not committed).
- Expected: 120/120
- Session: architecture review relay session 28, U1 exit routes
- Triage: reproduced 3 of 3 on the baseline, so not caused by U1. Not yet bisected; check viewport picking changes since the last recorded design-interaction pass (T4 picture-stale refusal is a candidate).
- Triage (relay session 43, 2026-12-17): route diagnostics added. The face click at the box top centre picks origin plane XZ (sketch plane 1, no face feature): the click point lies on the XZ and YZ origin planes, and `Viewport::mouseReleaseEvent` gives a highlighted origin plane priority over a face by design (comment at gui/viewport.cpp:1121). Route fix planned: choose a top-face pixel where `view.designPlaneHover` is -1 and `pickDesign` hits the box top. End-on arrow: handle at 602,398, a 20 px drag leaves distance 1; not traced yet.
- Fix (relay session 44, 2026-12-17): route only. The face click now scans pixels around the top centre and clicks one where `pickDesign` hits the box top (normal z > 0.9) and hover shows no origin plane. The end-on arrow failure followed from the wrong sketch: an XZ sketch puts the extrusion arrow elsewhere; with the face sketch the 20 px drag gives distance 1.051. Evidence build-arch/fix115 (not committed).
- Status: fixed (design-interaction 121/121)

### FIX-154: Agent dismiss during a running plan stops the plan as if the user pressed Esc

- Date: 2026-12-16
- Build: build-arch at ad307c82
- Kind: broken
- Tried: in the ui-real-input route, open a Design plan macro (`Drive::beginMacro`), show an application-modal dialog and call `dismissOpen()` (the `ui_act` dismiss action), as an attached agent does to close a window its own press opened.
- Observed: `Drive::eventFilter` saw the agent's synthetic Escape (`sendKey`, `QCoreApplication::sendEvent`) as the user's Esc. It stopped the plan, ended and undid its Design macro, swallowed the key and left the dialog open, so dismiss answered `dismiss_refused`. Evidence build-arch/u2-prefix (not committed): ui-real-input 19/22 with the fix disabled.
- Expected: the agent's own keys never count as the user's Esc; the user's Esc still stops the plan.
- Session: architecture review relay session 29, U2 slice 1
- Triage: reproduced 1 of 1 with the fix disabled.
- Fix: `sendKey` marks agent keys (`agentKeyDepth`), and the Esc filter ignores them. Two ui-real-input checks cover both cases. Same slice: an early reply for a press that opens a window clears the Settings actor, so later changes in that window are not recorded as the agent's, and a step whose plan the user stopped while the window was open is not counted afterwards.
- Status: fixed (ui-real-input 22/22, agent-drive, agent-attach, agent-overlay, agent-chat, editor-assist, test-mode, automation, ui-capture pass; [U2 checks](validation/architecture-u2/checks.txt))

### FIX-155: Test-mode validation and sweep engines run without --sandbox

- Date: 2026-12-16
- Build: build-arch at 9fbc88ac
- Kind: broken
- Tried: traced every engine a test-mode GUI starts (U2 step 4): the session engine and its relaunch in `main.cpp`, `Authoring::DisposableValidation::launch` (Editor, Design Study and tutorial checks) and the seed sweep runner (`fluid/seedsweeprunner.cpp`).
- Observed: only the session engine and its relaunch got `--sandbox`. Disposable validation and seed sweep engines were built with fixed options `-p1 -x`, so in test mode a datafile `system` or `shell` command in a checked document could start an external process, which the profile is meant to prevent.
- Expected: every engine a test-mode GUI starts refuses external processes; an ordinary session is unchanged.
- Session: architecture review relay session 30, U2 step 4
- Triage: found by source trace; no route launched an external process.
- Fix: `TestWritePolicy::engineOptions` adds `--sandbox` in test mode and is used at all four launch points. Unit suite `testWritePolicy` covers ordinary and test-mode options and write refusal.
- Status: fixed (unit 421 suites, 0 failed; test-mode, ui-real-input, editor-assist, fluid-sweep, ui-capture, automation pass; [U2 checks](validation/architecture-u2/checks.txt))

### FIX-156: Disposable validation may run a datafile's read section in the document's folder

- Date: 2026-12-16
- Build: build-arch at 9fbc88ac
- Kind: suspected
- Tried: source trace of `Authoring::DisposableValidation::launch` (U2 step 4).
- Observed: the candidate datafile is loaded with `-x` and the working directory is the document's folder. Nothing strips the datafile's `read` section, so its commands (for example `dump`, `printf >>` or a long `g`) would run at each check, and their file writes land in the document's folder. `--sandbox` blocks only external processes. Not reproduced.
- Expected: a check validates the document without running its commands, or says that it does.
- Session: architecture review relay session 30, U2 step 4
- Triage: the CLI (`bin/evolver.exe -p1 -x`) on cube.fe with an added `read` section `printf "probe\n" >> "probe.txt"` wrote probe.txt in its working directory at load. The engine shares that load path; an Editor check in the GUI was not run.
- Skipped (relay session 43, 2026-12-17): needs a user decision on whether a check runs the datafile's read section (the timeout message already tells the user it does), or runs it in a private folder with the document folder on EVOLVERPATH.
- Status: Fixed (05c4f966, bed9e36e, [document save checks](validation/fix-ledger/document-saves/checks.txt)). A check no longer runs the read section, except in a tutorial practice copy.

### FIX-157: A second CAD import freezes the window until the first import's face recognition ends

- Date: 2026-12-16
- Build: build-arch at 79ee5f2d
- Kind: broken
- Tried: unit suite `importJobOwnerWait`: a binary STL grid of 320,000 triangles (12.4 s import), a second `ImportJob::start` 0 to 1500 ms after the first, then destroying the job.
- Observed: `ImportJob::run` cancelled and then waited on the owner thread for the previous worker. Face recognition polls cancellation once per growth round, and one round took about 12 s, so the second start held the GUI thread 11.0 to 12.0 s once the first import reached recognition (98 to 385 ms during reading and healing). Closing waited as long.
- Expected: a new start does not wait for a cancelled worker; closing waits only briefly.
- Session: architecture review relay session 30, U3 step 2
- Triage: reproduced every run at offsets 600, 1000 and 1500 ms.
- Fix: the cancelled worker retires (`ImportJob::retire`): at most two run on while the new start begins at once, each is deleted when it finishes, and the destructor waits for all of them. Recognition polls cancellation per seed (about 240 ms on this grid). After: second start 0 ms, close at most 458 ms, five rapid starts report once and hold the owner thread 27 ms in all.
- Status: fixed (unit 422 suites, 0 failed; cad-import, cad-convert, cad-body, cad-reimport, cad-section pass; [U3 checks](validation/architecture-u3/checks.txt))

### FIX-158: A stopped MCP sweep reports different end states in its job and in its run folder

- Date: 2026-12-16
- Build: build-arch at 4ccfe876
- Kind: broken
- Tried: `planning/gui/validation/architecture-u3/sweep_cancel_probe.py` drives a real headless `evolver-mcp` cold sweep of the sessile-drop template (theta 50 to 100): Stop at once, Stop after the first point, and a two-point sweep to the end.
- Observed: on Stop the sweep's `status.json` always said `cancelled`, while the job always said `partial`. The point the Stop interrupted was counted as a failed point, so a Stop before any point finished still claimed one completed and one failed point.
- Expected: one rule (D-272): a Stop with no finished point is `cancelled` in both places, a Stop after at least one finished point is `partial` in both, and a point the user stopped is not a failed point.
- Session: architecture review relay session 31, U3 step 1
- Triage: reproduced on the earlier `bin/evolver-mcp.exe`; the full sweep was already `done`/`ok`.
- Fix: `Jobs::classifyParts` and `Jobs::persistedWord` (jobstate.h) give the sweep one terminal state for the job, `status.json` and the `partial` flag. A point stopped by the user is recorded as `cancelled` in `sweep.csv` and `sweep.json` and counted in a new `stopped` field, not in `failed`; `completed` counts finished points only.
- Status: fixed (unit suite `jobState` table; probe before FAIL, after PASS in all three cases; [U3 checks](validation/architecture-u3/checks.txt))

### FIX-159: An engine budget refusal in a sweep point is reported as a file confirmation

- Date: 2026-12-16
- Build: build-arch at 4ccfe876
- Kind: broken
- Tried: the FIX-158 probe with `--engines 2` and one open parent session.
- Observed: every sweep point failed with the summary "File operation requires confirmation". The point's `results.json` holds `needs_confirmation` with kind `over_budget`; the sweep worker could not get the engines it needed. With `--engines 4` the same sweep completes.
- Expected: the summary names the engine budget, as the kind already does.
- Session: architecture review relay session 31, U3 step 1
- Triage: reproduced every run with two engines; the wording comes from the shared file-failure mapping in `mcp/tools_study.cpp`.
- Fix (relay session 42, 2026-12-17): `fileFailure` in `gui/mcp/tools_study.cpp` gives over_budget its own summary ("Project budget reached (engines, disk or job hours); confirm or raise the budget"); structured fields unchanged. Not yet rerun with the FIX-158 probe.
- Recheck (relay session 45, 2026-12-17): the FIX-158 probe with `--engines 2` against build-arch evolver-mcp at 3a5d447b: the budget-refused point now reports "Project budget reached (engines, disk or job hours); confirm or raise the budget". The full-success case ends partial with two engines, as expected for this budget; the stop cases still match D-272.
- Status: fixed (b8fb9f5a, probe rerun in relay session 45)

### FIX-160: Applying a CAD re-import review after the design changed applies stale rows or crashes

- Date: 2026-12-16
- Build: build-arch at f460dff4
- Kind: broken
- Tried: `--verify-cad-reimport`: open the re-import review, edit the linked radius by hand while the review is open, then click Apply.
- Observed: without the fix the GUI exits with 0xC0000005 at the Apply click (route `cad-reimport` 31/31, no terminal line). The review's rows and fresh data were built against the design as it was when the review opened, and Apply used them against the edited design.
- Expected: a review applies only to the document and design state it showed. A changed design or another open document leaves the design untouched.
- Session: architecture review relay session 32, U3 step 3
- Triage: reproduced every run on the pre-fix build.
- Fix: `openReimportReview` (cad/cadshell.cpp) records the open document and the reviewed design. Apply refuses when the document changed, the reference was removed, or the design differs from the reviewed one; in the last case it rebuilds the review against the current design (a hand-edited value is then unchecked and marked kept) and says nothing was applied. A finished re-import that arrives after another document opened, or after the reference was relinked to another file, is not shown. The import dialog is left as is: it commits to the current document at OK, and its only document identity (the design path) changes on Save As.
- Status: fixed (cad-reimport 45/45 with the fix, cad-import 88, cad-convert 51, cad-body 38 PASS)

### FIX-161: visual-overhaul cancelled run energy sample check fails

- Date: 2026-12-16
- Build: build-arch at 0dc82507 (bin/) and with the S1 slice
- Kind: broken
- Tried: `regressions.ps1 -Routes visual-overhaul`, four runs.
- Observed: "cancelled run keeps an authoritative energy sample" fails every run (68/69); one run also failed "failed execution keeps the published energy authoritative". `energyTraceLatest` differs from the published energy after Stop.
- Expected: after a cancelled Run the energy trace's latest sample equals the published `total_energy`.
- Session: architecture review relay session 32, S1 slice 1 exit routes
- Triage: reproduced on the build before S1, so not caused by it; not traced yet.
- Fix (relay session 43, 2026-12-17): route only. The cancelled `g` changes the state, so Model History adds an undo-anchor dump row (SavedState) after the command row; the check read that row's outcome. It now reads the last row that is not SavedState and prints outcome, trace and energy (gui/verify_visualoverhaul.cpp). The energy sample was already equal.
- Status: fixed (visual-overhaul 69/69)

### FIX-162: A folded console card hides the next command's echo, and its lines stay hidden after its head is trimmed

- Date: 2026-12-16
- Build: build-arch at 6dd82301
- Kind: broken
- Tried: unit `consoleCards` retention case: fold a card that has not finished, dispatch another command, then print past the 2,000-line console limit so the folded card's head is trimmed.
- Observed: the new command's echo line was hidden as output of the folded card (the "stays folded" rule ran before the echo was marked as a head). After the head was trimmed, the folded card's output lines stayed hidden with no chevron to open them.
- Expected: a command echo is always shown as its own card head. Lines whose card head was trimmed belong to no card and are shown.
- Session: architecture review relay session 33, S1 step 2
- Fix: `TranscriptView::markHead` shows a hidden head block; a removal at the start of the document (trim at the block limit, which keeps the block count) shows the hidden run left without a head (`showOrphans`, console/transcriptview.cpp).
- Status: fixed (consoleCards 13/13; console 64/64, model-history 77, workflow 79, agent-chat 24, output-settings 198)

### FIX-163: evolve-history "completion survives clearing and rebuilding History" misses under parallel load

- Date: 2026-12-16
- Build: build-arch with the S1 retention change
- Kind: intermittent
- Tried: `regressions.ps1 -Routes console,evolve-history,model-history,workflow,agent-chat,output-settings` (parallel 4).
- Observed: evolve-history 18/19, the check "accepted before synchronous status, completion survives clearing and rebuilding History" failed once. Three runs of the route alone passed 19/19. The check reads the row on a RUNNING status callback and waits for `engine.ready`; the change under test touched only the console view.
- Expected: 19/19 under parallel load.
- Session: architecture review relay session 33, S1 exit routes
- Triage: not traced; likely the route's timing (it may see `engine.ready` before the print reaches the engine).
- Phase 2 (relay session 45, 2026-12-17): evolve-history passed in the R3 full matrix (`-Parallel 2`). No narrow reproduction; kept open as intermittent.
- Status: Fixed in 09770005. The check compared the row with the newest execution of the engine, which a History dump advances. It now follows the request of its own print. 19 of 19 runs pass, 16 of them 8 at a time. Same failure as FIX-107. [checks](validation/fix-ledger/intermittent-routes/checks.txt)

### FIX-164: action_run writes a number parameter as 17 significant digits, unlike the form

- Date: 2026-12-16
- Build: build-arch at 156f6261
- Kind: drift
- Tried: MCP `action_run` with `evolve.scale` and `{"value": 0.2}`; the same value typed in the action form.
- Observed: the MCP path submitted `0.20000000000000001`, the form `0.2`. Both parse to the same double, but History, the journal and the command preview show different text for the same operation.
- Expected: every entry point prepares the same command text for the same value.
- Session: architecture review relay session 33, S2 step 2
- Fix: `Mcp::actionArgText` (mcp/tools_actions.cpp) writes a JSON number in its shortest round-trip form; a string parameter passes through unchanged. The mcpActions test now uses the same function instead of a copy of the old formula and checks the text.
- Status: fixed (mcpActions 563/563, operationJoins 5/5)

### FIX-165: qa-forms reports that View > Constraint surfaces opens no dialog

- Date: 2026-12-16
- Build: bin/ at 156f6261 (before S2) and build-arch with S2
- Kind: broken
- Tried: `regressions.ps1 -Routes qa-forms`, three runs.
- Observed: qa-forms 10/11 every run; `findings.tsv` has `display.constraints open menu item opened no dialog`.
- Expected: the menu item opens its form, or the route records why this action has none.
- Session: architecture review relay session 33, S2 exit routes
- Triage: reproduced on the build before S2, so not caused by it; not traced. The action's capability is `constraint_surfaces`.
- Fix (relay session 43, 2026-12-17): route only. The form lives in the Display dock; the route took focus moving into a dock as the form opening, but a minimized or inactive route window has no `QApplication::focusWidget()`. It now falls back to the window's own focus child (gui/verify_qaforms.cpp). It passed 11/11 in the R3 matrix and passes 11/11 minimized.
- Status: fixed (qa-forms 11/11)

### FIX-166: evolution and model-tree routes read History bookkeeping and the old stale-menu reason

- Date: 2026-12-16
- Build: build-arch at 3fe2d240
- Kind: drift
- Tried: `regressions.ps1 -Routes evolution,model-history,model-tree -Parallel 1`.
- Observed: evolution 92/97. After FIX-102, model states are no longer marked truncated, so Model History saves an undo anchor (`[History state] dump ...`) after each state change. The route read the last History row and found the dump row instead of `optimize off`, `optimize 1`, `ribiere off`, the convergence command and the Stop row. model-tree 60/61: since T4 (FIX-091) an open context menu retires its items with "another model was loaded after the menu opened"; the route still expected the Mesh panel's reason in the tooltip.
- Expected: the routes check the command the control sent and the menu's own reason.
- Session: architecture review relay session 34, S3 exit routes
- Fix: `verify_evolution.cpp` `lastHistory()` skips `[History state]` rows and the outcome check skips SavedState records; `verify_modeltree.cpp` checks the T4 menu reason separately from the Mesh panel's refusal. No product change.
- Status: fixed (evolution 97/97, model-tree 62/62, model-history 77/77)

### FIX-167: critical-fill fails seven checks on builds that passed it earlier the same day

- Date: 2026-12-16
- Build: build-arch at 93726033 (S4 step 1), bin/ at 8ee776cc, and build-arch rebuilt at 0dc82507 and at ad307c82
- Kind: broken (environment-dependent)
- Tried: `regressions.ps1 -Routes critical-fill -Parallel 1` on each build.
- Observed: 34/41 on all four builds, the same seven checks: the three U1 Study draft checks (the typed `7` reached the design: "modified 0 cap 7"), "the design still holds the committed cap", "Copy as JSON preserves exact shared job spec", "sphere gradient event bracket width <= fixed0.05", "table IDs match completed converged probe records". ad307c82 passed 41/41 in relay session 29 (build-arch/u1b-routes).
- Expected: 41/41 on ad307c82 as before.
- Session: architecture review relay session 34, S4 step 1 exit routes
- Triage: not a code change after ad307c82, since that commit now fails the same way. Likely the desktop state during the run: focus leaving the route window (a draft committed on focus-out) and clipboard access (Copy as JSON). The later checks may follow from the changed cap. Rerun on a quiet desktop before tracing further.
- Phase 2 (relay session 45, 2026-12-17): critical-fill passed in the R3 full matrix on a quiet desktop, which supports the desktop-state cause (focus and clipboard). No narrow reproduction; kept open as environment-dependent.
- Status: Fixed in 9758022f. Another window took the focus, and Qt then committed the draft cap 7. Sending that focus loss gives exactly the seven recorded failures. The route now holds it back and passes 42/42. [checks](validation/fix-ledger/intermittent-routes/checks.txt)

### FIX-168: evolution route counts History's asynchronous undo-anchor rows

- Date: 2026-12-16
- Build: build-arch at ccc7a0ee plus the B1 journal step
- Kind: flaky (route)
- Tried: `regressions.ps1 -Routes evolution`, alone, three times.
- Observed: 96/97 on two of three runs: "reconciling the box sent no command of its own". The `[History state] dump ...` undo anchor (D-269) lands asynchronously; when it fell between the check's two counts the drawer had two new rows instead of one. FIX-166 made `lastHistory()` skip these rows, but `historyCount()` still counted them. Earlier "parallel load" readings of this failure (sessions 35 and 36) were the same race.
- Expected: the count covers only the rows the commands under test produced.
- Session: architecture review relay session 36, B1 step 2 routes
- Fix: `verify_evolution.cpp` `historyCount()` skips `[History state]` rows, as `lastHistory()` does. No product change.
- Status: fixed (evolution 97/97 on three runs in a row)

### FIX-169: model-history "typed Step reconstructed" fails intermittently

- Date: 2026-12-16
- Build: build-arch at 8f6bd0ef plus B2 slice 1
- Kind: flaky (route)
- Tried: `regressions.ps1 -Routes model-history` four times (twice with eight other routes, once with section at -Parallel 1, twice alone).
- Observed: 51/52 on two runs: Undo after the typed `g 1` and `r` did not reach the Step state within the wait; the route returns at that check. 77/77 on the two runs alone, and 77/77 on B1 (step2/).
- Expected: 77/77 every run.
- Session: architecture review relay session 36, B2 slice 1 routes
- Triage: not traced. Candidates: the asynchronous History undo anchor (as FIX-168) or toolbar relayout after the engine is replaced. The migrated route resolves the same engine object as before (no "engine replaced" warning in stderr).
- Phase 2 (relay session 45, 2026-12-17): no narrow reproduction. model-history passed in the R3 full matrix and in session 44 (77/77). Kept open as intermittent; trace only when a run misses again.
- Cause: the same as FIX-180. Reproduced on the old code, 1 of 9 runs under load.
- Status: Fixed in 70264eb0, [undo after refine checks](validation/fix-ledger/undo-after-refine/checks.txt)

### FIX-170: section route fails eleven plane-dispatch checks

- Date: 2026-12-16
- Build: build-arch at 8f6bd0ef, and the same build plus B2 slice 1
- Kind: broken (route or product, not traced)
- Tried: `regressions.ps1 -Routes section` with other routes and at -Parallel 1.
- Observed: 52/63 on both builds. The failures all count dispatched commands: "release dispatches exactly one expected command in History", "Off dispatches clip_view off once", popup Flip and choices 0-3, panel Y preset, exact position entry, azimuth 0 and azimuth slider drag.
- Expected: 63/63.
- Session: architecture review relay session 36, B2 slice 1 routes
- Triage: same build fails before and after the B2 migration, so not caused by it. The checks count History rows; likely the History undo-anchor rows (FIX-166, FIX-168 pattern). Check first whether the route's counts skip `[History state]` rows.
- Fix (relay session 42, 2026-12-17): confirmed the History anchor dump row (log: last row `dump ".../state-18-18.dmp"`); the route now counts rows other than SavedState. build-arch: 62/63. Remaining: "azimuth slider drag to 60 degrees commits that normal" — the plane stays at the +Z rotate step (normal 0.966, 0.259); not traced.
- Fix (relay session 43, 2026-12-17): the remaining slider check was a product defect. `QAbstractSlider::setSliderPosition` emits `sliderMoved` before it updates `value()`, so the Section panel's azimuth/elevation drag previewed the old angle, the panel refresh reset the slider and a mouse drag could not move it. `EngineSectionPanel` now reads `sliderPosition()` while the slider is down (gui/enginesectionpanel.cpp). build-arch: section 63/63.
- Status: fixed (section 63/63; gui-unit 14469/0)

### FIX-171: moments_get returns null moments after g without saying why

- Date: 2026-12-17
- Build: build-r3 at f60a497b (R3 candidate)
- Kind: unusable (MCP tool)
- Tried: `gui/mcp/python/test_mcp.py` against the clean R3 build; step 9 calls `moments_get` after `g 10`.
- Observed: every M_x, M_y, M_z and centroid is null and the result carries no warning. The state reports `values_stale: true` because info-only moment quantities are evaluated neither by `g` nor by `recalc`; D-278 (57ca6908) refuses stale quantities. A top-level `v` command (show_volumes) evaluates them, after which the values are returned. `v` inside a compound command does not.
- Expected: a refused value names the reason (as the desktop report does) and the refresh to run, or `moments_get` offers an explicit evaluation.
- Session: architecture review relay session 40, R3 Python MCP conformance
- Triage: the conformance test now sends a separate `v` before each `moments_get` (11/11). The test previously read the pre-move values. Product gap left open: add a warning (or a refresh option) to `moments_get` and `results_get` moments, and say it in the fluid-statics guide.
- Fix (relay session 42, 2026-12-17): `moments_get` now returns the report's `warnings` (optional field, catalog 1.57.0) and, when values are stale, says to send a top-level `v` before calling again; fluid-statics guide says the same; `test_mcp.py` checks the warning before its `v`. Python conformance not yet rerun.
- Recheck (relay session 45, 2026-12-17): `test_mcp.py` against build-arch evolver-mcp at 3a5d447b, RESULT PASS 11 groups; group 9 checks the stale warning names the top-level v before its refresh.
- Status: fixed (b8fb9f5a, test_mcp.py 11/11 in relay session 45)

### FIX-172: History anchor dumps enter the output and History counts that second-order, memory-diagnostics, optional-builds and evolve-start compare

- Date: 2026-12-17
- Build: build-r3 at f60a497b (R3 candidate)
- Kind: wrong (route comparison) / visible text
- Tried: full R3 matrix, `-Retry 0 -Parallel 2`.
- Observed: second-order 318/344, memory-diagnostics 90/109 and optional-builds 53/58. Every failed check compares the GUI control's printed lines with the typed command or a fresh CLI ("identical printed output", "every printed line also printed by fresh CLI"). The GUI side carries one extra line, `Dumping to .../app-data/history/<session>/state-1-1.dmp.`, written by the private History anchor dump (`ModelHistory::startDump`, D-269) inside the captured window. Energies, coordinates and settings match. evolve-start 12/13 fails "the startup load goes through History once" the same way: it counts the hidden SavedState row of the anchor dump.
- Expected: the private anchor dump does not appear in the user's printed output, or the routes wait for the anchor before capturing.
- Session: architecture review relay session 41, R3 matrix
- Triage: `startDump` is unchanged from the branch base `75933a6e`; no earlier result records these three routes in the architecture review, so this is pre-existing, not a regression of the candidate. Main (not merged here) records the same History saved-state line as stabilization S11 and scopes route output checks to new rows with `verify_historyoutput.h` (`../evolver/planning/gui/validation/stabilization-s10-s11/checks.txt`). The same line appears in ui-sweep's failure transcript.
- Fix (relay session 42, 2026-12-17): the three routes compare output through `withoutHistoryDumps` (`gui/verify_historyoutput.h`), which now also matches a dump row still pending at capture and can keep CR LF ends; evolve-start counts rows other than SavedState and Display (the "autodisplay on" restore). build-arch: second-order 344/344, memory-diagnostics 109/109, optional-builds 58/58, evolve-start 13/13 (build-arch/s42-routes2, s42-routes3, not committed).
- Status: fixed (routes)

### FIX-173: ui-sweep `delete edges` on the fluid model ends in engine internal error 2480

- Date: 2026-12-17
- Build: build-r3 at f60a497b with build-native engine (src unchanged since 75933a6e)
- Kind: crash-like engine error (recoverable)
- Tried: full R3 matrix, ui-sweep route, action `mesh.delete_where` on the fluid sample after the sweep's earlier actions.
- Observed: `delete edges` prints WARNING 1919 "Really strange configuration around deleted edge 61", then ERROR 2480 "Internal error: edge_valence() in infinite loop on edge 61"; the engine recovers at READY_MAIN and a later run reports "Edges deleted: 26". ui-sweep 2269/2272; the other two failures are `model.new_facet` ERROR 2013, fixed on main by stabilization S10 (`src/evalmore.c`).
- Expected: deleting edges either succeeds or refuses with a user-level error; no internal error.
- Session: architecture review relay session 41, R3 matrix
- Triage: not reproduced alone; engine source is the base's, so pre-existing. Depends on the mesh state the sweep leaves; reproduce with the sweep's fluid prefix before changing `src/`.
- Phase 2 (relay session 45, 2026-12-17): skipped. Not reproduced alone, and a fix belongs in `src/` (edge deletion), which this branch leaves at the base 75933a6e; main carries the stabilization S01-S13 engine work. Reproduce on main with the ui-sweep fluid prefix.
- Status: Fixed in commit c3aad917. An edge that a triangle around a loop edge has on two sides is no longer merged with the loop. Reproduced with plain `delete edges` on 05-plate-bridge.fe. Evidence: [corner and deletion checks](validation/fix-ledger/corners-and-deletion/checks.txt).

### FIX-174: fluid-vanes ZV3 isolation compares read-dependent snapshot fields; W4 ring lifecycle seed hits ERROR 5883

- Date: 2026-12-17
- Build: build-r3 at f60a497b (R3 candidate); diagnosis in build-arch with temporary logging; baseline main `bin/evolver-gui.exe` built at the branch base 75933a6e
- Kind: wrong (route comparison); engine error on a coarse seed
- Tried: fluid-vanes alone with logging that names each differing state key (build-arch/r3-vanes-diag), and the same route with the base GUI (build-base/r3-base-vanes).
- Observed: (1) 19 "ZV3 applied PID/session/generation/revision/energy/volume/model unchanged" failures. PID, session, generation 3, revision 1, energy 7.2840751233979635 and model bytes are unchanged; only `element_page` (absent, then present), `symbols`, `symbols_listed` (42, then 41) and `extra_symbol_names` differ. A desktop element read answered at the same revision after the route captured the state (`Engine` takes an ordinary element reply as the state, engine.cpp:533), and the page uses part of the snapshot's detail budget, so one symbol moves out of the listing. The base build passes these checks, so the read timing changed on this branch (Inspector read changes in T1 are the likely source; not bisected). (2) "ZV3 cancellation at completed-child boundary preserves finalized rows" and "ZV3 no next seed after stdout drain": the lifecycle request (refinements 0, maxIterations 1) makes the W4 ring child stop in `fluid_rampbond` with ERROR 5883 "Vertex 3 hits more constraints than dimension of space". It reproduces in the CLI from the saved seed, also with 1.8e-17 round-off put back on the zero coordinates. The base build fails the same two checks the same way: pre-existing. (3) The three QT_SCALE_FACTOR lines are the route totals.
- Expected: (1) the isolation check compares the applied model and its physical values, not the listing an element read happens to carry. (2) a W4 ring seed on the coarse lifecycle mesh either runs or the route uses a seed that the coarse mesh supports.
- Session: R3 continuation, 2026-12-17
- Triage: (1) fixed in the route: wait for pending element reads before the capture and compare the state without `element_page`, `symbols`, `symbols_listed`, `extra_symbol_names` and `detail_truncated`. Product note left open: a same-revision element reply replaces the published symbol listing with a shorter one. (2) open; the zero-vane window, plane and height constraints leave four constraints on a corner vertex of the coarse ring mesh. Check one-sided hits in `fluid_rampbond` before changing the generator.
- Phase 2 (relay session 45, 2026-12-17): (2) skipped on this branch. The fix is a generator or seed change for the coarse W4 ring lifecycle mesh, and each check costs a 42-minute fluid-vanes run; the base build fails the same two checks.
- Status: Fixed in commit 5eafdf54 (error 5883: a vertex on more constraints than dimensions is projected on independent ones) and d46142ba (route comparison, 20 of 20 isolation checks in five later runs). The whole fluid-vanes route was not run again, because it takes the focus. Evidence: [corner and deletion checks](validation/fix-ledger/corners-and-deletion/checks.txt).

### FIX-175: package self-test sends cube.fe as a command and the file-name prompt refuses it

- Date: 2026-12-17
- Build: build-r3 at f60a497b (R3 candidate) and main `bin/evolver-gui.exe` at the branch base 75933a6e
- Kind: wrong (package self-test)
- Tried: `evolver-gui.exe -qwindowgeometry 1400x900+-4000+-4000 --verify-package <dir>` from the staged package, foreign working directory, Windows-only PATH, no EVOLVERPATH (the selftest.ps1 call).
- Observed: RESULT FAIL 25 checks. The transcript shows "[Package self-test not sent: the engine is not ready for a command]" at the NO_MODEL file-name prompt, so cube.fe never loads and the g 5, help, snapshot save and reload checks fail after it. `verify_package.cpp` uses `Shell::dispatch`, which since I1 (FIX-077) refuses input at a prompt; a prompt answer goes through `dispatchAnswer` with the live prompt. The base build fails the same way. `packaging/windows/selftest.ps1` runs this self-test on the installed GUI, so the installer lifecycle cannot pass with the candidate executable.
- Expected: the self-test answers the file-name prompt as the Open path does.
- Session: R3 continuation, 2026-12-17
- Triage: fixed in `gui/verify_package.cpp` (dispatchAnswer with `currentPrompt()`); the staged package with the rebuilt GUI passes 25/25 (energy after g 5 5.1124931277273991, after reload 5.1124931277274044). The release candidate needs a rebuilt GUI before the installer lifecycle.
- Status: fixed (after the candidate)

### FIX-176: motion, ide-editor, ide-math, workspace-navigation and critical-point fail on the 2026-12-18 host with the candidate 1 executables that passed them on 2026-12-17

- Date: 2026-12-18
- Build: build-r3 at 9a148d8f (final candidate, GUI sha256 58b0c7a8...) and build-r3-c1 at f60a497b (candidate 1, GUI sha256 f89a62ae...)
- Kind: unclear (host-dependent route results)
- Tried: the final matrix (`-Retry 0 -Parallel 2 -Minimized`, run 20261217-200122-45ae4249) and serial reruns (`-Parallel 1`) of each new failure on the final candidate (build-r3/matrix-recheck) and on candidate 1 (build-r3/c1-recheck, c1-recheck2).
- Observed: candidate 1 passed motion 46/47, ide-editor 104/104, ide-math 62/62, workspace-navigation 181/181 and critical-point 69/69 in its 2026-12-17 matrix. On 2026-12-18 the same candidate 1 executable fails the same checks as the final candidate: motion 36/46 (workspace pill and crossfade 0 ms, rail edge and drawer line do not travel), ide-editor 102/104 (no Editor ribbon group folds at 1600 px), ide-math 59/62 (Preview pixel checks), workspace-navigation 180/181 (Down/Enter in the rail), critical-point 65/69 (Show mode, Restore). The final candidate's critical-point rerun failed one different check (Classify the stretched catenoid). The keyboard-focus checks in usability, sketch and workspace-visual ("main window active", "window active with focus") also fail while the desktop is in use by other foreground programs; minimized route windows cannot take the foreground then. Screens: 2560x1440 primary plus 1920x1080 at x=3840; client-area animation on.
- Expected: route results that depend only on the executable, or a recorded host precondition (idle desktop, monitor layout) in the runner.
- Session: relay 46, 2026-12-18
- Triage: not a candidate regression (the unchanged candidate 1 binary reproduces every failure). Cause in the host state not found; rerun these routes on an idle desktop with the 2026-12-17 monitor layout before release.
- Status: Fixed in 3a035e58. Host condition: minimized windows (motion, ide-math, workspace-navigation). The runner starts routes that need painting off the desktop and records it. ide-editor was fixed in 09770005 and critical-point in fe945348. [checks](validation/fix-ledger/motion-focus-layout/checks.txt)

### FIX-177: Editor Run sel. sends a datafile line such as `constraint 1` to the command prompt, which refuses it with ERROR 3988

- Date: 2026-12-18
- Build: build-r3 at 9a148d8f (final candidate)
- Kind: unclear (Editor run availability)
- Tried: ui-sweep in the final matrix (run 20261217-200122-45ae4249), empty context, Editor ribbon `Run sel.` with no selection.
- Observed: the caret line of the open document, `constraint 1`, is sent as a command; the engine prints "syntax error" and ERROR 3988 "Illegal command syntax" at READY_MAIN. In candidate 1 the sweep never fired this button ("control vanished before firing"), so the case was not exercised before; `EditorWorkspace::runSelection` (gui/ide/editorworkspace.cpp) runs the selection or caret line without checking that it is command text. `Run proc` is disabled with a reason off a procedure line.
- Expected: either Run sel. refuses a datafile-section line before the engine with a reason, or the sweep treats the engine's refusal of a user-chosen line as the expected answer. This is a product choice for the user.
- Session: relay 46, 2026-12-18
- Triage: not a regression of engine or dispatch; the engine refusal is correct. Left open for the choice above.
- Status: Fixed (92ed68df, [run reason checks](validation/fix-ledger/run-reasons/checks.txt))
<!-- SE-FIT branch entries: recorded as FIX-141..144 on claude/admiring-dirac-vdqef6, renumbered FIX-178..181 when main was merged on 2026-12-19. -->

### FIX-178: Limit search charges settled attempts again at host shutdown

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

### FIX-179: Package verification rejects the startup filename answer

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
- Merge 2026-12-19: duplicate of FIX-175 on main. The merged verify_package.cpp keeps main's write probe and private snapshot directory plus this entry's mismatched prompt id check.
- Session 21: In progress then Implemented with prompt-targeted reply, mismatched id rejection and private temporary files. [Verification](validation/se-fit-1a/checks.txt) staged 25/25, startup 170/170 after fixture correction, files 116/116 and workflow 79/79. Installed verification pending.
- Status: Verified

### FIX-180: Undo after typed refine leaves 96 facets in model-history verification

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
- Cause: the automatic `autodisplay on` started while the Restore question was open, and History then dropped the accepted restore without a message.
- Status: Fixed in 70264eb0, [undo after refine checks](validation/fix-ledger/undo-after-refine/checks.txt)

### FIX-181: Cold sweep replacement exceeds remaining worker time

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

### FIX-182: Light theme Browser feature check boxes draw as solid black squares

- Date: 2026-12-19
- Build: claude/admiring-dirac-vdqef6 18b76bd8 merged with main 59aeed97 plus SE-FIT 34 edits (also seen on 4531e6d6 plus session 33 edits)
- Kind: broken
- Class: application
- Recorded class: visual
- Origin: unknown
- Session: SE-FIT 34
- Card: SE-FIT screen 01
- Tried: limit-search route with EVOLVER_VERIFY_LIMIT_SETUP=1, QT_SCALE_FACTOR=0.6666666667 (DPR 1), dark capture then Theme::setOverride(Light).
- Observed: in 01-light the Browser rows Tank and Gas show filled black squares for their checked state. The dark capture looks normal.
- Expected: themed check indicators in light, matching the rest of the light palette.
- Workaround: None. Cause unknown; may be limited to a runtime theme switch.
- Evidence: [Session 34](validation/se-fit-1a/screens.md), fit34/k100 and fit33/setup 01-light.png.
- Status: Fixed (c61cddf8, c8598f2f, [browser and tank checks](validation/fix-ledger/browser-tank/checks.txt))

### FIX-183: Design preview draws the domed tank as an opaque dark upper hemisphere

- Date: 2026-12-19
- Build: same as FIX-182
- Kind: broken
- Class: application
- Recorded class: visual
- Origin: unknown
- Session: SE-FIT 34
- Card: SE-FIT screen 01
- Tried: G-2 design (domed tank radius 1, length 0, gas sphere radius 0.4) in Study, Limit search, both themes at DPR 1 and 1.5.
- Observed: the upper half of the tank wall is a solid dark shell over the gas, only the lower half shows mesh lines. The gas and event plane stay visible through it.
- Expected: a translucent or wire tank wall in both halves, as in approved screen 01, so the gas and plane read clearly.
- Workaround: None.
- Evidence: [Session 34](validation/se-fit-1a/screens.md), fit34/k100 01-dark.png and 01-light.png.
- Status: Fixed (c61cddf8, [browser and tank checks](validation/fix-ledger/browser-tank/checks.txt))

### FIX-184: fluid_solve plain-gradient energy-change stop certifies a creeping tilted bubble as converged

- Date: 2026-12-21
- Build: bin/evolver-mcp.exe and bin/evolver.exe (s50 MCP host, s35 CLI)
- Kind: broken
- Class: numerical
- Origin: existing
- Recorded origin: generator default schedule (evolve.converge single-step stop after plain gradient)
- Session: SE-FIT 51
- Card: SE-FIT A5 (limit_family_find real-engine smoke)
- Tried: limit_family_find smoke (build-gui/fit50/family_smoke.py), domed tank radius 1 with gas sphere 0.4, gravity rotated 10 deg about y, plane 0.413, bracket probes Bo 0.3125 (p00) and 0.5 (p01). Continued each solved.dmp in the CLI with `U` and a 1e-10 per-step stop (build-gui/fit51/cg.cmd, mz.cmd).
- Observed: p00 stopped after 1222 steps with |dE| < 1e-7 and was recorded converged at E 2.05805091735014, gas moment_x 0.0342. Conjugate-gradient continuation reaches E 2.05214806640255, moment_x 0.1582 (energy 5.9e-3 lower; the bubble climbs the tilted dome). p01 hit the 5000-step cap at |dE| 1.7e-7 (E 2.05285151779552); CG reaches 2.04554219918533. Max z moved 7.2e-4 (p00) and 1.2e-3 (p01): both stayed on their side of the plane, so the bracket held here, but the convergence flag was wrong for p00. The generator's 11-energy window (span <= 1e-7, plain gradient) did not pass in 2000 steps on either dump, so it stays honest but does not finish.
- Expected: a probe marked converged is at equilibrium within the stated tolerance; a slow sliding mode must not pass the certificate (SE-FIT-PLAN common contracts: converged means solver convergence, reported honestly).
- Workaround: study conjugate_gradient on (CG approach, plain certificate) for tilted families; check with a CG continuation of the solved dump.
- Evidence: build-gui/fit51/cg.log, cg00.log, mz-p00.log, mz-p01.log, win-p00.log, win-p01.log.
- Triage: reproduced
- Status: Fixed (f29cb4bf, [solve stop checks](validation/fix-ledger/solve-stop/checks.txt))

### FIX-185: Limit search setup fails three visible-reason checks

- Date: 2026-12-21
- Build: d55ce4e5 with session 60 route, before and after panel change
- Kind: broken
- Class: risk
- Origin: existing
- Session: SE-FIT 60
- Card: SE-FIT A5
- Tried: Off-desktop limit-search with EVOLVER_VERIFY_LIMIT_SETUP=1 and QT_SCALE_FACTOR=0.6666666667.
- Observed: The combined disabled Run and fully visible reason check fails for nonfinite input, bracket order and worker limits. The failing condition within that check is still unknown.
- Expected: Invalid inputs disable Run and show the complete reason.
- Evidence: [Session 60 checks](validation/se-fit-2/checks.txt), build-gui/fit60/red and green.
- Status: Fixed (69b4483c, [run reason checks](validation/fix-ledger/run-reasons/checks.txt))

### FIX-186: Revealed family log precedes its controls in keyboard order

- Date: 2026-12-22
- Build: 6815a3db with session 109 limit-search assertions
- Kind: broken
- Class: application
- Origin: feature
- Session: SE-FIT 109
- Card: SE-FIT A5
- Tried: Open a qualified endpoint preview in compact Compare traces.
- Observed: The focus chain led from JSON to the transcript and from Upper log to Detach.
- Expected: JSON, Lower log, Upper log, transcript.
- Evidence: [Session 109 checks](validation/se-fit-2/checks.txt), bounds/base then fixed/base and fixed/scaled with explicit QWidget tab order.
- Status: Verified

### FIX-187: A stale family attempt masks a verified endpoint log

- Date: 2026-12-22
- Build: 2771ae38 with session 112 assertions
- Kind: broken
- Class: application
- Origin: feature
- Session: SE-FIT 112
- Card: SE-FIT A5
- Tried: Point the lower attempt to the upper run, keeping its original digest.
- Observed: Upper stopped at the stale digest and reported verification failure.
- Expected: Lower unavailable and Upper verified against its own probe.
- Evidence: [Session 112 checks](validation/se-fit-2/checks.txt)
- Status: Verified

### FIX-188: Compact family CSV preview hides selected reverse case

- Date: 2026-12-22
- Build: evolver-gui s129 based on bc5fe37d
- Kind: broken
- Tried: limit-search setup, 1000 px client, recorded reverse midpoint 30 deg, Preview CSV.
- Observed: Table shows rows 5 through 9 in both themes. Selected reverse 30 deg remains current outside the viewport.
- Expected: Screen 05 selection stays visible alongside CSV for comparison.
- Workaround: Scroll table back to reverse 30 deg.
- Session: SE-FIT 129
- Capture: build-gui/fit129/settled/limit-search/05-reverse-fallback-dark-1000-csv-start.png
- Triage: reproduced
- Evidence: [Session 130 checks](validation/se-fit-2/checks.txt)
- Status: Verified

### FIX-189: Reverse flagged plot selection clips the current table row

- Date: 2026-12-22
- Build: evolver-gui 5e7106a0 with saved history probe
- Kind: broken
- Class: application
- Origin: existing
- Tried: Select saved reverse flagged family and press Right 11 times on the plot.
- Observed: Current reverse 30 deg cell extends below viewport in both themes at all three widths.
- Expected: Entire current cell visible after flagged pair appears.
- Workaround: Scroll table down manually.
- Session: SE-FIT 134
- Capture: build-gui/fit134/table.png
- Triage: reproduced
- Evidence: [Sessions 134 and 135 checks](validation/se-fit-2/checks.txt)
- Status: Verified

### FIX-190: Design footer reads a deleted owner during repeated Apply

- Date: 2026-12-22
- Build: evolver-gui bcb405a5
- Kind: broken
- Class: application
- Origin: existing
- Tried: Run fluid-results, refuse replacement of sessile.generated.fe and apply again.
- Observed: Access violation after 11 checks in DesignDockScroll::sync during takeWidget. The row awaiting deferred deletion retained a raw pointer to its destroyed owner.
- Expected: Rebuilding the form safely hides obsolete footer actions.
- Session: SE-FIT 179
- Triage: Reproduced under GDB. Store QPointer<QWidget> so a destroyed owner resolves to null.
- Evidence: [Merged checks](validation/se-fit-integration/checks.txt), fluid-results 220/220 after correction.
- Status: Verified

### FIX-191: consistency.ps1: ledger check stops session-close at FIX-059

- Date: 2026-12-22
- Build: none (PowerShell tooling at 095d733f)
- Kind: broken
- Class: harness
- Origin: existing
- Tried: Run tools/development/consistency.ps1, which session-close.ps1 calls last.
- Observed: Throws at the first entry whose status is not a known word, so the remaining ledger, route and whitespace checks never run.
- Expected: Every status starts with a word from WORKFLOW.md and the script completes.
- Error text: Missing or invalid status FIX-059 qualified on branch architecture-review (N2b, 2026-12-16)
- Workaround: Run layout.ps1 and git diff --check directly.
- Session: Claude Code, 2026-12-22 (repository layout cleanup)
- Triage: FIX-059 needs its owner to choose a status. Later entries may fail the same check.
- Resolution: thirteen entries used a word outside WORKFLOW.md (FIX-059, 182-184, 192-196, 233, 284, 333, 334). They now use the allowed words and keep the original on a "Recorded" line. The allowed words did not change, and consistency.ps1 completes. See [baseline checks](validation/fix-ledger/baseline/checks.txt).
- Status: Fixed (c4ea8ca1, [baseline checks](validation/fix-ledger/baseline/checks.txt))

### FIX-192: Limit search Results dock evidence spreads apart and overflows

- Date: 2026-12-23
- Build: bin/evolver-gui.exe of 2026-12-22 20:05 (before SE-FIT A2.1) and the A2.1 build, same failures
- Kind: visual
- Class: application
- Recorded class: product
- Origin: existing
- Tried: Ran --verify-limit-search at display scale 1.5 and 1, window 1600x960 off the desktop.
- Observed: Large gaps separate the endpoint, solver and file rows, so the dock scrolls. Checks "03 ... details fit dock", "03-dark accessible limitReload" and "focus limitInput" at 1000 and 1280 fail.
- Expected: Rows stay together and fit, as in the 2026-12-21 route on 8ca76c2a (se-fit-1a/checks.txt, session 47).
- Error text: none
- Workaround: Scroll the dock.
- Session: Claude Code, 2026-12-23 (relay A2.1)
- Triage: The older exe fails the same checks on a saved signed Bo record, so the volume adapter is not the cause. The change that caused it lies between 8ca76c2a and that exe; not bisected.
- Resolution: The Results tab widget took the height of its tallest page (Export STL, merged bcb405a5). It now sizes to the current page (gui/fluid/resultspanel.cpp). --verify-limit-search passes 1639/1639.
- Status: fixed

### FIX-193: Export STL and Sequence routes fail their client-size checks

- Date: 2026-12-23
- Build: build-gui evolver-gui.exe with and without the FIX-192 change, same failures
- Kind: verification
- Class: harness
- Recorded class: test
- Origin: existing
- Tried: regressions.ps1 -Routes stl-export,sequence at display scale 1.5.
- Observed: Six checks fail in each route, screen12-* and screen13-* at 1440, 1280 and 1000, dark and light. All other checks pass (139/145, 119/125).
- Expected: Both routes pass.
- Error text: none
- Workaround: none
- Session: Claude Code, 2026-12-23 (relay A2.2)
- Triage: Not caused by SE-FIT A2.2. The check combines several conditions; which one fails was not determined.
- Triage: The size part fails: the captures are compared in pixels and the display is at 150 %. The windows are right, the setup was not.
- Status: Fixed (96ba96bb, [display scale checks](validation/fix-ledger/display-scale/checks.txt))

### FIX-194: MCP path policy does not follow Windows directory junctions

- Date: 2026-12-23
- Build: build-mcp-gui evolver-mcp.exe, catalog 1.61
- Kind: tool
- Class: application
- Recorded class: product
- Origin: existing
- Tried: Replaced a project folder with a junction to a folder outside the project, then checked a saved queue that reads it.
- Observed: Policy::canRead accepted the path, because QFileInfo::canonicalFilePath keeps the junction path in Qt 6.8.3.
- Expected: A path that leads outside the allowed roots is refused.
- Error text: none
- Workaround: Case queues resolve the final path themselves (gui/mcp/casequeue.cpp, finalPath). Other tools do not.
- Session: Claude Code, 2026-12-23 (relay B4)
- Triage: Move finalPath into Policy and check hosts whose project folder is itself behind a junction.
- Status: Fixed in 01245cca, [chat and path checks](validation/fix-ledger/chat-and-paths/checks.txt)

### FIX-195: Seed sweep rebuilds the applied Report controls

- Date: 2026-12-23
- Build: build-gui evolver-gui.exe at 7ddd0146
- Kind: gui
- Class: application
- Recorded class: product
- Origin: existing
- Tried: The fluid-vanes route in its child mode (EVOLVER_FLUID_VANES_CHILD=1, QT_SCALE_FACTOR=0.6666666667), three times.
- Observed: "private progress retains the applied Report controls", "private completion retains the applied Report controls" and "first Report selection builds controls and retains values" fail each time. The timing line reads "designResultsDock 60 ms exposed 1", a full panel rebuild.
- Expected: Only the Sweep tab changes ("designResultsDock Sweep 33 ms; Report retained"), as in the executable of 2026-10-30 in build-mcp-gui.
- Error text: none
- Workaround: none needed; results are correct, but the Report tab loses its controls.
- Session: Claude Code, 2026-12-23 (relay B5)
- Relay D1 (2026-12-23): the full route gives 260 pass and 7 fail, the same at 0c9d9016 and 08357f35. New among them: "unchanged rows retain private Sweep widgets", "cancellation at completed-child boundary preserves finalized rows", "no next seed after stdout drain" and an event-loop gap of 112 ms against 100.
- Triage: The three failures remain with sweeppanel.cpp from d0a62d17. The change that introduced them was not found; find who calls refreshDesignPanels during a private run.
- Cause: the sweep-only refresh wanted exactly two Results tabs; Export STL (bce49bc5) and Sequence (1e0c2f89) made it rebuild the whole panel.
- Status: Fixed (4ffac797, 473f1ac1, [seed sweep checks](validation/fix-ledger/seed-sweep-report/checks.txt))

### FIX-196: Two chats started in the same millisecond share one transcript

- Date: 2026-12-23
- Build: build-gui evolver-gui-unit.exe, relay C4
- Kind: gui
- Class: application
- Recorded class: product
- Origin: existing
- Tried: evolver-gui-unit chatQueue, 40 runs.
- Observed: "the next message starts a new transcript" fails in 7 of 40 runs.
- Expected: Every new chat has its own session ID and transcript.
- Error text: none
- Workaround: none needed; a user cannot end a chat and start another within one millisecond.
- Session: Claude Code, 2026-12-23 (relay C4)
- Triage: gui/assist/chatqueue.cpp:96 builds the ID from the time to the millisecond. Add a counter or a UUID part.
- Status: Fixed in 01245cca, [chat and path checks](validation/fix-ledger/chat-and-paths/checks.txt)

### FIX-197: Reciprocal powers reverse the gradient and mix up Hessian indices

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Compare (x+2*y)^(-1) and 1/(x+2*y) at (1,0).
- Observed: INV_NODE divides the incoming gradient by the square without negation. Its second derivative multiplies component i by itself even for a mixed entry. The two off-diagonal results are 2 and 8.
- Expected: The quotient rule gives gradient (-1,-2) and both mixed entries equal to 4. Compare DIVIDE_NODE at src/eval_sec.c:599-620.
- Evidence: src/yexparse.c:3749-3759, src/eval_all.c:885-891, src/eval_sec.c:1001-1013
- Workaround: Use explicit division by the expression.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: the gradient of u^(-1) had the wrong sign and each mixed partial used one component twice. Both evaluators now follow the quotient rule.
- Status: Fixed (8f6d0169, [power checks](validation/fix-ledger/power-derivatives/checks.txt))

### FIX-198: General powers give the wrong curvature even for a positive base

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Differentiate x^0.5 twice at x=1 and compare sqrt(x).
- Observed: POW_NODE adds the y/x² term instead of subtracting it. The result is 0.75. It also multiplies the base Hessian by log(abs(x)) where the exponent Hessian belongs. At x=1 the latter error is hidden.
- Expected: The second derivative is -0.25. Also compare 2^(x^2) at zero, whose curvature is 2 log(2).
- Evidence: src/yexparse.c:3714-3796, src/eval_sec.c:700-734
- Workaround: Use sqrt(x) for the square root and check other powers independently.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: x^0.5 at 1 had curvature 0.75, and 2^(x^2) at 0 had none. Both evaluators now take their partial derivatives from power_partials().
- Status: Fixed (8f6d0169, [power checks](validation/fix-ledger/power-derivatives/checks.txt))

### FIX-199: A parameterized square at zero retains the base derivatives

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Take x^p at x=0 with a non-optimizing runtime parameter p=2. Compare the literal square.
- Observed: Neither y>2 nor y<2 runs. The second-order evaluator keeps the incoming slope 1 and curvature 0. With p=1 it takes error 2005 even for a linear function.
- Expected: The square has slope 0 and curvature 2, matching SQR_NODE at src/eval_sec.c:756-763. The identity has slope 1 and curvature 0.
- Evidence: src/eval_sec.c:704-715, src/eval_all.c:637-650, src/yexparse.c:3734-3747
- Workaround: Use a literal square or x*x when p is fixed at 2.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: the base derivatives stayed for exponent 2, and exponent 1 gave error 2005. A zero base now gives the exact derivatives, or an error where they are infinite.
- Status: Fixed (8f6d0169, [power checks](validation/fix-ledger/power-derivatives/checks.txt))

### FIX-200: atanh yields a non-real value in second-order evaluation

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Compare atanh(x) at x=0 in all three evaluators. Also trace x=-2 and a folded literal.
- Observed: The Hessian path takes log(x-1) throughout the accepted interval. The gradient path checks only the upper bound and reports an Acosh error there. Constant folding skips both bounds.
- Expected: atanh(0) is zero. The scalar evaluator uses log(1-x) and rejects both endpoints and everything outside them with error 2559.
- Evidence: src/eval_sec.c:975-990, src/eval_all.c:822-829, src/evaltree.c:1874-1888, src/yexparse.c:3417-3425
- Workaround: For interior arguments use (log(1+x)-log(1-x))/2.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: atanh(0) was nan in the second-order evaluator, and the gradient evaluator accepted -1 and below. All paths now use the library function and report both ends of the domain, also for literals.
- Status: Fixed (50c5e5c7, [inverse function checks](validation/fix-ledger/inverse-functions/checks.txt))

### FIX-201: tanh of a finite argument can become NaN only at runtime

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Compare tanh(400) with tanh(x) at x=400 in double precision.
- Observed: The scalar path squares exp(400). Both numerator and denominator overflow. The other paths use exp(400) and its reciprocal, which remain finite here. At 800 the exponential itself also overflows.
- Expected: The value rounds to 1 at both inputs. Constant folding and evaluation should agree.
- Evidence: src/evaltree.c:1852-1855, src/yexparse.c:3402-3410, src/eval_all.c:798-804, src/eval_sec.c:933-942
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: nan from 400 in eval() and from 710 in the other paths. All paths now use the library tanh, with derivatives from 1/cosh.
- Status: Fixed (50c5e5c7, [inverse function checks](validation/fix-ledger/inverse-functions/checks.txt))

### FIX-202: asinh loses large negative arguments through cancellation

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Compare asinh(-1e10) and -asinh(1e10) in double precision.
- Observed: All four paths form x+sqrt(x*x+1). The unit increment disappears at 1e20, leaving log(0) for the negative input.
- Expected: Odd symmetry gives a finite value of about -23.719. See doc/syntax.htm:409-410.
- Evidence: src/yexparse.c:3432-3440, src/evaltree.c:1857-1859, src/eval_all.c:806-811, src/eval_sec.c:945-954
- Workaround: For this negative range evaluate -asinh(-x).
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: asinh(-1e10) was -inf and asinh(-1e5) had 7 correct digits, in all paths. real_asinh() now serves all four.
- Status: Fixed (50c5e5c7, [inverse function checks](validation/fix-ledger/inverse-functions/checks.txt))

### FIX-203: asin at either endpoint divides by zero in the gradient evaluator

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace asin(x) at x=1 with a second independent coordinate.
- Observed: The gradient guard accepts equality. Dividing all partials by zero gives an infinite active component and 0/0 in the unrelated coordinate.
- Expected: A real scalar value exists but the derivative is singular. Report it consistently with the Hessian guard and the adjacent acos gradient.
- Evidence: src/eval_all.c:844-856, src/eval_sec.c:865-880
- Workaround: Keep derivative evaluations strictly inside the domain.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: the gradient at 1 was infinite. It is now error 2579, as for acos and the Hessian. The clamped value outside [-1,1] is documented and stays.
- Status: Fixed (50c5e5c7, [inverse function checks](validation/fix-ledger/inverse-functions/checks.txt))

### FIX-204: Constant idiv bypasses the converted-divisor check

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Compare folding 7 idiv 0.5 with using a parameter equal to 0.5.
- Observed: Both casts truncate toward zero. Constant folding performs C integer division by zero with undefined behavior. The ordinary evaluator detects the converted zero and raises error 1261.
- Expected: Reject a zero integer divisor before division on both paths. Keep 7 idiv 2 equal to 3.
- Evidence: src/yexparse.c:4006-4016, src/evaltree.c:1711-1723, doc/syntax.htm:317-318
- Workaround: Check the truncated divisor before evaluating.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: the CLI ended with a division fault. A literal divisor that converts to zero is now error 8758.
- Status: Fixed (b191dff9, [literal and run-time checks](validation/fix-ledger/constant-domains/checks.txt))

### FIX-205: imod tests the raw divisor before dividing by its floor

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Compare 7 imod 0.5 with 7 imod 0 and a variable divisor of 0.5.
- Observed: The runtime guard accepts 0.5 but the denominator becomes zero. The formula can produce NaN. Constant folding has no zero check at all.
- Expected: Check the floored denominator required by doc/syntax.htm:321-322 and report a zero modulus. A negative fraction floors to -1 and remains valid.
- Evidence: src/yexparse.c:3984-3996, src/evaltree.c:1695-1709, src/eval_all.c:581-591, src/eval_sec.c:639-651
- Workaround: Require floor(divisor) != 0.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: nan as a literal and in all three evaluators. All four now test floor(divisor), and the manual says so.
- Status: Fixed (b191dff9, [literal and run-time checks](validation/fix-ledger/constant-domains/checks.txt))

### FIX-206: Curvature attributes overwrite the previous derivative operand

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace x+mean_curvature on a vertex. Repeat with the squared mean curvature attribute.
- Observed: Both derivative evaluators write the attribute into the current slot and clear its derivatives. The following addition pops again with one operand missing.
- Expected: Each attribute must push one value, as in scalar evaluation and the neighboring length case. The explicit x term must retain its derivative.
- Evidence: src/command.yac:2874-2877, src/evaltree.c:2072-2077, src/evaltree.c:2093-2098, src/eval_all.c:894-908, src/eval_sec.c:1074-1088
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: x + mean_curvature gave no force. Only a quantity defined inside backquotes can name these attributes. Both evaluators now push the value, with zero derivatives.
- Status: Fixed (39633cc0, [derivative checks](validation/fix-ledger/attribute-derivatives/checks.txt))

### FIX-207: Body-side selectors vanish from differentiated facet integrands

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace frontbody*x on a facet with front body 1. Repeat on the opposite side with backbody.
- Observed: Both derivative switches handle BODY only. Allowed facets and string edges take the zero default. A nonzero scalar coefficient disappears from the force and Hessian paths.
- Expected: Use the same oriented body as scalar evaluation. A coefficient of 1 should preserve the x derivative. Include an unoccupied side as a control.
- Evidence: src/yexparse.c:4680-4685, src/evaltree.c:2360-2394, src/eval_all.c:1121-1146, src/eval_sec.c:1336-1362
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced on facets and string edges, for a quantity defined inside backquotes. side_body_number() in src/evaltree.c now serves all three evaluators.
- Status: Fixed (39633cc0, [derivative checks](validation/fix-ledger/attribute-derivatives/checks.txt))

### FIX-208: Incomplete elliptic F has inconsistent parameter gradients

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Compare the m partial of incompleteEllipticF(phi,m) at phi=pi/4 and m=0.5.
- Observed: The first-order helper uses +E/(2(m-1)m) where the second-order helper uses its negative. The difference is -4E here. The first-order result is negative.
- Expected: The integrand (1-m sin²(t))^(-1/2) increases with m on this interval. Both derivative paths must give the same positive partial.
- Evidence: src/userfunc.c:613-619, src/userfunc.c:648-665, src/eval_all.c:674-682, src/eval_sec.c:1036-1052
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: at phi=pi/4, m=0.5 the slope was -2.8997 and the quadrature gives 0.0930. Both evaluators now use one symmetric integral.
- Status: Fixed (6f7bef33, [quadrature checks](validation/fix-ledger/elliptic-f/checks.txt))

### FIX-209: Incomplete elliptic F uses the wrong harmonic in the zero-parameter Hessian

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Compare the second m derivatives of incompleteEllipticF and incompleteEllipticE at m=0 and phi=pi/4.
- Observed: The F expression ends in sin(2*phi) after already subtracting 8 sin(2*phi). This adds 3/128 to the expected result at this angle.
- Expected: Differentiating the integrands twice gives F_mm = -3 E_mm at zero. The final term is sin(4*phi). A half-period endpoint alone hides the error.
- Evidence: src/userfunc.c:659-662, src/userfunc.c:633-636
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: 0.05683 at phi=pi/4, m=0, and the quadrature gives 0.03339. The last term is sin(4*phi) now, and values of m close to 0 no longer lose their digits.
- Status: Fixed (6f7bef33, [quadrature checks](validation/fix-ledger/elliptic-f/checks.txt))

### FIX-210: Incomplete elliptic F misses the negative side of its real domain check

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace m=4 with phi=pi/4 and then phi=-pi/4.
- Observed: The positive input raises error 2425. The negative input passes the one-sided test and supplies -sqrt(2) to asin.
- Expected: Both inputs violate m*sin(phi)^2 <= 1 as stated in error 2425. Also check a valid negative amplitude.
- Evidence: src/userfunc.c:563-570, src/userfunc.c:419-425
- Workaround: Check the absolute value of sqrt(m)*sin(phi) before use.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: phi=-pi/4, m=4 gave nan. The check uses the absolute value. Amplitudes beyond pi/2 with m > 1 are errors too, and m = 1 gives asinh(tan(phi)) instead of phi.
- Status: Fixed (6f7bef33, [quadrature checks](validation/fix-ledger/elliptic-f/checks.txt))

### FIX-211: Boolean expressions can contribute a spurious force and curvature

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace (1 && x^2) at x=2, then compare (0 && x^2).
- Observed: CONJUNCTION_END_NODE copies the entire right operand and normalizes only its value. On the evaluated branch the value is 1 with slope 4 and curvature 2. Short-circuited results have zero derivatives.
- Expected: The scalar result in src/evaltree.c:1631-1637 is locally constant. Both derivative orders should vanish away from the truth transition.
- Evidence: src/command.yac:3274-3275, src/yexparse.c:4602-4615, src/eval_all.c:496-518, src/eval_sec.c:538-560
- Workaround: Use an explicit conditional returning 1 or 0.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: (1 && x^2) gave a force of -0.8 at x = 0.4. The end of && and || now clears the derivatives in both evaluators.
- Status: Fixed (39633cc0, [derivative checks](validation/fix-ledger/attribute-derivatives/checks.txt))

### FIX-212: Constant log and real modulus bypass zero-domain diagnostics

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Compare log(0) and 3 % 0 with the same expressions using a zero parameter.
- Observed: The log fold tests only negative arguments. The real modulus fold divides by zero without any guard. Both can put a non-finite constant in the tree.
- Expected: Use the runtime checks for nonpositive logarithm arguments and zero modulus bases. Keep log(1) and 3 % 2 valid.
- Evidence: src/yexparse.c:3331-3339, src/yexparse.c:3962-3974, src/evaltree.c:1890-1902, src/eval_all.c:564-579
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: -inf and nan. The literals are now errors 1425 and 8756.
- Status: Fixed (b191dff9, [literal and run-time checks](validation/fix-ledger/constant-domains/checks.txt))

### FIX-213: Zero folding discards required denominator evaluation

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Trace 0/x at x=0 and compare a runtime numerator of zero.
- Observed: The parser removes the entire denominator subtree when the numerator is a literal zero. The division guard can never run, even at a zero denominator.
- Expected: Constant 0/0 raises error 1441. Substitution of a zero divisor should preserve the domain diagnostic. A nonzero denominator should still give zero.
- Evidence: src/yexparse.c:3927-3958, src/eval_sec.c:599-606
- Workaround: Check the denominator explicitly.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced in all three evaluators, and also for 0*f(x) with f outside its domain. 0/x is no longer folded, and a literal zero factor removes only operands that cannot fail.
- Status: Fixed (b191dff9, [literal and run-time checks](validation/fix-ledger/constant-domains/checks.txt))

### FIX-214: Power at zero changes value or error by exponent spelling

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. At x=0 compare x^0 and x^p with p=0. Repeat with exponent -2.
- Observed: The literal zero exponent becomes 1 after warning 1432. The runtime exponent returns 0. At -2 the integer operator signals error 1262 but POW_NODE substitutes 1e30. A derivative evaluation rejects the latter input.
- Expected: Equivalent exponent values need a consistent zero-base convention across paths, including a clear failure for undefined negative powers.
- Evidence: src/yexparse.c:3721-3726, src/yexparse.c:3749-3779, src/evaltree.c:1725-1765, src/eval_all.c:637-650
- Workaround: Exclude zero bases for nonpositive powers.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced. 0^0 is 1 and a negative power of zero is an error, for literal and runtime exponents in all evaluators.
- Status: Fixed (8f6d0169, [power checks](validation/fix-ledger/power-derivatives/checks.txt))

### FIX-215: Integer-power Hessian coefficient overflows before conversion to REAL

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace x^50000 at x=1 with 32-bit int.
- Observed: The product of the two integer factors n and n-1 is evaluated before multiplication by f2. The value 2499950000 exceeds INT_MAX, causing signed overflow even though the base and all intermediate powers are 1.
- Expected: The finite second derivative is 2499950000. Check the neighboring exponent 46000 as a control.
- Evidence: src/yexparse.c:3782-3786, src/eval_sec.c:677-696
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced. The coefficient is computed in REAL, and x^50000 at 1 has second derivative 2499950000.
- Status: Fixed (8f6d0169, [power checks](validation/fix-ledger/power-derivatives/checks.txt))

### FIX-216: A failed dump can silently replace a good file with partial output

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Follow an existing dump target through an output failure after the file opens, including a final flush failure.
- Observed: Opening with w truncates immediately. Section writes, outstring flushes and the final close are unchecked. A late I/O error can return normally without a usable dump.
- Expected: Report write and close failures. A failed replacement should leave the last complete surface available. Verify both an early write failure and a delayed close failure.
- Evidence: src/dump.c:1618-1661, src/userio.c:28-47, doc/commands.htm:1072-1081
- Workaround: Dump to a fresh name and verify reload before retiring the previous copy.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced with injected faults and a real file size limit. A dump is written to a temporary file beside the target and replaces it only after every write, the flush, the sync and the close succeed. Failures report error 8746 or 8747 and leave the old file unchanged.
- Status: Fixed (bb63ef87, fb957f98, [dump checks](validation/fix-ledger/dumps/checks.txt))

### FIX-217: Default dump filename can lose its suffix or termination on long paths

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Trace a no-argument dump with a 95-character datafilename and compare 94 characters.
- Observed: The source allows 1000 bytes. The local 100-byte name copies at most 95 bytes with strncpy and does not terminate a full copy before appending .dmp. The MPI suffix needs additional space.
- Expected: Construct the complete documented name or return a length diagnostic before opening a file.
- Evidence: src/extern.h:23, src/variable.c:321, src/dump.c:1603-1616, doc/commands.htm:1079-1081
- Workaround: Specify a short explicit dump name.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced from 96 characters on. `dump` and `d` now build the default name in a buffer that holds any datafile name and the suffixes.
- Status: Fixed (bb63ef87, [dump checks](validation/fix-ledger/dumps/checks.txt))

### FIX-218: Dump re-enables a disabled Kraynik vertex pop setting

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Trace kraynikpopvertex off through bottom_dump and reload.
- Observed: The false flag selects toggle_save, which writes kraynikpopvertex on. The default is already on.
- Expected: The disabled setting should emit off via the adjacent toggle_save_off helper. Verify that on stays on too.
- Evidence: src/lexinit.c:238, src/dump.c:1568-1588, src/dump.c:2160, src/evalmore.c:3505-3506
- Workaround: Reapply kraynikpopvertex off after loading.
- Session: Codex static review, 2026-12-23
- Triage: Not reproduced by a run.
- Status: Invalid | The named build already writes kraynikpopvertex off, and both states reload, [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)

### FIX-219: Saved double coordinates and parameters can collapse to the same value

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Compare the default double representations of 1 and 1.0000000000000002 as vertex coordinates, parameters and expression constants.
- Observed: The 15-significant-digit formats print both as 1. Separate points or unequal parameters can coincide after reload. The field width of 17 does not increase precision.
- Expected: A restart should recover the original representable numbers. Compare parsed values for adjacent doubles, including boundary parameters.
- Evidence: src/dump.c:464-472, src/dump.c:1023-1054, src/exprint.c:2459-2467
- Workaround: Retain the original high-precision input.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: 336 of 370 test numbers changed on reload. Reals in dumps and listed expressions now use the fewest digits that read back as the same number, and all 370 reload exactly.
- Status: Fixed (bb63ef87, [dump checks](validation/fix-ledger/dumps/checks.txt))

### FIX-220: Expression printing regroups a power in the exponent

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Print and reparse x^(y^2) at x=2 and y=3.
- Observed: The outer power supplies equal precedence on both sides. SQR_NODE prints (y)^2 without grouping the whole exponent. The result x**(y)^2 associates to the left and gives 64.
- Expected: The source is 2^9 = 512. Also cover an exponent made by INV_NODE and one built from two variables.
- Evidence: src/exprint.c:2736-2750, src/exprint.c:2814-2820, src/exprint.c:3445-3464, src/command.yac:213, src/datafile.lex:1126
- Workaround: Store the exponent in a separate parameter when constant for the run.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: xx^(yy^2), xx^(yy^zz) and xx^(zz^(-1)) came back as 64, 64 and 0.25 instead of 512, 512 and 1.414. A power inside an exponent now keeps its parentheses.
- Status: Fixed (788b77ef, [printed expression checks](validation/fix-ledger/printed-expressions/checks.txt))

### FIX-221: Negative bases lose their grouping in printed powers

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Trace (-x)^4 through INTPOW_NODE and reload at x=2.
- Observed: CHS_NODE writes the leading minus without checking the parent precedence. The resulting -x^4 binds the power first and yields -16. Folded negative constants under a variable exponent are also printed bare.
- Expected: The grouped base gives 16. Include an odd exponent as a control because it can hide the error.
- Evidence: src/exprint.c:2459-2467, src/exprint.c:2742-2750, src/exprint.c:2982-2986, src/command.yac:212-213
- Workaround: For the fourth power use (x^2)^2.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: (-xx)^4 and (-2)^(yy+1) came back as -16 instead of 16. A negated term, a negative constant and a not keep their parentheses inside a stronger operator.
- Status: Fixed (788b77ef, [printed expression checks](validation/fix-ledger/printed-expressions/checks.txt))

### FIX-222: Printing a product can change integer division order

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Print x*(y idiv z) with x=2, y=3, z=2.
- Observed: The product passes the same precedence to its right operand. IDIV_NODE omits parentheses, so x*y idiv z reparses as (x*y) idiv z and gives 3.
- Expected: The source truncates 3/2 first and gives 2, following doc/syntax.htm:317-318.
- Evidence: src/exprint.c:65-67, src/exprint.c:2702-2719, src/exprint.c:3445-3464, src/command.yac:211
- Workaround: Keep the integer quotient in a separate variable.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: xx*(yy idiv zz) came back as 3 instead of 2. The right operand of + - * && || keeps its own grouping. Array subtraction had the same fault: a - (b - c) came back as a - b - c.
- Status: Fixed (788b77ef, [printed expression checks](validation/fix-ledger/printed-expressions/checks.txt))

### FIX-223: Printed comparisons can move the left comparison to the right

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Print (x<y)<z and substitute (1,2,3).
- Observed: Comparison operators use equal precedence on both sides and omit parentheses on the left. The grammar is right associative, so x<y<z is read as 1<(2<3), which is false.
- Expected: The source (1<2)<3 is true. Check nested comparisons on both sides of a parent comparison.
- Evidence: src/exprint.c:3397-3414, src/exprint.c:3445-3464, src/command.yac:203
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: (1<2)<3 came back as 0 instead of 1. A comparison on the left of another one now keeps its parentheses.
- Status: Fixed (788b77ef, [printed expression checks](validation/fix-ledger/printed-expressions/checks.txt))

### FIX-224: Replacing a capture can leave the old metadata beside a new PNG

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Follow an approved replacement of an existing capture pair. Let the PNG commit succeed and the sidecar commit fail.
- Observed: The tool reports an incomplete capture but removes the PNG only in the exclusive-create case. On replacement the earlier JSON can still name the old image digest, view and engine build beside the new image.
- Expected: A failed replacement should leave the previous pair intact or invalidate the stale sidecar. Check the digest and the remembered view after failure.
- Evidence: gui/mcp/tools_actions.cpp:136-163
- Workaround: Use a fresh capture name and retain the previous pair.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `mcpActions` unit suite on the unfixed build
- Status: Fixed (a4dd7946, [export pair checks](validation/fix-ledger/export-pairs/checks.txt))

### FIX-225: A failed table replacement can pair new data with old provenance

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Trace overwrite of an existing table and JSON pair with a failure committing the second file.
- Observed: The group explicitly rolls back newly created paths only. A replaced table survives the failure while the old provenance file can remain. The call returns an error despite changing the earlier export.
- Expected: Consumers need a coherent table and provenance pair after failure. Check both pre-existing and new destinations, including a second-file failure.
- Evidence: gui/mcp/tools_export.cpp:27-38, gui/mcp/tools_study.cpp:26-66, gui/mcp/tools_study.cpp:215-216
- Workaround: Export to a distinct name, then validate both outputs together.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `mcpExport` unit suite on the unfixed build
- Status: Fixed (a4dd7946, [export pair checks](validation/fix-ledger/export-pairs/checks.txt))

### FIX-226: Explicit element queries can report a partial ID list as complete

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Trace an accepted by-ID request for 64 allocated edges with valid endpoints. Compare a single ID.
- Observed: Each edge needs at least 33 tokens for the entry, its six identity fields and two endpoint references alone. Even 64*33 exceeds the 2048-token ceiling. A failed spend drops the entry and breaks, with more=false and next_offset=0. The MCP callback returns the page without checking cardinality.
- Expected: Return one ordered answer per ID, including invalid IDs, or explicitly refuse an unserviceable request. An outer detail_truncated flag does not accompany the isolated MCP page.
- Evidence: src/bridge.c:218-224, src/bridge.c:1069-1094, src/bridge.c:1213-1238, gui/protocol/protocol.c:129-138, gui/mcp/tools_core.cpp:206-230, planning/gui/protocol.md:941-978
- Workaround: Request one ID at a time and check the echoed ID.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: 23 of 64 edges with more=false. The engine now says more=true and gives the next index. The MCP tool asks for the rest, or fails.
- Status: Fixed (79cc1a4f and b341cfc1, [element page checks](validation/fix-ledger/element-pages/checks.txt))

### FIX-227: A packed ID wider than the engine type can resolve to another element

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. On a 32-bit element_id build, compare a valid packed vertex ID with that value plus 4294967296.
- Observed: Both requests pass unsigned 64-bit parsing. The cast to element_id discards the high bits before validation. The second request can return the first vertex as valid.
- Expected: Reject values not representable by the negotiated ID type. Preserve valid wide IDs on LONG_ID builds. See planning/gui/protocol.md:959-965.
- Evidence: src/storage.h:84-100, src/bridge.c:2213-2221, src/bridge.c:1222-1236, gui/mcp/tools_core.cpp:206-211
- Workaround: Check the advertised ID width and compare each reply with the full requested ID.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced. An ID wider than the engine type refuses the request.
- Status: Fixed (79cc1a4f, [element page checks](validation/fix-ledger/element-pages/checks.txt))

### FIX-228: String facet details and selection fingerprints stop at twelve corners

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Compare a closed 13-edge string facet with a 12-edge facet. Change a corner beyond the first twelve while retaining the starting incidence and lineage.
- Observed: The non-simplex walker stops after 12 incidences without an omission marker. The Inspector displays the prefix and the fingerprint includes only the returned vertex IDs. A change confined to the omitted suffix is invisible.
- Expected: Return the complete loop or explicitly flag partial topology and avoid treating that prefix as a full identity check.
- Evidence: src/bridge.c:1128-1139, gui/selection.cpp:60-80, gui/inspector.cpp:757-760, planning/gui/protocol.md:967-972
- Workaround: Check the complete oriented edge list in the model.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced. A loop over 12 edges, or an open one, is listed whole with a digest, which the fingerprint includes. Loops too long for a frame (about 3000 edges) say so.
- Status: Fixed (79cc1a4f and b341cfc1, [element page checks](validation/fix-ledger/element-pages/checks.txt))

### FIX-229: Published vertex valence reads a force accumulator on soap films

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace a cube vertex through local_calc_force and a subsequent vertex page. Compare the interpreter valence attribute.
- Observed: Force initialization clears the stored field. The increment sites are in the linear string force path. A soap-film vertex can therefore publish zero even when several edges meet there.
- Expected: The reported count should agree with the representation-specific topology or be marked unavailable. Preserve the read-only snapshot contract in planning/gui/protocol.md:954-957.
- Evidence: src/bridge.c:1051, src/skeleton.h:570-572, src/calcforc.c:284-289, src/stringl.c:119-120, src/evaltree.c:2125-2135, src/utility.c:1557-1580
- Workaround: Check connectivity independently of the stored field.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: 0 on every vertex, in the string model too. The count now comes from the topology and equals the valence attribute.
- Status: Fixed (79cc1a4f, [element page checks](validation/fix-ledger/element-pages/checks.txt))

### FIX-230: Differentiated simplex valence counts edges where scalar evaluation counts facets

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace valence*x on vertex 1 of simplex3.fe, which appears in four faces. Compare the ordinary evaluator.
- Observed: The scalar evaluator selects get_vertex_fvalence for SIMPLEX. Both derivative paths always walk the incident edge chain, which need not represent the incident simplices.
- Expected: Use the same facet count in all three paths. Check the x coefficient against 4 and retain edge counting on a soap film.
- Evidence: src/evaltree.c:2125-2135, src/eval_all.c:931-951, src/eval_sec.c:1111-1131, src/skeleton.c:353-366, src/utility.c:1557-1580, fe/simplex3.fe:10-22
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: force and stiffness 0 instead of the facet count. All evaluators share get_vertex_attr_valence().
- Status: Fixed (79cc1a4f, [element page checks](validation/fix-ledger/element-pages/checks.txt))

### FIX-231: State and CSV exports label string length as area and enclosed area as volume

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Compare state_get and body exports for a planar string model and a three-dimensional soap film.
- Observed: The unit maps always assign model_length^2 to total area and model_length^3 to body volume. In a string model total_area accumulates edge length and body volume is enclosed area.
- Expected: Use the engine surface dimension for surface measure and the applicable content dimension for body measure. Retain the existing units for ordinary soap films.
- Evidence: doc/model.htm:92-94, src/stringl.c:53-63, src/bridge.c:1852-1855, gui/mcp/tools_core.cpp:138, gui/mcp/tools_core.cpp:181-188, gui/mcp/tools_export.cpp:25, gui/mcp/tools_export.cpp:121-124
- Workaround: Interpret these fields from the source model dimension.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced. Units follow the surface dimension in state_get, elements_query and export_data.
- Status: Fixed (b341cfc1, [element page checks](validation/fix-ledger/element-pages/checks.txt))

### FIX-232: Element page CSV and JSON writes omit the project disk budget

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Trace elements_query with to_file when the remaining project allowance is smaller than the combined CSV and JSON output.
- Observed: The handler checks paths and existing files. exportPage opens both destinations and writes without measuring project usage or reserving either payload. The paired table writer checks both.
- Expected: Return the same over_budget indication as other project exports before creating either file. Include a case where CSV alone would fit.
- Evidence: gui/mcp/tools_core.cpp:133-150, gui/mcp/tools_core.cpp:212-230, gui/mcp/policy.cpp:66-67, gui/mcp/tools_study.cpp:34-47
- Workaround: Use inline queries when space is tight.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `mcpCoreTools` unit suite on the unfixed build
- Status: Fixed (a4dd7946, [export pair checks](validation/fix-ledger/export-pairs/checks.txt))

### FIX-233: Stability page keeps its buttons disabled after a command ends

- Date: 2026-12-23
- Build: build-gui evolver-gui.exe at f88c3151, and a separate build of b086fd20 (before C4)
- Kind: gui
- Class: application
- Recorded class: product
- Origin: existing
- Tried: --verify-critical-point, off the desktop, once with each build.
- Observed: After Show mode (f88c3151) or Restore surface (b086fd20) the page still says "The engine is running a command." while the engine is ready and idle. The route waits ten minutes and fails "Show mode 1" and "Restore surface". In the full run, Classify, Perturb and Load passed.
- Expected: The buttons follow the engine back to idle.
- Error text: none
- Workaround: any later engine command refreshes the page.
- Session: Claude Code, 2026-12-23 (relay C4)
- Triage: Probably a race. Critical::engineFinished() renders at once and once more after a zero timer (gui/criticalpanel.cpp); a query the shell queues after that leaves the last rendering at "busy".
- Status: Fixed (fe945348, [Stability page checks](validation/fix-ledger/stability-busy/checks.txt))

<!-- FIX-329 and FIX-330 were recorded on main as FIX-178 and FIX-179 (D-279, 2026-12-22) and
renumbered here. The checks.txt of D-279 cites the first as FIX-178. -->

### FIX-329: `evolver -pN`: an expression error in a worker thread hangs the engine

- Date: 2026-12-22
- Build: Linux CLI at 59aeed97; also Brakke's unmodified 2.70a
- Kind: broken
- Tried: `evolver -p2 fe/slidestr.fe`, then `convert_to_quantities`, `set vertex x -5`, `recalc`.
- Observed: ERROR 1264 prints, then the process waits forever. The recoverable error jumps out of the worker, which never returns to the thread barrier. Some runs crash instead.
- Expected: the command prompt returns, as it does without `-p`.
- Error text: ERROR 1264: Log of zero or negative number in constraint 1 content component 1, vertex 1.
- Workaround: run without `-p`, or with `-p1`.
- Session: agent (D-279)
- Triage: reproduced
- Status: Fixed in commit c9fc8ef6. A worker stops its task and the main thread raises the error, on Windows and Linux. scripts/thread-error-check.py runs six failing models 10 times each with -p2 and -p4. Evidence: [checks](validation/fix-ledger/threads/checks.txt).

### FIX-330: Settings "Restart engine" ignores a changed thread count

- Date: 2026-12-22
- Build: evolver-gui built on Linux from 59aeed97
- Kind: broken
- Tried: Settings > Threads set to 2, then "Restart engine".
- Observed: the engine restarts with its previous `-p` value.
- Expected: the restarted engine uses the new thread count.
- Workaround: File > Startup options, change `-p`, then "Restart engine with these options".
- Session: agent (D-279)
- Triage: reproduced
- Status: Fixed in commit 90a4ae3d. Restart engine applies the startup settings that wait (threads, command file, named quantities) and keeps the other options (D-283). Evidence: [checks](validation/fix-ledger/threads/checks.txt).

### FIX-331: `.mcp.json` starts the `evolver` server from a deleted build folder

- Date: 2026-12-23
- Build: 98d21982
- Kind: broken
- Tried: opened the repository in Claude Code, which starts the servers in `.mcp.json`.
- Observed: `evolver` does not connect. Its command is `build-mcp-s2b9/gui/bin/evolver-mcp.exe`, and that folder does not exist. `matlab` does not connect either: its command and folders are under `C:/Users/Henry/Documents/evolver`, not this checkout.
- Expected: the server starts from a build that is kept current, such as `bin/evolver-mcp.exe` (CLAUDE.md).
- Error text: CONNECTION_CLOSED: Connection closed
- Workaround: start `bin/evolver-mcp.exe` directly with the same arguments.
- Session: agent (D-280)
- Triage: reproduced
- Resolution: `evolver` now starts `bin/evolver-mcp.exe` with explicit engine, CLI and read-only folders. A Node start with the same settings lists 67 tools at catalog 1.68. `matlab` is unchanged and still broken.
- Status: Fixed in commit d79737f9. The `matlab` paths point to this checkout. The server starts and lists 5 tools. Evidence: [checks](validation/fix-ledger/long-commands-and-mcp/checks.txt).

### FIX-332: evolver-mcp run from `bin/` looks for the repository in the wrong place

- Date: 2026-12-23
- Build: 11d4567e
- Kind: broken
- Tried: started `bin/evolver-mcp.exe` without `--engine`.
- Observed: it exits with code 2. It takes the folder three levels above the program as the repository, which is right for `build-mcp-gui/gui/bin` and wrong for `bin`. The CLI, `fe`, `doc` and template defaults are wrong too, and no option sets the folder behind `evolver://manual/{page}`.
- Expected: `bin/evolver-mcp.exe` finds the repository it is in, because `bin/` holds the current build (CLAUDE.md).
- Error text: Engine executable not found; use --engine
- Evidence: gui/mcp/app/main.cpp:91-103
- Workaround: pass `--engine`, `--cli` and `--root` as `.mcp.json` does. Read the manual pages from `doc/` as files.
- Session: agent (D-280)
- Triage: reproduced
- Status: Fixed in commit 1382fc83. The server finds its repository, engine and CLI from `bin/` and from a build tree. Evidence: [checks](validation/fix-ledger/long-commands-and-mcp/checks.txt).

### FIX-234: Replace all can operate on the entire file while In selection is checked

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Open Ctrl+H with one word selected, enable In selection and choose Replace all. Include a second occurrence on a different line.
- Observed: Only a multiline selection initializes the bounds. With selectionBegin=-1 the checked option skips the filter, so every match can be replaced. Reopening without a selection also leaves the button checked after resetting the bounds.
- Expected: An active selection limit must constrain edits to that range or refuse the edit when no range exists. Verify that the outside occurrence survives.
- Evidence: gui/ide/findbar.cpp:48, gui/ide/findbar.cpp:119-137, gui/ide/findbar.cpp:150-161, gui/ide/findbar.cpp:221-229
- Workaround: Use project preview or replace individual matches after checking their location.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `ide-editor` route on the unfixed build
- Status: Fixed (fff3d333, [find and replace checks](validation/fix-ledger/find-replace/checks.txt))

### FIX-235: An active Find selection range is reused across tabs and length-changing edits

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Open Find on selected lines in tab A. Switch to B with the bar visible. Separately shorten a match in A before replacing the next one.
- Observed: Only open initializes the range. setEditor retains A's offsets in B. Replacing text never moves the end offset, so shortening a match can bring following text inside the stale range.
- Expected: Bind the range to its document and adjust or retire it on edits. Test a longer replacement that would otherwise exclude an original match.
- Evidence: gui/ide/editorworkspace.cpp:524-528, gui/ide/findbar.cpp:104-137, gui/ide/findbar.cpp:156-161, gui/ide/findbar.cpp:207-228
- Workaround: Reopen Find with a fresh selection after changing tabs or text.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `ide-editor` route on the unfixed build
- Status: Fixed (fff3d333, [find and replace checks](validation/fix-ledger/find-replace/checks.txt))

### FIX-236: F3 after closing Find can select a previous document's offsets

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Find a word in A, dismiss with Escape, switch to a same-length B with no occurrence and press F3.
- Observed: Dismiss removes highlighting but retains found. Hidden tab changes skip refresh. F3 switches the editor and next refreshes only an empty list. It can select unrelated text at A's offsets.
- Expected: Search the current revision of B and report no matches. Also check editing A while Find is hidden.
- Evidence: gui/ide/editorworkspace.cpp:528, gui/ide/editorworkspace.cpp:1297-1299, gui/ide/findbar.cpp:104-117, gui/ide/findbar.cpp:140-148, gui/ide/findbar.cpp:190-204
- Workaround: Reopen Ctrl+F after a tab switch.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `ide-editor` route on the unfixed build
- Status: Fixed (fff3d333, [find and replace checks](validation/fix-ledger/find-replace/checks.txt))

### FIX-237: Find registers a lambda with a connection mode that asserts in Qt debug builds

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Trace the first Ctrl+F that binds an editor in an assertion-enabled Qt 6.8.3 build.
- Observed: setEditor passes a capturing lambda and Qt::UniqueConnection. The installed kit's QtCore/qobject.h lines 259-265 assert that the flag is absent for a non-member callable. The returned connection is unchecked.
- Expected: Opening Find must bind one working text-change callback. Check a second visit to the same tab and verify typing refreshes results. Release behavior needs separate validation.
- Evidence: gui/ide/findbar.cpp:104-116, gui/ide/editorworkspace.cpp:1958-1962, gui/README.md:1278
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `ide-editor` route on the unfixed build
- Status: Fixed (fff3d333, [find and replace checks](validation/fix-ledger/find-replace/checks.txt))

### FIX-238: Editing the replacement field skips the selected first match

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. In a file with two matches, type the find text, type the replacement, then click Replace once.
- Observed: The search selected match zero. Changing replacement text calls refresh and resets currentMatch to -1 without dropping the visible selection. Replace calls next from the selection end and moves to match two without making an edit.
- Expected: Replace should act on the visibly selected matching occurrence. Confirm which text changed and that Undo reverts exactly one edit.
- Evidence: gui/ide/findbar.cpp:66-74, gui/ide/findbar.cpp:150-153, gui/ide/findbar.cpp:190-213
- Workaround: After entering replacement text, explicitly navigate back to the desired match.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `ide-editor` route on the unfixed build
- Status: Fixed (fff3d333, [find and replace checks](validation/fix-ledger/find-replace/checks.txt))

### FIX-239: Project Replace can change comment text with Comments disabled

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Disable Comments. Match the whole fragment angle // note on a script line and inspect the generated replacement span.
- Observed: The scope check tests only the starting column. A match beginning in code and ending inside the comment is classified as code. Replace consumes the entire match including the excluded comment.
- Expected: Exclude matches that overlap an unchecked scope or clearly disclose the full affected span. Verify an ordinary match entirely in code and one entirely inside a comment.
- Evidence: gui/ide/fesearch.cpp:84-106, gui/ide/fesearch.cpp:126-130, gui/ide/searchpanel.cpp:105-114, gui/verify_idenavigation.cpp:260-271
- Workaround: Restrict patterns to the code token and review every replacement.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `fesearch` unit on the unfixed build
- Status: Fixed (10e5e804, [find and replace checks](validation/fix-ledger/find-replace/checks.txt))

### FIX-240: A cancelled final element page can still publish an export

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Cancel a live-session export while its last vertex page is outstanding. Let that page return normally without a revision change.
- Observed: The request checks cancellation before sending. The callback checks liveness and revision only, then writes the table. The cancellation hook only interrupts an owned replay worker. The next queued step sees cancellation after publication.
- Expected: Observe cancellation again before saving a returned page. Verify both a one-page export and a non-final page. An earlier completed table should be accounted for separately.
- Evidence: gui/mcp/tools_export.cpp:132-157, gui/mcp/tools_export.cpp:176-181, gui/mcp/jobs.cpp:171-179
- Workaround: Check output paths even if the job reports cancellation.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `mcpExport` unit suite on the unfixed build
- Status: Fixed (a4dd7946, [export pair checks](validation/fix-ledger/export-pairs/checks.txt))

### FIX-241: A failed later export table hides files that already committed

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Follow the changed-source case in the export test. Save bodies, change the session before moments and inspect the failure result.
- Observed: The first CSV and sidecar are committed before the next queued step. On error finish sends only the failure details to h.fail. Accumulated files and artifact links are returned only on success.
- Expected: List the durable outputs on partial failure or roll the group back. The existing test checks refusal of the second table alone. A retry with the original name can encounter the first table.
- Evidence: gui/mcp/tools_export.cpp:49-56, gui/mcp/tools_export.cpp:109-115, gui/mcp/tools_export.cpp:153-158, gui/tests/test_mcpexport.cpp:79-85
- Workaround: Use separate names or requests per table.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `mcpExport` unit suite on the unfixed build
- Status: Fixed (a4dd7946, [export pair checks](validation/fix-ledger/export-pairs/checks.txt))

### FIX-242: An immediately cancelled export can return a successful tool response without a job state

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Trace a cancellation that settles before the 15-second initial wait ends. Compare one settling after that deadline.
- Observed: The terminal branch returns r.result without the job envelope and sets isError only for failed. A cancelled job is terminal, so the initial reply can have isError=false and no structured state or ID. A later job_wait includes those fields.
- Expected: Include the terminal state and job ID or return an unambiguous cancellation result. Check budget-driven cancellation as well as a user stop.
- Evidence: gui/mcp/tools_export.cpp:176-181, gui/mcp/jobs.cpp:19, gui/mcp/jobs.cpp:96-107, gui/jobstate.h:12-22
- Workaround: Inspect the textual summary before using the output.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `mcpExport` unit suite on the unfixed build
- Status: Fixed (a4dd7946, [export pair checks](validation/fix-ledger/export-pairs/checks.txt))

### FIX-243: Stability restore can permanently drop a one-sided vertex constraint

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Trace D-243 restore on a vertex with a single one-sided constraint whose hit state changed during a trial.
- Observed: The unset loop removes the constraint from the live list. The set loop searches that same list, now empty, so it cannot find the number to restore. With adjacent changes, compaction can also skip the next entry. The test checks only the presence of command strings.
- Expected: Reattach every temporarily removed constraint. Compare membership and hit state before and after a single change and two adjacent changes, even with unchanged vertex count.
- Evidence: gui/criticalpoint.cpp:31-35, gui/criticalpoint.cpp:52-65, src/evaltree.c:3925-3936, src/skeleton.c:1835-1842, gui/tests/test_criticalpoint.cpp:165-167, planning/gui/DECISIONS.md:5263-5271
- Workaround: Keep a separate verified checkpoint and reload it after a changed contact state.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `criticalRestore` unit suite on the unfixed build
- Status: Fixed (0aa7a9f3, [stability restore checks](validation/fix-ledger/stability-restore/checks.txt))

### FIX-244: Stability restore omits all boundary parameters after p1

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Trace a two-parameter boundary through a trial that changes p2 and then restores the surface.
- Observed: The saved attributes contain Cartesian coordinates, p1 and a hit mask. They contain no p2. Reassigning coordinates does not restore the independent parameter used by subsequent moves and the boundary dump.
- Expected: Restore all declared parameters or explicitly exclude such boundaries from this operation. Check both p2 and the position after another step or reload.
- Evidence: gui/criticalpoint.cpp:37-46, gui/criticalpoint.cpp:59-65, src/iterate.c:601-610, src/dump.c:1017-1031, doc/constrnt.htm:272-279
- Workaround: Use an independent dump and reload for multi-parameter boundary models.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `criticalRestore` unit suite on the unfixed build
- Status: Fixed (0aa7a9f3, [stability restore checks](validation/fix-ledger/stability-restore/checks.txt))

### FIX-245: Classify accepts a restoration marker even when the energy does not return

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Take the complete minimum listing in the test and change only the energy after gui_cp_classify_restored to a different finite value. Repeat with nan.
- Observed: The command emits the marker after checking only vertex count. The parser immediately sets restored=true and never compares the two energies or requires a finite restored value. The panel can state the surface was put back.
- Expected: A marker proves an attempt. A non-finite or materially changed energy must block an unqualified restore claim. Keep the matching-energy case.
- Evidence: gui/criticalpoint.cpp:250-252, gui/criticalpoint.cpp:286-317, gui/criticalpanel.cpp:591-606, gui/tests/test_criticalpoint.cpp:76-77
- Workaround: Check both energy values and reload a verified saved model on mismatch.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in `criticalEvidence` on the unfixed build
- Status: Fixed (ebd14174, [stability evidence checks](validation/fix-ledger/stability-evidence/checks.txt))

### FIX-246: Pinned classification can count a near-zero negative mode twice

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace a converged pinned study with eigenprobe 0, inertia 1 below and 0 equal or above, and a single Ritz value -3e-8.
- Observed: The parser retains the negative count, adds one zero within the 1e-6 band and subtracts only from positive, clamping at zero. It reports two modes for one eigenvalue. The saddle branch runs before the marginal branch.
- Expected: Inertia bins must be disjoint and sum to the original count. Check a positive near-zero mode, a negative near-zero mode and an ordinary negative mode.
- Evidence: gui/criticalpoint.cpp:159, gui/criticalpoint.cpp:291-309, gui/criticalpoint.cpp:391-401, gui/criticalpoint.h:88-94, gui/mcp/pointclassify.cpp:171-176
- Workaround: Inspect the raw eigenprobe and Ritz rows together before interpreting the index.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in `criticalEvidence` on the unfixed build
- Status: Fixed (ebd14174, [stability evidence checks](validation/fix-ledger/stability-evidence/checks.txt))

### FIX-247: A partially parsed Newton or Ritz listing can still certify a point

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. From a complete three-step fixture keep only the small final Newton row. Separately make the first negative Ritz row nonnumeric and leave a later valid one.
- Observed: The parser ignores step and mode indices and skips invalid Ritz values. Any nonempty step and mode lists suffice. The certificate uses the last surviving step and later code uses positions in the compressed mode list.
- Expected: Check expected step count, indices, order and finite numbers before certifying or selecting a mode. Accept one step only when requested.
- Evidence: gui/criticalpoint.cpp:237-247, gui/criticalpoint.cpp:270-278, gui/criticalpoint.cpp:310-317, gui/criticalpoint.cpp:356-357, gui/mcp/pointclassify.cpp:158-163
- Workaround: Compare the listing to requested counts before accepting the certificate.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in `criticalEvidence` on the unfixed build
- Status: Fixed (ebd14174, [stability evidence checks](validation/fix-ledger/stability-evidence/checks.txt))

### FIX-248: Saddle escape can claim descent without a finite push distance

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace a kept side with start energy 2, push energy 1.9, push distance nan, end energy 1.5, change -0.5 and distance 0.
- Observed: Only the final energy must be finite. A non-finite push distance makes farther true regardless of the final distance. An invalid push energy also reduces the comparison threshold to zero before the tolerance floor.
- Expected: A kept branch needs evidence that relaxation went both lower and farther than the push alone. Missing measurements should make this comparison unavailable.
- Evidence: gui/criticalpoint.cpp:496-500, gui/criticalpoint.cpp:532-541, gui/criticalpoint.cpp:554-568, gui/criticalpoint.h:167-170, gui/mcp/pointclassify.cpp:239-249
- Workaround: Check the raw before, push and end measurements.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in `criticalEvidence` and `pointClassify` on the unfixed build
- Status: Fixed (ebd14174, [stability evidence checks](validation/fix-ledger/stability-evidence/checks.txt))

### FIX-249: Classification and escape can launch a new phase after their timeout

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Let opening the private copy take longer than timeout_s and follow the callback into trial or relax.
- Observed: left() returns at least 0.1 seconds even after the overall clock expires. Opening the copy and querying it have no remaining-time gate. Each subsequent command can receive a fresh allowance.
- Expected: Once elapsed time reaches the requested limit, report time_budget, close the private session and skip further solver commands. Check a slow open and a slow state query.
- Evidence: gui/mcp/pointclassify.cpp:32-41, gui/mcp/pointclassify.cpp:52-58, gui/mcp/pointclassify.cpp:111-117, gui/mcp/pointclassify.cpp:215-225, gui/mcp/tools_core.cpp:37-49
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in `pointClassify` on the unfixed build
- Status: Fixed (ebd14174, [stability evidence checks](validation/fix-ledger/stability-evidence/checks.txt))

### FIX-250: Point classification and escape can succeed without a usable record

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Trace an output failure writing classification.json or branch.json after the solver and dump succeed.
- Observed: write returns null on open, short write or flush failure. Neither caller tests it before replying classified or branched. A partial record can remain and the follow-up escape requires a readable classification file.
- Expected: Surface the persistence error, retain the location of any recoverable state and avoid leaving a partial JSON record. Verify the successful record opens in the next operation.
- Evidence: gui/mcp/pointclassify.cpp:60-65, gui/mcp/pointclassify.cpp:178-186, gui/mcp/pointclassify.cpp:197-201, gui/mcp/pointclassify.cpp:253-263, gui/mcp/hosttools.cpp:117
- Workaround: Check the record field and readable JSON before continuing.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in `pointClassify` on the unfixed build
- Status: Fixed (ebd14174, [stability evidence checks](validation/fix-ledger/stability-evidence/checks.txt))

### FIX-251: Boundary parameter assignment accepts the first undeclared parameter

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Trace set vertex p2 and a named vertex's p2 assignment on a boundary declaring only p1.
- Observed: The fixed attribute index for p2 is 1. The checks reject only indices greater than pcount, so index 1 is accepted for a count of 1 and the assignment reaches param[1].
- Expected: Accept zero-based indices strictly below the declared count. The first undeclared parameter should trigger the existing diagnostic on both assignment paths.
- Evidence: src/yexparse.c:1164-1166, src/evaltree.c:4333-4348, src/evalmore.c:1289-1308, src/evalmore.c:1772-1793, doc/constrnt.htm:272-279
- Workaround: Limit writes to declared parameters.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `boundaryParameterBounds` unit suite on the unfixed build
- Status: Fixed (015ebe29, [stability restore checks](validation/fix-ledger/stability-restore/checks.txt))

### FIX-252: Convergence and mesh checks can execute a model's redefined g or r

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace a mesh check after redefining g to print a message. Separately trace a refinement after redefining r to do two standard refinements.
- Observed: The generated commands use bare letters. A no-op g increments the step counter with zero energy change. A doubled r can split each facet into sixteen after the cap test budgets for four.
- Expected: Use the standard operation regardless of model redefinitions. Verify the same Stop behavior, measured step count and facet cap with and without redefinitions.
- Evidence: gui/actions.cpp:814-825, gui/fluid/meshtarget.cpp:56-60, gui/fluid/meshloop.cpp:50-56, gui/mcp/meshloop.cpp:115-118, gui/criticalpoint.cpp:497, src/datafile.lex:1650-1663, src/command.yac:545-553, doc/single.htm:72-88
- Workaround: Clear the redefinitions in a separate working copy before using these tools.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in `builtInLetters` and the case redefined of se-fit-2/check-mesh-loop.py on the unfixed build
- Status: Fixed (eca8d0d0 and 72538b85, [mesh command checks](validation/fix-ledger/mesh-commands/checks.txt))

### FIX-253: Swap candidates can include an endpoint marked as protected

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Trace a poor two-triangle patch with an eligible diagonal, unconnected opposite corners and only one fixed or wall-touching endpoint. Compare collapse with swap.
- Observed: Collapse checks both interior flags. The swap branch ignores them and rejects contact only when both endpoints touch. It can propose changing the connectivity of an excluded vertex even with an unchanged position.
- Expected: Apply the protected-element rule to both operations. Check all four vertices of a diagonal swap and retain an eligible unconstrained control.
- Evidence: gui/fluid/meshcleanup.h:12-15, gui/fluid/meshcleanup.cpp:189-218, gui/tests/test_meshcleanup.cpp:27-32, planning/gui/SE-FIT-PLAN.md:98
- Workaround: Approve collapse alone when that avoids the affected swap.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in `meshCleanup` on the unfixed build
- Status: Fixed (9b55961c, [mesh command checks](validation/fix-ledger/mesh-commands/checks.txt))

### FIX-254: Checkpoint comparison misses lost wall hits and boundary membership

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Compare the same mesh listing with only the mc_c hit bit changed from 1 to 0. Separately remove an mc_b row.
- Observed: Parsing records touches and isProtected, but restoreProblem compares only coordinates, fixed and the on vector for each vertex. Both examples can pass. The replacement mesh then becomes the source of later candidates.
- Expected: A verified restore must preserve the state that excludes protected vertices from operations. Verify each hit and boundary identity before continuing.
- Evidence: gui/fluid/meshcleanup.cpp:139-148, gui/fluid/meshcleanup.cpp:305-325, gui/mcp/meshcleanup.cpp:186-190, gui/tests/test_meshcleanup.cpp:31-32
- Workaround: Stop after a reload and inspect the active contact set independently.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `cleanupAcceptance` unit suite on the unfixed build.
- Status: Fixed (9961dabd, [cleanup acceptance checks](validation/fix-ledger/cleanup-acceptance/checks.txt))

### FIX-255: Cleanup can accept a metadata-only change as an unchanged trial

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Keep the element IDs, coordinates and connectivity identical in the scripted trial result but change one fixed flag, constraint membership or fixed-body target.
- Observed: identicalMesh omits those fields. Its early no_change return skips judgeCleanup and checkpoint restoration, leaving the live model different from the saved mesh while the next trial uses the old metadata.
- Expected: An unchanged result should imply the protected state and tolerance checks also passed. Include a truly unchanged operation as a control.
- Evidence: gui/fluid/meshcleanup.cpp:269-292, gui/fluid/meshcleanup.cpp:299-304, gui/mcp/meshcleanup.cpp:123-130
- Workaround: Check protected metadata against the last accepted checkpoint.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `cleanupAcceptance` unit suite on the unfixed build.
- Status: Fixed (9961dabd, [cleanup acceptance checks](validation/fix-ledger/cleanup-acceptance/checks.txt))

### FIX-256: Cleanup compares nonfixed body volumes against old IDs after renumbering

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Start with nonfixed bodies numbered 2 and 4. Follow a rejected trial, an order-preserving reload as 1 and 2 and another trial.
- Observed: Restore compares by position and updates saved.mesh, while first.mesh retains the original IDs. cleanVolumeError skips new ID 1 and compares new ID 2 with the old first body. It can miss drift or reject an unchanged volume.
- Expected: Preserve the original volume baseline through the same body correspondence the restore verified. Test unequal baseline volumes and a small change in just the first one.
- Evidence: gui/fluid/meshcleanup.cpp:239-247, gui/fluid/meshcleanup.cpp:316-331, gui/mcp/meshcleanup.cpp:56-61, gui/mcp/meshcleanup.cpp:186-190
- Workaround: Use contiguous body numbers verified across a dump and reload.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `cleanupAcceptance` unit suite on the unfixed build.
- Status: Fixed (9961dabd, [cleanup acceptance checks](validation/fix-ledger/cleanup-acceptance/checks.txt))

### FIX-257: Checkpoint position tolerance grows with distance from the origin

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Compare a unit-sized mesh and its translation by 1e12 along x. Apply the same 0.1 displacement to y in the restored listing, with other compared fields held constant.
- Observed: extent is the maximum absolute coordinate. The position check changes from about 1e-12 to 1 after translation. It can accept a displacement one tenth of the object size.
- Expected: The geometric check should scale with mesh size and coordinate roundoff, preserving equivalent decisions under translation. Test a pure translation and a locally displaced vertex separately.
- Evidence: gui/fluid/meshcleanup.cpp:305-315, gui/tests/test_meshcleanup.cpp:49-51
- Workaround: Keep the mesh close to the origin when practical.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `cleanupAcceptance` unit suite on the unfixed build.
- Status: Fixed (9961dabd, [cleanup acceptance checks](validation/fix-ledger/cleanup-acceptance/checks.txt))

### FIX-258: A later command can be overwritten while cleanup waits to reload

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Trace a rejected trial with a new session command completing between restore's first identity check and the timer's first idle tick.
- Observed: The generation and revision are checked before starting the timer. After a busy interval the timer calls loadModel without checking either value again. The later check only requires a different generation after loading.
- Expected: Repeat the ownership check just before submission and halt with model_changed if another command intervened. Verify the ordinary uncontested restore still completes.
- Evidence: gui/mcp/meshcleanup.cpp:161-185, gui/mcp/meshcleanup.cpp:200-201
- Workaround: Keep the session exclusive until cleanup returns.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `cleanupRecovery` unit suite on the unfixed build.
- Status: Fixed (92ef10cb, [cleanup recovery checks](validation/fix-ledger/cleanup-recovery/checks.txt))

### FIX-259: A failed cleanup inside mesh_loop drops the recovery checkpoint from the response

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Trace a cleanup with an accepted change followed by a failed restore inside mesh_loop. Include a failure writing cleanup.json.
- Observed: The nested result contains current_checkpoint and original_checkpoint. The loop copies neither. It reports cleanup_halted and exposes start_mesh, which can predate accepted work. The optional nested record may also be null.
- Expected: Return the last accepted checkpoint and its digest directly when restoration is unverified. The original loop start and last accepted state have different recovery purposes.
- Evidence: gui/mcp/meshcleanup.cpp:200-216, gui/mcp/meshloop.cpp:124-131, gui/mcp/meshloop.cpp:144-154, gui/mcp/hosttools.cpp:117
- Workaround: When available, inspect the nested cleanup record for current_checkpoint.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `cleanupRecovery` unit suite on the unfixed build.
- Status: Fixed (92ef10cb, [cleanup recovery checks](validation/fix-ledger/cleanup-recovery/checks.txt))

### FIX-260: Restore verification can be refused solely because its fixed timeout exceeds the project limit

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Use a 60-second job-hour allowance and a 20-second cleanup. Trace an immediate rejected trial with time remaining.
- Observed: Ordinary commands fit the allowance. The verification listing always requests 120 seconds, and the dispatcher refuses a request exceeding the whole project allowance before it can run. The reload can succeed but cleanup then halts unverified.
- Expected: Bound verification by the usable allowance or reject the cleanup before any mutation if recovery cannot be funded. Include a larger allowance as a control.
- Evidence: gui/mcp/meshcleanup.cpp:18, gui/mcp/meshcleanup.cpp:66-75, gui/mcp/meshcleanup.cpp:184-190, gui/mcp/tools_core.cpp:42-49
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `cleanupRecovery` unit suite on the unfixed build. A used-up allowance is a separate case, FIX-341 on claude/admiring-dirac-vdqef6.
- Status: Fixed (92ef10cb, [cleanup recovery checks](validation/fix-ledger/cleanup-recovery/checks.txt))

### FIX-261: Snapshot token estimates undercount quantity methods

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Count object keys and values for one quantity containing many method instances, then compare the reservation with the serialized structure.
- Observed: The allowance is 18 tokens per method. Each method has ten mandatory key-value pairs plus the object itself, or 21 tokens, before optional fields. The discrepancy grows by at least three tokens per method and can exceed the shared slack.
- Expected: Account for the actual serialized entries before publishing. A long quantity list should set detail_truncated within the 2048-token limit. Check both ordinary and numerical snapshots.
- Evidence: src/bridge.c:215-224, src/bridge.c:1490-1551, src/bridge.c:1910-1930, gui/protocol/protocol.c:129-138
- Workaround: Limit method detail in the inspected model when feasible.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by the client refusing the snapshots of the unfixed engine
- Status: Fixed (947a58bb, [mesh command checks](validation/fix-ledger/mesh-commands/checks.txt))

### FIX-262: Optimizing descent can discard the best step exactly at the scale limit

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace E(s) = (s - 1)^2 from scale 0.5 with limit 1.
- Observed: The doubled sample improves energy from 0.25 to 0. The loop copies sample 2 into sample 1 before stopping at the limit. The strict greater-than clamp misses equality, interpolation receives identical samples and its zero denominator sets scale to zero.
- Expected: Keep the improving limit step or interpolate only between distinct samples. This case should select 1.
- Evidence: src/iterate.c:65-77, src/iterate.c:113-140, src/iterate.c:173-187, doc/iterate.htm:105-114
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed by a run
- Status: Fixed in 99c22b8c, [iteration rollback checks](validation/fix-ledger/iteration-rollback/checks.txt)

### FIX-263: Fallback after over-relaxation can exceed scale_limit

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Trace E(s) = (s - 1.5)^2, initial scale 0.75, limit 1, scale_scale 4 and check_increase off.
- Observed: The decreasing trial at 1.5 is retained as scale1. The first actual move uses 4 times the clamped scale 1 and raises energy from 2.25 to 6.25. Fallback copies 1.5 directly to web.scale and applies it without another limit check.
- Expected: Enforce the limit on the optimized fallback scale and validate the replacement move.
- Evidence: src/iterate.c:115-140, src/iterate.c:194-233, src/lexinit.c:212, planning/gui/protocol.md:326-327
- Workaround: Keep scale_scale at 1 for this case.
- Session: Codex static review, 2026-12-23
- Triage: confirmed by a run
- Status: Fixed in 99c22b8c, [iteration rollback checks](validation/fix-ledger/iteration-rollback/checks.txt)

### FIX-264: A rejected normal-change step advances total_time

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Enable area normalization with a positive normal-change threshold on a soap film and trace a nonzero step that trips warning 1866.
- Observed: The accumulator advances before the normal test. The error exit restores coordinates and recomputes energy without undoing the time increment.
- Expected: Leave the sum of accepted scales unchanged on rejection.
- Evidence: src/command.c:213-227, src/iterate.c:234-244, src/iterate.c:300-316, src/iterate.c:931-960, planning/gui/protocol.md:336
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed by a run; the crash described in the checks came first
- Status: Fixed in 99c22b8c, [iteration rollback checks](validation/fix-ledger/iteration-rollback/checks.txt)

### FIX-265: A rejected iteration can keep automatic topology changes

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Trace an autochop split in a fixed-scale move that subsequently fails check_increase.
- Observed: The split occurs before rejection. Restoration iterates the current vertices and restores coordinates. It cannot delete the new vertex or reconstruct the old edge and facet connectivity. The saved coordinates also predate the new vertex.
- Expected: Defer topology changes until acceptance or restore the entire pre-step mesh after rejection.
- Evidence: src/iterate.c:194-245, src/iterate.c:300-312, src/iterate.c:941-1000, src/verpopst.c:1183-1196
- Workaround: Disable automatic topology changes during checks that require rollback.
- Session: Codex static review, 2026-12-23
- Triage: confirmed by a run
- Status: Fixed in 99c22b8c, [iteration rollback checks](validation/fix-ledger/iteration-rollback/checks.txt)

### FIX-266: Jiggled coordinates can pass check_increase with the pre-jiggle energy

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Follow a jiggle after a fixed step on an unconstrained mesh with check_increase on and automatic topology changes off.
- Observed: move_vertices evaluates energy first. jiggle then perturbs free coordinates without recomputing it. The increase test and iteration report use the old energy even if the perturbation raised it.
- Expected: Evaluate the final perturbed configuration before acceptance and reporting.
- Evidence: src/iterate.c:200-226, src/iterate.c:288-296, src/iterate.c:540-552, src/iterate.c:1064-1079, doc/iterate.htm:76-89
- Workaround: Disable jiggle when checking monotonic descent.
- Session: Codex static review, 2026-12-23
- Triage: confirmed by a run
- Status: Fixed in 99c22b8c, [iteration rollback checks](validation/fix-ledger/iteration-rollback/checks.txt)

### FIX-267: Dump rounds accumulated time to six significant digits

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Trace a dump and reload after assigning total_time 1234567.
- Observed: The unqualified %g emits 1.23457e+06. Reloading moves the clock ahead by 3. The positivity guard also omits assigned negative values.
- Expected: Preserve the stored total_time value at round-trip precision.
- Evidence: src/dump.c:673-674, src/lexinit.c:1416-1421, src/evalmore.c:614
- Workaround: Record total_time separately and reassign after loading.
- Session: Codex static review, 2026-12-23
- Triage: Confirmed by a run.
- Status: Fixed in bce93a7d, [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)

### FIX-268: A checkpoint loses the over-relaxation multiplier

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Set scale_scale to 0.5, trace dump settings and reload, then compare the next fixed step.
- Observed: The writer saves scale and scale_limit but omits scale_scale. Startup resets the multiplier to 1, doubling this example's displacement for the same velocity.
- Expected: Preserve the user-selected multiplier across checkpoint reload.
- Evidence: src/evalmore.c:610-612, src/dump.c:429-435, src/dump.c:700-701, src/lexinit.c:352-354, src/iterate.c:194-200
- Workaround: Reapply scale_scale after loading.
- Session: Codex static review, 2026-12-23
- Triage: Confirmed by a run.
- Status: Fixed in bce93a7d, [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)

### FIX-269: Restoring area normalization silently turns off the normal-change limit

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Use the a command with a positive ratio, then follow the generated area_normalization on command.
- Observed: The dump preserves normalization without the ratio. The toggle handler explicitly clears norm_check_flag, disabling the rejection test on the restored mesh.
- Expected: Preserve both the enabled state and threshold or warn about a lost check.
- Evidence: src/command.c:213-227, src/dump.c:692-693, src/dump.c:2171-2172, src/evalmore.c:3261-3273, src/iterate.c:234-244
- Workaround: Toggle area normalization off and back on with the original ratio using the interactive command.
- Session: Codex static review, 2026-12-23
- Triage: Confirmed by a run.
- Status: Fixed in bce93a7d, [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)

### FIX-270: A checkpoint can turn diffusion back on

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. With a nonzero coefficient, turn diffusion off and trace a dump followed by reload.
- Observed: The toggle leaves the coefficient intact. The writer emits DIFFUSION whenever that coefficient is nonzero. The reader enables diffusion on seeing it and no saved off command follows. The next iteration can change target volumes.
- Expected: Restore the enabled state independently of the coefficient.
- Evidence: src/evalmore.c:4879-4885, src/dump.c:648-655, src/lexinit.c:1218-1225, src/iterate.c:48-51
- Workaround: Issue diffusion off immediately after reloading.
- Session: Codex static review, 2026-12-23
- Triage: Confirmed by a run.
- Status: Fixed in bce93a7d, [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)

### FIX-271: Mean curvature integral can reload with the square curvature modulus

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Compare mean_curvature_modulus 3 and sq_curvature_modulus 7 in the parameter table, status text and dump.
- Observed: The writer skips the mean parameter in the ordinary globals loop and substitutes the square parameter in MEAN_CURVATURE_INTEGRAL. The status command displays the same wrong value. Reload reads 7 into the mean slot.
- Expected: Use the independent mean modulus for both the status report and saved declaration.
- Evidence: src/lexinit.c:1298-1309, src/lexinit.c:1351-1363, src/dump.c:438-444, src/dump.c:677-685, src/command.c:1068-1075
- Workaround: Check the named parameter directly and correct the saved declaration before loading.
- Session: Codex static review, 2026-12-23
- Triage: Confirmed by a run.
- Status: Fixed in bce93a7d, [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)

### FIX-272: Legacy mean curvature energy and forces depend on the square modulus

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. On a curved linear soap film outside quantities_only, compare mean modulus 3 and square modulus 0. Vary only the mean modulus.
- Observed: The energy gate tests the square parameter for both terms. The force gate tests the mean parameter, but both accumulation paths multiply by the square modulus. The nonzero mean contribution can disappear even before any dump.
- Expected: Use the declared modulus of the active energy consistently in the value and gradient. Verify the two terms independently.
- Evidence: src/calcforc.c:112-134, src/calcforc.c:294-314, src/sqcurve.c:308-312, src/sqcurve.c:347-355, src/sqcurve.c:462-468, src/sqcurve.c:531-535, src/sqcurve.c:614-616
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: with both terms declared, mean modulus 0 also removed the square term. Each term now has its own evaluation and modulus.
- Status: Fixed (ee5dad21, [curvature checks](validation/fix-ledger/curvature/checks.txt))

### FIX-273: One flat vertex can truncate the mean curvature force pass

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Put a free vertex with zero area gradient in a planar patch before a curved patch in edge order. Compare the reverse order with mean curvature integral active and a nonzero multiplier.
- Observed: Both endpoint checks use break when the force norm vanishes. The enclosing loop covers all edges, so later curvature contributions disappear. Reordering unrelated edges changes the computed forces.
- Expected: Handle a zero norm locally and evaluate all other endpoints and edges. Verify force invariance under edge renumbering.
- Evidence: src/skeleton.h:402-405, src/sqcurve.c:619-640, src/sqcurve.c:772-778, src/sqcurve.c:833-840
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: error 2.84 of 3.52 in the force. The force is now a sum over facets, and a flat vertex contributes nothing.
- Status: Fixed (ee5dad21, [curvature checks](validation/fix-ledger/curvature/checks.txt))

### FIX-274: Normal and integral curvature together use different formulas for energy and force

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Enable normal_curvature and mean_curvature_integral on an asymmetric vertex star. Compare the value branch to a coordinate derivative.
- Observed: The value selects the signed normal formula first. The self and neighbor force paths select the unsigned norm first, making their nested checks for integral mode unreachable. Reversing the chosen normal can change the value without the corresponding derivative change.
- Expected: Differentiate the selected value formula or diagnose an unsupported combination before descent.
- Evidence: src/sqcurve.c:415-424, src/sqcurve.c:530-551, src/sqcurve.c:637-646, src/sqcurve.c:668-680
- Workaround: Avoid this combination.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: error 4.27 of 7.79. Energy density and derivatives come from one function, vertex_curvature().
- Status: Fixed (ee5dad21, [curvature checks](validation/fix-ledger/curvature/checks.txt))

### FIX-275: Self-similar curvature uses incompatible residuals in energy and force

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. In legacy square curvature with self_similar on and normal_curvature off, use allocated area 2 and selfsim_coeff times vertex volume 1.
- Observed: The value subtracts 1 from H minus H0. The force first divides the correction by area, then divides by area again, subtracting 0.25. Its explicit derivative uses yet another scaling.
- Expected: Use one residual and differentiate its full area and volume dependence. Compare analytic forces against coordinate differences at several mesh scales.
- Evidence: src/sqcurve.c:54-63, src/sqcurve.c:98-107, src/sqcurve.c:426-437, src/sqcurve.c:585-611
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced at three scales, also in the named methods. The residual is H - h_zero - self_sim_coeff*(x . unit normal) everywhere. This changes the self_similar energy.
- Status: Fixed (ee5dad21, [curvature checks](validation/fix-ledger/curvature/checks.txt))

### FIX-276: Divergence curvature drops the energy modulus

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Compare energy only for a curved mesh with div_normal_curvature enabled at square moduli 1 and 2.
- Observed: The divergence branch adds energy divided by four and returns before multiplication by modulus. Changing between nonzero moduli leaves that contribution constant. This issue concerns scalar evaluation independently of the known unsupported force.
- Expected: Scale the divergence energy by the declared coefficient or reject unsupported evaluation.
- Evidence: src/calcforc.c:114-118, src/calcforc.c:191-193, src/sqcurve.c:308-344, src/sqcurve.c:347-355, doc/toggle.htm:1145-1147
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: the energy was the same for moduli 1 and 7. It is now proportional to the modulus. The force is still refused.
- Status: Fixed (ee5dad21, [curvature checks](validation/fix-ledger/curvature/checks.txt))

### FIX-277: Curvature can read a nonvertex h_zero as a vertex scalar

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Declare h_zero as an edge attribute on a model using curvature. Follow lookup into the vertex read.
- Observed: find_extra searches every element type. The curvature initializers ignore the returned owner type and use the resulting slot number with VREAL on vertices. That slot can refer to unrelated data.
- Expected: Validate owner, scalar shape and real datatype before reading the attribute. Give a specific diagnostic for a conflicting declaration.
- Evidence: src/skeleton.c:1632-1646, src/sqcurve.c:42-51, src/sqcurve.c:85-95, src/sqcurve.c:386-389, src/sqcurve3.c:70-76, src/sqcurve3.c:258-260
- Workaround: Reserve h_zero for a scalar real vertex attribute or scalar parameter.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: the base accepted all four wrong declarations. find_h_zero() serves all curvature energies and reports errors 8760 and 8761.
- Status: Fixed (ee5dad21, [curvature checks](validation/fix-ledger/curvature/checks.txt))

### FIX-278: Information command looks up a missing self-similar coefficient as a valid global

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Follow self_similar on and then i before the coefficient has been created in a model without self_sim_coeff.
- Observed: The toggle only sets the flag. information passes a failed lookup directly to globals, whose mask turns the sentinel into an invalid table index. The bridge already checks for a valid result.
- Expected: Report the default or an unset coefficient without reading an invalid entry.
- Evidence: src/evalmore.c:2894-2900, src/command.c:1039-1043, src/symtable.c:490-503, src/extern.h:561-570, src/bridge.c:739-742, src/sqcurve.c:54-62
- Workaround: Declare self_sim_coeff explicitly before enabling this mode.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: the i command crashed. It prints the default coefficient 1.
- Status: Fixed (ee5dad21, [curvature checks](validation/fix-ledger/curvature/checks.txt))

### FIX-279: DeTurck feedback reports the squared Gaussian toggle instead of the motion state

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Enable deturck with sqgauss off and compare the printed confirmation to the assigned flag.
- Observed: The status line reads sqgauss_flag. It announces unit normal motion OFF while the handler sets unit_normal_flag and prompts for a weight.
- Expected: Print the state actually assigned.
- Evidence: src/evalmore.c:2987-3005, src/bridge.c:734-735
- Workaround: Read the deturck toggle value directly.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: the message was corrected with FIX-280 and FIX-281. The run confirms it with sqgauss off.
- Status: Fixed (bce93a7d, [curvature checks](validation/fix-ledger/curvature/checks.txt))

### FIX-280: Physics toggles can leak from one model into the next

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. In separate cases enable deturck with a custom weight, pinning or div_normal_curvature. Load a second datafile in the same process and compare its state to a fresh process.
- Observed: reset_web clears many related flags but leaves unit_normal_flag, deturck_factor, check_pinning_flag and div_normal_curvature_flag untouched. The next model can acquire extra forces, different projection rules or error 1646 on an otherwise ordinary curvature step.
- Expected: Reset model-dependent flow and curvature switches on load or explicitly document and report any intentional inheritance.
- Evidence: src/tmain.c:1006-1016, src/lexinit.c:280-316, src/lexinit.c:394-403, src/variable.c:477-485, src/variable.c:548, src/calcforc.c:316-327, src/iterate.c:2142, src/sqcurve.c:477-479
- Workaround: Use a fresh process when isolating these models.
- Session: Codex static review, 2026-12-23
- Triage: Confirmed by a run.
- Status: Fixed in bce93a7d, [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)

### FIX-281: Restoring DeTurck motion asks for a weight missing from the dump

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Save an active deturck weight of 3.5 and trace a fresh load without interactive input.
- Observed: The dump emits deturck on alone. Its handler prompts for a coefficient, but the file supplies no saved reply. The process default is 1 and the original force weight cannot be recovered from the file.
- Expected: Restore the exact coefficient without needing an unsaved reply.
- Evidence: src/dump.c:1568-1573, src/dump.c:2151-2156, src/evalmore.c:2987-2998, src/variable.c:484-485, src/calcforc.c:316-327
- Workaround: Keep the weight separately and supply it at the prompt.
- Session: Codex static review, 2026-12-23
- Triage: Confirmed by a run.
- Status: Fixed in bce93a7d, [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)

### FIX-282: A dumped zero optimization scale becomes one on reload

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Give a declared optimizing parameter pscale = 0 and trace a dump followed by reload.
- Observed: Both writer branches suppress zero as well as one. Reload initializes the omitted scale to one. A parameter whose velocity contribution was suppressed can now move.
- Expected: Serialize an explicitly zero scale and preserve the original displacement for a given gradient.
- Evidence: src/lexinit2.c:158-161, src/lexinit2.c:250-257, src/dump.c:487-498, src/dump.c:2055-2066, src/iterate.c:573-581
- Workaround: Reapply pscale = 0 after loading.
- Session: Codex static review, 2026-12-23
- Triage: Confirmed by a run.
- Status: Fixed in bce93a7d, [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)

### FIX-283: Colormap filename is formatted but never written to a dump

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Trace a dump with colormap enabled and a custom colorfile.
- Observed: The block writes the toggle, formats the colorfile assignment into msg and exits without calling outstring for that assignment. A fresh load has no filename to restore.
- Expected: Emit the escaped filename with the toggle.
- Evidence: src/dump.c:2180-2184, src/command.yac:1023, src/evalmore.c:5108-5110, src/graphgen.c:344-350
- Workaround: Reassign colorfile after loading.
- Session: Codex static review, 2026-12-23
- Triage: Confirmed by a run.
- Status: Fixed in bce93a7d, [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)

### FIX-284: The K command's angle histogram reports wrong smallest angles

- Date: 2026-12-23
- Build: bin/evolver.exe (2.70a), relay C5
- Kind: engine
- Class: numerical
- Recorded class: product
- Origin: existing
- Tried: K, then h, on one triangle (0,0) (1,0) (1,0.1), whose smallest angle is 0.0997 rad.
- Observed: The triangle is counted in 0.19635 - 0.392699.
- Expected: The bin 0.0981748 - 0.19635.
- Error text: none
- Workaround: none in the histogram; the K command itself computes the angle correctly.
- Session: Claude Code, 2026-12-23 (relay C5)
- Triage: skinny_histogram() in src/trirevis.c puts plain edge lengths into the law of cosines; it needs their squares, as skinny() uses.
- Resolution: the histogram and K share smallest_angle(). K also read outside its side array when all three sides are equal; fixed too.
- Status: Fixed (79cc1a4f, [element page checks](validation/fix-ledger/element-pages/checks.txt))

### FIX-285: Hooke3 axial stiffness jumps at the exact rest length

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Take an axial edge with length and hooke_size both 2, power 2 and frickenhaus_flag off. Compare the exact rest state and either nearby side.
- Observed: The documented energy is extension squared divided by 4. Its axial second derivative is 0.5. For nonzero extension ehess tends to 0.25, but the zero branch sets ehess to 1 and the Hessian returns 2. Initialization uses the current length by default, making exact equality common.
- Expected: Use the continuous limit of 1 divided by the rest length for the axial stiffness.
- Evidence: src/method1.c:2258-2275, src/method1.c:2291-2305, src/method1.c:2363-2391, src/method1.c:2414-2429, doc/quants.htm:681-693
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: stiffness 2 at rest and 0.5 beside it. All three methods now share one function for the energy and its derivatives.
- Status: Fixed (56f35827, [spring checks](validation/fix-ledger/springs/checks.txt))

### FIX-286: Hooke3 derivatives bypass the zero rest length error

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Compare scalar, gradient and Hessian callbacks on a length-one edge with hooke_size zero and power 2.
- Observed: The scalar raises recoverable error 2143. Both derivative callbacks instead divide by the zero rest length on this nonzero edge.
- Expected: Apply the same rest length validation before all three callbacks.
- Evidence: src/method1.c:2295-2305, src/method1.c:2325-2337, src/method1.c:2363-2384
- Workaround: Set positive hooke_size values on every participating edge.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced for the Hessian. The force command evaluates the energy first and so already stopped. All three callbacks now check.
- Status: Fixed (56f35827, [spring checks](validation/fix-ledger/springs/checks.txt))

### FIX-287: Logarithmic spring energy at rest changes from singular to zero in derivative modes

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Set spring power to zero on an edge exactly at a positive equilibrium length. Compare hooke_energy, hooke2_energy and hooke3_energy across modes.
- Observed: The scalar evaluates negative log of zero. Gradient and Hessian take zero-extension branches before the logarithmic case, reporting zero energy and omitting the singularity. Negative powers have a similar conflict.
- Expected: Diagnose a singular energy consistently across all evaluation modes.
- Evidence: src/method1.c:1904-1907, src/method1.c:1926-1931, src/method1.c:1963-1976, src/method1.c:2098-2101, src/method1.c:2120-2125, src/method1.c:2155-2168, src/method1.c:2301-2305, src/method1.c:2328-2332, src/method1.c:2369-2379, doc/quants.htm:628-629
- Workaround: Avoid exact equilibrium lengths for the logarithmic law.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: energy inf, force and Hessian 0. The energy stays inf, so files that set hooke_size later still load. Force and Hessian stop with error 8762.
- Status: Fixed (56f35827, [spring checks](validation/fix-ledger/springs/checks.txt))

### FIX-288: Collapsed springs can produce undefined forces and a false zero energy

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Use distinct vertices at the same coordinates with positive rest length 1, power 2 and compression enabled.
- Observed: hooke_energy gives scalar energy 1. Its gradient divides by actual length zero and multiplies by zero components. Its Hessian returns zero energy. The two per-edge variants share the conflicting branches.
- Expected: Keep the finite energy consistent and reject or explicitly handle the undefined direction before division.
- Evidence: src/method1.c:1904-1907, src/method1.c:1926-1942, src/method1.c:1963-1966, src/method1.c:2120-2136, src/method1.c:2155-2158, src/method1.c:2325-2343, src/method1.c:2363-2368
- Workaround: Remove collapsed edges before differentiating the spring quantities.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: energy 1, force nan, Hessian 0. Force and Hessian now stop with error 8763, except where the force is 0 (zero rest length, or frickenhaus_flag).
- Status: Fixed (56f35827, [spring checks](validation/fix-ledger/springs/checks.txt))

### FIX-289: Predeclared hooke_size can bypass the documented current-length default

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static trace only. Compare an omitted hooke_size attribute to a declared real attribute with no edge values at the first evaluation.
- Observed: Current lengths are copied only when the attribute itself is missing. Predeclaring it as in the manual can leave the initial rest lengths zero, causing nonzero initial spring energy or error 2143 for Hooke3.
- Expected: Clarify the distinction between an absent declaration and uninitialized values, and make the example safe at first evaluation.
- Evidence: doc/quants.htm:649-655, doc/quants.htm:669-677, src/method1.c:2073-2084, src/method1.c:2094-2101, src/method1.c:2266-2276, src/method1.c:2295-2300
- Workaround: Omit the declaration to use automatic initialization or explicitly initialize all edge values.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced. The manual and evhelp.txt now separate an absent declaration from unset values. The examples and the redefined r also work on films.
- Status: Fixed (56f35827, [spring checks](validation/fix-ledger/springs/checks.txt))

### FIX-290: Linear edge length derivatives divide by zero on coincident endpoints

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Use a linear edge with distinct endpoint IDs but identical coordinates, then compare value and derivative callbacks.
- Observed: The scalar length is zero. Both derivative routines form its reciprocal, and the Hessian also divides by its square. Zero coordinate differences then multiply nonfinite factors. The quadratic integration path already treats a zero tangent separately.
- Expected: Diagnose or consistently handle the nondifferentiable edge without putting nonfinite entries in the force or Hessian.
- Evidence: src/method1.c:168-176, src/method1.c:202-222, src/method1.c:235-269, src/method1.c:347-353
- Workaround: Remove zero-length edges before differentiation.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: force and Hessian nan. A zero-length linear or Lagrange edge now gives zero force and stiffness, as the quadratic model did.
- Status: Fixed (198efa5b, [arc checks](validation/fix-ledger/arcs/checks.txt))

### FIX-291: Quadratic circular arc length assumes two coordinates despite advertised arbitrary dimension

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Rotate a planar arc into the xz plane and compare a quadratic length evaluation in 3D. Include an edge with constant x and y.
- Observed: The scalar reads x and y alone, so a vertical segment can return zero. The derivative loops use SDIM with scratch arrays dimensioned for just two components. The initializer checks model order alone.
- Expected: Compute in the plane spanned by the chords or refuse unsupported dimensions before calculation. Match the documented dimension to the implementation.
- Evidence: doc/quants.htm:909-923, src/method1.c:2470-2478, src/method1.c:2555-2558, src/method1.c:2767-2776, src/method1.c:2838-2864, src/method1.c:2874-2890
- Workaround: Use this method only for 2D models.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: a half circle in the xz plane had length 2, a vertical edge 0. Value, gradient and Hessian now work in any dimension. An infinite arc stops force and Hessian with error 8764.
- Status: Fixed (198efa5b, [arc checks](validation/fix-ledger/arcs/checks.txt))

### FIX-292: Circular arc area accepts dimensions incompatible with its derivative arrays

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Follow a quadratic circular_arc_area Hessian request with space_dimension 3.
- Observed: The documented method is planar. Its initializer checks only Lagrange order and passes two-component arrays into a helper that indexes them up to SDIM. The calculation can write outside the intended component range.
- Expected: Enforce the 2D precondition before calling the shared helper.
- Evidence: src/method1.c:2507-2514, src/method1.c:2555-2558, src/method1.c:3007-3013, src/method1.c:3022-3044, doc/quants.htm:929-941
- Workaround: Use circular_arc_area in 2D only.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: accepted without a message. The quadratic model now needs dimension 2 (error 8765). The linear model still equals edge_area in any dimension.
- Status: Fixed (198efa5b, [arc checks](validation/fix-ledger/arcs/checks.txt))

### FIX-293: Evaluating circular arc length can move a fixed midpoint

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Use a fixed middle control point (0.6, 0.8) between (-1, 0) and (1, 0) on the unit circle. Trace a scalar quantity evaluation.
- Observed: The midpoint coordinate pointer aliases the live vertex. The value callback recenters the arc at (0, 1) without a FIXED check. A measurement can change geometry used by subsequent methods and invalidate finite differences.
- Expected: Preserve fixed control points and separate geometry updates from scalar measurements.
- Evidence: src/quantity.c:3756-3763, src/method1.c:2774-2789, src/method1.c:2825-2831
- Workaround: Center the control point before fixing it.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: printing the length moved a fixed midpoint to (0,1). Evaluating moves nothing now. After vertices move, center_arc_midpoints() centers free midpoints of edges whose arc length is in the energy or a constraint.
- Status: Fixed (198efa5b, [arc checks](validation/fix-ledger/arcs/checks.txt))

### FIX-294: Spherical arc length value fallback can write into an absent gradient

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Follow the first value-only evaluation of spherical_arc_length on a quadratic model.
- Observed: The method has no initialization guard. Its non-linear fallback calls the gradient routine, which clears gradient entries even though METHOD_VALUE allocation leaves that matrix null.
- Expected: Reject unsupported orders or call the matching scalar edge-length routine for fallback.
- Evidence: src/quantity.c:125-126, src/quantity.c:1076-1093, src/quantity.c:1479-1481, src/method1.c:3325-3330, src/method1.c:202-211, src/method1.c:338-340
- Workaround: Keep this spherical method in the linear model.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: the value did call the gradient routine, so as the default length it left total_length 0. No null write was seen in these runs. It now calls the edge_length value.
- Status: Fixed (198efa5b, [arc checks](validation/fix-ledger/arcs/checks.txt))

### FIX-295: Spherical edge area gradient scales incorrectly with sphere radius

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. For spherical_arc_area_n take A = (2,0,0) and B = (0,2,0). Increase the longitude of B on the equator.
- Observed: The north triangle has area 4 times the longitude difference. The callback gives B's x derivative as -1, so pairing it with tangent (-2,0,0) gives only 2 per radian. The pole-leg numerator contains one fewer radius factor than the side cross product.
- Expected: Return 4 per radian in this case and verify arbitrary radii for both poles.
- Evidence: doc/quants.htm:975-984, src/method1.c:3372-3387, src/method1.c:3397-3409, src/method1.c:3418-3429
- Workaround: Use a unit-radius formulation and rescale area if the model permits.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: the force at the end of the case was 1, not 2. The pole legs now carry the radius. Checked at radius 0.5 to 30 for both poles. Closed cells were mostly right, because the legs cancel there.
- Status: Fixed (5983f109, [sphere checks](validation/fix-ledger/spheres/checks.txt))

### FIX-296: Pole-leg Hessian entries have the opposite sign to their gradients

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Differentiate the north-pole leg normals with respect to x and y at radius 1. Inspect each endpoint block for a single oriented edge.
- Observed: The first leg x component is pole times y. Its y derivative is stored as negative pole. The three other nonzero leg derivatives are likewise reversed. The Hessian therefore disagrees with the implemented gradient even at unit radius.
- Expected: Match the four signed derivatives of legnorm. Compare Hessian products to changes in the gradient for a single edge before closed-loop cancellation.
- Evidence: src/method1.c:3418-3429, src/method1.c:3454-3471
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: wrong Hessian eigenvalues also at radius 1. The four leg derivatives now match the gradient.
- Status: Fixed (5983f109, [sphere checks](validation/fix-ledger/spheres/checks.txt))

### FIX-297: Spherical length returns nonfinite derivatives for coincident or opposite endpoints

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Compare two unit-sphere endpoints with squared chord length 0 or 4.
- Observed: The scalar returns zero or pi. The gradient and Hessian divide by the chord norm or the square root of 4 minus the squared chord. Either can be zero even on the specified sphere.
- Expected: Identify a degenerate or ambiguous great-circle arc before computing derivatives and issue a controlled diagnostic.
- Evidence: src/method1.c:3265-3280, src/method1.c:3292-3319, doc/quants.htm:948-964
- Workaround: Avoid coincident and antipodal endpoints.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: inf and nan forces. Coincident endpoints now give zero force and stiffness, as FIX-290. Opposite endpoints stop force and Hessian with error 8766, an end at the singular pole of an area method with 8767. The energy stays.
- Status: Fixed (5983f109, [sphere checks](validation/fix-ledger/spheres/checks.txt))

### FIX-298: Spherical area callbacks accept an incompatible space dimension

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Compare the initialization guard and derivative dimensions for spherical_arc_area_n and spherical_arc_area_s in a linear 2D model.
- Observed: The initializer checks only model order. The calculation reads a third coordinate and writes three-component gradients and Hessians unconditionally even when the model provides only two physical coordinates.
- Expected: Require three dimensions before evaluating the spherical area formulas.
- Evidence: src/method1.c:3356-3363, src/method1.c:3371-3396, src/method1.c:3426-3429, src/method1.c:3461-3471, doc/quants.htm:996-1001
- Workaround: Use space_dimension 3.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: accepted without a message in 2 and 4 dimensions. The area methods now need dimension 3 (error 8768).
- Status: Fixed (5983f109, [sphere checks](validation/fix-ledger/spheres/checks.txt))

### FIX-299: Package verification continues after failing to reserve a private snapshot path

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Trace an invalid QTemporaryDir or a failed snapshot name check with an existing file at the computed destination. Compare the intended protection in FIX-093.
- Observed: check only records failure. The verifier still builds a path, logs it and dispatches a save even when directory creation or the nonexistence test failed. The ordinary snapshot path accepts a relative name and makes it absolute.
- Expected: Stop before save, reload and cleanup unless the private directory and unused destination have been established.
- Evidence: gui/verify_package.cpp:40-43, gui/verify_package.cpp:168-180, gui/workflow.cpp:1147-1166
- Workaround: Use a disposable test profile with an isolated working directory.
- Session: Codex static review, 2026-12-23
- Triage: reproduced on 650a77fe
- Status: Fixed (cf919403, [package safety checks](validation/fix-ledger/package-safety/checks.txt))

### FIX-300: Package cleanup can remove an earlier run's snapshot

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Keep the first run's output and snapshot. Reuse Out with RemoveTestFiles when the second GUI exits before opening checks.txt.
- Observed: The script reads the previous log after the process failure. The path check only records a verdict. Cleanup acts on any nonempty parsed snapshot, including the previous run's file, and records success even after a failed removal.
- Expected: Associate the snapshot with a fresh run and skip deletion if ownership or containment checks fail. Verify deletion before claiming it.
- Evidence: packaging/windows/selftest.ps1:42-57, packaging/windows/selftest.ps1:158-184, packaging/windows/selftest.ps1:246-256, gui/verify_package.cpp:35-42
- Workaround: Use a new output directory for every invocation and omit RemoveTestFiles.
- Session: Codex static review, 2026-12-23
- Triage: reproduced on 650a77fe
- Status: Fixed (39129c3d, [package safety checks](validation/fix-ledger/package-safety/checks.txt))

### FIX-301: Package self-test can proceed to uninstall after installation failed

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Consider an existing test destination from an incomplete earlier installation, no per-user key and a nonzero installer exit.
- Observed: Check records a failure but continues. Existing executables and unins000.exe under the supplied directory can be used even though this run never established ownership of the installation.
- Expected: Require an unused destination and validate successful registration and install path before launching any installed tool or uninstaller.
- Evidence: packaging/windows/selftest.ps1:30-43, packaging/windows/selftest.ps1:98-115, packaging/windows/selftest.ps1:162-166, packaging/windows/selftest.ps1:215-224
- Workaround: Use a fresh disposable account and empty unique destination.
- Session: Codex static review, 2026-12-23
- Triage: reproduced
- Status: Fixed in c391fdfa. The test needs unused directories, and starts nothing installed unless the installer succeeded and registered that directory. [checks](validation/fix-ledger/installer-test/checks.txt)

### FIX-302: Installer test can leave a partial installation with no final evidence

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: harness
- Origin: existing
- Tried: Static trace only. Trace a successful install followed by a terminating process launch error or malformed energy field.
- Observed: ErrorActionPreference is Stop. The installed checks have no enclosing cleanup or evidence finally block. An exception skips uninstall and Save, and the next run can then reject the leftover installation.
- Expected: Persist failure evidence on every exit and clean up only an installation proven to belong to this run.
- Evidence: packaging/windows/selftest.ps1:28-29, packaging/windows/selftest.ps1:59-65, packaging/windows/selftest.ps1:162-177, packaging/windows/selftest.ps1:215-224, packaging/windows/selftest.ps1:258-262
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: reproduced
- Status: Fixed in c391fdfa. Every run ends in a finally block that writes the RESULT line and uninstalls only what this run registered. [checks](validation/fix-ledger/installer-test/checks.txt)

### FIX-303: A clean-machine result can pass without exercising the packaged CLI

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: harness
- Origin: existing
- Tried: Static trace only. Follow the default mixed-script install path on a clean machine whose ANSI code page cannot represent it.
- Observed: The script adds a note and omits the CLI, help and energy parity checks. The clean-machine banner and overall PASS remain possible with no CLI result.
- Expected: Distinguish a partial check from a complete lifecycle result. Include a separate representable install location for CLI coverage.
- Evidence: packaging/windows/selftest.ps1:6-16, packaging/windows/selftest.ps1:39-41, packaging/windows/selftest.ps1:78-99, packaging/windows/selftest.ps1:192-213, packaging/windows/selftest.ps1:258-262
- Workaround: Run the CLI portion separately using an ANSI-representable install path.
- Session: Codex static review, 2026-12-23
- Triage: reproduced
- Status: Fixed in c391fdfa. The CLI is checked from a second installation when the first path is outside the ANSI code page. Without a CLI check the result is PARTIAL and not the gate. [checks](validation/fix-ledger/installer-test/checks.txt)

### FIX-304: Installer test changes the caller's executable and model search paths

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: harness
- Origin: existing
- Tried: Static trace only. Invoke the script from an existing PowerShell session and follow its environment edits through completion.
- Observed: The script removes EVOLVERPATH and replaces PATH for the process. There is no restoration on success or failure, so later work in the same session can lose the compiler and model search paths.
- Expected: Scope the environment to child processes or restore both variables on every exit.
- Evidence: packaging/windows/selftest.ps1:75-78, packaging/windows/selftest.ps1:102-104, packaging/windows/selftest.ps1:258-262
- Workaround: Use the separate PowerShell process shown in the script header.
- Session: Codex static review, 2026-12-23
- Triage: reproduced
- Status: Fixed in c391fdfa. PATH and EVOLVERPATH are restored on every exit. [checks](validation/fix-ledger/installer-test/checks.txt)

### FIX-305: Installer staging can remove a replacement directory using an obsolete ownership record

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Trace a staging directory that was removed after a successful build and later recreated for unrelated files at the same location.
- Observed: The ownership file stores path strings outside the directory and retains old entries. A new ordinary directory at a previously recorded name satisfies the same check and can be recursively removed.
- Expected: Establish ownership of the current directory instance before cleanup. Refuse a replacement that lacks the matching creation record.
- Evidence: packaging/windows/stage.ps1:61-84, packaging/windows/stage.ps1:169-176
- Workaround: Choose a fresh Out for each build.
- Session: Codex static review, 2026-12-23
- Triage: reproduced on 650a77fe
- Status: Fixed (f9feb130, [package safety checks](validation/fix-ledger/package-safety/checks.txt))

### FIX-306: The Windows dependency check accepts an unsuccessful import scan

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: harness
- Origin: existing
- Tried: Static trace only. Trace an objdump invocation returning nonzero with no DLL Name rows on either the main or CAD staging path.
- Observed: Both loops process only matching output rows. Neither checks the native tool exit code, so a failed scan can look like a binary with no dependencies and packaging can continue.
- Expected: Reject failed or unreadable import scans with the binary name and tool diagnostic before producing the installer.
- Evidence: packaging/windows/stage.ps1:146-157, packaging/windows/stage.ps1:179-196, packaging/windows/stage.ps1:210-214
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: reproduced
- Status: Fixed in c391fdfa. A nonzero objdump exit or a scan without DLL names stops staging, for the main and the CAD binaries. [checks](validation/fix-ledger/installer-test/checks.txt)

### FIX-307: Optional CAD staging can replace a runtime already in the base manifest

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Consider a shared runtime imported by the CAD helper available in both the main stage and the OCCT directory with different contents.
- Observed: Dependency discovery takes the OCCT copy whenever it exists and is absent from stage-cad, before consulting the main stage. Both file trees target the same install location. Two differing manifest entries for the same destination cannot both validate.
- Expected: Detect overlapping relative paths before packaging and require a single compatible copy or separate destinations.
- Evidence: packaging/windows/stage.ps1:159-164, packaging/windows/stage.ps1:182-196, packaging/windows/stage.ps1:202-206, packaging/windows/evolver.iss:69-75, packaging/windows/selftest.ps1:114-140
- Workaround: Compare the two manifests for conflicting relative paths before distribution.
- Session: Codex static review, 2026-12-23
- Triage: reproduced
- Status: Fixed in c391fdfa. The main copy serves both components when the bytes are equal. A different copy, or any path in both manifests, stops staging. [checks](validation/fix-ledger/installer-test/checks.txt)

### FIX-308: Retry journal attaches first-attempt evidence to later attempts

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: harness
- Origin: existing
- Tried: Static trace only. Trace a route failing once and passing in its attempt-2 directory with different checks.txt contents.
- Observed: The observer receives no attempt directory and always reads the unsuffixed route file. The successful retry's journal entry and FLAKY report can carry the failed attempt's digest.
- Expected: Pass the exact attempt number and directory to the observer and bind each result to its own evidence.
- Evidence: planning/gui/validation/regressions.ps1:330-344, planning/gui/validation/regressions.ps1:361-375, tools/regression/check.ps1:104-113, tools/regression/check.ps1:136-143
- Workaround: Use the runner attempts TSV to inspect each directory separately.
- Session: Codex static review, 2026-12-23
- Triage: reproduced 2026-12-24
- Status: Fixed | af63f977, [regression evidence checks](validation/fix-ledger/regression-evidence/checks.txt)

### FIX-309: An unchanged failed-retry baseline is rejected as changed evidence

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: harness
- Origin: existing
- Tried: Static trace only. Trace two failed attempts with a nonempty first checks.txt. Select that reviewed run as a baseline.
- Observed: The report marks FirstAttempt and validation looks for a route with suffix -attempt-1. The first directory is unsuffixed, and only retries receive suffixes starting at 2. A valid first digest is compared to a missing file.
- Expected: Resolve baseline evidence from the actual retained first directory.
- Evidence: planning/gui/validation/regressions.ps1:231-235, planning/gui/validation/regressions.ps1:361-368, tools/regression/check.ps1:68-74, tools/regression/check.ps1:138-143
- Workaround: Collect comparison baselines with Retry 0.
- Session: Codex static review, 2026-12-23
- Triage: reproduced 2026-12-24
- Status: Fixed | af63f977, [regression evidence checks](validation/fix-ledger/regression-evidence/checks.txt)

### FIX-310: Resume can reuse an IDE verification after its reference data changed

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: harness
- Origin: existing
- Tried: Static trace only. Change the tracked 21v-selectors engine-rules.txt in the working tree without moving HEAD after an interrupted run.
- Observed: The verifier reads that text file directly. Neither the validation script glob nor the source digest includes the reference text. The resume key can remain identical with materially different expected results. The same gap affects baseline matching.
- Expected: Include the actual reference files consumed by the selected routes in both input identities.
- Evidence: tools/regression/compare.ps1:45-58, tools/regression/check.ps1:79-91, gui/verify_ideport_selectors.cpp:183-198, gui/verify_ideport_aliases.cpp:146-147
- Workaround: Start a fresh run after changing reference data.
- Session: Codex static review, 2026-12-23
- Triage: reproduced 2026-12-24
- Status: Fixed | af63f977, [regression evidence checks](validation/fix-ledger/regression-evidence/checks.txt)

### FIX-311: Automatic route selection ignores changes to executable verification inputs under validation

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: harness
- Origin: existing
- Tried: Static trace only. Supply the 21v-selectors engine-rules.txt fixture as the sole changed file for Auto.
- Observed: The nested validation path exclusion skips this text fixture before matching any route. A change to the selector expectations can therefore produce only static checks.
- Expected: Recognize fixture inputs separately from generated evidence and select the affected route.
- Evidence: tools/regression/select.ps1:22-37, gui/verify_ideport_selectors.cpp:183-198, tools/regression/impact-map.json:1-15
- Workaround: Explicitly select ide-port-selectors.
- Session: Codex static review, 2026-12-23
- Triage: reproduced 2026-12-24
- Status: Fixed | af63f977, [regression evidence checks](validation/fix-ledger/regression-evidence/checks.txt)

### FIX-312: A mixed regression run can still be eligible as a stable baseline

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: harness
- Origin: existing
- Tried: Static trace only. Consider the adjacent evolver-gui-unit.exe changing during a run while other inputs remain identical.
- Observed: The inner runner includes that executable and reports MIXED with exit 1. The wrapper omits it from its binary list and derives Stable independently of the mixed verdict. A report marked stable can subsequently satisfy baseline eligibility despite the runner rejecting the run.
- Expected: Retain the runner's mixed verdict in the report and disallow mixed evidence for comparison or reuse.
- Evidence: planning/gui/validation/regressions.ps1:177-184, planning/gui/validation/regressions.ps1:379-396, tools/regression/compare.ps1:30-36, tools/regression/check.ps1:63-68, tools/regression/check.ps1:122-131, tools/regression/check.ps1:154-159
- Workaround: Inspect the inner manifest for MIXED before choosing a baseline.
- Session: Codex static review, 2026-12-23
- Triage: reproduced 2026-12-24
- Status: Fixed | af63f977, [regression evidence checks](validation/fix-ledger/regression-evidence/checks.txt)

### FIX-313: Reversing a fourth-order facet loses a Lagrange control point

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Label each control point distinctly. Trace row 1 of an order-4 soap-film facet through two reversals.
- Observed: With spot 5, rowsize 4 and i equal to 1, slot 6 receives slot 7, but the saved slot 6 goes to slot 8. Slot 7 is duplicated and slot 8 is lost. Repeating the operation cannot restore the original list.
- Expected: Exchange the same two slots in both directions. Two reversals should preserve every control point and the geometry.
- Evidence: src/modify.c:3399-3413, src/quantity.c:4017-4032, doc/commands.htm:2520-2527
- Workaround: Avoid reversing higher-order facets until the permutation is verified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: on facet 1 of cube.fe at order 4 the row 15 16 became 16 16, a control point was lost, and the area went from 0.25 to 0.2416. Orders 2 to 6 also kept the old corners while the edges were reversed. The whole triangle is now transposed, so one reversal keeps area, volume and oriented integrals, and two restore every point.
- Status: Fixed (fe689792, [reversal and attachment checks](validation/fix-ledger/reversal-attachment/checks.txt))

### FIX-314: Reversing a bare string edge can rewrite an unrelated facet link

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Use a string model containing a normal facet at the first ordinal and a separate bare edge. Reverse only the bare edge.
- Observed: string_fixup gives the edge a valid facetedge linked to NULLFACET. Reversal checks only the facetedge and passes the null facet to set_facet_fe. Its indexed write uses offset zero, which can belong to the unrelated first facet.
- Expected: Handle placeholder facetedges without writing through a nonexistent facet. Preserve all other facet anchors.
- Evidence: src/lexinit.c:1751-1754, src/lexinit2.c:1884-1903, src/modify.c:3335-3355, src/skeleton.c:272-287, src/storage.c:43, src/storage.h:149-154
- Workaround: Exclude bare edges from reversal.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: reversing bare edge 5 made facet 1 list -5 instead of 1 2 3. A null facet is now skipped, and the placeholder link stays as it was.
- Status: Fixed (fe689792, [reversal and attachment checks](validation/fix-ledger/reversal-attachment/checks.txt))

### FIX-315: Reversing an interior edge of an open string facet drops the prefix from forward traversal

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Construct a positively oriented open chain A to B to C to D. Reverse only the B to C edge and trace the next dump.
- Observed: Reversal moves the facet anchor to the inverse of the edited facetedge regardless of its position. The forward-only writer starts there and terminates at the open end, omitting A to B. The edge dissolution code explicitly searches backward for the start in a comparable case.
- Expected: Keep the first link on an open chain and change only the orientation needed at the edited edge.
- Evidence: src/modify.c:3335-3355, src/skeleton.c:272-287, src/dump.c:1310-1321, src/modify.c:2322-2332
- Workaround: Avoid this command on interior edges of open chains.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: reversing the middle edge of 1 2 3 listed -2 3. The facet now keeps its starting place, and lists 1 -2 3.
- Status: Fixed (fe689792, [reversal and attachment checks](validation/fix-ledger/reversal-attachment/checks.txt))

### FIX-316: Unsetting the sole body side of a string edge leaves its anchor on a freed facetedge

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. For an edge with one facetedge whose next and previous facet links point to itself, unset the attached side.
- Observed: The edge anchor is assigned the next facetedge, which is the same record in a singleton ring. That record is then freed. Later traversal can read a deleted or reused record.
- Expected: Detach the final link by clearing the anchor or installing a valid bare-edge placeholder before freeing the record.
- Evidence: src/evalmore.c:5894-5905, src/evalmore.c:5928-5943, src/evalmore.c:5973-5978, src/inline.h:168-186, src/storage.c:550-560
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: the C command reported a bad chain around the edge, and with -q assigning the side again never returned. The edge now gets the placeholder of a bare edge. A loop of one edge no longer leaves its facet on the freed link.
- Status: Fixed (fe689792, [reversal and attachment checks](validation/fix-ledger/reversal-attachment/checks.txt))

### FIX-317: A rejected string body assignment leaves a partial facetedge attachment

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Try assigning a disconnected edge to a string body whose facet already has an open chain with no matching endpoint.
- Observed: Before the endpoint check, the routine updates volume methods, creates a facetedge and inserts it around the edge. Warning 2058 returns without undoing those edits. Edge-side and facet-side traversal can disagree.
- Expected: Verify a legal insertion before mutation or undo all changes on failure. Compare both traversals and volume after the warning.
- Evidence: src/evalmore.c:5944-6008
- Workaround: Check that the endpoints join an available chain end before assignment.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: after warning 2058 the edge had valence 1 on a facet that did not list it. The ends of the chain are now checked first, so a refused assignment changes nothing.
- Status: Fixed (fe689792, [reversal and attachment checks](validation/fix-ledger/reversal-attachment/checks.txt))

### FIX-318: An empty string facet can enter reversal and dissolution through a null link

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. Remove the last edge association from a one-edge string facet, leaving the facet itself alive. Inspect reverse_orientation and dissolve on that facet.
- Observed: The last removal can explicitly set a null facetedge. Both operations enter their first iteration before checking for a valid starting link. They can access the first facetedge slot belonging to another element.
- Expected: Handle an empty facet explicitly before any link access. Preserve unrelated topology.
- Evidence: src/evalmore.c:5930-5938, src/modify.c:2389-2405, src/modify.c:3387-3398, src/skeleton.c:852-859, src/inline.h:81-97, src/storage.h:149-154
- Workaround: Check for empty facets before running these operations.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: reversing the empty facet 2 made it list the edges of facet 1, and dissolving it took links from facet 1. Both now skip the links of a facet without edges.
- Status: Fixed (fe689792, [reversal and attachment checks](validation/fix-ledger/reversal-attachment/checks.txt))

### FIX-319: Simplex facet reversal enters a facetedge loop on vertex-list geometry

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Trace reverse_orientation facet[1] in a linear simplex model.
- Observed: The command accepts the element type. The reader represents the simplex with an ordered vertex list, yet reversal starts by swapping body sides and walking facetedges. It has no simplex vertex permutation and assumes a valid first facetedge.
- Expected: Reverse the simplex vertex orientation correctly or reject this representation before changing body links.
- Evidence: src/yexparse.c:1035-1038, src/evaltree.c:1335-1359, src/lexinit.c:3063-3099, src/modify.c:3376-3418, doc/datafile.htm:1356-1358
- Workaround: Avoid reverse_orientation on simplex facets.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: reversal exchanged the body sides but kept the vertex order, so the volume of a bent 4-simplex went from 0.0420 to 0.0315. The facetedge loop itself was skipped. Facets and edges now exchange the first two corners of their list, with all Lagrange control points, and leave facetedges alone. The body volume method now follows the facet.
- Status: Fixed (4bb21869, [simplex model checks](validation/fix-ledger/simplex-model/checks.txt))

### FIX-320: A linear simplex facet with one missing vertex passes the reader's count check

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Compare lists of two and three vertices for a linear simplex of surface dimension 2.
- Observed: The skeleton allocates dimension plus one control points, but numv is dimension. The post-increment upper check permits three and the lower check also accepts two. One required vertex can remain unset at this stage.
- Expected: Require exactly dimension plus one vertices for a linear simplex and report the short list at the datafile line.
- Evidence: src/lexinit.c:746-751, src/lexinit.c:2987-2991, src/lexinit.c:3063-3069, src/lexinit.c:3093-3098
- Workaround: Supply all three vertices for this triangle.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: a triangle with two vertices loaded with area 0. A linear simplex now needs exactly dimension plus one vertices, else error 1155 or 1153.
- Status: Fixed (4bb21869, [simplex model checks](validation/fix-ledger/simplex-model/checks.txt))

### FIX-321: The Lagrange simplex reader admits one control point beyond its declared count

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static trace only. For a Lagrange simplex with N expected control points, follow the count when the list contains N plus one valid vertex numbers.
- Observed: numv already equals the full binomial control count. The post-increment comparison uses greater than, so the extra element is accepted and written after the N expected entries. The other Lagrange facet branch uses greater than or equal.
- Expected: Reject the first excess vertex before writing it. Verify N minus one, N and N plus one for both representations.
- Evidence: src/lexinit.c:2983-2991, src/lexinit.c:3063-3069, src/lexinit.c:3093-3098, src/lexinit.c:3231-3239
- Workaround: Validate the control count before loading.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: N plus one control points loaded. The first excess vertex is now refused, and no excess vertex is written.
- Status: Fixed (4bb21869, [simplex model checks](validation/fix-ledger/simplex-model/checks.txt))

### FIX-322: Reassigning a soap-film body ignores content ranks at a constraint intersection

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. In everything_quantities mode move a facet to another body. Put two nonzero constraint content integrals of ranks 1 and 2 on one edge. Compare with conversion of the final geometry from scratch.
- Observed: Initial conversion selects the highest rank on one side and lowest on the other. set_facet_body cancels and applies every content method without rank selection. It also tests the negated attribute word against BDRY_CONTENT, which cannot perform the intended flag test.
- Expected: Use the same rank and eligibility rules for creation, removal and reassignment. Require equal body content before and after a clean reconstruction.
- Evidence: src/evalmore.c:5871-5881, src/skeleton.c:179-212, src/lexinit2.c:3194-3239, doc/commands.htm:3073-3075
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: the front and back body got every content integral and the old body kept some. Assignment now applies the rank rules of the conversion.
- Status: Fixed (03a64239, [content rank checks](validation/fix-ledger/content-rank/checks.txt))

### FIX-323: Changing facet body can leave a boundary content integral on the old body

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Use a soap-film edge on a parametric boundary with a nonzero content integral and no level-set constraints. Change the adjacent facet's front body in quantities mode.
- Observed: Conversion attaches a per-body boundary method to the oriented edge. The assignment path adjusts facet volume and iterates only the edge's constraint list. The parametric boundary contribution is neither removed from the old side nor applied to the new side.
- Expected: Update boundary methods consistently with convert_bodies_to_quantities and verify the volume of each body after the edit.
- Evidence: src/evalmore.c:5871-5881, src/skeleton.c:154-214, src/lexinit2.c:3245-3271, src/lexinit2.c:3306-3331
- Workaround: None identified.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: the boundary integral stayed with the old body. It now follows the facet, in the soap film and string models.
- Status: Fixed (03a64239, [content rank checks](validation/fix-ledger/content-rank/checks.txt))

### FIX-324: All-negative content ranks can suppress the front-side volume contribution

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Use one constraint with a nonzero content integrand and content_rank -1 on a soap-film edge. Compare its contribution on both sides in quantities mode.
- Observed: The declaration accepts an integer. max_rank starts at zero and never becomes negative, so even the highest assigned negative rank fails the front-side test. The minimum-side test can still include it.
- Expected: Compute extrema from the actual ranks or consistently reject negative ranks at declaration.
- Evidence: src/lexinit2.c:734-741, src/lexinit2.c:3194-3232, src/skeleton.c:2131-2158, doc/commands.htm:3073-3075
- Workaround: Use nonnegative ranks while preserving their relative order.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: the front body got nothing. The highest rank is now taken from the ranks present, also in classic mode.
- Status: Fixed (03a64239, [content rank checks](validation/fix-ledger/content-rank/checks.txt))

### FIX-325: Fractional content ranks silently collapse to the same integer

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Give two constraints ranks 1.2 and 1.8 and follow the declaration reader and highest-rank test.
- Observed: The reader asks for a constant, then casts the real result to int. Both ranks become 1. A previously distinct ordering becomes a tie and can admit both content contributions. The boundary reader performs the same cast.
- Expected: Diagnose nonintegral ranks at the declaration instead of silently changing the ordering.
- Evidence: src/lexinit2.c:458-466, src/lexinit2.c:734-741, src/lexinit2.c:3202-3228, doc/commands.htm:3073-3075
- Workaround: Use explicit integer ranks.
- Session: Codex static review, 2026-12-23
- Triage: confirmed
- Resolution: reproduced: 1.2 and 1.8 both read as 1. A fraction is now error 1911 (constraint) or 3467 (boundary), and an error in the Editor.
- Status: Fixed (03a64239, [content rank checks](validation/fix-ledger/content-rank/checks.txt))

### FIX-326: Mesh cleanup can skip fixed quantities omitted by the snapshot budget

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Use a linear 3D soap film with no walls and enough named quantities for the bridge budget to omit a final fixed quantity. Consider a trial violating only that target.
- Observed: The numerical response checks revision, but the quantity array can contain a prefix. Cleanup checks completeness of the constraint and boundary lists only. Its generated listing and tolerance check cover only the fixed names in that prefix.
- Expected: Require complete fixed-quantity coverage before changing the mesh. Distinguish omitted entries from deleted slots when comparing counts.
- Evidence: src/bridge.c:1490-1509, src/bridge.c:1846, src/bridge.c:1913-1929, gui/engine.cpp:518-528, gui/fluid/meshtarget.cpp:20-32, gui/fluid/meshcleanup.cpp:79-99, gui/fluid/meshcleanup.cpp:117-119, gui/fluid/meshcleanup.cpp:239-251, gui/mcp/meshcleanup.cpp:40-57
- Workaround: Check for detail_truncated and avoid cleanup when fixed-quantity coverage is uncertain.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `cleanupAcceptance` unit suite on the unfixed build. Only engines without the numerical state profile were affected; for others the MCP host already refused a cut snapshot.
- Status: Fixed (9961dabd, [cleanup acceptance checks](validation/fix-ledger/cleanup-acceptance/checks.txt))

### FIX-327: Checkpoint verification can accept a large volume discrepancy after translation

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Compare a body of volume 1 and total area 6 near the origin to the same mesh translated by 1e12, with a restored volume of 2 from a changed volume offset. Keep coordinates and target equal across each comparison.
- Observed: The body tolerance uses 1e-9 times the larger of absolute volume and extent times area. Extent uses absolute coordinates. A difference of 1 can pass a tolerance of roughly 6000 in the translated case even when the position test is exact. This is independent of the displacement example in FIX-257.
- Expected: Use a translation-invariant geometric scale for volume error and verify volume offsets. Both placements should reject this mismatch.
- Evidence: gui/fluid/meshcleanup.cpp:305-314, gui/fluid/meshcleanup.cpp:327-331, gui/mcp/meshcleanup.cpp:186-190
- Workaround: Independently compare restored volumes to the saved body table.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `cleanupAcceptance` unit suite on the unfixed build.
- Status: Fixed (9961dabd, [cleanup acceptance checks](validation/fix-ledger/cleanup-acceptance/checks.txt))

### FIX-328: A failed cleanup record write can erase the only complete trial history

- Date: 2026-12-23
- Build: f88c3151 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Request more than 40 trials and trace a short write or flush failure on cleanup.json after 41 recorded trials.
- Observed: The response sets record to null but discards all except the last 40 rows anyway. The error flag depends only on the mesh outcome. An improved result can leave a partial file and no retrievable account of the first trials.
- Expected: Report the evidence failure and retain all trial records when publication fails. Preserve the separate outcome of the mesh edit and the checkpoint references.
- Evidence: gui/mcp/tools_mesh.cpp:86-106, gui/mcp/meshcleanup.cpp:17, gui/mcp/meshcleanup.cpp:194-219
- Workaround: Limit each invocation to 40 trials and retain the full response.
- Session: Codex static review, 2026-12-23
- Triage: confirmed 2026-12-24 by failing checks in the `cleanupRecovery` unit suite on the unfixed build.
- Status: Fixed (92ef10cb, [cleanup recovery checks](validation/fix-ledger/cleanup-recovery/checks.txt))

### FIX-333: The refine button is not visible on the Evolve toolbar at scale 2

- Date: 2026-12-23
- Build: build-gui evolver-gui.exe at 08357f35, and a build of 0c9d9016 (before SE-FIT D1)
- Kind: gui
- Class: application
- Recorded class: product
- Origin: existing
- Tried: regressions.ps1 -Routes control-help on both builds.
- Observed: 57 of 58 on both. The child window at QT_SCALE_FACTOR 2 reports "8. the toolbar refineAction card shows 'r': no visible button".
- Expected: The route passes, as recorded earlier at 54/54.
- Error text: none
- Workaround: type r, or use the Mesh menu.
- Session: Claude Code, 2026-12-23 (relay D1)
- Triage: the change that introduced it was not looked for.
- Triage: Test setup. The child ran at pixel ratio 3, where the screen limits the window to 855 px and Refine moves to the overflow menu. At a real ratio of 2, and down to 1000 px, Refine is on the toolbar. The control-help route itself was not run again, because it needs permission for serial routes.
- Status: Fixed (96ba96bb, [display scale checks](validation/fix-ledger/display-scale/checks.txt))

### FIX-334: The CLI rejects a typed command longer than about 200 characters

- Date: 2026-12-23
- Build: bin/evolver.exe 2.70a, headless
- Kind: broken
- Class: application
- Recorded class: product
- Origin: existing
- Tried: `print 1+1+...` on standard input with a loaded datafile, at several lengths.
- Observed: 185 characters work; 215, 245 and 285 answer "syntax error".
- Expected: The command runs, or the message names the length limit.
- Error text: syntax error
- Workaround: split the command into shorter lines.
- Session: Claude Code, 2026-12-23 (relay D3)
- Triage: not traced. The GUI console was not tried.
- Status: Fixed in commit 300e7981. Lines of any length are read whole. Evidence: [checks](validation/fix-ledger/long-commands-and-mcp/checks.txt).

### FIX-335: fluid_solve runs away on an unrefined cylinder tank fill under gravity

- Date: 2026-12-23
- Build: evolver-gui-unit from build-gui at 74cbbf04, bin/evolver.exe 2.70a
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: CylinderTank radius 10 mm, height 30 mm, water, half full, 90 degrees, uniform gravity, no spin, mesh target 2 mm, study refinements 0; then fluid_solve in the CLI.
- Observed: The energy falls without limit (-6.5e21, then -1.4e55) and ERROR 1258 follows.
- Expected: A flat surface, or a refusal of the coarse start.
- Error text: ERROR 1258: Division by zero in constraint 3 content component 1, edge 5.
- Workaround: refine first. `r` and then fluid_solve converged to 683.5456.
- Session: Claude Code, 2026-12-23 (relay D3)
- Triage: probably the gap between a chord and the round wall; not confirmed. A 4 mm mesh with spin ran away too, after one refinement.
- Status: Fixed (f29cb4bf, [solve stop checks](validation/fix-ledger/solve-stop/checks.txt))

### FIX-336: STL export of a saved mesh ran the commands in that file

- Date: 2026-12-24
- Build: branch claude/admiring-dirac-vdqef6 at 678bab9c
- Kind: gui
- Class: application
- Origin: feature
- Tried: Read the saved-mesh reader after E4 fixed the same fault for sequences.
- Observed: The reader started the engine without --data-only, so a dump's read section ran.
- Expected: A saved mesh is read as data.
- Error text: none
- Workaround: open only trusted dumps
- Session: Claude Code, 2026-12-24 (SE-FIT review)
- Triage: found by the review before the merge to main. Introduced with SE-FIT E1.
- Status: Fixed (2367652d, [checks](validation/se-fit-review/checks.txt))

### FIX-337: Case queue commands could write files and start programs

- Date: 2026-12-24
- Build: branch claude/admiring-dirac-vdqef6 at 678bab9c
- Kind: broken
- Class: application
- Origin: feature
- Tried: Compared the refused words with the engine grammar.
- Observed: logfile, postscript, ooglfile, geompipe, parallel_exec, load_library, colorfile :=, a pipe to a string variable and the letters d, F and P were accepted.
- Expected: The queue refuses every command that reaches another file or program.
- Error text: none
- Workaround: none
- Session: Claude Code, 2026-12-24 (SE-FIT review)
- Triage: found by the review before the merge to main. Introduced with SE-FIT B4.
- Status: Fixed (2367652d, [checks](validation/se-fit-review/checks.txt))

### FIX-338: Ask before each solve skipped seven engine jobs

- Date: 2026-12-24
- Build: branch claude/admiring-dirac-vdqef6 at 678bab9c
- Kind: gui
- Class: application
- Origin: feature
- Tried: Compared the tool list behind the preference with the engine jobs.
- Observed: limit_family_find, existence_find, regime_map_run, cold_branch_start, mesh_cleanup, mesh_loop and mesh_target_check started without the question.
- Expected: Each engine job asks when the preference is on.
- Error text: none
- Workaround: none
- Session: Claude Code, 2026-12-24 (SE-FIT review)
- Triage: found by the review before the merge to main. Introduced with SE-FIT.
- Status: Fixed (2367652d, [checks](validation/se-fit-review/checks.txt))

### FIX-339: A click under an export preview reached the hidden design

- Date: 2026-12-24
- Build: branch claude/admiring-dirac-vdqef6 at 678bab9c
- Kind: gui
- Class: application
- Origin: feature
- Tried: Pressed a command handle and clicked the viewport in Design with a preview shown.
- Observed: The hidden handle, gizmo, sketch or face took the press.
- Expected: Only camera controls respond while a preview is shown.
- Error text: none
- Workaround: leave the Export STL or Sequence tab first
- Session: Claude Code, 2026-12-24 (SE-FIT review)
- Triage: found by the review before the merge to main. Introduced with SE-FIT E1.
- Status: Fixed (2367652d, [checks](validation/se-fit-review/checks.txt))

### FIX-340: Stopping a limit family in its last case recorded it as done

- Date: 2026-12-24
- Build: branch claude/admiring-dirac-vdqef6 at 678bab9c
- Kind: broken
- Class: application
- Origin: feature
- Tried: Unit test: cancel at the sixth of six searches.
- Observed: state done, reason "5 qualified, 1 unresolved".
- Expected: state cancelled, reason "Stopped by user".
- Error text: none
- Workaround: none
- Session: Claude Code, 2026-12-24 (SE-FIT review)
- Triage: found by the review before the merge to main. Introduced with SE-FIT 1b.
- Status: Fixed (2367652d, [checks](validation/se-fit-review/checks.txt))

### FIX-341: Mesh cleanup could not restore its checkpoint once the hour budget was spent

- Date: 2026-12-24
- Build: branch claude/admiring-dirac-vdqef6 at 678bab9c
- Kind: broken
- Class: application
- Origin: feature
- Tried: Unit test: a restore command with no time left.
- Observed: Refused as over_budget, which left the rejected trial mesh in the session.
- Expected: The restore runs and is charged.
- Error text: none
- Workaround: load the checkpoint by hand
- Session: Claude Code, 2026-12-24 (SE-FIT review)
- Triage: found by the review before the merge to main. Introduced with SE-FIT C2.
- Status: Fixed (2367652d, [checks](validation/se-fit-review/checks.txt))

### FIX-342: Two memory errors left the allocator lock held

- Date: 2026-12-24
- Build: branch claude/admiring-dirac-vdqef6 at 678bab9c
- Kind: broken
- Class: application
- Origin: existing
- Tried: Read list_realloc and list_free_all in src/utility.c.
- Observed: ERROR 1360 and ERROR 3905 longjmp with mem_mutex locked, so another thread would wait forever.
- Expected: The lock is released before the error.
- Error text: none
- Workaround: none
- Session: Claude Code, 2026-12-24 (SE-FIT review)
- Triage: found by the review before the merge to main.
- Status: Fixed (2367652d, [checks](validation/se-fit-review/checks.txt))

### FIX-343: The viewport redraws without end when its controls are narrowed

- Date: 2026-12-24
- Build: branch claude/admiring-dirac-vdqef6 at 678bab9c
- Kind: gui
- Class: application
- Origin: feature
- Tried: Counted viewport frames with Results shown and nothing running.
- Observed: About 200 frames a second. installSpinOverlay asked for an update on every overlay layout pass, and each frame ran another pass.
- Expected: No frames while idle.
- Error text: none
- Workaround: widen the viewport
- Session: Claude Code, 2026-12-24 (SE-FIT review)
- Triage: found by the review before the merge to main. Introduced with SE-FIT D3.
- Status: Fixed (29307701, [checks](validation/se-fit-review/checks.txt))

### FIX-344: Editing the design while the limit report is open can crash the application

- Date: 2026-12-24
- Build: branch claude/admiring-dirac-vdqef6 at 678bab9c
- Kind: broken
- Class: application
- Origin: feature
- Tried: limit-search route with replaced panels deleted at once.
- Observed: Access violation in BondInterval::paintEvent. The report repainted after its shared probe model was deleted.
- Expected: The report closes and is rebuilt.
- Error text: none
- Workaround: return to the viewport before editing
- Session: Claude Code, 2026-12-24 (SE-FIT review)
- Triage: found by the review before the merge to main. Introduced with SE-FIT 1a.
- Status: Fixed (29307701, [checks](validation/se-fit-review/checks.txt))

### FIX-345: limit-search checked panels that were already replaced

- Date: 2026-12-24
- Build: branch claude/admiring-dirac-vdqef6 at 678bab9c
- Kind: broken
- Class: harness
- Origin: feature
- Tried: Ran the route on 678bab9c and on the review build.
- Observed: Four checks failed on both. A direct panel change left the old panel alive until the next wait ended.
- Expected: The route deletes replaced panels before it looks for the new ones.
- Error text: none
- Workaround: none
- Session: Claude Code, 2026-12-24 (SE-FIT review)
- Triage: found by the review before the merge to main. Introduced with SE-FIT.
- Status: Fixed (29307701, [checks](validation/se-fit-review/checks.txt))

### FIX-401: regression route `limit-search`: four preview, chooser and history checks fail at display scale 1.5

- Date: 2026-12-24
- Build: build-gui evolver-gui.exe at 678bab9c
- Kind: broken
- Class: application
- Origin: unknown
- Tried: routes.sh limit-search (regressions.ps1, off the desktop, display scale 1.5, with five other routes).
- Observed: 1666/1670. "Study restores preview after review", "two-search chooser in report header", "edit marks unchanged report historical" and "undo restores current design" fail.
- Expected: The route passes, as FIX-192 recorded (1639/1639).
- Error text: none
- Workaround: none
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 2)
- Triage: not traced; one run. See [baseline checks](validation/fix-ledger/baseline/checks.txt).
- Status: Fixed | 99498cf4, the route used replaced panels; also stops the idle redraw (29307701 on main), [route and focus checks](validation/fix-ledger/routes-focus/checks.txt)

### FIX-402: regression route `limit-search` in setup mode: volume search checks fail

- Date: 2026-12-24
- Build: build-gui evolver-gui.exe at 678bab9c
- Kind: broken
- Class: application
- Origin: unknown
- Tried: limit-search with EVOLVER_VERIFY_LIMIT_SETUP=1 and QT_SCALE_FACTOR=0.6666666667, off the desktop.
- Observed: 1166/1170. "volume search needs no uniform gravity", "copied volume specification passes the shared MCP validation Missing required argument: design" and "undo restores gas and valid setup" fail. The fourth, "blocked with visible reason Select an active gas body.", is the kind of check in FIX-185.
- Expected: The setup checks pass, and a copied volume specification is accepted by MCP validation.
- Error text: none
- Workaround: none
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 2)
- Triage: not traced; one run. See [baseline checks](validation/fix-ledger/baseline/checks.txt).
- Status: Fixed (69b4483c, [run reason checks](validation/fix-ledger/run-reasons/checks.txt))

### FIX-403: An immediately cancelled replay can return a successful tool response without a job state

- Date: 2026-12-24
- Build: a4dd7946 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace only. Same reply code as FIX-242, in the replay tool.
- Observed: The terminal branch returns r.result without the job id or state and sets isError only for failed, so a replay cancelled in the first 15 seconds can look successful.
- Expected: Name the job id and state, and return an error for a cancelled replay, as export_data does since a4dd7946.
- Evidence: gui/mcp/tools_replay.cpp:193
- Workaround: Read the job with job_status.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 7)
- Triage: confirmed by reading; the reply is now checked on job records.
- Status: Fixed | c463aae0, [reply, save and packaging checks](validation/fix-ledger/replies-saves-packaging/checks.txt)

### FIX-404: Replacing a figure in the Figures panel can leave the old sidecar beside a new image

- Date: 2026-12-24
- Build: a4dd7946 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only. Same pattern as FIX-224, in the Figures panel. Replace a figure and let the sidecar write fail.
- Observed: The image is saved first. If the sidecar then cannot be written, the panel reports a failure but the new image stays beside the old sidecar.
- Expected: Replace both files together or neither, for example with AtomicWrite::replaceTogether.
- Evidence: gui/figurespanel.cpp:121
- Workaround: Capture under a new name.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 7)
- Triage: confirmed by reading; the replacement is now checked with a record that another program holds.
- Status: Fixed | c463aae0, [reply, save and packaging checks](validation/fix-ledger/replies-saves-packaging/checks.txt)

### FIX-405: hessian crashes the engine on a boundary with three parameters

- Date: 2026-12-24
- Build: 015ebe29 (also bfee6545)
- Kind: broken
- Class: application
- Origin: existing
- Tried: In a string model in three dimensions, put one vertex on a boundary with `parameters 3` and run `g 1`, then `hessian`. Classify point does the same.
- Observed: The process ends with a segmentation fault in hessian_init. One and two parameters work.
- Expected: Either take the step or refuse with an error.
- Evidence: src/hessian.c:1794 allocates conhess_base with SDIM-1 columns, and src/hessian.c:1822 writes one column per parameter. gdb places the fault in hessian_init. That the short allocation is the cause is read from the source, not tested with a fix.
- Workaround: Use a free vertex or a level-set constraint instead of a boundary with as many parameters as dimensions.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 8)
- Triage: confirmed 2026-12-24 by a run
- Status: Fixed | 7f03c02b, [deletion and thread checks](validation/fix-ledger/deletion-and-threads/checks.txt)

### FIX-406: regression route `model`: the typed value and focus check fails when the window is off the desktop

- Date: 2026-12-24
- Build: 015ebe29, and the same tree with the GUI source of bfee6545
- Kind: broken
- Class: intermittent
- Origin: existing
- Tried: `routes.sh critical-point model`, several copies side by side.
- Observed: "the rebuilt parameter field keeps the typed 45 and focus, and sends nothing" failed in 5 of 5 runs at 015ebe29 and 3 of 4 with the older GUI source. The other 101 checks pass.
- Expected: The route passes without taking the user's focus, or the check does not depend on the active window.
- Evidence: gui/verify_model.cpp:288, [stability restore checks](validation/fix-ledger/stability-restore/checks.txt)
- Workaround: Compare with a base run on the same host.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 8)
- Triage: Cause not confirmed. The check needs hasFocus(), and the window is not the active one. FIX-149 lists the same check among six failures, but its History-row fix does not cover this one.
- Status: Fixed | ca6b5df4, the route sets the active window itself, [route and focus checks](validation/fix-ledger/routes-focus/checks.txt)

### FIX-407: session_open right after session_close can be refused with "budget: engines"

- Date: 2026-12-24
- Build: 92ef10cb
- Kind: broken
- Class: intermittent
- Origin: existing
- Tried: `gui/mcp/python/test_mcp.py` (host started with `--engines 2`) beside all unit suites and the mesh cleanup script.
- Observed: In group 4 a session_open sent after a successful session_close returned "budget: engines". 1 failure in 2 runs; the run on a less loaded computer passed all 11 groups.
- Expected: A slot is free when session_close returns, or session_open waits briefly for an engine that is closing.
- Evidence: gui/mcp/enginepool.cpp:26, gui/mcp/sessions.cpp:25-32, gui/mcp/python/test_mcp.py:191, [cleanup recovery checks](validation/fix-ledger/cleanup-recovery/checks.txt)
- Workaround: Try session_open again after a moment.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 10)
- Triage: confirmed by running: session_close answered before the engine had ended.
- Status: Fixed | c463aae0, [reply, save and packaging checks](validation/fix-ledger/replies-saves-packaging/checks.txt)

### FIX-408: section route fails intermittently under parallel load

- Date: 2026-12-24
- Build: bdd34526 product code, also 70264eb0
- Kind: flaky (route or product, not traced)
- Class: intermittent
- Origin: existing
- Tried: `section` 21 times with the old product code beside `model-history`, 10 windows at a time.
- Observed: 4 of 21 runs failed: two at 61/64 and 62/64 after 8 s, two at 43/64 and 44/64 after 38 s. First failures include "clear engine default plane 1 for unused-plane fixture" and "fixed FRONT camera". With 70264eb0, 1 of 13 runs failed (62/64, those two checks).
- Expected: 64/64 every run.
- Evidence: gui/verify_section.cpp:32, gui/verify_section.cpp:47, [undo after refine checks](validation/fix-ledger/undo-after-refine/checks.txt)
- Workaround: Run the route again with fewer windows.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 12)
- Triage: Likely cause, not confirmed: the route samples readiness once, 100 ms after a command, and History's own dump can still be running then.
- Status: Fixed | ca6b5df4, the route waits for the settled engine; the triage was right, [route and focus checks](validation/fix-ledger/routes-focus/checks.txt)

### FIX-409: A rejected step keeps the volume that diffusion moved

- Date: 2026-12-24
- Build: 99c22b8c, also 4b51128f
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: `cube.fe`: `g 5`, `diffusion_coeff := 0.05`, `diffusion on`, `m 3`, `check_increase on`, `g`, then `print body[1].target`.
- Observed: Warning 1865 restores the coordinates and the total time, but the target volume stays at -1.6137585981 instead of 1.
- Expected: A rejected step also restores the target volumes.
- Evidence: src/iterate.c (iterate calls diffuse() before save_coords()), src/diffuse.c:24, [iteration rollback checks](validation/fix-ledger/iteration-rollback/checks.txt)
- Workaround: Set the target volumes again after a rejected step.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 14)
- Triage: Confirmed by a run. save_coords() stores volume, pressure and volconst of each body, not its target.
- Status: Fixed | 36b38a83, [engine checks](validation/fix-ledger/engine-leftovers/checks.txt)

### FIX-410: Square curvature energy is ignored when mean curvature is declared too

- Date: 2026-12-24
- Build: bce93a7d, also 35dfeea5
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: `cube.fe` with `mean_curvature_integral: 3` and `square_curvature: 7`, then `recalc` and `print total_energy`.
- Observed: The energy is 26.7846096908, the same as with the mean term alone. The square term alone adds 84.
- Expected: Both terms count, or the second declaration is refused.
- Evidence: src/sqcurve.c (vertex_sq_mean_curvature() returns one of the two terms), [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)
- Workaround: Use the named quantities mean_curvature_integral and sq_mean_curvature.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 15)
- Triage: Confirmed by a run.
- Resolution: the two terms are added, each with its modulus.
- Status: Fixed (ee5dad21, [curvature checks](validation/fix-ledger/curvature/checks.txt))

### FIX-411: div_normal_curvature ignores the square curvature modulus

- Date: 2026-12-24
- Build: bce93a7d, also 35dfeea5
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: `cube.fe` with `square_curvature: 1`, then with 7: `div_normal_curvature on`, `recalc`, `print total_energy`.
- Observed: Both give 14. The curvature part should be 7 times larger with modulus 7.
- Expected: The energy is proportional to the modulus.
- Evidence: src/sqcurve.c (the div_normal_curvature branch of sqcurve_energy_end() adds energy/4 without the modulus and returns before temp_free), [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)
- Workaround: None known.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 15)
- Triage: Confirmed by a run.
- Resolution: same defect as FIX-276.
- Status: Fixed (ee5dad21, [curvature checks](validation/fix-ledger/curvature/checks.txt))

### FIX-412: Seed Sweep stops because a vertex hits too many constraints

- Date: 2026-12-24
- Build: 99c22b8c and later, not 4b51128f
- Kind: broken
- Class: numerical
- Origin: correction
- Recorded: Origin introduced by 99c22b8c (FIX-262 to FIX-266)
- Tried: Route `files`, which runs a one-seed sweep (W2, bond 0.3, one iteration) with a private engine.
- Observed: The sweep ends with "Vertex 7 hits more constraints than dimension of space" (error 5883) in every run.
- Expected: The sweep finishes, as with the engine of 4b51128f.
- Evidence: src/iterate.c, src/cnstrnt.c:365, gui/verify_files.cpp:249, [settings reload checks](validation/fix-ledger/settings-reload/checks.txt)
- Workaround: None known.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 15)
- Triage: Confirmed by engine swap: same GUI, 116/116 with 4b51128f, 115/116 with 35dfeea5. Cause in iterate.c not traced.
- Status: Fixed in commit 5eafdf54, same cause as FIX-174. Route files passes 116 of 116. Evidence: [corner and deletion checks](validation/fix-ledger/corners-and-deletion/checks.txt).

### FIX-413: Listing or dumping a command that uses eprint never ends

- Date: 2026-12-24
- Build: 788b77ef, also 97a06a34
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: `e1 := { print (eprint xx)+yy }`, then `dump "z.dmp"`, with a parameter xx.
- Observed: The program does not come back (stopped after 30 s) and the dump is not finished.
- Expected: The dump holds `eprint xx` and ends.
- Evidence: src/yexparse.c (case EPRINT_NODE stores no left operand, so the printer calls itself with the same node), src/exprint.c (case EPRINT_NODE, which also prints "print" instead of "eprint"), [printed expression checks](validation/fix-ledger/printed-expressions/checks.txt)
- Workaround: Use eprint only in commands that are not stored.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 16)
- Triage: Confirmed by a run. The cause is read from the source.
- Status: Fixed | aef1e2d6, [engine checks](validation/fix-ledger/engine-leftovers/checks.txt)

### FIX-414: Arithmetic after on_constraint N moves into the constraint number on reload

- Date: 2026-12-24
- Build: 788b77ef, also 97a06a34
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: `e5 := { print (vertex[1].on_constraint 1)*7 }`, dump and reload, vertex 1 on constraint 1.
- Observed: 7 before, 0 after. The dump holds `vertex[1].on_constraint 1*7`, which asks for constraint 7. A sum of `(vv.on_constraint 1)+5` changes in the same way.
- Expected: The dump keeps the parentheses around the whole test. hit_constraint, value_of_constraint and on_boundary have the same grammar and need the same check.
- Evidence: src/exprint.c (ON_CONSTRAINT_NODE, QUALIFIED_ATTRIBUTE_NODE), src/command.yac (fullattrib: ON_CONSTRAINT_TOK rexpr), [printed expression checks](validation/fix-ledger/printed-expressions/checks.txt)
- Workaround: Store the test in a variable first, or put it last: 7*(vertex[1].on_constraint 1).
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 16)
- Triage: Confirmed by a run.
- Status: Fixed | aef1e2d6, [engine checks](validation/fix-ledger/engine-leftovers/checks.txt)

### FIX-415: The integrands route gets another energy after five steps since the new step choice

- Date: 2026-12-24
- Build: 35dfeea5 and later, not 4b51128f
- Kind: broken
- Class: numerical
- Origin: correction
- Recorded: Origin introduced by 99c22b8c (FIX-262 to FIX-266)
- Tried: Route `ide-port-integrands`; also its probe ep.fe (`e1: p1` on constraint 1) on the plain CLI with `g 5`.
- Observed: 25 of 26 checks pass. The energy is -30.0626352878923; the route expects -3.82417137478448, the value with 4b51128f. The steps differ from the first one (scale 0.730622, was 0.560063).
- Also: Route `startup` fails 1 of 181 for the same reason. On cube.fe, `g 5; r; g 5` gives 4.9074906180440649 since 35dfeea5; the route expects 4.9074902782689858 (gui/verify_startup.cpp), the value with 4b51128f.
- Expected: Decide whether the new steps are right for this unbounded energy. If they are, the expected number needs a reason in the route; if not, fix iterate.c.
- Evidence: gui/verify_ideport_integrands.cpp:302, src/iterate.c, [printed expression checks](validation/fix-ledger/printed-expressions/checks.txt)
- Workaround: None needed; the route fails, not a user control.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 16)
- Triage: Confirmed by running four CLI builds. Look at it together with FIX-412.
- Status: Fixed | f239dded, [engine checks](validation/fix-ledger/engine-leftovers/checks.txt)

### FIX-416: Reversing facets changes the body volume of a Lagrange torus model

- Date: 2026-12-24
- Build: fe689792, and the same in b78ab438
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: fe/twointor.fe on the CLI: g 3, lagrange 2 (or 4), g 2, reverse_orientation facets, recalc.
- Observed: body[1].volume goes from 0.5 to 0.1875. The area stays right. The linear and quadratic models keep 0.5.
- Expected: The volume does not depend on the orientation of a facet.
- Evidence: src/torvol.c:1012, [reversal and attachment checks](validation/fix-ledger/reversal-attachment/checks.txt)
- Workaround: Reverse facets before changing to the Lagrange model.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 17)
- Triage: Confirmed by running. Likely cause: the Lagrange torus volume multiplies by the NEGBOUNDARY sign, which the linear and quadratic versions do not, and the body method already changes sign.
- Status: Fixed | 44f67293, [volume checks](validation/fix-ledger/content-volumes/checks.txt)

### FIX-417: Reversing a curved edge that crosses a period moves its interior points

- Date: 2026-12-24
- Build: fe689792, and the same in b78ab438
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: fe/twointor.fe on the CLI: g 3, M 2 (or lagrange 2, lagrange 4), g 2, reverse_orientation edges, recalc.
- Observed: total_area goes from 3.343 to 28.42 (order 4: 33.63). A second reversal restores it.
- Expected: The same surface. The interior points are stored in the cell of the tail, which changes, so they need the wrap of the edge applied.
- Evidence: src/modify.c (reverse_orientation_edge), src/utility.c (get_facet_verts), [reversal and attachment checks](validation/fix-ledger/reversal-attachment/checks.txt)
- Workaround: Reverse edges in the linear model.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 17)
- Triage: Confirmed by running, for the quadratic and Lagrange models. Edges without a wrap are right.
- Status: Fixed | 44f67293, [volume checks](validation/fix-ledger/content-volumes/checks.txt)

### FIX-418: A dump with a string facet that has no edges cannot be loaded

- Date: 2026-12-24
- Build: fe689792, and the same in b78ab438
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: A string model with one edge on facet 2: unset edge[4] frontbody, dump, then load the dump.
- Observed: The dump has a line with only the facet number, and the reader stops with error 1158, "Face 2 has too few edges".
- Expected: A dump loads again: either the reader accepts the empty facet, or the dump leaves it out with its body side.
- Evidence: src/dump.c (faces), src/lexinit.c:3204, [reversal and attachment checks](validation/fix-ledger/reversal-attachment/checks.txt)
- Workaround: Dissolve the empty facet before saving.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 17)
- Triage: Confirmed by running.
- Status: Fixed | f3bb3a1e, [engine checks](validation/fix-ledger/engine-leftovers/checks.txt)

### FIX-419: The reader overwrites a corner of simplex edges that are triangles

- Date: 2026-12-24
- Build: 4bb21869, and the same in 2d25ab2c
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: A simplex model of surface dimension 3 with the edge element "1 2 3 4", then a dump.
- Observed: The dump lists the edge as 2 4 4. The reader takes the last vertex as the head and stores it at the head place, which is the second corner. In the Lagrange model the corner at the end of the first row is overwritten in the same way.
- Expected: The edge keeps the vertices of the datafile.
- Evidence: src/lexinit.c:2617, src/inline.h (set_edge_headv), [simplex model checks](validation/fix-ledger/simplex-model/checks.txt)
- Workaround: None for surface dimension 3 or more. Leave out edge elements where they are not needed.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 18)
- Triage: Confirmed by running.
- Status: Fixed | f3bb3a1e, [engine checks](validation/fix-ledger/engine-leftovers/checks.txt)

### FIX-420: simplex_vector_integral is 0 in the linear simplex model

- Date: 2026-12-24
- Build: 4bb21869, and the same in 2d25ab2c
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: A tetrahedron of four simplex facets with a quantity of method simplex_vector_integral on each facet (integrand x*z+y, y^2, x+z^2).
- Observed: The quantity and each facet value are 0. q_facet_setup() points at the coordinates of a simplex facet but never copies them. In the Lagrange model the method refuses with error 1552.
- Expected: The value of the integral.
- Evidence: src/quantity.c:3911-3917, [simplex model checks](validation/fix-ledger/simplex-model/checks.txt)
- Workaround: Use the Lagrange model with facet_vector_integral for surface dimension 2.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 18)
- Triage: Confirmed by running.
- Status: Fixed | f3bb3a1e, [engine checks](validation/fix-ledger/engine-leftovers/checks.txt)

### FIX-421: An undefined vertex number in a Lagrange facet list can crash the reader

- Date: 2026-12-24
- Build: 4bb21869, and the same in 2d25ab2c
- Kind: broken
- Class: risk
- Origin: existing
- Tried: A soap film with lagrange_order 2 and vertex number 900000000 in the "vertices" list of a facet.
- Observed: The program stops with a segmentation fault. This branch tests vlist[number] without comparing the number with the length of the list. The simplex and edge branches compare it first.
- Expected: Error 1162, "vertex is not defined".
- Evidence: src/lexinit.c, error 1162, [simplex model checks](validation/fix-ledger/simplex-model/checks.txt)
- Workaround: Correct the vertex number in the datafile.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 18)
- Triage: Confirmed by running.
- Status: Fixed | f3bb3a1e, [engine checks](validation/fix-ledger/engine-leftovers/checks.txt)

### FIX-422: A boundary content integral has the opposite sign of a constraint content integral

- Date: 2026-12-24
- Build: 03a64239, and the same in 789bc7b1
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: A triangle at z = 1 with one edge in the x direction on parametric boundary 1 with content c1: 3, and the same edge on a constraint with that content.
- Observed: The front body has volume -2.5 with the boundary and 3.5 with the constraint. The manual says that boundary integrals are implemented with the same syntax as for level set constraints, and gives one sign rule. The string model has the same difference.
- Expected: One sign rule, or a manual that states the difference. A change of sign would alter existing datafiles, such as fe/column.fe, so the user must choose.
- Evidence: apply_edge_content_meths() and apply_vertex_content_meths() in src/trirevis.c, doc/datafile.htm ("Parameterized boundary declaration"), [content rank checks](validation/fix-ledger/content-rank/checks.txt)
- Workaround: Negate the content of a boundary, and check the volume after loading.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 19)
- Triage: Confirmed by running.
- Status: Fixed | 215ada19, the user chose to keep the sign: the manual now states that boundary content has the opposite sign of constraint content, in both models, and the listing in doc/column.htm has the sign of fe/column.fe, [boundary content checks](validation/fix-ledger/boundary-content-sign/checks.txt)

### FIX-423: The protocol reports a negative content rank as 0

- Date: 2026-12-24
- Build: 03a64239, and the same in 789bc7b1
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static trace: read how the engine writes content_rank of constraints and boundaries into a snapshot.
- Observed: add_count() writes every negative number as 0, and the schema allows only digits. The GUI then shows content rank 0 for rank -1.
- Expected: The rank as declared. Protocol v1 is frozen, so this needs an optional field.
- Evidence: src/bridge.c (add_count, content_rank), gui/protocol/schema.json, gui/model.cpp:663, [content rank checks](validation/fix-ledger/content-rank/checks.txt)
- Workaround: Read the rank in the datafile or with list constraint.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 19)
- Triage: unconfirmed
- Status: Fixed | ba9e2000, [volume checks](validation/fix-ledger/content-volumes/checks.txt)

### FIX-424: Classic mode ignores content ranks in quadratic volumes and in all volume gradients

- Date: 2026-12-24
- Build: 03a64239, and the same in 789bc7b1
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: One triangle with an edge on two constraints with content of ranks 1 and 2, body volume fixed at 1. M 1 and M 2, recalc, g, with and without -q.
- Observed: Quadratic model: volume 4.1667 in classic mode and 1.1667 with -q. Linear model: the volumes agree (1.1667), but after g the classic run gives warning 1055 (no convergence in 10 projections), volume 1.00241 and pressure 0.17334, where -q gives 0.999986 and 0.52634. The gradients add the content of every constraint.
- Expected: The rank rules of calc_constr_content_e() in the quadratic volume and in the gradients, so that both modes agree.
- Evidence: src/cnstrnt.c (constr_edge_content_q, constr_vol_grad_q), src/filml.c (film_constr_grad), src/stringl.c (string_constr_grad), [content rank checks](validation/fix-ledger/content-rank/checks.txt)
- Workaround: Use convert_to_quantities or -q.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 19)
- Triage: Confirmed by running.
- Status: Fixed | 44f67293, [volume checks](validation/fix-ledger/content-volumes/checks.txt)

### FIX-425: idiv overflows a 32-bit integer and can hang the engine

- Date: 2026-12-24
- Build: a0c4be2b
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: 3e9 idiv 2, and -2147483648 idiv -1, as literals and with a variable, on the CLI.
- Observed: The first prints -1073741824 in both forms. The second never returns in both forms, probably because the division fault is raised again and again.
- Expected: 1500000000 and 2147483648, or an error.
- Evidence: src/yexparse.c (IDIV_NODE), and the IDIV_NODE cases in src/evaltree.c, src/eval_all.c and src/eval_sec.c cast to int
- Workaround: Keep both operands below 2^31 in size.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 22)
- Triage: Confirmed by running.
- Status: Fixed | aef1e2d6, [engine checks](validation/fix-ledger/engine-leftovers/checks.txt)

### FIX-426: A dump with a command-only attribute in an integrand does not load

- Date: 2026-12-24
- Build: 39633cc0
- Kind: broken
- Class: application
- Origin: existing
- Tried: vv := `define quantity qq energy method facet_scalar_integral scalar_integrand: frontbody*x;`, 1 and then dump.
- Observed: The dump has scalar_integrand: frontbody*x, and reading it gives error 2381, because frontbody is a keyword only in commands. mean_curvature, sqcurve and backbody are the same kind of name.
- Expected: The datafile reader accepts these attributes in an expression, or the definition refuses them.
- Evidence: src/lexyy.c:3662, [derivative checks](validation/fix-ledger/attribute-derivatives/checks.txt)
- Workaround: Define the quantity again after loading a dump without it.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 23)
- Triage: Confirmed on the candidate CLI.
- Status: Fixed | 95f1c4b1, [method checks](validation/fix-ledger/expressions-methods/checks.txt)

### FIX-427: Incomplete elliptic E loses accuracy or fails at the ends of its parameter range

- Date: 2026-12-24
- Build: 6f7bef33
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: incompleteEllipticE(phi,m) and its derivatives against quadrature, with the probe of scripts/elliptic-check.py.
- Observed: At phi=9.9e-5, m=1e6 the value is -1.389e-4. At phi=pi/4, m=1e-20 the m slope is 0 and the second m derivative 1.25e19. At m=1 the Hessian is nan and inf. For m=1 and phi > pi the value is error 2663. At phi=1.55, m=0.95 the value is off by 3e-12.
- Expected: 9.884e-5; -0.07135 and -0.01113; finite entries (-0.7071, -0.3536 and -0.02304 at phi=pi/4); the integral of |cos(t)|; and about 1e-15.
- Evidence: src/userfunc.c: the series below 1e-4 has m^3/40 where m^2/40 is right, the slopes divide by m and m-1, and RD() has 3*ee2*ee4 where DLMF 19.36.2 has 3/20. [quadrature checks](validation/fix-ledger/elliptic-f/checks.txt)
- Workaround: Keep m between 0.1 and 0.99, where the check found errors below 1e-10.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 24)
- Triage: Confirmed by running.
- Status: Fixed | 667a0854, [method checks](validation/fix-ledger/expressions-methods/checks.txt)

### FIX-428: Curvature force on a vertex of a curved constraint ignores the turning tangent plane

- Date: 2026-12-24
- Build: ee5dad21, also e8998993
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: An octahedron with square_curvature 7 or mean_curvature_integral 3 and one vertex on the sphere x^2+y^2+z^2 = 1.05. Compared __force along the sphere with differences of total_energy.
- Observed: The tangential force of that vertex is off by 0.6 to 3.6 times the largest derivative. The other vertices agree to 2e-7. On a plane constraint all vertices agree.
- Expected: The derivative includes the change of the constraint normal with position, which needs the constraint Hessian.
- Evidence: src/sqcurve.c, vertex_curvature() projects the area gradient to the tangent plane, and the partials keep that plane fixed. The older code did the same. [curvature checks](validation/fix-ledger/curvature/checks.txt)
- Workaround: Use a plane constraint for such vertices, or fix them.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 25)
- Triage: Confirmed by running.
- Status: Fixed | 613db58c, [method checks](validation/fix-ledger/expressions-methods/checks.txt)

### FIX-429: Tangent of a circular arc edge has no third component

- Date: 2026-12-24
- Build: 198efa5b (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only. Follow vertex popping in a quadratic string model in three dimensions with circular_arc_draw on, which circular_arc_length switches on.
- Observed: get_edge_tail_tangent() computes the arc from x and y and sets x[0] and x[1] only. The caller keeps whatever its vector held in x[2]. If two points coincide it returns a zero tangent, also when the edge has a chord.
- Expected: The tangent of the arc in the plane of its three points.
- Evidence: src/utility.c:1470-1491, src/verpopst.c:104, src/verpopst.c:324, src/verpopst.c:1030
- Workaround: Turn circular_arc_draw off before popping vertices in three dimensions.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 27)
- Triage: Confirmed by running: popped vertices in 3 and 4 dimensions.
- Status: Fixed | 3e810e2a, [method checks](validation/fix-ledger/expressions-methods/checks.txt)

### FIX-430: Facet method spherical_area gives nan for a facet with coincident vertices

- Date: 2026-12-24
- Build: 5983f109, also 198efa5b
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Two facets on the unit sphere with method spherical_area, one with vertices 1 and 2 both at (1,0,0). Printed the quantity, then ran g 1 with scale 0.
- Observed: The quantity is nan and so are the forces. The vertices then fail to converge to the constraint, and the step is undone with warning 1864.
- Expected: Area 0 for that facet, and finite forces or a numbered error.
- Evidence: src/method2.c:1265-1319, the angles divide by v, which is 0 when a side is 0, and the gradient by sqrt(1-u*u).
- Workaround: Remove facets with zero-length edges first.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 28)
- Triage: Confirmed by running.
- Status: Fixed | f2a79bc4, [method checks](validation/fix-ledger/expressions-methods/checks.txt)

### FIX-431: Classify stops with error 3023 on a model with fewer modes than it asks for

- Date: 2026-12-24
- Build: ebd14174, and before it
- Kind: broken
- Class: application
- Origin: existing
- Tried: The commands Classify sends, on a string with one free vertex (two modes): g 20, ritz(-1e-3,5), then eigenvalues[1] to eigenvalues[5].
- Observed: ritz lists two values and sets the size of eigenvalues to 2. Reading eigenvalues[3] stops with "ERROR 3023: Array index 1 of array eigenvalues is 3; exceeds bound of 2". By reading the source, Classify then ends before it restores the surface and the Hessian settings; no label is given.
- Expected: The loop stops at the number of modes the model has, and the model is classified. parseClassify already accepts such a listing.
- Evidence: gui/criticalpoint.cpp, the gui_ritz loop in classifyCommand; src/hessian2.c:1441, src/symtable.c:1239
- Workaround: Ask for no more eigenvalues than the model has free coordinates.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 30)
- Triage: engine error confirmed by running, the state left behind by reading only
- Status: Fixed | c463aae0, [reply, save and packaging checks](validation/fix-ledger/replies-saves-packaging/checks.txt)

### FIX-432: Deleting edges with star_finagling on stops with internal error 3982

- Date: 2026-12-24
- Build: c3aad917, and the same in 589d5b2f
- Kind: broken
- Class: application
- Origin: existing
- Tried: `star_finagling on; delete edges` on gui/fluid/templates/08-solder-column.fe.
- Observed: "ERROR 3982: Internal error: star_finagle() edge 178: head_valence 0 != tail_valence 1". A few random sequences with star_finagling on also ran past 4 seconds.
- Expected: The edge is deleted or refused.
- Evidence: src/modify.c, star_finagle(), [corner and deletion checks](validation/fix-ledger/corners-and-deletion/checks.txt)
- Workaround: Leave star_finagling off (the default).
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 34)
- Triage: Confirmed by running both builds. Cause not traced.
- Status: Fixed | a4beef8b, [deletion and thread checks](validation/fix-ledger/deletion-and-threads/checks.txt)

### FIX-433: A boundary error during an edge deletion leaves a quadratic mesh broken

- Date: 2026-12-24
- Build: c3aad917, and the same in 589d5b2f
- Kind: broken
- Class: application
- Origin: existing
- Tried: `quadratic; delete edges; C` on gui/fluid/templates/08-solder-column.fe.
- Observed: "ERROR 9000: Extrapolate does not converge in 10 steps" stops the deletion half way. C then reports bad facetedge chains, and later deletions end in error 2480.
- Expected: The deletion finishes or is undone before the error.
- Evidence: src/boundary.c:176, src/trirevis.c delete_edge(), [corner and deletion checks](validation/fix-ledger/corners-and-deletion/checks.txt)
- Workaround: Delete edges in the linear model.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 34)
- Triage: Confirmed by running both builds. Cause not traced.
- Status: Fixed | a4beef8b, [deletion and thread checks](validation/fix-ledger/deletion-and-threads/checks.txt)

### FIX-434: Error 2198 stops an edge deletion half way

- Date: 2026-12-24
- Build: c3aad917, and the same in 589d5b2f
- Kind: broken
- Class: application
- Origin: existing
- Tried: `random_seed := 9; unset vertices constraint 1; delete edges; C` on gui/fluid/templates/06-rod-bridge.fe.
- Observed: "ERROR 2198: Edge amenity failed second time through on edge 1175". C then reports facetedges that disagree with their neighbors.
- Expected: The deletion is refused before the mesh changes.
- Evidence: src/trirevis.c delete_edge(), error 2198, [corner and deletion checks](validation/fix-ledger/corners-and-deletion/checks.txt)
- Workaround: Take the constraint off the edges as well as the vertices first (not tried).
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 34)
- Triage: Confirmed by running both builds. Cause not traced.
- Status: Fixed | a4beef8b, [deletion and thread checks](validation/fix-ledger/deletion-and-threads/checks.txt)

### FIX-435: regression route `limit-search` in family gap mode: the second lost worker belongs to another case

- Date: 2026-12-24
- Build: 69b4483c, and the same in 38b51f98
- Kind: broken
- Class: application
- Origin: existing
- Tried: limit-search with EVOLVER_VERIFY_LIMIT_SETUP=4 and QT_SCALE_FACTOR=0.6666666667, off the desktop.
- Observed: 9/10. "06 gap kept, next case on its own branch, reverse complete" fails. The rows are forward 0 unresolved, forward 10 done, reverse 10 unresolved, reverse 0 done. Both gaps give "Probe p00 attempt 1: Engine exited or failed".
- Expected: The route loses both workers of the first forward case, and the reverse trace is complete.
- Evidence: gui/verify_limitsearch.cpp, the EVOLVER_VERIFY_LIMIT_SETUP value 4 block, [run reason checks](validation/fix-ledger/run-reasons/checks.txt)
- Error text: none
- Workaround: none
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 37)
- Triage: Fails in every run, before and after task 37. Cause not traced. The rows suggest that the two traces run at the same time, so the route ends one worker of each.
- Status: Fixed | e794b5fd, application fault: a worker lost while measuring was never retried, [route and focus checks](validation/fix-ledger/routes-focus/checks.txt)

### FIX-436: agent overlay: a callout on a control inside a highlighted dock shows only its number

- Date: 2026-12-24
- Build: 80825919, and the same in 124a563a
- Kind: broken
- Class: application
- Origin: existing
- Tried: route early-fixes: numbered highlight of two viewport buttons and the Console dock, then a callout with a title and text on the console command field.
- Observed: The callout is collapsed to its marker, number 4. Its title and text appear nowhere in the window.
- Expected: The callout shows its text, as it does when the dock around the control is not highlighted.
- Evidence: gui/tutorial/placement.cpp, placeTags(): a tag may not touch any highlighted target, and the dock surrounds the command field. [early fix checks](validation/fix-ledger/early-fixes/checks.txt)
- Error text: none
- Workaround: clear the highlight on the dock before the callout
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 38)
- Triage: Seen in the route's capture. A highlighted target that contains the callout's own target should not block the tag.
- Status: Fixed | 994a7cc6, [icon, overlay and Results checks](validation/fix-ledger/icons-overlay-results/checks.txt)

### FIX-437: Coloured feature icons are hard to see in the light theme

- Date: 2026-12-24
- Build: c8598f2f, and the same in 678bab9c
- Kind: broken
- Class: application
- Origin: existing
- Tried: route early-fixes: Design with a tank and gas, light theme.
- Observed: The Tank and Gas icons in the Browser and the history bar are pale. The Tank icon almost vanishes on the Browser panel over the dark viewport.
- Expected: The icons read as clearly as in the dark theme.
- Evidence: gui/resources/icons/evolver/ev-wall.svg has the fixed stroke #b8c0cc and ev-bubble.svg #9fd0ff. 32 ev- icons have a fixed stroke colour, and Theme::icon() replaces only currentColor. [browser and tank checks](validation/fix-ledger/browser-tank/checks.txt)
- Error text: none
- Workaround: none
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 39)
- Triage: Give each fixed colour a light variant in Theme::icon(), or theme tokens for the feature colours.
- Status: Fixed | 994a7cc6, [icon, overlay and Results checks](validation/fix-ledger/icons-overlay-results/checks.txt)

### FIX-438: A verification route comes to the foreground with EVOLVER_VERIFY_NO_FOCUS set

- Date: 2026-12-24
- Build: 4ffac797, evolver-gui.exe 1e61255c9dad3746
- Kind: broken
- Class: harness
- Origin: existing
- Tried: route fluid-vanes in child mode on the user's desktop with EVOLVER_VERIFY_NO_FOCUS=1, sampling the foreground window every 0.2 s.
- Observed: a window of an evolver-gui process was in the foreground in 46 of 172 samples. The sampler recorded the name only, so another session's window is possible but none was seen.
- Expected: the user's program stays in the foreground.
- Error text: none
- Workaround: run the route on a separate Windows desktop (0 of 83 samples). Screen grabs are white there, so early-fixes loses 8 checks.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 40)
- Triage: find which window activates. VerificationWindows in gui/main.cpp sets WA_ShowWithoutActivating on Polish only.
- Status: Fixed | f25a24b2, every activation is refused, not only the first show, [route and focus checks](validation/fix-ledger/routes-focus/checks.txt)

### FIX-439: Opening Results during a sweep takes about 100 ms at a pixel ratio of 3

- Date: 2026-12-24
- Build: 473f1ac1, evolver-gui.exe 96dc68ddb5c9ec24
- Kind: broken
- Class: application
- Origin: existing
- Tried: route fluid-vanes in child mode, QT_SCALE_FACTOR=2 on a display at 150 %, three times.
- Observed: "partial Stop max event-loop gap" 95, 97 and 101 ms. The check allows 100, so it fails now and then. At factors 1 and 1.5 it is 60 and 70 ms.
- Expected: below 100 ms with a margin.
- Error text: none
- Workaround: none needed
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 40)
- Triage: the window is painted twice in one event-loop turn, about 40 ms each, and the panel is built in 25 ms. The limit search panel (limitSearchResults) is built with the Report page while the Sweep tab is shown, and its layout runs between the two paints. Building it when first shown is untested. Settling the layouts in showDesignPanel, or skipping the second pass of Responsive::restoreView, did not help.
- Cause: The cause was the double paint, not the limit search view: tables lay themselves out after the first repaint.
- Status: Fixed | 7fd95c1b, e203d22c, [icon, overlay and Results checks](validation/fix-ledger/icons-overlay-results/checks.txt)

### FIX-440: The overflow arrow of the toolbar and menu bar is almost invisible in the dark theme

- Date: 2026-12-24
- Build: build-gui evolver-gui.exe, control-help capture of 2026-12-23
- Kind: gui
- Class: application
- Origin: existing
- Tried: looked at scale-2/card-hold.png, a window 855 px wide.
- Observed: the arrows that open the hidden toolbar actions and menus are near black on the dark bar, so nothing shows that Refine is behind one.
- Expected: the arrows have the contrast of the other icons.
- Error text: none
- Workaround: widen the window, or use the menus and Ctrl+R.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 41)
- Triage: qt_toolbar_ext_button and qt_menubar_ext_button probably draw Fusion's own arrow, not a themed icon. Not checked in the light theme.
- Status: Fixed | 994a7cc6, [icon, overlay and Results checks](validation/fix-ledger/icons-overlay-results/checks.txt)

### FIX-441: The sleeve starting shape collapses during Solve

- Date: 2026-12-24
- Build: ac953a8e, evolver-gui.exe of build-gui, engine and CLI of build-native-270
- Kind: broken
- Class: harness
- Origin: existing
- Tried: route channel-physics with EVOLVER_CC_GROUP=shape-sleeve (circle tube, volume 1, thickness 0.29, mesh 0.1).
- Observed: the energy starts at 3.53, rests near 2.91 after about 100 steps of the first "go 4000" and then falls to 2.06. 18233 warnings "Zero area for facet" follow. The Solve was stopped after 40 min.
- Expected: the collar reference 2.9027 within 1e-2, as recorded in November (2.9162 in planning/fluid/validation/cc-task-23/checks.txt).
- Error text: WARNING! Zero area for facet 2862.
- Workaround: none known
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 42)
- Triage: 10 CLI builds collapse on the same datafile, among them the old engine 2.30c and the builds before and after task 14. So look at the datafile and its program, not at the engine: compare the seed, the axis pin and the 4000 steps before the first refinement with the November design. The energy plateau near 2.91 suggests a saddle that the long conjugate gradient run leaves. Hidden until now by FIX-145.
- Status: Fixed | d6f6698c, not a program fault: the collar at volume 1 is an unstable equilibrium, so the route now solves a stable one (volume 3.5, theta 20), [sleeve checks](validation/fix-ledger/sleeve-start/checks.txt)

### FIX-442: Other saves and clipboard checks still lack the wait of FIX-071 and FIX-152

- Date: 2026-12-24
- Build: 7c05d48e
- Kind: broken
- Class: application
- Origin: existing
- Tried: static search for QSaveFile and for clipboard()->text() after the fixes of task 43.
- Observed: saveDesign (gui/fluid/designpanel.cpp:1019), RunStore::write (gui/mcp/runstore.cpp:188), saveViewportImage (gui/files.cpp:385), the design save tool (gui/mcp/tools_design.cpp:152) and about ten more writers commit a QSaveFile once. A program that has the file open for some milliseconds makes them fail with "Access is denied". The routes limit-search, settings, visual-fixes, ui-sweep and viewport-image read the clipboard without checking that they still own it.
- Expected: the writers wait as AtomicWrite::replace does, and the routes use Verify::copiedText.
- Error text: Access is denied.
- Workaround: save again.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 43)
- Triage: static report. The mechanism is shown in [checks](validation/fix-ledger/intermittent-routes/checks.txt). Writers with a plain byte array can call AtomicWrite::replace.
- Status: Fixed | c463aae0, f9bd028a, [reply, save and packaging checks](validation/fix-ledger/replies-saves-packaging/checks.txt)

### FIX-443: stage.ps1 changes the caller's PATH and folder, and its record can lack the engine compiler

- Date: 2026-12-24
- Build: c391fdfa
- Kind: broken
- Class: harness
- Origin: existing
- Tried: packaging/windows/stage.ps1 with build-gui and build-native-270, and a reading of its environment edits.
- Observed: the script sets PATH and the current folder and restores neither, as selftest.ps1 did in FIX-304. In build.txt the line "engine/CLI compiler:" is empty, because CMakeCache.txt has CMAKE_C_COMPILER:UNINITIALIZED= and the pattern accepts only FILEPATH and STRING.
- Expected: both are restored on every exit, and the compiler is recorded for any cache type.
- Workaround: start the script in a PowerShell process of its own, and read the compiler from CMakeCache.txt.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 46)
- Triage: the empty line was seen in a real run, the environment part is a static report.
- Status: Fixed | 5775e34e, [reply, save and packaging checks](validation/fix-ledger/replies-saves-packaging/checks.txt)

### FIX-444: check.ps1 cannot start: the route inventory and six ledger entries stop consistency.ps1

- Date: 2026-12-24
- Build: 9f1d6766
- Kind: broken
- Class: harness
- Origin: correction
- Tried: tools/regression/check.ps1 with any route.
- Observed: consistency.ps1 stops at the status of FIX-001, then of FIX-218, then at the origin of FIX-412, and then at "duplicate CLI registration" for stl-export and sequence. main.cpp only looks for those two names to set the pixel ratio (FIX-193); it does not register them.
- Expected: the wrapper starts, and a route that is registered twice is still an error.
- Session: Claude Code, 2026-12-24 (fix-ledger relay, task 47)
- Triage: reproduced
- Seen again: 2026-12-30, branch claude/learn at d350b0ce, Claude Code (Learn Task 69). consistency.ps1 stops at the origin of FIX-469. FIX-473 has no Status line, which also fails tools/regression/tests.ps1. FIX-346 to FIX-349 and most entries from FIX-469 to FIX-512 have an Origin, Class or Status outside the allowed words.
- Status: Fixed (6cc9709a: FIX-346 to FIX-349 and FIX-469 to FIX-512 use the allowed words; consistency.ps1 and tests.ps1 complete)

### FIX-445: With named quantities, a string facet with a front and a back body gives the front body no volume

- Date: 2026-12-25
- Build: cd781ec1, and the same in 7be90552
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: a closed string cell of area 4, bodies "1 1" and "3 -1", loaded with -q, then recalc.
- Observed: volumes 0 and -4. Classic mode gives 4 and -4.
- Expected: the same volumes in both modes.
- Workaround: classic mode, or only one body on each facet.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.1)
- Triage: Confirmed by running. check_edge_vol_methods() kept only one body for each facet, and only two facets on an edge.
- Status: Fixed | 44f67293, [volume checks](validation/fix-ledger/content-volumes/checks.txt)

### FIX-446: With named quantities, a one-sided constraint that a string vertex does not hit still adds its content

- Date: 2026-12-25
- Build: 44f67293, and the same in 7be90552
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: a string chain that ends at x = 0.5 on "constraint 1" and on "constraint 2 nonnegative" (x = 0) with a content integral, loaded with -q.
- Observed: body volume -2.5, then warnings 1055 and 1792 and error 3005 after g. Classic mode leaves out the constraint that is not hit: volume 5.
- Expected: the same volumes in both modes.
- Evidence: src/trirevis.c (apply_vertex_content_meths tests only the ranks), src/cnstrnt.c (calc_constr_content_v tests CON_HIT_BIT), [volume checks](validation/fix-ledger/content-volumes/checks.txt)
- Workaround: classic mode, or take the vertex off the constraint.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.1)
- Triage: Confirmed by running. Hits change during a step, also in worker threads, so a test when the methods are applied is not enough. The energy of such a constraint counts in both modes.
- Status: Fixed | ab87bc6a, [method checks](validation/fix-ledger/expressions-methods/checks.txt)

### FIX-447: The sign of a vertex on a constraint is lost by -q and by a dump

- Date: 2026-12-25
- Build: 44f67293
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: a string chain with its end on "constraint -1" (or set vertex[1] orientation -1), with a content integral.
- Observed: classic volume 21.5 instead of 19.5, as the sign asks. With -q it is 19.5. The dump writes "constraints 1", so its reload gives 19.5.
- Expected: both modes and the reload agree, or the sign is refused.
- Evidence: src/lexinit.c (negative constraint number of a vertex sets NEGBOUNDARY), src/method1.c (vertex_scalar_integral ignores it), src/dump.c (written for edges only)
- Workaround: change the sign in the integrand.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.1)
- Triage: Confirmed by running. The manual gives an orientation to edges and facets only.
- Status: Fixed | ab87bc6a, manual 5d38d3d7, [method checks](validation/fix-ledger/expressions-methods/checks.txt)

### FIX-448: The CLI crashes now and then with -p2 or -p4, sometimes before it prints anything

- Date: 2026-12-25
- Build: 44f67293, and the same in 7be90552
- Kind: broken
- Class: application
- Origin: existing
- Tried: scripts/thread-error-check.py with --repeat 30, six programs at a time.
- Observed: exit code 3221225477 (access violation) in 11 of 900 runs of 44f67293 and 3 of 900 of 7be90552, in every kind of case. The output that was looked at was empty.
- Expected: no crash.
- Workaround: -p1.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.1)
- Triage: Confirmed by running. Cause: the first use of thread storage in several workers at once. The case "load" fails too, so look first at the start of the worker threads. Whether the newer build fails more often is open: 8 of its 11 failures came in one of three sets.
- Status: Fixed | a7e7b5de, [deletion and thread checks](validation/fix-ledger/deletion-and-threads/checks.txt)

### FIX-449: Curvature methods of named quantities ignore the turning tangent plane on a constraint

- Date: 2026-12-25
- Build: 44f67293
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: sq_mean_curvature with h_zero, eff_area_sq_mean_curvature and normal_sq_mean_curvature on an octahedron with one vertex on a sphere.
- Observed: the force along the sphere is off by up to twice the largest derivative. On a plane it is right.
- Expected: the derivative of the energy, as in FIX-428.
- Evidence: src/sqcurve2.c, sqcurve_method_grad()
- Workaround: use a plane constraint, or fix the vertex.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.2)
- Triage: Confirmed by running.
- Status: Fixed | 8b61761f, [method checks](validation/fix-ledger/expressions-methods/checks.txt)

### FIX-450: normal_sq_mean_curvature takes h_zero from the wrong end of an edge

- Date: 2026-12-25
- Build: 44f67293
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: the same model with a vertex attribute h_zero that differs between vertices.
- Observed: the force is off by 0.388 at a largest derivative of 1.91.
- Expected: the derivative of the energy.
- Evidence: src/sqcurve2.c, sqcurve_method_grad(): the tail uses the value of the head, and the reverse.
- Workaround: one value of h_zero for all vertices.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.2)
- Triage: Confirmed by running.
- Status: Fixed | 8b61761f, [method checks](validation/fix-ledger/expressions-methods/checks.txt)

### FIX-451: A boundary energy at a string vertex without a facet crashes the CLI

- Date: 2026-12-25
- Build: 44f67293
- Kind: broken
- Class: application
- Origin: existing
- Tried: one string edge with an end on a boundary with energy e1: x^2+1, then print total_energy.
- Observed: access violation, exit code 139. With a constraint it crashes only with -q.
- Expected: energy 3.0528.
- Evidence: src/method1.c, vertex_scalar_integral() handled an energy like a content integral.
- Workaround: add a facet.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.2)
- Triage: Confirmed by running.
- Status: Fixed | c7e073b6, [method checks](validation/fix-ledger/expressions-methods/checks.txt)

### FIX-452: Popping a vertex without facetedges mixes the norms and densities of its two edges

- Date: 2026-12-25
- Build: 44f67293
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static trace only, while testing FIX-429. The popped wire models all took the other path.
- Observed: poponest() divides both side vectors by the norm of the first, and reads the density of the new edge and of a side that may be replaced already.
- Expected: each side vector has its own norm, and the density is the mean of the two edges.
- Evidence: src/verpopst.c, poponest(), after "adjust edge list for another round"
- Workaround: none needed so far.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.2)
- Triage: confirmed 2026-12-25 by a run: edges made by new_edge reach it.
- Status: Fixed | a3e2714f, [deletion and thread checks](validation/fix-ledger/deletion-and-threads/checks.txt)

### FIX-453: Export STL can leave a new STL beside the sidecar of the earlier one

- Date: 2026-12-25
- Build: c463aae0 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static trace only, while fixing FIX-404. Replace an STL while its .json cannot be replaced.
- Observed: save() replaces the STL first and the sidecar after it. If the second fails, it reports that, but the new STL stays beside the earlier sidecar.
- Expected: both files are replaced, or neither, as AtomicWrite::replaceTogether does.
- Evidence: gui/export/stlexport.cpp, save(). The injected writer of its tests has to be kept.
- Workaround: export again, or under a new name.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.4)
- Triage: static report
- Status: Fixed | 69d57db2, both files are replaced or neither, [checks](validation/fix-ledger/sweep-stl-clipboard/checks.txt)

### FIX-454: The about, console and control-help routes read the clipboard once

- Date: 2026-12-25
- Build: c463aae0 (source only)
- Kind: broken
- Class: harness
- Origin: existing
- Tried: static search for clipboard()->text() while fixing FIX-442.
- Observed: each route clicks Copy and reads the clipboard without checking that it still owns it, so a copy made by another program at that moment fails the check.
- Expected: Verify::copiedText, as in the other routes.
- Evidence: gui/verify_about.cpp, gui/verify_console.cpp, gui/verify_controlhelp.cpp
- Workaround: run the route again.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.4)
- Triage: static report. All three are serial routes, so they were left unchanged rather than changed without a run.
- Status: Fixed | c16e7f67, the three routes copy again while another program owns the clipboard. They compile but were not run: they are serial and need the user's permission, [checks](validation/fix-ledger/sweep-stl-clipboard/checks.txt)

### FIX-455: Results, Sweep: the first and last lines of the running status are cut off

- Date: 2026-12-25
- Build: 9aa5d471, and the same in e203d22c
- Kind: broken
- Class: application
- Origin: existing
- Tried: route fluid-vanes in child mode, QT_SCALE_FACTOR=2, capture zv3-live-progress.
- Observed: "Starting shape 1/2: W4 ring" and "Last progress: 0 s ago" show only half of their height.
- Expected: the whole status text.
- Evidence: gui/fluid/sweeppanel.cpp, the label fluidSweepStatus
- Workaround: none needed: the text is complete a moment later or in History.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.5)
- Triage: the label probably keeps the height of the shorter text that it was built with. Not checked at other widths.
- Status: Fixed | d3a7b5b5, the label keeps the height of its whole wrapped text, [checks](validation/fix-ledger/sweep-stl-clipboard/checks.txt)

### FIX-456: Results, Sweep: two texts of the empty plot overlap in a narrow panel

- Date: 2026-12-25
- Build: 9aa5d471, and the same in e203d22c
- Kind: broken
- Class: application
- Origin: existing
- Tried: the same capture as FIX-455.
- Observed: "Run a seed sweep to collect samples" is drawn over the second line of "Valid post-push ranges; hollow = failed; amber = incomplete".
- Expected: the texts stand apart.
- Evidence: gui/fluid/sweepplot.cpp:58 and :67 use fixed positions, and the first text wraps.
- Workaround: widen the panel.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.5)
- Triage: place the second text below the wrapped height of the first.
- Status: Fixed | d3a7b5b5, the second text starts below the wrapped first one, [checks](validation/fix-ledger/sweep-stl-clipboard/checks.txt)

### FIX-457: Route stl-export now and then reads the live revision before it settles

- Date: 2026-12-25
- Build: 9aa5d471, and the same in e203d22c
- Kind: broken
- Class: harness
- Origin: existing
- Tried: route stl-export, 9 runs of each build, six at a time.
- Observed: one run of each failed on an unchanged-revision check (new build: 3 checks, old build: 1).
- Expected: the route passes each time.
- Evidence: gui/export/verify_stlexport.cpp:262 and :613
- Workaround: run the route again.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.5)
- Triage: the engine probably advances the revision when History dumps the state after a refine. Verify::settled in gui/verifysettle.h is the wait for that. Not confirmed.
- Status: Fixed | ca6b5df4, the route waits for History to save; the triage was right, [route and focus checks](validation/fix-ledger/routes-focus/checks.txt)

### FIX-458: Route group stability-sleeve2 expects a stable collar, but the collar is unstable

- Date: 2026-12-25
- Build: 99498cf4, CLI and engine of a3e2714f
- Kind: broken
- Class: harness
- Origin: existing
- Tried: the collar of this group (circle tube, theta 50, volume 2) in the CLI with the generated FIX-441 datafile, relaxed near the oracle neck, then eigenprobe 0 and ritz with the gap energy off. The route group itself was not run.
- Observed: 2 negative eigenvalues (-0.00368, a sideways pair), the same after 110 and 210 steps. The November run failed the same check "V2 G-CC8 stable" (planning/ide/validation/ide-task-34.7/checks.txt).
- Expected: the group tests a collar that is stable, or expects this one to be unstable.
- Evidence: gui/verify_channelphysics.cpp, group stability-sleeve2. Plan gate G-CC8 first listed this state as "unstable or not existing"; the comment R-58 in the route changed that.
- Workaround: none
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 48.7)
- Triage: same cause as FIX-441, a target outside the stable range. Volume 3.5 at theta 20 has no negative eigenvalue. Either expect 2 negative modes here or move the group to a stable state.
- Status: Fixed | 8d847975, the group now expects two unstable modes at volume 2 and none at a new stable collar (volume 3.5, theta 20), [checks](validation/fix-ledger/sweep-stl-clipboard/checks.txt)

### FIX-459: The Editor refuses eprint in loop tests, repeat counts and redirected prints, which the engine now runs

- Date: 2026-12-25
- Build: 8d847975
- Kind: broken
- Class: application
- Origin: correction
- Tried: route ide-port-output, and the same commands in the CLI.
- Observed: the author reports eprint_test or redirect_eprint; the CLI runs all three without an error.
- Expected: the Editor accepts what the engine runs.
- Evidence: gui/authoring/programdocument.cpp
- Workaround: run the commands from the console.
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 49)
- Triage: aef1e2d6 (FIX-413) repaired the engine and left the refusals behind.
- Status: Fixed | dbde10c1, the two refusals are gone, [checks](validation/fix-ledger/final/new-failures.txt)

### FIX-460: Routes jiggle, ide-port-file-commands and ide-port-macros fail without a program fault

- Date: 2026-12-25
- Build: 8d847975
- Kind: broken
- Class: harness
- Origin: existing
- Tried: the final route run, then two more runs of each.
- Observed: jiggle fails in 2 of 3 runs, the other two in all runs.
- Expected: a pass.
- Evidence: gui/verify_jiggle.cpp, gui/verify_ideport.cpp, gui/verify_ideport_filecommands.cpp, gui/verify_ideport_macros.cpp
- Workaround: none
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 49)
- Triage: two are timing faults in the route, one expected the error number from before FIX-156.
- Status: Fixed | 02f7f56e, the routes wait for load text and History, and expect error 5904 from the preview, [checks](validation/fix-ledger/final/new-failures.txt)

### FIX-461: Gate G-CC9 of channel-physics expects the gap energy to reduce the error at every mesh

- Date: 2026-12-25
- Build: 02f7f56e
- Kind: broken
- Class: harness
- Origin: existing
- Tried: groups gap-plug and gap-sleeve; the plug also in the CLI of the base commit.
- Observed: at mesh 0.1 the plug error is 0.0077 with the gap energy and 0.0071 without it; the sleeve fails at mesh 0.2 in the same way. The base CLI gives the same order.
- Expected: a gate that follows from the model.
- Evidence: gui/verify_channelphysics.cpp, "gap reduces error"; known as F-30A since the channel work, [checks](validation/fix-ledger/final/checks.txt)
- Workaround: none
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 49)
- Triage: if the gap energy is never negative, the minimum with it cannot lie below the minimum without it. While both lie above the exact value, a fully converged solve then has the larger error with the gap energy. This reasoning was not tested. The gate is part of the approved plan, so the user has to choose its replacement.
- Status: Fixed in f097dad8, the error must fall as the mesh gets finer (option A; the user answered "choose the recommended"). Option A as worded fails for the sleeve from mesh 0.2 to 0.1, so the session, not the user, added that a sleeve mesh counts as finer only with more contact samples, [checks](validation/fix-ledger/final/checks.txt)

### FIX-462: Route channel-physics loses engine events during a long solve and then fails

- Date: 2026-12-25
- Build: 02f7f56e
- Kind: broken
- Class: harness
- Origin: existing
- Tried: group gap-sleeve.
- Observed: "engine event evidence archived" fails after gap-sleeve-h0.2-g0 and gap-sleeve-h0.1-g1. Task 48.7 saw it once in shape-sleeve.
- Expected: the route archives the events before the bounded journal drops them.
- Evidence: gui/verify_channelphysics.cpp, drain; Engine::traceComplete() in gui/engine.h, [checks](validation/fix-ledger/final/checks.txt)
- Workaround: none
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 49)
- Triage: the route drained the journal only between vertex pages. It now also archives while it waits for the solve.
- Status: Fixed in 86eb528d, [checks](validation/fix-ledger/final/checks.txt)

### FIX-463: The searches of route channel-physics never start

- Date: 2026-12-25
- Build: 86eb528d
- Kind: broken
- Class: harness
- Origin: existing
- Tried: groups limit-20, limit-60, limit-80 and stability-sleeve5.
- Observed: after "Existence search queued" the engine and the GUI use no processor time. The search asks for build-native/bin/evolver-engine.exe, which this worktree does not have.
- Expected: the searches use the engine the route was started with.
- Evidence: gui/verify_channelphysics.cpp, EnginePool pool; [checks](validation/fix-ledger/final/checks.txt)
- Workaround: none
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 49)
- Triage: a fixed path. Earlier notes that these groups ran out of time meant this stop.
- Status: Fixed in 7abb801c, [checks](validation/fix-ledger/final/checks.txt)

### FIX-464: A worker whose engine cannot start never closes, so its job never ends

- Date: 2026-12-25
- Build: 86eb528d
- Kind: broken
- Class: application
- Origin: existing
- Tried: an engine pool with a missing engine file, and with a file that is no program.
- Observed: the worker reports the failure, but closing it waits for an exit that never comes. The engine slot stays taken and an existence search stays "queued" for ever.
- Expected: the worker closes at once, the slot is free and the job ends with the error.
- Evidence: gui/mcp/headlessworkspace.cpp, shutdown() and tick(); unit suite mcpPoolLaunchFailure, 2 of 7 checks failed before the fix
- Workaround: restart the MCP server with a valid engine
- Session: Claude Code, 2026-12-25 (fix-ledger relay, task 49)
- Triage: a process that never started sends no exit. The worker now also counts as closed when the engine failed and has no process.
- Status: Fixed in 7abb801c, [checks](validation/fix-ledger/final/checks.txt)

### FIX-465: Routes motion and second-order can fail beside other routes without a program fault

- Date: 2026-12-26
- Build: merge 3b5a3220; motion also on the build before the merge (7abb801c)
- Kind: broken
- Class: harness
- Origin: existing
- Tried: the affected routes after the merge of main, then repeated runs alone and side by side.
- Observed: motion fails "Ctrl+End scrolls to the end and clears the pill" in most runs beside other routes and passes alone, on both builds. second-order failed "lanczos-count: control completes" in 1 of 5 runs.
- Expected: a pass.
- Evidence: gui/verify_motion.cpp, gui/verify_secondorder.cpp
- Workaround: run them alone
- Session: Claude Code, 2026-12-26 (fix-ledger relay, task 50)
- Triage: Ctrl+End is a shortcut and needs the active window. second-order still had the 120 ms wait that FIX-460 replaced elsewhere; this cause was read from the code, not traced in the failed run.
- Status: Fixed in 6cfef269, [checks](validation/fix-ledger/final/merge-main.txt)

### FIX-466: delete_facet writes one element past its local array

- Date: 2026-12-26
- Build: 812d3637
- Kind: broken
- Class: risk
- Origin: existing
- Tried: a Release build of the engine with TDM-GCC 10.3.
- Observed: GCC warns "iteration 2 invokes undefined behavior". The loop writes fe[3], and fe has 3 elements.
- Expected: no write outside the array.
- Evidence: src/trirevis.c:706
- Workaround: none needed so far; deleting 655 facets of cube.fe gives the same dump with and without link-time optimization
- Session: Claude Code, 2026-12-26 (engine overhaul relay, task 5)
- Triage: read from the code and the warning; no wrong result seen.
- Resolution: The last pass no longer stores a fourth edge. `scripts/crash-check.py` (`delete`) deletes facets of a small body and checks the surface; AddressSanitizer reports no write outside the array.
- Status: Verified | (87c5781c, [checks](validation/open-issues/crashes/checks.txt))

### FIX-467: A fixed quantity defined by a function of a method instance stops g with error 3005

- Date: 2026-12-27
- Build: d6a13771, and the same in f393d677
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: fe/cube.fe with "method_instance part method facet_scalar_integral", "scalar_integrand: 0.2*z^2 + z/20" and "quantity keep fixed = 0.5 function part.value"; then r 2; g 3. Also "function 2*part.value + part.value^2".
- Observed: no step is made. Without the body volume, g gives error 3004 instead: 0 degrees of freedom, 1 constraint.
- Expected: the same steps as with "quantity keep fixed = 0.5 global_method part".
- Error text: ERROR 3005: Constraint adjustment matrix singular.
- Evidence: not traced; a gradient of zero for the compound quantity would explain the error.
- Workaround: name the methods in the quantity instead of a function, where the function is linear.
- Session: Claude Code, 2026-12-27 (engine overhaul relay, task 16)
- Triage: not a defect: the instance is neither global nor applied to an element, so it has value 0 and no gradient; with global the quantity reaches its target on both builds. The manual examples left out global and are corrected
- Status: Invalid | [checks](validation/open-issues/residuals/checks.txt)

### FIX-468: hessian leaves out second derivatives of constraint energy integrands

- Date: 2026-12-27
- Build: 131650b0
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: a surface with constraint "x^2 + y^2 = 1" and "energy: e1: -y*z^2, e2: x*z^2, e3: 0"; hessian_normal off; ritz(-1000,3), then the same after convert_to_quantities and with hessian_diff on.
- Observed: eigenvalues -3.0157, -2.9034, -2.6836 without conversion.
- Expected: -2.9814, -2.8155, -2.5573, as after conversion and with hessian_diff.
- Evidence: src/hessian3.c, edge_constr_hessian(): it uses only first derivatives of the integrand. Integrands linear in x, y and z are right.
- Workaround: convert_to_quantities before hessian. Models with gap energy convert by themselves.
- Session: Claude Code, 2026-12-27 (engine overhaul relay, task 18)
- Triage: cause known. edge_content_hessian() in the same file has the missing term.
- Status: Verified | (0119896f, [checks](validation/open-issues/functions/checks.txt))

### FIX-469: solve stops at the step limit or at a collapsed edge on some fluid models

- Date: 2026-12-27
- Build: evolver.exe of task 22 of the engine overhaul
- Kind: broken
- Class: numerical
- Origin: feature
- Tried: `py -3 scripts/perf/solve-cases.py build-native/bin/evolver.exe --out build-native/t22/run --only AR3.0_plug,capsule-R4.5,simple-vanes`
- Observed: AR3.0_plug ends at -0.731 after 4 x 50 steps, where g reaches -0.939. The first solve of the tanks spends its 50 steps on rounds of letting contact vertices go (5 Newton steps for each). simple-vanes and the prism capped-0.025 stay at edges that shrink to nothing (status 3 or 5).
- Expected: solve ends no higher than g (Global Constraints of planning/engine/2026-12-25-engine-overhaul-plan.md).
- Workaround: solve in short runs with u and V between them; `g 10; solve 20; u; V` 20 times gives -1.507 for AR3.0_plug.
- Evidence: planning/engine/validation/engine-overhaul/solve.md
- Session: Claude Code, 2026-12-27 (engine overhaul relay, task 22)
- Triage: reproduced
- Resolution: `solve` now slides vertices with a guard and tries gradient steps before status 3 (D-293). AR3.0_plug ends at -1.253 (g: -0.927), and all cases of solve-cases.py and solve-prisms.py end no higher than g. Still true: the AR 3.0 plug reaches the step limit, the first solve of the tanks spends its 50 steps on contact rounds, and simple-vanes and the prisms keep collapsed facets (status 2 or 5).
- Recorded: Origin "branch"
- Status: fixed

### FIX-470: hessian_menu option 8 crashes when constraint gradients are sparse

- Date: 2026-12-27
- Build: evolver.exe of tasks 24 and 25 of the engine overhaul
- Kind: broken
- Class: application
- Origin: existing
- Tried: p5_AR1.5_th40_plug.fe with `g 1`, then `hessian_menu`, 1, 8 and a file name
- Observed: the process ends with a segmentation fault after the matrix is written; `write_hessian()` reads `S->C`, which exists only with `sparse_constraints off`.
- Expected: the constraint gradients are written from `S->CA`.
- Workaround: `sparse_constraints off` before `hessian_menu` (`scripts/hessian-check.py` does so).
- Evidence: src/hessian.c, write_hessian()
- Session: Claude Code, 2026-12-27 (engine overhaul relay, task 25)
- Triage: reproduced
- Recorded: Class "engine"; Origin "upstream"
- Resolution: Option 8 writes the constraint gradients from the sparse, dense or augmented storage in use. All modes give the same matrix, and the constraint rows equal differences of the volume and of a named quantity to 1e-6 (`crash-check.py option8`).
- Status: Verified | (de42ba93, [checks](validation/open-issues/crashes/checks.txt))

### FIX-471: g crashes after approx_curv on when a volume or quantity is fixed

- Date: 2026-12-27
- Build: build-baseline/evolver.exe (frozen before the engine overhaul) and evolver.exe of e2f3bae3
- Kind: broken
- Class: application
- Origin: existing
- Tried: `approx_curv on`, then `g 5`, on mound.fe, cube.fe, slidestr.fe, column.fe and sphere.fe
- Observed: the process ends with a segmentation fault (exit 139) in both builds. quad.fe runs.
- Expected: `g` works with approximate curvature.
- Workaround: `approx_curv off`
- Evidence: probably the products of `vgev` and `vgef` in `calc_leftside()` (src/fixvol.c), which use one index both for quantities and for rows
- Session: Claude Code, 2026-12-27 (engine overhaul relay, task 29.1)
- Triage: reproduced; the cause was read from the code, not traced
- Recorded: Class "engine"; Origin "upstream"
- Resolution: Cause: `mobility_cleanup()` freed `vgev` and `vgef` before `calc_leftside()` read them. The converted gradients are now kept in the volgrad structures of every vertex. The energy falls as estimated for a small step on ten models, and equilibria stay put (`crash-check.py approx`). The GUI still offers only switching it off; its text no longer says that g crashes.
- Status: Verified | (5d0cbe3b, [checks](validation/open-issues/crashes/checks.txt))

### FIX-472: with -p above 1, a constraint formula that reads a quantity value hangs

- Date: 2026-12-27
- Build: build-baseline/evolver.exe (frozen before the engine overhaul) and evolver.exe of 9c2f1b31
- Kind: broken
- Class: application
- Origin: existing
- Tried: mound.fe with `constraint 1 formula: x3 = 0.001*wq.value`, `-p4`, `r 4; g 10`
- Observed: the program never answers. A worker thread that evaluates the formula starts a pass over the elements, which only the main thread can do. A body volume, or a function or attribute function that reads one of them, does the same.
- Expected: the same digits as with `-p1`.
- Workaround: `-p1`
- Evidence: scripts/thread-error-check.py, the "reads" cases
- Session: Claude Code, 2026-12-27 (engine overhaul relay, task 34)
- Triage: reproduced; fixed in `threads_choose()` (src/runs.c), which uses one thread for such models
- Recorded: Class "engine"; Origin "upstream"
- Status: fixed

### FIX-473: an attribute function in the top of a datafile is refused

- Date: 2026-12-27
- Build: build-baseline/evolver.exe (frozen before the engine overhaul) and evolver.exe of 9c2f1b31
- Kind: broken
- Class: application
- Origin: existing
- Tried: the example of doc/datafile.htm, `define edge attribute bbb real function { self.bbb := self.x+self.y }`, in front of cube.fe
- Observed: DATAFILE ERROR 2099, "Bad function definition for attribute bbb."
- Expected: the attribute is defined, as the manual says.
- Workaround: declare the attribute without a function in the top, and define the function in the read section.
- Evidence: src/lexinit.c, the call of `exparse()` before error 2099
- Session: Claude Code, 2026-12-27 (engine overhaul relay, task 34)
- Triage: reproduced
- Recorded: Class "engine"; Origin "upstream"; no Status
- Resolution: The body is parsed as a command, as `function` and `procedure` definitions in the top are. Values, a dump with reload, and a mistake in the body are checked (`crash-check.py attribute`).
- Status: Verified | (4a4fccb3, [checks](validation/open-issues/crashes/checks.txt))

### FIX-475: tutorial-p5: the solved energy no longer matches the CLI reference

- Date: 2026-12-27
- Build: build-gui at 65b38a1c, bin/evolver-engine.exe
- Kind: broken
- Tried: route `tutorial-p5`, alone and with 8 in parallel
- Observed: check 48 fails: E* 0.293542504658, reference 0.2935424927 (difference 1.2e-8, limit 1e-9)
- Expected: E* within 1e-9 of `validation/tutorial-coach/p5-reference.txt`, or a reference regenerated for the current solver (cause not examined)
- Workaround: none
- Seen again: 2026-12-30, Learn Task 70, same check.
- Status: Verified | (c4f1a4e1, [checks](validation/open-issues/design/checks.txt))

### FIX-476: tutorial-se-fit: the limit study family brackets all four rows

- Date: 2026-12-27
- Build: build-gui at 65b38a1c, bin/evolver-engine.exe
- Kind: broken
- Tried: route `tutorial-se-fit`, alone and with 8 in parallel
- Observed: check 43 fails: "four rows, 4 with a lower bound"
- Expected: 2 rows with a lower bound, per `gui/verify_tutorialsefit.cpp` (cause not examined)
- Workaround: none
- Recorded: Status "closed"
- Status: Closed | not fixed: the route and its tour were removed in D-297 Task 27; `study-family` uses 0 and 90 degrees (cause not examined)

### FIX-477: the help catalog's `how` text does not say how to reach a control in a dialog

- Date: 2026-12-27
- Build: claude/learn, D-297 Task 5
- Kind: broken
- Class: documentation
- Origin: existing
- Tried: the lesson card's "How to reach it" line for `editor.ideRenameName`, and `how` of the `design.saveReview*` entries
- Observed: `how` says what the control does and changes ("The list below shows every change; ..."), not which command or key opens its dialog.
- Expected: `how` of a control that exists only in a dialog or form starts with the way to open it, such as "F2 on a name in the Editor".
- Workaround: the card puts the dialog's place first when the dialog is built ("Editor > Rename preview").
- Session: Claude Code, 2026-12-27 (Learn relay, T5)
- Recorded: Class "product"; Origin "Control help"
- Status: Verified | (a96eea94, [checks](validation/open-issues/help/checks.txt))

### FIX-478: cancelling the Rename preview can complete a target.changed step

- Date: 2026-12-27
- Build: branch claude/learn at 814c6051, and the Task 6 build
- Kind: broken
- Class: application
- Origin: feature
- Tried: regressions.ps1 -Routes tutorial-coach. The step targets the name field of the Rename preview; the route opens the dialog and cancels it.
- Observed: The step counts as done although nothing was typed, so check 121 fails. Two of three runs of the Task 5 build failed, and four of five of the Task 6 builds.
- Expected: A name the dialog filled in itself never completes the step.
- Error text: FAIL 121. the line returns when the dialog closes
- Workaround: none
- Session: Claude Code, 2026-12-27 (Learn Task 6)
- Triage: RenamePreview::showPlan sets the name inside a QSignalBlocker, so TargetWatch (gui/tutorial/targetwatch.cpp) keeps the empty name as its base. If the field loses the focus while the dialog closes, "angle" is judged a change. Taking the base again when the field gets the focus unmodified should fix it.
- Recorded: Class "product"; Origin "Learn Task 4 (target.changed)"
- Status: Verified | (ef4213be, [checks](validation/open-issues/tutorials/checks.txt))

### FIX-479: Settings window category and search icons may keep the old theme's colour

- Date: 2026-12-28
- Build: branch claude/learn, Learn Task 12
- Kind: broken
- Class: application
- Origin: feature
- Tried: read gui/settings/settingswindow.cpp after the same fault was seen and fixed in the new Learn window. Not yet reproduced in Settings.
- Observed: the category items and the search field take Theme::icon() once, when the window is built, and nothing sets them again on a theme change. In Learn this left near-white icons on the Light theme.
- Expected: the icons follow a live theme change.
- Workaround: set the theme before the first opening of Settings.
- Session: Claude Code, 2026-12-28 (Learn Task 12)
- Triage: do as LearnWindow::recolour does (gui/learn/learnwindow.cpp), and use Theme::themed for the search action.
- Recorded: Class "product"; Origin "D-275 Task 14"
- Resolution: Theme::apply() renews every registered icon; other lists with the same fault are in the checks.
- Status: Verified | (590875ed, [checks](validation/open-issues/panels/checks.txt))

### FIX-506: recalc leaves an info_only quantity at its old value in the published state

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 61
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: a datafile with an info_only edge_vector_integral quantity; r; g 5; solve; recalc
- Observed: quantities[contact_area].value still reads 1, the value at load, after the solve and after recalc. The real value is 2.81.
- Expected: After recalc (and the Inspector's Recalculate) every published quantity is current, or it is marked as old.
- Error text: none
- Workaround: Q, or print contact_area.value, updates it. The tutorial quantities teaches Q.
- Session: Claude Code, 2026-12-29 (Learn Task 61)
- Triage: calc_energy() evaluates Q_ENERGY quantities only (src/calcforc.c); Q runs calc_content(Q_INFO|Q_ENERGY|Q_FIXED) (src/command.c). Not checked: what the Inspector says about the value after Recalculate.
- Recorded: Class "engine"; Origin "D-297 Task 61"
- Fixed: the quantity was already marked stale, but its value stayed old; the recalc command now also computes info_only quantities, and changes of a modulus, volconst, variable, attribute or function mark values as old (D-304)
- Status: Verified | (0a09d437, [checks](validation/open-issues/current-values/checks.txt))

### FIX-507: a design does not generate when its own text uses a name of the generated text

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 62
- Kind: unclear
- Class: application
- Origin: existing
- Tried: a design file whose own text has a procedure with a local named ang; Apply and open Evolve
- Observed: Apply is refused, although the generator has already given its own name another spelling (ang_d).
- Expected: The renamed text is used, with a note, or the message says to rename the word in the user's own text.
- Error text: The design could not generate a datafile. Fix these issues and try again. generated name ang renamed ang_d (the datafile already declares it)
- Workaround: use another name in your own text.
- Session: Claude Code, 2026-12-29 (Learn Task 62)
- Triage: renameCollisions() (gui/fluid/datafiledoc.cpp) puts a note in the list that Apply treats as errors. Not checked: whether the refusal is meant.
- Recorded: Class "product"; Origin "D-297 Task 62"
- Status: Verified | (fb177043, [checks](validation/open-issues/design/checks.txt))

### FIX-508: opening a two-liquid design with a fine mesh holds up Design for about 35 seconds

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 62
- Kind: slow
- Class: performance
- Origin: existing
- Tried: template 10 with oil_depth 0.6 and mesh length 0.15 (7374 facets) as a practice design; the first quiz step, then Next
- Observed: 35 s between the pictures of steps 1 and 2. With the template's own mesh of 0.25 it was 7 s; two designs with one liquid took 1 s. The engine did not run in that time.
- Expected: Design stays usable while it prepares a preview or its checks.
- Error text: none
- Workaround: a coarser mesh length; refine in the engine.
- Session: Claude Code, 2026-12-29 (Learn Task 62)
- Triage: not profiled. Probably the preview or the checks of the generated mesh, whose time grows faster than the number of facets.
- Recorded: Class "product"; Origin "D-297 Task 62"; Status "Observed"
- Status: Verified | (d939aa10, [checks](validation/open-issues/speed/checks.txt))

### FIX-512: `solve` crashes the engine when `linear_metric` is on

- Date: 2026-12-29
- Build: bin/evolver.exe of the main checkout (2.70a), Windows
- Kind: broken
- Class: application
- Origin: existing
- Tried: `linear_metric; ring_settle; solve` on gui/tutorials/spinning/spinning.fe, at spin 0, 0.2 and 0.4, with `-x -p1`
- Observed: the process ends with a segmentation fault (exit 139 or 127), before the first step or after the last one. Without linear_metric the same `solve` finishes. With it, `hessian`, `hessian_seek`, `saddle` and `eigenprobe` finish.
- Expected: `solve` works or refuses with a message.
- Error text: none
- Workaround: `linear_metric off` before `solve`, or use hessian_seek.
- Session: Claude Code, 2026-12-29 (Learn Task 65)
- Triage: only the CLI was tried, on this one model and variants of it; look in src/solve.c for storage that the metric changes.
- Recorded: Class "product"; Origin "D-297 Task 65"
- Resolution: Cause: the metric had a row for every body and quantity, and `sp_hessian_mult()` wrote that many numbers into a vector of the size of the Hessian. `solve` now gives the same energy with and without `linear_metric` to 1e-7, and as `g` with `hessian` (`crash-check.py metric`).
- Status: Verified | (5cf96cf2, [checks](validation/open-issues/crashes/checks.txt))

### FIX-511: a tutorial walk can check a console step before the engine has done its work

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 64
- Kind: broken
- Class: harness
- Origin: feature
- Tried: the five older lessons of route learn-walk-problems, one window each, side by side with learn and learn-review; then layers, channel and corner side by side; then corner alone
- Observed: first run: layers, channel and corner fail the check after a console command, with the value from before the command. Second run: layers and channel pass, corner fails. Corner passed alone afterwards.
- Expected: the walk waits until the command it typed has finished.
- Error text: corner step 4 (climb, try): the work passes its check
- Workaround: run the lesson again alone; no tolerance is involved.
- Session: Claude Code, 2026-12-29 (Learn Task 64)
- Triage: probable cause, not proven: Walk::operate() (gui/verify_learnwalk.cpp) waits 60 ms after Enter and then for an idle engine, and any engine.commandSucceeded after the mark ends the wait, also that of the History dump of the command before. It could wait for the text of its own command.
- Recorded: Origin "D-297 Task 64"
- Seen again: 2026-12-30, Learn Task 70: with eight windows open in `tank`, `layers`, `channel`, `corner` and `spinning`, and with three in `spinning`; each passed alone or with fewer windows.
- Status: Verified | (02d1b6cd, [checks](validation/open-issues/tools/checks.txt))

### FIX-510: Design draws the running model inside a practice design that is a datafile

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 64
- Kind: unclear
- Class: application
- Origin: existing
- Tried: Start of a tutorial whose practice design is a .fe with only a read section (corner.fe, tilted.fe, and a trial bubble.fe) while cube.fe runs in Evolve
- Observed: the Browser shows Datafile > Show geometry with the 8 vertices of the cube, and the cube is drawn inside the tank.
- Expected: only geometry of the opened file.
- Error text: none
- Workaround: clear Show geometry, or use an .evfd practice design, as bubble does.
- Session: Claude Code, 2026-12-29 (Learn Task 64)
- Triage: not investigated.
- Recorded: Class "product"; Origin "D-297 Task 64"
- Status: Verified | (fb177043, [checks](validation/open-issues/design/checks.txt))

### FIX-509: a plug in a tube with sharp corners settles at a wrong shape, and liquid does not run along the corners

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 63
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: a Plug in a Tube wall with a triangular profile (inradius 1, volume 24, mesh 0.4 and 0.25); fluid_solve at a contact angle of 75°, then 400 iterations at 45°
- Observed: at 75° the pressure is -0.638 (mesh 0.25: -0.686), and the reach into the corners is about 0.42. At 45°, below the critical angle of 60°, the reach stays near 0.7.
- Expected: at 75° a pressure of -0.518 and a reach of 0.558 (part of a sphere). At 45° the liquid runs along the corners without end.
- Error text: none. Checks gives only the warning that a contact line may pin at a corner.
- Workaround: keep the contact line's vertex at each corner on the corner line with two constraints, as gui/tutorials/corner/corner.fe does. Then the pressure is -0.517 and the reach 0.548, and the liquid runs at 45°.
- Session: Claude Code, 2026-12-29 (Learn Task 63)
- Triage: the profile is one constraint, so vertices slide off the corner and an edge can then cut across it, where its wall integrals belong to neither wall. The generator could put the corner vertices on both walls.
- Recorded: Class "product"; Origin "D-297 Task 63"
- Status: Verified | (b808ed45, [checks](validation/open-issues/design/checks.txt))

### FIX-505: Suite learnPackage fails on the sample paths in the lessons export and console

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 60; the texts are from Task 56 (555a443a)
- Kind: broken
- Class: harness
- Origin: feature
- Tried: evolver-gui-unit.exe learnPackage
- Observed: 433 passed, 2 failed, the same in four runs.
- Expected: Bundled lessons hold no absolute path, or the check knows a sample path.
- Error text: FAIL learnPackage: export holds no path or name The tutorial's text: C:/work/drop.dmp
- Workaround: none needed for learners; the paths are examples in the text.
- Session: Claude Code, 2026-12-29 (Learn Task 60)
- Triage: personalDetails() reports any drive path. Reword the two lessons (gui/tutorials/export.json, console.json) so that they show no drive, for example "your-folder/drop.dmp".
- Recorded: Origin "D-297 Task 56"
- Status: Fixed (6cc9709a: the texts say your-folder; suite learnPackage passes)

### FIX-504: The Sweep dialog and the regime map fields have no control help

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 60
- Kind: unusable
- Class: application
- Origin: existing
- Tried: Look up the fields of the Sweep dialog (designSweepFrom, designSweepTo, designSweepStep) and of the regime map (regimeFamily_*, regimeAngles, regimeStage, regimeRun) in gui/help/controls.json, to name them in the lessons `sweep` and `regime`.
- Observed: None has an entry, so a lesson cannot target them and Learn has no quick guide for them.
- Expected: Each field has a control help entry.
- Workaround: The lessons target the Study panel and name the field in the text; the walks use object names.
- Session: Claude Code, 2026-12-29 (Learn Task 60)
- Triage: open
- Status: Verified | (a96eea94, [checks](validation/open-issues/help/checks.txt))

### FIX-503: Run sweep stays off after Study apply and asks to configure a sweep that is configured

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 60
- Kind: broken
- Class: application
- Origin: existing
- Tried: Open a design, configure a sweep in the Sweep dialog, choose OK, then Study apply without Study generate, and wait 30 s.
- Observed: The design is applied, but Run sweep stays disabled.
- Expected: Study apply enables Run sweep, or the message says that Study generate is missing.
- Error text: Configure a sweep first (Sweep…).
- Workaround: Choose Study generate, then Study apply. The user guide gives this order.
- Session: Claude Code, 2026-12-29 (Learn Task 60)
- Evidence: [Task 60](validation/learn/task-60.txt)
- Triage: Shell::previewDesignStudy applies the generated file but does not set generatedStudy, which canRunSweep and designFacts().sweepConfigured read (gui/fluid/designpanel.cpp, gui/fluid/sweeppanel.cpp).
- Status: Verified | (fb177043, [checks](validation/open-issues/design/checks.txt))

### FIX-502: ui_act cannot select the orbital gravity gradient radio button

- Date: 2026-12-29
- Build: claude/learn, ed4319c0 with Task 59 lessons
- Kind: broken
- Class: application
- Origin: existing
- Tried: Open Fluid setup on the sessile drop and use the catalogued select action for design.accelerationModel_gradient.
- Observed: The action fails with "design.accelerationModel_gradient is a QRadioButton, which ui_act cannot select in".
- Expected: The advertised action selects Orbital gravity gradient.
- Workaround: Click the radio button. The Learn walk uses its press operation.
- Session: Codex, 2026-12-29 (Learn Task 59)
- Evidence: [Task 59](validation/learn/task-59.txt), run 20261229-155417-e0924509 check 73.
- Triage: open
- Status: Verified | (78b0629b, [checks](validation/open-issues/help/checks.txt))

### FIX-501: learn-walk-evolve sometimes misses the refinement after Redo

- Date: 2026-12-29
- Build: claude/learn, Learn Task 56, GUI SHA-256 prefix 516877194cd9
- Kind: broken
- Class: intermittent
- Origin: unknown
- Tried: Run `learn-walk-evolve` with the real engine. In `undo-check`, refine, undo and choose Redo from History.
- Observed: On both the open model and practice copy the first full run saw `model.loaded` but no `engine.refineSucceeded` at Check. The card said "Not yet." The unchanged build passed both on a fresh run.
- Expected: Redo reloads and replays the refinement. The walk should see both events before checking the result of 96 facets.
- Workaround: No confirmed fix. Investigate whether the walk checks between reload and replay. It currently has no explicit wait for the second event.
- Session: Codex, 2026-12-29 (Learn Task 56)
- Evidence: [Task 56](validation/learn/task-56.txt), run 20261229-150406-755784de checks 33 and 174. Base 55cf114c passed on a separate run.
- Triage: open
- Seen again: 2026-12-30, Learn Task 70: twice with other windows open; alone the lesson passed three times of three.
- Status: Verified | (02d1b6cd, [checks](validation/open-issues/tools/checks.txt))

### FIX-500: makerTryOutcome cannot generalize a recorded command

- Date: 2026-12-29
- Build: claude/learn, 55cf114c, Learn Task 56
- Kind: unusable
- Class: application
- Origin: existing
- Tried: For a Try step, match a successful dump to a learner-chosen path or a procedure with a learner-written body. Tested the maker's `Learn::outcomePattern` with both commands.
- Observed: The outcome selector offers the recorded command verbatim. Changing only the folder or printed variable fails the match. The form has no field for a custom pattern.
- Expected: An author can keep the command name fixed while allowing a different argument or body, as the event criterion in Task 56 requires.
- Workaround: Set the criterion's `command` through `Learn::Draft` or in the lesson JSON. The player accepts the pattern.
- Session: Codex, 2026-12-29 (Learn Task 56)
- Evidence: [Task 56](validation/learn/task-56.txt), maker probe and walks
- Triage: reproduced
- Status: Verified | (df3e0762, [checks](validation/open-issues/tutorials/checks.txt))

### FIX-499: ui_act cannot trigger an action that is only in a menu

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 55
- Kind: unusable
- Class: application
- Origin: existing
- Tried: `ui_act` on Save view, which had no button.
- Observed: the action could not be triggered.
- Expected: an agent can use a command that the user can choose in a menu.
- Workaround: none in general; Save view is now also an action of the viewport.
- Session: Claude Code, 2026-12-29 (Learn Task 55)
- Triage: noted by the first Task 55 session; the exact reply was not kept. Repeat it before a fix.
- Recorded: Class "product"; Origin "writing the tutorial `view`"
- Status: Verified | (78b0629b, [checks](validation/open-issues/help/checks.txt))

### FIX-498: Section plane help says turning it on sends clip_view on, but nothing is cut yet

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 55
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Section plane in the viewport controls, without choosing a direction.
- Observed: the panel opens; the surface is cut only after a direction is chosen or the arrow is dragged.
- Expected: the help entry says when the cut starts.
- Workaround: choose X, Y or Z in the panel.
- Session: Claude Code, 2026-12-29 (Learn Task 55)
- Triage: `gui/help/controls.json`, the entry whose related control is `display.clip_view`.
- Recorded: Class "product"; Origin "writing the tutorial `view`"
- Status: Verified | (a96eea94, [checks](validation/open-issues/help/checks.txt))

### FIX-497: Help of the camera controls says they send view_matrix

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 55
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: compared the entries of Fit, Home, Standard views and the viewport in `gui/help/controls.json` with `Viewport::commitCamera` (`gui/viewport.cpp`).
- Observed: the entries say the final camera is sent as `view_matrix` assignments that appear in History. Moving the camera sends nothing; the engine gets the camera only before a command that reads its view.
- Expected: the entries say that nothing is sent when the camera moves.
- Workaround: none needed; only the text is wrong.
- Session: Claude Code, 2026-12-29 (Learn Task 55)
- Triage: about 20 entries; search the catalog for `view_matrix`. Their `command` fields need the same check.
- Recorded: Class "product"; Origin "writing the tutorial `view`"
- Status: Verified | (a96eea94, [checks](validation/open-issues/help/checks.txt))

### FIX-496: manual_lookup does not find the user guide sections that control help names

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 54
- Kind: broken
- Class: documentation
- Origin: existing
- Tried: `ui_describe` of `design.stlExport_save`, then `manual_lookup` with its manual link: `../gui/user-guide.html#stl-export`, `user-guide.html#stl-export`, `stl`.
- Observed: "no manual section for ..." each time.
- Expected: the section that the help entry links to.
- Workaround: `learn_search` finds the tutorial and the controls.
- Session: Claude Code, 2026-12-29 (Learn Task 54)
- Recorded: Class "product"; Origin "agent trial, "how do I turn my drop into something I can 3D print?""
- Status: Verified | (a96eea94, [checks](validation/open-issues/help/checks.txt))

### FIX-495: Tutorials cannot write their files in test mode

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 53
- Kind: broken
- Class: application
- Origin: feature
- Tried: `lesson_offer` with a lesson that passes, in a window started with `--test-mode`.
- Observed: "the tutorial could not be written: Test mode writes only inside the test profile". The tutorials folder was the user's own, outside the profile.
- Expected: practice copies, the library and offers are kept in the profile.
- Workaround: none
- Session: Claude Code, 2026-12-29 (Learn Task 54)
- Recorded: Class "product"; Origin "agent trial in a test profile"
- Status: fixed in Learn Task 54 (`gui/main.cpp`, route `test-mode` check); [trial](validation/learn/agent-trial.md)

### FIX-494: The copies of a test stay open in the Editor

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 48
- Kind: broken
- Class: application
- Origin: feature
- Tried: route `learn-maker`, part `whole-fix`: test a tutorial with a repair, repair the file, then choose Stop.
- Observed: the learner's repaired copy stays open and unsaved in front of the author's own copy.
- Expected: the Editor is as it was before the test.
- Workaround: close the copy by hand.
- Session: Claude Code, 2026-12-29 (Learn Task 49)
- Recorded: Class "product"; Origin "Test in the tutorial maker, with a Repair step"
- Status: fixed in Learn Task 49 (`MakerStage::ended`); [check](validation/learn/maker.txt)

### FIX-493: Check says that a visible toolbar command cannot be found

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 48
- Kind: broken
- Class: application
- Origin: feature
- Tried: route `learn-maker`, part `whole-tools`: pick Refine on screen, then open Check.
- Observed: "The control "evolve.refine" cannot be found in the app now", with Refine in the toolbar.
- Expected: no advice. The button belongs to an action and has no name of its own.
- Workaround: none needed; the advice does not stop sharing.
- Session: Claude Code, 2026-12-29 (Learn Task 49)
- Recorded: Class "product"; Origin "Check in the tutorial maker, for a step that points at Refine"
- Status: fixed in Learn Task 49 (`AdviceApp::found` in `gui/learn/learnshell.cpp`); [check](validation/learn/maker.txt)

### FIX-492: Show target does not reveal a command on another Design ribbon tab

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 47
- Kind: broken
- Class: application
- Origin: feature
- Tried: route `learn-maker`, record part: a recorded step with target `control:design.show_fluid_setup`, played with the DESIGN tab open (the command is on the FLUID tab).
- Observed: no ring, and nothing on screen says where the command is.
- Expected: Show target opens the ribbon tab that has the command and rings it, or the card says which tab to open.
- Workaround: the author adds a step that opens the tab, or the learner opens it.
- Session: Claude Code, 2026-12-29 (Learn Task 47)
- Triage: open the command's tab before the ring is drawn. `gui/verify_learnrecord.cpp` deletes this recorded step before Test; keep the step once this is fixed.
- Recorded: Class "product"; Origin "Show target in the tutorial player, for a control on a ribbon tab that is not open"
- Status: Verified | (df3e0762, [checks](validation/open-issues/tutorials/checks.txt))

### FIX-491: A Try step that waits for a run does not count `g 5` typed in the console

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 44
- Kind: broken
- Class: application
- Origin: existing
- Tried: route `learn-maker`: `g 5` and `go 5` sent from the console while the maker notes outcomes.
- Observed: `go 5` counts as `engine.runSucceeded`, `g 5` only as `engine.commandSucceeded`. The same holds for a goal of a Try step and an action step, as both use these functions. A challenge and a prediction use `classifyCommand`, which takes both.
- Expected: `g 5` counts as a run, and `g` or `g 1` as a step.
- Workaround: use the Run button or type `go 5`.
- Session: Claude Code, 2026-12-29 (Learn Task 44)
- Triage: let both patterns take a bare `g`, as `classifyCommand` does, then run the tutorial routes and all lesson walks: a step may rely on the difference.
- Recorded: Class "product"; Origin "`isRunCommand` and `isStepCommand` (gui/tutorial/practice.cpp)"
- Status: Verified | (ef4213be, [checks](validation/open-issues/tutorials/checks.txt))

### FIX-490: The closed tutorial maker comes back when Design or the Editor is left

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 42
- Kind: broken
- Class: application
- Origin: feature
- Tried: route `learn-maker`: the maker is closed after a save, then a tutorial starts in Evolve (pictures `play-1` to `play-6`).
- Observed: the maker is on screen again, with the saved tutorial.
- Expected: a closed maker stays closed until Make one, Edit or Copy.
- Workaround: close it again.
- Session: Claude Code, 2026-12-29 (Learn Task 42)
- Triage: from the source, not confirmed by a run of its own. `restoreState(beforeDesignLayout)` (gui/fluid/designworkspace.cpp) and `restoreState(beforeEditorLayout)` (gui/ideshell.cpp) also restore docks with `workspaceIndependent` as they were on entry. Keep the current visibility of the maker across them.
- Recorded: Class "product"; Origin "`makerDock` and the layout that Design and the Editor restore on leaving"
- Status: fixed (Learn Task 45, branch claude/learn: a workspace switch keeps the maker open or closed; checked in verify_learntest.cpp)

### FIX-489: Route crash-capture finds no crash evidence

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 39; the Task 38 build fails the same way
- Kind: broken
- Class: harness
- Origin: unknown
- Tried: `regressions.ps1 -Routes crash-capture`, with other routes and alone.
- Observed: the GUI exits with an error as intended, but the profile's `crash` and `ledger` folders stay empty. "test profile has crash evidence" and "watchdog records the crash in the test ledger" fail.
- Expected: crash evidence in the test profile, and a line in the test ledger.
- Workaround: none.
- Session: Claude Code, 2026-12-29 (Learn Task 39)
- Triage: cause not known. The route passed in the Task 36 check, so it may be a setting of this PC.
- Recorded: Origin "route `crash-capture`"
- Seen again: 2026-12-30, Learn Task 70. crash-capture and hang-capture fail two checks each, also on the build of 65b38a1c, before Learn. The runner adds "child resolved another engine than the run's".
- Status: Verified | (02d1b6cd, [checks](validation/open-issues/tools/checks.txt))

### FIX-488: Vertices slide along a Pinned edge and collapse the mesh in a long solve

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 35
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: `gui/tutorials/pendant/hanging.evfd` (volume 2 on a rim of radius 1, hanging, Bond number 2): Apply, then `fluid_solve`.
- Observed: the ring holds its vertices on the circle but not in place along it. After about 800 iterations rim edges shrink to 1e-8 and below, facets collapse, and `eigenprobe 0` counts 52 negative eigenvalues, one for each rim vertex. Later loads hardly move the drop. Classify point gives "Not a critical point".
- Expected: a pinned contact line stays in place, so the drop settles and is a minimum.
- Error text: WARNING 1825: Hessian not positive definite. Index: 52
- Workaround: before the solve, `fix vertex where on_boundary 1; fix edge where on_boundary 1`. Then no eigenvalue is negative (lowest 2.82) and the shape agrees with the integrated Young-Laplace equation. The tutorial `pendant` teaches this line; its step `rim` was taken out with the fix.
- Session: Claude Code, 2026-12-29 (Learn Task 35)
- Triage: template 03 (inclined drop) does not show it: no negative eigenvalue after `fluid_solve`. Other designs with a ring were not tried.
- Recorded: Class "product"; Origin "Design generator, Pinned edge ring (`boundary 1`)"
- Status: Verified | (89f2c1a5, [checks](validation/open-issues/design/checks.txt))

### FIX-487: No fix guide is offered for an engine warning

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 31
- Kind: broken
- Class: application
- Origin: feature
- Tried: Read `Shell` (`engine->commandFinished`, `engine->diagnostic`) for the fix guides of Learn Task 31.
- Observed: `fixGuide` is asked only after a command that failed. Messages such as "Motion would have increased energy. Restoring coordinates." (1865) and "Volume or quantity constraints don't converge in 10 projections." (1055) are warnings, so `fix-up` and `fix-vol` are never offered on them.
- Expected: A warning that a guide explains offers that guide.
- Error text: none
- Workaround: open Learn > Fix something
- Session: Claude Code, 2026-12-29 (Learn Task 31)
- Triage: from the source, not from a run. `offer_on` has no source for warnings.
- Recorded: Class "product"; Origin "Evolve error banner and Learn"
- Status: Verified | (6bc56c47, [checks](validation/open-issues/evolve/checks.txt))

### FIX-486: Optimize with bound does nothing when only the scale mode would change

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 31
- Kind: broken
- Class: application
- Origin: existing
- Tried: Fixed the scale (`optimize off`) with the bound at 1, then chose Apply beside Optimize with bound with the field still at 1.
- Observed: No command is sent; the console says that the field is already 1. The scale stays fixed.
- Expected: `optimize 1` is sent, because the mode changes.
- Error text: "[No change: solverOptimizeField is already 1 at published precision; no command sent]"
- Workaround: type `optimize 1` in the command input, or type another bound
- Session: Claude Code, 2026-12-29 (Learn Task 31)
- Triage: `valueRow` in `gui/evolution.cpp` compares only the published `scale_limit`, not `scale_mode`.
- Recorded: Class "product"; Origin "Evolution panel, Scale"
- Status: Verified | (6bc56c47, [checks](validation/open-issues/evolve/checks.txt))

### FIX-485: The volume of a body without a target is old after a run, and shown as current

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 31
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: A drop whose body has no target volume (`gui/tutorials/fix-vol/drift.fe`); Run with the count at 10, then read `bodies[1].volume` of the published state.
- Observed: It reads 1, the volume at load, while `print body[1].volume` gives 0.789.
- Expected: The volume after the run, or `volumes_current` false.
- Error text: none
- Workaround: the command `v` computes the volume, and the state then has it
- Session: Claude Code, 2026-12-29 (Learn Task 31)
- Triage: `iterate()` calls `calc_content` only for fixed volumes or an ambient pressure, and does not clear `web.vol_flag`, which `src/bridge.c` publishes as `volumes_current`.
- Recorded: Class "product"; Origin "Engine state, Model panel and Inspector"
- Fixed: a body volume is current only if a pass computed it after the last change (D-304); after a run without a target `volumes_current` is false and the body has `stale` true, and recalc or v makes it current
- Status: Verified | (0a09d437, [checks](validation/open-issues/current-values/checks.txt))

### FIX-484: The Stability panel is wider than its dock

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 30
- Kind: broken
- Class: application
- Origin: existing
- Tried: Route learn-walk-first, lessons stability and eigenmodes, window 1600 px wide (pictures `stability-02-early-meaning.png`, `eigenmodes-05-perturb.png`).
- Observed: Verdict text, the notes and the Restore button on the Perturb tab run past the right edge; a horizontal scroll bar appears.
- Expected: The notes wrap and the buttons fit or stack at the default dock width.
- Error text: none
- Workaround: widen the dock or scroll sideways
- Session: Claude Code, 2026-12-29 (Learn Task 30)
- Triage: not examined; the Perturb tab holds four buttons in one row, which may set the width of all tabs.
- Recorded: Class "product"; Origin "Stability panel"
- Resolution: rows wrap and the dock keeps the width of its page; Convergence had the same fault.
- Status: Verified | (590875ed, [checks](validation/open-issues/panels/checks.txt))

### FIX-483: Mode colours stay on the film after Perturb puts it back

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 30
- Kind: broken
- Class: application
- Origin: existing
- Tried: Show mode, then Perturb and relax without Restore surface; then Load + (lesson eigenmodes, pictures 05 to 07).
- Observed: The shape returns to the saved surface, but the facets keep the red of the mode, also on the loaded side.
- Expected: The saved facet colours return with the surface.
- Error text: none
- Workaround: Restore surface or Restore puts shape and colours back
- Session: Claude Code, 2026-12-29 (Learn Task 30)
- Triage: not examined; perturbCommand probably restores coordinates only, while restoreCommand also restores the colours.
- Recorded: Class "product"; Origin "Stability panel"
- Status: Verified | (6bc56c47, [checks](validation/open-issues/evolve/checks.txt))

### FIX-482: The coach card cuts off "Reveal answer" on a step after a short help label

- Date: 2026-12-29
- Build: branch claude/learn, Learn Task 29
- Kind: broken
- Class: application
- Origin: unknown
- Tried: Route learn-walk-first, lesson converge, step 2 (picture `converge-02-predict.png`), in two runs.
- Observed: The third footer button reads "eal ans"; its label is wider than the button. The same step kind in evolve-predict shows it whole.
- Expected: The whole label.
- Error text: none
- Workaround: none needed; the button is there and Hint and Record prediction are whole
- Session: Claude Code, 2026-12-29 (Learn Task 29)
- Triage: not examined. `Card::setHelp` changes the text of buttons that are already laid out. Not known whether the label corrects itself after a moment.
- Recorded: Class "product"; Origin "Tutorial coach card"
- Status: Verified | (df3e0762, [checks](validation/open-issues/tutorials/checks.txt))

### FIX-481: Make it a Tube wall can clear the check and still leave the wall out of the model

- Date: 2026-12-29
- Build: branch claude/learn at 491f4383
- Kind: broken
- Class: application
- Origin: existing
- Tried: A sphere of radius 0.7 inside an extruded circle of radius 1 that is not a Tube wall, no gravity. Checks > Make it a Tube wall, then Apply and open Evolve.
- Observed: `guard_missing` is gone, but the generated datafile has no constraint, so the surface can still pass through the wall. The generator only warns that the liquid does not touch the wall.
- Expected: The wall holds the liquid, or Checks keeps saying that it does not.
- Error text: the liquid Drop does not touch Tube, so Tube is not in the generated model
- Workaround: use a starting shape on the Tube wall (Place fluid)
- Session: Claude Code, 2026-12-29 (Learn Task 33)
- Triage: `designChecks` skips a Tube wall when it looks for `guard_missing`; `generator.cpp` adds the guard only for a wall in contact. The guide `fix-wall` teaches the workaround and reads the constraint count.
- Recorded: Class "product"; Origin "Design checks"
- Status: Verified | (fb177043, [checks](validation/open-issues/design/checks.txt))

### FIX-480: Export STL can take seconds to read a small surface

- Date: 2026-12-28
- Build: branch claude/learn, the Task 25 build
- Kind: poor
- Class: performance
- Origin: existing
- Tried: regressions.ps1 -Routes learn-walk-split, alone. After Apply, Show target opens Results > Export STL for a surface of 408 facets.
- Observed: Selection still reads All facets and the preview is empty for more than 8 s (8.4 s after the tour's last stop). Then the read ends and Body 1 is selected.
- Expected: A surface this small is read in well under a second, or the panel says what it waits for.
- Workaround: Wait. The tutorial says the read can take a few seconds.
- Cause: 225 pages of about three elements, and each page refreshed the whole window. First triage: cause not examined. `StlExportController::pump` waits for `engineIdle`, so another reader may hold the engine.
- Recorded: Class "product"; Origin "Learn Task 25 (export-solid tutorial)"
- Status: Verified | (dfd7cf07, [checks](validation/open-issues/speed/checks.txt))

### FIX-474: unit suite mcpPoolLaunchFailure fails now and then

- Date: 2026-12-27
- Build: main at 5b3251ef with the D-296 changes
- Kind: flaky
- Class: harness
- Origin: existing
- Tried: the whole evolver-gui-unit run, then `mcpPoolLaunchFailure` alone, three times
- Observed: one failure in the first full run. It passed alone 3 of 3 and in the next full run (487 suites, 0 failed).
- Expected: the suite passes every time.
- Error text: unstartable engine: the worker is created: Engine exited or failed
- Workaround: run it again.
- Evidence: gui/tests/test_mcppool.cpp
- Session: Claude Code, 2026-12-27
- Triage: not investigated; the cause is unknown.
- Recorded: Origin "MCP engine pool"
- Status: Verified | (02d1b6cd, [checks](validation/open-issues/tools/checks.txt))

### FIX-346: the Play row was drawn over the frame list

- Date: 2026-12-25
- Build: branch claude/admiring-dirac-vdqef6 at 90446210
- Kind: broken
- Class: application
- Origin: feature
- Tried: Results > Sequence, chose a folder with four frames in a docked panel.
- Observed: The Play row covered the last rows of the frame list.
- Expected: The Play row is below the list.
- Error text: none
- Workaround: none
- Session: Claude Code, 2026-12-25 (SE-FIT lesson)
- Triage: the page's minimum height left out its wrapped labels, so a squeezed page overlapped.
- Recorded: Class "product"; Origin "SE-FIT E3"
- Status: fixed (uncommitted, [checks](validation/se-fit-tutorial/checks.txt))

### FIX-347: a saved frame or STL preview stayed over the design

- Date: 2026-12-25
- Build: branch claude/admiring-dirac-vdqef6 at 90446210
- Kind: broken
- Class: application
- Origin: feature
- Tried: Showed a saved frame, then opened another design and brought Properties to the front.
- Observed: The view kept the saved frame, so new features could not be seen.
- Expected: The view returns to the design when Results is no longer in front.
- Error text: none
- Workaround: choose another tab inside Results
- Session: Claude Code, 2026-12-25 (SE-FIT lesson)
- Triage: Qt sends no Hide event to a dock that is covered by another tab.
- Recorded: Class "product"; Origin "SE-FIT E1, E3"
- Status: fixed (uncommitted, [checks](validation/se-fit-tutorial/checks.txt))

### FIX-348: a lesson card covered the Properties panel it pointed at

- Date: 2026-12-25
- Build: branch claude/admiring-dirac-vdqef6 at 90446210
- Kind: broken
- Class: application
- Origin: feature
- Tried: A lesson step with target design.properties while a form was open.
- Observed: The ring held only the title bar and the card lay on the form.
- Expected: The ring holds the panel and the card is beside it.
- Error text: none
- Workaround: drag the card away
- Session: Claude Code, 2026-12-25 (SE-FIT lesson)
- Triage: the target rectangle left out opaque child widgets.
- Recorded: Class "product"; Origin "Guided tutorials"
- Status: fixed (uncommitted, [checks](validation/se-fit-tutorial/checks.txt))

### FIX-349: control-help fails one check at scale 2

- Date: 2026-12-25
- Build: branch claude/admiring-dirac-vdqef6 at 90446210
- Kind: broken
- Class: harness
- Origin: unknown
- Tried: regressions.ps1 -Routes control-help, and the same route with the build before the SE-FIT lesson.
- Observed: Both builds fail check 8 in the scale-2 child window. The rest pass.
- Expected: The child window passes, or the route opens a window where Refine is on the toolbar.
- Error text: the toolbar refineAction card shows 'r': no visible button
- Workaround: none
- Session: Claude Code, 2026-12-25 (SE-FIT lesson)
- Triage: not investigated.
- Recorded: Origin "Control help"
- Status: Verified | (a96eea94, [checks](validation/open-issues/help/checks.txt))

### FIX-513: Full gravity can write before the quantity array during initialization

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Use a linear 3D soap film without automatic conversion or `-q`. Declare `quantity gravtest energy method full_gravity_method global`.
- Observed: Model initialization leaves `gravity_quantity_num` at -1 until conversion creates `gravity_quant`. The full gravity initializer writes its modulus through `GEN_QUANT(-1)`, which points before `gen_quant_list`. The ordinary gravity initializer checks the index first.
- Expected: An explicit quantity must work without an internal gravity slot. Check both the unconverted case and the converted case in FIX-514.
- Evidence: src/lexinit.c:256,1692-1711, src/lexinit2.c:2430-2443, src/quantity.h:299, src/quantity.c:1517-1525, src/method3.c:540-566
- Workaround: Avoid `full_gravity_method`. Conversion creates the slot but leaves FIX-514.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline: the inline form gives 0, the named form crashes on load
- Status: Verified | (e8a97b50, [checks](validation/open-issues/gravity/checks.txt))

### FIX-514: Full gravity clears its evaluation flag and applies G only to the default quantity

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. With `-q` and G = 3, attach a separate `full_gravity_method` quantity to a positively oriented horizontal triangle of area 1/2 at z = 1 with density difference 2. Inspect that quantity separately from the built-in one.
- Observed: After the dispatcher sets `Q_DOTHIS`, `full_gravity_init()` executes `mi->flags &= FAKE_IMPLICIT`. This clears `Q_DOTHIS` and `IMPLICIT_INSTANCE`. The element loops skip the instance. The initializer sets G on `gravity_quant` only.
- Expected: The separate quantity should contribute 3/2 under the formula in doc/quants.htm:1235-1248. Preserve dispatch flags and apply the gravity factor to the requested contribution exactly once.
- Evidence: src/quantity.h:173,275-284, src/quantity.c:1401-1416,1517-1525,1568-1579,2137-2144,2787-2813, src/method3.c:558-566,602-613
- Workaround: Use the built-in gravity quantity when the intended scope is the whole model.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline as a crash on load. G and the densities now apply to the instance itself, times its modulus; the value is 0 while gravity is off
- Status: Verified | (e8a97b50, [checks](validation/open-issues/gravity/checks.txt))

### FIX-515: Naming a `gravity_method` instance changes its density factor

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Compare `quantity gravtest energy method gravity_method global` with `method_instance gravpart method gravity_method global` followed by `quantity gravtest energy method gravpart`. Use unit moduli, projected area 1/2, z = 1 and front minus back density 2.
- Observed: Only the inline declaration gets `IMPLICIT_INSTANCE`. The gravity callbacks test this flag or `FAKE_IMPLICIT` before reading body densities. The explicit instance therefore uses density 1, giving 1/4 where the inline form gives 1/2.
- Expected: Both declarations should give 1/2. The two declaration forms in doc/datafile.htm:354-376 describe the same method, whose density difference is specified in doc/quants.htm:1236-1244.
- Evidence: src/lexinit2.c:925-931,1282-1301, src/quantity.c:599-612, src/method3.c:592-621,701-713,788-800
- Workaround: Declare `gravity_method` inline when using adjacent body densities.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline and the new build (method-check model named-gravity)
- Original decision request: should a named `gravity_method` instance use the body densities, as the inline form does? doc/quants.htm and doc/news_11.htm say that the method uses them and name no exception, so the present behavior is not documented; but a datafile that declares the instance by name and puts the density in the modulus would change its energy.
  Option A (recommended): use the densities in both forms, as documented. Existing files with a named instance then get the density as an extra factor, and give 0 where no body has a density. No sample in fe/ declares one. Note the change in the manual.
  Option B: keep density 1 for a named instance and write this exception in doc/quants.htm and doc/evhelp.txt. No existing file changes.
- Resolution (2027-01-01): Named gravity uses the body density difference when either side sets density, including zero. With neither set, it uses 1. Dumps preserve explicit zero.
- Status: Verified | (784e2225, [checks](validation/open-issues/integration/checks.txt))

### FIX-516: An `info_only` quantity sharing an energy method changes the Newton system

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Attach a global `edge_length` instance to an energy quantity of modulus 1 and an `info_only` quantity of modulus 7. Compare the method contribution on one unit edge with and without the reporting quantity.
- Observed: The energy attachment selects the instance. `quant_hess_element()` then adds every non-constraint attachment to `coeff`, including `Q_INFO`. The method coefficient becomes 8 in both `fill_grad` and `fill_element_hess`. The ordinary force loop counts only 1.
- Expected: Both the right-hand side and Hessian should be unchanged. `info_only` quantities only report values under doc/datafile.htm:335. Keep a second energy attachment as a positive control.
- Evidence: src/lexinit2.c:1282-1289, src/quantity.c:788-800,2016-2025,2536-2546,2623-2634,2713,2787-2814
- Workaround: Give the reporting quantity a separate instance of the method.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline: the matrix is 8 times too large
- Status: Verified | (f76775c8, [checks](validation/open-issues/gravity/checks.txt))

### FIX-517: Setting a method modulus to zero leaves its previous contribution in the total

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use `method_instance lenpart method edge_length global` in an energy quantity of modulus 1. Evaluate on a single edge of length 2, set `lenpart.modulus := 0`, then request a fresh scalar quantity pass.
- Observed: The setter changes only the modulus. `calc_quants()` clears `Q_DOTHIS` and skips the value update, but its combination loop still adds the cached `mi->value` of 2. An instance initialized at modulus zero starts with a zero value.
- Expected: Both paths should yield zero for this term, including after an earlier nonzero evaluation. The instance modulus multiplies the basic value under doc/quants.htm:101-110.
- Evidence: src/evalmore.c:4814-4833, src/quantity.c:1505-1515,1630-1664,1707-1714,2340-2370
- Workaround: For a quantity containing just this instance, disable the whole energy quantity with its own modulus.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline. Cleared in the value, force and Hessian passes
- Status: Verified | (e8a97b50, [checks](validation/open-issues/gravity/checks.txt))

### FIX-518: Classic volume projection uses a unit scale for every fixed body

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace `calc_content(Q_FIXED)` with classic volumes, pressure mode off, a body absolute total of 100, volume error 0.001 and target tolerance 0.0001. Check fresh and reused content.
- Observed: The residual loop advances `bi_id` but reads `get_body_abstotal(b_id)`. The earlier loop has exhausted `b_id`, including on the reuse path. The accessor returns zero for that invalid ID, so the fallback scale is 1. The contribution is 10.
- Expected: The current body's scale gives 0.1, matching `constraint_excess()` in src/solve.c:290-298. A body of scale 1 should keep its current result.
- Evidence: src/calcforc.c:718-728,820-831, src/skeleton.h:412-415, src/inline.h:316-317, src/iterate.c:770-781,816-823
- Workaround: Check each body's actual volume error against its own scale.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline; a body of 10 times the size counted 1000 times the error; now each body has its own scale, in one function shared with solve
- Status: Verified | (44fcd673, [checks](validation/open-issues/residuals/checks.txt))

### FIX-519: An exactly satisfied zero quantity can stop projection of another constraint

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Combine a fixed `vertex_scalar_integral` of x on one vertex at x = 0 with target 0 and a second independent fixed quantity whose normalized error exceeds 1. Check the sum after a correction that leaves the first vertex unchanged.
- Observed: The first term has zero discrepancy and zero absolute total. Both tolerance branches in `calc_content()` divide 0 by 0. With IEEE NaN the sum fails the `diff > 1` continuation test even when the other constraint needs another correction.
- Expected: A satisfied constraint contributes zero. Use a finite scale for a zero absolute total, as `constraint_excess()` does in src/solve.c:299-305. Check a nonzero target on the same geometry too.
- Evidence: src/method1.c:140-147, src/quantity.c:1647-1664, src/calcforc.c:834-842, src/iterate.c:816-823
- Workaround: Inspect individual residuals before accepting a projected state.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline; the sum was nan and the projection stopped at 3.64 with target 3; an absolute total of 0 now counts as 1
- Status: Verified | (44fcd673, [checks](validation/open-issues/residuals/checks.txt))

### FIX-520: Method modulus is missing from the scalar constraint error scale

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use a fixed quantity of modulus 1 with a single `edge_length` instance of modulus 10, edge length 2, target 20.001 and tolerance 0.0001. Compare scalar and gradient passes.
- Observed: The scalar pass scales the instance value but adds its raw absolute total. The gradient and Hessian passes scale both. All give value 20, but the absolute total is 2 versus 20. The same discrepancy therefore counts as 5 versus 0.5 tolerance units.
- Expected: All passes should use the same scale for the same weighted terms. Moving a positive factor from a sole method to its quantity should preserve the stopping decision when `volconst` is zero.
- Evidence: src/quantity.c:1585-1586,1634-1635,1661-1662,1701-1702,2343-2344,2368-2369,2927-2928,2952-2953, src/calcforc.c:837-841
- Workaround: For one method with no offset, put the factor on the quantity.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline; the same factor on the method counted 50, on the quantity 5; now 5 for both
- Status: Verified | (44fcd673, [checks](validation/open-issues/residuals/checks.txt))

### FIX-521: A quantity with `volconst` changes value between scalar and derivative passes

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use a non-torus fixed quantity with one length contribution of 3, quantity modulus 2 and `volconst` 5. Compare the cached quantity value after each pass at identical coordinates.
- Observed: `calc_quants()` multiplies the entire sum, giving `2*(5+3) = 16`. The gradient and Hessian paths start at 5 and scale only the method term, giving `5+2*3 = 11`. Each path stamps its result as current.
- Expected: Use the same offset convention throughout. The scalar result of 16 follows the whole-quantity multiplier in doc/datafile.htm:350-352 and the offset in doc/quants.htm:213-222. Check modulus 1 as a control.
- Evidence: src/quantity.c:1643-1664,1695-1704,2350-2370,2933-2954, src/evalmore.c:767-773
- Workaround: Keep the quantity modulus at 1 and express the terms and offset in final units.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline; 11 after a Hessian pass, 16 after a value pass; now modulus*(volconst + sum) in every pass, as the manual says
- Status: Verified | (44fcd673, [checks](validation/open-issues/residuals/checks.txt))

### FIX-522: Fixed torus quantities round negative period offsets toward the wrong cell

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace a user-defined fixed `facet_volume` quantity on a unit torus with modulus 1, target 0.8 and signed sum -0.2. Compare a sum of 1.8 for the opposite direction.
- Observed: All three passes cast `0.5 + offset` to `int`. An offset of -1 becomes `(int)-0.5`, which is 0. The value stays -0.2. An offset of +1 is corrected to 0.8.
- Expected: Both representatives should yield 0.8. The classic fixed-body adjustment in src/calcforc.c:762-766 uses floor to select the nearest period. This case needs no reversal or change of model order.
- Evidence: src/quantity.c:135-139,826,1676-1684,2384-2392,2965-2974, doc/quants.htm:1089-1102
- Workaround: For a known offset, adjust the quantity's `volconst` by one cell volume.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline
- Status: Verified | (19c4f542, [checks](validation/open-issues/torus-pairs/checks.txt))

### FIX-523: Torus normalization compares an unscaled volume with a scaled target

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. On a unit torus, take a fixed `facet_volume` quantity with raw sum 1.25, zero `volconst`, modulus 2 and target 0.5. Both candidate period offsets are positive, isolating this from FIX-522.
- Observed: The scalar pass computes `(1.25-0.5)/2 = 0.375`, removes no period and then doubles the sum to 2.5. Derivative passes compute `(2.5-0.5)/2 = 1` and return 0.5.
- Expected: Compare target and value in matching units. All passes should select 0.5, since one period of this weighted quantity is 2. Check the unit-modulus case too.
- Evidence: src/quantity.c:826,1676-1684,1695-1704,2368-2392,2952-2974, doc/datafile.htm:350-352
- Workaround: Express the target in unscaled volume units and use quantity modulus 1.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline
- Status: Verified | (44fcd673 and 19c4f542, [checks](validation/open-issues/torus-pairs/checks.txt))

### FIX-524: The Lagrange string area Hessian loses the torus cell area

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use `edge_area` on a 2D Lagrange string with periods (2,0) and (0,3), no wrap and a straight edge. Compare a nonzero mixed x,y Hessian entry with a finite difference of the gradient. Repeat on a unit cell.
- Observed: The torus callback multiplies the value and gradient by `web.torusv`. It transforms the second derivatives by the inverse period matrix on both sides without the matching factor. Each nonzero mixed entry is one sixth of the required value in this cell.
- Expected: The Hessian must differentiate the physical area gradient. The quadratic path includes the factor. A unit cell hides the omission. `edge_area` advertises Lagrange and torus support with Hessians in doc/quants.htm:553-565.
- Evidence: src/method1.c:1335-1337,1665-1667,1831-1853,1960-2017
- Workaround: Use the quadratic model if it represents the same curve.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline
- Status: Verified | (19c4f542, [checks](validation/open-issues/torus-pairs/checks.txt))

### FIX-525: The `johndust` gradient pass counts pair energies twice and drops antipodes

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use `quantity jms energy method johndust global` on two unit-sphere vertices a chord length 1 apart. Compare `calc_quants()` with `calc_quant_grads()` at the same positions. Repeat at distance 2.
- Observed: The value callback visits each pair once. The gradient callback returns a full energy from both ends for distance 1, giving 5*pi/3 instead of 5*pi/6. At distance 2 it skips both returns, giving zero instead of pi/4. The dispatcher sums these returns into the cached quantity.
- Expected: Both passes should count the energy in doc/quants.htm:2918-2934 once per pair. Preserve both endpoint derivatives when correcting the energy accounting.
- Evidence: src/method4.c:26-43,54-78, src/quantity.c:306-307,1994-2006,2248-2260,2340-2369
- Workaround: Use a fresh scalar quantity evaluation for the pair energy.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline
- Status: Verified | (19c4f542, [checks](validation/open-issues/torus-pairs/checks.txt))

### FIX-526: Compound tolerance assignment can create a dump that fails to reload

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. For a user-defined fixed quantity named `lengthsum`, trace `lengthsum.tolerance := 0.125` followed by `lengthsum.tolerance -= 0.125`, then inspect dump and reload. Compare direct assignment of 0.
- Observed: The setter checks the right operand before applying the operator. Subtracting a positive 0.125 stores zero, whereas direct assignment of zero triggers error 2050. `list_quantity()` emits `tolerance 0`, which the reader rejects with error 2128.
- Expected: Validate the resulting tolerance before storing it. Keep the previous value on rejection and allow a subtraction that leaves a positive tolerance.
- Evidence: src/command.yac:920-921, src/evalmore.c:4787-4812, src/dump.c:2678-2679, src/lexinit2.c:1319-1326
- Workaround: Assign the final positive tolerance directly with `:=` before dumping.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline
- Resolution: The check now tests the result of the assignment, so a refused change keeps the old value and `-= -0.125` is allowed.
- Status: Verified | (0eb75075, [checks](validation/open-issues/dump/checks.txt))

### FIX-527: Linear `edge_scalar_integral` can produce a nonfinite gradient for a smooth zero contribution

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Apply `edge_scalar_integral` with `scalar_integrand: x^2` to a linear edge with distinct vertices both at the origin. Compare its gradient with the Hessian callback's gradient and the quadratic model.
- Observed: The first derivative callback divides the weighted integrand times the zero side vector by the zero length. The Hessian callback returns early, and quadratic integration skips zero tangents. FIX-290 changed `q_edge_tension_gradient()` but this separate integral still divides by zero.
- Expected: The integral is zero and grows at most cubically with endpoint displacement in this example. Its gradient at the origin exists and is zero, even though bare length has no unique direction there.
- Evidence: src/method1.c:297-303,542-573,592-602,717-725, src/quantity.c:76-77, doc/quants.htm:497-510
- Workaround: Remove coincident edges before differentiating this integral.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline
- Status: Verified | (19c4f542, [checks](validation/open-issues/torus-pairs/checks.txt))

### FIX-528: `sinh` and `cosh` overflow before their double-precision results exceed range

- Date: 2026-12-29
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Compare literals and a runtime parameter at 710 in `sinh` and `cosh` under double precision. Check the value and derivatives at 709 as a control.
- Observed: The implementations form `exp(710)` before halving it. That intermediate exceeds the double limit, while both final values are about 1.117e308. Constant folding, scalar execution, derivative evaluation and compiled formulas all use the overflowing intermediate.
- Expected: Return finite values and derivatives for 710. Compare with a range-safe reference such as `exp(710-log(2))` at this magnitude. FIX-201 covered `tanh` only.
- Evidence: src/yexparse.c:3380-3403, src/evaltree.c:1862-1868, src/eval_all.c:922-936, src/eval_sec.c:896-919, src/evalfast.c:594-600, doc/syntax.htm:407-410
- Workaround: For large positive arguments near 710, halve the exponential by subtracting `log(2)` from its exponent before evaluation.
- Session: Codex static review, 2026-12-29
- Triage: reproduced on the baseline
- Status: Verified | (1d81241e, [checks](validation/open-issues/functions/checks.txt))

### FIX-529: `knot_energy` evaluates inverse distance as inverse distance squared at `knot_power = 1`

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use two unit charges at distance 2 with global `knot_energy` and unit moduli. Compare `knot_power` 1 and 2.
- Observed: At power 1 the half-power is 0.5. Its base-2 logarithm is -1, which selects repeated squaring. The loop runs zero times and leaves the squared distance 4 as the denominator. Both powers give a pair total of 0.5. The derivative callbacks also use this denominator.
- Expected: The two ordered contributions at power 1 sum to 1. Restrict repeated squaring to nonnegative integer logarithms and check fractional powers against the general power law.
- Evidence: src/knot1.c:48-76,600-621,637-661,691-708, doc/quants.htm:1966-1985
- Workaround: Avoid the affected powers of two below 2 until the shortcut is corrected.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (62776a71, [checks](validation/open-issues/knots/checks.txt))

### FIX-530: The `knot_energy` Hessian callback applies moduli twice to the reported quantity

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use two unit charges one unit apart, `knot_power = 2`, method modulus 1 and energy quantity modulus 3. Compare the quantity value after scalar and full Hessian assembly.
- Observed: The raw sum is 2. The callback needs the modulus for direct matrix insertion but also multiplies its return value by it. The dispatcher accumulates 6 and applies the quantity modulus again, yielding 18. A nonunit method modulus is also repeated.
- Expected: Both passes should give 6. Return the unscaled value independently of the coefficient used for the matrix. Keep unit moduli as a control.
- Evidence: src/knot1.c:685-687,699-715, src/quantity.c:2551-2552,2565-2572,2923-2954, doc/datafile.htm:350-352,430-431
- Workaround: Recompute the scalar quantity before using the reported value.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (62776a71, [checks](validation/open-issues/knots/checks.txt))

### FIX-531: A fixed `knot_energy` contributes Newton curvature even at zero pressure

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Attach global `knot_energy` only to a fixed quantity with unit moduli. Use two free unit charges one unit apart at power 2. Compare the coordinate block at pressures 0 and 1, holding the geometry fixed.
- Observed: The dispatcher forms a coefficient of minus the pressure. `knot_energy_hessian()` inserts its blocks directly using only the two moduli. The insertion helpers use multiplier 1. The resulting pair curvature is independent of pressure, even with one attachment and no `info_only` quantity.
- Expected: The constraint gradient must remain in the constraint row at pressure 0. Its contribution to the coordinate Hessian must vanish there and have the opposite sign to the energy Hessian at pressure 1.
- Evidence: src/quantity.c:2536-2552,2623-2647,2713,2787-2814, src/knot1.c:685-687,704-714, src/hessian.c:378-412, doc/datafile.htm:337-341
- Workaround: Avoid Newton steps with this method as a fixed quantity.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (62776a71, [checks](validation/open-issues/knots/checks.txt))

### FIX-532: `uniform_knot_energy` gives a nonzero scale derivative for a scale-invariant loop

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use a closed equilateral triangle of side 1 with global `uniform_knot_energy`, unit moduli and `knot_power = 2`. Contract the method gradient with the vertex positions for a uniform dilation.
- Observed: `get_vertex_length_star()` returns the full sum of incident lengths. The gradient assumes half that sum when differentiating the weights. The distance terms contribute `-2E` under dilation and the length terms restore only `E`. Each star is 2 here, so the scalar sum is 24 and the predicted derivative is -24.
- Expected: The derivative must be zero. Both the charge product and the squared distance scale quadratically. Check an unequal-sided loop too, keeping the weight convention consistent in both callbacks.
- Evidence: src/skeleton.c:227-236, src/knot1.c:848-857,871-890,921-944,946-971, doc/quants.htm:1988-2004
- Workaround: Do not rely on this method's forces for relaxation.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (62776a71, [checks](validation/open-issues/knots/checks.txt))

### FIX-533: `facet_knot_energy` weights one vertex by length and the other by area

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. On a closed tetrahedral soap film, set `surface_knot_power = 4`. Compare the scalar quantity before and after doubling every coordinate. Leave the adjacent-vertex correction disabled.
- Observed: The initializer builds `f_sums` from incident edge lengths. The value callback multiplies that sum by incident facet area. Doubling the model multiplies the numerator by 8 and the denominator by 16, halving the energy. The distance gradient instead uses two area weights.
- Expected: Both charges should be proportional to adjacent area. At distance power 4 the scalar sum should be invariant under uniform scaling. The adjacent-vertex initializer already uses areas at both ends.
- Evidence: src/knot1.c:1075-1096,1111-1116,1144-1165,1249-1255, src/skeleton.c:227-235,244-262, doc/quants.htm:2114-2119
- Workaround: Compute the area-weighted pair sum independently.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (5e862d52, [checks](validation/open-issues/knots/checks.txt))

### FIX-534: `facet_knot_energy` and `bi_surface` return twice their scalar values during gradient assembly

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. On a closed tetrahedral film, inspect each method separately with unit moduli. Use a constant integrand of 1 for `bi_surface`. Compare the value accumulated at unchanged coordinates in the scalar and gradient passes.
- Observed: Both initializers credit both endpoints of each pair. The scalar callbacks return `ti` times the stored sum. Both gradient callbacks return twice that product, and the dispatcher adds the return values directly. The factor persists independently of the weights used in FIX-533.
- Expected: Each gradient callback should report the same energy as its scalar counterpart. Keep the scaling of the derivative vector separate from the value returned to the dispatcher.
- Evidence: src/knot1.c:1093-1096,1114-1116,1170-1190,1677-1681,1700-1702,1766-1786, src/quantity.c:2248-2259,2343-2368
- Workaround: Use a fresh scalar pass for reporting.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (5e862d52, [checks](validation/open-issues/knots/checks.txt))

### FIX-535: Initializing `sphere_knot_energy` can change the exponent of `proj_knot_energy`

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. On a single equilateral facet of side 4 set `knot_power = 2` and `surface_knot_power = 4`. Declare separate global energy quantities for `proj_knot_energy` then `sphere_knot_energy`. Reverse their order and compare the scalar edge quantity.
- Observed: Both initializers write `exponent_param` and all initializers run before element visits. If the sphere method initializes last, the edge callback reads 4 instead of 2. Even a single facet with no facet pair can change the edge result. The edge midpoint distance is 2 and both squared projection factors are 3/4.
- Expected: The projected energy must use `knot_power` in either order. Keep the surface parameter index separate. `buck_knot_energy` also reads the shared index at evaluation time.
- Evidence: src/quantity.c:278-291,1497-1536,2117-2148, src/knot1.c:22-23,56-62,1515,1571, src/knot2.c:9,47,65-70,100, src/knot3.c:9,603-618, doc/quants.htm:2173-2177
- Workaround: Evaluate the two methods separately or set both exponents equal when that suits the model.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (3feefcce, [checks](validation/open-issues/knots/checks.txt))

### FIX-536: `proj_knot_energy` uses an extra angular factor in its gradient

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use two parallel unit edges along the x axis with midpoints at `(0,0,0)` and `(1,1,0)`. Set `knot_power = 2`. Compare the scalar and gradient callbacks summed over both edges.
- Observed: Both squared projection factors `b1` and `b2` equal 1/2. The scalar callback uses `b^(power/2)`. The gradient forms the same power and multiplies by `b` again for the energy term. This gives 0.5 instead of 1 overall. The angular derivative also uses `b^(power/2)` where differentiating the power requires `b^(power/2-1)`.
- Expected: Both callbacks should return a total of 1. Compare the endpoint gradients with differences of the scalar energy for a change in midpoint separation. Both projections stay strictly positive in this case.
- Evidence: src/knot2.c:62-72,100-101,121-157, src/quantity.c:280-281, doc/quants.htm:2164-2177
- Workaround: Use the scalar callback for comparisons and avoid optimizing this method with the present gradient.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (3feefcce, [checks](validation/open-issues/knots/checks.txt))

### FIX-537: `proj_knot_energy` drops the whole pair when only one projection vanishes

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use a unit x-directed edge centered at the origin and a unit y-directed edge centered at `(2,0,0)`. Set `knot_power = 2`. Compare with two x-directed edges at the same centers.
- Observed: The first squared projection is 0 and the second is 1. Either zero causes an early `continue` in the gradient callback, so both ordered visits return zero and supply no force. The scalar callback retains the perpendicular contribution, giving 0.5 overall.
- Expected: At power 2 the zero term is smooth. Keep the other term and its derivatives. Moving the second center along x gives total energy `2/x^2` and derivative -0.5 at x = 2. Two axial edges should still give zero. Changing the exponent alone in FIX-536 cannot restore the skipped pair.
- Evidence: src/knot2.c:63-72,109-125,132-157, doc/quants.htm:2167-2177
- Workaround: Avoid gradient-based steps on this configuration.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (3feefcce, [checks](validation/open-issues/knots/checks.txt))

### FIX-538: `edge_min_knot_energy` uses incorrect projections for parallel segments

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use the `info_only` method on unit edges from `(0,0,0)` to `(1,0,0)` and `(2,1,0)` to `(3,1,0)`. Trace both ordered visits.
- Observed: With `d` defined as the first tail minus the second, the parallel branch negates the projection onto the second edge. In the first visit `dw = -2` and `vw = 1`, so `(-dw-vw)/ww = 1` accepts the infinite-line distance squared 1. The reverse visit selects the far endpoints and gives 10. The two contributions sum to 1.1.
- Expected: The nearest endpoints are `(1,0,0)` and `(2,1,0)`. Both squared distances should be 2 and the total should be 1. Check the longer-first branch and overlapping projections too.
- Evidence: src/knot3.c:201-219,260-285, doc/quants.htm:2287-2307
- Workaround: Check parallel pairs directly using clamped segment distances.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (3feefcce, [checks](validation/open-issues/knots/checks.txt))

### FIX-539: `edge_min_knot_energy` counts adjacent edges after reversing one edge

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use an `info_only` quantity on a right-angle chain from `(1,0,0)` through the origin to `(0,1,0)`. Reverse only the first edge, preserving the common vertex ID.
- Observed: The neighbor test excludes head-to-tail matches only. With two tails at the origin, neither comparison matches. The nonparallel branch finds `s = t = 0`, hence `mind = 0`, and divides by that distance. Two heads have the same omission.
- Expected: Exclude neighbors for all four endpoint matches. This chain has no eligible pair in either orientation. Preserve the distance calculation for nonadjacent edges with distinct vertex IDs.
- Evidence: src/knot3.c:205-219,222-223,258,283, doc/quants.htm:2287-2304
- Workaround: Orient the chain consistently before evaluating this quantity.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (3feefcce, [checks](validation/open-issues/knots/checks.txt))

### FIX-540: Two `bi_surface` instances use the last integrand's pair sums

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Declare two active global `bi_surface` energy quantities with unit moduli and constant scalar integrands 1 and 2 on the same tetrahedral film. Compare the two scalar values and reverse declaration order.
- Observed: `bi_surface_init()` frees and rebuilds one global `bi_sums` array for each instance. The dispatcher finishes initialization for both before visiting vertices. Both callbacks read the same final array, so both values correspond to the last integrand.
- Expected: The second integral should be twice the first regardless of order. Associate each precomputed array with its own instance and retain it through its final callback.
- Evidence: src/knot1.c:1632-1656,1676-1684,1697-1702,1765-1766, src/quantity.c:276-277,1497-1536
- Workaround: Keep only one `bi_surface` instance active per pass.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (5e862d52, [checks](validation/open-issues/knots/checks.txt))

### FIX-541: `bi_surface` reads an uninitialized gradient component in four dimensions

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use `SPACE_DIMENSION 4` and a closed linear film with differing fourth coordinates. Trace a global `bi_surface` scalar integrand `x4^2` through the tree gradient evaluator. Compare `x3^2` in three dimensions.
- Observed: The callback fills `d` using `SDIM` but asks `eval_all()` for exactly three partials. The evaluator writes only those entries. The subsequent loop consumes `partials[3]` in 4D even though this local array has no initializer.
- Expected: Request one derivative per coordinate. For each pair the fourth partial of the integrand must be twice the fourth displacement. A constant integrand must have zero displacement derivatives in every dimension.
- Evidence: src/knot1.c:1740-1761, src/eval_all.c:424-429,1678-1682,1693-1714, src/model.h:46-52, doc/datafile.htm:509-515
- Workaround: Restrict `bi_surface` gradient calculations to three dimensions pending correction.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (5e862d52, [checks](validation/open-issues/knots/checks.txt))

### FIX-542: `sphere_knot_energy` discards small nonzero angular powers in gradient mode

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use two identically oriented, congruent right triangles in parallel planes one unit apart, one directly above the other. Set `surface_cos_power = 0.00005`. Compare scalar and gradient totals with each other and with power 0.
- Observed: The separation is normal to both triangles, so `angfac = 2`. The scalar path uses `2^0.00005` while the gradient path treats every exponent of magnitude below 0.0001 as zero. It omits the factor from both the returned energy and the area derivative.
- Expected: Use the same exponent in both callbacks. The value ratio to the zero-power control should be `2^0.00005` in each pass. Retain the exact zero special case.
- Evidence: src/knot3.c:618-625,687-706,781-807,810-818, doc/quants.htm:2214-2225
- Workaround: Avoid nonzero angular powers with magnitude below 0.0001.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (3feefcce, [checks](validation/open-issues/knots/checks.txt))

### FIX-543: The `sphere_knot_energy` example swaps the angular and distance powers

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static inspection only. Compare the manual's formula, default parameters and example with `sphere_knot_energy_init()` and the scalar callback. Trace uniform dilation by 2 with defaults and with the example's explicit declarations.
- Observed: The manual associates angular power p with `surface_knot_power` and distance power q with `surface_cos_power`. Its example sets them to 1 and 4. The implementation uses `surface_knot_power` for distance (default 4) and `surface_cos_power` for angle (default 1). The posted example therefore scales by 8 under dilation while the default energy is invariant.
- Expected: The documented defaults and example should reproduce the same conformally invariant case as omitting both declarations. Verify the electrostatic example uses distance power 1 and angular power 0.
- Evidence: doc/quants.htm:2210-2239, src/knot3.c:603-625,687-706
- Workaround: Set `surface_knot_power = 4` and `surface_cos_power = 1` for the default case.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (3feefcce, [checks](validation/open-issues/knots/checks.txt))

### FIX-544: `facet_knot_energy_fix` gives the wrong force under uniform dilation

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use the adjacent-vertex correction alone on a closed regular tetrahedron of side 1 with `surface_knot_power = 4` and unit moduli. Contract its gradient with the vertex positions.
- Observed: The scalar sum E counts both directions of each edge and uses full incident areas. The distance derivative counts one direction per vertex, contributing `-2E` under dilation. The area term uses one third of each facet area derivative (`/6` instead of `/2`) and differentiates only one of the two symmetric weights. It contributes `2E/3`, leaving `-4E/3`.
- Expected: The correction scales as area squared divided by distance to the fourth power. Its dilation derivative must be zero. Check the correction independently of FIX-533 since its scalar weights already use two areas.
- Evidence: src/knot1.c:1232-1256,1270-1275,1303-1333,1335-1358, src/skeleton.c:244-262, src/filml.c:84-91,209-212, doc/quants.htm:2131-2144
- Workaround: Use the correction for scalar comparisons only until the force agrees with its energy.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (5e862d52, [checks](validation/open-issues/knots/checks.txt))

### FIX-545: `atan2` derivatives lose invariance under common scaling of the arguments

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. In double precision differentiate `atan2(argfactor*y,argfactor)` at `y = 1` with a positive runtime parameter `argfactor`. Compare 1, `1e200` and `1e-200` in tree and compiled formulas.
- Observed: The tree forms the numerator and denominator from unscaled products. At the large scale the first derivative divides infinity by infinity. At the small scale both products underflow to zero. The compiled derivative also forms the unscaled sum of squares before dividing.
- Expected: All three cases reduce to `atan2(y,1)`. The value is pi/4, the slope is 0.5 and the second derivative is -0.5. Check both derivative orders away from the origin and branch cut.
- Evidence: src/eval_all.c:797-805, src/eval_sec.c:725-740, src/evalfast.c:874-879, doc/syntax.htm:400-401
- Workaround: Cancel a common positive scale before passing the arguments to `atan2`.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (1d81241e, [checks](validation/open-issues/functions/checks.txt))

### FIX-546: `acosh` loses a finite slope when its argument squared overflows

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. In double precision trace `acosh(argfactor*x)` with runtime `argfactor = 1e200` at `x = 1`. Compare its first derivative with the same expression at `argfactor = 1e100`.
- Observed: The scalar formula stays finite. Both tree derivative paths and the compiled derivative form the square of the argument before taking a square root. At `1e200` that square overflows, so the local slope becomes zero and the tree propagates zero through the multiplication.
- Expected: The derivative is `argfactor/sqrt((argfactor*x)^2-1)`, equivalently `1/sqrt(x^2-(1/argfactor)^2)` for positive `argfactor`. It rounds to 1 in both examples. Check the Hessian against -1 at the larger parameter value too.
- Evidence: src/evaltree.c:1878-1888, src/eval_all.c:950-956, src/eval_sec.c:943-958, src/evalfast.c:285-286,947-950, doc/syntax.htm:413-416
- Workaround: For this large-argument example, `log(argfactor) + log(x) + log(2)` is accurate to double precision around x = 1.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (1d81241e, [checks](validation/open-issues/functions/checks.txt))

### FIX-547: `neo_hookean` can terminate Evolver on an unstretched facet

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static inspection only. On a linear unit right triangle with `form_factors = {1,0,1}`, trace `neo_mu = 1` and `neo_lambda = 0.0025` in double precision. Compare with `neo_lambda = 2`.
- Observed: The deformation determinant is 1. The argument to `LambertW` is `800*exp(800)`, which overflows before the call. The bad-argument branch prints to stderr and calls `exit(1)`. This ends the entire process, including any unsaved session. A collapsed current triangle also reaches this path through division by zero.
- Expected: For positive r, `W(r*exp(r)) = r`. At rest the energy and gradient should vanish for both parameter sets. Avoid forming the overflowing exponential and handle invalid deformations through a recoverable error, as for nonconvergence.
- Evidence: src/method5.c:414-450,768-778,810-813, src/include.h:78,463-482, doc/quants.htm:2817-2830
- Workaround: Avoid this method for large `2*neo_mu/neo_lambda` ratios. Save before steps that could collapse facets.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (0b3f891d, [checks](validation/open-issues/elastic/checks.txt))

### FIX-548: `SVK_elastic` and `neo_hookean` overwrite each other's material coefficients

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use both global energy methods at unit modulus with `form_factors = {1,0,1}` and current sides `(2,0,0)` and `(0,1,0)`. Set the SVK lambda and mu to 2 and 1, both thermal attributes to zero, and the Neo-Hookean lambda and mu to 4 and 2. Reverse declaration order and compare each quantity with its standalone value.
- Observed: Both initializers write the same file-scope `lambda_attr` and `mu_attr`. The quantity loop initializes active instances before evaluating facets. When Neo-Hookean initializes last, SVK reads twice its intended coefficients and its energy changes from `27/16` to `27/8`. The gradient and Hessian paths share these lookups.
- Expected: Each method must read its own named attributes regardless of instance order. Varying only the Neo-Hookean coefficients must leave the SVK result unchanged.
- Evidence: src/method5.c:27-36,57-62,124-127,159,328-329,352-357,414-415, src/quantity.c:246-249,1497-1529,1568-1579,2142-2143,2811-2812, doc/quants.htm:2797-2799,2822
- Workaround: Evaluate the two materials in separate models when their coefficients differ.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (0b3f891d, [checks](validation/open-issues/elastic/checks.txt))

### FIX-549: SVK and Neo-Hookean Hessians repeat one contribution across every column

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Inspect the local Hessian of an unstretched unit right triangle in the xy plane with first side along x, `form_factors = {1,0,1}`, lambda 2, mu 1 and no thermal strain. Use each method alone. Compare the x coordinate of the first side's tip with the z coordinate of the second tip.
- Observed: Both callbacks sum potential second partials and multiply only by the strain derivative for row `(j,i)`. The column indices `(jj,ii)` appear only on the destination. For SVK the indicated mixed entry is `0.5*(3/4 + 1/4)*2 = 1` while its transpose is 0.
- Expected: Both entries must be zero because a normal displacement has zero first variation of the Gram matrix here. Contract the potential Hessian with strain derivatives for both coordinates. Check symmetry and zero response to rigid translations against the local gradient.
- Evidence: src/method5.c:165-178,242-277,456-469,726-741, src/method4.c:1034-1042, doc/quants.htm:2805,2827
- Workaround: Avoid Newton steps and stability estimates using either method until the matrix agrees with gradient differences.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (0b3f891d, [checks](validation/open-issues/elastic/checks.txt))

### FIX-550: SVK and Neo-Hookean Hessians exchange the two shear derivatives on unequal reference sides

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use `form_factors = {1,0,4}`, current sides `(1,0,0)` and `(1,2,0)`, lambda 2, mu 1 and zero thermal strain. Inspect the mixed z derivatives of the two side tips. Both first strain variations vanish, isolating this term from FIX-549.
- Observed: The gradients pair each potential partial with the matching strain component. The geometric Hessian pairs `dpsirdc12` with `ddc21dv` and `dpsirdc21` with `ddc12dv`. For SVK the partials are `1/2` and `1/8`, and the mixed strain derivatives in 12,21 order are `1/4` and 1. The swapped sum gives `17/32` at unit reference area.
- Expected: Differentiating the gradient gives `(1/2)*(1/4) + (1/8)*1 = 1/4`. Check both methods on unequal reference lengths. Equal orthogonal reference lengths conceal the swap.
- Evidence: src/method5.c:141-151,181-191,206-216,266-270,436-439,498-501,516-526,730-734
- Workaround: Use first derivatives only for these materials.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (0b3f891d, [checks](validation/open-issues/elastic/checks.txt))

### FIX-551: `neo_hookean` reuses the wrong intermediate for one mixed potential derivative

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Take `form_factors = {1,0,1}`, current sides `(1,1,0)` and `(0,1,0)`, `neo_lambda = 2` and `neo_mu = 1`. Compare the two orders of the c12,c22 partial before assembling the vertex Hessian.
- Observed: Here `detr = LW = tmp2 = 1`. The c22,c12 block computes `s3 = -24` and `s4 = 1/8` but skips `s2 = s3*s4`. It multiplies `s1 = 1/2` by the previous block's `s2 = 1/8`, giving `1/16`. The reverse order gives `-3/2`.
- Expected: Both orders should give `-3/2` for this smooth potential. Check the intermediate derivatives separately from the coordinate assembly in FIX-549 and FIX-550. A diagonal deformation hides the error because c21 vanishes.
- Evidence: src/method5.c:436-447,629-638,691-702,704-713,738-741
- Workaround: Avoid `neo_hookean` Hessians for sheared facets.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (0b3f891d, [checks](validation/open-issues/elastic/checks.txt))

### FIX-552: `SVK_elastic` rounds a small positive strain energy to zero

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. In double precision take `form_factors = {1,0,1}`, sides `(1,0,2^-14)` and `(0,1,0)`, lambda and mu both 1 and thermal attributes zero. Compare with zero displacement and with `2^-10`.
- Observed: With `d = 2^-28`, c11 is exactly `1+d` and c22 is 1. Squaring c11 rounds away `d^2` before the expanded energy subtracts the constant and linear terms. Both elastic terms reduce to zero even though the gradient retains the strain.
- Expected: The scalar formula simplifies to `d^2/6` for this facet. This positive value is representable. Evaluate the polynomial in deviations from the identity and compare the energy change with the gradient near rest.
- Evidence: src/method5.c:139-159,181-191, src/include.h:78, src/CMakeLists.txt:19-24, doc/quants.htm:2787-2795
- Workaround: For this case compute the energy from the squared change of the first Gram entry.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (0b3f891d, [checks](validation/open-issues/elastic/checks.txt))

### FIX-553: Reversing a linear facet creates strain by leaving its reference metric in the old vertex order

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Start with a linear soap-film facet ordered `(0,0,0)`, `(1,0,0)`, `(0,1,0)`, `form_factors = {1,0,1}`, `poisson_ratio = 0` and global unit `linear_elastic`. Trace `reverse_orientation facet[1]` twice and compare the elastic quantity after each reversal.
- Observed: The first reversal anchors the facet at the inverse of its first edge, exchanging the first two vertices. The current Gram entries become `{1,1,2}`. The reference entries remain `{1,0,1}`, so the elastic energy changes from 0 to `3/16` without any vertex motion. The second reversal restores the old basis.
- Expected: Reorientation should preserve energy. Transform the reference metric into the new side basis or flag the need to rebuild it. This occurs on a linear facet without bodies, periods or higher-order control points.
- Evidence: src/modify.c:3451-3466,3486-3489, src/utility.c:2990-3009, src/quantity.c:3481-3501, src/method4.c:919-944, doc/commands.htm:2527-2534, doc/quants.htm:2545-2547
- Workaround: Recompute `form_factors` from stored reference coordinates in the new vertex order before evolving. See `fe/mylarcube.fe:122-141`.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (e968e3e6, [checks](validation/open-issues/elastic/checks.txt))

### FIX-554: A collapsed reference edge suppresses the elasticity error in only one vertex order

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use a nondegenerate physical triangle in five dimensions. Give its vertices reference coordinates `(0,0)`, `(0,0)`, `(1,0)` in the last two slots. Compare gradient and Hessian requests before and after cycling the vertex list once, for `linear_elastic_B` and `relaxed_elastic` separately.
- Observed: Both methods return zero in every mode when the first reference side has squared length zero. Cycling the same triangle makes the first reference side nonzero. The determinant check then raises error 2158 or 2162 for the same zero reference area.
- Expected: Apply the same invalid-reference policy in every cyclic order. In derivative modes the zero first side should reach the same recoverable error as other singular reference triangles. Preserve the scalar initialization path.
- Evidence: src/method4.c:1190-1221,1605-1638, doc/quants.htm:2642-2645,2727-2730
- Workaround: Check the area of every reference triangle before requesting derivatives. Repair coincident reference points.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (e968e3e6, [checks](validation/open-issues/elastic/checks.txt))

### FIX-555: `stress_integral` divides by zero on a thin facet with a nonzero normal

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. In double precision use a unit-density linear facet with sides `(1,0,0)` and `(1,2^-30,0)`. Request `stress_integral` component 11 in `info_only` mode. Compare with a triangle of the same area whose second side is `(0,2^-30,0)`.
- Observed: Facet setup supplies the cross product `(0,0,2^-30)`. The method recomputes area from the Gram determinant. The second squared length `1 + 2^-60` rounds to 1, so the determinant becomes zero and the x component of the unit normal becomes `0/0`. Multiplication by the computed area cannot recover the integral.
- Expected: The normal points along z in both examples. Component 11 is therefore the area `2^-31`. Use the available cross product to compute area and handle a truly zero normal before normalization.
- Evidence: src/quantity.c:149-150,3496-3505, src/method3.c:1173-1186,1220-1222, doc/quants.htm:2938-2949
- Workaround: Compute the component from the cross product directly for very thin facets.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (e968e3e6, [checks](validation/open-issues/elastic/checks.txt))

### FIX-556: The manual promises automatic `form_factors` initialization for methods that require an explicit attribute

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static inspection only. Compare the manual examples for `linear_elastic`, `relaxed_elastic_A` and `dirichlet_elastic` with their initializers. Declare `poisson_ratio` where required and omit `form_factors` only.
- Observed: The manual says Evolver creates the attribute and adopts the initial shape. The initializers call `find_attribute` and raise recoverable errors 2152, 2166 and 4152 respectively when the attribute is absent. A declaration alone also leaves the reference metric unspecified.
- Expected: Each example should describe how to declare and populate the three reference Gram entries before taking derivatives. The bundled `mylarcube.fe` shows both steps.
- Evidence: doc/quants.htm:2544-2559,2680-2685,2704-2706,2766-2778, src/method4.c:873-883,2076-2088, src/method5.c:1258-1264, fe/mylarcube.fe:56-69,122-141
- Workaround: Declare `define facet attribute form_factors real[3]` and initialize it from the unstrained sides.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (e968e3e6, [checks](validation/open-issues/elastic/checks.txt))

### FIX-557: The `dirichlet_elastic` manual predicts quartic scaling for a quadratic energy

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static inspection only. Use `form_factors = {1,0,1}` and dilate a unit right triangle by 2 while keeping the reference fixed. Compare the manual's density with `dirichlet_elastic_all()`.
- Observed: The manual defines `C = FQ` from Gram matrices and gives `Tr(C C^T)`. Here `C = 4I`, so that density is 32. The implementation uses `c11 + c22`, giving density 8. With reference area `1/2`, the respective energies are 16 and 4.
- Expected: Document the implemented density `Tr(FQ)` with these definitions. The facet energy should scale by 4 under this dilation. At unit scale both expressions agree, concealing the discrepancy.
- Evidence: doc/quants.htm:2755-2768, src/method5.c:1294-1315,1330-1335
- Workaround: Use `reference_area * Tr(FQ)` for analytical comparisons.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (e968e3e6, [checks](validation/open-issues/elastic/checks.txt))

### FIX-558: The `stress_integral` example selects an unsupported component and always returns zero

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static inspection only. Trace the manual's `scalar_integrand: 3` on a unit-density right triangle with unit legs in the xy plane. Compare with selectors 11 and 40.
- Observed: The component switch has no case 3. Its default leaves the initialized result at zero for every regular facet, so the example cannot distinguish zero stress from an unsupported selector.
- Expected: Use a supported selector and describe what it measures. On this triangle 11 gives `1/2` and 40 gives the trace `1`. The numerical problem in FIX-555 is absent on this geometry.
- Evidence: doc/quants.htm:2938-2954, src/method3.c:1164-1170,1182-1204,1217-1222
- Workaround: Use `scalar_integrand: 11` for the xx component or `scalar_integrand: 40` for the trace.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (e968e3e6, [checks](validation/open-issues/elastic/checks.txt))

### FIX-559: The `relaxed_elastic` manual describes energy contributions as strain eigenvalues

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static inspection only. Compare the five-dimensional example with the `relaxed_elastic1` and `relaxed_elastic2` callbacks. Use unit orthogonal reference sides, physical sides `(2,0,0)` and `(0,1/2,0)`, zero Poisson ratio and unit weight.
- Observed: The manual directs readers to the `_A` methods for lower and higher eigenvalues. Those methods require a separate reference metric. The five-dimensional callbacks select the one-stress or two-stress branch and return weighted energies. Here the internal eigenvalues are 3 and `-3/4`, but the two outputs are `9/16` and 0.
- Expected: Document `relaxed_elastic1` and `relaxed_elastic2` as contributions whose sum equals `relaxed_elastic`. Distinguish the `_A` family that reads `form_factors`. Check a biaxially stretched facet where only the second contribution is nonzero.
- Evidence: doc/quants.htm:2680-2692,2727-2750, src/method4.c:1648-1677,1964-1967,2004-2015,2080-2088,2170-2184, fe/relaxed.fe:4-11
- Workaround: Use the two non-`_A` methods for the five-dimensional energy split. Compute principal strains from the strain matrix separately.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (e968e3e6, [checks](validation/open-issues/elastic/checks.txt))

### FIX-560: Classic Klein strings ignore edge tension when computing forces

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace a linear `KLEIN_METRIC` string from `(0,0)` to `(1/2,0)` with tension 3, gravity off and metric conversion off. Compare the classic force with the default quantity gradient.
- Observed: `edge_energy_l` multiplies the length by 3. `edge_force_l` takes the unscaled negative gradient from `klein_length_grad` and skips the density multiplication. The head gets x force `-4/3`, the same as for tension 1.
- Expected: The energy is `3*atanh(x)` at head position x. Its negative derivative at `1/2` is `-4`. The default `klein_length` gradient includes this factor.
- Evidence: src/stringl.c:45-65,122-142,160-178, src/klein.c:89-104,217-246, src/lexinit2.c:2241-2245,2260-2263
- Workaround: Use the default named quantity for the tension gradient. Check the raw force before any mobility or area normalization.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (2802ffcc, [checks](validation/open-issues/metrics/checks.txt))

### FIX-561: Two exterior endpoints can pass the Klein disk check

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Compare the `klein_length` method on `(2,0)` and `(-2,0)` with the same first endpoint and the origin.
- Observed: `coshKleinLength` checks the product of the two disk factors. Two negative factors give `(-3)*(-3) = 9`. The resulting ratio `5/3` clears the lower bound and gives a finite length `log(3)`. With only one exterior point the code raises error 2087.
- Expected: Require each squared radius to be strictly below 1, as specified for `klein_length`. Reject the two exterior points even when the quotient exceeds 1.
- Evidence: doc/quants.htm:916-925, doc/model.htm:356-363, src/klein.c:38-61,203-210
- Workaround: Check each vertex radius before evaluating the method.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (2802ffcc, [checks](validation/open-issues/metrics/checks.txt))

### FIX-562: Klein length collapses a valid short edge to zero in double precision

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace the edge from `(0,0)` to `(2^-30,0)` in the default double build, and compare its length and gradient with a radial segment.
- Observed: Subtracting `2^-60` from 1 rounds to 1. The computed hyperbolic cosine is exactly 1, so the length is zero. The gradient discriminant also vanishes and the method takes warning 3359.
- Expected: The length is `atanh(2^-30)`, about `9.313225746e-10`, with head derivative near 1. Preserve the small separation when forming the discriminant and distance. Keep a distinct check for coincident endpoints.
- Evidence: doc/model.htm:356-363, src/klein.c:25-30,48-60,67-73,89-104,230-246
- Workaround: Use the radial formula for this comparison. Avoid treating a zero result as proof that the vertices coincide.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (2802ffcc, [checks](validation/open-issues/metrics/checks.txt))

### FIX-563: Converting a Klein model to quadratic measures only the first half of each edge

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace the model change on a linear `KLEIN_METRIC` string with unit tension from the origin to `(1/2,0)`. Keep its generated midpoint on the straight segment.
- Observed: The change converts to named quantities. Edge setup stores tail, midpoint and head in slots 0, 1 and 2. Both Klein callbacks use slots 0 and 1. The energy becomes `atanh(1/4)` and the head receives no derivative. The method registration has no model guard.
- Expected: The manual limits `klein_length` to linear models. Refuse the incompatible order before changing the mesh, or support all control points and preserve the straight length `atanh(1/2)`.
- Evidence: doc/quants.htm:916-925, src/model.c:721-725,749-758,809-812, src/lexinit2.c:2260-2263, src/quantity.c:97-100,3340-3346, src/klein.c:203-208,217-245
- Workaround: Keep Klein strings linear and refine the mesh for additional resolution.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (2802ffcc, [checks](validation/open-issues/metrics/checks.txt))

### FIX-564: A metric facet includes gravity in energy and skips it in the classic force

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Compare a classic linear film with `CONFORMAL_METRIC 1` against the same Euclidean film. Use a front body of density 1, no back body, gravity 1 and an upward unit right triangle at `z = 1`.
- Observed: The metric energy branch rejoins before the gravity integral. The force branch jumps to `end_euclidean` after the gravity derivatives. The facet contributes `1/4` to gravitational energy and zero gravitational force.
- Expected: Translating the triangle vertically gives gravitational energy `z^2/4`. The three z forces should sum to `-1/2` at unit height, as in the Euclidean branch. Check gravity off as a control.
- Evidence: src/filml.c:76-82,108-130,187-200,265-305, doc/model.htm:341-353
- Workaround: Omit the identity metric for this case.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (162680a9, [checks](validation/open-issues/metrics/checks.txt))

### FIX-565: Quantity workers share a writable metric tensor across different facets

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static inspection only. Trace two simultaneous `metric_facet_area` evaluations on a large converted film with `METRIC` equal to `diag(1+x^2,1,1)`. Compare translated triangles at different x positions with serial assembly.
- Observed: The quantity loop has per-thread `q_info`, but `metric` and `metric_partial` are process globals allocated once by the reader. A second worker can replace the first worker's `g11` before the tangent contraction, or its partials before gradient assembly. A coordinate-only metric need not trigger the nested-pass exclusion.
- Expected: Keep tensor values and derivatives local to the worker or serialize these callbacks. Scalar energy, gradients and Hessian should match serial assembly for a spatially varying metric.
- Evidence: src/variable.c:1507-1508, src/lexinit.c:857-875, src/lexinit2.c:2365-2369, src/runs.c:185-188,215-229, src/quantity.c:1376-1412,1539-1541,2182-2186,2844-2851, src/metric.c:587-644
- Workaround: Use serial evaluation for named general-metric quantities.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (162680a9, [checks](validation/open-issues/metrics/checks.txt))

### FIX-566: A second metric area quantity adds its area to the model total again

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace a converted linear film with an identity `METRIC`, one unit right triangle and an extra global `metric_facet_area` energy of modulus 2. Compare the total area with the default method alone.
- Observed: Conversion supplies one `metric_facet_area` instance. Each call to `metric_area_all` adds the unweighted area whenever `quantities_only_flag` is set. Both instances add `1/2`, giving total area 1 even though there is only one triangle.
- Expected: Only the default geometry calculation should publish the area, as in the ordinary tension method. Total area should remain `1/2` while the two energies sum to `3/2`.
- Evidence: src/lexinit2.c:2365-2377,2484, src/metric.c:713-724, src/method2.c:80-85, src/calcforc.c:158-165,320-329
- Workaround: Read the unit-density default area quantity separately from the extra energy.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (162680a9, [checks](validation/open-issues/metrics/checks.txt))

### FIX-567: A negative tangent determinant silently removes a facet after metric conversion

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace a unit xy right triangle under `METRIC` equal to `diag(1,-1,1)` with and without `-q`. Compare a genuine zero-area triangle under the identity metric.
- Observed: The classical integration path raises error 2170 for determinant `-1`. The named metric method uses `if ( det <= 0.0 ) continue` at every integration point and reports zero contribution for the invalid tensor.
- Expected: Report the invalid metric consistently. Separate negative determinants from a zero determinant caused by a degenerate element so an invalid model cannot appear to have minimized area.
- Evidence: src/metric.c:305-318,621-630,713-724, src/lexinit2.c:2365-2369
- Workaround: Check positive definiteness over the model domain before conversion.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (162680a9, [checks](validation/open-issues/metrics/checks.txt))

### FIX-568: A dump omits an enabled `metric_conversion` setting

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Trace `metric_conversion on`, dump and reload on a model without a metric. Inspect the flag only. No evolution is needed.
- Observed: The command sets the flag to 1. The writer emits only the off state and `reset_web` sets the flag to 0, so the reloaded state is off in both cases.
- Expected: Round-trip the enabled and disabled states. This concerns serialization even on a model with no metric. The known iteration problem with the flag enabled is separate.
- Evidence: doc/toggle.htm:729-736, src/evalmore.c:2908-2912, src/dump.c:1774-1778,2397, src/lexinit.c:398, src/bridge.c:414-422
- Workaround: Record the setting separately. Leave it off for evolution with a metric because of the known iteration issue.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The dump writes `metric_conversion on` when it is on and nothing when it is off, the value of a fresh model. Tested in a new process and after another model.
- Status: Verified | (0eb75075, [checks](validation/open-issues/dump/checks.txt))

### FIX-569: The lower `lens` cap gives three times the energy of the upper cap

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Compare unit-density right triangles with unit legs in the xy plane and opposite orientations under `WULFF "lens"`.
- Observed: The interior branch subtracts `0.5` from the normalized z component on both caps. Normals `+z` and `-z` select heights `0.5` and `-1.5`. The respective energies are `1/4` and `3/4`. The lower branch also fails to meet the rim at height zero.
- Expected: The documented lens has two caps of thickness `1/2`. Reflecting the normal should reflect the support point and preserve energy `1/4`. Check continuity at `nx^2 + ny^2 = 3*nz^2` on the lower cap.
- Evidence: doc/datafile.htm:998-1004, doc/energies.htm:185-193, src/wulff.c:171-196,242-245, src/filml.c:95-101
- Workaround: Use an explicit symmetric set of support vectors for a polyhedral approximation.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The lower cap now has its sphere center at +1/2, as the upper one has at -1/2. This is the documented shape ("two unit spherical caps of thickness 1/2 glued together"): both have thickness 1/2 at the pole and height 0 at the rim. Files that use `lens` with downward normals get a lower energy than before.
- Status: Verified | (fac47918, [checks](validation/open-issues/wulff/checks.txt))

### FIX-570: A collapsed facet produces a nonfinite `lens` energy

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace a lens facet with distinct collinear vertices `(0,0,0)`, `(1,0,0)` and `(2,0,0)`. Compare the same facet under `hemisphere`.
- Observed: The cross product is zero. The strict interior test fails, so the rim branch divides both horizontal components by zero. The subsequent dot product can produce NaN even in the scalar pass. The classic force routine's small-area check does not protect this evaluation.
- Expected: The maximum dot product with a zero vector is zero. Return finite zero energy and handle the undefined support direction explicitly before normalizing. Check a nonzero horizontal normal still selects the rim.
- Evidence: doc/energies.htm:185-193, src/wulff.c:145-162,178-195,241-245,267-278, src/filml.c:95-101,214-235
- Workaround: Remove zero-area facets before evaluating the lens.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: A zero normal gets the Wulff vector 0, so energy and force are 0. The normal is scaled first, so very small facets, whose squared normal is below the range of numbers, have the right energy, too.
- Status: Verified | (fac47918, [checks](validation/open-issues/wulff/checks.txt))

### FIX-571: Loading a shorter Wulff file can retain support vectors from the preceding model

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Trace two successive loads in one process. Use rows `0 0 -1` and `0 0 5` in the first file, then only `0 0 1` in the second. Compare the second model's upward unit right triangle with a fresh load.
- Observed: End of file breaks only the component loop. The row loop reaches `MAXWULFF` and publishes all 100 slots. Reset clears the count but the global vector table retains row two. The second model can select height 5 and return `5/2` instead of `1/2`.
- Expected: Count only complete vectors read from the current file. The second energy should always be `1/2`. Reject an incomplete row and handle an empty file explicitly.
- Evidence: src/wulff.c:87-103,123-135, src/extern.h:1486-1487, src/variable.c:749, src/lexinit.c:355, src/filml.c:95-101
- Workaround: Start a fresh process for each file. This avoids inherited rows, though the reader still counts unused slots.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The reader works line by line and counts only complete vectors of the current file. A wrong line, a file without vectors and more than 100 vectors give ERROR 5910 with the line number.
- Status: Verified | (1d76016d, [checks](validation/open-issues/wulff/checks.txt))

### FIX-572: The Wulff reader consumes vectors beyond the documented blank-line terminator

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Use a fresh process and a file with `0 0 1`, a blank line, then `0 0 7`. Compare an upward unit right triangle with the file truncated at the blank line.
- Observed: Numeric `fscanf` skips whitespace across lines. The reader consumes the second vector and selects height 7. The scalar energy becomes `7/2` even if the file contains no stale rows.
- Expected: The first blank line ends the specification according to the datafile manual. The energy should be `1/2`. Reading a line at a time should also keep a short row from borrowing components from the next row.
- Evidence: doc/datafile.htm:992-997, src/wulff.c:87-102,128-135, src/filml.c:95-101
- Workaround: Remove all data after the first blank line before loading the file.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The first blank line (also one with only spaces) ends the file. Each line must hold exactly three numbers. `//` comments are allowed; a line with only a comment is not blank.
- Status: Verified | (1d76016d, [checks](validation/open-issues/wulff/checks.txt))

### FIX-573: Wulff filenames starting with `lens` or `hemisphere` select a built-in shape

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Trace `WULFF "lens-test.wlf"` with a file containing `0 0 2` and compare the same file named `test.wlf` on an upward unit right triangle.
- Observed: `strncmp` checks only four characters for `lens` and ten for `hemisphere`. A match returns before `path_open`. The first filename selects the built-in lens and gives `1/4` instead of the file's energy 1. A missing file with this prefix also bypasses the file error.
- Expected: Reserve the complete documented special names and the existing `hemi` alias. Resolve longer names as paths and report a missing file normally.
- Evidence: doc/datafile.htm:989-1004, src/wulff.c:63-85,178-188,242-245
- Workaround: Rename files so their paths start with neither reserved prefix.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: Only the exact names `lens`, `hemisphere` and `hemi` are special. Longer names are files, and a missing one gives ERROR 1386.
- Status: Verified | (1d76016d, [checks](validation/open-issues/wulff/checks.txt))

### FIX-574: Changing a classic Wulff film to quadratic silently replaces crystalline energy with ordinary area

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Start with an upward unit right triangle of unit tension, no gravity and `WULFF "lens"` in classic mode. Follow `M 2` with all generated midpoints on their original edges.
- Observed: The linear calculation gives `1/4`. The conversion switches to `facet_energy_q`, which integrates the norm of the cross product and returns `1/2` without consulting the Wulff shape. The linear-only guard is in the named method initializer, outside this path.
- Expected: Apply the linear restriction before changing the classic mesh, consistent with error 2859, or preserve the crystalline integrand through conversion. The unchanged planar patch should retain energy `1/4`.
- Evidence: src/command.yac:584, src/evalmore.c:4435-4440, src/model.c:692-731,809-820, src/filml.c:95-101, src/filmq.c:167-181,192-212, src/wulff.c:208-221
- Workaround: Keep the crystalline film linear and use mesh refinement.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: Refused, as the named method does: ERROR 2859 before the mesh changes, for the quadratic and every Lagrange model, also in datafiles. `WULFF` followed by `STRING` or `SIMPLEX_REPRESENTATION` gives ERROR 1385.
- Status: Verified | (fac47918, [checks](validation/open-issues/wulff/checks.txt))

### FIX-575: Classic Wulff films report crystalline energy as geometric `total_area`

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace the area and energy of an upward xy unit right triangle with unit tension and `WULFF "lens"` in classic linear mode. Compare `facet[1].area` with `total_area`.
- Observed: The facet cache receives geometric area `1/2`. The Wulff branch replaces `energy` with the support integral `1/4` before the same variable is added to the area total. The triangle is unchanged.
- Expected: The manual distinguishes area from direction-dependent energy. The total area should equal the facet area `1/2`, while the energy remains `1/4`. Check that changing tension affects energy alone.
- Evidence: doc/syntax.htm:1480-1487, doc/energies.htm:185-195, src/filml.c:84-113, src/evalmore.c:5450-5452
- Workaround: Sum geometric facet areas separately in classic linear mode.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: `total_area` adds the geometric area before the shape replaces the energy. An edge with a tension in such a film used the shape for its energy and the length for its force; both use the length now.
- Status: Verified | (fac47918, [checks](validation/open-issues/wulff/checks.txt))

### FIX-576: Converted metric and Wulff models can report zero total measure with positive energy

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace `-q` on a linear unit right triangle of unit tension with `CONFORMAL_METRIC 4`, then compare a `KLEIN_METRIC` string from the origin to `(1/2,0)` and an upward `lens` triangle.
- Observed: `calc_energy` clears both measures and skips classic geometry. The selected scalar, Klein and Wulff value callbacks return energy without publishing the default measure. For the conformal triangle energy is 2, but `total_area` and the reported Euclidean measure remain zero. The Klein string likewise loses `total_length`.
- Expected: Publish the default measure once, independently of tension or extra quantities. The conformal triangle has metric area 2 and Euclidean area `1/2`. The Klein length is `atanh(1/2)`. A converted lens triangle still has geometric area `1/2`.
- Evidence: doc/syntax.htm:1480-1491, src/calcforc.c:158-174,320-329, src/lexinit2.c:2260-2282,2338-2364,2484, src/method2.c:78-87,371-394, src/klein.c:203-211,254-284, src/wulff.c:228-246, src/command.c:980-990
- Workaround: Compute the measure independently. For the unit-tension conformal and Klein examples the default energy gives the metric measure.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (162680a9, [checks](validation/open-issues/metrics/checks.txt))

### FIX-577: Reading an edge length after metric conversion can return a stale cached value

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use a linear string with `CONFORMAL_METRIC 4` and unit tension. In quantities mode compare `edge[1].length` before and after moving the head from x = 1 to x = 2 with the tail at the origin.
- Observed: `get_edge_length` returns the stored field. `calc_edge` calls `instance_attribute` and discards the result. The default `edge_scalar_integral` returns the integral without setting that field. The same omission occurs in `klein_length_method`. An old length can survive the coordinate change.
- Expected: Refresh the per-edge geometric length on each read. The lengths here are 2 and 4. Repeat with tension 3 to check the cache excludes tension. This read path is independent of the global sum in FIX-576.
- Evidence: src/evaltree.c:2117-2122, src/skeleton.c:884-889, src/utility.c:1313-1335, src/quantity.c:1884-1893, src/lexinit2.c:2260-2282, src/method1.c:267-271,517-532, src/klein.c:203-211
- Workaround: For this constant metric use twice the Euclidean endpoint distance. For general linear metric strings read the length before conversion in classic mode.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (162680a9, [checks](validation/open-issues/metrics/checks.txt))

### FIX-578: `metric_edge_length` can evaluate without preparing an edge tangent

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace an unconverted linear string with an identity `METRIC`, one horizontal edge of length 2 and `quantity probe energy method metric_edge_length global` as its only named method. Compare with a second active method requesting `NEED_SIDE`.
- Observed: The registration requests `NEED_GAUSS` alone. Edge setup only writes the tangent under `NEED_SIDE`, yet `metric_area_all` reads it for every determinant. With newly zeroed side storage the determinant is zero and the method contributes nothing. Another active method can mask the missing setup.
- Expected: Request the tangent explicitly. The probe should give 2 independently of other active methods. Compare the probe value separately from the classic tension energy.
- Evidence: src/quantity.c:121-124,1088-1091,1217-1228,1381-1412,3212-3214,3314-3320, src/matrix.c:107-111, src/metric.c:581-585,621-630
- Workaround: For the identity tensor use `edge_length`.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (162680a9, [checks](validation/open-issues/metrics/checks.txt))

### FIX-579: On a soap film `metric_edge_length` integrates an edge as a two-dimensional facet

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace a horizontal length-2 edge of a linear soap film in an identity `METRIC`. Supply `NEED_SIDE` through an active `edge_length` method. Use fresh side storage and no wing methods.
- Observed: The shared metric callback checks the element type for density but uses `web.dimension`, facet quadrature and `web.simplex_factorial` for geometry. It forms a two-row Gram matrix from the edge's one tangent. With a zero second row it skips every point. In quantities mode it also selects the facet cache for this edge.
- Expected: Use edge dimension, edge quadrature and the edge cache for an edge, or explicitly reject this combination. Supplying the missing flag from FIX-578 alone still cannot give length 2 on the film.
- Evidence: src/quantity.c:121-124,3212-3214,3314-3320, src/metric.c:506-513,544-549,563-576,581-585,621-630,713-719, src/model.c:936-947,1025-1027
- Workaround: Use `edge_length` for the identity tensor or a one-dimensional `edge_general_integral` for a general tensor.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Status: Verified | (162680a9, [checks](validation/open-issues/metrics/checks.txt))

### FIX-580: `quarter_turn` composition loses whole vertical periods

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Take `quarter_turn_period = 1` and a single positive z generator `w = 4096`. Trace `wrap_compose(w,wrap_inverse(w))` and the reversed order.
- Observed: The inverse has z field 31, decoded as `-1`. The composition routine replaces that signed second exponent by its residue 3 before computing the vertical sum. It returns `4 << 12` instead of zero. Reversing the arguments gives zero.
- Expected: Keep the full signed exponent for translation and use the residue only for rotation. Both orders must return identity. Also check composing identity with four positive periods retains all four.
- Evidence: doc/model.htm:722-736, src/extern.h:2110-2115, src/evaltree.c:1797-1806, src/quotient.c:718-730,765-790,794-825, src/check.c:1225-1242
- Workaround: Check composed wraps by tracking signed vertical translations separately. Avoid relying on automatic closure for these cases.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The translation takes the whole signed exponent of the second wrap, the rotation its residue.
- Status: Verified | (0ded9c4d, [checks](validation/open-issues/symmetry/checks.txt))

### FIX-581: `quarter_turn` force transformation writes into the input and leaves its result unset

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace the pullback of gradient `(1,2,3)` across wrap 4096 through the named quantity gradient loop. Use separate input and result arrays.
- Observed: The caller passes `wforce` as the second argument and the computed gradient as the third. `quarter_turn_form_pullback` assigns every component of the third argument from the second. It overwrites the gradient and the caller then consumes an uninitialized result.
- Expected: For the point rotation `(x,y,z)` to `(-y,x,z+period)`, the transpose Jacobian gives `(2,-1,3)`. Write it to `xform`, preserve `yform`, and verify all four rotation residues including a pure translation.
- Evidence: src/registry.c:35-39,147-149, src/quotient.c:725-744,829-854, src/quantity.c:2007-2015,2271-2281,2574-2603
- Workaround: Use an explicitly expanded patch for force comparisons. Scalar wrap checks alone cannot validate gradients.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: `quarter_turn_form_pullback()` reads `yform` and writes `xform`. The rules for these functions stand beside `SYM_HESS` in `src/extern.h`, and every group of `src/registry.c` was checked against them.
- Status: Verified | (7668f165, [checks](validation/open-issues/symmetry/checks.txt))

### FIX-582: `cubocta` composition places a reflection on the wrong axis after a permutation

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace `wrap_compose(1,8)` on `(1,2,3)`. Wrap 1 changes the x sign and wrap 8 cycles coordinates. Compare sequential application in the order specified by `quotient.c`.
- Observed: `pgcube_compose` permutes the second sign mask by the inverse first permutation. It returns 9, which changes the original x sign before cycling and yields `(3,-1,2)`. The same routine supplies the point group part of `cubelat`.
- Expected: Apply wrap 8 first to get `(3,1,2)`, then wrap 1 to get `(-3,1,2)`. The encoded result is 12. Check the composed action against sequential action for both orders and a point with unequal coordinates.
- Evidence: src/quotient.c:21-30,300-303,324-340,390-403,527-537, src/registry.c:137-140, doc/model.htm:653-664
- Workaround: For this pair use the explicit combined code 12. Avoid mixed reflection and permutation paths that require further automatic composition.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The signs of the first wrap go back through the permutation of the second one.
- Status: Verified | (0ded9c4d, [checks](validation/open-issues/symmetry/checks.txt))

### FIX-583: `dodecahedron` leaves a generator followed by its inverse encoded as a nonzero wrap

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static inspection only. Trace a triangular facet with successive wrap codes 1, 129 and 0. Code 1 is the single generator 0 and `dodec_inverse(1)` encodes generator 16 as 129.
- Observed: The short-word branch simply concatenates generators, giving code 130 with two generators. Inverse cancellation is only attempted above five generators. The facet check compares the result to literal zero and can issue warning 2000 for this closed path.
- Expected: Reduce inverse pairs before testing identity. Both compositions with the inverse should close without warning. Retain a distinct unmatched-generator case that still fails the check.
- Evidence: src/dodecGroup.c:19-27,217-267,271-284,327-347, src/check.c:1219-1243, doc/syntax.htm:464-474
- Workaround: Cancel adjacent inverse pairs when preparing group words. Inspect the actual word before interpreting a closure warning.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: Composition removes generators next to their inverses. More than five generators give WARNING 5912 and the wrap 0.
- Status: Verified | (0ded9c4d, [checks](validation/open-issues/symmetry/checks.txt))

### FIX-584: Hyperbolic quantity gradients evaluate the wrap Jacobian at the transformed vertex

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace a linear edge under `genus2` with head at the origin and wrap 16, the single generator with start 0 and stop 1. Follow the wrapped head through quantity setup and gradient assembly.
- Observed: Setup replaces the head pointer by its image. Assembly passes that image as `x` to the pullback. The hyperbolic callback transforms `x` again to construct its Jacobian. The same argument mismatch affects `dodecahedron`. Constant rotation matrices conceal it.
- Expected: Use the Jacobian at the stored vertex. For the axial map `F(x)=(x+t)/(1+t*x)` the derivative at the origin is `1-t^2`. Evaluating it at the image t incorrectly divides this by `(1+t^2)^2`. Compare head forces with coordinate differences at the original vertex.
- Evidence: src/quantity.c:3200-3211,2007-2015,2271-2281, src/khyp.c:43-50,62-66,162-175,217-227,318-336, src/dodecGroup.c:376-391, src/registry.c:129-132
- Workaround: Check the scalar energy at nearby stored coordinates before relying on the analytic gradient.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The quantity code gives the stored point, `get_coord(q_info->v[i])`, to the pullback, for gradients and Hessians. `edge_force_l()` gave the tail instead of the head. Also repaired: functions of method instances used gradients without the pullback in all groups with rotations; vertices found by `NEED_WINGS` and `NEED_MARKED_WINGS` had no wraps; edges of quadratic and Lagrange models kept wraps of the last facet.
- Status: Verified | (7668f165, [checks](validation/open-issues/symmetry/checks.txt))

### FIX-585: The symmetry Hessian transformation omits second derivatives of nonlinear wraps

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Consider a `genus2` string without `KLEIN_METRIC`, using ordinary length so the method supplies a Hessian. Put the head at the origin, use axial wrap 16 and place the tail on the axis to the left of the wrapped image.
- Observed: The assembly transforms each Hessian block on the left and right by first derivatives only. Along the axis the unwrapped Euclidean length is locally linear in the transformed head, so its axial Hessian is zero. This transformation keeps it zero even with a correct Jacobian evaluation point.
- Expected: For `F(x)=(x+t)/(1+t*x)` the stored-coordinate length has second derivative `F''(0)=-2*t*(1-t^2)`. Include the gradient times the second derivative of the wrap, or decline unsupported nonlinear Hessians. Affine rotations need no extra term.
- Evidence: doc/model.htm:545-551, src/khyp.c:162-175,217-227,318-336, src/quantity.c:47-50,2574-2606,2631-2634, src/hessian.c:252-276
- Workaround: Avoid Newton and stability results for nonlinear wraps until this contribution is available.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: New optional entry `second` of `struct sym_registry` (`sym_form_hessian`): gradient times the second derivatives of the wrap, for `genus2` and `dodecahedron`. It is NULL for affine groups, which keep their digits and their speed.
- Status: Verified | (7668f165, [checks](validation/open-issues/symmetry/checks.txt))

### FIX-586: A zero `rotation_order` reaches integer remainder by zero

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static inspection only. Inspect the CLI path for `symmetry_group "rotate"` with `parameter rotation_order = 0` and a nonzero wrap. Compare a fractional order of `0.5` and the default order 4.
- Observed: `new_rot_order` casts the parameter to an integer without checking its range. Both inputs give zero, which enters the trigonometric denominators and then the `% rotorder` expression in `stdwrap`. The odd-order check for `flip_rotate` also misses zero.
- Expected: Reject an invalid cyclic group order before constructing the matrix or reducing a wrap. Validate changes to an existing parameter as well as its initial value. Preserve the default fourfold group.
- Evidence: doc/model.htm:607-627,629-636, src/quotient.c:54-57,87-113,141-147,174-180,245-249
- Workaround: Specify a positive integer order and an even order for `flip_rotate`.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: An order that is not a whole number from 1 on gives ERROR 5913 at loading and at a change; after a change the order in use stays. This applies only to `rotate` and `flip_rotate`.
- Status: Verified | (0ded9c4d, [checks](validation/open-issues/symmetry/checks.txt))

### FIX-587: `wrap_vertex` assumes every vertex has an incident edge

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static inspection only. Trace `wrap_vertex(1,1)` on a linear unit torus with a valid isolated vertex 1 and a connected pair elsewhere. Compare the same call on the connected vertex.
- Observed: After translating the coordinates, the command enters a `do` loop with the result of `get_vertex_edge`. An isolated vertex has no valid first edge. The first iteration still requests its wrap and updates it before checking any link.
- Expected: Transform the isolated point and skip the empty adjacency list, or reject it before mutating coordinates. Preserve the graph lock balance. The ordinary adjacency walk should still update all incident wraps.
- Evidence: doc/commands.htm:3118-3125, src/evalmore.c:2869-2877, src/utility.c:4452-4482, src/skeleton.c:475-490, src/inline.h:156-169,289-294, src/skeleton.h:535
- Workaround: Limit `wrap_vertex` to vertices with incident edges until the empty case is handled.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The point moves, and the walk over the edges is left out if there are none.
- Status: Verified | (0ded9c4d, [checks](validation/open-issues/symmetry/checks.txt))

### FIX-588: The `xyz` manual gives the wrong group and wrap encoding

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static inspection only. Compare the `xyz` and `cubocta` interpretations of code 3 on `(1,2,3)`. The two sign changes give an orientation-preserving cube rotation.
- Observed: The manual says `xyz` uses the orientation-preserving subgroup with the same representation. Its implementation reduces the integer modulo 3, so code 3 acts as identity. The cube encoding gives `(-1,-2,3)`. Only the three cyclic permutations occur in `xyz`.
- Expected: Document the order-three subgroup, with code 1 taking `(x,y,z)` to `(z,x,y)` and code 2 giving the reverse cycle. Identify `cubocta` for the full signed permutation encoding.
- Evidence: doc/model.htm:652-669, src/registry.c:133-138, src/quotient.c:324-340,572-601
- Workaround: Use `cubocta` when the model needs signed permutations.
- Session: Codex static review, 2026-12-30
- Triage: confirmed by reading and by the check
- Resolution: The manual describes the group of order 3 with its own codes and points to `cubocta` for signed permutations. The editor text is corrected too.
- Status: Verified | (0ded9c4d, [checks](validation/open-issues/symmetry/checks.txt))

### FIX-589: The screw symmetry manual understates the default translation by a factor of four

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static inspection only. Trace wrap 1 with `symmetry_group "screw_symmetry"` and neither optional parameter declared. Compare the manual, the desktop parameter catalog and the engine initializer.
- Observed: The manual specifies a default height of 1. The initializer creates `screw_height` with `LIFT = 4.0`, and the catalog also gives 4. The default angle is zero, so the image of `(1,0,0)` is `(1,0,4)`.
- Expected: Document the implemented default 4 and retain the distinction between degrees and translation units. Setting `screw_height = 1` explicitly should give `(1,0,1)`.
- Evidence: doc/model.htm:709-720, src/quotient.c:638-669, gui/authoring/symmetrycatalog.cpp:32-35
- Workaround: Set `screw_height` explicitly in the datafile.
- Session: Codex static review, 2026-12-30
- Triage: confirmed by reading and by the check
- Resolution: The manual gives the default 4. The code keeps it, because another default would change existing models.
- Status: Verified | (0ded9c4d, [checks](validation/open-issues/symmetry/checks.txt))

### FIX-590: String curvature can use the outgoing neighbor twice when the outgoing edge is listed first

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. At a right-angle corner use a unit incoming edge and a unit outgoing edge. Insert the outgoing edge first so it anchors the center vertex. Trace `sqcurve2_string` with `h_zero = 0`, then exchange the two edge records.
- Observed: `q_vertex_setup` stores neighbor 1 before sorting the edges into incoming and outgoing order. On a swap it updates the edge IDs alone, then assigns neighbor 2 from the outgoing edge. Both side vectors now point to the same vertex. Their cross product is zero.
- Expected: Build the neighbor IDs after ordering the edges. The squared signed curvature contribution is 1 in either listing order. Check that both distinct neighbors receive their derivatives.
- Evidence: src/inline.h:210-238,289-302, src/utility.c:3907-3929, src/quantity.c:3015-3044, src/sqcurve2.c:1641-1659
- Workaround: On an open chain, list the consistently oriented edges in traversal order so the incoming edge is inserted first.
- Session: Codex static review, 2026-12-30
- Triage: the described double neighbor does not occur, another fault of the same lines does, reproduced on the baseline. `positive_id()` gives an ID and not a truth value, so the exchange of the two edges never ran. Without `h_zero` all orders give the right value. With `h_zero` the sign of the curvature followed the order of the edge list: a chain of three edges with h_zero 0.4 gave 3.3356, 1.8034, 1.9571 or 0.4250 for the same directions
- Resolution: `q_vertex_setup()` orders the edges by `inverted()` and takes the vertices after that. With a nonzero `h_zero`, `sqcurve2_string` refuses a vertex where both edges start or both end (ERROR 5914), because the sign is not defined there. The manual says so and gives the sign.
- Status: Verified | (89b52eff, [checks](validation/open-issues/strings/checks.txt))

### FIX-591: Wrapped string curvature gradients miss the transformation back to the stored neighbor

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use `sqcurve_string_marked` on a corner with two marked edges. Under `central_symmetry` give one neighbor wrap 1 and the other wrap 0. Choose a right angle with unit sides and inspect the first vertex pass.
- Observed: Vertex setup transforms the coordinates of both marked and ordinary neighbors but never records their wraps in the corresponding slots. Gradient assembly tests those slots before applying the pullback. With zeroed storage the reflected neighbor receives the gradient in the image coordinates.
- Expected: Store each neighbor's wrap together with its coordinates. Central inversion has derivative `-I`, so the reflected neighbor's nonzero gradient must change sign. A translation-only example cannot reveal the omission.
- Evidence: src/quantity.h:36, src/quantity.c:1078-1091,2007-2015,3035-3044,3071-3080,3153-3154, src/quotient.c:609-630, src/sqcurve2.c:1451-1469
- Workaround: Use an explicit reflected copy to check forces before reducing the model by symmetry.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline with `central_symmetry` for the ordinary and the marked method
- Resolution: The wraps of all neighbors are stored since 7668f165 (task 30). The new common setup keeps this, and the case `curvatures` of scripts/symmetry-check.py tests marked and ordinary methods together in every group.
- Status: Verified | (89b52eff, [checks](validation/open-issues/strings/checks.txt))

### FIX-592: Combining marked and ordinary string curvature builds an inconsistent neighbor list

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static inspection only. Attach `sqcurve_string` and `sqcurve_string_marked` as active energies at the same valence-two corner. Mark both edges and insert the incoming one first. Compare with evaluating each method separately.
- Observed: The shared setup combines both flags. The ordinary block leaves `vcount = 3`. The marked block restarts its index at 1 but increments that count twice to 5. It then reads entries 3 and 4 even though the local marked-edge list only populated entries 1 and 2.
- Expected: Keep the two neighbor layouts consistent or prepare separate method data. With matching marked and ordinary pairs, each callback should get the same three valid vertices and retain its standalone energy and force.
- Evidence: src/quantity.c:155-158,1217-1228,1381-1411,1948-1967,3012-3045,3047-3081
- Workaround: Evaluate the two methods separately. Avoid requesting both layouts on the same vertex in one pass.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline: at a right angle the energy of both methods together is NaN, or the program ends with an access violation
- Resolution: One list for both: the ordinary pair has places 1 and 2, marked edges outside it follow. The ordinary methods use the new count `wings` of `struct qinfo`. Together with a star method, marks keep their bits for `parameter_2`.
- Status: Verified | (89b52eff, [checks](validation/open-issues/strings/checks.txt))

### FIX-593: A straight string can generate a nonfinite curvature force for power 1.5

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use `parameter_1 1.5` on a straight two-edge chain with unit segments, incoming edge first. Compare `sqcurve_string` and the version with both edges marked.
- Observed: The scalar returns zero. The gradient sets `hh` and energy to zero but continues to `pow(hh,power/2-1)`, which is `pow(0,-0.25)`. The remaining angle derivative is zero and multiplication can produce NaN.
- Expected: For powers strictly between 1 and 2 the energy near zero turn scales as `abs(turn)^power`, with derivative zero at straightness. Handle the zero limit separately and distinguish the nondifferentiable power-1 case.
- Evidence: doc/quants.htm:768-775,844-849, src/sqcurve2.c:1121-1135,1170-1198,1439-1468
- Workaround: Use power 2 if compatible with the model, or exclude exactly straight vertices from this fractional-power evaluation.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline for both methods: energy 0, all forces NaN
- Resolution: A straight corner returns zero energy and zero force before the power is taken. For power 1, which has no derivative there, zero is the value by symmetry.
- Status: Verified | (89b52eff, [checks](validation/open-issues/strings/checks.txt))

### FIX-594: `sqcurve2_string` accepts a spatial string despite using a planar derivative

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static inspection only. Trace initialization and the gradient loop for a three-coordinate linear string corner with two nonparallel unit edges.
- Observed: The initializer checks only model order. The scalar uses the xy determinant, while the derivative loop runs to `SDIM` and uses `side[1-k][1-i]`. At coordinate index 2 this is not a valid planar component.
- Expected: Enforce the documented ambient dimension 2 before evaluation. Retain the intrinsic-curvature calculation on a planar right angle and give a clear diagnostic for spatial strings.
- Evidence: doc/quants.htm:791-806, src/sqcurve2.c:1596-1623,1643-1657,1683-1705
- Workaround: Use this signed-curvature method only in two coordinates. For unsigned spatial bending consider `sqcurve_string`.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline: a right angle with sides 1 has energy 1 in the xy plane, 0 in the xz plane and 0.2304 when tilted, so the value depends on the axes
- Resolution: The signed curvature has no meaning in space, so the method refuses every space dimension except 2 (ERROR 5915) at loading. The manual names `sqcurve_string` for the other dimensions, and the model editor reports the limit.
- Status: Verified | (1eaec2c2, [checks](validation/open-issues/strings/checks.txt))

### FIX-595: The manual gives obsolete energies for three string curvature methods

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static inspection only. Compare a unit right-angle corner at power 2 with the formulas for `sqcurve_string`, `sqcurve_string_marked` and `sqcurve3_string`. Supply the same two distinct neighbors to each.
- Observed: The first two formulas give 2, and the third gives 4. All three implementations give `7/3` because they use an additional quadratic term in `a = 1-cos(t)`. The third also averages reciprocal lengths.
- Expected: Document `(2*a+a^2/3)/L` for the ordinary and marked versions, with `L=(s1+s2)/2`, and `(2*a+a^2/3)*(1/s1+1/s2)/2` for the third. Include unequal lengths to distinguish the weights.
- Evidence: doc/quants.htm:763-775,814-825,834-849, src/sqcurve2.c:1124-1135,1377-1388,1767-1778
- Workaround: Use the implemented expressions for numerical reference values.
- Session: Codex static review, 2026-12-30
- Triage: confirmed with numbers: a right angle with sides 1 gives 7/3 for the three methods; the manual gave 2, 2 and 4
- Resolution: The manual has the formulas as coded, also for other powers, and no longer names an intrinsic curvature for `sqcurve3_string`. `curvature-check.py` compares the formulas with the engine at 8 angles and 4 pairs of lengths.
- Status: Verified | (1eaec2c2, [checks](validation/open-issues/strings/checks.txt))

### FIX-596: The `sqcurve2_string` example declares an unused attribute and omits the length weight

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static inspection only. Read the example declaration and follow the intrinsic-curvature lookup. Compare a right angle with both lengths 2 and no global `h_zero`.
- Observed: The example declares `intrinsic_curvature`, while the lookup reads `h_zero` only. The formula also stops at the squared residual. With the default zero offset the stated formula gives `1/4`, while the callback weights it by 2 and returns `1/2`.
- Expected: Use `define vertex attribute h_zero real` and describe `L*(sin(t)/L-h_zero)^2` with signed turning convention and `L=(s1+s2)/2`. A nonzero attribute should change the result.
- Evidence: doc/quants.htm:791-811, src/sqcurve.c:34-60, src/sqcurve2.c:1620-1623,1647-1659,1691-1697
- Workaround: Use `h_zero` and multiply the squared residual by the mean adjacent length.
- Session: Codex static review, 2026-12-30
- Triage: confirmed: with the attribute `intrinsic_curvature` the example gives the same energy as without it
- Resolution: The example declares `h_zero`, and the formula has the length weight and the sign of the angle. `curvature-check.py` reads the example from the manual and runs it with the attribute and with a global `h_zero`.
- Status: Verified | (1eaec2c2, [checks](validation/open-issues/strings/checks.txt))

### FIX-597: The Hessian availability check accepts unsupported string curvature powers

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static inspection only. Compare the manual's power-3 `sqcurve_string` example with the Hessian preflight and actual callback. Also inspect the marked variant and a power-2 control.
- Observed: `quant_hessian_refusal` skips any method with a non-null, non-placeholder Hessian callback. Both string callbacks then reject powers other than 2 with errors 1763 and 1762, respectively. A valid interior corner suffices.
- Expected: Check the effective power, including the instance override and `curvature_power` fallback, before declaring the Hessian available. Qualify the manual's Hessian support and preserve power-2 behavior.
- Evidence: doc/quants.htm:772-788,848-855, src/solve.c:1353-1365, src/quantity.c:155-158,3757-3780, src/sqcurve.c:601-610, src/sqcurve2.c:1228-1236,1513-1521
- Workaround: Use first-order evolution for other powers.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline: `solve` stops with ERROR 1763 or 1762 for powers other than 2
- Resolution: `quant_hessian_refusal()` looks at the power in use (`parameter_1`, else the present `curvature_power`), so `solve` names the reason and takes gradient steps. Power 2 still takes Newton steps. The manual limits the Hessian to power 2.
- Status: Verified | (1eaec2c2, [checks](validation/open-issues/strings/checks.txt))

### FIX-598: `ddd_gamma_sq` discards periodic images for every method sharing its edge setup

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace a three-dimensional linear string across a unit x period. Place four successive vertices at x = `0.7, 0.9, 0.1, 0.3`, with a positive x wrap on the middle edge. Activate both `ddd_gamma_sq` and `edge_length` there.
- Observed: Initial setup places the head at 1.1. The `NEED_STRING_STAR` block replaces all four coordinates with their stored values and recomputes the central side as `-0.8`. The neighboring sides remain `+0.2`. The shared length callback therefore sees length `0.8` and the third derivative sees an artificial turn.
- Expected: Place the whole chain in a common image, composing the wrap of the central edge with that of the next edge. Length should remain `0.2` and the straight equally spaced chain should have zero third derivative up to roundoff.
- Evidence: src/quantity.c:47-48,319-320,1381-1412,3202-3214,3297-3319, src/method1.c:258-275, src/quantblk.c:78-79, src/method4.c:449-465, doc/quants.htm:2272-2283
- Workaround: Use explicitly unwrapped coordinates for local comparisons.
- Session: Codex static review, 2026-12-30
- Triage: reproduced: the chain of the entry had length 0.8 and third derivative value 320
- Resolution: All four points are in the image of the tail, and the wrap of the neighbor at the head is composed with that of the edge. The chain of the entry has length 0.2 and third derivative 0. The neighbors come after the wing vertices, so they no longer replace data of `dihedral_hooke` or `sq_torsion` on the same edge, and `string_gravity` no longer counts them as vertices of the edge.
- Status: Verified | (4a94d837, [checks](validation/open-issues/strings/checks.txt))

### FIX-599: The `ddd_gamma_sq` manual identifies the wrong element for local application

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static inspection only. Compare the element listed in the manual with the method registry and its four-point construction. Consider applying the method only to the middle segment of a chain.
- Observed: The manual lists a vertex method. The registry declares an edge method, and the callback weights the squared derivative by the central edge length. The global example hides the difference.
- Expected: Document edge attachment, the two adjacent segments and the central length weight. Show a local application to an interior edge.
- Evidence: doc/quants.htm:2272-2284, src/quantity.c:319-320,3297-3312, src/method4.c:438-465
- Workaround: Attach the quantity to the central edge or use the global declaration.
- Session: Codex static review, 2026-12-30
- Triage: confirmed by reading
- Resolution: The manual has the element edge, the four points, the formula with the middle length, the rule for the ends of an open curve, and an example with interior edges. It also has an entry for `sq_torsion`, which was missing.
- Status: Verified | (4a94d837, [checks](validation/open-issues/strings/checks.txt))

### FIX-600: `sq_torsion` measures its outgoing segment in a different periodic image from its head

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use a marked chain with central edge from `(0.9,0,0)` to `(0.1,0.1,0)` across a unit x period. Put the next vertex at `(0.2,0.1,0.1)` with no additional wrap and the previous vertex at `(0.9,-0.1,0)`.
- Observed: The central head is unwrapped to `(1.1,0.1,0)`. The marked neighbor at that end receives only its own edge wrap. Subtraction gives `(-0.9,0,0.1)` for the outgoing vector, which changes its cross product with the central tangent.
- Expected: Compose the central and adjacent wraps for the far neighbor. Its coordinate in the shared image is `(1.2,0.1,0.1)` and the vector is `(0.1,0,0.1)`. Compare the torsion energy with that of the explicit unwrapped chain.
- Evidence: src/quantity.c:321-322,3204-3214,3269-3285, src/knot2.c:397-414,457-493
- Workaround: Place the marked triple in one explicit image.
- Session: Codex static review, 2026-12-30
- Triage: reproduced; FIX-734 has the numbers
- Resolution: The same rule as for FIX-598 places the marked neighbors. 80 models with two curves and every direction of the edges agree with the unwrapped curve.
- Status: Verified | (4a94d837, [checks](validation/open-issues/strings/checks.txt))

### FIX-601: `sq_torsion` divides by zero for a right-angle twist with nonzero segment lengths

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use three consecutive oriented unit segments along x, y and z. Mark the chain and evaluate the method on the middle segment. Both osculating planes are well defined.
- Observed: The normalized triple product is 1 and the scalar energy is `pi^2/4`. The gradient differentiates `asin` using `1/sqrt(1-1)` even though the derivative of the normalized triple product vanishes there. This can introduce nonfinite force components.
- Expected: The principal-angle energy has a cusp at this configuration. Define a one-sided or explicit diagnostic policy before division. Compare both nearby twists and preserve their finite scalar values.
- Evidence: src/knot2.c:397-410,475-496,537-550
- Workaround: Avoid starting exactly at a right-angle twist when using this method for gradients.
- Session: Codex static review, 2026-12-30
- Triage: reproduced: forces NaN at a right angle; value and forces NaN with an edge in line with the middle one
- Resolution: The angle is `atan2(|Q-(P.Q)P|, |P.Q|)`, still from 0 to a right angle, so energies are the same. At exactly a right angle the value is pi^2/4 and the force is that of the side with the smaller twist. An edge in line with the middle one gives 0. The sum along a helix tends to the exact torsion with an error of second order.
- Status: Verified | (4a94d837, [checks](validation/open-issues/strings/checks.txt))

### FIX-602: `sq_torsion` accepts a mark from the wrong element type

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Compare the initializer with a scalar integer `sq_torsion_mark` declared on vertices only and with the intended declaration on edges.
- Observed: `find_extra` searches all element types. The initializer checks only a positive slot number, ignoring `eltype`, while edge setup reads that number as an edge integer. An unrelated edge attribute at the same index can determine the chosen neighbors.
- Expected: Resolve and validate the scalar integer mark on edges before selecting neighbors. Report a misplaced mark at initialization. This lookup is independent of the `h_zero` validation in FIX-277.
- Evidence: src/knot2.c:412-414,426-442, src/skeleton.c:1540-1554, src/quantity.c:3244-3250,3271-3277, src/sqcurve2.c:1328-1334
- Workaround: Declare `define edge attribute sq_torsion_mark integer` and avoid reusing the name on other element types.
- Session: Codex static review, 2026-12-30
- Triage: reproduced: the initializer accepts a mark on vertices or facets, or a real one; the edge setup then reads other data and gives ERROR 6589 or 6590
- Resolution: The mark is looked up on edges only. Without it there: ERROR 2184. A real or array attribute: ERROR 5916. The same name on two element types is refused by the datafile reader (ERROR 1067).
- Status: Verified | (4a94d837, [checks](validation/open-issues/strings/checks.txt))

### FIX-603: A dump loses `parameter_2` and changes which edges enter marked curvature

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Trace a `sqcurve_string_marked` instance with `parameter_2 1` at a junction with three nonzero `sqcurve_string_mark` values 1, 1 and 2. Compare the saved method specification with its input.
- Observed: The reader stores the second parameter and marks it present in `flags2`. `dump_method_specs` prints only the first parameter. Without the mask the reloaded callback selects all three edges and can report error 5798 instead of using the original pair.
- Expected: Preserve the second parameter on both named and inline instances. The selected pair and curvature should be unchanged on reload. Also check an unmasked instance retains its original behavior.
- Evidence: src/lexinit2.c:1000-1011, src/quantity.h:286-288, src/dump.c:959-983,2649-2658,2688-2695, src/sqcurve2.c:1355-1372,1412-1429
- Workaround: Restore `parameter_2` in the saved method specification before loading the file.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: `dump_method_specs()` writes `parameter_2`, also when it is 0. The baseline stops with error 5798 after the reload; named, inline, zero and absent parameters now keep their values.
- Status: Verified | (0eb75075, [checks](validation/open-issues/dump/checks.txt))

### FIX-604: A dump checks the wrong flag field for `calculate_in_3d`

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Trace a `star_sq_mean_curvature` method instance with `calculate_in_3d` on a linear film in four-dimensional space. Choose a vertex whose incident sides have nonzero fourth components.
- Observed: The reader sets `mi->flags2` and the curvature evaluator tests that field to select three coordinates. The writer tests `mi->flags` instead. With the low bit of that independent field clear the saved declaration loses the switch, so the restored dot products include coordinate four.
- Expected: Read the same flag field during serialization and evaluation. Compare saved specifications with the option on and off, then compare curvature on the same nonplanar star.
- Evidence: src/lexinit2.c:1012-1015, src/quantity.h:274-288, src/dump.c:959-968,2708-2716, src/sqcurve3.c:153,191-197
- Workaround: Check and restore `calculate_in_3d` in the saved instance before reload.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: `dump_method_specs()` reads `flags2`. On the four-dimensional star the baseline gives 0.887 instead of 0.816 after the reload; the values and declarations now agree with the option on and off.
- Status: Verified | (0eb75075, [checks](validation/open-issues/dump/checks.txt))

### FIX-605: `sq_torsion` ignores the second parameter when selecting marked edges

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace an instance with `parameter_2 1` at a junction where the central edge and intended continuation carry bit 1 and a branch carries only bit 2. Inspect selection before any dump.
- Observed: The initializer comment specifies bit selection. Edge setup counts every nonzero `sq_torsion_mark` and requires exactly one other marked edge at each endpoint. It rejects the branch with error 6589 or 6590 before the callback can filter it. The callback also tests only for nonzero marks.
- Expected: Select the two matching neighbors under the instance mask, or explicitly reject unsupported masks. Compare with an unmasked instance where both branches really are eligible. This failure occurs on the original declaration independently of FIX-603.
- Evidence: src/lexinit2.c:1006-1011, src/knot2.c:420-442,457-473, src/quantity.c:3238-3295, src/sqcurve2.c:1355-1368
- Workaround: Mark only one chain at a time and clear all other branch marks.
- Session: Codex static review, 2026-12-30
- Triage: reproduced
- Resolution: The setup lists all marked edges at both ends, and each instance takes the one that matches its `parameter_2`; 0 or none takes every mark. An edge that does not match itself has the value 0. More or less than one match at an end: ERROR 6589 or 6590, now with the right vertex. The manual describes the mask.
- Status: Verified | (4a94d837, [checks](validation/open-issues/strings/checks.txt))

### FIX-606: A runtime phase assignment bypasses the phase table's range check

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Compare the reader and the `set` command for a soap-film body assigned phase 3 with a phase file declaring a maximum of 2. Follow the corresponding string facet path.
- Observed: The datafile reader checks bounds and reports 1198 or 1168. Both command handlers cast and store the value directly, then request recalculation. The density routines use the stored label as a table index even though only rows and columns 0 through 2 exist.
- Expected: Validate the requested phase against the active table before changing the element. A rejected edit should preserve the old phase and tensions. Check that both 0 and the declared maximum remain valid.
- Evidence: src/lexinit.c:3372-3376,3807-3811, src/lexinit2.c:1968-1972, src/evalmore.c:1035-1043,1563-1571, src/command.c:47-59, src/utility.c:3655-3674
- Workaround: Keep phase assignments within the declared range and verify them before applying a batch.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: A phase assignment uses the checks and error numbers of the reader (1165, 1166, 1168 for facets, 1195, 1196, 1198 for bodies) as recoverable errors. The value is checked before it is cut to an integer, so 2.5 and -0.5 are refused. A refused value is not stored and the tensions follow the phases, also when a command had changed other elements first. ADDLOAD keeps the phases and refuses a smaller table (5902).
- Status: Verified | (444c0989, [checks](validation/open-issues/phases/checks.txt))

### FIX-607: A facet phase assignment without a phase slot can change the facet constraint count

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Inspect a soap-film facet with a level-set constraint and no phase file. Compare reading its `phase` attribute and setting it to zero with reading the constraint list.
- Observed: `F_PHASE_ATTR` resets to 0, the index of `F_CONSTR_LIST_ATTR`. After the constraint list expands, its data count is nonzero. The phase accessors treat that as evidence of a phase slot and read or write the first integer, which is the constraint count. The command path lacks the datafile's representation check.
- Expected: Require an active phase declaration on the proper element type before accessing the phase slot. An unsupported phase operation should leave every constraint membership intact. This example uses a value within the normal phase range.
- Evidence: src/storage.c:1121-1122,1151-1152, src/skeleton.h:200,462,526-528,605-609, src/skeleton.c:2122-2145, src/lexinit.c:3361-3367, src/evaltree.c:2251-2264, src/evalmore.c:1035-1042,1563-1570
- Workaround: Use facet phases only on strings with a phase file. Use body phases for soap films.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: Index 0 now means that there is no phase slot, for facets and for bodies, whose index 0 is the method list. Setting a phase without a phase file, or on the wrong element, is an error; reading gives 0. The slot is made after the top section, so `STRING` after `PHASEFILE` works too. The other unset indexes were checked and are tested before use.
- Status: Verified | (444c0989, [checks](validation/open-issues/phases/checks.txt))

### FIX-608: A missing phase count can inherit the previous file's phase range

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Compare a fresh load of a phase file with a nonnumeric first line and row `1 2 0.5` against a load after a valid file declaring two phases.
- Observed: The reader ignores the return from `fscanf` into global `phasemax`. Reset clears `phase_flag` but leaves the previous maximum. A failed conversion therefore leaves 0 in a fresh process or 2 in the second case. The same row fails the range check in one case and fits the table in the other.
- Expected: Require a valid count on the first line before creating the table. Report a missing or invalid header consistently, independently of the prior model.
- Evidence: doc/datafile.htm:1019-1027, src/variable.c:760-763, src/lexinit.c:397,1056-1065, src/lexinit2.c:1968-1997
- Workaround: Put a valid integer count on the first line of every phase file.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The first line must give a count from 0 to 10000, otherwise error 5901 and no table, whatever was loaded before. A row outside the table is refused and no longer written.
- Status: Verified | (444c0989, [checks](validation/open-issues/phases/checks.txt))

### FIX-609: The `FLOAT128` phase reader treats comments as tension records

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Compare the double and `FLOAT128` branches for a file with header `2`, row `0 1 2.5` and comment `note 1 9`.
- Observed: The double branch requires three successful conversions. The `FLOAT128` branch splits on whitespace and uses `atoi` on `note`, yielding 0. It stores 9 for both `(0,1)` and `(1,0)`, replacing the explicit tension 2.5.
- Expected: Ignore lines that do not start with a numeric phase pair, as documented. Both precision modes should keep tension 2.5 for this pair and the default 1 for unspecified pairs.
- Evidence: doc/datafile.htm:1021-1027, src/lexinit2.c:1970-1997
- Workaround: Remove comment lines from phase files used by the `FLOAT128` build.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on a FLOAT128 build of the old sources
- Resolution: The `FLOAT128` branch reads two integers and a tension in full precision, and skips other lines. Checked with a full `FLOAT128` build in WSL.
- Status: Verified | (444c0989, [checks](validation/open-issues/phases/checks.txt))

### FIX-610: Phase-based film edge popping depends on the orientation of the coordinate axes

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace an eligible wedge on a free edge with four incident films. Use unit tensions, adjacent unit normals `(0,1,0)` and `(0,0,1)` and proposed interface tension 1. Compare the same wedge after rotating the first normal to positive x.
- Observed: `pop_one_edge` repeats the x component for every coordinate and sums the signed component without squaring it. The resulting score before subtracting interface tension is 0 in the first frame and `sqrt(3)` in the rotated frame. A negative x sum also reaches `sqrt`.
- Expected: The magnitude of the vector sum is `sqrt(2)` in both frames. Use all components and a squared norm, as the analogous string calculation does. The preferred physical split should survive rigid rotation.
- Evidence: src/popfilm.c:216-237,315-353, src/verpopst.c:670-692
- Workaround: Do not use the phase-based split ranking as a rotation-invariant stability test.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The score of a wedge with phases is now the length of the whole force of its two facets on the edge, less the tension of the proposed interface. Equal wedges are taken in ring order: one must be better by more than 1e-10, because roundoff chose between them in turned frames, also without phases. The limit for error 1299 has the same tolerance. If no split pays with these tensions, error 1299 still ends the command, as before. On the baseline three of four films with phases stopped with error 1299 in every frame, and two equal wedges popped another way in both oblique frames.
- Status: Verified | (048dbf65, [checks](validation/open-issues/popping/checks.txt))

### FIX-611: Film edge popping can repeatedly inspect one incompatible wedge and miss all eligible pairs

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static inspection only. Consider a 3D edge with four unconstrained facets and one fixed facet. Anchor the facet ring at the free facet immediately before the fixed one. Compare the same cyclic ring starting at a free-free pair.
- Observed: The initial count admits the edge because four facets have full freedom. In the wedge scan `next_fdegfree < 3` triggers `continue` before `fe = next_fe`. The counter advances while the facet pointer stays put. The scan can finish with `maxcos = -2` and raise error 1299 despite other eligible wedges.
- Expected: Advance the facet pointer and matching normal for every wedge, including rejected ones. Each candidate should be considered once, regardless of the ring's starting link. Check a ring with no eligible pairs separately.
- Evidence: src/popfilm.c:155-177,216-232,271-313,356-367
- Workaround: None established. Inspect the candidate pairs independently before treating error 1299 as proof that no split exists.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The scan goes on to the next wedge, with its normal, also from one that does not fit. The two copies of the boundary and constraint test are one function, `same_walls()`. Tested with a facet that is fixed or on a wall at each of the five places in the ring: the narrow free wedge comes off each time. On the baseline 7 of these 10 took another wedge or stopped with error 1299. A ring without two free facets side by side still gives error 1299 and is not changed.
- Status: Verified | (048dbf65, [checks](validation/open-issues/popping/checks.txt))

### FIX-612: `pop_disjoin` can move a split vertex in the direction of an unrelated earlier pop

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Compare the same four-facet edge as the first pop and after a separate ordinary wedge split. Give opposite sectors A and C the same valid body and allow the selected wedge to split at a free end.
- Observed: Finding the matching bodies selects B immediately and bypasses the only assignment to the global `new_displacement`. Before checking whether to create a septum, `versplit()` adds 0.01 times this vector to the duplicate's coordinates. Static storage starts at zero and retains the previous wedge direction on later calls.
- Expected: Use a displacement determined entirely by the current disjoin, including an explicit zero if the new vertices should initially coincide. Reversing the order of independent operations should preserve the coordinates.
- Evidence: src/popfilm.c:189,247-275,346-359,409-422,571,615-621,857-890, doc/toggle.htm:773-787
- Workaround: Process a disjoin in a fresh session before any ordinary edge pop.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: A disjoin sets the displacement to zero, so its new vertices start at the old ones, as they did for the first pop of a process. On the baseline an earlier pop, also in a model loaded before, moved them by 0.019 for an edge of length 1.
- Status: Verified | (048dbf65, [checks](validation/open-issues/popping/checks.txt))

### FIX-613: The final film wedge check compares one facet with itself on a disjoin

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Take four facets A, B, C, D in ring order. Give A and C the same valid front body, A alone a `NONWALL` constraint and B no constraint. Enable `pop_disjoin` on the common free edge.
- Observed: All four facets retain full freedom. The body match chooses B without the normal pair test. The final check takes `get_next_edge` within B, so both facet IDs name B and A's constraint goes unseen. The constraint branch also uses the edge map accessor on facet IDs. The split actually pairs B with A.
- Expected: Check the key facet and its previous facet around the shared edge using their facet maps. Reject mismatched pairs before changing topology and accept an otherwise identical compatible pair.
- Evidence: src/popfilm.c:155-177,216-232,247-275,369-393,445-452,592-604, src/inline.h:74-88, src/skeleton.h:523-528
- Workaround: Check the two intended facets' constraints before enabling `pop_disjoin`.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The last check before a pop compares the key facet with the previous facet around the edge, the two that are paired, through the facet constraint table. A mismatched pair of a disjoin is refused and the mesh is unchanged; four facets with the same constraint still part.
- Status: Verified | (84eb14bd, [checks](validation/open-issues/popping/checks.txt))

### FIX-614: A propagating film pop can detach a wedge from a fixed vertex

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Trace a free edge common to four triangles with a unique acute wedge. Fix only its head vertex. Let the two wing edges at that end be free, each with a single facet.
- Observed: The fixed-head guard in `try_prop()` is commented out. The two wing tests allow a split without propagation. `dup_vertex()` copies the fixed attribute, `versplit()` displaces that copy and redirects incident edges to it. The original vertex remains fixed while part of the film acquires a second fixed endpoint at a different position.
- Expected: Honor the stated fixed-vertex restriction. Keep the incident wedge attached at the fixed end and allow an eligible split at the free end.
- Evidence: src/popfilm.c:122-145,216-237,409-422,445-495,525-537,555-576,592-621,673-694, src/skeleton.c:506-519, src/evaltree.c:1164-1175
- Workaround: Exclude edges touching fixed vertices from targeted film pops.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: `try_prop()` stops at a vertex that is fixed or pinned by its constraints, and the free end still splits; with both ends held the edge is refined and parts in the middle. The guard was already commented out in the 2.30c import, with no reason given. Restored as it stood it would refuse every split on a fixed wire, and since refining a fixed edge gives fixed vertices the retry would not end. So a fixed edge is an exception: the wedge comes off with free vertices, where the baseline made fixed copies off the wire, and the wire stays. A two-facet edge that cannot part is left alone; on the baseline that retry did not end.
- Status: Verified | (682881bb, [checks](validation/open-issues/popping/checks.txt))

### FIX-615: Enabling `autopop` on a soap film credits edge pops to the vertex counter

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static inspection only. Compare `autopop on` and `O` from identical soap films with reset counts and an eligible four-facet edge. Trace the immediate pass on enabling the toggle.
- Observed: Both calls use `edgepop_film()`. The toggle puts the return value in `web.vertex_pop_count` and prints a vertex count. The datafile initialization path also labels this pass as vertices. `O` and targeted edge pops account for these operations as edges.
- Expected: Label the film pass as edges and update the corresponding counter. Preserve the vertex count for the string pass.
- Evidence: src/evalmore.c:3037-3052,5547-5551, src/lexinit.c:1811-1819, src/popfilm.c:63-79, src/command.c:581-599, src/evaltree.c:1164-1187, doc/syntax.htm:1036-1044,1524-1530
- Workaround: Use `O` to collect explicit film edge counts before enabling automatic popping.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: Each pass now counts what it pops in the counter of its element, in one function: `o`, `O`, `pop`, `autopop on`, the start of a datafile with `autopop` and the iterations. `autopop` on a film prints "Number of edges popped". After iterations with autopop the counters hold the sum of the command, and its end prints that sum, as the manual says; the baseline counted neither there.
- Status: Verified | (f0af59ff, [checks](validation/open-issues/popping/checks.txt))

### FIX-616: Lowercase `o` prints an edge count that never reaches `edge_pop_count`

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: application
- Origin: existing
- Tried: Static inspection only. Start with reset counts and trace a soap-film `o` with a positive edge pass. Compare the printed edge count with `edge_pop_count` and the sum `pop_count` in the same command.
- Observed: `popfilm()` marks the edge count reported and prints a local value, then overwrites it with the vertex result. The command only stores that vertex result. It can also clear the edge count based on the vertex reporting bit. The two counter expressions therefore lose the edge contribution even though it was printed.
- Expected: Publish each pass to its own counter and use the matching reporting bit. Check an edge-only pass and a pass with both kinds of change.
- Evidence: src/popfilm.c:38-51,63-79, src/command.c:602-617, src/evalmore.c:5547-5551, doc/syntax.htm:1036-1044,1300-1302,1524-1530
- Workaround: Record the printed edge subtotal or use `O` separately for the edge pass.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The film `o` adds each pass to its own counter and prints the counter, also after a `pop` or `O` in the same command. An `o` that pops only edges now recalculates; the baseline showed the energy from before the pop (2 against 2.00115 for four films).
- Status: Verified | (f0af59ff, [checks](validation/open-issues/popping/checks.txt))

### FIX-617: An ended film split still looks up an edge from the null facetedge

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static inspection only. Trace a successful forward split on two free single-facet wings with verbose output enabled. Follow the returned key through the diagnostic and the next loop test.
- Observed: A split without propagation returns success and sets the key to `NULLFACETEDGE`. The verbose message resolves this key as an edge to be visited. The next `try_prop()` also reads the edge before checking validity. In the ordinary indexed layout the sentinel has offset zero, so the message can name an unrelated edge from slot zero.
- Expected: Stop traversal when there is no successor. Count the completed split, check validity before any lookup and print a propagation target only for a real successor.
- Evidence: src/popfilm.c:409-428,461-472,488-495,525-537,555-576, src/inline.h:41-54, src/storage.c:45, src/storage.h:149-155,224
- Workaround: Ignore any final propagation target printed after a terminal split. Disabling verbose output avoids only the diagnostic lookup.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: `try_prop()` tests the key before it reads an edge from it, and both verbose messages name an edge only when there is a next one. The backward message named the starting edge; it names the next edge now. On the baseline a pop with free ends printed "Propagating pop to edge 1" twice.
- Status: Verified | (1820924c, [checks](validation/open-issues/popping/checks.txt))

### FIX-618: A film split can put a facet constraint into the shared empty constraint list

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Give all four facets around a free edge the same single `NONWALL` constraint. Leave all edges and vertices unconstrained so the edge constraint attribute has zero entries. Trace a successful split at an open end.
- Observed: The facets retain three degrees of freedom and have matching maps. When `versplit()` copies the facet map onto the released edge, `get_e_constraint_map()` returns the shared `nullcon` fallback. Writing the constraint number and count there changes the empty list seen by unrelated elements whose map storage is also absent.
- Expected: Allocate edge constraint storage before transferring a nonempty facet map. Verify that only the intended edges gain the constraint and that the default map stays empty.
- Evidence: src/popfilm.c:155-177,290-310,381-393,621-651,653-671, src/storage.c:1113-1122, src/skeleton.h:518-528, src/skeleton.c:1568,1972-1997
- Workaround: Avoid film edge pops with facet-only constraints until the map transfer is corrected.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: Confirmed on the baseline in a debugger: after the pop `nullcon` holds {1, 4}; now it stays {0, 0}. `release_edge()` makes room for the list before it copies the facet constraints, also when the facets have more constraints than edges have room for. The other writers of constraint lists (`set_*_constraint_map()`, `drop_*_constraint()`, the hit status functions, `restore_surface()` in solve.c) allocate first or return when there is no storage, and `clear_v_conmap()` writes only zeros.
- Status: Verified | (1820924c, [checks](validation/open-issues/popping/checks.txt))

### FIX-619: Pulling a film edge off a wall can leave the wall's energy method on the released edge

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. In quantities mode take an edge shared by four free facets, with a level-set constraint carrying a nonzero line energy only on that edge. Trace a wedge split and compare the released edge with the duplicate left on the wall.
- Observed: The duplication preserves the energy method. `versplit()` then replaces the original's constraint map with the empty facet map and clears `CONSTRAINT` directly. This skips removal of the associated method. The local quantity loop evaluates attached methods without testing membership in the original wall.
- Expected: Keep the wall contribution only on the edge that retains the constraint. Compare the active method lists and energy with a fresh model of the same final geometry.
- Evidence: src/popfilm.c:632-671,829-846, src/skeleton.c:578-591,1997-2009,2037-2096, src/quantity.c:1589-1608, src/trirevis.c:2956-2967
- Workaround: Avoid popping edges carrying constraint energy in quantities mode. Inspect method assignments after any manual reconstruction.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: A released edge drops the constraints and the boundary together with their energy and content, then takes the constraints of its facets with theirs. The content integrals of all edges at the split follow the new facets. On the baseline the energy after the pop was 12.50 against 5.50 in a fresh load of the dump; on a boundary the energy also stayed without quantities (11 against 5).
- Status: Verified | (f0af59ff, [checks](validation/open-issues/popping/checks.txt))

### FIX-620: A wall split measures vertex freedom using constraints on an unrelated edge

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Consider a vertex pinned by three independent bilateral constraints in three dimensions. In the indexed layout give the edge at the same storage offset just one constraint. Trace the endpoint test in `two_split()`.
- Observed: `vertex_degfree()` passes a vertex ID to `get_e_constraint_map()`. In the indexed layout this selects the edge table and edge attribute offset. The example returns two free directions for a fully constrained vertex, so the zero-freedom stop can be missed.
- Expected: Use the vertex map for endpoint tests. Changing the constraint set of an unrelated edge or reordering edges should leave the endpoint decision unchanged.
- Evidence: src/popfilm.c:89-112,934-942,990-998, src/skeleton.h:446-447,520-525, src/storage.h:149-154
- Workaround: Mark a fully pinned endpoint explicitly fixed for the `two_split()` freedom test. Other split paths require separate checks.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: `vertex_degfree()` reads the vertex constraint table. An end pinned by three constraints keeps both films and the other end parts.
- Status: Verified | (abf68be6, [checks](validation/open-issues/popping/checks.txt))

### FIX-621: A two-facet Y pull-out builds its new triangle with a missing edge

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Trace an isolated pair of free triangles meeting at an acute angle on a wall edge with two degrees of freedom. Use free single-facet outer edges and endpoints eligible to split. The positive normal dot product sends `two_split()` back to the Y pull-out.
- Observed: On a two-facet ring the previous facet twice is the starting facetedge. The duplication guard skips creation of `new_a`, leaving it zero. The septum branch still passes `new_a` to `new_facetedge()` and `set_edge_fe()`. The new triangle lacks a valid third edge and the indexed setter can overwrite the anchor of edge slot zero.
- Expected: Create the wall-side edge for this case or decline the split before mutation. Check that all three sides of the new facet have valid IDs, reciprocal links and consistent endpoints.
- Evidence: src/popfilm.c:403-412,488-495,525-537,571,600-604,632-638,714-740,783-804,1050-1063, src/skeleton.c:730-752, src/inline.h:171-178, src/storage.h:149-154
- Workaround: Exclude two-facet wall edges with acute wedges from edge popping.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The new edge on the wall is made whenever a septum is, and two films less than 90 degrees apart come off a wall, a wire or a line as a Y, along all such edges in the run. The baseline did not end or gave a broken mesh. Wider pairs part along the wall as before, and stay on a wire. The bodies of the septum come from the wedge facets, so they are also right beside a wall with three films; the baseline took a body from across the wall. The new vertices keep the wall constraint (FIX-708).
- Status: Verified | (1820924c, [checks](validation/open-issues/popping/checks.txt))

### FIX-622: The wall split chain merge places the starting edge at the wrong end

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Trace the list assembly in `two_split()` for head list `[K,H]` and tail list `[inverse(K),T]`. Follow the resulting three entries into the angle and split loops.
- Observed: The shift by one first leaves `[K,K,H]`. The backward copy writes `inverse(T)` at index 1, producing `[K,inverse(T),H]`. The two outer neighbors now occur consecutively even though only K connects them. The reconnection loop treats the first and last entries as the endpoints of the chain.
- Expected: Build a contiguous oriented chain `[inverse(T),K,H]` for the two-by-two case. Check longer unequal chains and require every edge once in traversal order.
- Evidence: src/popfilm.c:927-936,983-993,1038-1073,1090-1126
- Workaround: Avoid automatic splitting across a run of consecutive two-facet wall edges.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The two lists are joined in order along the wall, all edges part before the vertices do, and the lists grow as needed (they held 10 edges). A closed contact line, which overran the list on the baseline, parts all round.
- Status: Verified | (1820924c, [checks](validation/open-issues/popping/checks.txt))

### FIX-623: A single collapsed segment gives nonfinite string curvature at ordinary power two

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use three distinct vertex IDs at `(0,0)`, `(0,0)` and `(1,0)` with the incoming edge first. Trace the center value and gradient at power 2. Mark both edges for the marked variant.
- Observed: `sqcurve_string` and `sqcurve_string_marked` normalize a zero dot product by the zero length. `sqcurve2_string` does the same with the planar cross product. The mean length is 0.5, so its zero test misses the degeneracy. The nonpositive comparisons also fail to reject a NaN. This occurs before any fractional-power issue and outside the ordinary edge-length derivatives.
- Expected: Handle either zero length before normalization in the value and derivative paths. Compare the explicit per-length check in `sqcurve3_string` and check both orders of the collapsed side.
- Evidence: src/sqcurve2.c:1119-1135,1166-1197,1238-1253,1377-1388,1435-1456,1641-1659,1681-1705,1765-1770
- Workaround: Remove zero-length segments before evaluating string curvature.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline for the three methods: energy and forces NaN
- Resolution: A corner next to a side of length zero has no angle and counts as zero in the value, force and Hessian, as in `sqcurve3_string`. The manual says so.
- Status: Verified | (89b52eff, [checks](validation/open-issues/strings/checks.txt))

### FIX-624: A wall split checks the wing at the opposite endpoint before duplicating a vertex

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Trace one two-facet wall edge K with a wide wedge, two movable endpoints and single-facet outer edges. On the selected triangle fix just the outer edge at K's tail and leave its head wing free.
- Observed: The head pass checks K's head vertex, then takes `inverse_id(get_next_edge(inverse_id(K)))`, which is K's previous edge at the tail. The fixed tail wing clears `headsplitflag`. The reverse pass uses the free head wing to allow the tail split. Reconnection then duplicates the tail and redirects the fixed wing while the free head remains unsplit.
- Expected: Inspect each vertex and the wing incident at that same endpoint. A single-edge test should protect the fixed wing under both orientations, independent of chain assembly.
- Evidence: src/popfilm.c:122-145,927-964,983-1018,1040-1063,1090-1126, src/inline.h:67-79,192-208
- Workaround: Avoid splitting a two-facet wall edge when only one end can be separated.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: Both walks of `two_split()` turn around the vertex they test, so the outer edge at that end decides. An edge with two facets that cannot move also stops the split at its end. The order of longer chains is still wrong (FIX-622).
- Status: Verified | (29b642b3, [checks](validation/open-issues/popping/checks.txt))

### FIX-625: Targeted vertex popping can delete a live interior Lagrange control point

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Take a free cubic soap-film triangle and trace `pop vertices where mid_facet` on its interior point. Inspect the owning facet's control-point list after the bare-vertex branch.
- Observed: Interior points have a facet link and no edge link. The vertex loop includes them. `pop_given_vertex()` equates a missing edge with isolation and frees the point before checking facet ownership. The facet still lists the discarded vertex ID.
- Expected: Keep control points owned by a facet. Restrict bare-vertex deletion to genuinely isolated vertices and check that all ten cubic triangle control points remain allocated.
- Evidence: src/yexparse.c:1043-1053, src/evaltree.c:1177-1187,3012-3033, src/model.c:348-358, src/skeleton.c:475-493, src/skeleton.h:137-144,534-537, src/popfilm.c:1272-1284, src/storage.c:568-595,605-614, doc/elements.htm:617-624
- Workaround: Exclude `mid_facet` vertices from pop selections. Prefer targeted pops on linear meshes.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: On the baseline a cubic film of two triangles went from 16 to 14 vertices and its dump did not load. `pop` refuses the simplex model (ERROR 2432), so only films were affected. `pop_given_vertex()` leaves a point alone that a facet lists. A vertex on nothing is still dissolved.
- Status: Verified | (40eabcf8, [checks](validation/open-issues/lagrange/checks.txt))

### FIX-626: Popping vertices with only bare edges retains a full facet work list per vertex

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static inspection only. Consider one `pop vertices` selection covering many unconstrained wire vertices in a soap-film model that also has F triangles. Each selected vertex has an incident edge and no incident facet.
- Observed: The vertex passes the isolated-vertex test. `pop_given_vertex()` allocates space for `3*F` records before looking up the first facet. When none exists the early return skips `temp_free`. For N such vertices the command can retain `3*F*N` records until temporary cleanup at the next prompt.
- Expected: Check for a facet before allocating or free the work list on this return. Peak temporary space for the selection should not grow by a full mesh list for each skipped vertex.
- Evidence: src/evaltree.c:1177-1187,3012-3033, src/popfilm.c:1272-1299,1351-1353, src/utility.c:4049-4063,4092-4105,4123-4133, src/tmain.c:841-850
- Workaround: Restrict the selection to vertices incident to facets.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: The facet is looked up before the list is made. Popping 3000 vertices of bare edges beside 16384 facets took 155 MB on the baseline and 4 MB now, as much as without the pop.
- Status: Verified | (f0af59ff, [checks](validation/open-issues/popping/checks.txt))

### FIX-627: Increasing simplex order can lose a level-set constraint shared by all contributing corners

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Take a linear simplex triangle with two endpoints on the same nonglobal unit sphere constraint and no constraint on the facet. Use orthogonal unit vectors for those endpoints. Trace `lagrange 2` at their midpoint.
- Observed: The new point starts with the parent facet's empty constraint map. For each contributing corner the converter intersects that empty map with the corner map and adds the empty result. The projected-point branch is skipped. The midpoint stays at radius `sqrt(1/2)` and has no sphere assignment. The same initialization occurs in the edge pass.
- Expected: Determine common constraints from the contributing corners and preserve any parent constraints. Project the shared midpoint to radius 1. Check that a constraint belonging to only one endpoint is excluded.
- Evidence: src/model.c:123-145,252-253,2294-2342,2393-2424, src/storage.c:499-520, src/skeleton.c:475-493,1588-1597,1805-1828
- Workaround: Explicitly assign and project the intended common constraints on new control points after a change of order.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline
- Resolution: On the baseline no new point had a constraint of its corners. Now a new point gets the constraints that all contributing corners have, and those of every facet and edge it is on. It is projected once, when all are known. The edge pass could not run at all (ERROR 1369, facets half converted), and a second change to a higher order overran the quantity work space; both are mended.
- Status: Verified | (40eabcf8, [checks](validation/open-issues/lagrange/checks.txt))

### FIX-628: The first simplex facet visited can decide whether a shared control point is fixed

- Date: 2026-12-30
- Build: main at 85ecd5f9 (source only)
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: Static inspection only. Compare quadratic conversion of two linear simplex triangles sharing a side. Fix one facet and the two shared corners. Leave the other facet free. Exchange the two facets' traversal order.
- Observed: The first facet creates the midpoint and `new_element()` inherits its `FIXED` bit. The local `fixed` variable starts at zero and is assigned zero again for fixed corners. A later facet that finds the existing midpoint skips the attribute logic. Visiting the free facet first can therefore leave a movable point on the fixed facet.
- Expected: Resolve shared control-point restrictions consistently across incident facets. Preserve the fixed side in either order, and check a fully free pair as a control.
- Evidence: src/model.c:2155-2201,2294-2342,2393-2424, src/skeleton.c:475-493, src/storage.c:499-507
- Workaround: Inspect and explicitly fix control points on fixed simplex facets after changing order.
- Session: Codex static review, 2026-12-30
- Triage: reproduced on the baseline in both facet orders
- Resolution: A shared point is fixed if one of its facets or edges is, or if all contributing corners are. The second rule is that of refining ("common attributes", doc/model.htm); the old code had it, but always assigned 0.
- Status: Verified | (40eabcf8, [checks](validation/open-issues/lagrange/checks.txt))

### FIX-629: The method catalog and the g_symmetric check do not follow the engine speed work

- Date: 2026-12-30
- Build: branch claude/learn, Learn Task 70; the build of 65b38a1c, before Learn, fails the same way
- Kind: broken
- Class: stale-expectation
- Origin: existing
- Tried: routes ide-port-quantity-methods and ide-port-element-flags, on both builds.
- Observed: `python gui/authoring/generate_method_catalog.py --check` says that methodcatalog.inc is out of date with src/quantity.c. The first difference is gap_energy, whose Hessian entry differs. The probe of g_symmetric says "engine DIFFERENT"; its note says that the (x,y,z)/3 form sums to 1 - 1.1e-16.
- Expected: the catalog is made again when quantity.c changes, and the probe accepts the present result or explains it.
- Workaround: none.
- Session: Claude Code, 2026-12-30 (Learn Task 70)
- Triage: reproduced on both builds. The causes were not examined; the engine speed work of 2026-12-27 is likely.
- Status: Verified | (02d1b6cd, [checks](validation/open-issues/tools/checks.txt))

### FIX-630: sketch-tools: the curvature command is not available at QT_SCALE_FACTOR 2

- Date: 2026-12-30
- Build: branch claude/learn, Learn Task 70; the build of 65b38a1c, before Learn, fails the same way
- Kind: broken
- Class: application
- Origin: unknown
- Tried: route sketch-tools on both builds; the screen is at 150%.
- Observed: the child run at QT_SCALE_FACTOR 2 fails "curvature constraint available before selecting geometry with guidance". The runs at 1 and 1.5 pass.
- Expected: the command is available with nothing selected and says what to select, at every scale.
- Workaround: none.
- Session: Claude Code, 2026-12-30 (Learn Task 70)
- Triage: reproduced three times on the Learn build and once on the older one. Cause not examined; at this scale the ribbon may fold the group.
- Resolution: test fault: the ribbon is compact at this scale and the command is in the CONSTRAINTS menu, which now shows its guidance.
- Status: Verified | (590875ed, [checks](validation/open-issues/panels/checks.txt))

### FIX-631: channel-physics: circle-20-add1 reaches its step limit before it converges

- Date: 2026-12-30
- Build: branch claude/learn, Learn Task 70; the build of 65b38a1c, before Learn, fails the same way
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: route channel-physics with EVOLVER_CC_GROUP=circle-20-add1, on both builds, with 8 threads and with one.
- Observed: "circle-solve-t20-add1 convergence before cap" fails; the solve ends at 4000 steps. All 6195 printed lines are equal in the three runs.
- Expected: the solve converges before the limit. An older note has 1561 steps for this model in the CLI.
- Evidence: [Learn final checks](validation/learn/final.txt)
- Workaround: none
- Session: Claude Code, 2026-12-30 (Learn Task 70)
- Triage: earlier full runs were cut off in this group, so it is not known when it began. The engine speed work of 2026-12-27 was not tested as a cause.
- Status: Verified | (c4f1a4e1, [checks](validation/open-issues/design/checks.txt))

### FIX-632: A linear edge interpolates vertex attributes from the opposite end

- Date: 2026-12-30
- Build: main at 3badb752 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace `edge_scalar_integral` with `scalar_integrand: x*tracer` on a linear edge from (0,0,0) to (1,0,0). Assign the real vertex attribute `tracer` values 0 and 1 respectively. Use `INTEGRAL_ORDER_1D 3`.
- Observed: At quadrature abscissa t the coordinate weights are (1-t,t). The order-one Lagrange table stores (t,1-t), which `interp_edge_attribute()` applies to the same tail and head in storage order. The formula therefore integrates `t*(1-t)` and gives `1/6`.
- Expected: Interpolate coordinates and attributes at the same physical point. Here `tracer` should equal x, giving `1/3`. A constant tracer of 1 should still give `1/2`. Keep the separate quadratic ordering intact.
- Evidence: src/method1.c:517-532, src/quantity.c:3200-3205,3314-3320,3720-3732, src/evaltree.c:2593-2597, src/storage.c:1681-1701, src/inline.h:192-208, src/model.c:993-1006,1853-1869,1937-1946,2040-2069
- Workaround: For this coordinate-defined tracer use `x^2` directly.
- Session: Codex static review, 2026-12-30
- Triage: reproduced
- Status: Verified | (693ba8b3, [checks](validation/open-issues/integrals/checks.txt))

### FIX-633: Negative edge orientation reverses the length gradient in `edge_general_integral`

- Date: 2026-12-30
- Build: main at 3badb752 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Trace the manual's `sqrt(x4^2 + x5^2 + x6^2)` on a linear edge from (0,0,0) to (1,0,0) with `orientation -1`. Isolate this method's contribution.
- Observed: The integrand sees the negated tangent, so length stays 1 and the derivative with respect to the supplied tangent is (-1,0,0). The gradient assembly omits the orientation factor when differentiating that tangent. It gives tail and head x derivatives (+1,-1). Both Hessian implementations also omit the factor on mixed position and tangent terms.
- Expected: The endpoint derivatives of length are (-1,+1) in either orientation. Apply the sign once per tangent derivative, including in the Lagrange callbacks. Check mixed terms with `x1*x4`, whose head x second derivative is -1 for this orientation.
- Evidence: doc/quants.htm:532-550, src/lexinit.c:2703-2711, src/model.c:1002-1006, src/stringl.c:557-573,589-605,624-648,689-706,725-749
- Workaround: Use `edge_length` for ordinary arclength.
- Session: Codex static review, 2026-12-30
- Triage: reproduced
- Status: Verified | (693ba8b3, [checks](validation/open-issues/integrals/checks.txt))

### FIX-634: The `facet_general_hi_d_integral` Hessian callback returns a gradient for only the first control point

- Date: 2026-12-30
- Build: main at 3badb752 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Take a positive linear triangle O=(0,0,0,0), A=(1,0,0,0), B=(0,1,0,0) in that order. Compare the gradient and Hessian callbacks with `scalar_integrand: x5` (the 12 component).
- Observed: The Hessian loop reuses the enclosing gradient loop's counter `n`. At each quadrature point it advances `n` to `ctrl_num` during the first gradient iteration. The remaining gradient rows stay zero after `zerohess()`. The dispatcher uses these rows for the Newton right-hand side and fixed quantity constraints.
- Expected: Both callbacks should return the gradient of signed projected area. The derivatives with respect to A's first coordinate and B's second coordinate should each be `1/2`. All three gradients should sum to zero. Finish the gradient loop before assembling the Hessian.
- Evidence: src/quantity.c:118-120,2550-2552,2623-2646,3791-3795, src/model.c:1055-1064, src/method3.c:1874-1894,1922-1942,1949-1953,1985-1989
- Workaround: For this projection use `facet_2form_integral` with first component 1 and all others zero.
- Session: Codex static review, 2026-12-30
- Triage: reproduced. The right hand side of vertices 2 and 3 was zero. The gradient loop now ends before the Hessian is made.
- Status: Verified | (45f5b577, [checks](validation/open-issues/integrals/checks.txt))

### FIX-635: The `facet_general_hi_d_integral` Hessian keeps the positive sign on a negatively oriented facet

- Date: 2026-12-30
- Build: main at 3badb752 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Use a linear 4D triangle with vertices O, a times the first unit vector and b times the second unit vector. Take `scalar_integrand: x5` and compare `orientation -1` with positive orientation at a=b=1.
- Observed: The signed 12 component makes the negative-orientation value `-a*b/2`. The last two Hessian terms differentiate the unsigned component, yielding `+1/2` for the mixed a,b entry. The position and component cross terms also omit the sign. This affects matrix entries independently of the skipped gradient rows in FIX-634.
- Expected: The mixed entry should be `-1/2` for negative orientation and `+1/2` for positive orientation. Include the sign on derivatives of one signed component. Terms differentiating two such factors retain their positive product.
- Evidence: src/lexinit.c:3305-3312, src/model.c:1061-1064, src/method3.c:1832-1848,1914-1930,1945-1947,1956-1985
- Workaround: Use `facet_2form_integral` for integrands linear in the oriented components.
- Session: Codex static review, 2026-12-30
- Triage: reproduced. All derivatives of a component now have the orientation sign.
- Status: Verified | (45f5b577, [checks](validation/open-issues/integrals/checks.txt))

### FIX-636: A 4D facet integral uses a component of the oriented area as a quadrature point index

- Date: 2026-12-30
- Build: main at 3badb752 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Take a linear 4D triangle (origin, first unit vector, second unit vector), `INTEGRAL_ORDER_2D 2` and vertex attribute `tracer` values (1,0,0). Trace `facet_general_hi_d_integral` with `scalar_integrand: tracer*x5`.
- Observed: The method puts the point number in `z[10]` after four coordinates and six components. All three tree evaluators read `params[8]`, the 24 component, which is zero here. All points therefore use the first row's tracer value `2/3`, giving `1/3` after the triangle factor. A component outside the row range can also select an invalid row.
- Expected: Pass the actual point number separately or agree on its offset without overwriting a component. The tracer samples should be `2/3, 1/6, 1/6`, giving `1/6`. A constant tracer of 1 should give `1/2`.
- Evidence: src/method3.c:1837-1845,1874-1881,1922-1929, src/evaltree.c:2600-2603, src/eval_all.c:1341-1345, src/eval_sec.c:1406-1410, src/storage.c:1713-1750, src/model.c:1997-2004,2040-2069, src/variable.c:865-868
- Workaround: On this triangle express the tracer as `1-x1-x2`.
- Session: Codex static review, 2026-12-30
- Triage: reproduced (1/3, now 1/6). The point number has one place after the arguments of every method, `POINT_NUMBER`.
- Status: Verified | (45f5b577, [checks](validation/open-issues/integrals/checks.txt))

### FIX-637: `facet_general_integral` accepts a fourth coordinate but drops its force

- Date: 2026-12-30
- Build: main at 3badb752 (source only)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Static inspection only. Take the positive linear triangle (origin, first unit vector, second unit vector) in 4D. Use `scalar_integrand: x4*x7`, where `x7` is the third component written by the cross product. Translate every vertex by h in coordinate four.
- Observed: The initializer checks only the surface dimension. The scalar value changes by `h/2`, but the linear and quadratic gradient loops visit only coordinates 1 through 3. The fourth force stays zero. The normal also has only three initialized components despite the parser admitting four.
- Expected: Each fourth-coordinate partial should be `1/6` if the formula is supported. Otherwise restrict this cross-product method to 3D at initialization and correct the manual's ambient dimension claim. Keep the documented 3D area example working.
- Evidence: doc/quants.htm:1196-1214, src/quantity.c:115-117, src/lexinit2.c:1032-1035, src/matrix.c:592-597, src/method3.c:1434-1442,1452-1474,1495-1519,1553-1575, src/quantity.c:2245-2250
- Workaround: For this projected integral use `facet_2form_integral` with first component `x4` and all others zero.
- Session: Codex static review, 2026-12-30
- Triage: reproduced. A normal vector exists only in 3D, so other dimensions are refused with ERROR 5904.
- Status: Verified | (693ba8b3, [checks](validation/open-issues/integrals/checks.txt))

### FIX-638: A 5D facet gradient exceeds the derivative array before the evaluator checks its size

- Date: 2026-12-30
- Build: main at 3badb752 (source only)
- Kind: broken
- Class: risk
- Origin: existing
- Tried: Static inspection only. Trace a linear triangle with `SPACE_DIMENSION 5`, `facet_general_hi_d_integral` and `scalar_integrand: x6` through the tree gradient evaluator. Compare the request size in 4D.
- Observed: The method asks for all five position and ten area-component partials even for this one-component expression. With default `MAXCOORD=6`, the tree evaluator clears 15 slots in a 12-slot derivative array before checking the count for error 7009. The second derivative evaluator checks the same bound before initialization. The 4D request fits with ten slots.
- Expected: Validate the count before any derivative access. Either support the full component count or reject unsupported dimensions when the method is initialized. Preserve the valid 4D case.
- Evidence: src/model.h:30-34,45-48, src/lexinit.c:705-724, src/lexinit2.c:1036-1039, src/method3.c:1807-1818,1874-1881,1922-1929, src/eval_all.c:180-206,1701-1714, src/eval_sec.c:66-77, src/evalfast.c:146,1076-1078
- Workaround: For this linear projection use `facet_2form_integral` with ten components, only the first equal to 1.
- Session: Codex static review, 2026-12-30
- Triage: reproduced (ERROR 7009). All components are supported up to the largest space dimension, and the count is tested before the array is cleared.
- Status: Verified | (45f5b577, [checks](validation/open-issues/integrals/checks.txt))

### FIX-639: The volume example for `facet_vector_integral` names a nonexistent method

- Date: 2026-12-30
- Build: main at 3badb752 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static inspection only. Follow the `fvint` declaration in the HTML manual and text help through the method lookup in a fresh 3D model.
- Observed: Both examples specify `method facet_vector_integrand`. Lookup compares the name with registered methods and reaches error 1559, `No method 'facet_vector_integrand' exists.` The entry also lists any ambient dimension although initialization requires 3D.
- Expected: Use `facet_vector_integral` as the method name and retain `vector_integrand` as the component keyword. State the 3D restriction. Applied globally to an outward-oriented unit cube, the given field (0,0,z) should integrate to 1.
- Evidence: doc/quants.htm:1122-1142, doc/evhelp.txt:4537-4550, src/lexinit2.c:1292-1302, src/quantity.c:104-108,587-596, src/method2.c:889-900
- Workaround: Use `quantity fvint energy method facet_vector_integral global` with the listed components for the whole closed surface.
- Session: Codex static review, 2026-12-30
- Triage: reproduced
- Status: Verified | (693ba8b3, [checks](validation/open-issues/integrals/checks.txt))

### FIX-640: `facet_2form_sq_integral` squares the facet integral after cancellation, contrary to the manual

- Date: 2026-12-30
- Build: main at 3badb752 (source only)
- Kind: wrong-doc
- Class: documentation
- Origin: existing
- Tried: Static inspection only. Compare the manual and text help with the value and gradient callbacks on the unit right triangle in the first two coordinates of 4D. Set `q1: x1-x2`, other components zero, and use degree-two quadrature.
- Observed: Both descriptions place the square inside the integral. Both callbacks sum signed contributions over all points first and square the result once per facet. Symmetry cancels the example to zero before squaring. Integrating `(x1-x2)^2` over the same triangle gives `1/12`.
- Expected: Specify the order of operations explicitly. To describe the current implementation, document a sum of squared facet integrals and show that a sign-changing field can cancel within a facet. Keep the gradient consistent with the chosen definition.
- Evidence: doc/quants.htm:1168-1178, doc/evhelp.txt:4348-4354, src/method3.c:451-468,487-504,517-522, src/variable.c:865-868
- Workaround: For the pointwise square on this planar example use `facet_scalar_integral` with `scalar_integrand: (x1-x2)^2`.
- Session: Codex static review, 2026-12-30
- Triage: reproduced. The code is kept: its comment says facetwise square, and value and gradient agree. The manual was corrected.
- Status: Verified | (693ba8b3, [checks](validation/open-issues/integrals/checks.txt))

### FIX-641: evolve.constraintClip: a surface clipped by a constraint with the same formula breaks into slivers

- Date: 2026-12-30
- Build: main at 5d3f62a7
- Kind: broken
- Class: application
- Origin: existing
- Tried: Load fe/channel-ellipse.fe, tick constraints 1 and 2, set Clip other surfaces inside to Constraint 2 and sample.
- Observed: The tube wall is drawn as ragged slivers. At resolution 32 constraint 1 has 252.8 of cut edge length.
- Expected: A whole tube wall. Its two clean rims measure 12.56 in total.
- Evidence: src/constraintvis.c; both constraints are the same ellipse, so rounding decided which cells passed the clip.
- Workaround: Set the clip to None.
- Session: Constraint surfaces, 2026-12-30
- Status: fixed (D-299, validation/constraint-default/checks.txt)

### FIX-642: viewport: a finely refined surface loses faces and turns black

- Date: 2026-12-30
- Build: main at 5d3f62a7
- Kind: broken
- Class: application
- Origin: existing
- Tried: Load fe/cube.fe and refine six times (98,304 facets) or seven times (393,216).
- Observed: Facets after the first 69,905 were missing, and one-pixel edges covered the rest in black.
- Expected: The whole surface, readable at any density.
- Evidence: the snapshot stopped at 16 MiB with 240 bytes per facet; every edge was drawn opaque.
- Workaround: Refine less, or hide edges in the Display panel.
- Session: Dense mesh, 2026-12-30
- Status: fixed (D-300, validation/dense-mesh/checks.txt)

### FIX-643: dump: flushes the file after every token, so large dumps and autosaves lock the engine

- Date: 2026-12-30
- Build: main at 5d3f62a7
- Kind: broken
- Class: performance
- Origin: existing
- Tried: Autosave fe/mound.fe at 1,310,724 facets. Then time `dump` in scratch CLI builds with and without the flush.
- Observed: The autosave dump took 91 s, and 13.5 min at 5,242,884 facets. At 81,924 facets `dump` took 18.8 s as is and 2.0 s without the flush, with the same bytes below the title line. Without the flush 5,242,884 facets took 31 s. History saved states use the same command.
- Expected: Flush only console output; buffer the dump file.
- Evidence: src/userio.c outstring(); src/dump.c vertex_dump, edge_dump, facet_dump
- Workaround: Turn Autosave off in the Checkpoints panel on large meshes.
- Session: Autosave speed, 2026-12-30
- Status: fixed (D-302, validation/autosave-speed/checks.txt)

### FIX-644: checkpoints: a large checkpoint can never complete, and autosave keeps retrying it

- Date: 2026-12-30
- Build: main at 5d3f62a7
- Kind: broken
- Class: application
- Origin: existing
- Tried: Read gui/checkpoints.cpp and compare the store after autosaves at 5,242,884 facets.
- Observed: sha256Of refuses files over 512 MiB, and a dump that takes over 180 s passes its deadline. Two 830 MB dumps have no manifest, so neither can be restored and rotation never removes them. The interval counts from the start of a save, so a save longer than 120 s is followed at once by another. The hash runs on the GUI thread.
- Expected: Large checkpoints validate, a failed autosave backs off, the interval counts from the end and scales with the save time, and hashing leaves the window responsive.
- Evidence: gui/checkpoints.cpp hashLimit, beginCheckpoint deadline, pumpCheckpoint, pumpAutosave
- Workaround: Turn Autosave off and run `dump` by hand.
- Session: Autosave speed, 2026-12-30
- Status: fixed (D-302, validation/autosave-speed/checks.txt)

### FIX-700: path_open reads one byte before its name buffer

- Date: 2026-12-31
- Build: 154fba0d
- Kind: broken
- Class: risk
- Origin: existing
- Tried: any datafile name without a folder, in an AddressSanitizer build
- Observed: `while ( (*user != PATHCHAR) && ... && (user >= name) )` reads `*user` before it compares `user` with `name`; the same for `found` and `path`.
- Expected: the bounds are tested first.
- Evidence: src/utility.c, path_open(), the loop under SETDATAFILENAME
- Workaround: none needed so far
- Session: Claude Code, 2026-12-31 (open issues relay, task 4)
- Triage: reproduced with AddressSanitizer; no wrong result seen
- Status: Verified | (40f2e26e, [checks](validation/open-issues/residuals/checks.txt))

### FIX-701: the residual of solve leaves out the metric of area_normalization

- Date: 2026-12-31
- Build: 154fba0d
- Kind: broken
- Class: risk
- Origin: existing
- Tried: reading sp_hessian_mult() beside the factoring
- Observed: with `area_normalization` and a shift the factored matrix is H - lambda*Met (src/mindeg.c), but sp_hessian_mult() subtracts lambda times the identity, so solve compares residuals of another matrix.
- Expected: the product uses Met, as with linear_metric.
- Evidence: src/hessian.c, sp_hessian_mult()
- Workaround: none needed so far
- Session: Claude Code, 2026-12-31 (open issues relay, task 4)
- Triage: read from the code, not run
- Status: Verified | (40f2e26e, [checks](validation/open-issues/residuals/checks.txt))

### FIX-702: the first read of an attribute function gives the old value

- Date: 2026-12-31
- Build: 154fba0d
- Kind: broken
- Class: application
- Origin: existing
- Tried: `define edge attribute bbb real function { self.bbb := self.x+self.y }` in the read section of cube.fe, then `print edge[1].bbb`
- Observed: it prints 0; after a loop that reads `ee.bbb` it prints 1. The same in build-baseline.
- Expected: 1 at the first read; the manual says that the function runs whenever the value is read.
- Evidence: doc/datafile.htm; src/evaltree.c
- Workaround: none needed so far
- Session: Claude Code, 2026-12-31 (open issues relay, task 4)
- Triage: reproduced on the baseline
- Status: Verified | (9a788513, [checks](validation/open-issues/functions/checks.txt))

### FIX-703: a method instance name of 40 characters or more is cut, and the dump writes stray bytes

- Date: 2026-12-31
- Build: 0eb75075
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: `method_instance <40 to 127 times m> method edge_length modulus 2` with `quantity len info_only global_method <the same name>`, and the instance alone with a dump
- Observed: from 40 characters the quantity stops with error 1559, No method exists. With the instance alone the model loads and the dump writes the first 40 characters followed by stray bytes. 39 characters work. The same in build-baseline.
- Expected: names up to the 127 characters that `MNAMESIZE` allows work and are dumped whole; a longer one gives error 2856.
- Evidence: src/lexinit2.c, read_method_instance(): `char mname[40]` with a strncpy() that leaves no end; src/quantity.h, `MNAMESIZE`; [checks](validation/open-issues/dump/checks.txt)
- Workaround: names of at most 39 characters
- Session: Claude Code, 2026-12-31 (open issues relay, task 5)
- Triage: reproduced on the baseline
- Status: Verified | (40f2e26e, [checks](validation/open-issues/dump/checks.txt))

### FIX-704: edge_k_vector_integral in the linear film model reads quadrature points of a facet

- Date: 2026-12-31
- Build: 0eb75075
- Kind: crash
- Class: application
- Origin: existing
- Tried: `edge_k_vector_integral` with `k_vector_order 1` and six integrand components on a linear film of four facets in three dimensions, then a dump and a reload
- Observed: the model loads and gives a value; its dump ends with a segmentation fault in simplex_k_vector_integral(), the same declaration read again. The same dump fails in build-baseline. The dumped declaration is complete.
- Expected: a value from the edge quadrature, since the manual lists the linear model.
- Evidence: src/simplex.c, simplex_k_vector_integral() loops over `gauss2D_num` points for an edge too (read from the code as the cause, not traced in a debug build); doc/quants.htm, edge_k_vector_integral; [checks](validation/open-issues/dump/checks.txt)
- Workaround: none known
- Session: Claude Code, 2026-12-31 (open issues relay, task 5)
- Triage: reproduced on the baseline
- Status: Verified | (cf38c735, [checks](validation/open-issues/dump/checks.txt))

### FIX-705: stress_integral crashes when its integrand uses a coordinate

- Date: 2026-12-31
- Build: 0eb75075
- Kind: crash
- Class: application
- Origin: existing
- Tried: `quantity qstr info_only global_method stress_integral scalar_integrand: x` on a linear film in three dimensions
- Observed: segmentation fault while loading, in build-baseline too. A constant such as 11 works.
- Expected: an error that the integrand must be a constant component number.
- Evidence: src/method3.c, stress_integral() calls eval() with NULL for the coordinates; [checks](validation/open-issues/dump/checks.txt)
- Workaround: use a constant selector
- Session: Claude Code, 2026-12-31 (open issues relay, task 5)
- Triage: reproduced on the baseline
- Status: Verified | (c3c51f51, [checks](validation/open-issues/knots/checks.txt))

### FIX-706: a dump drops the lagrange_multiplier of energy and info_only quantities

- Date: 2026-12-31
- Build: 0eb75075
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: `quantity en energy lagrange_multiplier 0.5 global_method edge_length` and an `info_only` quantity with 0.25; `print en.pressure` before and after a dump and reload
- Observed: 0.5 and 0.25 before, 0 and 0 after. list_quantity() writes the multiplier for fixed and conserved quantities only. `g 3` gives the same energy in both sessions.
- Expected: the declared value survives, or the reader refuses it for these types.
- Evidence: src/lexinit2.c, read_named_quantity(); src/dump.c, list_quantity(); [checks](validation/open-issues/dump/checks.txt)
- Workaround: none needed for the evolution of the surface
- Session: Claude Code, 2026-12-31 (open issues relay, task 5)
- Triage: reproduced on the new build
- Status: Verified | (40f2e26e, [checks](validation/open-issues/dump/checks.txt))

### FIX-707: a `FLOAT128` build crashes on a parameter file line without a value

- Date: 2026-12-31
- Build: 444c0989, built with -DFLOAT128 in WSL
- Kind: broken
- Class: application
- Origin: existing
- Tried: `parameter pp parameter_file "p.par"` above fe/cube.fe, with `1 2.5` followed by a blank line, by a line `2`, or after a line `note`
- Observed: exit 139 in all three; the file with only `1 2.5` loads. The branch passes the result of strtok() to atof() without a test. By inspection, the double branch ignores the count of sscanf(), so such a line stores the previous value again, and no branch refuses a negative element number.
- Expected: lines without a number and a value are skipped or reported, and element numbers outside 0 to 999 are refused, in every precision.
- Evidence: src/lexinit2.c, the PARAMETER_FILE_TOK branch
- Workaround: keep one element number and one value on every line
- Session: Claude Code, 2026-12-31 (open issues relay, task 6)
- Triage: reproduced on a FLOAT128 build; the double branch by inspection only
- Status: Verified | (9a788513, [checks](validation/open-issues/dump/checks.txt))

### FIX-708: A vertex pulled off a wall by an edge pop keeps the wall constraint

- Date: 2026-12-31
- Build: 682881bb, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: three films within 100 degrees meet on an edge on the constraint z = 0, the outer vertices fixed above it; `pop edges[1]`, then `g 3`
- Observed: the released edge has no constraint, but its two new vertices are still on constraint 1, so the edge cannot leave the wall. The first displacement is also cut back to the plane.
- Expected: the released edge and its vertices move off the wall and the new film joins them to it. Constraints that the outer edges share, such as a side wall, stay on the new vertices.
- Evidence: src/popfilm.c, versplit() (dup_vertex() copies the constraints; only the edges are changed); [checks](validation/open-issues/popping/checks.txt)
- Workaround: `unset` the constraint on the new vertices after the pop
- Session: Claude Code, 2026-12-31 (open issues relay, task 7)
- Triage: reproduced on both builds. Since FIX-621 two films less than 90 degrees apart come off as a Y and show it too: after `g 5` the new edge and film lie in the wall plane.
- Status: Verified | (5d844338, [checks](validation/open-issues/popping/checks.txt))

### FIX-709: Edge popping treats a boundary as a wall only when it is marked `NONWALL`

- Date: 2026-12-31
- Build: 682881bb, and the baseline
- Kind: broken
- Class: application
- Origin: existing
- Tried: the three films of FIX-708 on a two-parameter boundary, z = 0, declared with and without `NONWALL`; `pop edges[1]`
- Observed: without `NONWALL` nothing is popped; with it the edge pops as on a wall. The three freedom functions use the parameter count only when `NONWALL` is set, the reverse of their constraint branch.
- Expected: the same rule as for constraints: an ordinary boundary is a wall and a `NONWALL` one is ignored. The manual describes `NONWALL` for constraints only.
- Evidence: src/popfilm.c, vertex_degfree(), edge_degfree(), facet_degfree(); [checks](validation/open-issues/popping/checks.txt)
- Workaround: declare the wall as a level-set constraint
- Session: Claude Code, 2026-12-31 (open issues relay, task 7)
- Triage: reproduced on both builds
- Status: Verified | (5d844338, [checks](validation/open-issues/popping/checks.txt))

### FIX-710: autopop deletes facets that an earlier deletion of the same pass already freed

- Date: 2026-12-31
- Build: f0af59ff, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: `fe/octa.fe`; `autopop on`, `r`, `m 0.02`, `g 6`, `C`, `g 1`, `C`
- Observed: the seventh iteration prints WARNING 1311 "Trying to free invalid element" for facetedges 718 and 719 and facet 197, then ERROR 1299. After it `C` reports a facet whose edges do not link up and 399 facetedges out of 398 used. With EVOLVER_MESHCACHE=check the process does not end. The line "Autopopped n edges" also counts facets and elements that were not deleted.
- Expected: elements that are gone are left out, the mesh stays consistent, and the line gives the edges and facets that were deleted.
- Evidence: src/verpopst.c, autopop_pop(): the list is checked with ALLOCATED for edges but not for facets; [checks](validation/open-issues/popping/checks.txt)
- Workaround: delete short edges and small facets by hand, with autopop off
- Session: Claude Code, 2026-12-31 (open issues relay, task 10)
- Triage: reproduced on both builds; the missing check is the likely cause, not yet proven
- Status: Verified | (2b1fb1ff, [checks](validation/open-issues/popping/checks.txt))

### FIX-711: `dissolve vertices` deletes every vertex of a simplex model

- Date: 2026-12-31
- Build: 40eabcf8, and the baseline
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: a linear simplex model of two triangles and one free vertex; `dissolve vertices`, also after `r`
- Observed: "Vertices dissolved: 5" (10 after `r`). No vertex is left, and the facets still list them.
- Expected: only the free vertex is dissolved.
- Evidence: src/modify.c, dissolve_vertex(): it reads the vertex-facet link, which make_vfacet_lists() fills only when get_vertex_first_facet() is called; [checks](validation/open-issues/lagrange/checks.txt)
- Workaround: do not use `dissolve vertices` in the simplex model
- Session: Claude Code, 2026-12-31 (open issues relay, task 11)
- Triage: reproduced on both builds; the unfilled link is the likely cause, not yet proven
- Status: Verified | (0ad486a5, [checks](validation/open-issues/lagrange/checks.txt))

### FIX-712: A change of order after loading a simplex Lagrange dump leaves the old control points

- Date: 2026-12-31
- Build: 40eabcf8, and the baseline
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: two triangles, `lagrange 2`, `dump`; load the dump, `lagrange 3` or `lagrange 1`
- Observed: 22 vertices after `lagrange 3` where the session without a reload has 17, and 10 after `lagrange 1` where it has 5. The five old midpoints stay as vertices on nothing. On the baseline `lagrange 3` crashed here.
- Expected: the same vertices as without the reload.
- Evidence: src/lexinit.c:3274: Q_MIDFACET is set in the soap film model only, so `mid_facet` is 0 after the load; src/model.c, end of simplex_lagrange_to_lagrange(); [checks](validation/open-issues/lagrange/checks.txt)
- Workaround: change the order before the dump, or delete the old points by hand
- Session: Claude Code, 2026-12-31 (open issues relay, task 11)
- Triage: reproduced on both builds
- Status: Verified | (0ad486a5, [checks](validation/open-issues/lagrange/checks.txt))

### FIX-713: A Lagrange dump of a string in the plane crashes on load

- Date: 2026-12-31
- Build: 40eabcf8, and the baseline
- Kind: broken
- Class: application
- Origin: existing
- Tried: three edges in `space_dimension 2`, `lagrange 2`, `dump`; load the dump
- Observed: the CLI ends with a segmentation fault. AddressSanitizer: heap-buffer-overflow in matcopy(), called by resize() from recalc() in linear_to_lagrange(), while initialize() reads `lagrange_order`.
- Expected: the dump loads with the same length.
- Evidence: src/lexinit.c:990, src/model.c (linear_to_lagrange), src/grapher.c:797, src/matrix.c:55; [checks](validation/open-issues/lagrange/checks.txt)
- Workaround: dump the linear model and change the order after the load
- Session: Claude Code, 2026-12-31 (open issues relay, task 11)
- Triage: reproduced on both builds
- Status: Verified | (0ad486a5, [checks](validation/open-issues/lagrange/checks.txt))

### FIX-714: `C` reports interior Lagrange control points of a film as vertices without edges

- Date: 2026-12-31
- Build: 40eabcf8, and the baseline
- Kind: broken
- Class: stale-expectation
- Origin: existing
- Tried: two triangles as a soap film, `lagrange 3`, `C`
- Observed: "Vertex 5 has no edges." and the same for vertex 6, the interior points of the two facets.
- Expected: control points that a facet lists are not reported.
- Evidence: src/check.c:425; [checks](validation/open-issues/lagrange/checks.txt)
- Workaround: ignore the lines for vertices with `mid_facet`
- Session: Claude Code, 2026-12-31 (open issues relay, task 11)
- Triage: reproduced on both builds
- Status: Verified | (0ad486a5, [checks](validation/open-issues/lagrange/checks.txt))

### FIX-715: An energy quantity loses its force when a function quantity uses the same method instance

- Date: 2026-12-31
- Build: 44fcd673, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: one global `edge_length` instance `part` on an edge of length 2 without tension, `quantity plain energy method part` and `quantity func energy function part.value^2`, then `m 0; g` and `__force`
- Observed: the energy is 6, the force 4: only the function counts.
- Expected: 1 + 2*2 = 5.
- Evidence: src/quantity.c, `calc_quant_grads()` adds forces only for an instance without `Q_COMPOUND`; `quant_hess_element()` has a similar test (read, not run); [checks](validation/open-issues/residuals/checks.txt)
- Workaround: declare a second instance of the same method for the plain quantity.
- Session: Claude Code, 2026-12-31 (open issues relay, task 13)
- Triage: reproduced on both builds
- Status: Verified | (40f2e26e, [checks](validation/open-issues/residuals/checks.txt))

### FIX-716: `knot_thickness_p2` has a wrong force and another value in the force pass

- Date: 2026-12-31
- Build: 19c4f542, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: `quantity qq energy method knot_thickness_p2 global` with `knot_power` 2 on a closed loop of six bare edges; `__force` against central differences, and the value after a force pass alone
- Observed: the force on vertex 4 in x is -15.319, differences give -1.241. The force pass returns 175.108, the value pass 81.517.
- Expected: the force matches differences and both passes give 81.517.
- Evidence: src/knot1.c, `knot_thickness_p2_gradient()` multiplies `thick` by the star length of the vertex twice; the cause of the wrong force was not looked for; [checks](validation/open-issues/torus-pairs/checks.txt)
- Workaround: use `knot_thickness_p`, or declare the quantity info_only.
- Session: Claude Code, 2026-12-31 (open issues relay, task 15)
- Triage: reproduced on both builds
- Status: Verified | (c3c51f51, [checks](validation/open-issues/knots/checks.txt))

### FIX-717: `local_hooke_energy` crashes on a loop of bare edges in the soapfilm model

- Date: 2026-12-31
- Build: 19c4f542, and the baseline
- Kind: broken
- Class: application
- Origin: existing
- Tried: `quantity qq energy method local_hooke_energy global` on a closed loop of six `bare` edges in the default model
- Observed: Evolver ends with 0xC0000005 before the first prompt. A closed loop in the string model works, with and without a face.
- Expected: the energy of the loop, or an error message.
- Evidence: src/knot2.c, `local_hooke()` starts from `get_vertex_fe()`; a bare edge probably has no facetedge (read, not proven); [checks](validation/open-issues/torus-pairs/checks.txt)
- Workaround: use the string model.
- Session: Claude Code, 2026-12-31 (open issues relay, task 15)
- Triage: reproduced on both builds
- Status: Verified | (c3c51f51, [checks](validation/open-issues/knots/checks.txt))

### FIX-718: The second derivative of `asinh` is zero for arguments above about 1e108

- Date: 2026-12-31
- Build: 1d81241e, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Hessian of `asinh(1e200*(x+2*y))` at x = 1, y = 0, with scripts/power-probe.c, in eval_second() and in a compiled formula of order 2
- Observed: All four entries are 0. With a factor of 1e100 they are right.
- Expected: -1, -2, -2, -4
- Evidence: src/eval_sec.c (ASINH_NODE) and src/evalfast.c (EF_ASINH_DX) cube the slope before the derivatives of the argument are multiplied in, so it underflows; [checks](validation/open-issues/functions/checks.txt)
- Workaround: for a large positive argument z, write `log(z) + log(2)`; that is `asinh(z)` to all digits.
- Session: Claude Code, 2026-12-31 (open issues relay, task 16)
- Triage: reproduced on both builds; the case ACOSH_NODE and EF_ACOSH_DX show the fix
- Status: Verified | (9a788513, [checks](validation/open-issues/functions/checks.txt))

### FIX-719: `printf` shows (NaN) for finite numbers above 1e300

- Date: 2026-12-31
- Build: 1d81241e, and the baseline
- Kind: broken
- Class: application
- Origin: existing
- Tried: `printf "%g\n",1.2e308` and `print 1.2e308`
- Observed: `printf` writes (NaN), `print` writes 1.2e+308.
- Expected: the number
- Evidence: src/evalmore.c, the format letters f, g and e use is_finite(), which in src/include.h means below 1e300; [checks](validation/open-issues/functions/checks.txt)
- Workaround: use `print`, or divide by a power of ten.
- Session: Claude Code, 2026-12-31 (open issues relay, task 16)
- Triage: reproduced on both builds
- Status: Verified | (9a788513, [checks](validation/open-issues/functions/checks.txt))

### FIX-720: Route `ide-port-integrands` expects the old digits of the unbounded probe `ep.fe`

- Date: 2026-12-31
- Build: 44fcd673 to 1d81241e
- Kind: broken
- Class: application
- Origin: existing
- Tried: Route `ide-port-integrands`, and its probe ep.fe with `g 5` on the CLIs of e8a97b50, 44fcd673, 19c4f542 and 1d81241e
- Observed: 25 of 26 checks pass. The energy after `g 5` is -6.7778363462978426; the route expects -30.062635287893166. e8a97b50 and the baseline still give the expected value.
- Expected: the route agrees with the engine, after a check that the new path of the step search is right. The energy has no lower bound, so its value shows only the path.
- Evidence: 44fcd673 (one residual scale) changed the first step from scale 0.730622 to 0.789648; gui/verify_ideport_integrands.cpp:305; [checks](validation/open-issues/functions/checks.txt)
- Workaround: none needed; the engine is not affected.
- Session: Claude Code, 2026-12-31 (open issues relay, task 16)
- Triage: reproduced
- Status: Verified | (aa752e78, [checks](validation/open-issues/functions/checks.txt))

### FIX-721: Constraint integrands and metrics read a vertex attribute at one point of the edge or facet only

- Date: 2026-12-31
- Build: baseline and 693ba8b3
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Triangle (0,0,0) (1,0,0) (0,1,0) with vertex attribute tracer 0 1 0, `integral_order_1d 3`, edge 1 on `constraint 1` with formula y and `energy: e1: tracer, e2: 0, e3: 0`. Then the same triangle with `conformal_metric 1 + tracer`.
- Observed: The constraint energy is 0.788675 (0.211325 on the baseline), and 0.5 after convert_to_quantities. The metric energy is 0.5, and 0.666667 after conversion.
- Expected: The same energy before and after conversion: 0.5 (the integral of tracer along the edge) and 0.666667.
- Evidence: `interp_edge_attribute()` and `interp_facet_attribute()` need the number of the integration point in element 2*SDIM of the point. `gauss_formulas()` in src/quantity.c sets it, but `edge_formulas()`, `calc_constr_force_e()` and the quadratic versions in src/cnstrnt.c, and src/metric.c, do not. That element is then not set at all, so the number could also be out of range. [checks](validation/open-issues/integrals/checks.txt)
- Workaround: convert_to_quantities.
- Session: Claude Code, 2026-12-31 (open issues relay, task 18)
- Triage: reproduced; cause read in the source
- Status: Verified | (3a032317, [checks](validation/open-issues/integrals/checks.txt))

### FIX-722: The Hessian of a fixed function quantity ignores its Lagrange multiplier and squares its modulus

- Date: 2026-12-31
- Build: 62776a71, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: One global `edge_length` instance `part` on an edge from (0,0,0) to (1,0,0), `quantity knot fixed=2 modulus 3 function part.value` with `lagrange_multiplier` 0 and 1, `function_quantity_sparse off`, and the matrix from `hessian_menu`. The same quantity with `method part`.
- Observed: With the function, matrix entry (1y,1y) is 3 at both multipliers and the constraint gradient is -9. With the method it is 0 and -3, and the gradient is -3.
- Expected: both declarations give the same matrix.
- Evidence: src/quantity.c, `calc_quant_hess()`: the element loop for function quantities uses `q->modulus` without `-q->pressure`, for the gradient too, and `fill_constraint_grad()` multiplies by the modulus a second time; [checks](validation/open-issues/knots/checks.txt)
- Workaround: use `g` in place of Newton steps, or `method` in place of `function`.
- Session: Claude Code, 2026-12-31 (open issues relay, task 20)
- Triage: reproduced on both builds
- Status: Verified | (40f2e26e, [checks](validation/open-issues/knots/checks.txt))

### FIX-723: `uniform_knot_energy` is 0 after `convert_to_quantities`

- Date: 2026-12-31
- Build: 62776a71, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Triangle with side 1, `quantity knot energy method uniform_knot_energy global`, then `convert_to_quantities; recalc` or the option -q, in the soap film and string models
- Observed: the value goes from 24 to 0.
- Expected: 24 in all cases.
- Evidence: src/skeleton.c, `get_edge_length()` calls `calc_edge()`, which after the conversion calls `instance_attribute()` (src/quantity.c). That writes the edge into the `q_info` of the thread, which the vertex method is still using. Other methods that read lengths in this way (`knot_thickness_p`, `knot_thickness_p2`, `uniform_knot_energy_normalizer`) were not tested. A fix also ends the `convert` skip in `knot()` of scripts/method-check.py; [checks](validation/open-issues/knots/checks.txt)
- Workaround: do not convert, and do not use commands that convert.
- Session: Claude Code, 2026-12-31 (open issues relay, task 20)
- Triage: reproduced on both builds
- Status: Verified | (c3c51f51, [checks](validation/open-issues/knots/checks.txt))

### FIX-724: The value of `knot_energy` on a part of the vertices depends on their numbers

- Date: 2026-12-31
- Build: 62776a71, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Two vertices at distance 1, power 2, with the quantity on one vertex only
- Observed: on vertex 1 the energy is 2, on vertex 2 it is 0. The force has the size 4 in both cases.
- Expected: the same energy for both, and a force that is its derivative.
- Evidence: src/knot1.c, `knot_energy()` adds each pair at the vertex with the lower number, but `knot_energy_gradient()` at both. The same would hold for `element_modulus` (read, not run); [checks](validation/open-issues/knots/checks.txt)
- Workaround: use the method with `global`, and `node_charge` for unequal charges.
- Session: Claude Code, 2026-12-31 (open issues relay, task 20)
- Triage: reproduced on both builds
- Status: Verified | (c3c51f51, [checks](validation/open-issues/knots/checks.txt))

### FIX-725: The force of `bi_surface` is wrong for an integrand that changes when its vector is reversed

- Date: 2026-12-31
- Build: 5e862d52, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: Tetrahedron with vertices (1,1,1), (1,-1,-1), (-1,1,-1), (-1,-1,1), `quantity qa energy method bi_surface global`, `scalar_integrand: x1`; the energy after `vertex[1].x[1] := 1.001`, and `__force`
- Observed: the energy is 1728, though the sum over both orders of each pair is 0. It rises by 1.224 for a step of 0.001, a force of -1224 on vertex 1. The force on vertices 3 and 4 is -72, so the forces add up to -2592 for an energy that does not change in a translation.
- Expected: an energy that does not depend on the numbers of the vertices, and forces that add up to 0. Even integrands (functions of squares) are right.
- Evidence: src/knot1.c, `bi_surface_init()` evaluates the integrand once for each pair, from the vertex with the higher number to the one with the lower, and counts it twice; `bi_surface_gradient()` takes the vector from the other vertex to its own. The integrand also gets the vertex with the lower number in the first and the own vertex in the second, so vertex attributes in the integrand have the same fault (read, not run). The method is not in doc/quants.htm; [checks](validation/open-issues/knots/checks.txt)
- Workaround: use an integrand with the same value for the reversed vector.
- Session: Claude Code, 2026-12-31 (open issues relay, task 22)
- Triage: reproduced on both builds
- Status: Verified | (c3c51f51, [checks](validation/open-issues/knots/checks.txt))

### FIX-726: Reversing facets changes the sign of a global `facet_volume` quantity

- Date: 2026-12-31
- Build: e968e3e6, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: `quantity vo info_only method facet_volume global` on three facets above the xy plane, then `reverse_orientation facets` and `recalc`
- Observed: the value goes from 1.5 to -1.5. In `fe/mylarcube.fe`, whose energy is minus this quantity, reversing every second facet moves the total energy by 1.37.
- Expected: the value stays the same. doc/commands.htm says that the orientations of quantity integrals change to compensate; `facet_vector_integral` does so by the NEGBOUNDARY sign.
- Evidence: src/method3.c, `q_facet_volume()` and its gradient and Hessian do not read NEGBOUNDARY; [checks](validation/open-issues/elastic/checks.txt). Body volumes use the same method with their own orientation, so test them too when this is repaired.
- Workaround: use `facet_vector_integral` with the integrand (0, 0, z), or do not reverse facets.
- Session: Claude Code, 2026-12-31 (open issues relay, task 24)
- Triage: reproduced on both builds
- Status: Verified | (cd395af1, [checks](validation/open-issues/elastic/checks.txt))

### FIX-727: The area of a very thin facet can be 0

- Date: 2026-12-31
- Build: e968e3e6, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: a linear facet with sides (1,0,0) and (0,2^-30,0), and one with sides (1,0,0) and (1,2^-30,0); `facet.area`, and the energy before and after `convert_to_quantities`
- Observed: `facet.area` is 4.65661e-10 for one and 0 for the other, though both have the area 2^-31. The energies before and after the conversion differ by the whole area.
- Expected: 2^-31 for both, as `stress_integral` gives now.
- Evidence: the Gram determinant of the sides in src/filml.c (energy) and src/method2.c (`facet_area`) loses the short height when its square is below the rounding of the long side; [checks](validation/open-issues/elastic/checks.txt)
- Workaround: none is needed unless facets are thinner than about 1e-8 of their length.
- Session: Claude Code, 2026-12-31 (open issues relay, task 24)
- Triage: reproduced on both builds
- Status: Verified | (95b9ecbf, [checks](validation/open-issues/elastic/checks.txt))

### FIX-728: The Klein area of a small facet is 0 or negative

- Date: 2026-12-31
- Build: 2802ffcc, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: `klein_metric` and one facet with a right angle at the origin and both legs s; `print total_energy`
- Observed: s = 1e-3 gives 5.00044e-7 (four right digits), 1e-4 gives 0, 1e-5 gives -1.1e-16. Both builds print the same.
- Expected: about s^2/2: 5e-7, 5e-9 and 5e-11.
- Evidence: src/klein.c, `klein_area()` and `klein_area_method()` take pi minus three angles from the hyperbolic cosines of the sides, so the error is about 1e-16/s^2 per angle; the gradients use the same angles. A formula for tan(area/2) from the vertices has no such loss. [checks](validation/open-issues/metrics/checks.txt)
- Workaround: keep the sides of facets above about 1e-2.
- Session: Claude Code, 2026-12-31 (open issues relay, task 25)
- Triage: reproduced on both builds
- Status: Verified | (f228a11a, [checks](validation/open-issues/metrics/checks.txt))

### FIX-729: `convert_to_quantities` drops the energy of film edges with a tension

- Date: 2026-12-31
- Build: fac47918, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: A unit right triangle in the soapfilm model with `tension 2` on an edge of length 1; `print total_energy` before and after `convert_to_quantities`.
- Observed: 2.5 before and 0.5 after, on both builds. `default_length` is then an info quantity.
- Expected: 2.5 both times.
- Evidence: src/lexinit2.c, `convert_to_quantities()` makes `default_length` an energy only for strings. [checks](validation/open-issues/wulff/checks.txt)
- Workaround: Do not convert such a surface.
- Session: Claude Code, 2026-12-31 (open issues relay, task 27)
- Triage: reproduced on both builds
- Status: Verified | (40f2e26e, [checks](validation/open-issues/wulff/checks.txt))

### FIX-730: A dump names the wrong Wulff file if the name has 60 characters or more

- Date: 2026-12-31
- Build: 1d76016d, and the baseline
- Kind: broken
- Class: data-integrity
- Origin: existing
- Tried: `WULFF` with a file name of 74 characters, then `dump "long.dmp"` and `load "long.dmp"`.
- Observed: The dump has only the first 60 characters of the name, and loading it gives ERROR 1386 on both builds. The stored name has no end mark, so the dump can also print bytes that follow it.
- Expected: The dump has the whole name and loads.
- Evidence: src/web.h (`wulff_name[60]`), the `strncpy` in `wulff_initialize()` (src/wulff.c), src/dump.c:719. [checks](validation/open-issues/wulff/checks.txt)
- Workaround: Use a shorter name or path.
- Session: Claude Code, 2026-12-31 (open issues relay, task 28)
- Triage: reproduced on both builds
- Status: Verified | (2804218c, [checks](validation/open-issues/wulff/checks.txt))

### FIX-731: The question for the Wulff name can read from the datafile instead of the user

- Date: 2026-12-31
- Build: 1d76016d, and the baseline
- Kind: broken
- Class: application
- Origin: existing
- Tried: A datafile without `WULFF` and with `quantity wq info_only method wulff_energy global`, one facet, file name `ok.wlf` as input. Once the last line is `1 1 2 3`, once `1 1 2 3 tension 1.0`.
- Observed: With the first last line no question is shown: ERROR 2857 (missing Wulff file name) and the load stops. With the second the question is shown and the value is right. Both builds.
- Expected: The question goes to the user for every datafile, as doc/quants.htm says.
- Evidence: src/userio.c, `prompt_part()` reads from `commandfd` while the datafile is open; `wulff_method_init()` (src/wulff.c) does not check the end-of-file result. [checks](validation/open-issues/wulff/checks.txt)
- Workaround: Put `WULFF "name"` in the top section.
- Session: Claude Code, 2026-12-31 (open issues relay, task 28)
- Triage: reproduced on both builds
- Status: Verified | (2804218c, [checks](validation/open-issues/wulff/checks.txt))

### FIX-732: A torus symmetry group before `space_dimension` crashes the engine

- Date: 2026-12-31
- Build: 0ded9c4d, and older builds
- Kind: broken
- Class: application
- Origin: existing
- Tried: A string datafile with the lines `symmetry_group "torus"`, `space_dimension 4`, `string`, then four periods with four components, two vertices and one edge.
- Observed: The process ends with an access violation (exit code 139) while loading, on both builds. With `space_dimension` first the same model works.
- Expected: The order of the lines in the top section does not matter, or a clear error.
- Evidence: `torus_period_init()` (src/lexinit2.c:27) allocates the period matrices with the dimension known at that line and returns early later; src/lexinit.c:707-715 changes the dimension after that. [checks](validation/open-issues/symmetry/checks.txt)
- Workaround: Put `space_dimension` before `symmetry_group`.
- Session: Claude Code, 2026-12-31 (open issues relay, task 29)
- Triage: reproduced on both builds
- Status: Verified | (2804218c, [checks](validation/open-issues/symmetry/checks.txt))

### FIX-733: `crash-check.py` fails: `approx_curv` steps with one-sided constraints miss their energy estimate

- Date: 2026-12-31
- Build: 0ded9c4d, and older builds
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: `py -3 scripts/crash-check.py <evolver>` with the builds of 1d81241e, b8b244e3 and 0ded9c4d.
- Observed: Group `approx`, model `one-sided`: the energy changes by 0.350366474695 of the estimate for a step of 1e-6, allowed is 1 within 0.002. All three builds give the same digits, so the cause is 1d81241e or earlier. The script was not among the checks of tasks 27 and 28.
- Expected: The script passes: either the step or the estimate with one-sided constraints is wrong, or the test expects too much of vertices that reach the constraint.
- Evidence: scripts/crash-check.py:262-275 (`rate`, `ceiling()`); src/kusner.c, `constraint_excess()` and the estimate in src/iterate.c. [checks](validation/open-issues/symmetry/checks.txt)
- Workaround: None for the check. Use `approx_curv off` with one-sided constraints.
- Session: Claude Code, 2026-12-31 (open issues relay, task 29)
- Triage: reproduced on both builds
- Status: Verified | (5b2a12ea, [checks](validation/open-issues/symmetry/checks.txt))

### FIX-734: `sq_torsion` is wrong for an edge that crosses a wrap

- Date: 2026-12-31
- Build: 7668f165, and older builds (the code is the same)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: A chain of three marked edges in a torus with period 3, and the same curve with vertices 3 and 4, or only 3, moved by one period and `+` on the edges that then cross.
- Observed: `qq.value` is 2.39334828309777 without wraps, and 0.1026894410831 for the same curve when its middle edge has a wrap.
- Expected: The same value for all three files, and for groups with rotations.
- Evidence: src/quantity.c, `q_edge_setup()`, second part of `NEED_MARKED_WINGS`: the neighbor at the head gets only the inverse wrap of its own edge, but the head itself was moved by the wrap of the middle edge. Compose both, `(*sym_compose)(wrap of the edge, inverse wrap of ee_id)`, for the coordinates and for `wraps[i]`. Then add the method to `KINDS` in scripts/symmetry-check.py. [checks](validation/open-issues/symmetry/checks.txt)
- Workaround: Use `wrap_vertex` so that the edges with the method have no wrap.
- Session: Claude Code, 2026-12-31 (open issues relay, task 30)
- Triage: reproduced
- Resolution: Fixed with FIX-600. The three files of the entry give 2.39334828309778. The case `chains` of `symmetry-check.py` tests both methods for an edge in every symmetry group.
- Status: Verified | (4a94d837, [checks](validation/open-issues/strings/checks.txt))

### FIX-735: `sq_mean_curv_cyl` depends on the edge direction at the axis and divides by a zero side

- Date: 2026-12-31
- Build: 89b52eff, and older builds (the code is the same)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: `sq_mean_curv_cyl` with `h_zero` 0.5 on the chain (0,0), (0.5,0.9), (1.5,0.9), (2,0), once with all edges reversed, and once with vertex 2 on vertex 3.
- Observed: 7.06014781788 from left to right and 3.91855516429 from right to left. With the collapsed side the value is NaN.
- Expected: One value for both directions, and a finite value or a clear error for a collapsed side.
- Evidence: src/sqcurve2.c, `sq_mean_curv_cyl_all()`: at an endpoint on the axis the sign comes from `inverted(e_id)`, and at other vertices from the derivative of the area by the radius, which has no direction. The endpoint also reads `h0_value` when `h_zero` is a vertex attribute. The regular part divides by `s1` and `s2`. [checks](validation/open-issues/strings/checks.txt)
- Workaround: List the curve from right to left (falling x), and remove sides of length zero.
- Session: Claude Code, 2026-12-31 (open issues relay, task 31)
- Triage: reproduced on both builds
- Status: Verified | (8cf9731e, [checks](validation/open-issues/strings/checks.txt))

### FIX-736: `sqcurve_string` takes other edges of a film vertex when a star method is there too

- Date: 2026-12-31
- Build: 89b52eff, and older builds (the code is the same)
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: A film vertex with four edges that has `sqcurve_string`, alone and together with `star_sq_mean_curvature`.
- Observed: 0.00943837349524 alone, 2.21695688405 together. The method takes the first two edges it finds (doc/quants.htm), and the star has another order. `sqcurve_string_marked` is right in both cases.
- Expected: The same pair in both cases, or an error for a vertex with more than two edges.
- Evidence: src/quantity.c, `q_vertex_setup()`: the star replaces the list of neighbors. [checks](validation/open-issues/strings/checks.txt)
- Workaround: Use `sqcurve_string_marked`.
- Session: Claude Code, 2026-12-31 (open issues relay, task 31)
- Triage: reproduced on both builds
- Status: Verified | (8cf9731e, [checks](validation/open-issues/strings/checks.txt))

### FIX-737: `hessian` with sparse function quantities converges more slowly than with dense ones

- Date: 2026-12-31
- Build: 3835a205
- Kind: broken
- Class: numerical
- Origin: unknown
- Tried: a string with a fixed quantity that has `function part.value^2`; `hessian_normal off; m 0; g`, then `hessian` repeatedly, with `function_quantity_sparse` on and off.
- Observed: Both reach the same energy 3.07860732941220. Near the minimum, off goes from an error of 1.3e-7 to 9e-13 in one step (quadratic); on needs three steps (3.7e-8, 7e-11, 9e-13).
- Expected: both settings give the same Newton steps. Not established whether earlier builds differ.
- Evidence: src/bk.c, sp_CHinvC(), is a possible cause (the low rank correction of the sparse function); not verified.
- Workaround: `function_quantity_sparse off`.
- Session: Claude Code, 2026-12-31 (open issues relay, task 34)
- Triage: reproduced
- Status: Verified | (6eebc4b8, [checks](validation/open-issues/residuals/checks.txt))

### FIX-738: Named methods and constraint projection do not see the values of a `parameter_file` variable

- Date: 2026-12-31
- Build: 9a788513, and the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: fe/cube.fe with `parameter pp parameter_file "p.par"` (line `1 2.5`), with `method vertex_scalar_integral` of integrand `pp`, and with a constraint `formula: z = pp` on vertex 1
- Observed: the quantity is 0 and vertex 1 stays at z = 0. Constraint energy integrals and the classic facet energies do use the values.
- Expected: the value of the element being evaluated.
- Evidence: `SET_FILE_ELEMENT` is called only in src/cnstrnt.c (forces), filml.c, hessian3.c and stringl.c. By inspection, an element numbered 1000 or more also reads past the array of 1000 values.
- Workaround: use a user-defined element attribute.
- Session: Claude Code, 2026-12-31 (open issues relay, task 34)
- Triage: reproduced on both builds
- Status: Verified | (e865235a, [checks](validation/open-issues/integrals/checks.txt))

### FIX-739: `uniform_knot_energy` on a part of the vertices depends on their numbers

- Date: 2026-12-31
- Build: c3c51f51, and by the code the baseline
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: A square of side 2 of four edges with tension 0, `quantity knot energy method uniform_knot_energy`, applied to one corner
- Observed: the value is 20 on vertex 1 and 8 on vertex 3.
- Expected: the same value for both, or an error.
- Evidence: src/knot1.c, `uniform_knot_energy()` adds each pair at the vertex with the lower number. The force has a second limit: the charge is the length of the edges at a vertex, so a neighbor outside the quantity changes the energy and gets no force; [checks](validation/open-issues/knots/checks.txt)
- Workaround: use the method with `global`.
- Session: Claude Code, 2026-12-31 (open issues relay, task 34)
- Triage: reproduced
- Resolution (2027-01-01): Reject a partial curve with ERROR 5937. Pair only vertices of selected whole curves.
- Status: Verified | (784e2225, [checks](validation/open-issues/integration/checks.txt))
- Original decision request: choose between refusing a quantity that does not cover whole curves and defining a partial energy. I recommend refusing it with an error, since no force by the vertex can be right for a part of a curve.

### FIX-740: a single-letter command that lacks its number crashes the engine inside braces

- Date: 2027-01-01
- Build: 89f2c1a5 (native dc6b1c49)
- Kind: broken
- Class: application
- Origin: correction
- Tried: `printf '{ m } 4\nq\nq\n' | evolver -p1 fe/cube.fe`
- Observed: segmentation fault in `read_const()`, called from `letter_command()`, after "Enter scale factor (0.1): syntax error".
- Expected: the syntax error, and the next prompt. The baseline (`build-baseline/evolver.exe`, ae5874ac) asks for the scale and continues.
- Evidence: [checks](validation/open-issues/design/checks.txt) has the session; the backtrace is read_const, letter_command, eval_nodes, command, exec_commands.
- Workaround: give the number, as in `m 1`.
- Session: Claude Code, 2027-01-01 (open issues relay, task 36)
- Triage: reproduced; a change of this branch, not yet bisected
- Status: Verified | (ee4f7cfb, [checks](validation/open-issues/late/checks.txt))

### FIX-741: a contact line that reaches a sharp corner during the solve has no vertex on it

- Date: 2027-01-01
- Build: b808ed45
- Kind: broken
- Class: numerical
- Origin: existing
- Tried: a Drop in a square Tube (side 2) at 65 degrees, 0.4 from a corner, generated with volume 0.04; then `volume_Liquid := 0.3; fluid_solve; solve`
- Observed: the drop grows across the corner and does not settle; the pressure is 1.41 and then between -0.73 and 0.0009. A drop in the corner has 1.527.
- Expected: the liquid settles in the corner.
- Evidence: FIX-509 puts a vertex on each corner that the starting shape meets. A shape that starts beside a corner has none there; [checks](validation/open-issues/design/checks.txt)
- Workaround: start the shape across the corner, or use a Plug.
- Session: Claude Code, 2027-01-01 (open issues relay, task 36)
- Triage: reproduced
- Resolution (2027-01-01): Place fluid offers a numbered corner for Drop, Blob and Bridge. This places contact vertices at the start. It does not repair an existing mesh during a solve.
- Status: Verified | (825dcebf, [checks](validation/open-issues/integration/checks.txt))
- Original decision request: choose how the design handles it. (1) Checks warns about a Drop, Blob or Bridge that starts beside a sharp corner and says to start it across the corner. (2) A new choice on the starting shape puts it in a given corner. (3) The generated solve stops when a contact edge crosses a corner. I recommend (1), and its text should replace "A contact line may pin at corner N", which is now wrong for a Plug.

### FIX-742: the walk of the cad lesson gets no size from a STEP import

- Date: 2027-01-01
- Build: ef4213be; also 5bc7a9b2
- Kind: broken
- Class: application
- Origin: existing
- Tried: route `learn-walk-design`, lesson cad, step 2 (part): import `drum.step`.
- Observed: `cadImportSize` is still empty after 20 s and `cadImportOk` cannot be clicked; 203 of 205 checks pass. Route `cad-import` passes.
- Expected: the size reads 23.9753 x 23.9877 x 36 mm and the import can be accepted.
- Evidence: [checks](validation/open-issues/tutorials/checks.txt)
- Workaround: none known
- Session: Claude Code, 2027-01-01 (open issues relay, task 42; first seen in task 39)
- Triage: reproduced in the route only; cause not known
- Status: Verified | (ee4f7cfb, [checks](validation/open-issues/late/checks.txt))

### FIX-743: the walks of hessian-step and hessian-opts end at a higher energy than the lessons ask for

- Date: 2027-01-01
- Build: ef4213be; also with the tutorial sources of 74a5958b
- Kind: broken
- Class: application
- Origin: existing
- Tried: routes `learn-walk-first` (hessian-step, step settle) and `learn-walk-evolve` (hessian-opts, step pin), each lesson alone, three times.
- Observed: hessian-step ends at 3.890917535 and has to be below 3.890915409. hessian-opts ends at 3.891013282 after three Hessian steps and has to be 3.891011074 within 1e-8.
- Expected: both steps pass their check with the work that the walk does.
- Evidence: [checks](validation/open-issues/tutorials/checks.txt)
- Workaround: not tried; more Hessian steps may reach the value
- Session: Claude Code, 2027-01-01 (open issues relay, task 42)
- Triage: reproduced, cause not known. Typed into the command line program, `g 5; r; g 5; r; g 5` and five Hessian steps on mound.fe give the same digits as the baseline program, so compare the sessions of the lessons next.
- Status: Verified | (ee4f7cfb, [checks](validation/open-issues/late/checks.txt))

### FIX-744: most dialogs have no control help

- Date: 2027-01-01
- Build: a96eea94
- Kind: unusable
- Class: application
- Origin: existing
- Tried: compared the inputs of each file that makes a dialog with `gui/help/controls.json`.
- Observed: the inputs of these dialogs have no entry: Appearance, Report broken, Import CAD and its section, face and body dialogs, Reimport, Connect agent, Automation, Command help, Working directory, Settings, Profiles, Startup options, the tutorial list and the template list.
- Expected: each input has an entry whose `how` starts with the way to open the dialog.
- Evidence: the list `formsWithoutHelp()` in `gui/tests/test_controlhelp_lint.cpp`; [checks](validation/open-issues/help/checks.txt)
- Workaround: the labels and tooltips of the dialogs
- Session: Claude Code, 2027-01-01 (open issues relay, task 44)
- Triage: move each file from `formsWithoutHelp()` to `forms()` when its entries are written. Files with entries for controls outside their dialog stay in the list.
- Status: Verified | (ee4f7cfb, [checks](validation/open-issues/late/checks.txt))

### FIX-745: Section plane stays disabled after a switch from Design to Explore / Evolve

- Date: 2027-01-01
- Build: a96eea94
- Kind: broken
- Class: application
- Origin: existing
- Tried: route control-help: select Design, select Evolve, then trigger `actionSectionPlane`.
- Observed: nothing happens, although `sectionRefusal()` gives no reason. The control is enabled again with the next state of the engine.
- Expected: Section plane can be used at once.
- Evidence: [checks](validation/open-issues/help/checks.txt)
- Workaround: send a command, or press Refresh state.
- Session: Claude Code, 2027-01-01 (open issues relay, task 44)
- Triage: read in the source: `Viewport::setCameraMode()` calls `cancelSection()`, which renews the control, before it changes the mode, and does not renew it after. A call of `notifySection()` at its end should do.
- Status: Verified | (ee4f7cfb, [checks](validation/open-issues/late/checks.txt))

### FIX-746: the engine can fail while a design is applied on a loaded PC

- Date: 2027-01-01
- Build: 02d1b6cd
- Kind: flaky
- Class: intermittent
- Origin: unknown
- Tried: ten runs of `learn-walk-problems` (lessons layers, channel, corner, spinning) at once, with 20 windows and 16 unit processes.
- Observed: in one run the apply of layers never showed the document; the window then read "No engine" and "Failed", and every later lesson of that run waited for the engine. Nine runs passed.
- Expected: the engine starts, however busy the PC is, and the walk stops when it has failed.
- Evidence: [checks](validation/open-issues/late/checks.txt)
- Workaround: run fewer windows.
- Session: Claude Code, 2027-01-01 (open issues relay, task 46)
- Triage: cause not proven. `Engine::launch()` gives the engine 5 s to connect (`gui/engine.cpp`, "Engine startup timed out"), which is the probable limit. Log the failure text in the walk to confirm it.
- Status: Verified | (ee4f7cfb, [checks](validation/open-issues/late/checks.txt))

### FIX-747: the model editor does not hold an attribute with a function

- Date: 2027-01-01
- Build: 76feb9d0
- Kind: limitation
- Class: application
- Origin: existing
- Tried: a datafile with `define vertex attribute fz real function {self.fz := 7;}`, imported into the model editor.
- Observed: the engine loads it and prints `vertex[1].fz` = 7 (since FIX-473); the model editor reports `attribute_function` and does not accept the document.
- Expected: the editor keeps the declaration and writes it back.
- Evidence: gui/authoring/sourceimport.cpp (`attribute_function`), route `ide-port-attributes`, probe `f_function`; [summary](validation/open-issues/summary.md)
- Workaround: edit the datafile text and run that.
- Session: Claude Code, 2027-01-01 (open issues relay, task 48)
- Triage: reproduced
- Resolution (2027-01-01): Keep the function clause in the author document and emit it after the type and dimensions.
- Status: Verified | (8451914f, [checks](validation/open-issues/integration/checks.txt))

### FIX-748: route `platform-toggles` failed twice after `debug off`, then passed

- Date: 2027-01-01
- Build: 76feb9d0
- Kind: flaky
- Class: intermittent
- Origin: unknown
- Tried: route `platform-toggles` in the full run of all routes, and alone a minute later; then 11 runs alone, 8 of them at once.
- Observed: the two first runs fail 18 and 17 checks, all from `debug off: owner flag published in both` on: the platform settings of the window's engine and of the second engine differ. All 11 later runs pass 144 of 144.
- Expected: 144 of 144 in every run.
- Evidence: gui/verify_platformtoggles.cpp; [summary](validation/open-issues/summary.md)
- Workaround: run the route again.
- Session: Claude Code, 2027-01-01 (open issues relay, task 48)
- Triage: cause not known. The checks with the YACC trace on stderr come just before; the route does not log which setting differs.
- Resolution (2027-01-01): Wait for a continuous idle interval in the verification route and replay with the CLI beside the chosen engine. Log both settings on mismatch.
- Status: Verified | (e49b3bbf, [checks](validation/open-issues/integration/checks.txt))

### FIX-749: route `early-fixes` fails 14 checks on the Browser check boxes and icons

- Date: 2027-01-01
- Build: the final build of the open issues relay and build-baseline (ae5874ac)
- Kind: broken
- Class: application
- Origin: existing
- Tried: route `early-fixes`, alone, on a separate Windows desktop (`on-desktop.ps1`), new and baseline build.
- Observed: 53 of 67 pass on both. In dark and light theme a checked and an unchecked Browser box do not differ from the panel as expected, and the Tank and Gas icons have contrast 1.0.
- Expected: 67 of 67.
- Evidence: gui/verify_earlyfixes.cpp; [summary](validation/open-issues/summary.md)
- Workaround: none needed for use that was checked.
- Session: Claude Code, 2027-01-01 (open issues relay, task 48)
- Triage: not looked at; it may be a defect of the drawing or of the check
- Resolution (2027-01-01): Render the Qt window directly for the Browser checks so an off-desktop screen capture cannot return a blank image.
- Status: Verified | (e49b3bbf, [checks](validation/open-issues/integration/checks.txt))

### FIX-750: Stop has no effect on a loop that does not iterate

- Date: 2027-01-01
- Build: working tree based on a91e36f7 (D-310)
- Kind: broken
- Class: application
- Origin: existing
- Tried: route `tutorial`, `while 1 do {}` at the command line in Evolve, then Stop.
- Observed: the command never ended; the route's 30 s wait ran out and every later check that needs the engine failed.
- Expected: Stop ends any loop at its next pass.
- Evidence: src/bridge.c `bridge_cancel_point` is called from src/iterate.c, src/solve.c and src/constraintvis.c only; the loop tests in src/evaltree.c read `breakflag` and nothing sets it.
- Workaround: Force terminate, which shows while the Stop is pending.
- Session: Claude Code, 2027-01-01 (Evolve start screen)
- Triage: not fixed; outside the start screen work. A cancel point at the loop tests is the likely fix.
- Status: open

### FIX-751: ide-session's refused-script block failed once without a reason

- Date: 2027-01-01
- Build: working tree based on a91e36f7 (D-312)
- Kind: broken
- Class: intermittent
- Origin: unknown
- Tried: route `ide-session` with three other routes side by side.
- Observed: 72/79 in 1 of 12 runs. Every check from "failed read neither synchronizes nor calls the old procedure" to the last Apply failed within about 2 s, so the runs were refused and did not time out.
- Expected: 79/79.
- Evidence: planning/gui/validation/editor-text-preview/checks.txt. The 11 later runs pass.
- Workaround: repeat the route.
- Session: Claude Code, 2027-01-01 (Editor preview)
- Triage: cause unknown. The checks now print the refusal reason and the engine state; read them at the next failure. The route's `idle` samples `busy()` once after 100 ms, which a background query could make true.
- Status: open

### FIX-752: camera-commands fails "GUI action completes" now and then

- Date: 2027-01-01
- Build: working tree based on a91e36f7 (D-312), and the 2026-12-30 GUI (d301)
- Kind: broken
- Class: intermittent
- Origin: existing
- Tried: route `camera-commands`, alone and with other routes side by side.
- Observed: 179/180 in 2 of 12 runs (keys m, z) and in 1 of 4 runs of the d301 GUI (key up).
- Expected: 180/180.
- Evidence: planning/gui/validation/editor-text-preview/checks.txt.
- Workaround: repeat the route.
- Session: Claude Code, 2027-01-01 (Editor preview)
- Triage: the route ends within its usual time, so no 30 s wait ran out. Its `settle` samples `busy()` once after 100 ms; a background query at that moment is the likely cause, not confirmed.
- Status: open

### FIX-753: dense-mesh: zooming in does not bring every facet

- Date: 2027-01-01
- Build: bin/ GUI of 2027-01-01 18:43 (before D-313), and the D-313 build
- Kind: broken
- Class: application
- Origin: existing
- Tried: route `dense-mesh` on both builds side by side.
- Observed: "zooming in brings every facet in view", "the notice says the view is complete" and "a camera at rest asks for nothing" fail on both builds. A fourth failure varies between runs.
- Expected: all checks pass.
- Evidence: planning/gui/validation/model-entrance/checks.txt.
- Workaround: none.
- Session: Claude Code, 2027-01-01 (model entrance)
- Triage: cause unknown. The runs shared the PC with other routes and were not repeated alone, so load is not ruled out.
- Status: open

### FIX-754: ide-port-chrome: a toolbar button has no icon and no name

- Date: 2027-01-01
- Build: bin/ GUI of 2027-01-01 18:43 (before D-313), and the D-313 build
- Kind: broken
- Class: application
- Origin: existing
- Tried: route `ide-port-chrome` on both builds side by side.
- Observed: 188/189 on both builds; "toolbar icon: " fails for an action with empty text.
- Expected: all checks pass.
- Evidence: planning/gui/validation/model-entrance/checks.txt.
- Workaround: none.
- Session: Claude Code, 2027-01-01 (model entrance)
- Triage: cause unknown. An action without text or icon sits in a toolbar; find it with its object name.
- Status: open

### FIX-755: agent-overlay: a hidden Design control is not explained from Evolve

- Date: 2027-01-01
- Build: bin/ GUI of 2027-01-01 18:43 (before D-313), and the D-313 build
- Kind: broken
- Class: application
- Origin: existing
- Tried: route `agent-overlay` on both builds side by side.
- Observed: 85/86 on both builds; check 26 "a Design control seen from Evolve is not visible and says it lives in Design". The reported place is "Model menu > Fluid design > Add design parameter".
- Expected: all checks pass.
- Evidence: planning/gui/validation/model-entrance/checks.txt.
- Workaround: none.
- Session: Claude Code, 2027-01-01 (model entrance)
- Triage: the answer names the menu place instead of Design. Cause not confirmed.
- Status: open

### FIX-756: Select example fails on manual pages with Windows line endings

- Date: 2027-01-01
- Build: clean checkout for Beta 2.0 (D-317)
- Kind: broken
- Class: application
- Origin: existing
- Tried: route `manual-browser` on a clean Windows checkout, whose manual pages have CRLF line endings.
- Observed: 34/36; Select example does not select exactly the one command block.
- Expected: all checks pass, as with LF pages.
- Evidence: planning/gui/validation/beta-2.0/checks.txt.
- Workaround: select the lines by hand.
- Session: Claude Code, 2027-01-01 (Beta 2.0 release)
- Triage: Qt read the CR and the LF in preformatted text as separate line ends. The reader now normalizes them when it loads a page.
- Status: fixed

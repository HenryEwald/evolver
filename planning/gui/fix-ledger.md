# Fix ledger

Tools, controls and features found non-functional or unusable, recorded for
a later session (D-258). Agents add entries with the MCP tool
`issue_record` or, while working in the repository, by editing this file.
Users add entries with Report broken on a control's help card. Recording
does not mean fixing in the same session. Each agent session lists the
entries it added under "Recorded for fixing" in its session summary.

The next session reads the open entries first. A fix sets `Status` to
`fixed` and adds the commit and the validation link.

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
- Status: open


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
- Status: partly fixed (CAD import review session: a sphere fit whose triangle normals are all perpendicular to one direction is a ruled region and is dropped, so the R 30, R 14 and R 10 arcs are cylinders; unit suite recogniseThinExtrusion. Planes taking part of the fillet are not rechecked)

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
- Status: open

### FIX-015: regression route `qa-pairwise`: 23 of 262 cases fail before and after D-258 Task 7

- Date: 2026-12-09
- Build: `evolver-gui.exe` of D-258 Task 6 (3d71b8ea, in `bin/`) and of Task 7 (build-cad); same result
- Kind: broken
- Tried: `regressions.ps1 -Build build-cad -Routes qa-pairwise` (off-desktop, twice), then `--verify-qa-pairwise` with the Task 6 `bin/evolver-gui.exe`, full matrix and `QA_PAIRWISE_CASES` subsets
- Observed: the same 23 cases fail in every full run. PW-preferences-001 "Preferences > Theme > Light | FAIL enabled control did nothing visible", then 17 more Preferences > Theme > Light cases "(submenu did not open)"; PW-editor-001 "FAIL warning: QObject::connect(QsciScintilla, QWidget): unique connections require a pointer to member function of a QObject subclass" and PW-editor-047..049 `ribbon_editor_find` "enabled control did nothing visible"; PW-view-030 View > Standard views > Top "(submenu did not open)". Run alone, PW-view-030, PW-editor-001 and PW-editor-047 pass; the Theme > Light cases fail alone too
- Expected: every case passes (`gui/verify_qapairwise.cpp`)
- Workaround: none; compare the failure list against this entry
- Session: D-258 Task 7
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
- Status: open

### FIX-018: Agent dock Chat tab: the transcript shows about four lines at the default dock size

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 16, branch agent-assist)
- Kind: unusable
- Tried: route `--verify-agent-chat` in a 1600 x 960 window: the agent posted a reply and a session summary (evidence `summary.png` and `revoke.png` in the route output).
- Observed: the client and project lines, the Agent may row, the context chips, a three-line message box and two button rows take most of the dock. The transcript (`agentChatTranscript`) is about 130 px tall, so only the last three or four lines of a summary are visible without scrolling.
- Expected: the transcript gets most of the dock height, so a reply or a session summary can be read without scrolling (plan section 4.3).
- Workaround: undock or enlarge the Agent dock, or scroll the transcript.
- Session: agent (D-258 Task 16)
- Status: open

### FIX-019: Agent dock Chat tab: context chips squeeze to unreadable text when three or more are shown

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 17, branch agent-assist)
- Kind: broken
- Tried: route `--verify-tutorial-coach`: Ask agent on a running lesson opens the Chat tab with Workspace, Lesson and Step chips (evidence `ask-agent.png` in the route output).
- Observed: with the Agent dock at its default width the chip row does not wrap; Qt shrinks each chip below its text, so they read "Worksp...lve", "Lesson...zes" and "Step: ...wer". In a wider run of the same route the chips read in full.
- Expected: every chip shows its label and a readable value, wrapping to a second row when the dock is narrow (plan section 4.3).
- Workaround: hover a chip for its tooltip, or widen the Agent dock.
- Session: agent (D-258 Task 17)
- Status: open

### FIX-020: Editor find bar: match highlights use indicator 21, the error squiggle indicator

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 18, branch agent-assist)
- Kind: broken
- Tried: code reading while choosing a free indicator for agent marks: `gui/ide/findbar.cpp` sets `MatchIndicator=21`; `gui/ide/feeditor.h` reserves 21-23 for the error, warning and info squiggles (`DiagnosticIndicator=21`). Not reproduced in a running window.
- Observed: `FindBar::setEditor` restyles indicator 21 as a yellow round box and clears indicator 21 over the whole document when the find bar leaves an editor; `FindBar` refreshes fill and clear the same indicator.
- Expected: find matches use their own indicator, so error squiggles keep their wavy red style and survive Find (plan 5.7 problem indicators).
- Workaround: edit or Validate after a find to redraw the problem squiggles.
- Session: agent (D-258 Task 18)
- Status: open

### FIX-021: Editor keyword hover: 38 lexyy.c keywords have no manual topic, so hovering them shows nothing

- Date: 2026-12-10
- Build: build-cad/gui/bin/evolver-gui.exe built 2026-12-10 (D-258 Task 19, branch agent-assist)
- Kind: wrong-doc
- Tried: `--verify-editor-assist` section 4 hovers every keyword of the `src/lexyy.c` `datafile_keywords[]` and `command_keywords[]` tables on a one-line document.
- Observed: every keyword with a manual topic shows it (178 of 197 datafile, 270 of 289 command keywords), but these have no anchor in `doc/*.htm` and no `manual_anchor` in `gui/ide/contexts.csv`: datafile `bodies_predicted calculate_in_3d centerofmass content_rank edges_predicted facet_edge facet_edges facetedges facetedges_predicted facets_predicted method_instances_predicted mpi_local_bodies no_transform on_assign_call parameter_2 partner_hitting quantities_predicted value_of_constraint vertices_predicted`; command `centerofmass detorus facet_crosscut facet_edge facet_edges facetedges is_constraint make_thread_lists mpi_task no_dump no_hessian_normal no_transform normal normal_vector on_assign_call p_force p_velocity replace_load value_of_constraint`.
- Expected: each keyword hover and F1 reaches the manual section that documents it (a `manual_anchor` row in `contexts.csv` where the manual covers it under another anchor, or a short manual entry).
- Workaround: search the manual (Help > Manual, or `manual_lookup`) for the word.
- Session: agent (D-258 Task 19)
- Status: open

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
- Status: open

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
- Status: open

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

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
- Workaround: <what was used instead, or none>
- Session: <agent session or "user">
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
- Status: open

### FIX-003: regression route `selection`: intermittent focus check failure

- Date: 2026-12-09
- Build: build-gui-main/gui/bin/evolver-gui.exe built 2026-12-09 (4846e200 plus working tree, latency section 1), engine bin/evolver-engine.exe
- Kind: broken
- Tried: `planning/gui/validation/regressions.ps1 -Build build-gui-main -Engine bin/evolver-engine.exe -Routes ide-preview,selection,model-tree,analysis,ide-session,mcp-equivalence,live-geometry -Parallel 1 -Retry 0`
- Observed: selection 89/90, "FAIL the rebuilt field keeps the typed text, caret and focus, and sends nothing (0.12)" (gui/verify_selection.cpp:419). Two serial reruns of `selection` alone passed 90/90. The change under test touched only the ide-binding-latency route.
- Expected: the check passes on every run.
- Workaround: rerun the route.
- Session: agent (latency section 1 page split)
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
- Status: open

### FIX-005: regression route `visual-fixes`: VF-24 narrow Analysis and Display scroll sideways

- Date: 2026-12-09
- Build: build-gui-main/gui/bin/evolver-gui.exe built 2026-12-09 (latency section 2), and the pre-change bin/evolver-gui.exe; engine bin/evolver-engine.exe
- Kind: broken
- Tried: `planning/gui/validation/regressions.ps1 -Build build-gui-main -Engine bin/evolver-engine.exe -Routes visual-fixes -Parallel 1 -Retry 0`, twice, and once with the pre-change GUI.
- Observed: 509/511 on all three runs: "FAIL VF-24 narrow analysis has no form-level horizontal scroll" and "FAIL VF-24 narrow display has no form-level horizontal scroll".
- Expected: both checks pass (planning/gui/validation/regression-routes.txt).
- Workaround: none.
- Session: agent (latency section 2)
- Status: open

### FIX-006: regression route `ide-port-file-commands`: two measured-failure checks fail

- Date: 2026-12-09
- Build: build-gui-main/gui/bin/evolver-gui.exe built 2026-12-09 (latency section 2), and the pre-change bin/evolver-gui.exe; engine bin/evolver-engine.exe
- Kind: broken
- Tried: `planning/gui/validation/regressions.ps1 -Build build-gui-main -Engine bin/evolver-engine.exe -Routes ide-port-file-commands -Retry 0` on both builds.
- Observed: 25/27 on both: "FAIL the author refuses all 15 measured engine failures as typed blocks with the engine's error" and "FAIL the 5 measured failures without an engine error are refused or warned with the measured effect".
- Expected: every check passes (planning/gui/validation/regression-routes.txt).
- Workaround: none.
- Session: agent (latency section 2)
- Status: open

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

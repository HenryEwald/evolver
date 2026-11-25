# GUI quality campaign: ledger

The durable record of the campaign. Sessions append to it and correct it;
they never delete history. Keep rows short and link evidence by path.

## Environment

Exact commands, toolchain paths and durations that a cold session needs.

| Item | Value |
|---|---|
| Engine build | PowerShell at repo root: `$env:PATH="C:/TDM-GCC-64/bin;$env:PATH"; cmake -S . -B build-qa-native -G "MinGW Makefiles" "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" "-DEVOLVER_HEADLESS=ON" "-DEVOLVER_BUILD_ENGINE=ON" "-DEVOLVER_BUILD_GUI=OFF" "-DEVOLVER_OUTPUT_DIRECTORY=<worktree>/build-qa-native/bin" "-DCMAKE_C_COMPILER=C:/TDM-GCC-64/bin/gcc.exe" "-DCMAKE_MAKE_PROGRAM=C:/TDM-GCC-64/bin/mingw32-make.exe"; cmake --build build-qa-native --parallel 8`. 27 s clean (20 cores). Engine is the merged 2.70a (commit ad8af94f). Smoke: `cmake -DEVOLVER_EXECUTABLE=$PWD/build-qa-native/bin/evolver.exe -P scripts/smoke.cmake` (Git Bash) passes, energy 6 -> 4.90465376266204. |
| GUI build | PowerShell at repo root (set location explicitly; the PowerShell tool's cwd drifts): `$env:PATH="C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"`, configure exactly as gui/README.md "Pinned Windows kit" with `-B build-qa-gui`, then `cmake --build build-qa-gui --parallel 12`. 427 s clean. Never relink while a regression batch runs (it uses the exe). To compile one object only: in `build-qa-gui/gui`, `mingw32-make <file>.cpp.obj`. |
| Unit tests | `cmake --build build-qa-gui --target evolver-gui-unit --parallel 12; ctest --test-dir build-qa-gui -R gui-unit --output-on-failure`: 1/1 passed, 260 s (session 1). |
| Full regression batch | PowerShell at repo root: `planning/gui/validation/regressions.ps1 -Build build-qa-gui -Engine build-qa-native/bin/evolver-engine.exe -Out build-qa-gui/regressions -Summary build-qa-gui/regressions-baseline.txt *> build-qa-gui/regressions-baseline.log` (run in background; 132 routes, well over 60 min with the retries). Session 1 baseline started 02:52 before the `bin`/`build-native` junctions existed, so its first pass failed about 50 routes, most on a missing plain CLI; the junctions were added at about 03:20, so failed routes were retried with the CLI present. Read the summary file for the result. |
| Exploration harness | Routes `--verify-qa-inventory`, `--verify-qa-explore`, `--verify-qa-forms` (gui/verify_qa*.cpp) and driver `planning/gui-qa/tools/explore.ps1`. Committed in c4abc2e0. They compile but have NOT been linked or run yet. They are not in regression-routes.txt yet. |

## Decisions

Choices a session made that the charter leaves open, with the reason.

| Session | Decision | Reason |
|---|---|---|
| 1 | Worktree has two ignored directory junctions: `bin` -> `build-qa-native/bin` and `build-native` -> `build-qa-native`. Remove them only with `cmd /c rmdir bin` (never `rm -rf`, which follows the junction). | About 60 verify routes start the plain CLI from hard-coded `bin/evolver.exe` or `build-native/bin/evolver.exe` for the fresh-CLI comparison; without them the first baseline failed those checks. The junctions point at this worktree's private engine build, so no build writes into `bin/` and the kits stay separate. |
| 2 | Regression batches run against a frozen copy of the GUI exe: `build-qa-snap/gui/bin/evolver-gui.exe` (copied from build-qa-gui after a build), with `-Build build-qa-snap -Out build-qa-snap/regressions`. The exe finds the repo at `../../..`, the same depth. | Lets a session relink build-qa-gui while a 1-2 h batch runs. Focus-dependent qa routes still must not run during the serial part of a batch. |
| 2 | Batch split: `build-qa-snap/par.txt` (101 parallel routes) and `ser.txt` (26 `$serial` routes), each passed with `-Routes`. | Each part fits the 2 h background-tool limit. |
| 3 | The 42 routes with FAIL lines in the killed baseline were rerun with -Parallel 2 -Retry 0 on a fresh snap copy (post QA-003 exe): all 42 fail again with the same checks, so none is a flake (evidence/baseline/refail-s3.txt). | Separates flakes from real failures before triage. |
| 3 | agent-attach, mcp-capture and research-ui need the evolver-mcp executable; build-qa-gui had EVOLVER_BUILD_MCP=OFF. Reconfigured with -DEVOLVER_BUILD_MCP=ON. | Environment cause, not a GUI defect. |
| 3 | The harness cannot test window sizes larger than the display: this screen is about 1709x1047 logical at devicePixelRatio 1.5, so 1920x1080 at QT_SCALE_FACTOR 1 is clamped ("setGeometry: Unable to set geometry 2880x1620"). The harness `size` and `warning` findings for those states are environment limits, not defects. | Real display limit; Windows clamps top-level windows to the virtual desktop. |
| 3 | QA-010 (`--` token) is not fixed here: it is a 2.70a integration defect and the fix touches every fluid generator emission site (physics text). Recorded for the migration work. | Charter rule: migration defects are recorded, not fixed. |
| 4 | Engine-vs-GUI triage uses a 2.30c engine built from `main` source: `git archive main CMakeLists.txt cmake src gui/protocol` extracted into `build-qa-230/tree`, built with the engine command into `build-qa-230/bin` (ignored, private). A route that passes with this engine and the same GUI exe fails on 2.70a for engine reasons. Routes that also start the plain CLI through the `bin` junction still use 2.70a for that part. | Splits QA-012 style failures without touching the main checkout or the engine-2.70 branch. |
| 1 | Pairwise cases live in `planning/gui-qa/pairwise.tsv` (generated by `tools/pairwise.py`, 603 cases over 12 control families); the ledger matrix holds one row per family that points at its case range. | 600 rows would make the ledger unreadable; the generator is deterministic, so the file is reproducible. |

## Scenario matrix

One row per scenario or pairwise combination. Result is PASS, FAIL (defect
id), BLOCKED (reason) or TODO. "Sweep" is the sweep or session of the last
result.

| ID | Area | Scenario | Dimensions | Check (route or test) | Result | Sweep |
|---|---|---|---|---|---|---|
| PW-file | File | Pairwise cases PW-file-001..052 (pairwise.tsv) | all pairs | qa-explore + scenario routes (TBD) | TODO | |
| PW-evolve | Evolve | PW-evolve-001..055 | all pairs | TBD | TODO | |
| PW-mesh | Mesh | PW-mesh-001..052 | all pairs | TBD | TODO | |
| PW-view | View | PW-view-001..060 | all pairs | TBD | TODO | |
| PW-selection | Selection | PW-selection-001..042 | all pairs | TBD | TODO | |
| PW-console | Console | PW-console-001..050 | all pairs | TBD | TODO | |
| PW-editor | Editor | PW-editor-001..051 | all pairs | TBD | TODO | |
| PW-design | Design | PW-design-001..036 | all pairs | TBD | TODO | |
| PW-docks | Docks/layout | PW-docks-001..051 | all pairs | TBD | TODO | |
| PW-preferences | Preferences | PW-preferences-001..051 | all pairs | TBD | TODO | |
| PW-dialogs | Dialogs | PW-dialogs-001..051 | all pairs | qa-forms (keyboard Esc path) | TODO | |
| PW-analysis | Analysis docks | PW-analysis-001..052 | all pairs | TBD | TODO | |
| FP-layout | Layout | Full product: 6 sizes x 4 scales x 3 themes x 2 presentations x 3 workspaces (432 states) | size, scale, theme, presentation, workspace | `planning/gui-qa/tools/explore.ps1` (--verify-qa-explore) | TODO | |
| INV-shortcuts | Shortcuts | No ambiguous live shortcut per workspace | workspace | --verify-qa-inventory | PASS (96 sequences; the repeats are WidgetShortcut viewport keys and per-subtree Design Ctrl+Z/Ctrl+Y, which cannot collide) | s2 |
| INV-menus | Menus | No menu lists the same item twice, per workspace | workspace | --verify-qa-inventory | PASS after QA-001 | s2 |
| INV-registry | Registry | Inventory: 505 actions, 3 workspaces (Explore / Evolve, Editor, Design), 3 themes (System, Dark, Light), 13 docks in Explore/Editor, 3 in Design | - | --verify-qa-inventory TSVs (build-qa-gui/qa/inventory) | PASS | s2 |
| DLG-forms | Dialogs | Every registry form opens from its menu item, lays out, closes on Esc, sends nothing | input=menu,keyboard | --verify-qa-forms | PASS at 1600x960 scale 1 (218 dialogs + 1 dock form; 38 disabled with cube.fe; 28 registry ids have no menu item) | s2 |

## Defects

| ID | Sev | Title | Found (session) | Status | Check | Fix commit |
|---|---|---|---|---|---|---|
| QA-001 | S4 | Window menu lists "Reset layout" and "Focus console" twice: the VP5 loop in `Shell` (shell.cpp) copies every toolbar action into the Window menu, and the Workspace toolbar has its own copies of those two items. The copies also lack the Ctrl+L shortcut text. | 2 | FIXED | qa-inventory "menus list no item twice" (evidence/QA-001) | 89cc7264 (message says D-001) |
| QA-002 | S3 | Window cannot be shorter than 775 logical px, so 1024x640 is impossible: the Selection dock (tabbed behind Inspector) had no scroll page and a 425 px minimum height. | 2 | FIXED | qa-explore "size" detector at 1024x640 (evidence/QA-002) | 90d8d1f4 |
| QA-003 | S3 | Design workspace needs about 1229 logical px of width (Design ribbon), so at 1024 wide the window grows past the screen, and it stays that wide after switching back to Explore / Evolve. | 2 | FIXED (width) | qa-explore per-state "size" detector, workspaces 1,2 (evidence/QA-003) | 85ea4bc2 |
| QA-004 | S3 | Editor ribbon at 1024 px: button labels overlap (Format/Renumber/Comment, Symbol/Elements/Back, Constraint/Quantity/Element, Validate/Apply/Run preview/Run sel/Stop). Fix: groups fold last-first into menu buttons (Ribbon::collapse, as Design). The ide-editor ribbon check measured hidden buttons (width 640); it now measures shown buttons only and also runs at 1024 px. | 2 | FIXED | ide-editor "every Editor ribbon label fits its button at 1024 px" (evidence/QA-004) | (this commit, s3) |
| QA-005 | S3 | Viewport HUD "Collapse viewport controls" button is cut off at the right edge (20 of 31 px visible) at 1024x640 in Explore / Evolve. | 2 | FIXED: in Explore, HUD controls that do not fit the viewport hide from the right (all are in the View menu); at 1024x640 the viewport is 422 px and the HUD 439 px | viewport "at 1024x640 the HUD and its collapse button fit inside the viewport" (evidence/QA-005) | (this commit, s4) |
| QA-007 | S3 | Window height grows 58-80 px over workspace round trips at 1024x640: leaving Design showed the Explore toolbars and docks while the Design ribbon and Properties dock were still shown (Shell::setDesignMode), and leaving Editor showed the workflow toolbar before hiding the Editor ribbon (Shell::setEditorMode). Width part was QA-003. | 2 | FIXED | qa-explore per-step "resize" trace and "size" detector, workspaces 0,1,2,0 (evidence/QA-007) | (this commit, s3) |
| QA-006 | S3 | Inspector dock page is 22 px wider than its scroll viewport at every size (a horizontal scroll bar appears); with a narrow dock, values sit outside the window. | 2 | OPEN | qa-explore overflow finding | |
| QA-008 | S3 | Editor workspace has a 998 logical px minimum width (panels, not the ribbon, after QA-004). At 150% Windows scaling a 1366x768 screen gives 911 logical px, so entering Editor widens the window to 1001 px, and it stays that wide in the other workspaces. | 3 | FIXED: Search page Files filter moved to the Replace row, summary label Ignored width; Editor minimum 998 -> 834 px | ide-editor "the Editor workspace fits a 900 px wide window" (evidence/QA-008) | (this commit, s4) |
| QA-009 | S3 | Design start card buttons truncate their labels at 1024x640 with QT_SCALE_FACTOR 1.5: "Sketch on a plane" (width 72 < text 94), "Start from a template" (72 < 113). | 3 | FIXED: placeOverlays narrows the Browser (to BrowserMinimum 120 px) so the card keeps its minimum width; real-window confirmation (qa-explore 1024x640 scale 1.5 ws 2, visual-fixes VF-26) pending | unit overlayPlacement "start card keeps its minimum width" (evidence/QA-009) | (this commit, s4) |
| QA-010 | S2 | engine-2.70: 2.70a reads `--` as one token, so `2--1` is a syntax error (`print 2--1` at the cube.fe prompt prints "syntax error"; 2.30c read it as 2-(-1)). The fluid generator writes such text (for example wallfields.cpp:92 `a*y-b*x` with a negative b), so GG1/GG2 designs no longer load: fluid-gg 8 FAIL, `SYNTAX ERROR 2407` at GG1-sphere-open.fe line 32. Session 4: also explains fluid-physics 4 FAIL (curved-2-x, `0*(z-...)--4.0e-18*(y-(0))` at line 20) and fluid-templates 22 FAIL (tank-ring CLI stderr shows 2407; 04-sphere-drop, 07-sphere-bridge and 09-tank-ring validation never finishes). | 3 | OPEN engine-2.70 (migration owns the integration; GUI fix would touch every generator emission site) | fluid-gg | |
| QA-011 | - | engine-2.70 group: 27 ide-port-* routes fail deterministically. Their catalogs and CLI parity checks were measured against 2.30c tables (src/datafile.lex keywords and internal_variables, src/command.yac rules, src/quantity.c basic_gen_methods[], 2.30c CLI errors) and 2.70a differs. Route list and first FAIL lines: evidence/baseline/refail-s3.txt. | 3 | OPEN engine-2.70 | ide-port-* | |
| QA-012 | - | engine-2.70 triage pending: engine-parity routes failing deterministically on 2.70a: gravity (stale energy), session-files (permload 3364, addload, logging 17 FAIL), quantity-tools (everything_quantities), constraint-surfaces (zero-thickness vane preview misses planes 6/7 on 2.70a: constraint numbers match, xzero=7 yzero=8, so the sampler output differs), output-settings (break_after_warning), model-order (cube-M-3 count), startup (-Z output), display-text (annotation IDs, 7), display-entry (hidden facets in GPU buffer, 5), element-reports (__x/__force in extra list), files (Softimage export; owner view matrix), ide-port-debugger. Each needs a check of whether 2.70a changed the behavior (then engine-2.70) or the GUI is wrong. Session 4, same GUI exe with the 2.30c engine (build-qa-230, CLI junction still 2.70a): display-text 82/82, display-entry 91/91, files 84/84 and fluid-gg 109/109 PASS, so those four are engine-2.70. gravity, session-files, quantity-tools, output-settings, element-reports, model-order, startup and ide-port-debugger fail only on fresh-CLI parity checks there (2.70a CLI vs 2.30c engine), so they need a rerun with the `bin` and `build-native` junctions pointed at build-qa-230 to conclude (evidence build-qa-gui/qa/qa012-230). | 3 | OPEN triage | evidence/baseline/refail-s3.txt | |
| QA-014 | - | engine-2.70: visual-styles 7 FAIL. 2.70 removed `web.hide_flag` and the `H` toggle, so the merged bridge publishes `hidden_surface` as constant true (src/bridge.c add_display); the route checks "explicit local fill rule with hidden_surface off" and the override notice cannot pass. "show predicate publishes UNSHOWN facet" also fails (2.70a show_expr publication, same family as display-entry in QA-012). | 4 | OPEN engine-2.70 (the GUI Display action toggles a flag the engine no longer has; whether to retire the action or the checks is a migration decision) | visual-styles | |
| QA-013 | - | engine-2.70: selection "0 copies cover the picked pixel" and 8 follow-on FAILs. On fe/phelanc.fe with `transform_depth 2` 2.70a publishes 25 transform copies (2.30c: 10 on screen), so after Fit a copy facet is about 18 px across (2.30c: 28 px) and every copy-centroid pick lands within the 6 px edge tier (6900 of 6900 picks hit a vertex or edge). The same GUI exe passes selection 84/84 with a 2.30c engine built from main (build-qa-230). Picking itself is unchanged; the route fixture needs a closer camera or depth 1 on 2.70a. | 2 | OPEN engine-2.70 (route fixture follows the migration) | selection (diagnostic lines "copy diagnostics", "copy centroid picks") | |

## Sweeps

| Sweep | Session | Date | Unit tests | Regressions | Harness | Visual review | New S1-S3 |
|---|---|---|---|---|---|---|---|
| baseline | 1 | 2026-11-25 | PASS (1/1, 260 s) | INCOMPLETE: the run was killed at the 2 h background-tool limit with 101 of 132 route directories written and no summary. Split future runs (parallel routes, then the serial list). First-pass failures fall into three groups. (a) Missing plain CLI: fixed by the junctions, so these should pass on retry. (b) Probable 2.70a engine behavior: ide-port-* catalog and parity checks, gravity "stale energy", session-files permload, display-entry, quantity-tools. (c) Others to check: selection "0 copies cover the picked pixel", agent-attach and mcp-capture consent relay, research-ui config, element-reports __x/__force. | not run | not run | none yet |
| baseline-s3 | 3-4 | 2026-11-25 | PASS (s1) | Parallel half: 42 routes FAIL deterministically on rerun (refail-s3.txt); 3 of them were the missing evolver-mcp build and now PASS; the rest are QA-010, QA-011, QA-012. Serial half (serial-s3.txt): 21 of 26 PASS; constraint-surfaces (QA-012), fluid-physics and fluid-templates (QA-010), visual-styles (QA-014), fluid-vanes (rerun pending). No GUI-side regression found. | partial (sessions 2-3) | not run | QA-013 only GUI-side candidate |

## Session log

One line per session: what it did, in a sentence or two.

| Session | Date | Summary |
|---|---|---|
| 0 | (setup) | Campaign seeded. |
| 2 | 2026-11-25 | Linked and ran qa-inventory (505 actions, 0 shortcut conflicts) and qa-forms (218 forms PASS); added both to regression-routes.txt. Fixed QA-001 (Window menu duplicates), QA-002 (Selection dock forced 775 px height), QA-003 (Editor page forced width in other workspaces). Found QA-004..QA-007. Started the parallel half of the baseline batch on a frozen exe copy (build-qa-snap); it was still running at wind-down. |
| 3 | 2026-11-25 | Reran the 42 failing baseline routes: all deterministic (none flaky); 3 MCP routes were an environment cause (EVOLVER_BUILD_MCP=OFF), fixed, now PASS. Fixed QA-004 (Editor ribbon folds, 9cdefade) and QA-007 (height growth across workspaces, 2a81d62f). Added a per-step resize trace to qa-explore. Found QA-008..QA-013 (QA-010..012 are engine-2.70 / triage). Started the serial half of the baseline on a refreshed snap; it may not have finished. |
| 4 | 2026-11-25 | Recorded the baseline sweep row and triaged the serial FAILs (fluid-physics, fluid-templates: QA-010; visual-styles: new QA-014; constraint-surfaces: QA-012). Fixed QA-008 (c9ae5fa5), QA-005 (e273a1a1), QA-009 (19584f57). Built a 2.30c engine from main (build-qa-230) for engine-vs-GUI triage: QA-013 and four QA-012 routes are engine-2.70. fluid-vanes solo rerun was still in its ZV3 sweep at wind-down. |
| 1 | 2026-11-25 | Built the engine (build-qa-native) and the GUI (build-qa-gui). Smoke and unit tests pass. Started the baseline regression batch and added the CLI junctions. Wrote the pairwise generator (603 cases) and three harness routes that compile but have not run. Added the family rows to the matrix. |

# Integrated GUI implementation status

Evolve Run count and attached History (2026-12-11). The Run count control
accepts `set` through its catalog ID. Attached `history_get` reads completed
desktop History rows, including commands sent before the relay attached.
[Validation](validation/desktop-debugging/checks.txt).

MCP desktop test mode (2026-12-11, D-263). A launch-only profile provides
isolated workspace and automation settings, real Qt widget input, inventory
and screenshot evidence, crash and hang capture, and per-session ledgers.
Ten workflow cards and separate tester and fixer prompts are available.
[Validation](validation/mcp-test-mode/checks.txt).

Visual overhaul (2026-12-10, D-262). The native header, dock controls, typography and Inspector are updated. Evolve now shows a successful Run result with exact published values and a disclosure for the live transcript. The 100% and 200% native gates passed with light and dark captures. The Windows package and copied executables are recorded with the baseline regression comparisons. [Evidence](validation/visual-overhaul/checks.txt) and [package hashes](validation/visual-overhaul/package.txt).

Explorer file opening and control help (2026-12-10). The installer registers
`.fe` datafiles and `.dmp` snapshots for Explorer, and the GUI accepts a
filename at launch. Hover shows the control name. Holding right-click for
800 ms fills a blue ring and opens the details card. The real-window
routes and installer build passed. See the
[file opening and control help checks](validation/file-open-help/checks.txt).

Desktop polish visual pass (2026-12-10). The five polish
items now share the tutorial card and run pill look through
`gui/tutorial/cardstyle.*`. The first-run panel is a card on the viewport
gradient. About uses captioned version fields. Image notices show the file
and an elided folder with Show in folder. History rows are drawn in columns
with outcome colours, and a Stop request sits under its run. A drag shows a
drop zone with a badge: accepted files get an accent frame that marches
slowly round the edge, refused files a muted frame and the reason. Light
captures were added to `evolve-start` and `evolve-history`. 19 of 20
affected routes passed. `ide-session` failed only on the existing Where am I
assertion. The package was not rebuilt. See the
[visual plan](desktop-polish-visual-plan.md).

Evolve drag-and-drop (2026-12-10). Drop a local `.fe` or `.dmp` on the
viewport or first-run panel to open it through the shared Open workflow.
The real-window gate passed for both file types at startup and with a
loaded model, including unsupported drops and a busy engine. See the
[desktop polish handoff](desktop-polish-handoff.md#fifth-item) for the
release candidate and remaining clean-machine checks.

Evolve History (2026-12-10). Completed command rows keep the elapsed time
and the engine outcome, including cancellation at a safe point. A prompt
reply shares its execution's result, and History settles before the next
command can start. The real-window gate and staged payload passed. The older
Editor session gate has the same Where am I assertion failure on the prior
package. See [History validation](validation/evolve-history/checks.txt) and the
[desktop polish handoff](desktop-polish-handoff.md#fourth-item) for the
matching installer.

Viewport image copy and save (2026-12-10). View exposes Copy beside Save
and the empty-space context menu shares the same Copy action. View and
Files use the same PNG picker and save path. Image feedback is local to
the desktop and leaves model state and History alone. The native window
gate, 11 affected regressions, CLI smoke and staged runtime checks passed.
The matching 2.70a installer and hashes are under
`build-route-audit/viewport-image-package/`. See
[viewport image validation](validation/viewport-image/checks.txt) and the
[desktop polish handoff](desktop-polish-handoff.md) for final run duration
and outcome in History.

About Surface Evolver (2026-12-10). Help opens the native Qt dialog with
separate desktop and engine versions and a path-free system info copy.
The pinned build, the real-window clipboard gate and six focused regressions
passed. The staged installer reports display version 2.70a and Windows file
version 2.70.0.0. See [About validation](validation/about/checks.txt) and
the [desktop polish handoff](desktop-polish-handoff.md) for viewport image
copy and save feedback.

Evolve first-run panel (2026-12-10). At the empty file-name prompt, Evolve
offers Try the cube, Open a model, and Start the tutorial. The new native
route and five affected regressions passed. The local 2.70a installer was
staged and its main payload passed the runtime checks. See the
[check results](validation/evolve-start/checks.txt) and
[desktop polish handoff](desktop-polish-handoff.md).

Archived route audit (2026-12-09). Repaired 16 previously failing GUI
routes, including failures deferred from the Editor and latency phases.
The Editor fits a 911x512 window with History and Console and retains Math
when View folds. Analysis and Display fit 300 px docks. Where am I works
at the 2.70a Debug prompt (D-262). The Editor's program checks and fixtures
were reconciled with the 2.70a engine. The selection gate now runs alone.
The [audit evidence](validation/route-audit/checks.txt) records remaining
archived failures and the native checks.

GUI latency investigation (2026-12-09). Shared Editor Open issued 858 element-page replies for the Project 5 plug. The Study sweep also stalled before its first result row. The [latency audit and implementation handoff](gui-latency-audit.md) records native timings, source paths, fix order and acceptance checks.

Latency section 1, binding-page delivery (2026-12-09, uncommitted): matching binding pages now go straight to the binding consumer, and protocol v1 and the engine are unchanged. Five serial `ide-binding-latency` runs passed with all 1,290 vertices, 3,608 edges, 2,320 facets and one body bound, and full edge/facet agreement. State callbacks fell from 859 to 1 per open, and callback time fell from 7.7–7.9 s to about 0.1 s. Time to bound did not change (13,010–13,430 ms against 13,171–13,289 ms), so each of the 858 round trips still costs about 15 ms outside the callbacks. The longest heartbeat interval (179–195 ms) is the synchronous Open, which is section 3 work. gui-unit, ide-preview, selection, model-tree, analysis, ide-session, mcp-equivalence and live-geometry passed. The package was not rebuilt. Next: time engine packing against client decode per page, then decide on the compact binding profile before starting section 2. [Evidence](validation/latency-binding-pages/checks.txt).

Latency section 1, per-page split (2026-12-09, uncommitted): the remaining 15 ms per page came from the route. `ide-binding-latency` waited with `QTest::qWait`, whose sleep rounds up to the 15.6 ms Windows tick, so each reply waited 14.8 ms (median) in the socket. The route now waits in a real event loop and reports intervals over 50 ms and the page walk window. Five serial runs passed with the same counts and full agreement. Open-to-bound is now 1,447–1,617 ms, against 13,010–13,430 ms before. The 858-page walk takes 1.0–1.2 s, and heartbeat p50 is 9–10 ms. Throwaway engine and client probes split the 1.2 ms per page into about 0.5 ms engine (snapshot and packing 0.38 ms), 0.6 ms client (cJSON validation 0.19, print 0.07, Qt parsing 0.13, callback 0.06) and 0.15 ms transit. Neither side dominates, so this step does not add the compact profile or the single-decode change. All intervals over 100 ms fall before paging starts: the synchronous Open, which re-sets the Editor ribbon tool tips four times; first paint; and `beginEditorBinding`, which builds an `FeIndex` in 93 ms. The probes were removed, and `src/` and the engine are unchanged. gui-unit passed (233 s), as did ide-preview, model-tree, analysis, ide-session, mcp-equivalence and live-geometry passed. selection passed on reruns after one intermittent focus failure (FIX-003). The CLI smoke check passed. The package was not rebuilt, so the recorded hashes remain stale. Next: audit section 2. [Evidence](validation/latency-page-split/checks.txt).

Latency section 2, workflow transitions and keyed refresh (2026-12-09, uncommitted, D-260): `updateWorkflow` now runs only the ordered transitions on engine notifications. A new client hook covers `command_started`, and a single-shot wakeup replaces the 100 ms poll. It is armed only while something waits on time. The workflow controls, Files, Checkpoints and the Editor session are presented once per changed set of inputs. Hidden Files and a hidden Editor present when exposed, and tool tips are written only when they change. `beginEditorBinding` reuses the Editor worker's `FeIndex` when the text hashes to the loaded bytes (audit section 3, first row). Counts (`gui/refreshprobe.h`, reported by `ide-binding-latency`): five idle seconds went from 45–46 full `updateWorkflow` runs and 505–1,572 tool-tip changes to zero of each. Open went from 15–17 `updateWorkflow` calls and 473–513 ribbon tool-tip changes to 5 and 8. In a typed command, the hidden Editor and Files no longer rebuild. Five serial `ide-binding-latency` runs passed with identical counts and agreement. Open return was 103–121 ms (was 184–310), first paint 120–136 ms (was 243–369), engine ready 254–277 ms, bound 1,231–1,357 ms and heartbeat p99 50–60 ms. One interval exceeded 100 ms per run, the synchronous Open; the 93 ms `beginEditorBinding` stall is now 14–16 ms. workflow, console, checkpoints, ide-session, ide-preview, selection, model-tree, analysis, mcp-equivalence, live-geometry, session-files, startup, agent and a wider non-serial set passed, as did gui-unit. files, visual-fixes and ide-port-file-commands fail the same checks on the pre-change GUI (FIX-004 to FIX-006). `src/`, protocol v1 and the engine are unchanged. The package was not rebuilt, so the recorded hashes remain stale. Next: audit section 3, second and fourth rows (`stateBefore` lexing from the top during Open and status passes, and `showIndex` on arrival). [Evidence](validation/latency-section2/checks.txt).

Latency section 3, styler checkpoints and index delivery (2026-12-09, D-261): counts came first. During a shared Project 5 Open, `FeStyler::stateBefore` lexed from line 0 ten times (73,820 lines, 66 ms), the first paint styled to EOF, and `showIndex` restyled the whole document and rebuilt the outline on the GUI thread. `FeStyler` now keeps line-state checkpoints that each edit truncates at its first changed line, so a text is lexed from line 0 at most once, and styling covers only the requested lines. Styles, fold levels and states are byte-identical before and after on mound.fe, the plug and the 50k fixture (114,936 rows). The index worker posts the index first, then the spans, fold summaries and outline. Arrival restyles only changed styled lines, one build runs per document, and the binding waits for an in-flight worker build instead of indexing again. Five serial `ide-binding-latency` runs passed with identical counts and full agreement: Open return 53–55 ms (was 103–121), first paint 69–74 ms (was 120–136), engine ready 132–150 ms, bound 1,192–1,293 ms, heartbeat max 56–62 ms, and no interval over 100 ms. Idle windows still show zero workflow refreshes and tool-tip changes. The 50k Open went from 176 to 151 ms. ide-session, ide-preview, ide-writing, ide-navigation, ide-diagnostics, ide-port-chrome, workflow, console, model-tree and live-geometry passed. selection passed on reruns (FIX-003), and gui-unit passed. ide-editor fails the same FIX-002 check on the old and new builds. One earlier timing run dispatched two commands in the idle Evolve window (FIX-007, not reproduced). `src/`, protocol v1 and the engine are unchanged. The package was not rebuilt, so the recorded hashes remain stale. Next: section 4 (Study Run click and sweep rendering), or first the large-file completion fallback (240 ms per letter). [Evidence](validation/latency-section3/checks.txt).

CAD import into Design built (D-259, Tasks 1-30, 2026-12-08, branch
`claude/wizardly-edison-7uvaz8`, merged into main 2026-12-09). Import STL, OBJ, PLY, DXF and (optional
OCCT 7.8.1 helper `evolver-cadimport`) STEP and IGES as reference bodies;
fit faces to exact surfaces and convert them to Patch walls, constraints,
pinned edges, plates or construction geometry; sections and projected edges
to sketches; Extrude and Revolve Join, Cut and Intersect with Seal, Pinned
edge and Bore rims; Convert body to one Revolve or Extrude Tube wall with
Deviation; DESIGN > SHAPE Combine, Pattern or mirror, Split body and Offset
face; re-import with a watcher banner, per-value review, Unlink and Relink;
MCP `design_import`, `reference_faces`, `design_convert` and the
`design_edit` modify op (catalog 1.34.0, `evolver://guide/cad-import`).
Gates G-CAD1 (STL and STEP), G-CAD2 and G-CAD3 pass on Windows. The CAD
INSERT and SHAPE groups fold first when the ribbon is narrow. Task 30
matrix: [checks.txt](validation/cad-import/checks.txt); Phase W closed,
package re-staged and self-tested with and without the component
([w5](validation/cad-import/w5/summary.txt)). Open: FIX-008, and FIX-009 partly fixed, in
the [fix ledger](fix-ledger.md); FIX-010 to FIX-012 are fixed.

Live agent assist built (D-258, Tasks 1-25, 2026-12-10). Chat in the Agent dock, agent highlights and callouts, consent-gated interface control with an in-window ghost pointer, Editor and tutorial help, long control help on 0.8 s hover or F1, a fix ledger for broken tools, and new MCP instructions and guides (server 0.2.0, catalog 1.44.0, `mcpDrift` unit suite). gui-unit passed (400 suites, 12,217 checks), and the MCP and protocol tests passed. 12 of 13 affected routes passed; visual-styles fails only its two pixel checks, because there is no Windows baseline at 150% scale. Open: FIX-026 and FIX-027 (Agent may is checked only by `ui_act`, and a plan step can leave out arguments), plus 10 other D-258 ledger entries. `bin/` was not updated (see the evidence). Plan in [agent-assist/](agent-assist/plan.md); ledger in [fix-ledger.md](fix-ledger.md); [evidence](validation/agent-assist/checks.txt).

Revolve offers Global X, Global Y, and Global Z through the design origin
in the Axis dropdown and Properties. The selected axis must lie in the sketch
plane. [Windows validation](validation/revolve-global-axes/checks.txt).

The Revolve Axis dropdown lists lines from the source sketch and named
construction axes. Pick in view still accepts a sketch line from the viewport.
[Windows validation](validation/revolve-axis/checks.txt).

Design Apply and Save diagnostics (D-256, 2026-12-05). Design can apply the
first model at the startup file-name prompt. Apply explains engine state
and generation or validation failures, and Save reports the destination and
file error. [Windows validation](validation/design-apply-diagnostics/checks.txt).

Tutorial acceptance (D-255, 2026-12-05). Empty Editor slots place the caret
anywhere inside their outline, and Check answer stays available while the
highlighted blank is out of view. Problem 5 checks equivalent expressions in
Design and Editor and resumes the previous bundled lesson's saved progress.
Show target scrolls to Inspector rows, and nearby interior mesh edges no
longer hide the contact-line hotspot. [Windows validation](validation/tutorial-acceptance/checks.txt).

Evolve toolbar row in button roles (D-254, 2026-12-05, branch
`claude/festive-carson-6kjn0i`): source change only, not built or verified (no
Qt kit in the authoring container). Next: build on the Windows kit, run
`--verify-visual-styles`, `--verify-workspace-visual`, `--verify-layout` and
`--verify-design-layout`, and copy `evolver-gui.exe` and `evolver-gui-unit.exe`
to `bin/`.

Button roles (D-253, merged 2026-12-05) use flat, icon-led controls with one
filled primary per surface and a 1.5 px keyboard focus ring.
`--verify-visual-styles` checks role coverage, 4.5:1 contrast, primary count,
icon and label spacing, and Design ribbon pixel identity. The Windows ribbon
baseline covers 100% and 200%. See the
[validation evidence and captures](validation/button-roles/README.md).

Interface motion and feedback (2026-12-04, D-252, branch `feat/tutorial-coach`).
[The motion plan](motion-preview/motion-plan.md), phases 1-5: Preferences >
Appearance > Interface motion (System default, Full, Reduced, Off); travelling
selection marks and crossfades; busy line, notices, error banner, console
new-lines pill, value flash; MotionStyle hover fills, dialog fade and focus
return, splitter reset and smooth scrolling. Every verify route runs with motion
Off; `--verify-motion` runs Full and passes 43/44 at 100% and 200%. The miss is
the 50 fps floor during `g 100`, which llvmpipe misses even idle with motion Off.
Checked only on Linux (Qt 6.4.2 with scratch shims, Xvfb): the 142-route
matrix has the same failures as the baseline, and gui-unit shows only the 28
known baseline failures. Stop (k/n) stays "Stop" until the engine publishes
iteration counts. [Evidence](validation/motion/checks.txt). Native builds,
routes and `bin/` copies are blocked.

Merged into main 2026-12-04 with D-252 motion and origin/main. Windows kit
(Qt 6.8.3, MinGW 13.1) on the merged tree: gui-unit 312 suites, 10747 passed,
0 failed; tutorial-p5 52/52, motion 44/44 (on retry), console 57/57,
navigation 142/142; fluid-templates 332/332 before the main merge (on retry).
tutorial-coach 121/122: check 69 fails at 150% desktop scale because the
Inspector rows `Total energy` and `stateFacets` are scrolled below the dock in
a 1600x960 window, and `evolve.inspector:` resolves only visible rows (Show
target does not scroll the Inspector). Open follow-up.

Tutorial overlay coach (D-251, milestones 6-8 built on `feat/tutorial-coach`,
2026-12-03). Lessons play in a coach card with a ring and a dimming scrim,
across Evolve, Editor and Design, with pills, a lesson chip and map, and the
dock as an optional Lesson panel. Format 2 adds tours, quizzes (single, multi,
numeric, hotspot, card blanks), choice blanks and try-it checks with
checkpoints and Retry. Tasks 2-15 were checked only in a Linux container (Qt
6.4.2, Xvfb): units pass and `tutorial-coach` passes 122/122 at 100%, 150% and
200%. Open: Task 1 and every Windows gate, and the Problem 5 lesson (Tasks
16-18), which needs the submitted datafile from outside the repository. See
[the handoff](tutorial-preview/coach-windows-handoff.md) and
[the evidence](validation/tutorial-coach/checks.txt).

GUI review fixes (2026-12-03, branch `claude/intelligent-euler-w92d68`). The console no
longer scrolls a reader who has scrolled back, and output no longer drops their selection. The
transcript menu adds Scroll to end and Clear console. Camera commits appear as one console line;
History keeps the exact `view_matrix` text (D-031). The camera preview status note clears after
the commit. The element browser uses plural names and a range label, and disables Previous and
Next at the ends. Checked only on Linux (Qt 6.4.2 with scratch shims, Xvfb): the new `console` and
`selection` checks pass, and the remaining failures also fail on the untouched baseline.
A second round adds the History row menu (Run again, Copy) and scroll-back, numbered Open
recent entries with missing files dropped, and a window title that follows the front
document. It also fixes a Debug-only assertion in the wall-field gradient.
[Evidence](validation/gui-review/checks.txt). Native builds, routes and `bin/` copies are blocked.

Editor model preview (2026-11-28, D-250). A successful datafile Open is
shared by Evolve, Editor and Design. The source caret highlights bound
geometry and the preview can show source vertex numbers.
[Native checks](validation/editor-preview/checks.txt).

Surface Evolver 2.70a (`engine-2.70`, 2026-11-25). The new engine uses the
same v1 bridge, with positioned-text height and the existing wire encoding
for hidden facets (D-241). Ordinary model reloads preserve permanent commands
and variables. Windows terminal checks use the 2.70a CLI. The full regression
matrix remains open, including Editor checks that depend on 2.30c syntax or
diagnostics. See [engine validation](validation/engine-270/checks.txt).

Guided tutorials (2026-11-28, D-246, branch `feat/tutorial-player`): milestone 2 of
[the tutorial plan](tutorial-preview/tutorial-system-plan.md). Help > Tutorials, the
lesson loader and validator, reusable modules, the Tutorial dock, the target outline and
anchored tags, hints, review, pause, and saved progress. There are two bundled lessons:
Evolve-only with a practice cube, and Design-only. `--verify-tutorial` passes natively.
Milestone 3 (2026-11-28, D-247): Editor exercises. An exercise step opens a
practice copy with tracked blanks in the real Editor. Check answer reports
empty, invalid and wrong blanks with feedback, then uses a disposable engine for
behavioural checks. Restore, Resume and F8 navigation are in. There is a third
bundled lesson, Editor-only. `--verify-tutorial-exercise` passes natively at 100% and
200% ([evidence](validation/tutorial-exercise/checks.txt)). Milestone 4 (2026-11-29,
D-248): the cross-workspace tube lesson (Design, Detach, Editor exercise, Apply,
Evolve). Milestone 5 (2026-11-30, D-249, branch `feat/tutorial-authoring`) is done:
Predict, run, explain; Diagnose and repair; an independent challenge; a manual stage in
progressive help; a recap naming each step's help; and author tools (a generated JSON
Schema, the Author catalog view, Validate and preview, Ctrl+Alt+T to the dock). There
are three new bundled lessons, and the author guide builds a lesson from modules and a
fixture with no C++ edits. Checked only in a Linux cloud container (GCC with
conda-forge Qt 6.8.3, Xvfb xcb, Mesa llvmpipe): units (all tutorial suites pass) and the
routes `tutorial-practice`, `tutorial-author` (100% and `QT_SCALE_FACTOR=2`),
`tutorial`, `tutorial-exercise`, `tutorial-tube` and `ide-session`
([evidence](validation/tutorial-practice/checks.txt)). Blocked on Windows: the native
builds, the native route runs, per-monitor DPI, the package, and the `bin/` copies
CLAUDE.md requires. The milestone-1 mockup is still waiting for your review.

Console completion (2026-11-28, D-245) also receives live model names that
exceed the detailed symbol budget. [Native checks](validation/console-model-names/checks.txt).

Workspace redesign (2026-11-27, D-244, branch `feat/desktop-workspace-redesign`,
six stages): a shared workspace bar under the menu bar, the Evolve panel rail
and drawer, Design's document strip and wrapping task row, Apply and open
Evolve with a tracked request, then icons, focus, short-window and large-text
layout, announcements and documentation. On Linux (Xvfb, llvmpipe) the
control ledger keeps every baseline control (302 cheaper, none costlier or
missing), the new navigation and visual routes pass 177/177 and 231/231 at
100-200% scale, and none of the 135 regression routes fails a check that
passes on base. Native Windows review passed the pinned builds, GUI units, CLI smoke and
the seven workspace regression routes. See the [native checks](validation/workspace-redesign/native-review.txt).
Physical moves between monitors remain unverified.
[Evidence](validation/workspace-redesign/README.md).

Editor workspace (D-238, branch `fe-ide` in worktree `evolver-ide`): Tasks 1-37
done; checkpoint F recorded and taken as approved on 2026-11-19, with the
ribbon labels refitted at 1600 px. The Editor replaced the Author workspace,
the Program dock and the Source dock; the Author routes were retired (13),
ported to `ide-port-*` routes in six batches (Task 34.1-34.6) or adjusted
(Task 34.7; channel-physics keeps physics-only failures that belong to the
capillary-channels campaign). Coverage moved to the Editor (authoring 77/77
plus 4 reviewed exclusions, operational 213/213, Task 35). Task 38: all 126
routes in the full batch pass after three route fixes (channel-physics as
above); numerics and coverage pass; the package is staged (installer sha256
c1cc4c6f..., not published). The self-test install (this machine already has
an install under the same AppId) and the top-level licence file wait for the
user ([evidence](../ide/validation/ide-task-38/checks.txt)). See
[the plan](../ide/2026-11-04-fe-ide-plan.md).

Critical-point tools (2026-11-26, D-243). RESULTS > STABILITY adds Classify
point (Newton check, inertia, Ritz values, residual), Modes, Perturb and
relax, and λ_min tracking; STUDY > MONITOR adds a Convergence monitor; the
regime map can be coloured by point type, live while it runs. The D-170
threaded refusal is lifted after a re-run, and the Fluid gap probe puts the
surface back. Engine checks on catbody, cat.fe, slidestr and a generated tube;
unit suite 9802 passed with the 32 failures already present in this container.
The new --verify-critical-point route passes against the real engine built on
Linux (offscreen), and the Fluid Results and channel routes pass apart from
the hardware OpenGL checks; the channel run found that Check stability skipped
the gap handling on a gap study with no candidate pins, now fixed.
[Evidence](validation/critical-point/checks.txt).

Editor math view (2026-11-25, D-242): rendered, editable header expressions; Tasks 1-9 in [the plan](../ide/2026-11-25-math-view-plan.md).
Task 9 gates it with `--verify-ide-math` ([evidence](../ide/validation/math-task-9/checks.txt)); the captures wait
for the user's approval. Follow-ups, not scheduled:
- Spans v1 leave raw: expressions continued over several lines, `#define` bodies, `.cmd` scripts,
  `[ ]` indexing (`x[1]`) and element attributes.
- Zoom: the overlay fonts ignore `SCI_GETZOOM` (`gui/ide/feeditor.cpp:845`, `:932`); on SCN_ZOOM clear the
  cache and scale the fonts.
- Tab stops: tabs are drawn and hit-tested as `tabWidth()` spaces, not the next stop (`feeditor.cpp:625`, `:931`).
- Selection: the line background is all or nothing on the painted part (`feeditor.cpp:915-919`).
- Refresh cost: `refreshMath` walks the whole document after every edit pause (`feeditor.cpp:841-882`);
  refresh only the dirty range (100grain.fe).
- Settings: the other Editor keys use a bare `QSettings()` with no organization set, so they are never
  saved (`ide/layout` editorworkspace.cpp:204, :206; `ide/minimap` :341, :1800; `ide/recent` :471, :473;
  bookmarks :557, :1389-1390). Only `ide/math`/`ide/math_last` use the named store (Task 9).

Capillary plug controls (2026-11-19, D-240). Catalog 1.33 adds
single-point existence measurements with a supplied seed datafile. Four
AR 3, 60° control runs kept their rim mesh and passed production geometry,
stability and fresh CLI replay. The two end-drop controls also replayed.
The 40° proximity bracket remains mesh dependent. Native GUI regression
results and the circular fixture watchdog failure are recorded in
[the validation log](validation/cc-plug-rerun/checks.txt).

Task47 supplemental map schema repair (2026-11-10, D-239): catalog1.32
advertises the existing job response and synchronous energy summary through
strict alternatives. Both native builds,250 unit suites/9415 checks,
official-SDK checks of both stages and nine malformed responses, all11 MCP
conformance groups, native MCP equivalence57 checks and unchanged CLI smoke
pass. All10 production map table hashes remain unchanged. SELF-REVIEW;
independent review pending. [Evidence](../fluid/validation/cc-task-47-map-schema/checks.txt).
The Task47 campaign still requires its map replays and comparisons within
the unchanged200h/6-engine/16GB/20000-point budget.

Task47 supplemental replay repair (2026-11-08): warm-fallback records now
freeze the accepted starting mesh and retain hashed cold-attempt artifacts.
CLI replay validates these inputs, isolates literal output destinations and
streams verbose transcripts within the disk budget. The fixed1e-12 comparison
is unchanged. Legacy warm records without frozen inputs require regeneration.
Both native builds,250 unit suites/9407 checks,24 focused replay checks,
CLI smoke and native MCP equivalence57 checks pass. Two newly recorded warm
points and the previously output-limited sleeve80 point pass fresh CLI replay;
original primary/auxiliary source hashes remain unchanged. SELF-REVIEW;
independent review pending. [Evidence](../fluid/validation/cc-task-47-replay-repair/checks.txt).
The research campaign still needs replacement evidence and its circular map.

Task 47 supplemental repair F-47D (2026-11-04): interface self-proximity now
detects crossing facet interiors and close edges. The native known-answer
theta30 plug boundary passes at the unchanged 0.05 V* tolerance; all three
reported route runs pass fresh CLI replay at 1e-12. Both native builds,
250 unit suites / 9389 checks and CLI smoke pass. The event remains advisory;
solver, protocol and thresholds are unchanged. SELF-REVIEW; independent review
pending. [Evidence](../fluid/validation/cc-task-47-F47D/checks.txt).
The research campaign remains in progress with fixed tolerances.

Capillary channels through Task 46 implemented (2026-11-03, D-235): prism Tube
walls, five starting shapes, design Checks, the interface classifier and
events, existence continuation, two-stage regime maps (MCP `regime_map_run`
and STUDY > MAP > Regime map with the RESULTS > REPORT > Map view), and
templates 16 (flattened tube) and 17 (elliptic tube, Problem 5). G-CC4 passes
at all four angles ([Task 30 evidence](../fluid/validation/cc-task-30/checks.txt));
F-30A, F-30C and F-30D stay open. Checkpoints B and C were approved by the user
on 2026-11-03 ([B](../fluid/validation/checkpoint-B/),
[C](../fluid/validation/checkpoint-C/)). Routes `channel-authoring` and
`regime-map` pass; templates 16 and 17 pass the scoped template route with a
CLI replay difference of 0. Reviews of Tasks 41-46 are SELF-REVIEW; independent
review pending. Next: the campaign (Tasks 47-51), stopping for the user's
existence review after Task 49. The full regression batch, numerics and package
run once in Task 52.

Fluid statics free seeds (2026-11-26, isolated branch fluid-statics-solid-seed).
Place fluid takes a convex construction extrusion as a reusable free seed.
The real-window closed prism and finite circular Tube gates recover the
unit-volume sphere and match fresh CLI replay. Attached placement remains
open. [Validation](validation/fluid-statics-solid-seed/checks.txt)

Earlier: capillary channels core through Task 18 (2026-10-31): prism
walls/fields, five starting shapes, volume ramps and pure design health checks.
D-236 fixes fillet sectors; D-237 marks explicit symmetry intent for advisory
health warnings.
See [the plan](../fluid/2026-10-23-capillary-channels-plan.md) and
[research scaffold](../../research/jaron-2008/README.md). Review and actual
validation results are recorded in [Task 18 evidence](../fluid/validation/cc-task-18/checks.txt).

MCP product correction D (2026-10-29,D-149): unchanged workflow styles
are no longer repolished; phase-only private-sweep updates retain Sweep widgets
and current status/selection. Same-source nativeDPR1.5 probe:20->0 style events,
3->0 unchanged-row widget replacements,101->59ms heartbeat gap. Both
pinned builds,209suites/8270checks, four new native regressions,workflow/
fluid-sweep/fluid-vanes Parallel1/Retry0 and exact CLI smoke PASS. Active gap
48ms/stdout-drain24ms against unchanged100ms. No engine/numerical/
science/config changes. Original failed release retained; fresh full Task83
required. SELF-REVIEW; independent pending.
[Evidence](../agent/validation/mcp-product-d/checks.txt).

MCP product release refresh blocked (2026-10-29): D-228/D-229/D-230
and D-234 included. Both pinned builds,209suites/8270checks,protocol/SDK11,
numerical9 exact/strict22/smoke PASS. Full131 native routes,Parallel1/Retry0:
130 PASS; fluid-vanes258/260 FAIL at unchanged100ms event-loop gates
(active530ms,stdout-drain112ms). Critical37/agent41/attach55 PASS. Coverage,
staging and portable checks NOT RUN after the failure; no current release
qualification. Separate bounded correction required before fresh Task83.
Science/config/budgets/tolerances preserved. SELF-REVIEW; independent pending.
[Evidence](../agent/validation/mcp-product-release-blocked/checks.txt).

MCP product review correction C (2026-10-29,D-234): numerical query
replies no longer accumulate in ordinary desktop event retention. Native
baseline reproduced the issue;25 repeated attached reads now retain no extra
events. Existing10000/4MiB guards and source/framing checks unchanged.
Both builds,focused18/all209-8270-0fail,SDK11,agent41+attach55 Retry0 and
exact CLI smoke pass. First release batch interrupted for this correction;
fresh full ordered refresh follows. Research/config unchanged. SELF-REVIEW;
independent pending. [Evidence](../agent/validation/mcp-product-c/checks.txt).

MCP product completion B (2026-10-28,D-234): catalog1.28 numerical
state/study/topology/sweep/export reads use matched complete profile replies;
ordinary GUI cache and History stay unchanged. No-model/summary/legacy
compatibility retained. Both pinned builds,focused18/all209-8270-0fail,SDK11+
profile checks,strict22,native agent/attach/critical-fill Retry0 and exact CLI
smoke pass. Original SDK regression and stale-baseline helper failure retained
and corrected. Research paused;465files/config preserved; no scientific
qualification. Full ordered release refresh next. SELF-REVIEW; independent
pending. [Evidence](../agent/validation/mcp-product-b/checks.txt).

MCP product completion A (2026-10-28,D-234): bounded read-only numerical
state queries implemented; default query selection retained. Exact F1 source
load/query returns all34parameters/6quantities/1constraint without truncation.
Malformed/stale/combined-profile refusals, oversized numerical truncation,
both pinned builds,208suites/8252checks,protocolCTest2/Python22/realengine,
SDK11 and byte-identical before/after CLI smoke pass. Client adoption B is
next; full release refresh follows the final product change. Research paused;
no scientific execution or qualification. SELF-REVIEW; independent pending.
[Evidence](../agent/validation/mcp-product-a/checks.txt).

Release refresh after F1A/F1B (2026-10-27): D-228 recovery, D-229
engine-hours, D-230 conjugate gradients, D-232 Hessian and D-233 fixed-scale
window included. Both pinned builds,208suites/8252checks,protocol/SDK11,
nine exact numerical fixtures,strict22default bytes and CLI smoke PASS.
All131 native routes PASS,Parallel1/Retry0,critical-fill37/37,everyexit0.
V14 80/80authoring,211/211operational; fresh package/all195
manifest hashes/fourcurrentexes and portable MCP1.27/GUI22 PASS. No install
or publication. F1 scientific execution NOT RUN, exact packet approval still
required. SELF-REVIEW; independent review pending.
[Evidence](../agent/validation/P9/checks.txt).

Task66 F1 prerequisite B (2026-10-27,D-233): Study experimental fixed-scale
window control complete, with three-way conflict refusals and exact Undo.
Both actual-DPR1/2 screenshots explicitly approved. Both builds,208suites/
8252checks,SDK11,strict22 and CLI smoke pass. Native DPR1critical37/37+
attach51/51,DPR2critical37/37 pass,Retry0/individualexit0. All new controls
restore the original default-off physics fixture before its unchanged job.
Research files/budget unchanged; F1 remains scientifically unqualified.
Full ordered Task83 refresh is next after these final product changes.
SELF-REVIEW; independent review pending.
[Evidence](../agent/validation/task66-f1b/checks.txt).

Task66 F1 prerequisite A (2026-10-27,D-233): experimental fixed-scale
window document/generator/backend and shared MCP editing complete. Catalog1.27;
strict/default/conflict/refusal checks, real-engine window fixtures and disposable
F1 backend/CLI integration pass. Both builds,208suites/8252checks,SDK11,strict22,
native agent41/41+attach51/51 and smoke pass. Initial fixture-only invalid-source
failure retained and corrected without product change. Scientific usage unchanged;
no F1 scientific qualification. GUI integration B remains next; full Task83 release
refresh is stale after this product change. SELF-REVIEW; independent pending.
[Evidence](../agent/validation/task66-f1a/checks.txt).

Release refresh after H1A/H1B (2026-10-27): D-228 recovery, D-229
engine-hours, D-230 conjugate gradients and D-232 experimental Hessian controls
included. Both pinned builds,205suites/8146checks,protocol/SDK11,nine exact
numerical fixtures,strict22default bytes and CLI smoke pass. All131 native
routes pass,Parallel1/Retry0,critical-fill26/26,individual exits0. V14 80/80
authoring and211/211 operational; fresh package and195manifest
hashes/executable identities; portable MCP1.26.0 and GUI22/22 pass. Initial
overlong evidence path was corrected before the completed full matrix; original
partial attempt retained. No product/assertion/tolerance/budget change.
H1 scientific execution remains unrun and needs later exact-packet approval.
No install/publication. SELF-REVIEW; independent review pending.
[Evidence](../agent/validation/P9/checks.txt).

Task66 H1 prerequisite B (2026-10-26, D-232): shared MCP set_study and
experimental Study checkbox complete; exact DPR1/2 screenshots approved.
Catalog1.26 and the guide document the bounded unqualified schedule and atomic
conflict refusals. Both pinned builds,205suites/8146checks,SDK11+real outline,
strict22 defaultbytes and CLI smoke pass. Native actualDPR1/2 critical-fill26/26
and DPR1 attach51/51 pass with Retry0. The original null-exit wrapper failure
is retained; audited DPR1 passes were preserved and only pending DPR2 used
corrected native shell exit capture. No product correction or assertion change.
H1 scientific execution is unrun and needs later exact-packet approval.
Task83 remains stale; its full refresh is next after these final product edits.
SELF-REVIEW; independent review pending.
[Evidence](../agent/validation/task66-h1b/checks.txt).

Task66 H1 prerequisite A (2026-10-26, D-232): optional document setting and
bounded generated Hessian approach implemented for spherical gas/DomedTank.
Unsupported geometry and conflicting conjugate-gradient settings refuse
emission. Both pinned builds, 205suites/8130checks, focused H1/JSON/film,
SDK11, CLI smoke and strict22 default bytes pass. A disposable actual R3.1 H1
design generates; no H1 solve or physics qualification is claimed.
Prerequisite B (MCP/GUI editing and native integration) is next, already
authorized. The Task83 release package is stale and requires the full refresh
after the final product change. Scientific execution still needs the later
exact-packet approval. SELF-REVIEW; independent review pending.
[Evidence](../agent/validation/task66-h1a/checks.txt).

Release refresh after Task65 (2026-10-26): D-228 recovery, D-229 engine-hour
accounting and D-230 conjugate-gradient controls included. Both pinned builds,
203suites/8082checks, protocol/SDK11, nine exact numerical fixtures, CLI smoke
and all131native routes pass with Parallel1/Retry0, critical-fill21/21 included.
V14 is211/211 operational and80/80 authoring. All195fresh package hashes
and current executable identities match; portable MCP1.25.0 and GUI22/22 pass.
Earlier107ms Stop failure and two loaded-GPU reproductions are preserved.
Private completion retains Report controls, and hidden auxiliary Report
controls are built on first selection. Targeted61ms and full ordered checks
pass with unchanged100ms assertions; all earlier failures are preserved.
No numerical/model/protocol/default output changes. No install/publication. SELF-REVIEW;
independent review and scientific campaigns remain pending.
[Evidence](../agent/validation/P9/checks.txt).

Post-Task65 Stop responsiveness correction: private sweep completion retains
the applied Report controls, while hidden auxiliary Report controls are built
on first Report selection. The unchanged100ms gate passes at61ms in the
targeted actualDPR3 child, completion33ms. Both pinned builds,203/8082unit
checks, protocol/SDK11, strict22default bytes, numerical9exact, CLI smoke and
all131native regression routes pass on the same frozen candidate. Initial
107/106/108ms and loaded-GPU/diagnostic failures remain retained. No numerical,
model, protocol or default output changes. SELF-REVIEW; independent pending.
[Evidence](../agent/validation/finalize-83-post65-stop/checks.txt).

Release refresh incomplete (2026-10-26): p65h stopped after129started route
directories because the factor1.5 Design-layout child failed three Esc/focus
checks, reporting focus none. Source/binary provenance and pre-matrix checks
pass; no complete131summary or package. A separate validation controller
overlapped the batch; exact focus owner/cause is unestablished. Only our owned
processes stopped. Wait for that controller, then original isolated layout
verification before any new full run or code fix. No assertions or tolerances
changed. Earlier p65f144ms and invalid-p65g evidence remain preserved.
[Evidence](../agent/validation/P9/checks.txt).

Release-validation continuation (2026-10-26): p65g was interrupted after
69started route directories because a source-restoration timestamp left the
GUI binary instrumented. Invalid artifacts are preserved. A forced verifier
compile/relink and positive/negative binary-marker checks now prove the actual
candidate is restored. Fresh p65h validation is RUNNING; the last complete
matrix still failed144ms against100ms. No release or correction commit yet.
[Evidence](../agent/validation/P9/checks.txt).

Post-Task65 correction release refresh incomplete (2026-10-26): both pinned
builds,203unit suites/8082checks, protocol/SDK11, nine exact numerical fixtures,
CLI smoke and strict22default bytes pass. All131 native routes completed with
Parallel1/Retry0:130PASS,1FAIL. Fluid-vanes259/260 fails its original active-run
100ms gate at144ms; cause unestablished. Physical acceptance, independent
engine/CLI comparisons and all scale children pass, including Stop maxima
44/58/62ms. The candidate retains the Report on private completion and builds
hidden auxiliary controls on first selection; it remains uncommitted.
Coverage/staging/portable checks NOT RUN; strict finalizer refused completion.
Task76's approved research-only commit087f0e03 did not alter this frozen GUI
candidate. Earlier failure records and superseded release evidence are retained.
No release PASS, install or publication. SELF-REVIEW incomplete; independent pending.
[Evidence](../agent/validation/P9/checks.txt).

Post-Task65 release refresh incomplete (2026-10-25): D-228 recovery,
D-229 engine-hour accounting and D-230 conjugate-gradient controls included.
Both pinned builds,203unit suites/8082checks, protocol/SDK11, nine exact
numerical fixtures and CLI smoke pass. Full131-route native matrix has
130PASS and1FAIL with Parallel1/Retry0; critical-fill21/21 passes.
Fluid-vanes259/260 fails: scale2 child reports partial Stop event-loop107ms
against unchanged100ms limit (actualDPR3). Root cause remains unestablished;
a bounded investigation reproduced GPU/frame stalls under99% GPU load.
Diagnostic-only code was reverted; product source remains unchanged. An
unchanged child is now running after removing an agent-added readiness
heuristic that delayed testing after the saturated GPU workload ended. A
fresh ordered refresh remains gated on its actual unchanged assertions. Coverage, fresh staging and portable
checks NOT RUN. Earlier completed package evidence below is superseded.
No install/publication. SELF-REVIEW incomplete; independent pending.
[Evidence](../agent/validation/P9/checks.txt).

Study conjugate-gradient controls complete (2026-10-25, D-230): checkbox
and MCP set_study boolean are implemented, catalog1.25.0. Both pinned builds,
203unit suites/8082checks,SDK11,strict22defaultbytes and CLI smoke pass.
Critical-fill21/21 passes at actualDPR1 and2; same-output agent-attach51/51
passes. Both displayed full-window captures received the user's go-ahead in
response to the screenshot approval question; Task65 is complete. Early
helper/DPR configuration failures are preserved. SELF-REVIEW; independent
pending. Task66 certification and a
fresh Task83 release refresh remain required.
[Evidence](../agent/validation/finalize-65/checks.txt).

Study conjugate-gradient document/generator option (2026-10-25, D-230):
`study.conjugate_gradient` is default-off and omitted when false. Supported
volume schedules enable it during approach, then use plain gradient for the
final40steps and unchanged convergence loop. Cylinder/box contacts, films and
specialized Zero(vane) schedules refuse it. Both pinned builds,203unit suites/
8076checks,SDK11,CLI smoke and strict22old/new default outputs pass. The initial
BoxTank fixture corner-contact failure is preserved with its correction.
SELF-REVIEW,independent pending. Task65 controls and Task66 real-engine
certification remain pending; no research result is certified by this option.
The preceding Task83 package must be refreshed after final product changes.
[Evidence](../agent/validation/finalize-64/checks.txt).

MCP finalization release refresh (2026-10-25): both pinned builds, all202
unit suites/8047checks, protocol CTest and Python harnesses, SDK11, nine exact
numerical fixtures and CLI smoke pass. The full131-route native matrix passes
serially with Retry0, including critical-fill. V14 reports211/211 operational
and80/80 visual rows; all195 package manifest hashes and current executable
identities match. Portable GUI22/22 and MCP pass with Windows-only PATH.
D-228 interrupted-run recovery and D-229 engine-hour accounting are included,
as is D-231 cursor-held drag stabilization. D-230 is reserved, not built.
Earlier failures remain recorded, including the transient research-ui fixture
save repaired in a separate verifier-only card. No install or publication.
SELF-REVIEW; independent review and scientific campaign completion pending.
[Evidence](../agent/validation/P9/checks.txt). Later product changes require refresh.

D-227 convergence workload prerequisite (2026-10-24): Study and MCP `set_study`
now expose optional `convergence_iterations`, default2000, separately from
pre-refinement warmup. The final energy criterion is unchanged; exhaustion does
not certify convergence. Default JSON omits the key, and22pre-change/new template
and research outputs match strictly. Pinned builds,202unit suites/7758checks,
SDK10,critical-fill18,capture51,layout163 and portable22pass;195package hashes match.
The compiled guide correction was rebuilt and rechecked. SELF-REVIEW, independent
pending. Task47 still requires actual scientific convergence/replay/captures;
checkpointD remains unapproved. [Evidence](validation/convergence-limit-2026-10-24/checks.txt).

MCP capture prerequisite (2026-10-24, D-226): `viewport_capture` saves the actual
attached viewport and named camera with PNG/sidecar hashes, output policy and
explicit display-only provenance. Images are bounded to1024 and returned only
on request; headless refuses. Native Front/Isometric actualDPR1 and2 routes pass
51/51 each, including the complete attach/equivalence gate. Full201unit suites /
7734checks,SDK10,smoke,Navigation142,ResearchUI27,Files84,Agent41,Automation30 and
portable22 pass;195package hashes match. Initial long-path Files and Agent
fixture failures are preserved; the latter now loads an unchanged sample from
the explicitly granted project, without widening production policy. Task47
remains incomplete at its fixed convergence gate; real research attachment
still needs consent. SELF-REVIEW, independent pending.
[Evidence](validation/mcp-capture-2026-10-24/checks.txt).

Stop prerequisite correction (2026-10-23): visible form repaint batching and
Sweep-only private progress refresh resolve the measured rebuild stalls. A
controlled single700ms client stall reproduces the truncated-frame symptom:
the bridge fills its128-frame queue while the OS process is still alive.
Verifier PNG encoding now runs on immutable images in a worker; engine events
and the responsiveness probe resume before encoding. Bridge limits and all
physics/assertions remain unchanged. Final native actualDPR1/1.5/2/2.25/3 routes
pass154/154 each, maximum63/53/76/67/52ms against100ms; cleanup and exact applied
isolation pass. Full201unit suites/7725checks,SDK10,smoke,seven affected native
routes and portable22checks pass;195package hashes match. Five correction rounds
total; SELF-REVIEW, independent pending. Task46 is ready to resume, not complete;
checkpointD remains unapproved. [Evidence](../agent/validation/stop-gate-continue-2026-10-23/checks.txt).

MCP diagnostic resume (2026-10-23): independent typed-Engine replay of the
retained W4 source exits0, final energy5.7336536853490347 (same as the earlier
fresh CLI). The original native factor2/actualDPR3 route now passes finalized
row retention, one-seed Stop, child cleanup and exact applied-state isolation;
the control-frame failure did not recur. It still FAILS the fixed100ms gate:
171ms in progress paint/wait,152/153checks. Temporary pretermination tracing
was removed and the unchanged production GUI rebuilt. No correction or Task46
completion claimed; both timing and the intermittent frame finding remain open.
SELF-REVIEW; independent pending. [Evidence](../agent/validation/stop-gate-resume-2026-10-23/checks.txt).

MCP resume (2026-10-23): traced the Stop stall to rebuilding a covered Study
tab; refresh now retains inactive forms and attaches completed forms once.
The unchanged100ms timing gate passes at actualDPR1/1.5/2 and the finalDPR3
diagnostic, but acceptance remains BLOCKED: the first private seed closes a
truncated control frame before Stop, causing the one-seed assertion to fail.
Its retained input completes in fresh CLI; root cause is unproven. Source PDF
restored and hash verified; Task46 stays partial and checkpointD unapproved.
Builds,201suites7725checks,SDK10 and portable22 pass. SELF-REVIEW; independent
review pending. [Current evidence](../agent/validation/stop-gate-2026-10-23/checks.txt).

D-225 vane extension (2026-10-23): polygon/finite/unequal coaxial profiles and
MCP polygon authoring implemented in fbf65e55/dc81868e. Final201unit suites,
7725checks,SDK10,15unchanged template files and74native checks at each actual
DPR1/1.5/2 pass. Acceptance remains BLOCKED by the legacy Stop100ms gate,
also reproduced on the pre-feature packaged GUI at128ms. No timing tolerance
or required gate changed. [Current evidence](../agent/validation/vane-extensions/README.md).
SELF-REVIEW; independent review pending. User requested stopping after this
prerequisite; Task46 remains partial, no next campaign card started. CheckpointC
was explicitly approved; historical approval states below describe their own time.

Task43 revision6 (2026-10-23): traced Autosave request3/dump as the owner of
revision3. Scoped fixture autosave suspension resolves the false isolation
failure; production autosave unchanged, separate checkpoints route passes.
Exact PID/generation/revision/full-state equality and zero outgoing controls
pass16checks at actualDPR1/1.5/2;8freshCLI energies identical, unchanged physics
tolerances. Native/Qtbuilds,198suites7663checks,SDK10,affected regressions,
194packagehashes and portable22checks pass. CheckpointC refreshed with30current
native captures, validationPASS/userapprovalPENDING; SELF-REVIEW,independent
reviewpending. Earlier failures retained in mcp-task-43/checks.txt. No campaign
or release approval, install or publication is implied. Historical status follows.

MCP release work (2026-10-23): Task51 actual stdio attachment passes38checks,
including18/18 exact generated outputs and Stop cleanup of an executing private
worker. D-223/D-224 fix generated identity and caller arithmetic differences;
fixed physics gates and fresh CLI comparisons pass. Task52 guides, research
skill and local MCP configuration are committed;198unit suites/7663checks pass.
Task53 stages MCP and agent guides with194verified manifest hashes;portable
GUI22checks and portable MCP/default engine/guides pass. Protocol2/2,
real-engine57groups,SDK10groups and CLI smoke pass;coverage211/211 and80/80.
The broad128-route batch is running. Full release validation remains incomplete:
critical-fill was excluded under the user's next-session deferral of Task43.
Checkpoint C stays BLOCKED by isolation revision2->3 and missing finalDPR1.5/2.
Next session: capture user-engine History/control requests across the baseline
and identify the revision3 owner before a further fix. The six existing Task43
files remain uncommitted. Campaign46 is partial;47-50 need the source PDF and
MATLAB MCP access. Checkpoint D report explicitly lists27targets NOT RUN.
Optional54 is NOT RUN because client support for that revision is unestablished.
All reviews are SELF-REVIEW; independent review pending. No release published
or installed. Evidence:planning/agent/validation/P9/checks.txt and checkpoint-C/D.

MCP Task45 (2026-10-23): Figures review and Connect dialog implemented.
Native Research27eachDPR1/1.5/2,Agent40each,Acceleration26each,Actions70,
full195suites7650checks,package/portable22 PASS. Trace approvals bind reviewed
bytes; Connect verifies current catalog1.17 from the actual target. SELF-REVIEW
(two rounds); independent pending. Checkpoint C packet indexes24captures but is
BLOCKED by Task43 isolation FAIL and missing finalDPR1.5/2 captures. No campaign
or checkpoint approval claimed. Evidence planning/agent/validation/mcp-task-45/.

MCP Task44 (2026-10-23): RESEARCH task tab and file-watched project dock,
producer filters, reviews/discrepancies, Agent prompt and shared report build.
Native Research14eachDPR1/1.5/2,Design127,Actions70,Agent40,portable22 PASS;
full195suites7650checks PASS. Evidence planning/agent/validation/mcp-task-44/.
SELF-REVIEW; independent pending. Task43 isolation gate still BLOCKED.
Task45 Figures/Connect next; checkpoint C incomplete.


MCP Task42 (2026-10-22): FLUID > Acceleration replaces the gravity section
with uniform/orbital controls, SI orbit inputs, orientation/CM, coefficient
and tidal model. Advisory references use shared orbit helpers; energy text
comes from the current generation cache. Field directions are display only.
Final native DPR1/1.5/2 routes26each,GG109/results207/templates294/actions70/
bridge48 checks PASS;full195suites7618checks PASS;package/portable22 PASS.
Evidence:planning/agent/validation/mcp-task-42/checks.txt. Task43 next;
Task45 checkpoint and Task51 full attach/equivalence remain required.
SELF-REVIEW;independent review pending.

MCP Task41 (2026-10-22): Agent dock/chip exposes consented client/project,
budget usage, pending questions and bounded completed-call log. Pause queues
new calls; Stop cancels the latest unfinished job; Revoke removes access.
Native hardware Agent41/actions70/bridge49/shell25 checks PASS;full194suites
7608checks PASS. SI-fixture prerequisite preserves dimensionless new defaults.
Evidence:planning/agent/validation/mcp-task-41/checks.txt. Task42 next;Task45
DPI and Task51 attach/equivalence gates remain required. SELF-REVIEW,independent
review pending.

MCP Task40 (2026-10-22): Preferences > Automation enables the GUI host with
named consent (native relay PID), session-scoped grants, project roots and
budgets. Optional execution/overwrite approval and shared elicitation/trusted
fallback questions are wired; revocation preserves the user engine. Interactive
design generation runs in bounded workers and commits through normal Undo.
Isolated builds/smoke,192 suites/7575 checks,SDK10/10,hardware-window automation29,
actions70,bridge48 and shell25 PASS. Package/installer rebuilt with hashes;
no installation. SELF-REVIEW after2 fix rounds;independent review pending.
Evidence: [Task40](../agent/validation/mcp-task-40/checks.txt).
Task41 Agent dock and Task51 attachment/equivalence gates remain;user requested
stop after40. User concurrent edits preserved and excluded from task commits.

MCP Task39 (2026-10-22): ShellWorkspace registers attached session `gui`,
uses the shared dispatcher and Design Undo, and waits asynchronously up to
30 seconds for user commands/dialogs. Boundary ownership protects cancellation
and the stdout drain from later user commands. Isolated BASE+task validation:
native/Qt builds, smoke, 190 suites/7531 checks, SDK9/9, bridge48/48 and
shell25/25 PASS. Concurrent user edits were preserved; the earlier shared-tree
112 unit failures and executable lock are retained in the task report.
SELF-REVIEW; independent review pending. Consent/host wiring is Task40;
the real-window attachment/equivalence gate remains required in Task51.
Evidence: [Task39](../agent/validation/mcp-task-39/checks.txt).

Console aids D-221 (2026-10-22): the console line now shows gray ghost
completions (history, then the engine's keyword tables, evhelp topics and
published model names; Tab/Right accepts), Up/Down history filtered by the
typed prefix, a lexical check that underlines unknown statement words and
bracket/string errors in red (orange for unclosed brackets), a hint line, and
red/orange transcript colouring of engine ERROR/WARNING lines. `help <topic>`
keeps the engine's text and adds the manual anchor, mentions and similar
topics; misspelt topics are answered locally; `help <question>` asks Gemini
3.1 Flash-Lite with matching help entries, published state and the transcript
tail (key from GEMINI_API_KEY or Help > AI help key; never in the repository).
The package keeps the Schannel TLS plugin. New route `console` (serial).
Evidence: [D-221](validation/D221-console/checks.txt).

MCP/research Task38 (2026-10-22): deferred Task24 and Tasks33-38 are complete.
Volume moments, research tools/reports, MATLAB I/O and figure tracing have
their recorded engine/CLI, MATLAB and synthetic-image gates. Private discovery
uses a verified user-only Windows ACL (D-220); the opt-in host and relay have
native pipe/startup tests. Hosting is not yet wired into Shell preferences;
Task39 is the ShellWorkspace adapter, followed by Task40 consent/dock controls.
The Task51 real-window relay/equivalence gate remains required. SELF-REVIEW;
independent review pending. Next user checkpoint is C after Task45.
Evidence: [Task38](../agent/validation/mcp-task-38/checks.txt).

MCP Task32 (2026-10-21): engine element-page topology acquisition and
`topology_get` added to shared design toolset (catalog1.12), with exact applied
study metadata, stale-source checks and asynchronous advisory classification.
The zero-acceleration centred gas sphere at liquidfill0.45 gives one liquid
region/notsevered; sphere/cube energies exactly match freshCLI at fixed1e-12.
Official SDK1.27.1 all8groups now runs in an isolated development environment,
installed with explicit user authorization. Native/Qt builds and smoke pass;
focused35/35 pass; full final suite is recorded in the task evidence. Serial
real-window core102/102 andbridge48/48 pass. Current binaries use the isolated
build-mcp-gui/task-32-runtime/gui/bin output while the user's original GUI
remains open. Unsupported geometry and absent convergence/drain semantics are
explicit; voxel estimates stay advisory. Deferred Task24 is next after review.
SELF-REVIEW; independent review pending.
Evidence: [Task32](../agent/validation/mcp-task-32/checks.txt).
MCP Task 31 (2026-10-21): pure advisory topology classifier added, with
closed gas-mesh parity, 72 contact bins, vane-aware six-neighbour regions,
voxel volumes and drain reachability. The 30 checks pass fixed 2% analytic
volume gates, including centre-aligned barriers, winding and axis changes,
small-region pruning and invalid-input refusals. Native/Qt builds, smoke and
all 173 suites / 7269 checks pass. No tool or GUI exposure in this card;
real-model acquisition and its gate remain Task 32, followed by deferred
Task 24. SELF-REVIEW; independent review pending.
Evidence: [Task 31](../agent/validation/mcp-task-31/checks.txt).

MCP Task 30 (2026-10-21): checkpoint B explicitly approved by the user.
Catalog 1.11 adds analytic orbit/scale/cap/tube/slot helpers and the atomic
`set_acceleration` design operation, preserving expression strings and default
document serialization. Native and pinned Qt builds, smoke, 84 focused checks,
all 172 suites / 7239 checks (including 15 exact template hashes), and final
real-engine stdio checks pass. The real-window gravity-gradient route passes
109/109 with fixed tolerances and fresh CLI replays. Current SDK conformance
is blocked at import by missing Python `mcp`; no groups ran in this environment.
SELF-REVIEW; independent review pending. Task 24 still requires Task 32;
next card is Task 31. Evidence: [Task 30](../agent/validation/mcp-task-30/checks.txt).

MCP/research current (2026-10-21): Tasks 1-23 and 25-29 are complete on
`mcp-research`; Task 24 retains its declared Task 32 topology dependency.
Task 22 adds budgeted fresh-CLI replay; Task 23 adds the pure critical-fill
planner. Tasks 25-26 add the optional acceleration document/orbit inputs and
free-surface gravity-gradient energy, with live coefficient/tidal provenance.
Task 26 passes 98 generator checks, exact pre-change hashes for 15 templates
under explicit fixed ID inputs, 168 suites / 6887 checks, SDK 7/7, four fixed
sphere field integrals within the fixed 1% discretization tolerance, exact
fresh CLI parity at 1e-12, and real-window core/results routes 102/207.
Task 27 adds plane wall gradient fields and fixed plane/pinned constants.
D-217 resolves the card's cubic-flux mismatch and permits matched gradient
BoxTank inner corners while retaining actual rim/unrelated-corner refusals;
the existing display rim geometry defect remains documented outside scope.
Validation: 169 suites / 6960 checks, exact default hashes, aligned/tilted
open/closed analytic fields within fixed 1e-10, fresh CLI parity at 1e-12,
and serial real-window core/results/walls regressions. Fixed constants use
the design field; runtime parameter edits require regeneration of constants.
Task 28 adds exact cubic Fourier wall primitives for cylinders, spheres and
cones, and the existing coefficient-fit path for profile walls. Boundary
energies and curved fixed corners receive the same field. DomedTank sphere
and capsule designs generate with gradient enabled. Curved-wall unit checks
and real open/closed spherical-support physics/CLI checks pass; compact
evidence is linked below. Task 29 passes G-GG0, G-GG1 and G-GG2 after
D-218/D-219: moving BoxTank side integrals, independent analytic closed-wall
references, a regular hemispherical pole gauge and cap/cylinder composition.
Hydrostatic/published slot rises follow B and 2B, with exact fresh CLI replay.
All four wall cases agree within 9.9e-16 against fixed 1e-10. No tolerance
was widened. Checkpoint B packet awaits explicit user approval; Task 30 has
not started. All reviews are
SELF-REVIEW; independent review remains pending. The Task 51 independent
cross-host UUID/byte gate is also still required.
Evidence: [Task 22](validation/mcp-task-22/checks.txt),
[Task 23](../agent/validation/mcp-task-23/checks.txt),
[Task 25](validation/mcp-task-25/checks.txt),
[Task 26](validation/mcp-task-26/checks.txt),
[Task 27](validation/mcp-task-27/checks.txt),
[Task 28](validation/mcp-task-28/checks.txt).

MCP checkpoint A prepared (2026-10-20, D-214): Tasks 1-13 add the research
scaffold, shared MCP core, headless workspaces/pool, stdio host, session/core
tools and registry actions. Official SDK 1.27.1 conformance passes 7/7 groups,
including exact 17-digit fresh-CLI parity, cancellation/recovery, roots and
sandbox refusal. Final native builds, 155 suites / 6426 checks, unchanged
CLI smoke and real-window bridge/external-I/O routes pass. The malformed
UTF-8 suffix found by conformance is fixed and retested. GUI capture/prompt
action contexts remain explicitly unavailable through MCP. Independent
review is pending. User approved checkpoint A on 2026-10-20. Task 14 adds
atomic document-level design operations, preserving expression strings and
document serialization. Its 59 checks, full 156-suite / 6485-check unit run,
native builds/smoke and real-window fluid-core gate pass. The route's stale
ignored CLI artifact was replaced with the rebuilt native CLI; all four
replays then match at 17 digits. SELF-REVIEW; independent review pending.
Task 15 adds atomic feature/role/fill/seed operations using the existing
GUI fill and deletion helpers. Its 45 checks, full 157-suite / 6530-check
unit run, native/Qt builds, CLI smoke and serial Design command route at
scales 1/1.5/2 pass. An initial scale-1.5 menu failure during concurrent
widget tests is retained; the serial route passes unchanged. SELF-REVIEW;
independent review pending. Task 16 adds headless design creation, embedded
document open/save, compact outlines and atomic edits through the Workspace.
Native and Qt builds, 63 design-tool checks, all 158 unit suites / 6593 checks,
CLI smoke, real-engine QCore stdio exercise and the real-window fluid-core
gate pass. The SDK harness is blocked at import by the missing Python mcp
package; no SDK conformance group ran in this environment. The initial
headless link diagnostic and corrected validation-script typo are retained.
SELF-REVIEW; independent review pending. Task 17 adds generated-file export,
budgeted sandboxed disposable validation before Apply, and generated reports
using the GUI parser/converter with published state and source/build hashes.
Native/Qt builds, 40 study-tool checks, all 159 suites / 6633 checks, CLI smoke,
real-engine JSON-lines apply/report/refusal/cancellation checks and the serial
207-check real-window Results gate pass. Cached generate/apply bytes match;
independent cross-host byte equality remains unproven until Task 51 because
the legacy generator assigns random author UUIDs. SDK groups remain blocked
by the missing package. SELF-REVIEW; independent review pending. Task 18 adds
asynchronous jobs, bounded waits, cancellation and applied-design solve jobs
with published boundary progress and cumulative monotonic job-hour accounting.
Native/Qt builds, 36 job checks, all 160 suites / 6669 checks, CLI smoke, real
solve/job/progress/cancellation checks and the 48-check real-window bridge gate
pass. Fresh CLI solve replay matches at 17 digits. Heavy cancellation uses the
existing deadline fallback: retire the owned session, verify child exit, then
recover in a new session. Nested confirmation details remain visible to clients.
SELF-REVIEW; independent review pending. Tasks 19 and 20 add the run store,
cache and parameter sweeps; their committed checks remain under mcp-task-19
and mcp-task-20. Task 21 exports full-precision tables and provenance sidecars.
Completion review found and corrected stale session reads and repeated-query
event retention exhaustion (D-216). Final validation is recorded under
mcp-task-21. The installed SDK 1.27.1 now passes all seven conformance groups;
the earlier environment's import block no longer applies here. SELF-REVIEW;
independent review pending. Next: Task 22.
Evidence:
[Task 14](validation/mcp-task-14/checks.txt),
[Task 15](validation/mcp-task-15/checks.txt).
[Task 16](validation/mcp-task-16/checks.txt).
[Task 17](validation/mcp-task-17/checks.txt).
[Task 18](validation/mcp-task-18/checks.txt).
[Task 19](../agent/validation/mcp-task-19/checks.txt),
[Task 20](../agent/validation/mcp-task-20/checks.txt),
[Task 21](validation/mcp-task-21/checks.txt).
Evidence and rulings: [checkpoint A](../agent/validation/checkpoint-A/checks.txt).

MCP server and research coordination plan prepared (2026-10-20, proposed;
D-214 on approval): an MCP server hosted by the GUI and by `evolver-mcp.exe`,
MATLAB coordination through the MATLAB MCP Core Server and a research project
folder, an orbital gravity-gradient field, critical-fill and topology tools,
and a RESEARCH tab. First target: replicating the Veal 2026 thesis. The
[plan](../agent/2026-10-20-mcp-research-plan.md),
[task cards](../agent/2026-10-20-mcp-research-tasks.md) (Tasks 1-54, sized
for small-context agents) and [prompts](../agent/mcp-research-prompts.md)
replace Part B of the 2026-10-07 agent plan. UI mockups were approved by the
user. Discrepancy D-01 (a possible factor of 2 in the thesis's
gravity-gradient energy) is settled by gate G-GG2 in Task 29. No product
source, executable or package has changed. Next: Task 1 on branch
`mcp-research`.

Sketch interaction fixes implemented (2026-10-19, D-213): constraints can be
chosen before geometry; dimension picks show persistent markers and a moving
dimension preview with click/drag placement; accepting a feature preserves
the preview camera, including the first Extrude. Native builds, 6301 unit
checks, CLI smoke, Design interaction 120/120, sketch tools 179/179, Design
commands 305/305 and workspace 127/127 pass. Sketch remains 460/461 with the
previously recorded VF6 free-point drag failure; the requested dimension drag
passes. A local installer and 188-file manifest are rebuilt; staged package
verification passes 22/22. Install/uninstall was not run. Evidence:
[checks](validation/sketch-interaction-20261019/checks.txt).

Visual audit fixes implemented (2026-10-19, D-211): the
[plan](2026-10-18-visual-audit-fix-plan.md) and
[prompts](visual-audit-fix-prompts.md) fix VA-01..VA-21 from the
[2026-10-18 audit](reviews/2026-10-18/HANDOFF.md) plus VP-1..VP-7, in phases
VF1-VF6 (Tasks 1-27), on branch `visual-audit-fixes`. Evidence:
[VF1](validation/VF1.txt), [VF2](validation/VF2.txt),
[VF3](validation/VF3.txt), [VF4](validation/VF4.txt),
[VF5](validation/VF5.txt) and [VF6](validation/VF6.txt).
VF6 records the full 121-route inventory, exact numerical comparison,
coverage and local package. Regression acceptance remains limited by the
recorded failures, including the Sketch drag check and frozen W2 physics
gate. Independent review and user screenshot approval remain pending.

Zero-thickness vanes implemented (2026-10-18, D-207-D-210): Tasks 1-22 of
the [zero-vane plan](../fluid/2026-10-16-zero-thickness-vanes-plan.md) are on
branch `zero-vanes` (not merged or pushed). Obstacle / Zero (vane), the
derived window constraints, fill-fraction extrusion, the Gas seed map,
presets and saved variants, and disposable-engine seed sweeps with audited
centroid ranges all work through production controls. The full inventory passes
120/120 routes, units 141 suites / 6199 checks, protocol CTest 2/2, the mock
harness and 56 real-engine groups, coverage 203/203 and 80/80, and CLI smoke.
The ZV1 CLI/engine replay passes 28/28. The production W2 sweep at fill 0.80,
Bo 0.3 meets the frozen reference (E 5.42016704, liquid z -0.02833).
Fixes outside the plan are recorded in D-210: a bound on live-frame cost in
`src/bridge.c`, typed `u N`/`V N`/`g <expr>`, and repaired corpus/save routes.
Open items: final user acceptance and the ZV3 capture approval; independent
review of all tasks (self-reviewed only); a 147 ms partial-Stop gap at DPR 3
(150% display with QT_SCALE_FACTOR 2), recorded as a known limit by user
decision; the unresolved Phase A fills, vertical pushes and mesh study; the
deferred reference-file rename. The package is built locally
(`build-package-zero-vanes`) and is not published. The installer self-test
was not run because it would replace the registration of the installed copy.
Evidence: [ZV4](../fluid/validation/ZV4.txt).

Zero-thickness vane implementation plan prepared (2026-10-16, D-207-D-209):
the selected workflow is vane-plane sketch > Obstacle / Zero (vane), with a
Gas seed map, presets and saved variants. The
[new Tasks 1-22 plan](../fluid/2026-10-16-zero-thickness-vanes-plan.md) and
[execution prompts](../fluid/zero-vanes-prompts.md) define ZV1 generator/CLI,
ZV2 Design controls, ZV3 isolated seed sweeps and ZV4 release validation.
Tier A code is transcribed in full; generator and UI implementation have not
started. The [probe receipt](../fluid/validation/ZV-plan-probe.md) records
W2/Bo0/fill 0.80: E 5.5805880189 and liquid z -0.0020125008 meet the
0.5% / 0.01 RD comparison, but mesh ratios and convergence fail the row audit.
This remains a ZV1 physics blocker. The user committed the planning baseline
as `082632cf`; implementation continues on branch `zero-vanes`. Task 1 retains
the existing decisions and continuation links without duplication. Next: Task 2
(VaneSet); do not resume the older ring-only Phase C instructions. No product
source, executable or package has changed for zero vanes yet.

Live geometry (2026-10-16, D-204): the viewport now redraws while a long
command runs. The engine publishes its newest complete `display()` capture as
a provisional geometry frame (`provisional: true`, capability
`live_geometry`) at most every 200 ms. The final frame, state and inspector
still arrive only at the boundary. The new `--verify-live-geometry` route
passes 24/24 three times (event-loop gap 41 ms, Stop mid-stream, energy equal
to a fresh CLI). The real-engine harness, protocol CTest 2/2 and CLI smoke
pass. The full regression matrix was not run, by user instruction, and no
package was rebuilt. Evidence: [checks](validation/D-204-live-geometry/checks.txt).

Vane-tank Phase A accepted (2026-10-16, D-205/D-206): the user accepted
`fe/vanetank-zero-thickness.fe` (V25c) with the ring W4 and open seeds W1â€“W3
as the hand reference. Twelve valid states (Bo 0: ring at fills 0.25â€“0.40,
two-window W2 at 0.65â€“0.80; Bo 0.3: ring 0.30â€“0.35, W2 0.75â€“0.80) pass the
frozen row checks and the independent audit. The V25/V25c launches stopped early, so mid fills remain unresolved and
the vertical pushes and mesh study did not run. Zero-thickness axial vanes
replace thick plates for vanes through the axis (D-206). Records only; no
source, executable or package changed. The workflow is now selected (D-207);
continue with the [zero-vane plan](../fluid/2026-10-16-zero-thickness-vanes-plan.md)
through the [ring handoff](../fluid/validation/PT2-ring-handoff.md).
Evidence: [V25 results](../fluid/validation/PT2-ring-phaseA-V25-results.md).

Vane-tank physics continuation (2026-10-15, superseded by D-205): CLI-only V18â€“V24 diagnostics
remain **FAIL / NOT ACCEPTED**. A separately settled Bo0/fill0.8 mesh meets
the local quality bounds; Bo0.3 still collapses. Unfiltered trimming loses
the torus handle, so further work must independently audit topology and
constraint inheritance. Link-filtered deletion preserves genus but does not
resolve the collapse. Hessian/saddle checks have not established a feasible
downhill mode. See [follow-up and next task](../fluid/validation/PT2-ring-phaseA-V18-followup.md).
Phase A, PT2 acceptance and Task15 remain gated. No GUI or engine source
changed in this continuation; the display repair below remains separate.

Constraint display repair (2026-10-15, D-203): the zero-thickness hand
reference now supplies explicit finite vane patches and selects the tank
guard itself, avoiding noisy clipping against its duplicate tankout surface.
The GUI honors file selection/clipping, synchronizes Show on reload, and
draws complete previews within the existing budgets. The native window gate
passes 53/53, including 24 dome-fill probes and each vane independently;
four final affected routes pass 234/234. Units pass 5294 checks, real-engine
integration 55 groups, protocol CTest 2/2 and CLI smoke. Before/after CLI
energy, volume/target, topology and all coordinates after g 10 are identical.
The portable build is `build-package-constraint-final/stage/evolver-gui.exe`;
compact evidence is in [repair checks](validation/constraint-display-repair/checks.txt).
This display repair does not advance the pending zero-thickness ring physics
work or Task 15.

Updated: 2026-10-15 (P14 Sweep controls; P11 explicitly incomplete and deferred)

**P14 Sweep controls are implemented (D-202).** Continued by user instruction
without subagents. Study now configures Sweep with one Design Undo entry;
Run requires matching applied provenance and uses the shared dispatcher.
Results streams a sweep table, seven plot columns with per-start marker series
and min-max bands, and model-unit CSV. Crossing rows are red with an actionable
banner. Stop retains partial results, and engine replacement invalidates the
applied-design match. Units pass 5294 checks; the final real-window sweep route
passes 49/49 at factors 1/1.5/2, with exact independent-engine and fresh-CLI
row and final energy agreement. Seven affected routes pass 869/869 checks;
the additional sweep DPI runs bring final attempts to 967/967, without retries.
The portable runtime is
`build-package-p14-sweep/stage/evolver-gui.exe` (22/22 staged checks,
187/187 payload hashes); the developer-machine ASCII installer test passes
17/17 including GUI 22/22 and the installed CLI. No clean-machine claim.
Final validation is recorded in
[P14 checks](validation/p14-sweep/checks.txt). P11 remains INCOMPLETE and deferred;
no PT2 acceptance or checkpoint approval is claimed. Task 15 is next.

**P13 Fluid setup controls are implemented (D-201).** The user instructed
continuing from P13 without subagents. Fluid setup now exposes SI/Dimensionless,
disabled identity units, Length scale, direct Bond and Settling direction with
the acceleration sign hint. Zero-angle tooltips explain film separation.
The unit suite passes 5199 checks, and the expanded real-window Results route
passes 206/206, including local Undo, generated gas Bond -0.3 and exact energy
agreement with an independent engine and fresh CLI. Final attempts for six
affected routes pass 1174/1174 checks. The first template attempt failed during
a host sleep/resume; the retained unchanged-binary retry passes 275/275.
The portable runtime is `build-package-p13-fluid-setup/stage/evolver-gui.exe`
(22/22 staged checks; 187/187 payload hashes). Installer developer-machine
selftests pass Unicode 14/14 and ASCII 17/17, each with GUI 22/22; the ASCII
test also verifies the installed CLI. No clean-machine result is claimed.
See [P13 checks](validation/p13-fluid-setup/checks.txt). P11 remains INCOMPLETE
and deferred; no PT2 acceptance or checkpoint approval is claimed. P14 continuation
is recorded above.

**P11 is INCOMPLETE and deferred; P12 controls are implemented (D-200).** The user
explicitly instructed starting P12 and returning to P11 later, without
subagents. This overrides the Task 11-to-12 sequencing gate only. PT2 physics
acceptance and its checkpoint remain open; no failed gate or tolerance is
changed. P12 adds Domed tank creation, Obstacle assignment for Plates/sketches,
thickness/copy/axis properties and translucent copy drawing. Expanded desktop
command checks pass at DPI 1/1.5/2; units pass 5197 checks; six affected desktop
routes pass 1078/1078 checks with no retries and all exits 0. The rebuilt portable
runtime is `build-package-p12-controls/stage/evolver-gui.exe` (22/22 runtime
checks; 187 payload hashes). See [P12 checks](validation/p12-controls/checks.txt)
for affected regression results and validation limits. This is UI implementation,
not physics acceptance. P13 continuation is recorded above.

**P11 restart (D-198/D-199), read first.** The user confirmed continuous,
straight axial strips (`ZST = ZVT`) with perpendicular cap joins and requires
both the off-axis bubble and centred ring for Part B/C. The references are
committed in `3d2cbedd`. Matching generator seeds and geometry tests are
implemented; engine-only preview sampling removes the connecting shoulders.
Pinned builds, 5181 unit checks, ten real-window routes (911/911), protocol,
CLI smoke, the 22/22 staged runtime and all 187 payload hashes pass.
Use `build-package-p11-geometry-restart-final/stage/evolver-gui.exe`.
See [restart checks](validation/pt2-geometry-restart/checks.txt) for evidence
and validation limits. Ring preview resolution 28 avoids its initial automatic
sampling box's triangle cap; this does not change the numerical mesh.

All pre-2026-10-14 wall-strip P11 evidence is history only. Fresh corrected-tank
V15 gates FAIL: box Bo0 meets energy/centroid/replay bounds but emits fatal WARNING 1055
and hits the1200-step convergence cap at fill.8. Bo.3 generated times out after
one row; reference/replay emit WARNING 1055 and replay fill.5 is unconverged. All six
ring histories time out at 900s; generated/replay Bo0 provide identical but
unconverged fill.8 rows. Plain sphere and Bo5 gates pass. All 22 available
observations and exact input/log/CLI hashes are retained. No PT2 acceptance.
P12 now proceeds by explicit user instruction (D-200). V14 coarse-preparation failures remain separate. Next diagnostic
work must use this corrected geometry, both topologies and fixed final bounds;
freeze a new version before changing the schedule. See the
[restart brief](../fluid/validation/PT2-geometry-restart.md).

Constraint menu/tray repair: startup rebuilt View after the registry menus and
dropped the constraint action. It now restores that shared action and adds a
layers button in the bottom 3D viewport tray. The feature gate tests both entry
points (37/37); five affected routes pass 392/392, units pass 5167 checks,
CLI smoke and staged runtime pass, and all 186 package hashes match.
Evidence and validation limits: [menu/tray checks](validation/constraint-menu-tray/checks.txt).
Use `build-package-constraint-menu-tray/stage/evolver-gui.exe` for this fix.

Constraint display (D-197): View > Constraint surfaces now samples implicit
constraints in the real engine and renders separate, nonselectable preview
triangles. Tank/vane clipping, opacity, wireframe, sampling box, contact
highlighting and Fit are available. Preview does not alter numerical mesh or
energy; P11 physics acceptance remains open. The new real-window route passes
33/33, fourteen affected routes pass 1020/1020, and the decoder/numerical unit
suite passes 5167 checks. Compact evidence and package/runtime details are in
[constraint surface checks](validation/constraint-surfaces/checks.txt).
The running original GUI was preserved; the updated portable runtime is
`build-package-constraint-surfaces-ready/stage/evolver-gui.exe`.

Reference import repair (D-196): automatic inspection of `vanetank.fe`
previously exceeded the frozen protocol's 2048-token limit and disconnected
the GUI after drawing its initial cube. The bridge now measures complete
snapshot overhead and reserves requested entries before optional lists.
This fixes GUI transport; P11 physics acceptance remains open. Compact
validation is in [bridge snapshot checks](validation/bridge-snapshot-budget/checks.txt).

Historical wall-strip P11: replay residual status now rejects deep obstacle crossings;
five affected C++ suites209 checks and14 diagnostic-auditor tests pass.
Previously recorded builds and unchanged CLI smoke pass. Preserved V13 reparse83PASS/19FAIL;
loaded family remains incomplete. Valid adaptive continuations remain
unconverged; fixed-mesh energy convergence fails335deep crossings.
The equi-once continuation remains unconverged at3400steps. A later fixed
tail also needs substantial refinement (energy+3.9percent); it is not adopted.
The adaptive continuation completes6000steps with valid final bounds but
fails convergence. One-time/periodic averaging also remains unconverged.
The load-homotopy probe timed out during its Bo0 volume stage. Controlled
local/global equiangulation and normal-motion averaging probes also remain
unconverged, including the normal-motion continuation at2100 steps. A cold
Bo0-first path now gives a generated fill.5/Bo.3 diagnostic pass:860 final
steps, E9.979137018977772,19558 facets, crossings0 and valid final bounds.
A restart/maintenance/10-step stability witness also passes. The reference also converges but centroid y differs.02536 >.01: comparison
FAIL. Both CG polish and local tails finish unconverged; the local-tail
energy/centroid comparisons pass. Paired batched tails reach40000 facets,
still unconverged; fill.3 times out with no row. Short-edge deletion fails
internal1311 (reference also1903); area normalization fails, and the Dirichlet
Hessian emits1825. Bounded mobility also finishes600 steps without convergence,
despite valid final physical bounds and no numbered warnings. All probes have
finished. The runner now optionally binds a required new final dump's hash;
native success/missing-dump/overwrite witnesses and14 Python tests pass.
No adopted schedule or PT2 acceptance.
See the [current handoff](../fluid/validation/PT2-task11-handoff.md) and
[compact checks](validation/pt2-task11/residual-audit/checks.txt).

## Current state

**Design workspace redesign (D-174): R7 approved; final branch check pending.**
R1-R7 are implemented ([spec](../fluid/2026-10-06-design-workspace-redesign-design.md),
[R1-R3 plan](../fluid/2026-10-06-design-workspace-redesign-plan.md),
[R4-R7 plan](../fluid/2026-10-08-design-workspace-r4-r7-plan.md)). R1-R3 were
approved earlier; the R7 checkpoint and its captures were approved by the
user's 2026-10-11 request. Summaries: [R1](../fluid/validation/R1.txt) to
[R7](../fluid/validation/R7.txt); controller state in the
[R4-R7 ledger](../fluid/validation/R4-R7-ledger.md) and
[handoff](../fluid/validation/R4-R7-handoff.md).

- R7 checkpoint binaries passed the exhaustive 113-route matrix: 113 PASS,
  13538/13538 checks, every GUI exit 0, no FAIL/KNOWN/retries. Units passed
  90 suites/2805 checks; protocol, nine native numerical fixtures, CLI smoke
  and coverage passed. The staged package matched all 185 payload hashes and
  passed 22/22 real-window developer-machine checks. DPR 1 captures were NOT RUN.
- D-179 additions (finished sketch curves in the 3D viewport, direct planar
  solid-face sketch picking, draggable Extrude, Revolve and primitive dimension
  arrows) are implemented after the checkpoint. Units pass 92 suites/2904
  checks; the nine affected real-window routes pass 1545/1545 with no retries;
  the new route passes 110/110 at factors 1/1.5/2; the matching 185-file
  package passes its manifest hashes and the 22/22 staged runtime gate
  ([checks](validation/design-interaction/checks.txt),
  [captures](validation/design-interaction/captures/index.md)). The inventory
  now has 114 routes and the full matrix has **not** been rerun since.
- Installer install/uninstall and clean-machine gates are **NOT RUN**: the
  existing-installation guard stops the selftest before it changes the user's
  per-user installation.

Open items:

- **D-178 remains binding:** Boundary and Auto/Level-set spline walls are
  experimental and unaccepted; their failed physics gates were not rerun or
  tuned (summary in [R6](../fluid/validation/R6.txt)).
- The verifier owner-shutdown correction is validated, but the original
  heap-corrupting writer is unidentified.
- Deferred to the final branch review: the RawCopies 1/222 aggregate audit
  issue and the Fillet extra-Tab/spec 6.8 sequence discrepancy.
- No release acceptance, merge, push or publishing is claimed.

## Completed work

- **GUI phases 01-24 and visual authoring V01-V14** ([GUI_PLAN.md](../../GUI_PLAN.md)).
  Phase 24's selected 94-route matrix passed; phase 23 is accepted by D-140 on
  the developer-machine install (independent clean machine untested). Coverage:
  operational 202/202 ([report](coverage-operational.md)), visual authoring
  80/80 ([report](coverage-authoring.md)). The release installer was finalized
  locally and never published ([release checklist](release-checklist.md)).
- **Viewport plan VP1-VP7 (D-142)** and **fluid modeler FM1-FM7 (D-143)**:
  complete; summaries in `../viewport/validation/VP*.txt` and
  `../fluid/validation/FM*.txt`. FM7 added the fluid templates and a locally
  rebuilt, unpublished package.

## Pruned evidence

The detailed per-card and per-phase evidence (transcripts, captures, logs,
first attempts), most session cards, `STATUS-history.md` and the completed
`*_PROMPTS.md` files were removed in the repository cleanup. The last commit
that has all of them is `257c2a93`; recover a file with
`git show 257c2a93:<path>` or list removals with
`git log --diff-filter=D --name-only -- planning`. The files still read by
verify routes and scripts (fixtures, prior `checks.txt`, engine-rules,
`V14-native` CSVs, `VP1-baseline/probes.json`, the R6 `.evfd` wall fixtures and
the session cards `V14-coverage.py` checks) were kept.

## Regressions

Run [validation/regressions.ps1](validation/regressions.ps1) from the
repository root (every route in
[validation/regression-routes.txt](validation/regression-routes.txt), four at
a time, windows off the desktop). Raw route output stays untracked under
`<build>/regressions/`; commit only the one-line-per-route `-Summary`.

## Next

Next plan: [Propellant tanks in the Design workspace (PT1-PT4)](../fluid/2026-10-11-propellant-tank-plan.md),
with [`fe/vanetank.fe`](../../fe/vanetank.fe) as the physics reference.
PT1 Tasks 1-6 are implemented and independently reviewed: document fields,
containment, domed geometry and moments, convex pieces and plate obstacles.
Decisions D-180 to D-189 apply; [PT1 evidence](../fluid/validation/PT1.txt)
records the checks and remaining limitations. Task 7 (film-separated generation)
is implemented and independently reviewed ([Task 7 evidence](../fluid/validation/PT2-task7.txt)).
Task 8 (dimensionless scales and Bond input) is also implemented and independently
reviewed ([Task 8 evidence](../fluid/validation/PT2-task8.txt)). Task 9
(centroids and container complements) is implemented and independently reviewed
([Task 9 evidence](../fluid/validation/PT2-task9.txt)); four affected desktop
routes pass 596/596 checks. Task 10 (obstacle procedures and sweeps) is
implemented ([Task 10 evidence](../fluid/validation/PT2-task10.txt)): 14 targeted
unit suites pass 533 checks, six CLI fixtures pass, and three affected desktop
routes pass 424 checks. Final feature route passes 163/163 after the last source
fixes. D-192 records physical crossing groups, refinement protection, signed
ramps and acceleration-labelled pushes. Task 11 (matched tank physics gates)
has an implemented gate harness and remains open: the zero-g sphere and Bo5
containment/sign gates pass, but paired tank runs time out or fail the unchanged containment,
reference energy and centroid bounds. D-193 records the matched cube seed,
exact disconnected vane profiles and physical union constraints. Gate parsing
checks completed rows even when later rows are missing. [PT2 evidence](../fluid/validation/PT2.txt)
and the [P11 handoff](../fluid/validation/PT2-task11-handoff.md) preserve the
numbers and next diagnostic work. No PT2 physics acceptance or checkpoint
approval is claimed. Tasks 12 and 13 controls are implemented under D-200/D-201;
Task 14 (Sweep dialog and Results table/plot/CSV) is implemented under D-202;
Task 15 (Propellant tank template and guide) is next. On 2026-10-13 the user approved
continuing P11 without subagents after reviewing its state. The fixed PT2
physics gates remain incomplete; the user's 2026-10-14 instruction defers them
while P12 proceeds. The plan's PT2 checkpoint remains open.
On 2026-10-14 the reference geometry was found wrong (D-198). Restart P11
from the [restart brief](../fluid/validation/PT2-geometry-restart.md); the
Task 11 evidence above describes the old wall-strip tank.
The [P11 follow-up](../fluid/validation/PT2-task11-followup.txt) records exact
obstacle-field optimization, a reproduced singular midpoint projection defect
and the new positive-facet-area audit. D-194 applies. V10's completed Bo0
generated/reference/replay rows pass their final fixed numerical bounds, but
fatal WARNING1055 still fails their CLI gates. Bo0.3 was interrupted
after a native probe found equiangulation on fold-only passes without mesh
growth. V11 corrects that schedule but reproduces WARNING1055. A bounded
native probe removes it with documented volgrads_every on at unchanged
projection/acceptance tolerances. V12 adopts the toggle and skips crossing
calculations on edges below every existing refinement threshold.
V12's larger fill transition still emits WARNING1055. D-195 calibrates only
the gate's internal target_tolerance to1e-7 with volgrads_every on, while
every final acceptance bound remains fixed. The combined bounded Bo5 probe
is warning-free with volume residual2.30e-9. V13's complete Bo0 comparison
passes, but its loaded fill transition still emits1055. The run is stopped;
same-checkpoint probes show smaller target increments remove transition
warnings at unchanged tolerances. Full relaxation of that probe timed out.
Additional preserved area-normalized and normal-motion variants fail:
the first claims convergence with three obstacle crossings, while the second
exhausts6000 iterations without convergence. Hessian variants abort on
crossings. The new reproducible checkpoint-probe runner retains hash-bound
timeout/error receipts and independently audits final bounds; seven runner
tests and five affected GUI unit suites pass. No changed solver schedule is
accepted. A bounded delayed-CG follow-up completes in220s with zero crossings,
positive facets and volume residual4.83e-11, but is unconverged after600steps.
Its final checkpoint is preserved for bounded continuation; the current
handoff records receipt hashes and reproducible diagnostic commands.
Matching unchanged production GUI routes pass819/819 checks
at factors1/1.5/2, and focused15unit suites pass768 checks. Fresh V13 Bo5
completes warning-free with volume residual2.30e-9 and containment-1.11e-14;
the complete paired/replay physics checkpoint remains open.
D-190 records exact containment families, scoped constraints and clear starts;
D-191 records closed signed moments, current report volumes and explicit
container membership. Shared and open body centroids remain unavailable.
D-193 reconciles the reference-vane geometry required by D-189; tank physics
and the new controls are not yet accepted.

1. Review the D-179 additions (evidence and captures above).
2. Run the final R7 branch check on the resulting binary, including the full
   114-route matrix, and resolve the deferred review items.
3. Installer lifecycle and clean-machine gates still need a machine without
   the user's per-user installation; publishing has not been requested.

Task 19 adds replayable run artifacts, the RFC 4180 ledger and verified result caching (D-215). Native/Qt builds, smoke, 30 focused checks, all 161 suites/6699 checks, real stdio cache exercise, two exact CLI replays at 1e-12 and 48 bridge checks pass. SELF-REVIEW; independent review pending; SDK unavailable and Task 51 still open. Evidence: validation/mcp-task-19/checks.txt.

Task 20 adds cold/regenerated and ordered warm runtime sweeps, with per-point run evidence and full-precision CSV/metadata. Native/Qt builds, focused sweep tests, real stdio sweeps, four exact CLI replays at 1e-12 and bridge route pass. SELF-REVIEW; independent review pending. See validation/mcp-task-20/checks.txt.

Task22 MCP CLI replay passes native/Qt builds,10 replay checks,164suites/6750checks,real replay/status/ledger/refusal tests and48-check bridge. Evidence: [Task22](validation/mcp-task-22/checks.txt). SELF-REVIEW; independent review pending. Next Task23.

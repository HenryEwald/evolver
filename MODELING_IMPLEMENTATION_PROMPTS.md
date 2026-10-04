# Viewport and fluid modeler implementation prompts

Use one prompt per new agent session, with this repository open. Copy the whole
`text` block for the phase you are starting. Each block names what to read,
its prerequisites, its scope, its gate and what to report. Nothing needs to be
filled in.

The designs and plans these prompts implement:

- Viewport and desktop polish: [design](planning/viewport/2026-10-04-modeling-viewport-design.md),
  [plan](planning/viewport/2026-10-04-modeling-viewport-plan.md), decision D-142.
- Fluid modeler: [design](planning/fluid/2026-10-04-fluid-modeler-design.md),
  [plan](planning/fluid/2026-10-04-fluid-modeler-plan.md), decision D-143.

Run the sessions in this order. Each phase depends on the ones before it in
the list. Do not run two phases in one session. If a gate fails, finish or
split that phase with the resume prompt before moving on.

| Session | Phase | Task |
| --- | --- | --- |
| 1 | [VP1](#vp1) | Viewport foundations: unit tests, renderer split, MSAA, theme and icons |
| 2 | [FM1](#fm1) | Fluid core: document, units, fields, mesher, generator, first physics gates |
| 3 | [VP2](#vp2) | Navigation and orientation: view cube, triad, standard views, presets |
| 4 | [FM2](#fm2) | Design workspace: Browser, Properties, design rendering, gizmos |
| 5 | [VP3](#vp3) | Visual styles and mesh display |
| 6 | [FM3](#fm3) | Curved walls, pinned edges, study workflow |
| 7 | [VP4](#vp4) | Section plane |
| 8 | [FM4](#fm4) | Containers, multiple fluids, bubbles |
| 9 | [VP5](#vp5) | Toolbars, HUD and theme |
| 10 | [FM5](#fm5) | Sketches, extrude and revolve |
| 11 | [VP6](#vp6) | Model tree, context menus, hover |
| 12 | [FM6](#fm6) | Results, forces and stability |
| 13 | [VP7](#vp7) | Viewport documentation and full matrix |
| 14 | [FM7](#fm7) | Fluid templates, documentation, package |

Also: [resume an unfinished phase](#resume) and [check where the work stands](#status).

<a id="vp1"></a>
## VP1 — Viewport foundations

```text
Implement phase VP1 (Foundations) of the modeling-grade viewport plan in this repository.

Read first:
- AGENTS.md, gui/AGENTS.md and the "Desktop GUI and the engine bridge" section of CLAUDE.md.
- planning/gui/DECISIONS.md entries D-142 and D-143.
- planning/viewport/2026-10-04-modeling-viewport-design.md.
- In planning/viewport/2026-10-04-modeling-viewport-plan.md: the header, "Global Constraints", "Review Focus", "Shared commands", "Registering a route" and every task of "Phase VP1".

Before changing anything, run `git status` and preserve unrelated changes and any Claude configuration. Work on a feature branch, not main.

Prerequisites: build-native/bin/evolver-engine.exe exists and the GUI builds with the pinned Qt 6.8.3 / MinGW 13.1 kit. If either is missing, build it with the commands in gui/README.md; if that fails, stop and report the diagnostic.

Execute tasks VP1.1 to VP1.8 in order with superpowers:executing-plans. For each task: write the failing test, run it and see it fail, implement, run it and see it pass, then commit. Use the code the plan gives. Where a step describes behaviour without code, write the code yourself and keep the listed interfaces and names exactly. Task VP1.2 must capture the Legacy pixel baseline on the unchanged renderer, before VP1.5 changes anything.

Scope: VP1 only. Do not start FM1 or VP2. No engine, bridge or protocol change.

Gate: unit tests pass (`ctest --test-dir build-21-gui -R gui-unit`); the presentation route passes with Legacy probes equal to the baseline; the full regression batch (planning/gui/validation/regressions.ps1) has no FAIL; planning/viewport/validation/VP1.txt records the build, unit, route, batch, granted-samples and orbit frame-rate lines (frame rate at least 90 percent of the phase-22 value); the STATUS.md pointer line says "last completed: VP1".

Run GUI windows off the desktop (-qwindowgeometry 1400x900+-4000+-4000) or minimized, never over the user's screen. Never use the offscreen or minimal Qt platform, a software renderer or the mock engine for a graphics or real-engine check.

Report at the end: changed files, every check you actually ran with its result, any failure kept as found, and the next phase (FM1). Do not call a blocked or unrun check passing.
```

<a id="fm1"></a>
## FM1 — Fluid core

```text
Implement phase FM1 (Core document, fields, mesher and generator) of the fluid modeler plan in this repository.

Read first:
- AGENTS.md, gui/AGENTS.md and the "Desktop GUI and the engine bridge" section of CLAUDE.md.
- planning/gui/DECISIONS.md entries D-142 and D-143.
- planning/fluid/2026-10-04-fluid-modeler-design.md, especially sections 3, 5, 8 and 9.
- In planning/fluid/2026-10-04-fluid-modeler-plan.md: the header, "Global Constraints", "Review Focus", "Shared commands" and every task of "Phase FM1".
- The viewport plan's "Shared commands" and "Registering a route" sections (planning/viewport/2026-10-04-modeling-viewport-plan.md), and doc/mound.htm, doc/constrnt.htm (content integrals) and doc/quants.htm (named quantities, orientation).

Before changing anything, run `git status` and preserve unrelated changes. Work on a feature branch.

Prerequisites: VP1 is complete (planning/viewport/validation/VP1.txt exists and the evolver-gui-unit target builds). If not, stop and report.

Execute tasks FM1.1 to FM1.9 in order with superpowers:executing-plans, test first, one commit per task. Use the code the plan gives; write code for described behaviour while keeping the listed interfaces exactly. In FM1.2, check every CRC Handbook value in fluids.json against the source and correct the JSON and the design spec table together if they differ. The integral self-check in FM1.9 is the authority for every sign: if it fails, fix the generator, never the tolerance.

Scope: FM1 only (one liquid, planar walls). Other wall types must produce the documented "arrive in FM3" diagnostics. No engine, bridge or protocol change.

Gate: unit suites pass; the fluid-core route passes the plane self-check (relative difference at most 1e-9), the sessile-drop analytic comparison (0.5 percent), both mound comparisons (0.5 percent) and the CLI replay (1e-12); the full regression batch has no FAIL; planning/fluid/validation/FM1.txt records every number and tolerance; the STATUS.md pointer says "last completed: FM1".

Run GUI windows off the desktop or minimized. Never use the offscreen Qt platform or the mock engine for these checks.

Report: changed files, checks run and results, failures kept as found, tolerances recorded, next phase (VP2).
```

<a id="vp2"></a>
## VP2 — Navigation and orientation

```text
Implement phase VP2 (Navigation and orientation) of the modeling-grade viewport plan in this repository.

Read first: AGENTS.md, gui/AGENTS.md, CLAUDE.md "Desktop GUI and the engine bridge", D-142 in planning/gui/DECISIONS.md, the viewport design (sections 4 and 6 in particular), the "Camera contract" section of planning/gui/protocol.md, and in planning/viewport/2026-10-04-modeling-viewport-plan.md the header, "Global Constraints", "Review Focus", "Shared commands", "Registering a route" and every task of "Phase VP2".

Run `git status` first and preserve unrelated changes. Work on a feature branch.

Prerequisites: VP1 and FM1 are complete (their validation summaries exist). Check whether the working tree still carries an uncommitted change to the vertical orbit direction in gui/viewport.cpp (`camera.tip(-verticalPixels * degrees)`); ask the user which direction is intended before writing route checks that depend on it.

Execute tasks VP2.1 to VP2.6 in order, test first, one commit per task. Every navigation operation must compose into view_matrix and commit once per gesture or transition; perspective is display-only and is never committed.

Scope: VP2 only. No engine, bridge or protocol change.

Gate: unit suites pass; the navigation route passes every check listed in VP2.6, including all 26 cube targets at 1e-12, the independent-engine comparison, the busy, sheared, reload, 2D and 4D cases; the full regression batch has no FAIL; planning/viewport/validation/VP2.txt is written; the STATUS.md pointer says "last completed: VP2".

Run windows off the desktop or minimized; real graphics only.

Report: changed files, checks and results, failures kept as found, next phase (FM2).
```

<a id="fm2"></a>
## FM2 — Design workspace

```text
Implement phase FM2 (Design workspace) of the fluid modeler plan in this repository.

Read first: AGENTS.md, gui/AGENTS.md, CLAUDE.md "Desktop GUI and the engine bridge", D-142 and D-143, the fluid modeler design (sections 4, 5, 6 and 10), and in planning/fluid/2026-10-04-fluid-modeler-plan.md the header, "Global Constraints", "Review Focus", "Shared commands" and every task of "Phase FM2". Also read how gui/author.cpp builds the Author workspace and its workspace-mode combo box, and how gui/files.cpp recognises file kinds.

Run `git status` first and preserve unrelated changes. Work on a feature branch.

Prerequisites: VP1, FM1 and VP2 are complete. If not, stop and report.

Execute tasks FM2.1 to FM2.5 in order, test first where the task has unit tests, one commit per task. The Design camera is GUI-local and must never send a view_matrix command; Design Undo is separate from Author Undo and from the simulation; no Design action may send any engine command.

Scope: FM2 only. Study, Results and Sketch tabs come in later phases. No engine change.

Gate: unit suites pass; the design-workspace route passes every check in FM2.5, including the byte-identical Undo/Redo and .evfd round trips and "History unchanged"; the full regression batch has no FAIL; planning/fluid/validation/FM2.txt is written; the STATUS.md pointer says "last completed: FM2".

Run windows off the desktop or minimized; real graphics only.

Report: changed files, checks and results, failures kept as found, next phase (VP3).
```

<a id="vp3"></a>
## VP3 — Visual styles and mesh display

```text
Implement phase VP3 (Visual styles and mesh display) of the modeling-grade viewport plan in this repository.

Read first: AGENTS.md, gui/AGENTS.md, CLAUDE.md "Desktop GUI and the engine bridge", D-142, the viewport design (section 7), the phase-17 "Display settings" section of planning/gui/protocol.md, and in the viewport plan the header, "Global Constraints", "Review Focus", "Shared commands", "Registering a route" and every task of "Phase VP3".

Run `git status` first and preserve unrelated changes. Work on a feature branch.

Prerequisites: VP1, FM1, VP2 and FM2 are complete.

Execute tasks VP3.1 to VP3.3 in order, test first, one commit per task. Every style must keep the engine's CLEAR, UNSHOWN, show-predicate, colour, backcull, shading and interp_normals semantics. The Legacy preset must still match the VP1 baseline probes.

Scope: VP3 only. No engine change.

Gate: unit suites pass; the visual-styles route passes every check in VP3.3, including the edge-class samples (name any substitute sample in VP3.txt) and the frame-rate floor (at least 60 frames/s at 6144 facets and 30 at 98304); the full regression batch has no FAIL; planning/viewport/validation/VP3.txt is written; the STATUS.md pointer says "last completed: VP3".

Real graphics only; windows off the desktop or minimized.

Report: changed files, checks and results, measured frame rates, failures kept as found, next phase (FM3).
```

<a id="fm3"></a>
## FM3 — Curved walls, pinned edges, study workflow

```text
Implement phase FM3 (Curved walls, pinned edges, study workflow) of the fluid modeler plan in this repository.

Read first: AGENTS.md, gui/AGENTS.md, CLAUDE.md, D-143, the fluid modeler design (sections 6, 8, 9 and 10), doc/constrnt.htm (CONVEX, content), fe/tankex.fe, fe/column.fe, and in the fluid plan the header, "Global Constraints", "Review Focus", "Shared commands" and every task of "Phase FM3". Read how gui/author.cpp runs Preview (DisposableValidation) and Apply, and how the Program dock runs a program.

Run `git status` first and preserve unrelated changes. Work on a feature branch.

Prerequisites: VP1, FM1, VP2, FM2 and VP3 are complete.

Execute tasks FM3.1 to FM3.5 in order, test first, one commit per task. The FM3.1 equivalence tests against tankex.fe and mound.fe fields, and the curved-wall self-check in FM3.5, decide every sign and orientation; fix the code, never the tolerance.

Scope: FM3 only. Tanks, multiple bodies and bubbles come in FM4. No engine change.

Gate: unit suites pass; the fluid-physics route passes every check in FM3.5 (curved self-check convergence, bridge pressure 1 percent, column 0.5 percent, gravity invariance 0.1 percent, sphere contact residual, provenance and ghost walls); the full regression batch has no FAIL; planning/fluid/validation/FM3.txt records every number; the STATUS.md pointer says "last completed: FM3".

Real engine and real graphics only; windows off the desktop or minimized.

Report: changed files, checks and results, failures kept as found, next phase (VP4).
```

<a id="vp4"></a>
## VP4 — Section plane

```text
Implement phase VP4 (Section plane) of the modeling-grade viewport plan in this repository.

Read first: AGENTS.md, gui/AGENTS.md, CLAUDE.md, D-142, the viewport design (section 8), doc/graphics.htm "Clip view", the existing display.clip_coeff and display.clip_view actions in gui/actions.cpp and how gui/display.cpp reads the published clip_coeff, and in the viewport plan every task of "Phase VP4" plus its "Global Constraints", "Shared commands" and "Registering a route".

Run `git status` first and preserve unrelated changes. Work on a feature branch.

Prerequisites: VP1 to VP3 and FM1 to FM3 are complete.

Execute tasks VP4.1 to VP4.3 in order, test first, one commit per task. The engine's clip plane is authoritative: the local preview only discards fragments while dragging, and every committed section goes through Shell::dispatch.

Scope: VP4 only. No engine change.

Gate: unit suites pass; the section route passes every check in VP4.3, including the snapshot-hash equality with an independent engine; the full regression batch has no FAIL; planning/viewport/validation/VP4.txt is written; the STATUS.md pointer says "last completed: VP4".

Real graphics only; windows off the desktop or minimized.

Report: changed files, checks and results, failures kept as found, next phase (FM4).
```

<a id="fm4"></a>
## FM4 — Containers, multiple fluids, bubbles

```text
Implement phase FM4 (Containers and multiple fluids) of the fluid modeler plan in this repository.

Read first: AGENTS.md, gui/AGENTS.md, CLAUDE.md, D-143, the fluid modeler design (sections 5, 6, 8, 9 and 13), doc/datafile.htm "Ideal gas model", doc/quants.htm "Orientation", and in the fluid plan every task of "Phase FM4" plus its "Global Constraints", "Review Focus" and "Shared commands".

Run `git status` first and preserve unrelated changes. Work on a feature branch.

Prerequisites: VP1 to VP4 and FM1 to FM3 are complete.

Execute tasks FM4.1 to FM4.4 in order, test first, one commit per task. Shared interfaces are meshed once; the opposite orientation always uses a negated twin method instance, never a "-" suffix.

Scope: FM4 only. Sketch-based shapes come in FM5. No engine change.

Gate: unit suites pass; the fluid-multiphase route passes the tank meniscus (0.5 percent), bubble pressures (1 percent), double bubble (120 degrees within 1 degree, radius relation 1 percent) and three-phase wall checks; the full regression batch has no FAIL; planning/fluid/validation/FM4.txt records every number; the STATUS.md pointer says "last completed: FM4".

Real engine and real graphics only; windows off the desktop or minimized.

Report: changed files, checks and results, failures kept as found, next phase (VP5).
```

<a id="vp5"></a>
## VP5 — Toolbars, HUD and theme

```text
Implement phase VP5 (Toolbars, HUD and theme) of the modeling-grade viewport plan in this repository.

Read first: AGENTS.md, gui/AGENTS.md, CLAUDE.md, D-142, the viewport design (section 9), gui/verify_usability.cpp and gui/verify_layout.cpp (the keyboard and layout rules they enforce), and in the viewport plan every task of "Phase VP5" plus its "Global Constraints", "Shared commands" and "Registering a route".

Run `git status` first and preserve unrelated changes. Work on a feature branch.

Prerequisites: VP1 to VP4 and FM1 to FM4 are complete.

Execute tasks VP5.1 to VP5.4 in order, one commit per task. No action may be removed; every toolbar and HUD control keeps a shortcut or a menu path. Before shortening any dock title, change every route that finds docks by title to use objectName.

Scope: VP5 only. No engine change.

Gate: the chrome route passes every check in VP5.4; the layout route passes at scale factors 1, 1.5 and 2 with no elided tabs; the usability route passes; the full regression batch has no FAIL; planning/viewport/validation/VP5.txt is written; the STATUS.md pointer says "last completed: VP5".

Real graphics only; the usability route needs keyboard focus, so run it alone as regressions.ps1 does.

Report: changed files, checks and results, failures kept as found, next phase (FM5).
```

<a id="fm5"></a>
## FM5 — Sketches, extrude and revolve

```text
Implement phase FM5 (Sketches, extrude and revolve) of the fluid modeler plan in this repository.

Read first: AGENTS.md, gui/AGENTS.md, CLAUDE.md, D-143, the fluid modeler design (sections 6 and 7), and in the fluid plan every task of "Phase FM5" plus its "Global Constraints", "Review Focus" and "Shared commands".

Run `git status` first and preserve unrelated changes. Work on a feature branch.

Prerequisites: VP1 to VP5 and FM1 to FM4 are complete.

Execute tasks FM5.1 to FM5.4 in order, test first, one commit per task. The solver is in-house (no GPL or LGPL solver). Dimension expressions use the FM1.3 Evaluator.

Scope: FM5 only. No engine change.

Gate: unit suites pass (including the rectangle full/under/conflicting cases and the profile, extrude and revolve volumes); the sketch route passes every check in FM5.4 (including the extruded drop relaxing to the spherical cap within 0.5 percent); the full regression batch has no FAIL; planning/fluid/validation/FM5.txt is written; the STATUS.md pointer says "last completed: FM5".

Real graphics only; windows off the desktop or minimized.

Report: changed files, checks and results, failures kept as found, next phase (VP6).
```

<a id="vp6"></a>
## VP6 — Model tree, context menus, hover

```text
Implement phase VP6 (Model tree, context menus, hover) of the modeling-grade viewport plan in this repository.

Read first: AGENTS.md, gui/AGENTS.md, CLAUDE.md, D-142, the viewport design (section 9), gui/protocol/schema.json (the published state shapes), how gui/mesh.cpp, gui/selection.cpp and gui/model.cpp run their selection-scoped operations, and in the viewport plan every task of "Phase VP6" plus its "Global Constraints", "Shared commands" and "Registering a route".

Run `git status` first and preserve unrelated changes. Work on a feature branch.

Prerequisites: VP1 to VP5 and FM1 to FM5 are complete.

Execute tasks VP6.1 to VP6.3 in order, test first, one commit per task. The Model tree is built only from published state and sends nothing. Context actions call the same functions as the existing panels, with the same refusal rules. Hover uses the same pickAt as a click.

Scope: VP6 only. No engine change.

Gate: unit suites pass; the model-tree route passes every check in VP6.3, including the hover timing (record the median); the full regression batch has no FAIL; planning/viewport/validation/VP6.txt is written; the STATUS.md pointer says "last completed: VP6".

Real graphics only; windows off the desktop or minimized.

Report: changed files, checks and results, the measured hover median, failures kept as found, next phase (FM6).
```

<a id="fm6"></a>
## FM6 — Results, forces and stability

```text
Implement phase FM6 (Results) of the fluid modeler plan in this repository.

Read first: AGENTS.md, gui/AGENTS.md, CLAUDE.md, D-143, the fluid modeler design (sections 9 and 11), doc/commands.htm (eigenprobe, ritz, recalc, printf, procedures), the 21ap1 report-redirection pattern (planning/gui/sessions/21ap1.md and its code), and in the fluid plan every task of "Phase FM6" plus its "Global Constraints", "Review Focus" and "Shared commands".

Run `git status` first and preserve unrelated changes. Work on a feature branch.

Prerequisites: VP1 to VP6 and FM1 to FM5 are complete.

Execute tasks FM6.1 to FM6.4 in order, test first, one commit per task. Check every procedure construct (conditional expression, foreach over ee.facet, frontbody) in the plain CLI before relying on it, and use the plan's fallback where one fails. The report, virtual work and stability check are explicit user actions sent through Shell::dispatch; nothing runs automatically.

Scope: FM6 only. No engine change.

Gate: unit suites pass; the fluid-results route passes every check in FM6.4 (contact angle within 2 degrees, wetted area 1 percent, force balances 1 percent, bridge plate force 1 percent and virtual work 2 percent, stability at 0.8 and 1.2 pi r, CSV); the full regression batch has no FAIL; planning/fluid/validation/FM6.txt records every number; the STATUS.md pointer says "last completed: FM6".

Real engine and real graphics only; windows off the desktop or minimized.

Report: changed files, checks and results, failures kept as found, next phase (VP7).
```

<a id="vp7"></a>
## VP7 — Viewport documentation and full matrix

```text
Implement phase VP7 (Release refresh) of the modeling-grade viewport plan in this repository.

Read first: AGENTS.md, gui/AGENTS.md, CLAUDE.md, D-142, planning/gui/release-checklist.md, gui/README.md, gui/user-guide.html, packaging/windows/stage.ps1 and selftest.ps1, and the "Phase VP7" task in the viewport plan.

Run `git status` first and preserve unrelated changes. Work on a feature branch.

Prerequisites: VP1 to VP6 and FM1 to FM6 are complete.

Do task VP7.1. Documentation describes what is built and measured, nothing more. The package rebuild may be deferred to FM7 if FM7 is the next session; say so in VP7.txt if you defer it.

Gate: documentation updated (README, user guide, CLAUDE.md, gui/AGENTS.md); the full regression batch has no FAIL; 24-numerical.py, the protocol tests and the CLI smoke pass; planning/viewport/validation/VP7.txt lists every result; the STATUS.md pointer says "last completed: VP7".

Report: changed files, checks and results, failures kept as found, next phase (FM7).
```

<a id="fm7"></a>
## FM7 — Fluid templates, documentation, package

```text
Implement phase FM7 (Templates and release) of the fluid modeler plan in this repository.

Read first: AGENTS.md, gui/AGENTS.md, CLAUDE.md, D-142 and D-143, the fluid modeler design (sections 12 to 15), fe/tankex.fe, planning/gui/release-checklist.md, packaging/windows/stage.ps1 and selftest.ps1, and every task of "Phase FM7" in the fluid plan.

Run `git status` first and preserve unrelated changes. Work on a feature branch.

Prerequisites: every VP phase and FM1 to FM6 are complete.

Execute tasks FM7.1 to FM7.3 in order, one commit per task. Author the 12 templates in the Design workspace itself. Template 9 must reproduce fe/tankex.fe's configuration.

Gate: the fluid-templates route passes (every template generates, validates and solves; CLI replay to 1e-12; template 9 against tankex.fe within 0.5 percent); documentation is updated; the package is rebuilt with Qt6Svg and its plugins, NOTICES.txt lists Lucide and earcut, selftest.ps1 passes in an ASCII and a Unicode path, and the new hashes are in release-checklist.md; the full regression batch, 24-numerical.py, protocol tests and CLI smoke pass; planning/fluid/validation/FM7.txt lists every result; the STATUS.md pointer says the viewport and fluid plans are complete.

Do not publish or distribute anything; building the installer locally is the end of this phase.

Report: changed files, checks and results, package hashes, failures kept as found, and any remaining limitation.
```

<a id="resume"></a>
## Resume an unfinished phase

```text
Resume the unfinished phase of the viewport and fluid modeler plans in this repository.

Read AGENTS.md, gui/AGENTS.md, CLAUDE.md, D-142 and D-143 in planning/gui/DECISIONS.md, MODELING_IMPLEMENTATION_PROMPTS.md, and the STATUS.md pointer line. Find the phase in progress from the last completed phase in that line, the latest planning/viewport/validation/VP*.txt or planning/fluid/validation/FM*.txt, and `git log --oneline -30` (one commit per task).

Run `git status` and preserve unrelated changes. Read that phase's section of its plan, find the first task whose commit is missing or whose test fails, and continue from there with superpowers:executing-plans: failing test, implement, passing test, commit.

If the phase is too large to finish in this session, stop after a completed task, write the phase summary file with what is done and what remains (task numbers), and say so. Do not start the next phase. Do not mark an unrun or failing check as passing.

Report: tasks completed this session, checks run and results, what remains in the phase.
```

<a id="status"></a>
## Check where the work stands

```text
Report the state of the viewport and fluid modeler plans in this repository without changing any file.

Read MODELING_IMPLEMENTATION_PROMPTS.md, the STATUS.md pointer line, every planning/viewport/validation/VP*.txt and planning/fluid/validation/FM*.txt, and `git log --oneline -60`. For each phase VP1-VP7 and FM1-FM7 report: complete, in progress (which tasks have commits) or not started, with the gate result recorded in its summary. Name the next prompt to run from the session table. Do not run builds or routes.
```

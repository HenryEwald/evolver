# Design Workspace Redesign Implementation Plan

> **For agentic workers:** run this plan with [DESIGN_REDESIGN_PROMPTS.md](../../../DESIGN_REDESIGN_PROMPTS.md): a controller extracts one task with `scripts/sdd/task-brief.ps1`, a fresh implementer does it, a fresh reviewer checks it. No superpowers or plugin is needed (Codex workers have none); a Claude Code controller may also use superpowers:subagent-driven-development, with the repository scripts and prompts. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the FM2-FM7 Design workspace UI with a Fusion-style workspace: start on an empty `Untitled.fe`, a ribbon, a full-size viewport with a transparent Browser overlay, a real sketcher (snaps, inference, on-canvas dimensions, constraints by selection), and `.fe` files edited in the same window.

**Architecture:** Pure-logic units (ribbon model, snaps, inference, sketch controller, `.fe` document splicing) carry the behaviour and are unit-tested without widgets. Thin Qt widgets (ribbon bar, Browser overlay, sketch drawing, Datafile dock) render them and forward input. The existing `FluidDesign` document, evaluator, generator, solver core and Author text importer are kept; every document change still goes through `Shell::applyDesignEdit` and Design Undo.

**Tech Stack:** Qt 6.8.3 Widgets + OpenGL + Svg, MinGW-w64 GCC 13.1.0, C++17, the `evolver-gui-unit` harness (`gui/tests/unit.h`), real-window `--verify-*` routes.

**Spec:** [2026-10-06-design-workspace-redesign-design.md](2026-10-06-design-workspace-redesign-design.md) (decisions RD-1 to RD-21). Mockup sources: [mockups/](../mockups/) (`*.dc.html`; read them as text). Prompts for controllers and workers: [DESIGN_REDESIGN_PROMPTS.md](../../../DESIGN_REDESIGN_PROMPTS.md).

## How this plan is executed

- **Subagent-driven development without plugins.** A controller (Codex or Claude) follows DESIGN_REDESIGN_PROMPTS.md section 3. It extracts one task with `scripts/sdd/task-brief.ps1 -Task N` (the `### Task N:` block plus this file's Global Constraints, written to `.sdd/redesign/task-N-brief.md`). It starts one fresh implementer per task, then one fresh reviewer on the package from `scripts/sdd/review-package.ps1`, and keeps the ledger `.sdd/redesign/progress.md`. Tasks run in order, one at a time: most of them touch `gui/shell.h`. Implementers and reviewers need only their prompt and the files it names.
- **Every task brief is self-contained.** A task names exactly what to read (with line ranges), the rules that bind it, the interfaces it uses (copied, not referenced), the code or the precise behaviour, the tests, the commands and the commit. An implementer never reads this whole plan.
- **Sized for Codex GPT sol 6.1 at medium effort.** Each brief reads at most about 600 lines of existing code. Every pure-logic task carries its complete code and tests. Each task has a tier:
  - **A (transcribe):** complete code is given. Codex sol 6.1 medium, or the cheapest Claude tier.
  - **B (integrate):** code plus wiring into existing files. Codex sol 6.1 medium; after two failed fix rounds, escalate to Codex high or Claude Opus.
  - **C (judgment):** Qt OpenGL composition, input routing, or editor behaviour. Codex sol 6.1 **high** or Claude Opus.
  - **Reviewers:** a mid tier at least (Claude Sonnet or Codex medium); Claude Opus for tier C tasks and for the final whole-branch review.
- **Checkpoints are user-mandated stops.** Tasks 10, 23 and 31 end a phase. After the checkpoint task is reviewed, the controller stops and asks the user to approve the captures. It resumes only after approval. This is the user's explicit instruction and overrides "continuous execution".
- **Proportionate checks (RD-20).** A task runs its own unit suite and the build. A phase runs only its new or changed routes plus the visual route. The full regression batch, `24-numerical.py` and the package rebuild run only in R7 (a later plan).

## Global Constraints

- Pinned GUI kit only: Qt 6.8.3 `win64_mingw`, MinGW-w64 GCC 13.1.0, C++17, build directory `build-21-gui`. Engine and CLI: TDM-GCC 10.3 in `build-native`. Never put both kits' DLLs on one PATH.
- No change under `src/`, to the bridge, or to protocol v1.
- Real graphics only. Route windows are placed off the desktop (`-qwindowgeometry 1600x960+-4000+-4000`) or minimized, never over the user's screen. No `offscreen`/`minimal` platform.
- One description per operation: every ribbon button is an `ActionSpec` in `gui/actions.cpp` with a `coverageRow`.
- Every Design document change goes through `Shell::applyDesignEdit(after, what, mergeId)`.
- Never reparent the viewport `QOpenGLWidget`. Overlays are siblings inside `viewportCentre`.
- New code: one statement per line; no new file over about 600 lines; no new third-party dependency.
- Snap radius 10 logical px; H/V inference tolerance 3 degrees; drag-solve budget 8 ms up to 300 unknowns.
- Visual targets at 1600x960 with default panels: viewport at least 75 percent of the window height and 60 percent of its area.
- Icons: `gui/resources/icons/evolver/ev-*.svg`, 24 px viewBox, `stroke-width="1.6"`, round caps and joins, `currentColor` for the main stroke, fixed accent colours: sketch `#7fb2ff`, liquid `#5aa9ff`, bubble `#9fd0ff`, wall `#b8c0cc`, pinned/contact `#ffb454`, constraint `#c9a2f2`, construct `#e7c36a`, construction `#f0a24a`, finish `#3ecf8e`, fix `#ff8a8a`.
- Branch `design-redesign`, created from `fluid-fm7-templates` before Task 1. One commit per task (more are fine), message in the imperative.

## Review Focus

1. **High-DPI scales 1.5 and 2.** Snap, glyph and pick radii are in logical pixels. Tests: Task 11 (radius at two zooms), Task 14 (HiDPI case), Task 22 (scale-2 child run).
2. **Extreme zoom.** The grid and every tolerance are relative to pixels per unit. Test: Task 11 `adaptiveGridStep` from 0.001 to 1000.
3. **Esc, tool switches and workspace switches mid-gesture** leave no half entity, stray Undo entry or contextual tab. Tests: Task 14 (Esc, tool switch), Task 22 (workspace switch while drawing).
4. **Deleting referenced geometry.** References go with it; features on a broken profile show a diagnostic. Tests: Task 17 (delete), Task 22 (feature on a deleted profile).
5. **Unusual datafiles** (CRLF, `FACETS`, upper case, `read` sections, a missing final newline). Tests: Task 24, Task 25, Task 30 (`cube.fe`, `mound.fe`, `tankex.fe`).

## Task index

| Task | Phase | Title | Tier | Depends on |
| --- | --- | --- | --- | --- |
| 1 | R1 | Ribbon placement and ribbon model | A | none |
| 2 | R1 | Evolver icon set | A | 1 |
| 3 | R1 | `RibbonBar` widget | B | 1, 2 |
| 4 | R1 | Ribbon host, run controls, menu-bar corner, new actions | B | 3 |
| 5 | R1 | Browser overlay | C | 4 |
| 6 | R1 | Panels to docks, Properties rail, layout persistence | B | 5 |
| 7 | R1 | Rewrite route helpers for the new layout | B | 6 |
| 8 | R1 | Start in Design on Untitled | A | 4 |
| 9 | R1 | Visual and start-up routes | B | 6, 8 |
| 10 | R1 | Checkpoint R1 (stop for user review) | B | 1-9 |
| 11 | R2 | Snaps and adaptive grid | A | 10 |
| 12 | R2 | Solver additions | A | 10 |
| 13 | R2 | Inference and constraints from a selection | A | 11, 12 |
| 14 | R2 | Sketch controller core and Line tool | A | 13 |
| 15 | R2 | Rectangle, Circle and Arc tools | A | 14 |
| 16 | R2 | Dimension tool and driven dimensions | A | 14 |
| 17 | R2 | Select tool: pick, window, delete, constraints, drag | A | 14 |
| 18 | R2 | Glyphs, dimension views and hints | A | 14 |
| 19 | R2 | Viewport routing and sketch drawing | C | 15-18 |
| 20 | R2 | Shell wiring, plane chooser, SKETCH actions, old panel removed | B | 19 |
| 21 | R2 | Sketch Palette, value boxes, context menu | C | 20 |
| 22 | R2 | Sketch route rewrite | B | 21 |
| 23 | R2 | Checkpoint R2 (stop for user review) | B | 11-22 |
| 24 | R3 | Datafile document: sections and ID offsets | A | 23 |
| 25 | R3 | Datafile document: names, blocks, embedded design | A | 24 |
| 26 | R3 | Design holds the user text; open, save, new | B | 25 |
| 27 | R3 | Datafile dock | C | 26 |
| 28 | R3 | Datafile geometry and selection sync | B | 27 |
| 29 | R3 | Preview, Apply and Solve from the `.fe` | B | 26 |
| 30 | R3 | Datafile route | B | 27-29 |
| 31 | R3 | Checkpoint R3 (stop for user review) | B | 24-30 |

## Later phases (each gets its own plan)

Write each later plan after the previous checkpoint is approved, in this file's format: the same header sections, numbered `### Task N:` blocks that each carry their read list, rules, interfaces, code, tests, commands and commit, and a tier per task. A Claude session may use superpowers:writing-plans for this; the result must not depend on any plugin.

| Phase | Spec | Scope | Checks |
| --- | --- | --- | --- |
| R4 Sketch entities and edit tools | 6.2, RD-9 | centre rectangle, 3-point and tangent arcs, 2- and 3-point circles, polygon, slot, point, fit-point spline, trim, extend, break, offset, fillet, mirror, patterns, project/include, curvature constraint | unit suite per tool (exact geometry, no dangling refs, Undo byte for byte); sketch route budgets for fillet and trim; checkpoint |
| R5 Command dialogs and history | 7, RD-3, RD-18 | `CommandDialog` base; Extrude, Revolve, primitives, Move/Rotate, Place on face, Fill tank, Offset plane, Axis, Measure, Design section tool; History bar; open-profile surface features | preview/commit/cancel unit tests; `design-commands` route; checkpoint |
| R6 Parametric walls and general roles | 8, RD-10 to RD-13 | spike first: `fe/tankex.fe` with its cylinder wall rewritten by hand as `BOUNDARY 2 PARAMETERS 2` (and `CONVEX` removed from both) must match the constraint version within 1e-6; then spline-wall fields, boundary and level-set walls, guards, Constraint/Film/Boundary-curve roles | spec section 11 rows for R6; checkpoint |
| R7 Release | 11 | templates re-authored with the new sketch UI and saved as `.fe` (the `--author-fluid-templates` helpers are rewritten here); user guide; full regression batch, `24-numerical.py`, protocol tests, CLI smoke; package rebuild and selftest | spec section 11 Release row |

---

### Task 1: [R1] Ribbon placement and ribbon model

**Tier:** A. **Depends on:** none (first task on branch `design-redesign`).

**Read first (only these):**
- `gui/actions.h` (whole file, 230 lines): `struct ActionSpec`.
- `gui/actions.cpp` lines 268-290 (`make()`), 2455-2510 (the Design action block and the icon table).
- `gui/tests/unit.h` (whole, 35 lines): the test harness.
- `gui/CMakeLists.txt` lines 30-60: how sources join `evolver-gui` and `evolver-gui-unit`.

**Rules:**
- Every operation is one `ActionSpec`; menus and search build from the registry. New ids use `coverageRow = "design.workspace"`.
- One statement per line in new code.

**Files:**
- Modify: `gui/actions.h`, `gui/actions.cpp`
- Create: `gui/ribbonmodel.h`, `gui/ribbonmodel.cpp`
- Test: `gui/tests/test_ribbonmodel.cpp`
- Modify: `gui/CMakeLists.txt` (`ribbonmodel.cpp` on both targets; the test on `evolver-gui-unit`)

**Produces (later tasks rely on these exact names):**
- `ActionSpec::ribbonTab`, `ribbonGroup` (`QString`), `ribbonOrder` (`int`), `ribbonLarge` (`bool`).
- `struct RibbonGroup { QString name; QStringList actionIds; };`
- `struct RibbonTab { QString name; QList<RibbonGroup> groups; bool contextual = false; };`
- `QList<RibbonTab> Ribbon::build(const QList<ActionSpec> &);`
- `QVector<bool> Ribbon::collapse(const QVector<int> &expanded, const QVector<int> &collapsed, int available);`
- New action ids: `design.show_fluid_setup`, `design.show_mesh`, `design.show_study`, `design.show_results`, `design.role_liquid`, `design.role_gas`, `design.role_wall`, `design.role_pinned`, `design.role_constraint`, `design.contact_angles`, `design.gravity`, `design.measure`, `design.offset_plane`, `design.axis`.

**Commands (PowerShell, repository root):**
```powershell
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
git checkout -b design-redesign fluid-fm7-templates   # only if the branch does not exist yet
cmake --build build-21-gui --parallel 2
build-21-gui/gui/bin/evolver-gui-unit.exe ribbonModel
```

- [ ] **Step 1: Write the failing test**

```cpp
// gui/tests/test_ribbonmodel.cpp
#include "unit.h"
#include "actions.h"
#include "ribbonmodel.h"
#include <QSet>

UNIT_SUITE(ribbonModel)
{
    const QList<RibbonTab> tabs = Ribbon::build(Actions::all());
    QStringList names;
    for (const RibbonTab &tab : tabs)
        names << tab.name;
    u.check(names == QStringList({"DESIGN", "FLUID", "MESH", "STUDY", "RESULTS", "SKETCH"}), "tab order");

    QSet<QString> seen;
    bool unique = true;
    bool registered = true;
    bool iconed = true;
    for (const RibbonTab &tab : tabs)
        for (const RibbonGroup &group : tab.groups)
            for (const QString &id : group.actionIds) {
                unique &= !seen.contains(id);
                seen.insert(id);
                const ActionSpec *spec = Actions::find(id);
                registered &= spec != nullptr;
                iconed &= spec && spec->icon.startsWith("ev-");
            }
    u.check(unique, "each action appears once on the ribbon");
    u.check(registered, "every ribbon action is registered");
    u.check(iconed, "every ribbon action names an Evolver icon");

    QStringList designGroups;
    for (const RibbonGroup &group : tabs[0].groups)
        designGroups << group.name;
    u.check(designGroups == QStringList({"CREATE", "MODIFY", "ASSIGN", "CONSTRUCT", "INSPECT", "STUDY"}), "DESIGN groups in order");
    u.check(tabs[0].groups[0].actionIds.value(0) == "design.sketch_new", "Create sketch leads CREATE");
    u.check(tabs[5].contextual && !tabs[0].contextual, "only SKETCH is contextual");

    bool run = false;
    for (const RibbonGroup &group : tabs[3].groups)
        if (group.name == "RUN")
            run = group.actionIds.contains("evolve.go") && group.actionIds.contains("design.study_stop");
    u.check(run, "STUDY RUN holds Run and Stop");

    u.check(Ribbon::collapse({300, 200, 100}, {60, 60, 60}, 700) == QVector<bool>({false, false, false}), "fits: nothing collapses");
    u.check(Ribbon::collapse({300, 200, 100}, {60, 60, 60}, 580) == QVector<bool>({false, false, true}), "rightmost group collapses first");
    u.check(Ribbon::collapse({300, 200, 100}, {60, 60, 60}, 500) == QVector<bool>({false, true, true}), "then the next one left");
    u.check(Ribbon::collapse({300, 200, 100}, {60, 60, 60}, 100) == QVector<bool>({true, true, true}), "everything collapses when nothing fits");
}
```

- [ ] **Step 2: Add the test and `ribbonmodel.cpp` to `evolver-gui-unit` in CMake, build, and confirm it fails**

Expected: compile error `ribbonmodel.h: No such file or directory`.

- [ ] **Step 3: Add the placement fields** to `struct ActionSpec` in `gui/actions.h`, after `QString icon;`:

```cpp
    // D-174 / RD-1: placement in the Design ribbon. An empty ribbonTab keeps
    // the action off the ribbon; menus and action search are unaffected.
    QString ribbonTab;
    QString ribbonGroup;
    int ribbonOrder = 0;
    bool ribbonLarge = false;
```

- [ ] **Step 4: Register the new actions** in `gui/actions.cpp`, directly after the `design.study_*` loop:

```cpp
    const QStringList extraIds = {"show_fluid_setup", "show_mesh", "show_study", "show_results",
                                  "role_liquid", "role_gas", "role_wall", "role_pinned", "role_constraint",
                                  "contact_angles", "gravity", "measure", "offset_plane", "axis"};
    const QStringList extraTitles = {"Fluid setup", "Mesh settings", "Study settings", "Results",
                                     "Liquid", "Gas bubble", "Wall", "Pinned edge", "Constraint surface",
                                     "Contact angles", "Gravity", "Measure", "Offset plane", "Axis"};
    for (int i = 0; i < extraIds.size(); ++i) {
        list << make("design." + extraIds[i], extraTitles[i], "Design",
                     "Edit the GUI-owned design document; no engine command.",
                     "fluid design ribbon", "datafile.htm", "vertices section", "", "", "", {}, false);
        list.last().coverageRow = "design.workspace";
    }
```

- [ ] **Step 5: Apply the placement table** at the end of `build()`, just before `return list;`:

```cpp
    struct Placement {
        const char *id;
        const char *tab;
        const char *group;
        int order;
        const char *icon;
        bool large;
    };
    static const Placement placements[] = {
        {"design.sketch_new", "DESIGN", "CREATE", 0, "ev-sketch", true},
        {"design.create_9", "DESIGN", "CREATE", 1, "ev-extrude", false},
        {"design.create_10", "DESIGN", "CREATE", 2, "ev-revolve", false},
        {"design.create_0", "DESIGN", "CREATE", 3, "ev-box", false},
        {"design.create_1", "DESIGN", "CREATE", 4, "ev-cylinder", false},
        {"design.create_2", "DESIGN", "CREATE", 5, "ev-sphere", false},
        {"design.create_4", "DESIGN", "CREATE", 6, "ev-plate", false},
        {"design.create_7", "DESIGN", "CREATE", 7, "ev-tank", false},
        {"design.move", "DESIGN", "MODIFY", 0, "ev-move", false},
        {"design.rotate", "DESIGN", "MODIFY", 1, "ev-rotate", false},
        {"design.place", "DESIGN", "MODIFY", 2, "ev-place", false},
        {"design.duplicate", "DESIGN", "MODIFY", 3, "ev-duplicate", false},
        {"design.delete", "DESIGN", "MODIFY", 4, "ev-delete", false},
        {"design.add_parameter", "DESIGN", "MODIFY", 5, "ev-parameter", false},
        {"design.role_liquid", "DESIGN", "ASSIGN", 0, "ev-liquid", false},
        {"design.role_gas", "DESIGN", "ASSIGN", 1, "ev-bubble", false},
        {"design.role_wall", "DESIGN", "ASSIGN", 2, "ev-wall", false},
        {"design.role_pinned", "DESIGN", "ASSIGN", 3, "ev-pinned", false},
        {"design.role_constraint", "DESIGN", "ASSIGN", 4, "ev-constraint", false},
        {"design.offset_plane", "DESIGN", "CONSTRUCT", 0, "ev-plane", false},
        {"design.axis", "DESIGN", "CONSTRUCT", 1, "ev-axis", false},
        {"design.measure", "DESIGN", "INSPECT", 0, "ev-measure", false},
        {"viewport.section", "DESIGN", "INSPECT", 1, "ev-section", false},
        {"design.preview_mesh", "DESIGN", "INSPECT", 2, "ev-mesh", false},
        {"design.study_generate", "DESIGN", "STUDY", 0, "ev-generate", true},
        {"design.show_fluid_setup", "FLUID", "MATERIALS", 0, "ev-fluids", false},
        {"design.contact_angles", "FLUID", "CONTACT", 0, "ev-contact", false},
        {"design.gravity", "FLUID", "LOADS", 0, "ev-gravity", false},
        {"design.fill_tank", "FLUID", "LOADS", 1, "ev-fill", false},
        {"design.show_mesh", "MESH", "SIZING", 0, "ev-sizing", false},
        {"design.show_study", "STUDY", "GENERATE", 0, "ev-settings", false},
        {"design.study_preview", "STUDY", "GENERATE", 1, "ev-preview", false},
        {"design.study_apply", "STUDY", "RUN", 0, "ev-apply", false},
        {"design.study_solve", "STUDY", "RUN", 1, "ev-solve", true},
        {"evolve.go", "STUDY", "RUN", 2, "ev-run", false},
        {"design.study_stop", "STUDY", "RUN", 3, "ev-stop", false},
        {"design.study_detach", "STUDY", "EXPORT", 0, "ev-detach", false},
        {"design.show_results", "RESULTS", "REPORT", 0, "ev-results", false},
        {"design.sketch_tool_select", "SKETCH", "CREATE", 0, "ev-select", false},
        {"design.sketch_tool_line", "SKETCH", "CREATE", 1, "ev-line", false},
        {"design.sketch_tool_rectangle", "SKETCH", "CREATE", 2, "ev-rectangle", false},
        {"design.sketch_tool_circle", "SKETCH", "CREATE", 3, "ev-circle", false},
        {"design.sketch_tool_arc", "SKETCH", "CREATE", 4, "ev-arc", false},
        {"design.sketch_finish", "SKETCH", "FINISH", 0, "ev-finish", true},
    };
    for (ActionSpec &spec : list)
        for (const Placement &p : placements)
            if (spec.id == QLatin1String(p.id)) {
                spec.ribbonTab = p.tab;
                spec.ribbonGroup = p.group;
                spec.ribbonOrder = p.order;
                spec.ribbonLarge = p.large;
                spec.icon = p.icon;
            }
```

`design.sketch_tool_polyline` gets no placement; Task 14's Line tool chains replace it.

- [ ] **Step 6: Write the ribbon model**

```cpp
// gui/ribbonmodel.h
#pragma once
#include "actions.h"

struct RibbonGroup {
    QString name;
    QStringList actionIds;
};

struct RibbonTab {
    QString name;
    QList<RibbonGroup> groups;
    bool contextual = false;
};

namespace Ribbon {
// D-174: tab order, and group order inside each tab, are fixed here; the
// registry only says which tab and group an action belongs to.
QList<RibbonTab> build(const QList<ActionSpec> &);
// Collapse groups right to left until the row fits `available` pixels.
QVector<bool> collapse(const QVector<int> &expandedWidths, const QVector<int> &collapsedWidths, int available);
}
```

```cpp
// gui/ribbonmodel.cpp
#include "ribbonmodel.h"
#include <algorithm>

namespace {
const QList<QPair<QString, QStringList>> &order()
{
    static const QList<QPair<QString, QStringList>> tabs = {
        {"DESIGN", {"CREATE", "MODIFY", "ASSIGN", "CONSTRUCT", "INSPECT", "STUDY"}},
        {"FLUID", {"MATERIALS", "ASSIGN", "CONTACT", "LOADS"}},
        {"MESH", {"SIZING", "PREVIEW"}},
        {"STUDY", {"GENERATE", "RUN", "CHECK", "EXPORT"}},
        {"RESULTS", {"REPORT"}},
        {"SKETCH", {"CREATE", "MODIFY", "CONSTRAINTS", "DIMENSION", "FINISH"}},
    };
    return tabs;
}
}

namespace Ribbon {
QList<RibbonTab> build(const QList<ActionSpec> &actions)
{
    QList<RibbonTab> tabs;
    for (const auto &entry : order()) {
        RibbonTab tab;
        tab.name = entry.first;
        tab.contextual = entry.first == "SKETCH";
        for (const QString &groupName : entry.second) {
            QList<const ActionSpec *> members;
            for (const ActionSpec &spec : actions)
                if (spec.ribbonTab == tab.name && spec.ribbonGroup == groupName)
                    members << &spec;
            std::stable_sort(members.begin(), members.end(), [](const ActionSpec *a, const ActionSpec *b) {
                return a->ribbonOrder < b->ribbonOrder;
            });
            if (members.isEmpty())
                continue;
            RibbonGroup group;
            group.name = groupName;
            for (const ActionSpec *spec : members)
                group.actionIds << spec->id;
            tab.groups << group;
        }
        tabs << tab;
    }
    return tabs;
}

QVector<bool> collapse(const QVector<int> &expanded, const QVector<int> &collapsed, int available)
{
    QVector<bool> result(expanded.size(), false);
    auto width = [&] {
        int total = 0;
        for (int i = 0; i < expanded.size(); ++i)
            total += result[i] ? collapsed.value(i) : expanded[i];
        return total;
    };
    for (int i = int(expanded.size()) - 1; i >= 0 && width() > available; --i)
        result[i] = true;
    return result;
}
}
```

- [ ] **Step 7: Build and run** `evolver-gui-unit.exe ribbonModel`. Expected: every line `PASS`.

- [ ] **Step 8: Commit**

```bash
git add gui/actions.h gui/actions.cpp gui/ribbonmodel.h gui/ribbonmodel.cpp gui/tests/test_ribbonmodel.cpp gui/CMakeLists.txt
git commit -m "Ribbon placement in the action registry and the ribbon model"
```

**Done when:** `ribbonModel` passes; the GUI target still builds.

### Task 2: [R1] Evolver icon set

**Tier:** A. **Depends on:** Task 1 (icon names in the placement table).

**Read first (only these):**
- `planning/fluid/mockups/Ribbon.dc.html` (the drawings: each `<button ... aria-label="X">` holds one `<svg>`).
- `gui/theme.cpp` lines 90-120 (`Theme::icon`: replaces `currentColor`, looks in `:/icons/lucide/` first, then `:/icons/evolver/`).
- `gui/CMakeLists.txt` lines 45-60 (icon resources are globbed from `gui/resources/icons/*/*.svg`).
- `gui/tests/test_theme.cpp` (whole).

**Rules:** file names start with `ev-` (so Lucide names never shadow them). 24 px viewBox, `stroke-width="1.6"`, `stroke-linecap="round"`, `stroke-linejoin="round"`, `fill="none"` on the root, `currentColor` for the main stroke, accent hexes as listed in the mockup. Self-close SVG elements (`<path .../>`); the mockup's explicit closing tags are only for its HTML format.

**Files:** Create `gui/resources/icons/evolver/ev-*.svg` (one file per name below). Modify `gui/tests/test_theme.cpp` and `gui/CMakeLists.txt` (add the icon resource and `ribbonmodel.cpp` to `evolver-gui-unit`: `qt_add_resources(evolver-gui-unit unit-icons PREFIX "/" BASE resources FILES ${EVOLVER_ICON_FILES})`).

**Icon names and their source (`aria-label` in `Ribbon.dc.html`, unless a path is given):**

| Name | Source | Name | Source |
| --- | --- | --- | --- |
| ev-sketch | Create sketch | ev-extrude | Extrude |
| ev-revolve | Revolve | ev-box | Box |
| ev-cylinder | Cylinder | ev-sphere | Sphere |
| ev-plate | Plate | ev-tank | Tank |
| ev-move | Move | ev-rotate | Rotate |
| ev-place | Place on face | ev-duplicate | Duplicate |
| ev-delete | Delete | ev-liquid | Liquid |
| ev-bubble | Gas bubble | ev-wall | Wall |
| ev-pinned | Pinned edge | ev-constraint | Constraint surface |
| ev-boundary-curve | Boundary curve | ev-ghost | Ghost |
| ev-plane | Offset plane | ev-axis | Axis |
| ev-measure | Measure | ev-section | Section |
| ev-mesh | Preview mesh | ev-generate | Generate datafile (the svg inside the button) |
| ev-fluids | Fluids table | ev-library | Fluid library |
| ev-contact | Contact angles | ev-tensions | Interface tensions |
| ev-gravity | Gravity | ev-fill | Fill tank |
| ev-sizing | Local sizing | ev-contact-lines | Highlight contact lines |
| ev-show-datafile | Show datafile | ev-preview | Preview in disposable engine |
| ev-apply | Apply (load into engine) | ev-solve | Solve (its play triangle; use `fill="currentColor"`) |
| ev-stop | Stop | ev-stability | Stability check |
| ev-virtual-work | Virtual work | ev-detach | Open in Author (detach) |
| ev-export | Save datafile as | ev-report | Update report |
| ev-force | Plate force | ev-csv | Export CSV |
| ev-line | Line (L) | ev-rectangle | Rectangle (R) |
| ev-circle | Circle (C) | ev-arc | Arc (A) |
| ev-polygon | Polygon | ev-slot | Slot |
| ev-spline | Spline | ev-point | Point |
| ev-fillet | Fillet | ev-trim | Trim (T) |
| ev-extend | Extend | ev-offset | Offset (O) |
| ev-mirror | Mirror | ev-pattern | Pattern |
| ev-project | Project or include face edges (P) | ev-dimension | Sketch dimension (D) |
| ev-finish | Finish sketch | ev-construction | Construction toggle (X) |
| ev-c-horizontal | Horizontal / vertical | ev-c-coincident | Coincident |
| ev-c-tangent | Tangent | ev-c-equal | Equal |
| ev-c-parallel | Parallel | ev-c-perpendicular | Perpendicular |
| ev-c-fix | Fix | ev-c-midpoint | Midpoint |
| ev-c-concentric | Concentric | ev-c-collinear | Collinear |
| ev-c-symmetric | Symmetric | ev-c-on-curve | Point on curve |
| ev-c-curvature | Curvature (smooth) | ev-save | Save design |
| ev-undo | Design undo | ev-redo | Design redo |
| ev-search | Search actions | ev-select | path `M5 3l6 16 2.5-6.5L20 10z` |
| ev-parameter | path `M5 4h4M7 4v16M5 20h4M15 4h4M17 4v16M15 20h4` | ev-document | path `M14 3H6v18h12V7zM14 3v4h4` |
| ev-origin | path `M12 4v16M4 12h16`, stroke `#e7c36a` | ev-folder | path `M3 6h6l2 2h10v11H3z` |
| ev-settings | paths `M4 7h10M18 7h2M4 17h4M12 17h8` + circles (16,7,r2) and (10,17,r2) | ev-results | path `M4 20V10M10 20V4M16 20v-7M22 20H2` |
| ev-run | path `M7 4l13 8-13 8z` (outline) | ev-collapse | path `M15 6l-6 6 6 6` |

Example file `ev-tank.svg`:

```xml
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round"><path d="M5 5v13c0 1.4 3.1 2.5 7 2.5s7-1.1 7-2.5V5"/><path d="M5 13c0 1.4 3.1 2.5 7 2.5s7-1.1 7-2.5" stroke="#5aa9ff"/></svg>
```

When a mockup svg sets `stroke` on its root to an accent (for example Liquid uses `stroke="#5aa9ff"`), keep that accent on the root.

- [ ] **Step 1: Write the failing test** (append to the `theme` suite; add `#include "actions.h"`, `#include "ribbonmodel.h"`, `#include <QFile>`):

```cpp
    // RD-19: every ribbon icon resolves to an Evolver SVG, and accents survive recolouring.
    for (const RibbonTab &tab : Ribbon::build(Actions::all()))
        for (const RibbonGroup &group : tab.groups)
            for (const QString &id : group.actionIds) {
                const QString name = Actions::find(id)->icon;
                u.check(QFile::exists(":/icons/evolver/" + name + ".svg"), "icon file " + name);
                u.check(!Theme::icon(name).isNull(), "icon renders " + name);
            }
    for (const char *name : {"ev-save", "ev-undo", "ev-redo", "ev-search", "ev-document", "ev-origin", "ev-c-fix", "ev-dimension"})
        u.check(QFile::exists(QString(":/icons/evolver/") + name + ".svg"), QString("icon file ") + name);
    QFile liquid(":/icons/evolver/ev-liquid.svg");
    u.check(liquid.open(QIODevice::ReadOnly) && liquid.readAll().contains("#5aa9ff"), "liquid accent is a fixed colour");
```

- [ ] **Step 2: Build; run `evolver-gui-unit.exe theme`.** Expected: `FAIL theme: icon file ev-sketch` and others.
- [ ] **Step 3: Create every file in the table.**
- [ ] **Step 4: Re-run CMake configure if needed (the glob only refreshes at configure: `cmake build-21-gui`), build, run `theme`.** Expected: all `PASS`.
- [ ] **Step 5: Commit**

```bash
git add gui/resources/icons/evolver gui/tests/test_theme.cpp gui/CMakeLists.txt
git commit -m "Evolver line icon set for the Design workspace"
```

**Done when:** `theme` passes and every file in the table exists.

### Task 3: [R1] `RibbonBar` widget

**Tier:** B. **Depends on:** Tasks 1, 2.

**Read first (only these):** `gui/ribbonmodel.h` (Task 1); `gui/theme.h` (whole, about 40 lines); `planning/fluid/mockups/Ribbon.dc.html` lines 1-60 (layout and sizes); `gui/docktitle.h` (style of a small Qt widget in this codebase).

**Rules:** No engine command from this widget; it only calls `triggered(id)` and `workspaceChosen(i)`. Object names below are used by routes; keep them exact.

**Files:** Create `gui/ribbon.h`, `gui/ribbon.cpp`; add `ribbon.cpp` to `evolver-gui` in `gui/CMakeLists.txt` (and `ribbonmodel.cpp` if Task 1 put it only on the unit target).

**Interface (write exactly):**

```cpp
// gui/ribbon.h
#pragma once
#include "ribbonmodel.h"
#include <QHash>
#include <QWidget>
#include <functional>
class QHBoxLayout;
class QLabel;
class QStackedWidget;
class QTabBar;
class QToolButton;

// D-174 / RD-1: the Design ribbon. Row 1: workspace switch, tabs, document
// name, Save/Undo/Redo. Row 2: the current tab's groups.
class RibbonBar : public QWidget {
public:
    explicit RibbonBar(const QList<RibbonTab> &tabs, QWidget *parent = nullptr);
    std::function<void(const QString &actionId)> triggered;
    std::function<void(int workspaceIndex)> workspaceChosen;
    void setCurrentTab(const QString &name);
    QString currentTab() const;
    void setContextualVisible(const QString &name, bool visible);
    void setDocumentName(const QString &name);
    void addGroupWidget(const QString &tab, const QString &group, QWidget *widget);
    QToolButton *button(const QString &actionId) const;
    void setActionEnabled(const QString &actionId, bool enabled, const QString &tooltip);
protected:
    void resizeEvent(QResizeEvent *) override;
private:
    struct GroupView {
        QString tab;
        QString name;
        QWidget *expanded = nullptr;
        QToolButton *collapsed = nullptr;
        QHBoxLayout *row = nullptr;
    };
    QList<RibbonTab> model;
    QTabBar *tabs = nullptr;
    QStackedWidget *pages = nullptr;
    QLabel *documentName = nullptr;
    QList<GroupView> groups;
    QHash<QString, QToolButton *> buttons;
    QWidget *buildGroup(const QString &tab, const RibbonGroup &group);
    void relayout();
};
```

**Behaviour:**
- Fixed height 96 px at scale 1: row 1 is 30 px, row 2 is 64 px, plus 2 px of margins.
- Row 1, left to right:
  - The workspace `QToolButton` (`ribbonWorkspace`, icon `ev-document`, text "DESIGN", `InstantPopup`), whose menu "Explore / Evolve", "Author", "Design" calls `workspaceChosen(0|1|2)`.
  - The `QTabBar` (`designRibbonTabs`, document mode, not expanding), with one tab per non-contextual `RibbonTab`.
  - A stretch, then the document `QLabel` (`ribbonDocument`).
  - Tool buttons `ribbon_save` (`ev-save`), `ribbon_undo` (`ev-undo`) and `ribbon_redo` (`ev-redo`), calling `triggered("design.save" | "design.undo" | "design.redo")`.
- Row 2: a `QStackedWidget` (`designRibbonPages`) with one page per tab, contextual tabs included, each named `ribbonPage_<TAB>`. Each page is a row of groups ending with a stretch.
- A group is a column with a 1 px right border `#2a3344`, holding:
  - A buttons row. Normal buttons are 36x36 `QToolButton`s with 22 px icons, auto-raise and icon only. `ribbonLarge` buttons show the text beside the icon.
  - A flat label button (`ribbonGroupLabel_<TAB>_<GROUP>`) with the group name in 10.5 px semibold capitals and a small down arrow. Its `QMenu` lists every action in the group with icon and title.
  - The CONSTRAINTS group lays its buttons in a 7-column `QGridLayout` of 24x22 buttons with 15 px icons.
- The collapsed form of a group is one `QToolButton` with the group's first action icon, the group name under it (`Qt::ToolButtonTextUnderIcon`) and the same menu.
- Button object name: `"ribbon_" + id` with every `.` replaced by `_`. Tooltip: the action title; accessible name: the action title. Clicking calls `triggered(id)`.
- `relayout()` gathers the current tab's groups' `sizeHint().width()` in both forms and calls `Ribbon::collapse(expanded, collapsed, pages->width())`. It shows one form per group and stores the collapsed group names in the widget property `collapsedGroups` (a `QStringList`).
- `setContextualVisible("SKETCH", true)` adds a tab "SKETCH" with text colour `#7ee2b2`, makes it current and shows its page. `false` removes the tab and returns to DESIGN.
- `setActionEnabled` enables or disables the button and replaces its tooltip.

**Code to adapt (core of the constructor):**

```cpp
RibbonBar::RibbonBar(const QList<RibbonTab> &tabModel, QWidget *parent)
    : QWidget(parent), model(tabModel)
{
    auto column = new QVBoxLayout(this);
    column->setContentsMargins(4, 0, 4, 2);
    column->setSpacing(0);
    auto top = new QHBoxLayout;
    top->setSpacing(4);
    auto workspace = new QToolButton;
    workspace->setObjectName("ribbonWorkspace");
    workspace->setText("DESIGN");
    workspace->setIcon(Theme::icon("ev-document"));
    workspace->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    workspace->setPopupMode(QToolButton::InstantPopup);
    auto menu = new QMenu(workspace);
    const QStringList names = {"Explore / Evolve", "Author", "Design"};
    for (int i = 0; i < names.size(); ++i)
        menu->addAction(names[i], this, [this, i] {
            if (workspaceChosen)
                workspaceChosen(i);
        });
    workspace->setMenu(menu);
    top->addWidget(workspace);
    tabs = new QTabBar;
    tabs->setObjectName("designRibbonTabs");
    tabs->setDocumentMode(true);
    tabs->setExpanding(false);
    pages = new QStackedWidget;
    pages->setObjectName("designRibbonPages");
    for (const RibbonTab &tab : model) {
        auto page = new QWidget;
        page->setObjectName("ribbonPage_" + tab.name);
        auto row = new QHBoxLayout(page);
        row->setContentsMargins(0, 2, 0, 2);
        row->setSpacing(0);
        for (const RibbonGroup &group : tab.groups)
            row->addWidget(buildGroup(tab.name, group));
        row->addStretch();
        pages->addWidget(page);
        if (!tab.contextual)
            tabs->addTab(tab.name);
    }
    connect(tabs, &QTabBar::currentChanged, this, [this](int index) {
        if (index >= 0)
            setCurrentTab(tabs->tabText(index));
    });
    top->addWidget(tabs);
    top->addStretch();
    documentName = new QLabel;
    documentName->setObjectName("ribbonDocument");
    top->addWidget(documentName);
    // ... ribbon_save, ribbon_undo, ribbon_redo as described ...
    column->addLayout(top);
    column->addWidget(pages);
    setFixedHeight(96);
}
```

- [ ] **Step 1: Write `ribbon.h` and `ribbon.cpp`** per the interface and behaviour above.
- [ ] **Step 2: Build.** Expected: no errors or warnings from `ribbon.cpp`.
- [ ] **Step 3: Commit**

```bash
git add gui/ribbon.h gui/ribbon.cpp gui/CMakeLists.txt
git commit -m "RibbonBar widget built from the ribbon model"
```

**Done when:** the GUI target builds; the widget is not yet shown (Task 4 hosts it).

### Task 4: [R1] Ribbon host, run controls, menu-bar corner, new actions

**Tier:** B. **Depends on:** Task 3.

**Read first (only these):**
- `gui/fluid/designpanel.cpp` lines 79-162 (`buildDesignWorkspace`), 196-220 (`setDesignMode`) and 364-476 (`runDesignAction`).
- `gui/shell.h` lines 80-140 (Design members).
- `gui/workflow.cpp` lines 84-130 (`runAction("evolve.go", ...)` and Stop).
- `gui/author.cpp` lines 556-562 (the `workspaceMode` combo box).
- `gui/actions.h` lines 300-320 (`runAction` signatures are in `gui/shell.h` at about line 312; read that line too).

**Rules:** Design never sends an engine command except STUDY actions; Run uses the same registry action `evolve.go` as the workflow toolbar. Keep the `workspaceMode` combo as the single source of truth for the workspace.

**Files:**
- Create: `gui/fluid/designworkspace.cpp`. Move `Shell::buildDesignWorkspace()` and `Shell::setDesignMode()` here from `designpanel.cpp` unchanged, then edit them. Reformat what you move to one statement per line.
- Modify: `gui/fluid/designpanel.cpp`, `gui/shell.h`, `gui/shell.cpp`, `gui/CMakeLists.txt` (add `fluid/designworkspace.cpp` to `evolver-gui`).

**Produces:** Shell members `RibbonBar *ribbon = nullptr; QToolBar *ribbonHost = nullptr; QSpinBox *designRunCount = nullptr;`, and Shell functions `bool runRibbonAction(const QString &id)` and `bool showDesignPanel(const QString &name)` (this task adds a stub returning `false`; Task 6 implements it).

- [ ] **Step 1: Host the ribbon.** In `buildDesignWorkspace()`:

```cpp
    ribbon = new RibbonBar(Ribbon::build(Actions::all()));
    ribbon->setObjectName("designRibbon");
    ribbon->triggered = [this](const QString &id) {
        runRibbonAction(id);
    };
    ribbon->workspaceChosen = [this](int index) {
        if (auto mode = findChild<QComboBox *>("workspaceMode"))
            mode->setCurrentIndex(index);
    };
    designRunCount = new QSpinBox;
    designRunCount->setObjectName("designRunCount");
    designRunCount->setRange(1, 100000);
    designRunCount->setValue(10);
    designRunCount->setAccessibleName("Iterations to run");
    designRunCount->setToolTip("Iteration count used by Run");
    ribbon->addGroupWidget("STUDY", "RUN", designRunCount);
    ribbonHost = new QToolBar("Design ribbon", this);
    ribbonHost->setObjectName("designRibbonHost");
    ribbonHost->setMovable(false);
    ribbonHost->setFloatable(false);
    ribbonHost->addWidget(ribbon);
    addToolBarBreak(Qt::TopToolBarArea);
    addToolBar(Qt::TopToolBarArea, ribbonHost);
    ribbonHost->hide();
```

- [ ] **Step 2: Swap toolbars with the workspace.** In `setDesignMode(bool on)`, beside the existing dock preservation:

```cpp
    for (const char *name : {"workflow", "workspace"})
        if (auto bar = findChild<QToolBar *>(name)) {
            if (on) {
                bar->setProperty("beforeDesignVisible", bar->isVisible());
                bar->hide();
            } else if (bar->property("beforeDesignVisible").toBool()) {
                bar->show();
            }
        }
    ribbonHost->setVisible(on);
    if (on)
        ribbon->setDocumentName(designPath.isEmpty() ? "Untitled" : QFileInfo(designPath).fileName());
```

- [ ] **Step 3: Add `runRibbonAction`**

```cpp
bool Shell::runRibbonAction(const QString &id)
{
    if (id == "evolve.go")
        return runAction("evolve.go", {{"count", QString::number(designRunCount->value())}}, "Design ribbon");
    if (id == "design.undo") {
        designUndo.undo();
        return true;
    }
    if (id == "design.redo") {
        designUndo.redo();
        return true;
    }
    if (id == "viewport.section") {
        statusBar()->showMessage(viewport->sectionRefusal ? viewport->sectionRefusal() : QString("Section plane requires the Explore / Evolve engine viewport"));
        return false;
    }
    return runDesignAction(id);
}
```

- [ ] **Step 4: Handle the new action ids** at the top of the general branch of `runDesignAction` (after `const auto operation=id.section('.',1);`):

```cpp
    if (operation.startsWith("role_")) {
        static const QHash<QString, Fluid::Role> roles = {
            {"role_liquid", Fluid::Role::Liquid}, {"role_gas", Fluid::Role::Gas},
            {"role_wall", Fluid::Role::Wall}, {"role_pinned", Fluid::Role::PinnedEdge}};
        if (!roles.contains(operation)) {
            statusBar()->showMessage("Constraint surfaces arrive in phase R6");
            return false;
        }
        auto after = design;
        bool changed = false;
        for (auto &feature : after.features)
            if (feature.id == designSelection) {
                feature.role = roles.value(operation);
                changed = true;
            }
        if (!changed) {
            statusBar()->showMessage("Select a feature first");
            return false;
        }
        applyDesignEdit(after, "Set role");
        return true;
    }
    if (operation == "show_fluid_setup" || operation == "contact_angles" || operation == "gravity")
        return showDesignPanel("Fluid setup");
    if (operation == "show_mesh")
        return showDesignPanel("Mesh");
    if (operation == "show_study")
        return showDesignPanel("Study");
    if (operation == "show_results")
        return showDesignPanel("Results");
    if (operation == "measure" || operation == "offset_plane" || operation == "axis") {
        statusBar()->showMessage("Arrives in phase R5");
        return false;
    }
```

- [ ] **Step 5: Menu-bar corner (every workspace).** In the `Shell` constructor, after the menus exist, call `menuBar()->setCornerWidget(corner, Qt::TopRightCorner)`, where `corner` is a widget holding:
  - a `QLabel` `engineChip`: a 7 px dot plus "Engine ready", "Engine busy" or "No engine". Update it wherever the status bar's engine text is set today (search `shell.cpp` for `statusBar()->showMessage` calls that mention the engine; add one helper `void Shell::refreshEngineChip()` and call it there);
  - a flat `QPushButton` `ribbonSearch` (width 270, text "Search actions", right-aligned hint `Ctrl+Shift+A`, icon `ev-search`) that opens the existing action search exactly as the existing Ctrl+Shift+A shortcut does (find it with `grep -n "ActionSearch" gui/*.cpp`).
- [ ] **Step 6: Build.** Then run the existing unit suites: `ctest --test-dir build-21-gui -R gui-unit --output-on-failure`. Expected: all pass.
- [ ] **Step 7: Commit**

```bash
git add gui/fluid/designworkspace.cpp gui/fluid/designpanel.cpp gui/shell.h gui/shell.cpp gui/CMakeLists.txt
git commit -m "Design ribbon host with run controls in STUDY"
```

**Done when:** builds; unit suites pass; switching to Design shows the ribbon and hides the `workflow` and `workspace` toolbars (checked by the Task 9 route).

### Task 5: [R1] Browser overlay

**Tier:** C. **Depends on:** Task 4.

**Read first (only these):**
- `gui/shell.cpp` lines 45-60 (`viewportCentre` creation).
- `gui/fluid/designpanel.cpp` lines 47-70 (`DesignTree`), 79-115 (the Browser tree's signals), 222-242 (`renderDesign` tree rebuild).
- `gui/theme.h` (`Theme::tokens`, `Theme::current`, `Theme::icon`).

**Rules:** Never reparent the viewport. The overlay is a child of `viewportCentre`, a sibling above the viewport. Keep the tree's object name `designTree` and its existing signal connections (routes use them).

**Files:** Create `gui/fluid/browseroverlay.h`, `gui/fluid/browseroverlay.cpp`. Modify `gui/fluid/designworkspace.cpp`, `gui/fluid/designpanel.cpp`, `gui/shell.h`, `gui/shell.cpp`, `gui/CMakeLists.txt` (`evolver-gui`).

**Produces:**

```cpp
// gui/fluid/browseroverlay.h
#pragma once
#include <QTreeWidget>
#include <QWidget>
#include <functional>
class QLabel;
class QToolButton;

// Drag-to-reorder tree (moved unchanged from designpanel.cpp) that paints a
// translucent backing behind each row's own text (RD-2, spec 5.3).
class DesignTree : public QTreeWidget {
public:
    std::function<void()> reordered;
    QRect backingRect(const QModelIndex &index) const;   // viewport coordinates
protected:
    void dropEvent(QDropEvent *) override;
    void drawRow(QPainter *, const QStyleOptionViewItem &, const QModelIndex &) const override;
};

class BrowserOverlay : public QWidget {
public:
    explicit BrowserOverlay(QWidget *viewportCentre);
    DesignTree *tree() const { return items; }
    void setCollapsed(bool);
    bool collapsed() const { return folded; }
    void updateMask();
    QRegion rowRegion() const;      // overlay coordinates
    QRect headerRect() const;
protected:
    bool eventFilter(QObject *, QEvent *) override;
private:
    DesignTree *items = nullptr;
    QWidget *header = nullptr;
    bool folded = false;
};
```

Shell members: `BrowserOverlay *browser = nullptr;` and `QWidget *viewportCentre = nullptr;` (assign the constructor's local `viewportCentre` to this member).

**Code for the row backing and mask:**

```cpp
QRect DesignTree::backingRect(const QModelIndex &index) const
{
    const QRect cell = visualRect(index);
    const int text = fontMetrics().horizontalAdvance(index.data(Qt::DisplayRole).toString());
    const int icon = index.data(Qt::DecorationRole).isNull() ? 0 : iconSize().width() + 6;
    const int check = index.data(Qt::CheckStateRole).isValid() ? 22 : 0;
    return QRect(0, cell.top() + 1, cell.left() + check + icon + text + 16, cell.height() - 2);
}

void DesignTree::drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const auto tokens = Theme::tokens(Theme::current());
    QColor fill = tokens.panel;
    fill.setAlpha(option.state & QStyle::State_MouseOver ? 210 : 184);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    const QRect backing = backingRect(index);
    painter->drawRoundedRect(backing, 4, 4);
    if (selectionModel() && selectionModel()->isSelected(index)) {
        QColor accent = tokens.accent;
        accent.setAlpha(70);
        painter->setBrush(accent);
        painter->drawRoundedRect(backing, 4, 4);
    }
    painter->restore();
    QStyleOptionViewItem plain = option;
    plain.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver);
    QTreeWidget::drawRow(painter, plain, index);
}

QRegion BrowserOverlay::rowRegion() const
{
    QRegion region;
    for (QTreeWidgetItemIterator it(items); *it; ++it) {
        const QModelIndex index = items->indexFromItem(*it);
        const QRect cell = items->visualRect(index);
        if (!cell.isValid() || !items->viewport()->rect().intersects(cell))
            continue;
        const QRect backing = items->backingRect(index);
        region += QRect(items->viewport()->mapTo(this, backing.topLeft()), backing.size());
    }
    return region;
}

void BrowserOverlay::updateMask()
{
    setMask(rowRegion() + QRegion(headerRect()));
}
```

Check the exact member names of `Theme::Tokens` (`panel`, `accent`) in `gui/theme.h`; use the nearest equivalents if they differ, and say which in the report.

**Behaviour:**
- Geometry: x 8, y 8 in `viewportCentre`, width 260, height = `viewportCentre` height − 16. It is updated by the event filter on `viewportCentre` `QEvent::Resize`, which then calls `updateMask()`.
- Transparency: `setAttribute(Qt::WA_NoSystemBackground)` and `setAutoFillBackground(false)` on the overlay. On the tree: `setFrameShape(QFrame::NoFrame)`, `viewport()->setAutoFillBackground(false)`, and the style sheet `QTreeWidget { background: transparent; } QTreeWidget::item:selected, QTreeWidget::item:hover { background: transparent; }`. Also set `setAttribute(Qt::WA_TranslucentBackground)` on the tree's viewport.
- Header chip (`browserHeader`, the same backing): "BROWSER" `QLabel` and a `QToolButton` `browserCollapse` (icon `ev-collapse`). Collapsed shows only the chip, and the tree is hidden.
- Mode chip `designModeChip` ("Design · local camera") right of the header chip, same backing.
- `updateMask()` is called on `itemExpanded`, `itemCollapsed`, the tree's vertical scroll bar `valueChanged`, the resize, `setCollapsed`, and at the end of `Shell::renderDesign()`.
- Icons in `renderDesign()`: Parameters `ev-parameter`, Fluids `ev-fluids`, Sketches `ev-sketch`, features by role (`ev-liquid`, `ev-bubble`, `ev-wall`, `ev-pinned`, `ev-ghost`).
- `browser->raise()` after creation; later overlays (Tasks 21, 27) are raised after it.

- [ ] **Step 1: Write the overlay** and move `DesignTree` (with its `dropEvent` unchanged) into `browseroverlay.cpp`.
- [ ] **Step 2: Replace the `designBrowser` dock.** In `buildDesignWorkspace()`, create `browser = new BrowserOverlay(viewportCentre); browser->setObjectName("designBrowser"); browser->tree()->setObjectName("designTree"); browser->hide();` and keep every existing tree connection (now on `browser->tree()`). Remove the `QDockWidget` "Browser". Replace each `if(!designDock) return;` guard with `if(!browser) return;`, set `designDock` to `nullptr` forever (keep the member for now), and in `setDesignMode` call `browser->setVisible(on)`.
- [ ] **Step 3: Build.** Then run the existing route `design-workspace`: `planning/gui/validation/regressions.ps1 -Build build-21-gui -Engine build-native/bin/evolver-engine.exe -Routes design-workspace`. Expected: the Browser checks (they find `designTree`) pass. The tab-helper checks fail until Task 7: list their names in your report.
- [ ] **Step 4: Commit**

```bash
git add gui/fluid/browseroverlay.h gui/fluid/browseroverlay.cpp gui/fluid/designworkspace.cpp gui/fluid/designpanel.cpp gui/shell.h gui/shell.cpp gui/CMakeLists.txt
git commit -m "Transparent Browser overlay on the Design viewport"
```

**Done when:** builds; in Design the Browser floats over the viewport. The mask is verified by Task 9.

### Task 6: [R1] Panels to docks, Properties rail, layout persistence

**Tier:** B. **Depends on:** Task 5.

**Read first (only these):** `gui/fluid/designpanel.cpp` lines 335-362 (`buildDesignTools`) and 508-637 (`renderDesignTools`); `gui/fluid/designworkspace.cpp` (Tasks 4-5); `gui/shell.cpp` lines 40-60 and the `resetLayout()` function (find it with `grep -n "void Shell::resetLayout" gui/shell.cpp`); `gui/docktitle.h`.

**Rules:** Keep every inner control's object name (`designFillTank`, `designStudy_generate`, `designMeshOrder`, `sketchNew`, `designFluids`, ...); routes press them. After this task the central widget's layout holds only the viewport.

**Files:** Create `gui/fluid/designpanels.cpp`. Modify `gui/fluid/designpanel.cpp`, `gui/fluid/designworkspace.cpp`, `gui/shell.h`, `gui/shell.cpp`, `gui/CMakeLists.txt`.

**Produces:**
- `bool Shell::showDesignPanel(const QString &name)` for `"Fluid setup"`, `"Mesh"`, `"Study"`, `"Results"`, `"Sketch tools"`.
- Docks `designFluidDock`, `designMeshDock`, `designStudyDock`, `designResultsDock`, `designSketchDock`.
- `void Shell::renderDesignPanels()`, which replaces `renderDesignTools()`. Rename every call.
- `QDockWidget *Shell::designPanelDock(const QString &title, const QString &objectName)`.

- [ ] **Step 1: Create the docks**

```cpp
QDockWidget *Shell::designPanelDock(const QString &title, const QString &objectName)
{
    auto dock = new QDockWidget(title, this);
    dock->setObjectName(objectName);
    auto scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    dock->setWidget(scroll);
    DockTitle::install(dock);
    addDockWidget(Qt::RightDockWidgetArea, dock);
    tabifyDockWidget(propertiesDock, dock);
    dock->hide();
    connect(dock, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible)
            QTimer::singleShot(0, this, [this] { renderDesignPanels(); });
    });
    return dock;
}
```

`showDesignPanel(name)` shows and raises the matching dock and returns `true`; any other name returns `false`.

- [ ] **Step 2: Move the forms.** Split the body of `renderDesignTools()` by its old tab index into functions in `designpanels.cpp`:
  - index 2 becomes `void Shell::buildFluidSetupForm(QFormLayout *form)`;
  - index 3 becomes `buildMeshForm`;
  - index 4 becomes `buildStudyForm`;
  - index 5 still calls `renderSketchTools(form)`;
  - index 6 still calls `buildFluidResults()`.

  `renderDesignPanels()` rebuilds each visible dock's scroll widget with the old retire steps: disconnect the children from `this`, clear their object names, then `deleteLater`. The mesh-preview overlay code at the end of `renderDesignTools()` (the `if(designMeshPreview && designMode)` block) moves unchanged into `renderDesignPanels()`. Reformat moved code to one statement per line.
- [ ] **Step 3: Remove the tool area.** Delete `designTools`, `buildDesignTools()`, the `designTabs` tab bar and the `designToolPages` stack. The File-menu entries that `buildDesignTools()` added move unchanged into `buildDesignWorkspace()`.
- [ ] **Step 4: Properties rail.** Add a title-bar `QToolButton` `propertiesCollapse` (icon `ev-collapse`). Collapsing swaps the dock's widget for a 24 px wide rail: a vertical `QToolButton` `propertiesExpand` (rotated text "PROPERTIES"). Expanding restores the form. Store the state in `QSettings` key `design/propertiesCollapsed`.
- [ ] **Step 5: Per-workspace layout.** In `setDesignMode(false)`, save `saveState()` to `QSettings` key `layout/design`. In `setDesignMode(true)`, after the docks exist, restore it when present. `resetLayout()` while in Design removes the key and applies the defaults: Properties visible, the other Design docks hidden, Browser expanded.
- [ ] **Step 6: Build; run all unit suites.** Expected: pass.
- [ ] **Step 7: Commit**

```bash
git add gui/fluid gui/shell.h gui/shell.cpp gui/CMakeLists.txt
git commit -m "Design panels in docks; the viewport fills the centre"
```

**Done when:** builds; no Design widget remains in the central layout besides the viewport and its overlays.

### Task 7: [R1] Rewrite route helpers for the new layout

**Tier:** B. **Depends on:** Task 6.

**Read first (only these):** run `grep -n "designTabs\|designCreate_\|renderDesignTools\|design_add_parameterButton" gui/verify_*.cpp` and read 10 lines around each hit; `gui/ribbon.h` (Task 3).

**Rules:** Change only the helpers that reach the removed tab bar; the checks and their names stay. These routes are the ones this task edits, so this task runs them (RD-20).

**Files:** `gui/verify_designworkspace.cpp`, `gui/verify_fluidphysics.cpp`, `gui/verify_fluidmultiphase.cpp`, `gui/verify_fluidresults.cpp`, `gui/verify_fluidtemplates.cpp`, `gui/verify_sketch.cpp`.

- [ ] **Step 1: Replace each `tab(name)` lambda (or direct `designTabs` use) with**

```cpp
    auto tab = [&](QString name) {
        if (name == "Create" || name == "Modify") {
            shell.ribbon->setCurrentTab("DESIGN");
            QTest::qWait(50);
            return true;
        }
        const QString panel = name == "Fluid" ? "Fluid setup" : name == "Sketch" ? "Sketch tools" : name;
        const bool shown = shell.showDesignPanel(panel);
        QTest::qWait(50);
        return shown;
    };
```

- [ ] **Step 2: Replace each press of `designCreate_<N>Button`** with the ribbon button when one exists (`shell.ribbon->button("design.create_" + QString::number(kind))`). Kinds 3, 5, 6 and 8 have no button, so call `shell.runDesignAction("design.create_N")`, the handler the CREATE group menu calls. Replace `design_add_parameterButton` with `shell.ribbon->button("design.add_parameter")`. Replace `renderDesignTools()` with `renderDesignPanels()`.
- [ ] **Step 3: `verify_designworkspace.cpp` line 62** asserted the seven old tool tabs. Replace that check with: `shell.ribbon` exists, the `designRibbonTabs` tab texts are `DESIGN FLUID MESH STUDY RESULTS`, and the five Design docks exist. Name the check "ribbon tabs and Design docks replace the FM2 tool tabs".
- [ ] **Step 4: Run the six routes.** Command: `planning/gui/validation/regressions.ps1 -Build build-21-gui -Engine build-native/bin/evolver-engine.exe -Routes design-workspace,sketch,fluid-physics,fluid-multiphase,fluid-results,fluid-templates`. Expected: zero `FAIL` in every `checks.txt`. These routes solve models and take about 30-60 minutes; run them once at the end of the task.
- [ ] **Step 5: Commit**

```bash
git add gui/verify_designworkspace.cpp gui/verify_fluidphysics.cpp gui/verify_fluidmultiphase.cpp gui/verify_fluidresults.cpp gui/verify_fluidtemplates.cpp gui/verify_sketch.cpp
git commit -m "Routes reach Design controls through the ribbon and docks"
```

**Done when:** the six routes pass.

### Task 8: [R1] Start in Design on Untitled

**Tier:** A. **Depends on:** Task 4.

**Read first (only these):** `gui/main.cpp` lines 120-140 (option variables), 160-180 (option parsing) and 330-360 (route launches); `gui/fluid/designpanel.cpp` lines 389-392 (`design.new`).

**Rules:** `--model` and every `--verify-*` route keep the Explore start, so no existing route changes. `--verify-design-start` (Task 9) is the one route that tests the plain-launch path.

**Files:** Create `gui/startup.h`, `gui/tests/test_startchoice.cpp`. Modify `gui/main.cpp`, `gui/fluid/designworkspace.cpp`, `gui/shell.h`, `gui/shell.cpp` (Preferences menu), `gui/CMakeLists.txt` (test on `evolver-gui-unit`).

**Produces:** `enum class StartWorkspace { Explore, Design };`, `StartWorkspace startWorkspace(bool modelGiven, bool verifying, const QString &preference)`, `void Shell::startUntitledDesign()`.

- [ ] **Step 1: Write the failing test**

```cpp
// gui/tests/test_startchoice.cpp
#include "unit.h"
#include "startup.h"
UNIT_SUITE(startChoice)
{
    u.check(startWorkspace(false, false, "") == StartWorkspace::Design, "plain launch opens Design");
    u.check(startWorkspace(false, false, "explore") == StartWorkspace::Explore, "preference Explore is honoured");
    u.check(startWorkspace(true, false, "") == StartWorkspace::Explore, "--model keeps Explore");
    u.check(startWorkspace(false, true, "design") == StartWorkspace::Explore, "verification routes keep Explore");
}
```

- [ ] **Step 2: Build; expect a compile error** (`startup.h` missing).
- [ ] **Step 3: Write `startup.h`**

```cpp
// gui/startup.h
#pragma once
#include <QString>
enum class StartWorkspace { Explore, Design };
// RD-17: a plain launch starts in the preferred workspace (Design unless the
// user chose Explore); --model and every --verify-* route keep Explore.
inline StartWorkspace startWorkspace(bool modelGiven, bool verifying, const QString &preference)
{
    if (modelGiven || verifying)
        return StartWorkspace::Explore;
    return preference == "explore" ? StartWorkspace::Explore : StartWorkspace::Design;
}
```

- [ ] **Step 4: Wire `main.cpp`.** Collect every non-empty `verify*Dir` and `authorFluidTemplatesDir` value into `QStringList verifying` where they are parsed. Add `verifyDesignStartDir` with the option `--verify-design-start`; Task 9 adds the route. After the shell is shown and the engine is launched:

```cpp
    const bool routeRunning = !verifying.isEmpty() && verifyDesignStartDir.isEmpty();
    const QString preference = QSettings().value("startup/workspace").toString();
    if (startWorkspace(!model.isEmpty(), routeRunning, preference) == StartWorkspace::Design)
        QTimer::singleShot(0, &shell, [&shell] { shell.startUntitledDesign(); });
```

- [ ] **Step 5: `startUntitledDesign()`** builds the workspace if needed, sets `workspaceMode` to 2, resets the document exactly as `design.new` does (without the discard prompt; the document is clean at start), and calls `ribbon->setDocumentName("Untitled.fe")`. The `.fe` document itself arrives in Task 26; until then Save still writes `.evfd`.
- [ ] **Step 6: Preferences › Start in.** Add two checkable actions, "Design" and "Explore / Evolve", in an exclusive `QActionGroup`. They store `design` or `explore` in `QSettings` key `startup/workspace`.
- [ ] **Step 7: Build; run `evolver-gui-unit.exe startChoice`.** Expected: all `PASS`.
- [ ] **Step 8: Commit**

```bash
git add gui/startup.h gui/tests/test_startchoice.cpp gui/main.cpp gui/fluid/designworkspace.cpp gui/shell.h gui/shell.cpp gui/CMakeLists.txt
git commit -m "Plain launch opens the Design workspace on Untitled"
```

**Done when:** `startChoice` passes; a plain launch shows Design (checked by Task 9).

### Task 9: [R1] Visual and start-up routes

**Tier:** B. **Depends on:** Tasks 6, 8.

**Read first (only these):** `gui/verify_sketch.cpp` lines 30-48 (route skeleton, `check`/`wait`/`settle` helpers); `gui/verify_usability.cpp` lines 300-320 (child process with `QT_SCALE_FACTOR`); `gui/verify_designworkspace.cpp` lines 50-60 and 146 (`historyRecords` check); `planning/gui/validation/regressions.ps1` lines 40-75; `gui/main.cpp` route registration around `--verify-sketch`.

**Rules:** Real graphics; off-desktop windows. Register each route in `gui/main.cpp`, declare it in `gui/shell.h`, add the `.cpp` to `evolver-gui`, and append the name once to `planning/gui/validation/regression-routes.txt`.

**Files:** Create `gui/verifycapture.h`, `gui/verifycapture.cpp`, `gui/verify_designlayout.cpp`, `gui/verify_designstart.cpp`. Modify `gui/main.cpp`, `gui/shell.h`, `gui/CMakeLists.txt`, `planning/gui/validation/regression-routes.txt`, `planning/gui/validation/regressions.ps1`.

**Produces:**

```cpp
// gui/verifycapture.h
#pragma once
#include <QDir>
#include <QString>
class QWidget;
namespace Verify {
// RD-20: the whole top-level window, as the user sees it.
bool captureWindow(QWidget *window, const QDir &directory, const QString &stem);
struct Share { double height = 0; double area = 0; };
Share viewportShare(const QWidget *window, const QWidget *viewport);
}
```

```cpp
// gui/verifycapture.cpp
#include "verifycapture.h"
#include <QPixmap>
#include <QWidget>
namespace Verify {
bool captureWindow(QWidget *window, const QDir &directory, const QString &stem)
{
    const QPixmap picture = window->grab();
    return !picture.isNull() && picture.save(directory.filePath(stem + ".png"));
}

Share viewportShare(const QWidget *window, const QWidget *viewport)
{
    Share share;
    const QSize w = window->size();
    const QSize v = viewport->size();
    if (w.width() <= 0 || w.height() <= 0)
        return share;
    share.height = double(v.height()) / w.height();
    share.area = double(v.width()) * v.height() / (double(w.width()) * w.height());
    return share;
}
}
```

- [ ] **Step 1: `regressions.ps1`.** Change the placement to `-qwindowgeometry 1600x960+-4000+-4000`. In `Start-Route`, launch `design-start` without `--model`: `'design-start' { @('--engine',$engine,'--directory','.','--verify-design-start',$dir) }`.
- [ ] **Step 2: Write `verifyDesignLayout(Shell &, Engine &, const QString &directory)`.** Checks, each one `check(ok, name)`:
  1. Real engine ready; window exposed off the desktop; `shell.viewport->isValid()`.
  2. Record `history = shell.historyRecords.size()`, then switch to Design (`workspaceMode` index 2).
  3. For each of 1366x768, 1600x960 and 1920x1080: `shell.resize(w, h)`, wait 300 ms, `shell.resetLayout()`, wait 300 ms, then:
     - at 1600x960 and 1920x1080, `Verify::viewportShare(&shell, shell.viewport)` gives `height >= 0.75` and `area >= 0.60` (log both numbers);
     - no visible `QToolButton` inside `designRibbon` with non-empty text is narrower than `fontMetrics().horizontalAdvance(text) + 8`;
     - at 1366x768, `shell.ribbon->property("collapsedGroups").toStringList()` is not empty;
     - `Verify::captureWindow(&shell, out, QString("layout-%1x%2").arg(w).arg(h))`.
  4. Browser mask: `shell.browser->mask() == QRegion(shell.browser->rowRegion() + QRegion(shell.browser->headerRect()))`. Find the widest row backing; a point 40 px right of its right edge is outside the mask. A synthetic left click there (`QTest::mouseClick(shell.viewport, ...)` at the mapped point) increments `shell.viewport->property("designPickCount")`. Add that counter: in `Shell::pickDesignFace` run `viewport->setProperty("designPickCount", viewport->property("designPickCount").toInt() + 1);`.
  5. Contextual tab: `shell.runDesignAction("design.sketch_new")` then `shell.ribbon->currentTab() == "SKETCH"`; capture `sketch-tab`; `shell.runDesignAction("design.sketch_finish")` then the current tab is DESIGN.
  6. Workspace swap: index 0 shows the `workflow` and `workspace` toolbars and hides `designRibbonHost`; index 2 reverses it.
  7. `shell.historyRecords.size() == history` ("no engine command from layout or Design").
  8. Scales: unless `qEnvironmentVariableIsSet("EVOLVER_LAYOUT_CHILD")`, launch this executable twice as a `QProcess`, with `QT_SCALE_FACTOR` set to `1.5` and then `2`, `EVOLVER_LAYOUT_CHILD=1`, and the arguments `--engine <engine.executablePath()> --model fe/cube.fe --directory . --verify-design-layout <dir>/scale-<s> -qwindowgeometry 1600x960+-4000+-4000`. Require exit code 0 for both.
- [ ] **Step 3: Write `verifyDesignStart`.** Checks: `workspaceMode` index 2 within 5 s; `ribbonDocument` text `Untitled.fe`; `shell.design.features.isEmpty()`; `shell.designUndo.isClean()`; engine ready with `model_present` false; capture `start`.
- [ ] **Step 4: Run both routes.** Command: `planning/gui/validation/regressions.ps1 -Build build-21-gui -Engine build-native/bin/evolver-engine.exe -Routes design-layout,design-start`. Expected: zero `FAIL`; captures in each route directory.
- [ ] **Step 5: Commit**

```bash
git add gui/verifycapture.h gui/verifycapture.cpp gui/verify_designlayout.cpp gui/verify_designstart.cpp gui/main.cpp gui/shell.h gui/shell.cpp gui/fluid/designpanel.cpp gui/CMakeLists.txt planning/gui/validation/regression-routes.txt planning/gui/validation/regressions.ps1
git commit -m "Design layout and start-up routes with full-window captures"
```

**Done when:** both routes pass at scale 1, 1.5 and 2.

### Task 10: [R1] Checkpoint R1 (stop for user review)

**Tier:** B. **Depends on:** Tasks 1-9.

**Read first (only these):** `planning/fluid/validation/FM7.txt` lines 1-40 (summary style); `planning/gui/DECISIONS.md` last 40 lines (decision style); `planning/gui/STATUS.md` lines 1-25.

**Files:** Create `planning/fluid/validation/R1.txt` and `planning/fluid/validation/R1-captures/`. Modify `planning/gui/DECISIONS.md`, `planning/gui/STATUS.md`, `gui/README.md` (Design workspace section) and `gui/user-guide.html` (Design workspace chapter).

- [ ] **Step 1:** Copy every PNG from the latest `design-layout` and `design-start` route directories (all three scales) into `R1-captures/`.
- [ ] **Step 2:** Write `R1.txt`:
  - the branch and commits (`git log --oneline fluid-fm7-templates..HEAD`);
  - the unit suites run, with their PASS counts;
  - the routes run (`design-layout`, `design-start` and the six from Task 7), with PASS counts;
  - the measured viewport shares;
  - every first failure, kept as found;
  - a line "User review: pending".
- [ ] **Step 3:** Add `D-174 - Design workspace redesign (2026-10-06)` to `DECISIONS.md`. Summarize RD-1 to RD-21 in one paragraph each at most, and link the spec.
- [ ] **Step 4:** Update `STATUS.md` (one paragraph: "Redesign: last completed R1, awaiting review"), the README Design section (ribbon, overlay Browser, docks, start-up) and the user-guide chapter. Plain prose, no marketing.
- [ ] **Step 5: Commit**

```bash
git add planning/fluid/validation/R1.txt planning/fluid/validation/R1-captures planning/gui/DECISIONS.md planning/gui/STATUS.md gui/README.md gui/user-guide.html
git commit -m "R1 checkpoint: ribbon, overlay Browser and Design start-up"
```

**Controller:** after this task's review, STOP. Show the user `planning/fluid/validation/R1-captures/` and ask for approval. Record the answer in `R1.txt` (a follow-up commit). Start Task 11 only after approval; turn requested changes into fix tasks first.

### Task 11: [R2] Snaps and adaptive grid

**Tier:** A. **Depends on:** Task 10 approved.

**Read first (only these):** `gui/fluid/sketch.h` (whole, 20 lines); `gui/tests/unit.h`.

**Rules:** Pure logic, no widgets. Point snaps (endpoint, centre, midpoint, intersection, tangent) beat on-curve, which beats the grid; the nearest point snap wins, ties in that order. The radius is 10 logical px. Arcs run counterclockwise from `a` (start) to `b` (end).

**Files:** Create `gui/fluid/sketchsnap.h`, `gui/fluid/sketchsnap.cpp`, `gui/tests/test_sketchsnap.cpp`; add the `.cpp` to both targets and the test to `evolver-gui-unit`.

- [ ] **Step 1: Write the header**

```cpp
// gui/fluid/sketchsnap.h
#pragma once
#include "sketch.h"
#include <QPointF>
#include <optional>
namespace Fluid {
enum class SnapKind { None, Endpoint, Centre, Midpoint, Intersection, Tangent, OnCurve, Grid };
struct Snap {
    SnapKind kind = SnapKind::None;
    QPointF point;           // sketch units
    int pointId = -1;        // Endpoint, Centre
    int entityId = -1;       // Midpoint, Tangent, OnCurve; Intersection: first curve
    int otherEntityId = -1;  // Intersection: second curve
};
struct SnapSettings {
    bool enabled = true;
    bool endpoint = true;
    bool centre = true;
    bool midpoint = true;
    bool intersection = true;
    bool tangent = true;
    bool nearest = true;
    bool grid = true;
    double radiusPixels = 10;    // logical pixels (RD-5)
};
struct SnapQuery {
    QPointF cursor;
    double pixelsPerUnit = 1;
    std::optional<QPointF> from;     // pending entity start, for Tangent
    int ignoreEntity = -1;
    int ignorePoint = -1;
};
double adaptiveGridStep(double pixelsPerUnit);
Snap findSnap(const Sketch &, const SnapQuery &, const SnapSettings &);
double distanceToEntity(const Sketch &, int entityId, QPointF p);
QPointF pointPosition(const Sketch &, int pointId);
QString snapName(SnapKind);
}
```

- [ ] **Step 2: Write the failing test**

```cpp
// gui/tests/test_sketchsnap.cpp
#include "unit.h"
#include "fluid/sketchsnap.h"
#include <cmath>
using namespace Fluid;

static Sketch sample()
{
    Sketch s;
    s.points = {{0, 0, 0}, {1, 10, 0}, {2, 20, 0}, {3, 17, -10}, {4, 17, 10}};
    s.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Circle, -1, -1, 2, 5}, {2, EntityKind::Line, 3, 4}};
    return s;
}

UNIT_SUITE(sketchSnap)
{
    const SnapSettings all;
    auto at = [&](QPointF p, double ppu) {
        SnapQuery q;
        q.cursor = p;
        q.pixelsPerUnit = ppu;
        return findSnap(sample(), q, all);
    };
    Snap s = at({0.3, 0.2}, 10);
    u.check(s.kind == SnapKind::Endpoint && s.pointId == 0, "endpoint within 10 px");
    s = at({5, 0.5}, 10);
    u.check(s.kind == SnapKind::Midpoint && s.entityId == 0, "line midpoint");
    u.near(s.point.x(), 5, 1e-12, "midpoint x");
    s = at({20.2, -0.3}, 10);
    u.check(s.kind == SnapKind::Centre && s.pointId == 2, "circle centre");
    s = at({17.3, 4.2}, 10);
    u.check(s.kind == SnapKind::Intersection && s.otherEntityId >= 0, "line-circle intersection");
    u.near(s.point.x(), 17, 1e-12, "intersection x");
    u.near(s.point.y(), 4, 1e-12, "intersection y");
    s = at({7.3, 0.6}, 10);
    u.check(s.kind == SnapKind::OnCurve && s.entityId == 0, "on-curve beats the grid");
    u.near(s.point.y(), 0, 1e-12, "on-curve projects onto the line");
    s = at({30.4, 7.6}, 10);
    u.check(s.kind == SnapKind::Grid, "grid when nothing is near");
    u.near(s.point.x(), 30, 1e-12, "grid x");
    u.near(s.point.y(), 8, 1e-12, "grid y");
    s = at({5, 5}, 1);
    u.check(s.kind == SnapKind::Midpoint, "nearest point snap wins at a 10-unit radius");
    s = at({0.3, 0.2}, 1000);
    u.check(s.kind == SnapKind::Grid, "the radius shrinks as zoom grows");

    SnapSettings off;
    off.enabled = false;
    SnapQuery q;
    q.cursor = {0.3, 0.2};
    q.pixelsPerUnit = 10;
    s = findSnap(sample(), q, off);
    u.check(s.kind == SnapKind::None && s.point == QPointF(0.3, 0.2), "Shift suspends snapping");
    q.ignorePoint = 0;
    s = findSnap(sample(), q, all);
    u.check(!(s.kind == SnapKind::Endpoint && s.pointId == 0), "a dragged point does not snap to itself");

    Sketch circle;
    circle.points = {{0, 20, 0}};
    circle.entities = {{0, EntityKind::Circle, -1, -1, 0, 5}};
    SnapQuery t;
    t.cursor = {17.6, 4.5};
    t.pixelsPerUnit = 10;
    t.from = QPointF(10, 0);
    s = findSnap(circle, t, all);
    u.check(s.kind == SnapKind::Tangent && s.entityId == 0, "tangent from the pending start");
    u.near(s.point.x(), 17.5, 1e-12, "tangent x");
    u.near(s.point.y(), 2.5 * std::sqrt(3.0), 1e-12, "tangent y");

    u.near(adaptiveGridStep(10), 1, 1e-12, "10 px per unit: step 1");
    u.near(adaptiveGridStep(4), 2, 1e-12, "4 px per unit: step 2");
    u.near(adaptiveGridStep(3), 5, 1e-12, "3 px per unit: step 5");
    u.near(adaptiveGridStep(1000), 0.01, 1e-15, "1000 px per unit: step 0.01");
    u.near(adaptiveGridStep(0.001), 10000, 1e-8, "0.001 px per unit: step 10000");
    u.check(adaptiveGridStep(0) == 1 && adaptiveGridStep(NAN) == 1, "degenerate zoom falls back to 1");
    u.near(distanceToEntity(sample(), 1, {20, 8}), 3, 1e-12, "distance to a circle");
}
```

- [ ] **Step 3: Build; expect link errors** for `findSnap` and the others.
- [ ] **Step 4: Implement**

```cpp
// gui/fluid/sketchsnap.cpp
#include "sketchsnap.h"
#include <QMap>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <limits>

namespace Fluid {
namespace {
struct Curve {
    int id = -1;
    EntityKind kind = EntityKind::Line;
    QPointF a;
    QPointF b;
    QPointF centre;
    double radius = 0;
};

double distance(QPointF p, QPointF q)
{
    return std::hypot(p.x() - q.x(), p.y() - q.y());
}

double cross(QPointF p, QPointF q)
{
    return p.x() * q.y() - p.y() * q.x();
}

double dot(QPointF p, QPointF q)
{
    return p.x() * q.x() + p.y() * q.y();
}

double angleAbout(QPointF p, QPointF centre)
{
    const double a = std::atan2(p.y() - centre.y(), p.x() - centre.x());
    return a < 0 ? a + 2 * M_PI : a;
}

bool withinCurve(const Curve &c, QPointF p)
{
    if (c.kind == EntityKind::Circle)
        return true;
    if (c.kind == EntityKind::Line) {
        const QPointF d = c.b - c.a;
        const double t = dot(p - c.a, d) / std::max(dot(d, d), 1e-300);
        return t >= -1e-9 && t <= 1 + 1e-9;
    }
    const double start = angleAbout(c.a, c.centre);
    double sweep = angleAbout(c.b, c.centre) - start;
    if (sweep <= 0)
        sweep += 2 * M_PI;
    double at = angleAbout(p, c.centre) - start;
    if (at < 0)
        at += 2 * M_PI;
    return at <= sweep + 1e-9;
}

QPointF nearestOn(const Curve &c, QPointF p)
{
    if (c.kind == EntityKind::Line) {
        const QPointF d = c.b - c.a;
        const double t = std::clamp(dot(p - c.a, d) / std::max(dot(d, d), 1e-300), 0.0, 1.0);
        return c.a + d * t;
    }
    const QPointF r = p - c.centre;
    const double length = std::hypot(r.x(), r.y());
    if (length < 1e-300)
        return c.kind == EntityKind::Arc ? c.a : c.centre + QPointF(c.radius, 0);
    const QPointF onCircle = c.centre + r * (c.radius / length);
    if (withinCurve(c, onCircle))
        return onCircle;
    return distance(p, c.a) <= distance(p, c.b) ? c.a : c.b;
}

QVector<QPointF> intersections(const Curve &u, const Curve &v)
{
    QVector<QPointF> raw;
    auto lineCircle = [&raw](const Curve &line, const Curve &circle) {
        const QPointF d = line.b - line.a;
        const QPointF f = line.a - circle.centre;
        const double a = dot(d, d);
        const double b = 2 * dot(f, d);
        const double c = dot(f, f) - circle.radius * circle.radius;
        const double disc = b * b - 4 * a * c;
        if (a < 1e-300 || disc < 0)
            return;
        const double root = std::sqrt(disc);
        raw << line.a + d * ((-b - root) / (2 * a));
        raw << line.a + d * ((-b + root) / (2 * a));
    };
    if (u.kind == EntityKind::Line && v.kind == EntityKind::Line) {
        const QPointF d1 = u.b - u.a;
        const QPointF d2 = v.b - v.a;
        const double den = cross(d1, d2);
        if (std::fabs(den) > 1e-300)
            raw << u.a + d1 * (cross(v.a - u.a, d2) / den);
    } else if (u.kind == EntityKind::Line) {
        lineCircle(u, v);
    } else if (v.kind == EntityKind::Line) {
        lineCircle(v, u);
    } else {
        const QPointF d = v.centre - u.centre;
        const double l = std::hypot(d.x(), d.y());
        if (l > 1e-300 && l <= u.radius + v.radius && l >= std::fabs(u.radius - v.radius)) {
            const double along = (u.radius * u.radius - v.radius * v.radius + l * l) / (2 * l);
            const double h = std::sqrt(std::max(0.0, u.radius * u.radius - along * along));
            const QPointF m = u.centre + d * (along / l);
            const QPointF n(-d.y() / l, d.x() / l);
            raw << m + n * h;
            raw << m - n * h;
        }
    }
    QVector<QPointF> result;
    for (const QPointF &p : raw)
        if (withinCurve(u, p) && withinCurve(v, p))
            result << p;
    return result;
}

QVector<QPointF> tangentPoints(const Curve &c, QPointF from)
{
    QVector<QPointF> result;
    if (c.kind == EntityKind::Line)
        return result;
    const QPointF r = from - c.centre;
    const double d = std::hypot(r.x(), r.y());
    if (d <= c.radius)
        return result;
    const double alpha = std::atan2(r.y(), r.x());
    const double beta = std::acos(c.radius / d);
    for (double angle : {alpha + beta, alpha - beta}) {
        const QPointF p = c.centre + QPointF(std::cos(angle), std::sin(angle)) * c.radius;
        if (withinCurve(c, p))
            result << p;
    }
    return result;
}

QVector<Curve> curvesOf(const Sketch &s, int ignore)
{
    QMap<int, QPointF> points;
    for (const auto &p : s.points)
        points[p.id] = QPointF(p.x, p.y);
    QVector<Curve> result;
    for (const auto &e : s.entities) {
        if (e.id == ignore)
            continue;
        Curve c;
        c.id = e.id;
        c.kind = e.kind;
        c.radius = e.radius;
        c.a = points.value(e.a);
        c.b = points.value(e.b);
        c.centre = points.value(e.centre);
        result << c;
    }
    return result;
}
}

double adaptiveGridStep(double pixelsPerUnit)
{
    if (!(pixelsPerUnit > 0) || !std::isfinite(pixelsPerUnit))
        return 1;
    const double target = 10 / pixelsPerUnit;
    const double decade = std::pow(10.0, std::floor(std::log10(target)));
    double best = decade;
    for (double m : {1.0, 2.0, 5.0, 10.0}) {
        const double step = m * decade;
        if (std::fabs(std::log(step / target)) < std::fabs(std::log(best / target)))
            best = step;
    }
    return best;
}

QPointF pointPosition(const Sketch &s, int pointId)
{
    for (const auto &p : s.points)
        if (p.id == pointId)
            return QPointF(p.x, p.y);
    return QPointF(NAN, NAN);
}

double distanceToEntity(const Sketch &s, int entityId, QPointF p)
{
    for (const Curve &c : curvesOf(s, -1))
        if (c.id == entityId)
            return distance(nearestOn(c, p), p);
    return std::numeric_limits<double>::infinity();
}

Snap findSnap(const Sketch &s, const SnapQuery &query, const SnapSettings &settings)
{
    Snap result;
    result.point = query.cursor;
    if (!settings.enabled || !(query.pixelsPerUnit > 0) || !std::isfinite(query.pixelsPerUnit))
        return result;
    const double radius = settings.radiusPixels / query.pixelsPerUnit;
    const QVector<Curve> curves = curvesOf(s, query.ignoreEntity);
    QSet<int> endpoints;
    QSet<int> centres;
    QSet<int> used;
    for (const auto &e : s.entities) {
        used << e.a << e.b << e.centre;
        if (e.id == query.ignoreEntity)
            continue;
        if (e.kind != EntityKind::Circle) {
            endpoints << e.a;
            endpoints << e.b;
        }
        if (e.kind != EntityKind::Line)
            centres << e.centre;
    }
    for (const auto &p : s.points)
        if (!used.contains(p.id))
            endpoints << p.id;
    endpoints.remove(query.ignorePoint);
    centres.remove(query.ignorePoint);

    struct Candidate {
        Snap snap;
        double distance;
        int rank;
    };
    QVector<Candidate> candidates;
    auto offer = [&](SnapKind kind, QPointF p, int rank, int pointId, int entityId, int other) {
        const double d = distance(p, query.cursor);
        if (d > radius)
            return;
        Snap snap;
        snap.kind = kind;
        snap.point = p;
        snap.pointId = pointId;
        snap.entityId = entityId;
        snap.otherEntityId = other;
        candidates << Candidate{snap, d, rank};
    };
    if (settings.endpoint)
        for (int id : endpoints)
            offer(SnapKind::Endpoint, pointPosition(s, id), 0, id, -1, -1);
    if (settings.centre)
        for (int id : centres)
            offer(SnapKind::Centre, pointPosition(s, id), 1, id, -1, -1);
    if (settings.midpoint)
        for (const Curve &c : curves)
            if (c.kind == EntityKind::Line)
                offer(SnapKind::Midpoint, (c.a + c.b) / 2, 2, -1, c.id, -1);
    if (settings.intersection)
        for (int i = 0; i < curves.size(); ++i)
            for (int j = i + 1; j < curves.size(); ++j)
                for (const QPointF &p : intersections(curves[i], curves[j]))
                    offer(SnapKind::Intersection, p, 3, -1, curves[i].id, curves[j].id);
    if (settings.tangent && query.from)
        for (const Curve &c : curves)
            for (const QPointF &p : tangentPoints(c, *query.from))
                offer(SnapKind::Tangent, p, 4, -1, c.id, -1);
    if (!candidates.isEmpty()) {
        const double tie = 1e-9 * std::max(1.0, radius);
        const auto best = std::min_element(candidates.begin(), candidates.end(), [tie](const Candidate &x, const Candidate &y) {
            if (std::fabs(x.distance - y.distance) > tie)
                return x.distance < y.distance;
            return x.rank < y.rank;
        });
        return best->snap;
    }
    if (settings.nearest) {
        double closest = radius;
        for (const Curve &c : curves) {
            const QPointF p = nearestOn(c, query.cursor);
            const double d = distance(p, query.cursor);
            if (d <= closest) {
                closest = d;
                result.kind = SnapKind::OnCurve;
                result.point = p;
                result.entityId = c.id;
            }
        }
        if (result.kind == SnapKind::OnCurve)
            return result;
    }
    if (settings.grid) {
        const double step = adaptiveGridStep(query.pixelsPerUnit);
        result.kind = SnapKind::Grid;
        result.point = QPointF(std::round(query.cursor.x() / step) * step, std::round(query.cursor.y() / step) * step);
    }
    return result;
}

QString snapName(SnapKind kind)
{
    switch (kind) {
    case SnapKind::Endpoint:
        return "Endpoint";
    case SnapKind::Centre:
        return "Centre";
    case SnapKind::Midpoint:
        return "Midpoint";
    case SnapKind::Intersection:
        return "Intersection";
    case SnapKind::Tangent:
        return "Tangent";
    case SnapKind::OnCurve:
        return "On curve";
    case SnapKind::Grid:
        return "Grid";
    case SnapKind::None:
        break;
    }
    return {};
}
}
```

- [ ] **Step 5: Build; run `evolver-gui-unit.exe sketchSnap`.** Expected: all `PASS`.
- [ ] **Step 6: Commit**

```bash
git add gui/fluid/sketchsnap.h gui/fluid/sketchsnap.cpp gui/tests/test_sketchsnap.cpp gui/CMakeLists.txt
git commit -m "Sketch snaps and adaptive grid"
```

**Done when:** `sketchSnap` passes.

### Task 12: [R2] Solver additions

**Tier:** A. **Depends on:** Task 10 approved.

**Read first (only these):** `gui/fluid/sketch.h`, `gui/fluid/sketch.cpp` (whole, 55 lines), `gui/fluid/sketchsolver.h`, `gui/fluid/sketchsolver.cpp` (whole, 109 lines), `gui/tests/test_sketchsolver.cpp` (whole), `gui/tests/test_sketch.cpp` (whole).

**Rules:** New enum values go after `Angle`, so stored names and indices do not change. `driven` and `label` are written to JSON only when set, so existing designs and the twelve templates serialize byte for byte (the `templates` suite proves it). Added solver code: one statement per line, even though the surrounding file is dense.

**Files:** Modify `gui/fluid/sketch.h`, `gui/fluid/sketch.cpp`, `gui/fluid/sketchsolver.h`, `gui/fluid/sketchsolver.cpp`, `gui/tests/test_sketchsolver.cpp`, `gui/tests/test_sketch.cpp`.

**Produces:** `ConstraintKind::Midpoint` (refs point, line), `Concentric` (refs two circles or arcs), `Collinear` (refs two lines); `SketchConstraint::driven` (`bool`, default `false`) and `SketchConstraint::label` (`std::optional<QPointF>`); `bool constraintRefIsPoint(ConstraintKind, int index)`; `SolveResult solveDrag(Sketch &, const Evaluator &, int pointId, QPointF target)`.

- [ ] **Step 1: Write the failing tests.** Append to `sketchSolver` (it already has `rectangle()`, `e` and `r`):

```cpp
    Sketch mid;
    mid.points = {{0, 0, 0}, {1, 4, 0}, {2, 1, 1}};
    mid.entities = {{0, EntityKind::Line, 0, 1}};
    mid.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}, {1, ConstraintKind::Fixed, {1}, "4,0"}, {2, ConstraintKind::Midpoint, {2, 0}, {}}};
    r = solve(mid, e);
    u.near(mid.points[2].x, 2, 1e-10, "midpoint x");
    u.near(mid.points[2].y, 0, 1e-10, "midpoint y");

    Sketch rings;
    rings.points = {{0, 0, 0}, {1, 0.4, 0.3}};
    rings.entities = {{0, EntityKind::Circle, -1, -1, 0, 1}, {1, EntityKind::Circle, -1, -1, 1, 2}};
    rings.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}, {1, ConstraintKind::Concentric, {0, 1}, {}}};
    r = solve(rings, e);
    u.check(std::hypot(rings.points[1].x, rings.points[1].y) < 1e-10, "concentric centres coincide");

    Sketch lines;
    lines.points = {{0, 0, 0}, {1, 2, 0}, {2, 3, 0.5}, {3, 5, 0.4}};
    lines.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 2, 3}};
    lines.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}, {1, ConstraintKind::Fixed, {1}, "2,0"}, {2, ConstraintKind::Collinear, {0, 1}, {}}};
    r = solve(lines, e);
    u.check(std::fabs(lines.points[2].y) < 1e-10 && std::fabs(lines.points[3].y) < 1e-10, "collinear lines share the line");

    auto driven = rectangle(true, false);
    driven.constraints.append({8, ConstraintKind::Distance, {0, 2}, "99"});
    driven.constraints.last().driven = true;
    r = solve(driven, e);
    u.check(r.status == SketchStatus::FullyConstrained, "a driven dimension is not solved");

    auto open = rectangle(false, false);
    solve(open, e);
    r = solveDrag(open, e, 2, {3, 3});
    u.check(r.status == SketchStatus::UnderConstrained && r.residual < 1e-12, "drag keeps every constraint");
    u.near(open.points[2].y, 3, 1e-9, "dragged corner reaches the cursor");
    u.near(open.points[3].y, 3, 1e-9, "its horizontal partner follows");
    r = solveDrag(open, e, 0, {5, 5});
    u.near(open.points[0].x, 0, 1e-9, "a fixed point returns to its place");
    u.check(constraintRefIsPoint(ConstraintKind::Midpoint, 0) && !constraintRefIsPoint(ConstraintKind::Midpoint, 1), "midpoint refs: point, line");
```

Append to the `sketch` suite (build the sample sketch inline if the suite has no helper):

```cpp
    Sketch labelled;
    labelled.id = "s";
    labelled.points = {{0, 0, 0}, {1, 1, 0}};
    labelled.entities = {{0, EntityKind::Line, 0, 1}};
    labelled.constraints = {{0, ConstraintKind::Distance, {0, 1}, "1"}};
    const QByteArray before = QJsonDocument(labelled.toJson()).toJson();
    u.check(!before.contains("driven") && !before.contains("label"), "unset driven and label add no JSON keys");
    labelled.constraints.first().driven = true;
    labelled.constraints.first().label = QPointF(1.5, -2);
    auto back = Sketch::fromJson(labelled.toJson(), nullptr);
    u.check(back && back->constraints.first().driven && back->constraints.first().label == QPointF(1.5, -2), "driven and label round-trip");
```

- [ ] **Step 2: Build; expect compile errors.**
- [ ] **Step 3: Model changes** in `sketch.h`:

```cpp
enum class ConstraintKind { Coincident, Horizontal, Vertical, Parallel, Perpendicular, Tangent, Equal, Symmetric, Fixed,
    PointOnEntity, Distance, HorizontalDistance, VerticalDistance, Radius, Diameter, Angle,
    Midpoint, Concentric, Collinear };
struct SketchConstraint {
    int id;
    ConstraintKind kind;
    QVector<int> refs;
    QString expression;
    bool driven = false;                 // RD-7: shown, not solved
    std::optional<QPointF> label;        // dimension label position, sketch units
};
// True when reference `index` of a constraint of this kind is a point id
// (otherwise it is an entity id).
bool constraintRefIsPoint(ConstraintKind, int index);
```

Add `#include <QPointF>` and `#include <optional>` to `sketch.h`. In `sketch.cpp`:
- append `"midpoint","concentric","collinear"` to `constraintNames`;
- implement `constraintRefIsPoint` with the rule already inside `fromJson`, plus `(k == ConstraintKind::Midpoint && j == 0)`, and make `fromJson` call it;
- in `toJson`, write `driven` only when true and `label` only when set (`QJsonArray{x, y}`);
- in `fromJson`, read both.

- [ ] **Step 4: Solver changes** in `sketchsolver.cpp`. At the top of the constraint loop add `if (c.driven) continue;`. Add the cases:

```cpp
            case ConstraintKind::Midpoint: {
                const auto line = entity(ref(1));
                if (line.kind != EntityKind::Line)
                    throw std::runtime_error("line required");
                const auto p = point(ref(0));
                const auto a = point(line.a);
                const auto b = point(line.b);
                row(p.x - (a.x + b.x) / constant(2));
                row(p.y - (a.y + b.y) / constant(2));
                break;
            }
            case ConstraintKind::Concentric: {
                const auto d = point(entity(ref(0)).centre) - point(entity(ref(1)).centre);
                row(d.x);
                row(d.y);
                break;
            }
            case ConstraintKind::Collinear: {
                const auto first = entity(ref(0));
                const auto d = direction(first.id);
                const auto e2 = direction(ref(1));
                row(cross(d, point(entity(ref(1)).a) - point(first.a)) / length(d));
                row(cross(d, e2) / (length(d) * length(e2)));
                break;
            }
```

And `solveDrag` (declare it in `sketchsolver.h`):

```cpp
// RD-8: hold the dragged point at the cursor with a temporary Fixed row and
// solve; when that is impossible, start from the cursor and let the
// constraints pull it back. A failed solve leaves the sketch unchanged.
SolveResult solveDrag(Sketch &s, const Evaluator &e, int pointId, QPointF target)
{
    Sketch trial = s;
    bool found = false;
    for (auto &p : trial.points)
        if (p.id == pointId) {
            p.x = target.x();
            p.y = target.y();
            found = true;
        }
    SolveResult result;
    if (!found) {
        result.status = SketchStatus::Conflicting;
        return result;
    }
    int next = 0;
    for (const auto &c : trial.constraints)
        next = std::max(next, c.id + 1);
    Sketch held = trial;
    held.constraints.append({next, ConstraintKind::Fixed, {pointId},
                             QString::number(target.x(), 'g', 17) + "," + QString::number(target.y(), 'g', 17)});
    const SolveResult heldResult = solve(held, e);
    if (heldResult.status != SketchStatus::Conflicting) {
        held.constraints.removeLast();
        result = solve(held, e);
        s = held;
        return result;
    }
    result = solve(trial, e);
    if (result.status == SketchStatus::Conflicting)
        return result;
    s = trial;
    return result;
}
```

- [ ] **Step 5: Build; run** `evolver-gui-unit.exe sketchSolver`, `sketch` and `templates`. Expected: all `PASS`.
- [ ] **Step 6: Commit**

```bash
git add gui/fluid/sketch.h gui/fluid/sketch.cpp gui/fluid/sketchsolver.h gui/fluid/sketchsolver.cpp gui/tests/test_sketchsolver.cpp gui/tests/test_sketch.cpp
git commit -m "Midpoint, concentric and collinear constraints, driven dimensions, drag solve"
```

**Done when:** the three suites pass.

### Task 13: [R2] Inference and constraints from a selection

**Tier:** A. **Depends on:** Tasks 11, 12.

**Read first (only these):** `gui/fluid/sketchsnap.h` (Task 11), `gui/fluid/sketch.h` (Task 12), `gui/fluid/sketchsolver.h`.

**Rules:** Pure logic. Tangent sign: `"+"` when `cross(b - a, centre - a) >= 0` (the solver's convention). Circle-circle tangency: `"internal"` when one centre lies inside the other circle, else `"external"`. A negative `toleranceDegrees` disables H/V and perpendicular inference.

**Files:** Create `gui/fluid/sketchinfer.h`, `gui/fluid/sketchinfer.cpp`, `gui/tests/test_sketchinfer.cpp`; CMake (both targets; test on the unit target).

- [ ] **Step 1: Header**

```cpp
// gui/fluid/sketchinfer.h
#pragma once
#include "sketchsnap.h"
namespace Fluid {
struct SketchSelection {
    QVector<int> points;
    QVector<int> entities;
    QVector<int> constraints;
    bool isEmpty() const { return points.isEmpty() && entities.isEmpty() && constraints.isEmpty(); }
};
int nextPointId(const Sketch &);
int nextEntityId(const Sketch &);
int nextConstraintId(const Sketch &);
// RD-6: constraints implied by the just-drawn line `lineId`. Endpoint and
// centre snaps already share their point, so they add nothing.
QVector<SketchConstraint> inferLine(const Sketch &, int lineId, const Snap &startSnap, const Snap &endSnap,
                                    int previousLine, int firstConstraintId, double toleranceDegrees = 3);
// RD-7: what a constraint button adds for this selection; empty, with `why`
// set, when the selection does not fit.
QVector<SketchConstraint> constraintsForSelection(const Sketch &, ConstraintKind, const SketchSelection &,
                                                  int firstConstraintId, QString *why);
bool constraintApplicable(const Sketch &, ConstraintKind, const SketchSelection &);
}
```

- [ ] **Step 2: Failing test**

```cpp
// gui/tests/test_sketchinfer.cpp
#include "unit.h"
#include "fluid/sketchinfer.h"
#include "fluid/sketchsolver.h"
#include <cmath>
using namespace Fluid;

static Sketch withLine(QPointF a, QPointF b)
{
    Sketch s;
    s.points = {{0, a.x(), a.y()}, {1, b.x(), b.y()}};
    s.entities = {{0, EntityKind::Line, 0, 1}};
    return s;
}

static bool has(const QVector<SketchConstraint> &list, ConstraintKind kind)
{
    for (const auto &c : list)
        if (c.kind == kind)
            return true;
    return false;
}

UNIT_SUITE(sketchInfer)
{
    const Snap none;
    auto r = inferLine(withLine({0, 0}, {10, 0.2}), 0, none, none, -1, 7);
    u.check(r.size() == 1 && r[0].kind == ConstraintKind::Horizontal && r[0].id == 7, "nearly horizontal infers Horizontal with the next id");
    r = inferLine(withLine({0, 0}, {0.1, 10}), 0, none, none, -1, 0);
    u.check(has(r, ConstraintKind::Vertical), "nearly vertical infers Vertical");
    r = inferLine(withLine({0, 0}, {10, 10}), 0, none, none, -1, 0);
    u.check(r.isEmpty(), "a diagonal infers nothing");
    r = inferLine(withLine({0, 0}, {10, 0.2}), 0, none, none, -1, 0, -1);
    u.check(r.isEmpty(), "negative tolerance disables alignment inference");

    Snap onCurve;
    onCurve.kind = SnapKind::OnCurve;
    onCurve.entityId = 5;
    r = inferLine(withLine({0, 0}, {10, 10}), 0, onCurve, none, -1, 0);
    u.check(r.size() == 1 && r[0].kind == ConstraintKind::PointOnEntity && r[0].refs == QVector<int>({0, 5}), "on-curve start infers point-on-entity");

    Sketch chain;
    chain.points = {{0, 0, 0}, {1, 8.660254, 5}, {2, 8.660254 - 5.15, 5 + 8.57}};
    chain.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}};
    r = inferLine(chain, 1, none, none, 0, 0);
    u.check(r.size() == 1 && r[0].kind == ConstraintKind::Perpendicular && r[0].refs == QVector<int>({0, 1}), "perpendicular to the previous line");

    Sketch tangent;
    tangent.points = {{0, 10, 0}, {1, 0, 0}, {2, 0, 5}};
    tangent.entities = {{0, EntityKind::Circle, -1, -1, 2, 5}, {1, EntityKind::Line, 0, 1}};
    Snap touch;
    touch.kind = SnapKind::Tangent;
    touch.entityId = 0;
    r = inferLine(tangent, 1, none, touch, -1, 0);
    u.check(has(r, ConstraintKind::Tangent) && has(r, ConstraintKind::PointOnEntity) && has(r, ConstraintKind::Horizontal), "tangent end infers tangent, on-circle and horizontal");
    tangent.constraints = r;
    tangent.constraints.append({10, ConstraintKind::Fixed, {2}, "0,5"});
    tangent.constraints.append({11, ConstraintKind::Radius, {0}, "5"});
    FluidDesign d = FluidDesign::empty();
    const auto solved = solve(tangent, Evaluator(d));
    u.check(solved.residual < 1e-10, "inferred constraints agree with the drawn geometry");

    Sketch box;
    box.points = {{0, 0, 0}, {1, 4, 0}, {2, 4, 3}, {3, 0, 3}};
    box.entities = {{0, EntityKind::Line, 0, 1}, {1, EntityKind::Line, 1, 2}, {2, EntityKind::Line, 2, 3}, {3, EntityKind::Line, 3, 0}};
    QString why;
    SketchSelection two;
    two.entities = {0, 1};
    auto made = constraintsForSelection(box, ConstraintKind::Perpendicular, two, 3, &why);
    u.check(made.size() == 1 && made[0].refs == QVector<int>({0, 1}) && made[0].id == 3, "two lines: perpendicular");
    SketchSelection lines;
    lines.entities = {0, 2};
    made = constraintsForSelection(box, ConstraintKind::Horizontal, lines, 0, &why);
    u.check(made.size() == 2, "Horizontal applies to each selected line");
    SketchSelection points;
    points.points = {0, 2};
    made = constraintsForSelection(box, ConstraintKind::Horizontal, points, 0, &why);
    u.check(made.size() == 1 && made[0].kind == ConstraintKind::VerticalDistance && made[0].expression == "0", "two points: horizontal alignment");
    SketchSelection pointLine;
    pointLine.points = {2};
    pointLine.entities = {0};
    made = constraintsForSelection(box, ConstraintKind::Midpoint, pointLine, 0, &why);
    u.check(made.size() == 1 && made[0].refs == QVector<int>({2, 0}), "point and line: midpoint");
    made = constraintsForSelection(box, ConstraintKind::Parallel, pointLine, 0, &why);
    u.check(made.isEmpty() && !why.isEmpty(), "refusal says why");
    u.check(!constraintApplicable(box, ConstraintKind::Concentric, two), "button disabled when the selection does not fit");
    SketchSelection fix;
    fix.points = {1};
    made = constraintsForSelection(box, ConstraintKind::Fixed, fix, 0, &why);
    u.check(made.size() == 1 && made[0].expression == "4,0", "Fixed stores the current position");
    u.check(nextConstraintId(box) == 0 && nextPointId(box) == 4 && nextEntityId(box) == 4, "next ids");
}
```

- [ ] **Step 3: Build; expect link errors.**
- [ ] **Step 4: Implement**

```cpp
// gui/fluid/sketchinfer.cpp
#include "sketchinfer.h"
#include <algorithm>
#include <cmath>

namespace Fluid {
namespace {
const SketchEntity *entityOf(const Sketch &s, int id)
{
    for (const auto &e : s.entities)
        if (e.id == id)
            return &e;
    return nullptr;
}

double crossOf(QPointF p, QPointF q)
{
    return p.x() * q.y() - p.y() * q.x();
}

QString side(const Sketch &s, const SketchEntity &line, const SketchEntity &curve)
{
    const QPointF a = pointPosition(s, line.a);
    const QPointF b = pointPosition(s, line.b);
    const QPointF c = pointPosition(s, curve.centre);
    return crossOf(b - a, c - a) >= 0 ? "+" : "-";
}
}

int nextPointId(const Sketch &s)
{
    int id = 0;
    for (const auto &p : s.points)
        id = std::max(id, p.id + 1);
    return id;
}

int nextEntityId(const Sketch &s)
{
    int id = 0;
    for (const auto &e : s.entities)
        id = std::max(id, e.id + 1);
    return id;
}

int nextConstraintId(const Sketch &s)
{
    int id = 0;
    for (const auto &c : s.constraints)
        id = std::max(id, c.id + 1);
    return id;
}

QVector<SketchConstraint> inferLine(const Sketch &s, int lineId, const Snap &startSnap, const Snap &endSnap,
                                    int previousLine, int firstId, double tolerance)
{
    QVector<SketchConstraint> result;
    int next = firstId;
    const SketchEntity *line = entityOf(s, lineId);
    if (!line || line->kind != EntityKind::Line)
        return result;
    const QPointF a = pointPosition(s, line->a);
    const QPointF b = pointPosition(s, line->b);
    const double angle = std::atan2(b.y() - a.y(), b.x() - a.x()) * 180 / M_PI;
    bool aligned = false;
    if (std::fabs(std::remainder(angle, 180.0)) <= tolerance) {
        result << SketchConstraint{next++, ConstraintKind::Horizontal, {lineId}, {}};
        aligned = true;
    } else if (std::fabs(std::remainder(angle - 90, 180.0)) <= tolerance) {
        result << SketchConstraint{next++, ConstraintKind::Vertical, {lineId}, {}};
        aligned = true;
    }
    auto attach = [&](const Snap &snap, int pointId) {
        if (snap.kind == SnapKind::OnCurve) {
            result << SketchConstraint{next++, ConstraintKind::PointOnEntity, {pointId, snap.entityId}, {}};
        } else if (snap.kind == SnapKind::Midpoint) {
            result << SketchConstraint{next++, ConstraintKind::Midpoint, {pointId, snap.entityId}, {}};
        } else if (snap.kind == SnapKind::Intersection) {
            result << SketchConstraint{next++, ConstraintKind::PointOnEntity, {pointId, snap.entityId}, {}};
            result << SketchConstraint{next++, ConstraintKind::PointOnEntity, {pointId, snap.otherEntityId}, {}};
        } else if (snap.kind == SnapKind::Tangent) {
            const SketchEntity *curve = entityOf(s, snap.entityId);
            if (!curve)
                return;
            result << SketchConstraint{next++, ConstraintKind::Tangent, {lineId, snap.entityId}, side(s, *line, *curve)};
            result << SketchConstraint{next++, ConstraintKind::PointOnEntity, {pointId, snap.entityId}, {}};
        }
    };
    attach(startSnap, line->a);
    attach(endSnap, line->b);
    const SketchEntity *previous = entityOf(s, previousLine);
    if (!aligned && tolerance >= 0 && previous && previous->kind == EntityKind::Line) {
        const QPointF d1 = pointPosition(s, previous->b) - pointPosition(s, previous->a);
        const QPointF d2 = b - a;
        const double cosine = std::fabs(d1.x() * d2.x() + d1.y() * d2.y()) / (std::hypot(d1.x(), d1.y()) * std::hypot(d2.x(), d2.y()));
        const double between = std::acos(std::clamp(cosine, 0.0, 1.0)) * 180 / M_PI;
        if (std::fabs(between - 90) <= tolerance)
            result << SketchConstraint{next++, ConstraintKind::Perpendicular, {previousLine, lineId}, {}};
    }
    return result;
}

QVector<SketchConstraint> constraintsForSelection(const Sketch &s, ConstraintKind kind, const SketchSelection &selection,
                                                  int firstId, QString *why)
{
    QVector<SketchConstraint> result;
    int next = firstId;
    QVector<int> lines;
    QVector<int> curves;
    for (int id : selection.entities) {
        const SketchEntity *e = entityOf(s, id);
        if (!e)
            continue;
        if (e->kind == EntityKind::Line)
            lines << id;
        else
            curves << id;
    }
    const QVector<int> &points = selection.points;
    const int count = int(points.size() + lines.size() + curves.size());
    auto refuse = [&](const QString &text) {
        if (why)
            *why = text;
        return QVector<SketchConstraint>();
    };
    auto add = [&](ConstraintKind k, QVector<int> refs, const QString &expression = {}) {
        result << SketchConstraint{next++, k, refs, expression};
    };
    switch (kind) {
    case ConstraintKind::Horizontal:
    case ConstraintKind::Vertical:
        if (!lines.isEmpty() && count == lines.size()) {
            for (int line : lines)
                add(kind, {line});
            return result;
        }
        if (points.size() == 2 && count == 2) {
            add(kind == ConstraintKind::Horizontal ? ConstraintKind::VerticalDistance : ConstraintKind::HorizontalDistance, {points[0], points[1]}, "0");
            return result;
        }
        return refuse("Select lines, or two points");
    case ConstraintKind::Coincident:
        if (points.size() == 2 && count == 2) {
            add(kind, {points[0], points[1]});
            return result;
        }
        if (points.size() == 1 && count == 2) {
            add(ConstraintKind::PointOnEntity, {points[0], lines.isEmpty() ? curves[0] : lines[0]});
            return result;
        }
        return refuse("Select two points, or a point and a curve");
    case ConstraintKind::Parallel:
    case ConstraintKind::Perpendicular:
    case ConstraintKind::Collinear:
        if (lines.size() == 2 && count == 2) {
            add(kind, {lines[0], lines[1]});
            return result;
        }
        return refuse("Select two lines");
    case ConstraintKind::Tangent:
        if (count == 2 && lines.size() == 1 && curves.size() == 1) {
            add(kind, {lines[0], curves[0]}, side(s, *entityOf(s, lines[0]), *entityOf(s, curves[0])));
            return result;
        }
        if (count == 2 && curves.size() == 2) {
            const SketchEntity *c0 = entityOf(s, curves[0]);
            const SketchEntity *c1 = entityOf(s, curves[1]);
            const QPointF d = pointPosition(s, c0->centre) - pointPosition(s, c1->centre);
            const bool inside = std::hypot(d.x(), d.y()) < std::max(c0->radius, c1->radius);
            add(kind, {curves[0], curves[1]}, inside ? "internal" : "external");
            return result;
        }
        return refuse("Select a line and a circle or arc, or two circles or arcs");
    case ConstraintKind::Equal:
        if (count == 2 && lines.size() == 2) {
            add(kind, {lines[0], lines[1]});
            return result;
        }
        if (count == 2 && curves.size() == 2) {
            add(kind, {curves[0], curves[1]});
            return result;
        }
        return refuse("Select two lines, or two circles or arcs");
    case ConstraintKind::Concentric:
        if (count == 2 && curves.size() == 2) {
            add(kind, {curves[0], curves[1]});
            return result;
        }
        return refuse("Select two circles or arcs");
    case ConstraintKind::Midpoint:
        if (count == 2 && points.size() == 1 && lines.size() == 1) {
            add(kind, {points[0], lines[0]});
            return result;
        }
        return refuse("Select a point and a line");
    case ConstraintKind::Symmetric:
        if (count == 3 && points.size() == 2 && lines.size() == 1) {
            add(kind, {points[0], points[1], lines[0]});
            return result;
        }
        return refuse("Select two points and a line");
    case ConstraintKind::Fixed:
        if (!points.isEmpty() && count == points.size()) {
            for (int id : points) {
                const QPointF p = pointPosition(s, id);
                add(kind, {id}, QString::number(p.x(), 'g', 17) + "," + QString::number(p.y(), 'g', 17));
            }
            return result;
        }
        return refuse("Select points");
    default:
        return refuse("Use the Dimension tool");
    }
}

bool constraintApplicable(const Sketch &s, ConstraintKind kind, const SketchSelection &selection)
{
    QString why;
    return !constraintsForSelection(s, kind, selection, 0, &why).isEmpty();
}
}
```

- [ ] **Step 5: Build; run `evolver-gui-unit.exe sketchInfer`.** Expected: all `PASS`.
- [ ] **Step 6: Commit**

```bash
git add gui/fluid/sketchinfer.h gui/fluid/sketchinfer.cpp gui/tests/test_sketchinfer.cpp gui/CMakeLists.txt
git commit -m "Sketch inference and constraints from the selection"
```

**Done when:** `sketchInfer` passes.

### Task 14: [R2] Sketch controller core and Line tool

**Tier:** A. **Depends on:** Task 13.

**Read first (only these):** `gui/fluid/sketchinfer.h` (Task 13), `gui/fluid/sketchsnap.h` (Task 11), `gui/fluid/sketchsolver.h` (Task 12), `gui/fluid/evaluator.h` (15 lines), `gui/tests/unit.h`.

**Rules:**
- Pure logic, no widgets.
- Sketch units are design length units.
- Radii are logical pixels divided by `pixelsPerUnit`.
- The controller never edits a document itself: it calls `commit(after, what, mergeKey, newParameters)`.
- Commits that share a non-zero merge key are one Undo entry (one line chain, one drag).
- Every new sketch starts with point 0 at (0, 0) and the constraint `Fixed {0} "0,0"` (the origin).

**Files:**
- Create `gui/fluid/sketchcontroller.h` (complete, below) and `gui/fluid/sketchcontroller.cpp` (complete, below).
- Create `gui/fluid/sketchpick.cpp` (complete, below).
- Create the stub files `gui/fluid/sketchshapes.cpp`, `gui/fluid/sketchdimension.cpp`, `gui/fluid/sketchselect.cpp`, `gui/fluid/sketchannotate.cpp` (contents below; Tasks 15-18 replace them).
- Create the test `gui/tests/test_sketchcontroller.cpp`.
- Add all six `.cpp` files to both targets and the test to the unit target.

- [ ] **Step 1: Header (complete)**

```cpp
// gui/fluid/sketchcontroller.h
#pragma once
#include "sketchinfer.h"
#include "sketchsolver.h"
#include <QLineF>
#include <QMap>
#include <QRectF>
#include <functional>
#include <optional>

namespace Fluid {
enum class SketchTool { Select, Line, Rectangle, Circle, Arc, Dimension };
enum class SketchInputKind { Length, Angle, Width, Height, Diameter, Value };
struct SketchInput {
    SketchInputKind kind = SketchInputKind::Length;
    QPointF anchor;
    QString text;
    bool locked = false;
};
struct SketchGlyph {
    int constraintId = -1;
    ConstraintKind kind = ConstraintKind::Coincident;
    QPointF anchor;
};
struct SketchDimensionView {
    int constraintId = -1;
    QPointF from;
    QPointF to;
    QPointF label;
    QString text;
    bool driven = false;
};
struct PendingCurve {
    QPointF centre;
    QPointF start;
    QPointF end;
    double radius = 0;
    bool full = false;
};
using NewParameters = QVector<QPair<QString, QString>>;   // name, expression

struct SketchView {
    QPointF cursor;
    Snap snap;
    QVector<QLineF> pendingLines;
    QVector<PendingCurve> pendingCurves;
    QVector<SketchConstraint> inferred;
    QVector<SketchInput> inputs;
    QVector<SketchGlyph> glyphs;
    QVector<SketchDimensionView> dimensions;
    SketchSelection selection;
    int hoverPoint = -1;
    int hoverEntity = -1;
    int hoverConstraint = -1;
    std::optional<QRectF> window;
    bool crossing = false;
    QString hint;
    QString message;
    bool offerDriven = false;
};

class SketchController {
public:
    using Commit = std::function<void(const Sketch &after, const QString &what, int mergeKey, const NewParameters &added)>;
    using EvaluatorFor = std::function<Evaluator(const NewParameters &added)>;
    SketchController(const Sketch &, EvaluatorFor, Commit);
    void reset(const Sketch &);
    const Sketch &sketch() const { return current; }
    const SketchView &view() const { return shown; }
    const SolveResult &status() const { return lastSolve; }
    SketchTool tool() const { return active; }
    double pixelsPerUnit() const { return ppu; }
    bool constructionMode() const { return construction; }
    void setTool(SketchTool);
    void setPixelsPerUnit(double);
    void setSnapSettings(const SnapSettings &);
    void setConstruction(bool on) { construction = on; }
    void move(QPointF, Qt::KeyboardModifiers);
    void press(QPointF, Qt::KeyboardModifiers);
    void release(QPointF, Qt::KeyboardModifiers);
    bool key(int qtKey, Qt::KeyboardModifiers);
    bool setInput(int index, const QString &text);
    bool applyConstraint(ConstraintKind);   // sketchselect.cpp
    bool toggleConstruction();              // sketchselect.cpp
    bool makeDriven();                      // sketchdimension.cpp

private:
    struct Pick {
        int point = -1;
        int entity = -1;
        int constraint = -1;
    };
    Sketch current;
    EvaluatorFor evaluatorFor;
    Commit commit;
    SketchView shown;
    SolveResult lastSolve;
    SketchTool active = SketchTool::Select;
    double ppu = 1;
    SnapSettings snaps;
    bool construction = false;
    Qt::KeyboardModifiers modifiers;
    QPointF cursor;
    Snap hoverSnap;
    QVector<Snap> clicks;
    QMap<int, QString> locked;          // int(SketchInputKind) -> typed text
    int chainStartPoint = -1;
    int chainPreviousLine = -1;
    int chainKey = 0;
    int nextKey = 1;
    QVector<int> dimensionPoints;
    QVector<int> dimensionEntities;
    std::optional<QPointF> dimensionLabel;
    std::optional<SketchConstraint> refusedDimension;
    NewParameters refusedParameters;
    std::optional<QPointF> pressAt;
    int dragCandidate = -1;
    int dragPoint = -1;
    int dragKey = 0;

    // sketchcontroller.cpp
    double radius() const;
    Snap snapAt(QPointF at, std::optional<QPointF> from) const;
    bool busy() const;
    void endGesture();
    std::optional<QString> lockedText(SketchInputKind) const;
    bool parseValue(const QString &text, QString *expression, NewParameters *added, double *value, QString *why) const;
    bool solveAndCommit(const Sketch &after, const QString &what, int key, const NewParameters &added, bool dimension, QString *why);
    void lineClick(const Snap &);
    bool commitLine(Snap end);
    // sketchshapes.cpp
    void shapeClick(const Snap &);
    bool commitRectangle(const Snap &corner);
    bool commitCircle(const Snap &edge);
    bool commitArc(const Snap &end);
    // sketchdimension.cpp
    void dimensionClick(QPointF);
    std::optional<SketchConstraint> dimensionConstraint(const QString &expression) const;
    double measuredDimension() const;
    bool commitDimension(bool driven);
    // sketchselect.cpp
    void selectPress(QPointF);
    void selectMove(QPointF);
    void selectRelease(QPointF);
    bool deleteSelection();
    // sketchpick.cpp
    Pick pickAt(QPointF) const;
    void rebuildView();
    // sketchannotate.cpp
    void annotate();
};

int addPoint(Sketch &, QPointF);
int pointForSnap(Sketch &, const Snap &);
}
```

- [ ] **Step 2: Stub files (Tasks 15-18 replace these)**

```cpp
// gui/fluid/sketchshapes.cpp (stub until Task 15)
#include "sketchcontroller.h"
namespace Fluid {
void SketchController::shapeClick(const Snap &) {}
bool SketchController::commitRectangle(const Snap &) { return false; }
bool SketchController::commitCircle(const Snap &) { return false; }
bool SketchController::commitArc(const Snap &) { return false; }
}
```

```cpp
// gui/fluid/sketchdimension.cpp (stub until Task 16)
#include "sketchcontroller.h"
namespace Fluid {
void SketchController::dimensionClick(QPointF) {}
std::optional<SketchConstraint> SketchController::dimensionConstraint(const QString &) const { return std::nullopt; }
double SketchController::measuredDimension() const { return 0; }
bool SketchController::commitDimension(bool) { return false; }
bool SketchController::makeDriven() { return false; }
}
```

```cpp
// gui/fluid/sketchselect.cpp (stub until Task 17)
#include "sketchcontroller.h"
namespace Fluid {
void SketchController::selectPress(QPointF) {}
void SketchController::selectMove(QPointF p) { hoverSnap = Snap{}; hoverSnap.point = p; }
void SketchController::selectRelease(QPointF) {}
bool SketchController::deleteSelection() { return false; }
bool SketchController::applyConstraint(ConstraintKind) { return false; }
bool SketchController::toggleConstruction() { return false; }
}
```

```cpp
// gui/fluid/sketchannotate.cpp (stub until Task 18)
#include "sketchcontroller.h"
namespace Fluid {
void SketchController::annotate() {}
}
```

- [ ] **Step 3: Core (complete)**

```cpp
// gui/fluid/sketchcontroller.cpp
#include "sketchcontroller.h"
#include <QHash>
#include <QRegularExpression>
#include <cmath>

namespace Fluid {

int addPoint(Sketch &s, QPointF p)
{
    const int id = nextPointId(s);
    s.points.append({id, p.x(), p.y()});
    return id;
}

int pointForSnap(Sketch &s, const Snap &snap)
{
    if ((snap.kind == SnapKind::Endpoint || snap.kind == SnapKind::Centre) && snap.pointId >= 0)
        return snap.pointId;
    return addPoint(s, snap.point);
}

SketchController::SketchController(const Sketch &sketch, EvaluatorFor evaluator, Commit sink)
    : current(sketch), evaluatorFor(std::move(evaluator)), commit(std::move(sink))
{
    Sketch probe = current;
    lastSolve = solve(probe, evaluatorFor({}));
    rebuildView();
}

void SketchController::reset(const Sketch &sketch)
{
    current = sketch;
    endGesture();
    shown.selection = {};
    Sketch probe = current;
    lastSolve = solve(probe, evaluatorFor({}));
    rebuildView();
}

void SketchController::setTool(SketchTool tool)
{
    endGesture();
    active = tool;
    rebuildView();
}

void SketchController::setPixelsPerUnit(double value)
{
    if (value > 0 && std::isfinite(value))
        ppu = value;
    rebuildView();
}

void SketchController::setSnapSettings(const SnapSettings &settings)
{
    snaps = settings;
}

double SketchController::radius() const
{
    return snaps.radiusPixels / ppu;
}

Snap SketchController::snapAt(QPointF at, std::optional<QPointF> from) const
{
    SnapQuery query;
    query.cursor = at;
    query.pixelsPerUnit = ppu;
    query.from = from;
    SnapSettings settings = snaps;
    if (modifiers & Qt::ShiftModifier)
        settings.enabled = false;
    return findSnap(current, query, settings);
}

bool SketchController::busy() const
{
    return !clicks.isEmpty() || !dimensionPoints.isEmpty() || !dimensionEntities.isEmpty() || dimensionLabel.has_value() || dragPoint >= 0;
}

void SketchController::endGesture()
{
    clicks.clear();
    locked.clear();
    chainStartPoint = -1;
    chainPreviousLine = -1;
    chainKey = 0;
    dimensionPoints.clear();
    dimensionEntities.clear();
    dimensionLabel.reset();
    refusedDimension.reset();
    refusedParameters.clear();
    pressAt.reset();
    dragCandidate = -1;
    dragPoint = -1;
    dragKey = 0;
    shown.window.reset();
}

std::optional<QString> SketchController::lockedText(SketchInputKind kind) const
{
    if (!locked.contains(int(kind)))
        return std::nullopt;
    return locked.value(int(kind));
}

bool SketchController::parseValue(const QString &text, QString *expression, NewParameters *added, double *value, QString *why) const
{
    static const QRegularExpression assignment(R"(^\s*([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(.+)$)");
    const QRegularExpressionMatch match = assignment.match(text);
    NewParameters extra;
    QString expr = text.trimmed();
    if (match.hasMatch()) {
        extra.append({match.captured(1), match.captured(2).trimmed()});
        expr = match.captured(1);
    }
    QString problem;
    const std::optional<double> v = evaluatorFor(extra).value(expr, &problem);
    if (!v || !std::isfinite(*v)) {
        if (why)
            *why = problem.isEmpty() ? "Not a value: " + text : problem;
        return false;
    }
    *expression = expr;
    *added = extra;
    *value = *v;
    return true;
}

bool SketchController::solveAndCommit(const Sketch &after, const QString &what, int key, const NewParameters &added, bool dimension, QString *why)
{
    Sketch solved = after;
    const SolveResult result = solve(solved, evaluatorFor(added));
    const bool refused = result.status == SketchStatus::Conflicting || (dimension && result.status == SketchStatus::Redundant);
    if (refused) {
        if (why)
            *why = result.status == SketchStatus::Redundant ? "Over-constrained: the dimension repeats existing constraints"
                                                            : "Over-constrained: these constraints cannot all hold";
        return false;
    }
    current = solved;
    lastSolve = result;
    shown.message.clear();
    commit(current, what, key, added);
    return true;
}

void SketchController::move(QPointF p, Qt::KeyboardModifiers m)
{
    modifiers = m;
    cursor = p;
    if (active == SketchTool::Select) {
        selectMove(p);
        rebuildView();
        return;
    }
    std::optional<QPointF> from;
    if (!clicks.isEmpty())
        from = clicks.last().point;
    hoverSnap = snapAt(p, from);
    rebuildView();
}

void SketchController::press(QPointF p, Qt::KeyboardModifiers m)
{
    modifiers = m;
    cursor = p;
    pressAt = p;
    if (active == SketchTool::Select)
        selectPress(p);
}

void SketchController::release(QPointF p, Qt::KeyboardModifiers m)
{
    modifiers = m;
    cursor = p;
    if (active == SketchTool::Select) {
        selectRelease(p);
        pressAt.reset();
        rebuildView();
        return;
    }
    pressAt.reset();
    std::optional<QPointF> from;
    if (!clicks.isEmpty())
        from = clicks.last().point;
    hoverSnap = snapAt(p, from);
    if (active == SketchTool::Line)
        lineClick(hoverSnap);
    else if (active == SketchTool::Dimension)
        dimensionClick(p);
    else
        shapeClick(hoverSnap);
    rebuildView();
}

bool SketchController::key(int qtKey, Qt::KeyboardModifiers m)
{
    modifiers = m;
    if (qtKey == Qt::Key_Escape) {
        if (busy())
            endGesture();
        else if (active != SketchTool::Select)
            active = SketchTool::Select;
        else
            shown.selection = {};
        rebuildView();
        return true;
    }
    if (qtKey == Qt::Key_Return || qtKey == Qt::Key_Enter) {
        bool done = false;
        if (active == SketchTool::Line && !clicks.isEmpty())
            done = commitLine(hoverSnap);
        else if (active == SketchTool::Rectangle && clicks.size() == 1)
            done = commitRectangle(hoverSnap);
        else if (active == SketchTool::Circle && clicks.size() == 1)
            done = commitCircle(hoverSnap);
        else if (active == SketchTool::Dimension && dimensionLabel)
            done = commitDimension(false);
        rebuildView();
        return done;
    }
    if (qtKey == Qt::Key_Delete || qtKey == Qt::Key_Backspace) {
        const bool done = deleteSelection();
        rebuildView();
        return done;
    }
    static const QHash<int, SketchTool> letters = {
        {Qt::Key_L, SketchTool::Line}, {Qt::Key_R, SketchTool::Rectangle}, {Qt::Key_C, SketchTool::Circle},
        {Qt::Key_A, SketchTool::Arc}, {Qt::Key_D, SketchTool::Dimension}};
    if (m == Qt::NoModifier && letters.contains(qtKey)) {
        setTool(letters.value(qtKey));
        return true;
    }
    if (m == Qt::NoModifier && qtKey == Qt::Key_X)
        return toggleConstruction();
    return false;
}

bool SketchController::setInput(int index, const QString &text)
{
    if (index < 0 || index >= shown.inputs.size())
        return false;
    const SketchInputKind kind = shown.inputs[index].kind;
    QString expression;
    QString why;
    NewParameters added;
    double value = 0;
    if (!parseValue(text, &expression, &added, &value, &why)) {
        locked.remove(int(kind));
        shown.message = why;
        rebuildView();
        return false;
    }
    locked.insert(int(kind), text.trimmed());
    shown.message.clear();
    rebuildView();
    return true;
}

void SketchController::lineClick(const Snap &snap)
{
    if (clicks.isEmpty()) {
        clicks << snap;
        chainKey = nextKey++;
        chainPreviousLine = -1;
        chainStartPoint = snap.pointId;
        return;
    }
    commitLine(snap);
}

bool SketchController::commitLine(Snap end)
{
    if (clicks.isEmpty())
        return false;
    const Snap start = clicks.last();
    QString why;
    NewParameters added;
    QString lengthExpression;
    QString angleExpression;
    double lengthValue = 0;
    double angleValue = 0;
    const auto lengthText = lockedText(SketchInputKind::Length);
    const auto angleText = lockedText(SketchInputKind::Angle);
    if (lengthText && !parseValue(*lengthText, &lengthExpression, &added, &lengthValue, &why)) {
        shown.message = why;
        return false;
    }
    NewParameters angleAdded;
    if (angleText && !parseValue(*angleText, &angleExpression, &angleAdded, &angleValue, &why)) {
        shown.message = why;
        return false;
    }
    added += angleAdded;
    QPointF direction = end.point - start.point;
    double distance = std::hypot(direction.x(), direction.y());
    if (angleText) {
        double base = 0;
        for (const auto &e : current.entities)
            if (e.id == chainPreviousLine) {
                const QPointF d = pointPosition(current, e.b) - pointPosition(current, e.a);
                base = std::atan2(d.y(), d.x());
            }
        const double radians = base + angleValue * M_PI / 180;
        direction = QPointF(std::cos(radians), std::sin(radians));
    } else if (distance > 0) {
        direction /= distance;
    }
    if (lengthText)
        distance = lengthValue;
    if (lengthText || angleText) {
        Snap typed;
        typed.point = start.point + direction * distance;
        end = typed;
    }
    Sketch after = current;
    const int a = pointForSnap(after, start);
    const int b = pointForSnap(after, end);
    if (a == b) {
        shown.message = "A line needs two different points";
        return false;
    }
    const int line = nextEntityId(after);
    after.entities.append({line, EntityKind::Line, a, b, -1, 0, construction});
    const double tolerance = angleText ? -1 : 3;
    after.constraints += inferLine(after, line, start, end, chainPreviousLine, nextConstraintId(after), tolerance);
    if (lengthText)
        after.constraints.append({nextConstraintId(after), ConstraintKind::Distance, {a, b}, lengthExpression});
    if (angleText && chainPreviousLine >= 0)
        after.constraints.append({nextConstraintId(after), ConstraintKind::Angle, {chainPreviousLine, line}, angleExpression});
    if (!solveAndCommit(after, "Draw line", chainKey, added, false, &why)) {
        shown.message = why;
        return false;
    }
    if (chainStartPoint < 0)
        chainStartPoint = a;
    chainPreviousLine = line;
    locked.clear();
    if (end.pointId >= 0 && end.pointId == chainStartPoint) {
        endGesture();
        return true;
    }
    Snap next;
    next.kind = SnapKind::Endpoint;
    next.pointId = b;
    next.point = pointPosition(current, b);
    clicks = {next};
    return true;
}
}
```

- [ ] **Step 4: Pick and view (complete)**

```cpp
// gui/fluid/sketchpick.cpp
#include "sketchcontroller.h"
#include <cmath>

namespace Fluid {

SketchController::Pick SketchController::pickAt(QPointF p) const
{
    Pick pick;
    const double r = radius();
    double best = r;
    for (const auto &q : current.points) {
        const double d = std::hypot(q.x - p.x(), q.y - p.y());
        if (d <= best) {
            best = d;
            pick.point = q.id;
        }
    }
    if (pick.point >= 0)
        return pick;
    best = r;
    for (const auto &g : shown.glyphs) {
        const double d = std::hypot(g.anchor.x() - p.x(), g.anchor.y() - p.y());
        if (d <= best) {
            best = d;
            pick.constraint = g.constraintId;
        }
    }
    for (const auto &v : shown.dimensions) {
        const double d = std::hypot(v.label.x() - p.x(), v.label.y() - p.y());
        if (d <= best) {
            best = d;
            pick.constraint = v.constraintId;
        }
    }
    if (pick.constraint >= 0)
        return pick;
    best = r;
    for (const auto &e : current.entities) {
        const double d = distanceToEntity(current, e.id, p);
        if (d <= best) {
            best = d;
            pick.entity = e.id;
        }
    }
    return pick;
}

void SketchController::rebuildView()
{
    SketchView v;
    v.cursor = hoverSnap.point;
    v.snap = hoverSnap;
    v.selection = shown.selection;
    v.message = shown.message;
    v.window = shown.window;
    v.crossing = shown.crossing;
    v.glyphs = shown.glyphs;
    v.dimensions = shown.dimensions;
    v.offerDriven = refusedDimension.has_value();
    const Pick hover = pickAt(cursor);
    v.hoverPoint = hover.point;
    v.hoverEntity = hover.entity;
    v.hoverConstraint = hover.constraint;
    auto input = [&](SketchInputKind kind, QPointF anchor, const QString &measured) {
        SketchInput in;
        in.kind = kind;
        in.anchor = anchor;
        const auto text = lockedText(kind);
        in.locked = text.has_value();
        in.text = text.value_or(measured);
        v.inputs << in;
    };
    auto number = [](double x) {
        return QString::number(x, 'g', 6);
    };
    const QPointF end = hoverSnap.point;
    const double offset = 18 / ppu;
    if (!clicks.isEmpty()) {
        if (active == SketchTool::Line) {
            const QPointF start = clicks.last().point;
            v.pendingLines << QLineF(start, end);
            const QPointF d = end - start;
            const double l = std::hypot(d.x(), d.y());
            const QPointF n = l > 0 ? QPointF(-d.y() / l, d.x() / l) : QPointF(0, 1);
            input(SketchInputKind::Length, (start + end) / 2 + n * offset, number(l));
            input(SketchInputKind::Angle, start + QPointF(offset, offset), number(std::atan2(d.y(), d.x()) * 180 / M_PI));
            Sketch probe = current;
            const int a = pointForSnap(probe, clicks.last());
            const int b = pointForSnap(probe, hoverSnap);
            if (a != b) {
                const int line = nextEntityId(probe);
                probe.entities.append({line, EntityKind::Line, a, b, -1, 0, construction});
                v.inferred = inferLine(probe, line, clicks.last(), hoverSnap, chainPreviousLine, nextConstraintId(probe));
            }
        } else if (active == SketchTool::Rectangle) {
            const QPointF a = clicks.first().point;
            const QPointF b(end.x(), a.y());
            const QPointF d(a.x(), end.y());
            v.pendingLines << QLineF(a, b) << QLineF(b, end) << QLineF(end, d) << QLineF(d, a);
            input(SketchInputKind::Width, (a + b) / 2 + QPointF(0, -offset), number(std::fabs(end.x() - a.x())));
            input(SketchInputKind::Height, (b + end) / 2 + QPointF(offset, 0), number(std::fabs(end.y() - a.y())));
        } else if (active == SketchTool::Circle) {
            const QPointF centre = clicks.first().point;
            const double r = std::hypot(end.x() - centre.x(), end.y() - centre.y());
            v.pendingCurves << PendingCurve{centre, end, end, r, true};
            input(SketchInputKind::Diameter, centre + QPointF(r + offset, 0), number(2 * r));
        } else if (active == SketchTool::Arc) {
            const QPointF centre = clicks.first().point;
            if (clicks.size() == 1) {
                v.pendingLines << QLineF(centre, end);
            } else {
                const QPointF s = clicks[1].point;
                const double r = std::hypot(s.x() - centre.x(), s.y() - centre.y());
                v.pendingCurves << PendingCurve{centre, s, end, r, false};
            }
        }
    }
    if (active == SketchTool::Dimension && dimensionLabel)
        input(SketchInputKind::Value, *dimensionLabel, number(measuredDimension()));
    shown = v;
    annotate();
}
}
```

- [ ] **Step 5: Failing test** (the shared harness; Tasks 15-18 add blocks to this same suite)

```cpp
// gui/tests/test_sketchcontroller.cpp
#include "unit.h"
#include "fluid/sketchcontroller.h"
#include <cmath>
using namespace Fluid;

namespace {
struct Harness {
    FluidDesign design = FluidDesign::empty();
    Sketch latest;
    QVector<int> keys;
    QStringList what;
    NewParameters parameters;
    SketchController controller;
    static Sketch origin()
    {
        Sketch s;
        s.points = {{0, 0, 0}};
        s.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}};
        return s;
    }
    Harness()
        : controller(origin(),
                     [this](const NewParameters &extra) {
                         FluidDesign d = design;
                         for (const auto &p : extra)
                             d.parameters.append({Authoring::newAuthorId(), p.first, p.second, false});
                         return Evaluator(d);
                     },
                     [this](const Sketch &s, const QString &text, int key, const NewParameters &extra) {
                         latest = s;
                         keys << key;
                         what << text;
                         parameters += extra;
                     })
    {
        controller.setPixelsPerUnit(10);
    }
    void click(QPointF p, Qt::KeyboardModifiers m = Qt::NoModifier)
    {
        controller.move(p, m);
        controller.press(p, m);
        controller.release(p, m);
    }
    int count(EntityKind kind) const
    {
        int n = 0;
        for (const auto &e : latest.entities)
            n += e.kind == kind;
        return n;
    }
};
}

UNIT_SUITE(sketchController)
{
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({0.1, 0.1});
        h.click({10, 0.1});
        h.click({10, 10});
        h.click({0.1, 10.2});
        h.click({0.2, 0.2});
        u.check(h.count(EntityKind::Line) == 4 && h.latest.points.size() == 4, "closed chain shares its four corners");
        u.check(h.controller.view().pendingLines.isEmpty(), "closing on the start ends the chain");
        bool same = true;
        for (int key : h.keys)
            same &= key == h.keys.first() && key != 0;
        u.check(same, "one chain merges into one Undo entry");
        h.click({20, 20});
        h.click({30, 25});
        u.check(h.keys.last() != h.keys.first(), "a new chain gets a new merge key");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({0, 0});
        h.click({5, 5});
        h.controller.move({8, 1}, Qt::NoModifier);
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(h.count(EntityKind::Line) == 1 && h.controller.view().pendingLines.isEmpty(), "Esc drops the pending segment only");
        u.check(h.controller.tool() == SketchTool::Line, "first Esc keeps the tool");
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        u.check(h.controller.tool() == SketchTool::Select, "second Esc returns to Select");
        h.controller.setTool(SketchTool::Line);
        h.click({20, 0});
        h.controller.setTool(SketchTool::Circle);
        u.check(h.controller.view().pendingLines.isEmpty() && h.count(EntityKind::Line) == 1, "switching tools mid-draw leaves nothing behind");
    }
    {
        Harness h;
        h.design.parameters.append({Authoring::newAuthorId(), "r_len", "12", false});
        h.controller.setTool(SketchTool::Line);
        h.click({0, 0});
        h.controller.move({7, 0.3}, Qt::NoModifier);
        u.check(!h.controller.setInput(1, "not a number +"), "an invalid value does not lock");
        u.check(!h.controller.view().inputs[1].locked && !h.controller.view().message.isEmpty(), "the box stays unlocked and says why");
        u.check(h.controller.setInput(0, "r_len"), "length accepts a parameter");
        h.controller.key(Qt::Key_Return, Qt::NoModifier);
        bool dimension = false;
        for (const auto &c : h.latest.constraints)
            dimension |= c.kind == ConstraintKind::Distance && c.expression == "r_len";
        u.check(dimension, "typed length becomes a driving dimension");
        bool atTwelve = false;
        for (const auto &p : h.latest.points)
            atTwelve |= std::fabs(p.x - 12) < 1e-9 && std::fabs(p.y) < 1e-9;
        u.check(atTwelve, "the line is 12 long and horizontal");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.controller.move({0.6, 0.3}, Qt::NoModifier);
        u.check(h.controller.view().snap.kind == SnapKind::Endpoint, "at 10 px per unit, 0.67 units from the origin snaps");
        h.controller.setPixelsPerUnit(20);
        h.controller.move({0.6, 0.3}, Qt::NoModifier);
        u.check(h.controller.view().snap.kind != SnapKind::Endpoint, "at 20 px per unit the 10 px radius is 0.5 units, so it does not");
    }
}
```

- [ ] **Step 6: Build; run `evolver-gui-unit.exe sketchController`.** Expected: all `PASS`.
- [ ] **Step 7: Commit**

```bash
git add gui/fluid/sketchcontroller.h gui/fluid/sketchcontroller.cpp gui/fluid/sketchpick.cpp gui/fluid/sketchshapes.cpp gui/fluid/sketchdimension.cpp gui/fluid/sketchselect.cpp gui/fluid/sketchannotate.cpp gui/tests/test_sketchcontroller.cpp gui/CMakeLists.txt
git commit -m "Sketch controller core and Line tool"
```

**Done when:** `sketchController` passes.

### Task 15: [R2] Rectangle, Circle and Arc tools

**Tier:** A. **Depends on:** Task 14.

**Read first (only these):** `gui/fluid/sketchcontroller.h` (Task 14), `gui/fluid/sketchcontroller.cpp` lines for `commitLine` and `solveAndCommit` (Task 14), `gui/tests/test_sketchcontroller.cpp` (the harness).

**Rules:** Rectangles add H, V, H, V. A typed width or height becomes a `HorizontalDistance` or `VerticalDistance`, with refs ordered so the measured difference is positive. A typed circle value is a `Diameter`. Arcs are centre, start, end, counterclockwise, with the end projected onto the circle. Each shape is one Undo entry (merge key 0).

**Files:** Replace `gui/fluid/sketchshapes.cpp`; extend `gui/tests/test_sketchcontroller.cpp`.

- [ ] **Step 1: Failing tests** (add these blocks inside `UNIT_SUITE(sketchController)`):

```cpp
    {
        Harness h;
        h.controller.setTool(SketchTool::Rectangle);
        h.click({0.2, 0.1});
        h.controller.move({37, 18}, Qt::NoModifier);
        const auto inputs = h.controller.view().inputs;
        u.check(inputs.size() == 2 && inputs[0].kind == SketchInputKind::Width && inputs[1].kind == SketchInputKind::Height, "rectangle offers width and height boxes");
        u.check(h.controller.setInput(0, "40") && h.controller.setInput(1, "20"), "typed values lock");
        u.check(h.controller.key(Qt::Key_Return, Qt::NoModifier), "Enter commits");
        auto s = h.latest;
        const auto result = solve(s, Evaluator(h.design));
        u.check(h.count(EntityKind::Line) == 4 && result.status == SketchStatus::FullyConstrained, "rectangle at the origin is fully constrained");
        bool corner = false;
        for (const auto &p : s.points)
            corner |= std::fabs(p.x - 40) < 1e-9 && std::fabs(p.y - 20) < 1e-9;
        u.check(corner, "far corner at (40, 20)");
        u.check(h.keys.size() == 1 && h.keys.first() == 0, "one Undo entry");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Circle);
        h.click({20, 0});
        h.controller.move({25, 0}, Qt::NoModifier);
        u.check(h.controller.view().inputs.size() == 1 && h.controller.view().inputs[0].kind == SketchInputKind::Diameter, "circle offers a diameter box");
        h.click({25, 0});
        u.check(h.count(EntityKind::Circle) == 1 && std::fabs(h.latest.entities.last().radius - 5) < 1e-9, "circle radius 5 from two clicks");
        h.controller.setTool(SketchTool::Arc);
        h.click({0, 0});
        h.click({5, 0});
        h.click({0.3, 4.6});
        u.check(h.count(EntityKind::Arc) == 1, "arc from three clicks");
        const auto arc = h.latest.entities.last();
        u.near(arc.radius, 5, 1e-9, "arc radius from centre to start");
        u.near(pointPosition(h.latest, arc.b).y(), 5, 1e-9, "arc end projected onto the circle");
    }
```

- [ ] **Step 2: Build; run; expect FAIL** (stubs do nothing).
- [ ] **Step 3: Implement**

```cpp
// gui/fluid/sketchshapes.cpp
#include "sketchcontroller.h"
#include <cmath>

namespace Fluid {

void SketchController::shapeClick(const Snap &snap)
{
    if (active == SketchTool::Arc) {
        if (clicks.size() < 2) {
            clicks << snap;
            return;
        }
        commitArc(snap);
        return;
    }
    if (clicks.isEmpty()) {
        clicks << snap;
        return;
    }
    if (active == SketchTool::Rectangle)
        commitRectangle(snap);
    else if (active == SketchTool::Circle)
        commitCircle(snap);
}

bool SketchController::commitRectangle(const Snap &cornerSnap)
{
    if (clicks.isEmpty())
        return false;
    const Snap first = clicks.first();
    QString why;
    NewParameters added;
    double w = cornerSnap.point.x() - first.point.x();
    double h = cornerSnap.point.y() - first.point.y();
    QString widthExpression;
    QString heightExpression;
    const auto widthText = lockedText(SketchInputKind::Width);
    const auto heightText = lockedText(SketchInputKind::Height);
    if (widthText) {
        double v = 0;
        NewParameters p;
        if (!parseValue(*widthText, &widthExpression, &p, &v, &why)) {
            shown.message = why;
            return false;
        }
        added += p;
        w = w < 0 ? -v : v;
    }
    if (heightText) {
        double v = 0;
        NewParameters p;
        if (!parseValue(*heightText, &heightExpression, &p, &v, &why)) {
            shown.message = why;
            return false;
        }
        added += p;
        h = h < 0 ? -v : v;
    }
    if (std::fabs(w) < 1e-12 || std::fabs(h) < 1e-12) {
        shown.message = "A rectangle needs a width and a height";
        return false;
    }
    Sketch after = current;
    const QPointF a = first.point;
    const QPointF c = a + QPointF(w, h);
    const int p0 = pointForSnap(after, first);
    const int p1 = addPoint(after, QPointF(c.x(), a.y()));
    const int p2 = (widthText || heightText) ? addPoint(after, c) : pointForSnap(after, cornerSnap);
    const int p3 = addPoint(after, QPointF(a.x(), c.y()));
    int e = nextEntityId(after);
    const int e0 = e++;
    const int e1 = e++;
    const int e2 = e++;
    const int e3 = e++;
    after.entities.append({e0, EntityKind::Line, p0, p1, -1, 0, construction});
    after.entities.append({e1, EntityKind::Line, p1, p2, -1, 0, construction});
    after.entities.append({e2, EntityKind::Line, p2, p3, -1, 0, construction});
    after.entities.append({e3, EntityKind::Line, p3, p0, -1, 0, construction});
    int k = nextConstraintId(after);
    after.constraints.append({k++, ConstraintKind::Horizontal, {e0}, {}});
    after.constraints.append({k++, ConstraintKind::Vertical, {e1}, {}});
    after.constraints.append({k++, ConstraintKind::Horizontal, {e2}, {}});
    after.constraints.append({k++, ConstraintKind::Vertical, {e3}, {}});
    if (widthText)
        after.constraints.append({k++, ConstraintKind::HorizontalDistance, w > 0 ? QVector<int>{p0, p1} : QVector<int>{p1, p0}, widthExpression});
    if (heightText)
        after.constraints.append({k++, ConstraintKind::VerticalDistance, h > 0 ? QVector<int>{p1, p2} : QVector<int>{p2, p1}, heightExpression});
    if (!solveAndCommit(after, "Draw rectangle", 0, added, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::commitCircle(const Snap &edge)
{
    if (clicks.isEmpty())
        return false;
    const Snap centre = clicks.first();
    double r = std::hypot(edge.point.x() - centre.point.x(), edge.point.y() - centre.point.y());
    QString why;
    QString expression;
    NewParameters added;
    const auto diameterText = lockedText(SketchInputKind::Diameter);
    if (diameterText) {
        double v = 0;
        if (!parseValue(*diameterText, &expression, &added, &v, &why)) {
            shown.message = why;
            return false;
        }
        r = v / 2;
    }
    if (!(r > 1e-12)) {
        shown.message = "A circle needs a radius";
        return false;
    }
    Sketch after = current;
    const int c = pointForSnap(after, centre);
    const int id = nextEntityId(after);
    after.entities.append({id, EntityKind::Circle, -1, -1, c, r, construction});
    if (diameterText)
        after.constraints.append({nextConstraintId(after), ConstraintKind::Diameter, {id}, expression});
    if (!solveAndCommit(after, "Draw circle", 0, added, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::commitArc(const Snap &endSnap)
{
    if (clicks.size() < 2)
        return false;
    const Snap centre = clicks[0];
    const Snap start = clicks[1];
    const double r = std::hypot(start.point.x() - centre.point.x(), start.point.y() - centre.point.y());
    const QPointF d = endSnap.point - centre.point;
    const double l = std::hypot(d.x(), d.y());
    if (!(r > 1e-12) || !(l > 1e-12)) {
        shown.message = "An arc needs a radius and an end";
        return false;
    }
    const QPointF end = centre.point + d * (r / l);
    Sketch after = current;
    const int c = pointForSnap(after, centre);
    const int a = pointForSnap(after, start);
    const int b = addPoint(after, end);
    after.entities.append({nextEntityId(after), EntityKind::Arc, a, b, c, r, construction});
    QString why;
    if (!solveAndCommit(after, "Draw arc", 0, {}, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}
}
```

- [ ] **Step 4: Build; run `sketchController`.** Expected: all `PASS`.
- [ ] **Step 5: Commit**

```bash
git add gui/fluid/sketchshapes.cpp gui/tests/test_sketchcontroller.cpp
git commit -m "Rectangle, circle and arc sketch tools"
```

**Done when:** `sketchController` passes.

### Task 16: [R2] Dimension tool and driven dimensions

**Tier:** A. **Depends on:** Task 14 (Task 15 for the circle in the test).

**Read first (only these):** `gui/fluid/sketchcontroller.h`; `gui/fluid/sketchcontroller.cpp` (`parseValue`, `solveAndCommit`, `key`); `gui/tests/test_sketchcontroller.cpp`.

**Rules:**
- **Picks:** a click picks a point first, then an entity.
- **Kind by pick:**
  - two points: Distance, or HorizontalDistance/VerticalDistance chosen by where the label goes;
  - a line: Distance between its endpoints;
  - two lines: Angle (degrees);
  - a circle: Diameter;
  - an arc: Radius.
- **Label placement for two points:** above or below the points' y range (and inside their x range) gives HorizontalDistance; left or right of the x range (inside the y range) gives VerticalDistance; anything else gives aligned Distance.
- **Over-constraining:** a refused dimension is not added; the view offers driven, and `makeDriven()` stores it with `driven = true`.

**Files:** Replace `gui/fluid/sketchdimension.cpp`; extend the test.

- [ ] **Step 1: Failing tests**

```cpp
    {
        Harness h;
        h.controller.setTool(SketchTool::Circle);
        h.click({20, 0});
        h.click({25, 0});
        h.controller.setTool(SketchTool::Dimension);
        h.click({20, 5});
        h.click({28, 8});
        u.check(h.controller.view().inputs.size() == 1 && h.controller.view().inputs[0].kind == SketchInputKind::Value, "dimension opens one value box");
        h.controller.setInput(0, "r_tank = 40");
        h.controller.key(Qt::Key_Return, Qt::NoModifier);
        bool diameter = false;
        for (const auto &c : h.latest.constraints)
            diameter |= c.kind == ConstraintKind::Diameter && c.expression == "r_tank";
        u.check(diameter && h.parameters.size() == 1 && h.parameters[0].first == "r_tank", "name = value creates the parameter and the dimension");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Rectangle);
        h.click({0, 0});
        h.controller.move({40, 20}, Qt::NoModifier);
        h.controller.setInput(0, "40");
        h.controller.setInput(1, "20");
        h.controller.key(Qt::Key_Return, Qt::NoModifier);
        const int before = int(h.latest.constraints.size());
        h.controller.setTool(SketchTool::Dimension);
        h.click({0, 0});
        h.click({40, 20});
        h.click({25, 15});
        h.controller.setInput(0, "50");
        u.check(!h.controller.key(Qt::Key_Return, Qt::NoModifier) && h.controller.view().offerDriven, "an over-constraining dimension is refused and offers driven");
        u.check(h.latest.constraints.size() == before, "nothing was added");
        u.check(h.controller.makeDriven(), "make it driven");
        u.check(h.latest.constraints.last().driven, "the driven dimension is stored");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({0, 0});
        h.click({10, 6});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.controller.setTool(SketchTool::Dimension);
        h.click({0, 0});
        h.click({10, 6});
        h.click({5, 12});
        h.controller.setInput(0, "8");
        h.controller.key(Qt::Key_Return, Qt::NoModifier);
        u.check(h.latest.constraints.last().kind == ConstraintKind::HorizontalDistance, "label above two points gives a horizontal dimension");
        bool atEight = false;
        for (const auto &p : h.latest.points)
            atEight |= std::fabs(p.x - 8) < 1e-9;
        u.check(atEight, "the free end moved to x = 8");
        h.click({0, 0});
        h.click({8, 6});
        h.click({14, 3});
        u.check(h.controller.view().inputs.size() == 1, "label right of two points opens the box");
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
    }
```

- [ ] **Step 2: Build; run; expect FAIL.**
- [ ] **Step 3: Implement**

```cpp
// gui/fluid/sketchdimension.cpp
#include "sketchcontroller.h"
#include <algorithm>
#include <cmath>

namespace Fluid {
namespace {
const SketchEntity *entityIn(const Sketch &s, int id)
{
    for (const auto &e : s.entities)
        if (e.id == id)
            return &e;
    return nullptr;
}
}

void SketchController::dimensionClick(QPointF p)
{
    shown.offerDriven = false;
    if (dimensionLabel)
        return;
    const Pick pick = pickAt(p);
    const int picked = int(dimensionPoints.size() + dimensionEntities.size());
    if (picked == 0) {
        if (pick.point >= 0)
            dimensionPoints << pick.point;
        else if (pick.entity >= 0)
            dimensionEntities << pick.entity;
        else
            shown.message = "Pick a point, line, circle or arc";
        return;
    }
    if (dimensionPoints.size() == 1 && dimensionEntities.isEmpty()) {
        if (pick.point >= 0 && pick.point != dimensionPoints[0])
            dimensionPoints << pick.point;
        else
            shown.message = "Pick a second point";
        return;
    }
    const SketchEntity *first = dimensionEntities.size() == 1 ? entityIn(current, dimensionEntities[0]) : nullptr;
    const SketchEntity *second = pick.entity >= 0 ? entityIn(current, pick.entity) : nullptr;
    if (first && dimensionPoints.isEmpty() && first->kind == EntityKind::Line && second && second->id != first->id && second->kind == EntityKind::Line) {
        dimensionEntities << second->id;
        return;
    }
    dimensionLabel = p;
}

std::optional<SketchConstraint> SketchController::dimensionConstraint(const QString &expression) const
{
    SketchConstraint c{nextConstraintId(current), ConstraintKind::Distance, {}, expression};
    c.label = dimensionLabel;
    if (dimensionPoints.size() == 2) {
        const int i = dimensionPoints[0];
        const int j = dimensionPoints[1];
        const QPointF p = pointPosition(current, i);
        const QPointF q = pointPosition(current, j);
        const QPointF l = dimensionLabel.value_or((p + q) / 2);
        const bool outsideY = l.y() > std::max(p.y(), q.y()) || l.y() < std::min(p.y(), q.y());
        const bool outsideX = l.x() > std::max(p.x(), q.x()) || l.x() < std::min(p.x(), q.x());
        if (outsideY && !outsideX) {
            c.kind = ConstraintKind::HorizontalDistance;
            c.refs = q.x() >= p.x() ? QVector<int>{i, j} : QVector<int>{j, i};
        } else if (outsideX && !outsideY) {
            c.kind = ConstraintKind::VerticalDistance;
            c.refs = q.y() >= p.y() ? QVector<int>{i, j} : QVector<int>{j, i};
        } else {
            c.refs = {i, j};
        }
        return c;
    }
    if (dimensionEntities.size() == 2) {
        c.kind = ConstraintKind::Angle;
        c.refs = {dimensionEntities[0], dimensionEntities[1]};
        return c;
    }
    if (dimensionEntities.size() == 1) {
        const SketchEntity *e = entityIn(current, dimensionEntities[0]);
        if (!e)
            return std::nullopt;
        if (e->kind == EntityKind::Line) {
            c.refs = {e->a, e->b};
        } else {
            c.kind = e->kind == EntityKind::Circle ? ConstraintKind::Diameter : ConstraintKind::Radius;
            c.refs = {e->id};
        }
        return c;
    }
    return std::nullopt;
}

double SketchController::measuredDimension() const
{
    const auto c = dimensionConstraint("0");
    if (!c)
        return 0;
    auto at = [&](int id) {
        return pointPosition(current, id);
    };
    switch (c->kind) {
    case ConstraintKind::HorizontalDistance:
        return at(c->refs[1]).x() - at(c->refs[0]).x();
    case ConstraintKind::VerticalDistance:
        return at(c->refs[1]).y() - at(c->refs[0]).y();
    case ConstraintKind::Distance: {
        const QPointF d = at(c->refs[1]) - at(c->refs[0]);
        return std::hypot(d.x(), d.y());
    }
    case ConstraintKind::Radius:
    case ConstraintKind::Diameter: {
        const SketchEntity *e = entityIn(current, c->refs[0]);
        const double r = e ? e->radius : 0;
        return c->kind == ConstraintKind::Diameter ? 2 * r : r;
    }
    case ConstraintKind::Angle: {
        const SketchEntity *a = entityIn(current, c->refs[0]);
        const SketchEntity *b = entityIn(current, c->refs[1]);
        if (!a || !b)
            return 0;
        const QPointF u = at(a->b) - at(a->a);
        const QPointF v = at(b->b) - at(b->a);
        return std::atan2(u.x() * v.y() - u.y() * v.x(), u.x() * v.x() + u.y() * v.y()) * 180 / M_PI;
    }
    default:
        return 0;
    }
}

bool SketchController::commitDimension(bool driven)
{
    QString expression;
    QString why;
    NewParameters added;
    double value = 0;
    const auto text = lockedText(SketchInputKind::Value);
    if (text) {
        if (!parseValue(*text, &expression, &added, &value, &why)) {
            shown.message = why;
            return false;
        }
    } else {
        expression = QString::number(measuredDimension(), 'g', 12);
    }
    auto c = dimensionConstraint(expression);
    if (!c)
        return false;
    c->driven = driven;
    Sketch after = current;
    after.constraints.append(*c);
    if (!solveAndCommit(after, driven ? "Driven dimension" : "Dimension", 0, added, !driven, &why)) {
        refusedDimension = c;
        refusedParameters = added;
        shown.message = why;
        return false;
    }
    endGesture();
    return true;
}

bool SketchController::makeDriven()
{
    if (!refusedDimension)
        return false;
    SketchConstraint c = *refusedDimension;
    c.driven = true;
    Sketch after = current;
    after.constraints.append(c);
    QString why;
    if (!solveAndCommit(after, "Driven dimension", 0, refusedParameters, false, &why)) {
        shown.message = why;
        return false;
    }
    endGesture();
    rebuildView();
    return true;
}
}
```

- [ ] **Step 4: Build; run `sketchController`.** Expected: all `PASS`.
- [ ] **Step 5: Commit**

```bash
git add gui/fluid/sketchdimension.cpp gui/tests/test_sketchcontroller.cpp
git commit -m "Sketch dimension tool with driven dimensions"
```

**Done when:** `sketchController` passes.

### Task 17: [R2] Select tool: pick, window, delete, constraints, drag

**Tier:** A. **Depends on:** Task 14 (Task 15 for the rectangle in the test).

**Read first (only these):** `gui/fluid/sketchcontroller.h`; `gui/fluid/sketchcontroller.cpp` (`solveAndCommit`, `move`/`press`/`release`); `gui/fluid/sketchpick.cpp` (`pickAt`); `gui/fluid/sketch.h` (`constraintRefIsPoint`); `gui/fluid/sketchsolver.h` (`solveDrag`).

**Rules:**
- **Drag:** a drag starts only after the cursor moves more than 3 px (`3 / ppu` units) from the press, and only on a free point (in `status().freePoints`) or the free endpoint nearest the press on a picked entity. A drag is one merge key. Dragging a fully constrained point says "Fully constrained" and changes nothing.
- **Window:** left-to-right selects entities whose samples are all inside; right-to-left selects entities with any sample inside.
- **Additive:** Shift or Ctrl adds or toggles.
- **Delete:** removes the selection, the constraints that reference removed items, and the points only the removed entities used. Point 0 (the origin) always stays.

**Files:** Replace `gui/fluid/sketchselect.cpp`; extend the test.

- [ ] **Step 1: Failing tests**

```cpp
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({0, 0});
        h.click({10, 6});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.click({20, 0});
        h.click({24, 9});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.controller.setTool(SketchTool::Select);
        h.click({5, 3});
        h.click({22, 4.5}, Qt::ShiftModifier);
        u.check(h.controller.view().selection.entities.size() == 2, "Shift-click adds to the selection");
        u.check(h.controller.applyConstraint(ConstraintKind::Perpendicular), "constraint from the selection");
        QVector<QPointF> d;
        for (const auto &e : h.latest.entities)
            d << pointPosition(h.latest, e.b) - pointPosition(h.latest, e.a);
        u.near(d[0].x() * d[1].x() + d[0].y() * d[1].y(), 0, 1e-9, "lines are perpendicular after solving");
        h.controller.key(Qt::Key_Delete, Qt::NoModifier);
        u.check(h.latest.entities.isEmpty(), "Delete removes the selected lines");
        bool dangling = false;
        for (const auto &c : h.latest.constraints)
            dangling |= c.kind == ConstraintKind::Perpendicular;
        u.check(!dangling && h.latest.points.size() == 1, "their constraints and points go too; the origin stays");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Line);
        h.click({0, 0});
        h.click({10, 6});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.click({20, 0});
        h.click({24, 9});
        h.controller.key(Qt::Key_Escape, Qt::NoModifier);
        h.controller.setTool(SketchTool::Select);
        h.controller.move({-1, -1}, Qt::NoModifier);
        h.controller.press({-1, -1}, Qt::NoModifier);
        h.controller.move({12, 7}, Qt::NoModifier);
        h.controller.release({12, 7}, Qt::NoModifier);
        u.check(h.controller.view().selection.entities == QVector<int>({0}), "a left-to-right window selects what is fully inside");
        h.controller.press({23, 1}, Qt::NoModifier);
        h.controller.move({5, 5}, Qt::NoModifier);
        h.controller.release({5, 5}, Qt::NoModifier);
        u.check(h.controller.view().selection.entities.size() == 2, "a right-to-left window selects what it crosses");
    }
    {
        Harness h;
        h.controller.setTool(SketchTool::Rectangle);
        h.click({0, 0});
        h.controller.move({4, 3}, Qt::NoModifier);
        h.controller.setInput(0, "4");
        h.controller.key(Qt::Key_Return, Qt::NoModifier);
        const int commits = int(h.keys.size());
        h.controller.setTool(SketchTool::Select);
        h.controller.press({4, 3}, Qt::NoModifier);
        h.controller.move({4, 4}, Qt::NoModifier);
        h.controller.move({4, 5}, Qt::NoModifier);
        h.controller.release({4, 5}, Qt::NoModifier);
        bool moved = false;
        for (const auto &p : h.latest.points)
            moved |= std::fabs(p.x - 4) < 1e-9 && std::fabs(p.y - 5) < 1e-9;
        u.check(moved, "dragging a free corner changes the free height");
        bool merged = h.keys.size() > commits;
        for (int i = commits; i < h.keys.size(); ++i)
            merged &= h.keys[i] == h.keys[commits] && h.keys[i] != 0;
        u.check(merged, "one drag is one Undo entry");
        const int afterDrag = int(h.keys.size());
        h.controller.press({0, 0}, Qt::NoModifier);
        h.controller.move({2, 2}, Qt::NoModifier);
        h.controller.release({2, 2}, Qt::NoModifier);
        u.check(h.keys.size() == afterDrag, "dragging the fixed origin commits nothing");
    }
```

- [ ] **Step 2: Build; run; expect FAIL.**
- [ ] **Step 3: Implement**

```cpp
// gui/fluid/sketchselect.cpp
#include "sketchcontroller.h"
#include <QSet>
#include <cmath>

namespace Fluid {
namespace {
QVector<QPointF> samplesOf(const Sketch &s, const SketchEntity &e)
{
    QVector<QPointF> out;
    if (e.kind == EntityKind::Line) {
        const QPointF a = pointPosition(s, e.a);
        const QPointF b = pointPosition(s, e.b);
        for (int i = 0; i <= 32; ++i)
            out << a + (b - a) * (i / 32.0);
        return out;
    }
    const QPointF c = pointPosition(s, e.centre);
    double start = 0;
    double sweep = 2 * M_PI;
    if (e.kind == EntityKind::Arc) {
        const QPointF a = pointPosition(s, e.a) - c;
        const QPointF b = pointPosition(s, e.b) - c;
        start = std::atan2(a.y(), a.x());
        sweep = std::atan2(b.y(), b.x()) - start;
        if (sweep <= 0)
            sweep += 2 * M_PI;
    }
    for (int i = 0; i <= 64; ++i) {
        const double t = start + sweep * i / 64;
        out << c + QPointF(std::cos(t), std::sin(t)) * e.radius;
    }
    return out;
}
}

void SketchController::selectPress(QPointF p)
{
    dragCandidate = -1;
    const Pick pick = pickAt(p);
    int point = pick.point;
    if (point < 0 && pick.entity >= 0) {
        for (const auto &e : current.entities) {
            if (e.id != pick.entity)
                continue;
            double best = INFINITY;
            for (int id : {e.a, e.b, e.centre}) {
                if (id < 0 || !lastSolve.freePoints.contains(id))
                    continue;
                const QPointF q = pointPosition(current, id);
                const double d = std::hypot(q.x() - p.x(), q.y() - p.y());
                if (d < best) {
                    best = d;
                    point = id;
                }
            }
        }
    }
    if (point >= 0 && lastSolve.freePoints.contains(point))
        dragCandidate = point;
    else if (pick.point >= 0)
        dragCandidate = -2;
}

void SketchController::selectMove(QPointF p)
{
    hoverSnap = Snap{};
    hoverSnap.point = p;
    if (!pressAt)
        return;
    const double moved = std::hypot(p.x() - pressAt->x(), p.y() - pressAt->y());
    if (dragPoint < 0 && moved <= 3 / ppu)
        return;
    if (dragPoint >= 0 || dragCandidate >= 0) {
        if (dragPoint < 0) {
            dragPoint = dragCandidate;
            dragKey = nextKey++;
        }
        Sketch after = current;
        const SolveResult result = solveDrag(after, evaluatorFor({}), dragPoint, p);
        if (result.status == SketchStatus::Conflicting)
            return;
        current = after;
        lastSolve = result;
        commit(current, "Drag", dragKey, {});
        return;
    }
    if (dragCandidate == -2) {
        shown.message = "Fully constrained";
        return;
    }
    shown.window = QRectF(*pressAt, p).normalized();
    shown.crossing = p.x() < pressAt->x();
}

void SketchController::selectRelease(QPointF p)
{
    if (dragPoint >= 0) {
        dragPoint = -1;
        dragCandidate = -1;
        dragKey = 0;
        return;
    }
    const bool additive = modifiers & (Qt::ShiftModifier | Qt::ControlModifier);
    SketchSelection &selection = shown.selection;
    if (shown.window) {
        const QRectF box = *shown.window;
        const bool crossing = shown.crossing;
        if (!additive)
            selection = {};
        for (const auto &e : current.entities) {
            const QVector<QPointF> samples = samplesOf(current, e);
            bool all = true;
            bool any = false;
            for (const QPointF &q : samples) {
                const bool inside = box.contains(q);
                all &= inside;
                any |= inside;
            }
            if ((crossing ? any : all) && !selection.entities.contains(e.id))
                selection.entities << e.id;
        }
        for (const auto &q : current.points)
            if (box.contains(QPointF(q.x, q.y)) && !selection.points.contains(q.id))
                selection.points << q.id;
        shown.window.reset();
        dragCandidate = -1;
        return;
    }
    dragCandidate = -1;
    const Pick pick = pickAt(p);
    auto toggle = [](QVector<int> &list, int id) {
        if (list.contains(id))
            list.removeAll(id);
        else
            list << id;
    };
    if (!additive)
        selection = {};
    if (pick.point >= 0)
        toggle(selection.points, pick.point);
    else if (pick.constraint >= 0)
        toggle(selection.constraints, pick.constraint);
    else if (pick.entity >= 0)
        toggle(selection.entities, pick.entity);
}

bool SketchController::applyConstraint(ConstraintKind kind)
{
    QString why;
    const auto made = constraintsForSelection(current, kind, shown.selection, nextConstraintId(current), &why);
    if (made.isEmpty()) {
        shown.message = why;
        rebuildView();
        return false;
    }
    Sketch after = current;
    after.constraints += made;
    const bool ok = solveAndCommit(after, "Constraint", 0, {}, false, &why);
    if (!ok)
        shown.message = why;
    rebuildView();
    return ok;
}

bool SketchController::deleteSelection()
{
    const SketchSelection selection = shown.selection;
    if (selection.isEmpty())
        return false;
    Sketch after = current;
    QSet<int> points(selection.points.begin(), selection.points.end());
    points.remove(0);
    QSet<int> entities(selection.entities.begin(), selection.entities.end());
    for (const auto &e : after.entities)
        if (points.contains(e.a) || points.contains(e.b) || points.contains(e.centre))
            entities.insert(e.id);
    QSet<int> orphans;
    for (const auto &e : after.entities)
        if (entities.contains(e.id))
            orphans << e.a << e.b << e.centre;
    after.entities.removeIf([&](const SketchEntity &e) {
        return entities.contains(e.id);
    });
    QSet<int> stillUsed = {0};
    for (const auto &e : after.entities)
        stillUsed << e.a << e.b << e.centre;
    for (int id : orphans)
        if (id >= 0 && !stillUsed.contains(id))
            points.insert(id);
    const QSet<int> constraints(selection.constraints.begin(), selection.constraints.end());
    after.constraints.removeIf([&](const SketchConstraint &c) {
        if (constraints.contains(c.id))
            return true;
        for (int j = 0; j < c.refs.size(); ++j)
            if (constraintRefIsPoint(c.kind, j) ? points.contains(c.refs[j]) : entities.contains(c.refs[j]))
                return true;
        return false;
    });
    after.points.removeIf([&](const SketchPoint &p) {
        return points.contains(p.id);
    });
    shown.selection = {};
    QString why;
    const bool ok = solveAndCommit(after, "Delete", 0, {}, false, &why);
    if (!ok)
        shown.message = why;
    return ok;
}

bool SketchController::toggleConstruction()
{
    if (shown.selection.entities.isEmpty()) {
        construction = !construction;
        rebuildView();
        return true;
    }
    Sketch after = current;
    for (auto &e : after.entities)
        if (shown.selection.entities.contains(e.id))
            e.construction = !e.construction;
    QString why;
    const bool ok = solveAndCommit(after, "Construction", 0, {}, false, &why);
    rebuildView();
    return ok;
}
}
```

- [ ] **Step 4: Build; run `sketchController`.** Expected: all `PASS`.
- [ ] **Step 5: Commit**

```bash
git add gui/fluid/sketchselect.cpp gui/tests/test_sketchcontroller.cpp
git commit -m "Sketch selection, window select, delete, constraints and drag"
```

**Done when:** `sketchController` passes.

### Task 18: [R2] Glyphs, dimension views and hints

**Tier:** A. **Depends on:** Task 14 (Tasks 15 and 16 for the tests).

**Read first (only these):** `gui/fluid/sketchcontroller.h`; `gui/fluid/sketchpick.cpp`; `gui/fluid/sketch.h`.

**Rules:**
- **Glyphs:** every non-driven constraint except dimensions gets a glyph. Dimension kinds are Distance, HorizontalDistance, VerticalDistance, Radius, Diameter and Angle. Exception: HorizontalDistance or VerticalDistance with expression `"0"` is an alignment and gets the Vertical or Horizontal glyph.
- **Glyph anchors:**
  - point constraints: the point + `(10, -10) / ppu`, plus `16 / ppu` along x per earlier glyph on that point;
  - entity constraints: the entity anchor + normal × `14 / ppu` + tangent × `16 / ppu` per earlier glyph on that entity;
  - entity anchors: line midpoint (normal is the left normal); circle top point (normal `(0, 1)`); arc mid-angle point (radial normal).
- **Dimension text:** the expression, plus ` = <value>` when the expression is not a plain number (`'g', 6`). Driven dimensions show `(<measured>)`.
- **Dimension label default:** the midpoint of the measured segment + normal × `24 / ppu`; for Radius/Diameter, `centre + (r + 24 / ppu, 0)`.
- **Hints:**
  - Line: "Click to place end point · Tab: type length / angle · Shift: suspend snaps · Esc: end chain"
  - Rectangle: "Click the opposite corner · Tab: type width / height · Esc: cancel"
  - Circle: "Click to set the radius · Tab: type the diameter · Esc: cancel"
  - Arc: "Click centre, start, then end (counterclockwise) · Esc: cancel"
  - Dimension: "Pick points, a line, two lines, a circle or an arc, then click to place the value"
  - Select: "Click to select · Shift adds · drag a window · drag free geometry · Delete removes"

**Files:** Replace `gui/fluid/sketchannotate.cpp`; extend the test.

- [ ] **Step 1: Failing tests**

```cpp
    {
        Harness h;
        h.design.parameters.append({Authoring::newAuthorId(), "w", "40", false});
        h.controller.setTool(SketchTool::Rectangle);
        h.click({0, 0});
        h.controller.move({40, 20}, Qt::NoModifier);
        h.controller.setInput(0, "w");
        h.controller.setInput(1, "20");
        h.controller.key(Qt::Key_Return, Qt::NoModifier);
        const auto &view = h.controller.view();
        u.check(view.glyphs.size() == 5, "four H/V glyphs and the origin's Fixed glyph");
        u.check(view.dimensions.size() == 2, "two dimension views");
        QStringList texts;
        for (const auto &d : view.dimensions)
            texts << d.text;
        u.check(texts.contains("w = 40") && texts.contains("20"), "dimension text shows parameter values");
        bool bottom = false;
        for (const auto &g : view.glyphs)
            bottom |= g.kind == ConstraintKind::Horizontal && std::fabs(g.anchor.x() - 20) < 1e-9 && std::fabs(g.anchor.y() - 1.4) < 1e-9;
        u.check(bottom, "the bottom line's glyph sits 14 px above its midpoint");
        h.controller.setTool(SketchTool::Select);
        QPointF anchor;
        int id = -1;
        for (const auto &g : view.glyphs)
            if (g.kind == ConstraintKind::Vertical) {
                anchor = g.anchor;
                id = g.constraintId;
            }
        h.click(anchor);
        u.check(h.controller.view().selection.constraints == QVector<int>({id}), "clicking a glyph selects its constraint");
        h.controller.key(Qt::Key_Delete, Qt::NoModifier);
        bool gone = true;
        for (const auto &c : h.latest.constraints)
            gone &= c.id != id;
        u.check(gone, "Delete removes the selected constraint");
        h.controller.setTool(SketchTool::Line);
        u.check(h.controller.view().hint.contains("Esc"), "Line hint names Esc");
    }
```

- [ ] **Step 2: Build; run; expect FAIL.**
- [ ] **Step 3: Implement**

```cpp
// gui/fluid/sketchannotate.cpp
#include "sketchcontroller.h"
#include <QHash>
#include <cmath>

namespace Fluid {
namespace {
bool isDimension(const SketchConstraint &c)
{
    switch (c.kind) {
    case ConstraintKind::HorizontalDistance:
    case ConstraintKind::VerticalDistance:
        return c.expression.trimmed() != "0";
    case ConstraintKind::Distance:
    case ConstraintKind::Radius:
    case ConstraintKind::Diameter:
    case ConstraintKind::Angle:
        return true;
    default:
        return false;
    }
}

ConstraintKind glyphKind(const SketchConstraint &c)
{
    if (c.kind == ConstraintKind::VerticalDistance)
        return ConstraintKind::Horizontal;
    if (c.kind == ConstraintKind::HorizontalDistance)
        return ConstraintKind::Vertical;
    return c.kind;
}

struct Frame {
    QPointF anchor;
    QPointF tangent;
    QPointF normal;
};

Frame frameOf(const Sketch &s, int entityId)
{
    Frame f{QPointF(), QPointF(1, 0), QPointF(0, 1)};
    for (const auto &e : s.entities) {
        if (e.id != entityId)
            continue;
        if (e.kind == EntityKind::Line) {
            const QPointF a = pointPosition(s, e.a);
            const QPointF b = pointPosition(s, e.b);
            const QPointF d = b - a;
            const double l = std::hypot(d.x(), d.y());
            f.anchor = (a + b) / 2;
            if (l > 0) {
                f.tangent = d / l;
                f.normal = QPointF(-f.tangent.y(), f.tangent.x());
            }
        } else if (e.kind == EntityKind::Circle) {
            f.anchor = pointPosition(s, e.centre) + QPointF(0, e.radius);
        } else {
            const QPointF c = pointPosition(s, e.centre);
            const QPointF a = pointPosition(s, e.a) - c;
            const QPointF b = pointPosition(s, e.b) - c;
            const double start = std::atan2(a.y(), a.x());
            double sweep = std::atan2(b.y(), b.x()) - start;
            if (sweep <= 0)
                sweep += 2 * M_PI;
            const double mid = start + sweep / 2;
            f.normal = QPointF(std::cos(mid), std::sin(mid));
            f.tangent = QPointF(-f.normal.y(), f.normal.x());
            f.anchor = c + f.normal * e.radius;
        }
    }
    return f;
}
}

void SketchController::annotate()
{
    shown.glyphs.clear();
    shown.dimensions.clear();
    QHash<int, int> stacked;
    const Evaluator evaluator = evaluatorFor({});
    for (const auto &c : current.constraints) {
        if (c.refs.isEmpty())
            continue;
        if (isDimension(c)) {
            SketchDimensionView view;
            view.constraintId = c.id;
            view.driven = c.driven;
            if (c.kind == ConstraintKind::Radius || c.kind == ConstraintKind::Diameter) {
                for (const auto &e : current.entities)
                    if (e.id == c.refs[0]) {
                        view.from = pointPosition(current, e.centre);
                        view.to = view.from + QPointF(e.radius, 0);
                        view.label = c.label.value_or(view.from + QPointF(e.radius + 24 / ppu, 0));
                    }
            } else if (c.kind == ConstraintKind::Angle) {
                view.from = frameOf(current, c.refs[0]).anchor;
                view.to = frameOf(current, c.refs[1]).anchor;
                view.label = c.label.value_or((view.from + view.to) / 2);
            } else {
                view.from = pointPosition(current, c.refs[0]);
                view.to = pointPosition(current, c.refs[1]);
                const QPointF d = view.to - view.from;
                const double l = std::hypot(d.x(), d.y());
                const QPointF n = l > 0 ? QPointF(-d.y() / l, d.x() / l) : QPointF(0, 1);
                view.label = c.label.value_or((view.from + view.to) / 2 + n * (24 / ppu));
            }
            bool plain = false;
            c.expression.toDouble(&plain);
            QString why;
            const auto value = evaluator.value(c.expression, &why);
            view.text = plain || !value ? c.expression : c.expression + " = " + QString::number(*value, 'g', 6);
            if (c.driven)
                view.text = "(" + c.expression + ")";
            shown.dimensions << view;
            continue;
        }
        if (c.driven)
            continue;
        const bool pointFirst = constraintRefIsPoint(c.kind, 0);
        const int key = pointFirst ? -1 - c.refs[0] : c.refs[0];
        int &slot = stacked[key];
        const int n = slot++;
        QPointF anchor;
        if (pointFirst) {
            anchor = pointPosition(current, c.refs[0]) + QPointF(10, -10) / ppu + QPointF(16 * n / ppu, 0);
        } else {
            const Frame f = frameOf(current, c.refs[0]);
            anchor = f.anchor + f.normal * (14 / ppu) + f.tangent * (16 * n / ppu);
        }
        shown.glyphs << SketchGlyph{c.id, glyphKind(c), anchor};
    }
    switch (active) {
    case SketchTool::Line:
        shown.hint = "Click to place end point · Tab: type length / angle · Shift: suspend snaps · Esc: end chain";
        break;
    case SketchTool::Rectangle:
        shown.hint = "Click the opposite corner · Tab: type width / height · Esc: cancel";
        break;
    case SketchTool::Circle:
        shown.hint = "Click to set the radius · Tab: type the diameter · Esc: cancel";
        break;
    case SketchTool::Arc:
        shown.hint = "Click centre, start, then end (counterclockwise) · Esc: cancel";
        break;
    case SketchTool::Dimension:
        shown.hint = "Pick points, a line, two lines, a circle or an arc, then click to place the value";
        break;
    case SketchTool::Select:
        shown.hint = "Click to select · Shift adds · drag a window · drag free geometry · Delete removes";
        break;
    }
}
}
```

`frameOf` gives the bottom line (0,0)-(40,0) a left normal of `(0, 1)`, so its glyph sits at y = 1.4 when `ppu` is 10, as the test expects.

- [ ] **Step 4: Build; run `sketchController`.** Expected: all `PASS`.
- [ ] **Step 5: Commit**

```bash
git add gui/fluid/sketchannotate.cpp gui/tests/test_sketchcontroller.cpp
git commit -m "Sketch glyphs, dimension views and tool hints"
```

**Done when:** `sketchController` passes.

### Task 19: [R2] Viewport routing and sketch drawing

**Tier:** C. **Depends on:** Tasks 15-18.

**Read first (only these):**
- `gui/viewport.h` lines 40-60 and 185-245.
- `gui/viewport.cpp` lines 630-645 and 715-810 (mouse handlers), plus the `keyPressEvent` function (`grep -n "keyPressEvent" gui/viewport.cpp`).
- `gui/viewportsketch.cpp` (whole, 28 lines).
- `gui/fluid/sketchcontroller.h`.
- `gui/theme.h`.

**Rules:**
- The left button and its modifiers go to the controller while sketching; the middle and right buttons still go to navigation (orbit and pan keep working).
- A right click with no drag requests the context menu.
- Never draw element IDs.
- Colours:
  - fully constrained `#f2f4f8` (`#141413` in the light theme);
  - free `#5aa9ff`;
  - conflict `#ff6b6b`;
  - construction dashed `#f0a24a`;
  - pending `#8cc4ff`;
  - snap glyph `#3ecf8e`;
  - glyph boxes `#2a3344` fill with a `#4a5874` border.

**Files:** Modify `gui/viewport.h`, `gui/viewport.cpp`, `gui/viewportsketch.cpp`.

**Produces:**
- On `Viewport`: `Fluid::SketchController *sketchController = nullptr;` (owned by Shell), `std::function<void()> sketchChanged;`, `std::function<void(QPoint globalPos)> sketchContextMenu;`, `double sketchPixelsPerUnit() const;`.
- Remove the members `sketchOverlay`, `sketchResult` and `sketchClicked`. Keep `sketchFrame`, `sketchUnit`, `sketchPixel` and `sketchCoordinate`.

- [ ] **Step 1: Route the events.** At the top of `mousePressEvent`, after `clearHover(); setFocus(); ...`:

```cpp
    if (sketchController && event->button() == Qt::LeftButton) {
        const QPointF p = sketchCoordinate(event->position());
        if (std::isfinite(p.x()) && std::isfinite(p.y())) {
            sketchController->press(p, event->modifiers());
            if (sketchChanged)
                sketchChanged();
        }
        update();
        return;
    }
```

Do the same in `mouseReleaseEvent` (left button calls `release`). A right-button release with `!dragged` calls `sketchContextMenu(event->globalPosition().toPoint())`. In `mouseMoveEvent`, while sketching and when no button other than the left is held, call `sketchController->move(p, event->modifiers())`. When the middle or right button is held, keep calling `navigation.move(event)`. Replace every remaining `sketchOverlay` test with `sketchController`. In `keyPressEvent`, while sketching, call `sketchController->key(event->key(), event->modifiers())` first; when it returns `true`, accept the event, `update()`, call `sketchChanged()` and return.

`sketchPixelsPerUnit()` returns `QLineF(sketchPixel({0, 0}), sketchPixel({1, 0})).length()`. Push it to the controller (`setPixelsPerUnit`) at the start of `paintSketch` when it changed by more than 0.1 percent, and after every camera change.

- [ ] **Step 2: Draw.** Rewrite `paintSketch(QPainter &)` to draw, in logical pixels, in this order:
  1. **Adaptive grid:** minor lines every `adaptiveGridStep(ppu)` units at white alpha 12, every tenth line at alpha 26. The first sketch axis is red `#ff5d5d` at alpha 115; the second is the triad colour of the plane's second world axis.
  2. **Profiles:** closed loops from `Fluid::profiles(sketch, &errors)`, filled with the theme accent at alpha 20.
  3. **Entities** (lines, and arcs or circles via `profilePoint` sampling at 96 segments), coloured by status:
     - a point in `status().freePoints` makes its entities free;
     - a constraint id in `status().conflicting` makes its referenced entities conflict;
     - construction entities are dashed;
     - the hovered entity is 1.5x width; selected entities use the accent at 2.5 px.
  4. **Points:** 4 px circles, filled when free; point 0 drawn as the `ev-origin` icon at 16 px.
  5. **Pending geometry** (`view().pendingLines` and `pendingCurves`).
  6. **Dimensions:** extension lines, a dimension line with arrows, and a label box with `view().dimensions[i].text`. Driven dimensions use alpha 150.
  7. **Glyphs:** 16 px rounded boxes holding the 12 px `ev-c-*` icon for the glyph kind (Horizontal and Vertical both use `ev-c-horizontal`, Vertical rotated 90 degrees); the hovered one gets an accent border.
  8. **Snap glyph at `view().snap.point`:** square (endpoint), circle (centre), triangle (midpoint), X (intersection), T (tangent), hourglass (on-curve), none for grid. Draw `snapName(kind)` 12 px to its right.
  9. **Inferred glyphs** beside the cursor, with a dashed accent border.
  10. **Selection window:** a solid accent outline for left-to-right, dashed for right-to-left, accent fill at alpha 16.
- [ ] **Step 3: Build.** Then run `evolver-gui-unit.exe sketchController` (it must still pass).
- [ ] **Step 4: Commit**

```bash
git add gui/viewport.h gui/viewport.cpp gui/viewportsketch.cpp
git commit -m "Viewport drives and draws the sketch controller"
```

**Done when:** builds. Real-window behaviour is verified by Task 22.

### Task 20: [R2] Shell wiring, plane chooser, SKETCH actions, old panel removed

**Tier:** B. **Depends on:** Task 19.

**Read first (only these):**
- `gui/fluid/sketchpanel.cpp` (whole, 112 lines; it is being replaced).
- `gui/fluid/designpanel.cpp` lines 65-70 (`fieldId`) and 364-366 (`design.sketch_*` routing).
- `gui/fluid/designworkspace.cpp`.
- `gui/actions.cpp` lines 2465-2475.
- `gui/shell.h` lines 100-115.
- `gui/ribbon.h`.

**Rules:**
- One Undo entry per controller commit, and merged commits by key.
- New sketches start with the origin point and its Fixed constraint.
- The controller is destroyed on Finish Sketch, on any workspace switch away from Design, and on New, Open or a template.
- **Leave `verify_fluidtemplates.cpp`'s `--author-fluid-templates` sketch helpers alone.** After this task they no longer find their old controls. R7 rewrites them, and the `fluid-templates` verify route does not use them.

**Files:**
- Delete `gui/fluid/sketchpanel.cpp`; move `runSketchAction` (rewritten) into `gui/fluid/designworkspace.cpp`.
- Modify `gui/actions.cpp`, `gui/shell.h`, `gui/fluid/designpanel.cpp`, `gui/CMakeLists.txt`.

**Produces:**
- Shell: `std::unique_ptr<Fluid::SketchController> sketchController;`, `bool newSketch(Fluid::SketchPlane plane, const QString &offset)`, `void editSketch(const Fluid::Id &)`, `void finishSketch()`.
- Remove these members: `sketchTool`, `sketchDimension`, `sketchPending`, `sketchRefs`, `sketchConstraintKind`, `sketchProfileIndex` (keep a plain `int sketchProfileIndex = 0;` only if Extrude/Revolve still read it), `sketchClick`, `renderSketchTools`, `renderSketchOverlay`.
- Action ids with ribbon placement on SKETCH:
  - `design.sketch_tool_dimension` (DIMENSION 0, `ev-dimension`);
  - `design.sketch_construction` (MODIFY 0, `ev-construction`);
  - `design.sketch_constraint_<kind>` in group CONSTRAINTS, in this order with these icons: horizontal `ev-c-horizontal`, coincident `ev-c-coincident`, tangent `ev-c-tangent`, equal `ev-c-equal`, parallel `ev-c-parallel`, perpendicular `ev-c-perpendicular`, fix `ev-c-fix`, midpoint `ev-c-midpoint`, concentric `ev-c-concentric`, collinear `ev-c-collinear`, symmetric `ev-c-symmetric`, on_curve `ev-c-on-curve` (it maps to Coincident with a point and a curve).

- [ ] **Step 1: Create the controller**

```cpp
void Shell::editSketch(const Fluid::Id &id)
{
    const Fluid::Sketch *found = nullptr;
    for (const auto &s : design.sketches)
        if (s.id == id)
            found = &s;
    if (!found)
        return;
    sketchEditing = id;
    auto evaluatorFor = [this](const Fluid::NewParameters &extra) {
        Fluid::FluidDesign d = design;
        for (const auto &p : extra)
            d.parameters.append({Authoring::newAuthorId(), p.first, p.second, false});
        return Fluid::Evaluator(d);
    };
    auto commit = [this, id](const Fluid::Sketch &after, const QString &what, int key, const Fluid::NewParameters &extra) {
        Fluid::FluidDesign d = design;
        for (const auto &p : extra)
            d.parameters.append({Authoring::newAuthorId(), p.first, p.second, false});
        for (auto &s : d.sketches)
            if (s.id == id)
                s = after;
        applyDesignEdit(d, what, key == 0 ? -1 : fieldId(id, "sketch-gesture-" + QString::number(key)));
    };
    sketchController = std::make_unique<Fluid::SketchController>(*found, evaluatorFor, commit);
    viewport->sketchController = sketchController.get();
    QString why;
    viewport->sketchFrame = Fluid::sketchPlaneFrame(design, *found, &why).value_or(Fluid::PlaneFrame{});
    viewport->sketchUnit = Fluid::toSI(Fluid::Quantity::Length, design.units.length, 1);
    const double normal[] = {viewport->sketchFrame.n.x, viewport->sketchFrame.n.y, viewport->sketchFrame.n.z};
    viewport->standardView(normal);
    ribbon->setContextualVisible("SKETCH", true);
    viewport->update();
}
```

Move `fieldId` from `designpanel.cpp` to `designworkspace.cpp` and declare it in `shell.h` as `int fieldId(const QString &id, const QString &field);`. On `designUndo.indexChanged`, while `sketchController` exists, call `sketchController->reset(<the sketch with sketchEditing's id>)`.

- [ ] **Step 2: `newSketch(plane, offset)`.** It creates a `Fluid::Sketch` with a new id, the name `"Sketch " + QString::number(n)`, the plane and offset (for `SketchPlane::Face` it uses `designMovingFace`, as today), `points = {{0, 0, 0}}`, and `constraints = {{0, Fluid::ConstraintKind::Fixed, {0}, "0,0"}}`. It applies one Design edit "New sketch", then calls `editSketch(id)`. On an empty design, keep today's camera scale step: copy it from `sketchpanel.cpp` lines 60-62.
- [ ] **Step 3: Plane chooser.** `design.sketch_new` shows a small panel over the viewport's top-right corner (object name `sketchPlaneChooser`, a sibling of the viewport in `viewportCentre`, raised). It holds buttons `sketchPlaneXY`, `sketchPlaneXZ`, `sketchPlaneYZ` and `sketchPlaneFace` ("Pick a planar face", enabled when `designMovingFace.hit`), a `QLineEdit` `sketchPlaneOffset` (default `0`), and Cancel. A plane button calls `newSketch(...)` and hides the panel. `design.sketch_edit` calls `editSketch(designSelection)` when the selection is a sketch.
- [ ] **Step 4: Finish and teardown.** `finishSketch()` resets `sketchController`, sets `viewport->sketchController = nullptr`, clears `sketchEditing`, calls `ribbon->setContextualVisible("SKETCH", false)` and `renderDesign()`. Call it from `design.sketch_finish`, from `setDesignMode(false)`, and from `design.new`, `openDesign` and `newDesignFromTemplate`.
- [ ] **Step 5: Tool and constraint actions.** In `runDesignAction`, route:
  - `design.sketch_tool_<select|line|rectangle|circle|arc|dimension>` to `sketchController->setTool(...)`;
  - `design.sketch_construction` to `toggleConstruction()`;
  - `design.sketch_constraint_<kind>` to `applyConstraint(kind)`;
  - `design.sketch_delete_constraint` to `key(Qt::Key_Delete)`.

  After each, call `viewport->update()` and `renderDesign()`. Keep the old ids `design.sketch_constraint` and `design.sketch_delete_constraint` registered for the coverage rows.
- [ ] **Step 6: Constraint buttons follow the selection.** Set `viewport->sketchChanged` to a lambda that, for each `design.sketch_constraint_<kind>`, calls `ribbon->setActionEnabled(id, constraintApplicable(sketch, kind, view.selection), <tooltip>)`. The tooltip is the title when enabled, else the `why` text from `constraintsForSelection`. The same lambda calls the Sketch Palette's `refresh()` (Task 21; until then guard with `if (sketchPalette)`).
- [ ] **Step 7: Remove the old panel.** Delete `sketchpanel.cpp` and the "Sketch tools" dock (and its `showDesignPanel` name). Route helpers that used it are rewritten in Task 22.
- [ ] **Step 8: Build; run the unit suites.** Expected: all pass.
- [ ] **Step 9: Commit**

```bash
git add -A gui/fluid gui/actions.cpp gui/shell.h gui/CMakeLists.txt
git commit -m "Sketch controller in the Shell, plane chooser and SKETCH ribbon actions"
```

**Done when:** builds; unit suites pass.

### Task 21: [R2] Sketch Palette, value boxes, context menu

**Tier:** C. **Depends on:** Task 20.

**Read first (only these):** `planning/fluid/mockups/Sketch.dc.html` (the palette markup near "SKETCH PALETTE" and the value boxes); `gui/fluid/sketchcontroller.h`; `gui/viewport.h` (sketch members); `gui/fluid/designworkspace.cpp` (`editSketch`, `finishSketch`).

**Rules:**
- Overlays are siblings of the viewport inside `viewportCentre`, raised above the Browser.
- No palette control changes the document, except Finish Sketch and the construction toggle, which use their actions.
- Value boxes commit only on Enter.

**Files:** Create `gui/fluid/sketchpalette.h`, `gui/fluid/sketchpalette.cpp`; modify `gui/fluid/designworkspace.cpp`, `gui/shell.h`, `gui/CMakeLists.txt`.

**Produces:** `class SketchPalette : public QWidget` with `SketchPalette(QWidget *viewportCentre, Shell *)`, `void refresh()` (rebuilds the value boxes and status from the controller's view), and the object names below. Shell member `SketchPalette *sketchPalette = nullptr;`.

- [ ] **Step 1: Palette panel** (`sketchPalette`, 240 px wide, top right below the view cube). Layout as in the mockup:
  - **OPTIONS:**
    - a Normal/Construction segmented control (`sketchLinetypeNormal`, `sketchLinetypeConstruction`) calling `setConstruction`;
    - "Look at sketch plane" (`sketchLookAt`), which calls `viewport->standardView` with the plane normal;
    - check boxes `sketchShowGrid`, `sketchSnap` (Snap: `SnapSettings::enabled`), `sketchShowProfile`, `sketchShowPoints`, `sketchShowDimensions`, `sketchShowConstraints`. These set viewport display flags read by `paintSketch`.
  - **SNAPS:** checkable buttons `sketchSnap_<endpoint|centre|midpoint|intersection|tangent|nearest|grid>` mapped to the `SnapSettings` fields.
  - **Finish Sketch** button (`sketchFinishButton`, green `#1f7a48` with white text) calling `design.sketch_finish`.
- [ ] **Step 2: Value boxes.**
  - For each `view().inputs[i]`, show a `QLineEdit` `sketchInput_<i>` at `viewport->sketchPixel(anchor)` (mapped to `viewportCentre`), in a monospace font with an accent border when focused. Locked boxes show their text in bold.
  - Tab from the viewport (key forwarded by `Viewport::keyPressEvent` when not handled by the controller) focuses `sketchInput_0`; Tab inside a box moves to the next box.
  - Enter calls `controller->setInput(i, text)`, then `controller->key(Qt::Key_Return, {})`, then returns focus to the viewport. Esc returns focus without committing.
  - When `view().offerDriven` is set, a small panel at the label offers "Make driven" (`sketchMakeDriven`, calling `makeDriven()`) and "Cancel".
- [ ] **Step 3: Hint bar and status chip.** The bottom-centre label `sketchHint` shows `view().hint`; while sketching it replaces the viewport HUD (hide `ViewportHud`). The bottom-left chip `sketchStatusChip` shows `sketchStatusName(status().status)` plus "· N DOF". It is blue when free, white when fully constrained, red when conflicting, and shows `view().message` when it is non-empty.
- [ ] **Step 4: Context menu.** `viewport->sketchContextMenu` opens a `QMenu` at the global point holding:
  - the tools (Line, Rectangle, Circle, Arc, Dimension);
  - a separator, then every `design.sketch_constraint_*` action whose button is enabled;
  - Toggle construction and Delete;
  - a separator, then Finish Sketch.

  Each entry triggers the same action id as its ribbon button.
- [ ] **Step 5: Lifecycle.** `editSketch` creates or shows the palette; `finishSketch` hides it.
- [ ] **Step 6: Build; run the unit suites.** Expected: pass.
- [ ] **Step 7: Commit**

```bash
git add gui/fluid/sketchpalette.h gui/fluid/sketchpalette.cpp gui/fluid/designworkspace.cpp gui/shell.h gui/CMakeLists.txt
git commit -m "Sketch Palette, on-canvas value boxes and sketch context menu"
```

**Done when:** builds; verified by Task 22.

### Task 22: [R2] Sketch route rewrite

**Tier:** B. **Depends on:** Task 21.

**Read first (only these):** `gui/verify_sketch.cpp` (whole, 89 lines); `gui/fluid/sketchcontroller.h`; `gui/verifycapture.h`; `gui/verify_designlayout.cpp` (the scale child-process code from Task 9).

**Rules:**
- Drive real input: `QTest::mouseMove`, `QTest::mouseClick` and `QTest::mousePress`/`mouseRelease` on `shell.viewport` at `shell.viewport->sketchPixel(point).toPoint()`, and `QTest::keyClick(s)` on the focused widget. Never set controller state directly, except to read `view()` and `status()`.
- Count the clicks and keys of each task and check the budget.
- Keep the existing physics checks (extruded drop, independent engine, CLI) unchanged in meaning.

**Files:** Modify `gui/verify_sketch.cpp`.

- [ ] **Step 1: Rewrite the route.** Checks, in order:
  1. **Rectangle 40 x 20 at the origin.** `shell.newSketch(XY, "0")`, press R, one click at the origin pixel, one mouse move, then Tab, `40`, Tab, `20`, Enter. Check: 4 lines; Fully constrained; the far corner (40, 20) within 1e-12; the budget (2 clicks or moves plus 5 keys plus the typed digits). Capture `rectangle`.
  2. **Circle diameter.** Add design parameter `r_tank = 40` with `shell.applyDesignEdit`. C, click (60, 10), click (65, 10); D, click on the circle, click to place, type `2*r_tank`, Enter. Check: a Diameter constraint with that expression and radius 40 within 1e-12.
  3. **Perpendicular.** Two free lines; click one, Shift-click the other, then press the `ribbon_design_sketch_constraint_perpendicular` button. Check: the dot product is below 1e-9.
  4. **Chain close.** A four-segment chain ending with one click on its start. Check: one closed profile more (`Fluid::profiles`), and one Undo entry for the chain (`designUndo.count()` rose by 1).
  5. **Snap visible.** Hover 5 px from an endpoint. Check `view().snap.kind == Endpoint`; capture `snap-hover`.
  6. **Inference.** Draw a line at 2 degrees. Check that a Horizontal constraint was created.
  7. **Workspace switch mid-draw.** Line, one click, then `workspaceMode` index 0. Check: no pending geometry, no new entity, no SKETCH tab, and no new Undo entry. Switch back to Design.
  8. **Delete referenced geometry.** Extrude the rectangle (`design.create_9` with the sketch selected), then edit the sketch and delete one rectangle line. Check: Generate reports a broken-profile diagnostic naming the feature (no crash), and the Browser still lists the feature.
  9. **Physics (unchanged).** Undo the delete, then extrude the rectangle as a liquid onto a plate (Place on face), Generate, Apply, then CG on and Solve. It must relax to `sphericalCap(V, 90).energy` within 0.5 percent; the independent engine and a fresh CLI must agree to 1e-12. Reuse the existing code for this part.
  10. **Scale 2.** Unless `EVOLVER_SKETCH_CHILD` is set, relaunch with `QT_SCALE_FACTOR=2` and `EVOLVER_SKETCH_CHILD=1` running only check 1 into `<dir>/scale-2`, and require exit 0.
  11. **Drag speed.** Build a 150-point chain programmatically (in one `applyDesignEdit`), then drag a free point 20 px with real mouse events. Log the time per `solveDrag` (time each `move`). When it exceeds 8 ms, require that Viewport switched to update-on-release (add `Viewport::setProperty("sketchDragDeferred", true)` in Task 19's move routing when one move took over 8 ms; implement that small rule here if Task 19 did not).
- [ ] **Step 2: Run** `regressions.ps1 ... -Routes sketch,design-layout`. Expected: zero `FAIL` in both.
- [ ] **Step 3: Commit**

```bash
git add gui/verify_sketch.cpp gui/viewport.cpp
git commit -m "Sketch route on real mouse and key input"
```

**Done when:** `sketch` and `design-layout` pass.

### Task 23: [R2] Checkpoint R2 (stop for user review)

**Tier:** B. **Depends on:** Tasks 11-22.

**Read first (only these):** `planning/fluid/validation/R1.txt`; `gui/user-guide.html` (find the Design chapter); `planning/gui/STATUS.md` lines 1-25.

**Files:** Create `planning/fluid/validation/R2.txt` and `R2-captures/`. Modify `gui/user-guide.html` (a Sketching section: tools, snaps, inference, dimensions, constraints by selection, Palette, keys), `gui/README.md` and `planning/gui/STATUS.md`.

- [ ] **Step 1:** Copy the `sketch` and `design-layout` captures (both scales) into `R2-captures/`.
- [ ] **Step 2:** Write `R2.txt` in R1's format, adding the measured interaction counts per task and the drag timing. End it with "User review: pending".
- [ ] **Step 3:** Update the user guide, README and STATUS ("Redesign: last completed R2, awaiting review").
- [ ] **Step 4: Commit**

```bash
git add planning/fluid/validation/R2.txt planning/fluid/validation/R2-captures gui/user-guide.html gui/README.md planning/gui/STATUS.md
git commit -m "R2 checkpoint: sketching on real input"
```

**Controller:** STOP after this task's review. Ask the user to approve `R2-captures/`, record the answer, and start Task 24 only after approval.

### Task 24: [R3] Datafile document: sections and ID offsets

**Tier:** A. **Depends on:** Task 23 approved.

**Read first (only these):** `fe/cube.fe` (whole); `gui/tests/unit.h`.

**Rules:**
- A section keyword line is a line whose only token (ignoring a `//` comment), case-insensitively, is `vertices`, `edges`, `faces`, `facets`, `bodies` or `read`. Nothing after `read` is a keyword.
- Keep line endings (CRLF or LF) exactly as found.
- **ID shifting:**
  - header: `constraint N` and `boundary N` declarations;
  - vertices: the first integer, plus the integers after `constraint`/`constraints` and after `boundary`;
  - edges: the id, the next two integers (vertex refs), and constraint/boundary lists;
  - faces: the id and the following signed integers (edge refs, sign kept) up to the first non-integer, then constraint/boundary lists;
  - bodies: the id and the following signed integers (face refs);
  - read: nothing.
- **Offsets:** the next multiple of 1000 above each largest user id per kind; 0 when the user has none of that kind.

**Files:** Create `gui/fluid/datafiledoc.h`, `gui/fluid/datafiledoc.cpp`, `gui/tests/test_datafiledoc.cpp`; CMake (both targets; test on the unit target).

- [ ] **Step 1: Header (complete; Task 25 implements the second half)**

```cpp
// gui/fluid/datafiledoc.h
#pragma once
#include "fluiddesign.h"
#include <optional>
namespace Fluid {
enum class Section { Header, Vertices, Edges, Faces, Bodies, Read };
struct SectionSpan {
    Section section = Section::Header;
    int begin = 0;            // byte offset of the keyword line (0 for Header)
    int end = 0;              // byte offset where the next section starts
    int keywordAt = -1;       // byte offset of the keyword line; -1 for Header
};
QVector<SectionSpan> sections(const QByteArray &text);
QByteArray sectionName(Section);
struct IdOffsets {
    qint64 vertex = 0;
    qint64 edge = 0;
    qint64 face = 0;
    qint64 body = 0;
    qint64 constraint = 0;
    qint64 boundary = 0;
};
IdOffsets offsetsFor(const QByteArray &userText);
QByteArray offsetIds(const QByteArray &generatedText, const IdOffsets &);
// Task 25:
QByteArray renameCollisions(const QByteArray &generatedText, const QByteArray &userText, QStringList *problems);
QByteArray designBlock(const FluidDesign &);
struct DesignFile {
    QByteArray userText;
    std::optional<FluidDesign> design;
    QStringList problems;
};
DesignFile readDesignFile(const QByteArray &fileText);
QByteArray writeDesignFile(const QByteArray &userText, const QByteArray &generatedText, const FluidDesign *, QStringList *problems);
struct LockedRange {
    int begin = 0;
    int end = 0;
    Section section = Section::Header;
};
QVector<LockedRange> generatedRanges(const QByteArray &fileText);
}
```

- [ ] **Step 2: Failing test**

```cpp
// gui/tests/test_datafiledoc.cpp
#include "unit.h"
#include "fluid/datafiledoc.h"
using namespace Fluid;

static const QByteArray user =
    "// a user datafile\n"
    "PARAMETER theta_wall = 30\n"
    "constraint 1\nformula: z = 0\n\n"
    "vertices\n1 0 0 0\n2 1 0 0 constraint 1\n\n"
    "edges\n1 1 2\n\n"
    "faces\n\n"
    "bodies\n\n"
    "read\nprint total_energy\n";

static const QByteArray generated =
    "// evolver-fluid-design abc sha256 0123\n"
    "PARAMETER theta_wall = 60\n"
    "constraint 1 nonnegative\nformula: z = 0\n"
    "vertices\n1 0 0 0 constraint 1\n2 1 0 0\n3 0 1 0\n"
    "edges\n1 1 2 constraint 1\n2 2 3\n3 3 1\n"
    "faces\n1 1 2 -3 tension 1\n"
    "bodies\n1 1 volume 0.5\n"
    "read\nfluid_solve := { g 10 }\n";

UNIT_SUITE(datafileDoc)
{
    const auto spans = sections(user);
    u.check(spans.size() == 6 && spans[0].section == Section::Header && spans[5].section == Section::Read, "six sections in order");
    u.check(spans[1].keywordAt == user.indexOf("vertices"), "vertices keyword offset");
    const QByteArray crlf = QByteArray(user).replace("\n", "\r\n").replace("faces", "FACETS");
    u.check(sections(crlf).size() == 6, "CRLF and upper-case FACETS are sections");
    u.check(sections("read\nvertices\n").size() == 2, "nothing after read is a keyword");

    const IdOffsets o = offsetsFor(user);
    u.check(o.vertex == 1000 && o.edge == 1000 && o.constraint == 1000 && o.face == 0 && o.body == 0, "offsets above the user's ids; 0 when none");

    const QByteArray shifted = offsetIds(generated, o);
    u.check(shifted.contains("constraint 1001 nonnegative"), "constraint declaration shifted");
    u.check(shifted.contains("\n1001 0 0 0 constraint 1001\n"), "vertex id and its constraint shifted; coordinates untouched");
    u.check(shifted.contains("\n1001 1001 1002 constraint 1001\n"), "edge id, vertex refs and constraint shifted");
    u.check(shifted.contains("\n1 1001 1002 -1003 tension 1\n"), "face edge refs shifted with signs kept; face id offset 0");
    u.check(shifted.contains("\n1 1 volume 0.5\n"), "body line unchanged with zero offsets");
    u.check(shifted.contains("fluid_solve := { g 10 }"), "read section unchanged");
    u.check(offsetIds(QByteArray(generated).replace("\n", "\r\n"), o).contains("\r\n1001 0 0 0 constraint 1001\r\n"), "CRLF kept");
}
```

- [ ] **Step 3: Build; expect link errors.**
- [ ] **Step 4: Implement the first half** in `datafiledoc.cpp`. The Task 25 functions are stubs here: `renameCollisions` returns its input, `designBlock` returns an empty array, `readDesignFile` returns `{fileText, {}, {}}`, `writeDesignFile` returns `userText`, and `generatedRanges` returns an empty vector.

```cpp
// gui/fluid/datafiledoc.cpp
#include "datafiledoc.h"
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cctype>
#include <functional>

namespace Fluid {
namespace {
struct Line {
    int begin = 0;
    int end = 0;          // after the line break
    int contentEnd = 0;   // before \r\n or \n
};

QVector<Line> linesOf(const QByteArray &text)
{
    QVector<Line> result;
    int begin = 0;
    while (begin < text.size()) {
        const int newline = text.indexOf('\n', begin);
        Line line;
        line.begin = begin;
        line.end = newline < 0 ? int(text.size()) : newline + 1;
        int content = newline < 0 ? int(text.size()) : newline;
        if (content > begin && text[content - 1] == '\r')
            --content;
        line.contentEnd = content;
        result << line;
        begin = line.end;
    }
    return result;
}

QByteArray contentOf(const QByteArray &text, const Line &line)
{
    return text.mid(line.begin, line.contentEnd - line.begin);
}

QByteArray withoutComment(const QByteArray &line)
{
    const int at = line.indexOf("//");
    return (at < 0 ? line : line.left(at)).trimmed();
}

std::optional<Section> keywordOf(const QByteArray &content)
{
    const QByteArray word = withoutComment(content).toLower();
    if (word == "vertices")
        return Section::Vertices;
    if (word == "edges")
        return Section::Edges;
    if (word == "faces" || word == "facets")
        return Section::Faces;
    if (word == "bodies")
        return Section::Bodies;
    if (word == "read")
        return Section::Read;
    return std::nullopt;
}

struct Token {
    int begin = 0;
    int end = 0;
    QByteArray text;
};

QVector<Token> tokensOf(const QByteArray &line)
{
    QVector<Token> result;
    const int comment = line.indexOf("//");
    const int limit = comment < 0 ? int(line.size()) : comment;
    int i = 0;
    while (i < limit) {
        while (i < limit && std::isspace(uchar(line[i])))
            ++i;
        if (i >= limit)
            break;
        int j = i;
        while (j < limit && !std::isspace(uchar(line[j])))
            ++j;
        result << Token{i, j, line.mid(i, j - i)};
        i = j;
    }
    return result;
}

enum class IdKind { Vertex, Edge, Face, Body, Constraint, Boundary };

// Calls `visit` for every id or reference in one datafile line and returns
// the line with each visited number replaced by visit's result (sign kept).
QByteArray mapIds(const QByteArray &line, Section section, const std::function<qint64(IdKind, qint64)> &visit)
{
    const QVector<Token> list = tokensOf(line);
    if (list.isEmpty())
        return line;
    QVector<QPair<int, qint64>> replace;
    auto take = [&](int index, IdKind kind) {
        if (index >= list.size())
            return false;
        bool ok = false;
        const qint64 v = list[index].text.toLongLong(&ok);
        if (!ok)
            return false;
        const qint64 sign = v < 0 ? -1 : 1;
        replace << qMakePair(index, sign * visit(kind, sign * v));
        return true;
    };
    auto lists = [&](int from) {
        for (int i = from; i < list.size(); ++i) {
            const QByteArray word = list[i].text.toLower();
            if (word == "constraint" || word == "constraints") {
                int j = i + 1;
                while (take(j, IdKind::Constraint))
                    ++j;
                i = j - 1;
            } else if (word == "boundary") {
                if (take(i + 1, IdKind::Boundary))
                    ++i;
            }
        }
    };
    switch (section) {
    case Section::Header: {
        const QByteArray word = list[0].text.toLower();
        if (word == "constraint")
            take(1, IdKind::Constraint);
        else if (word == "boundary")
            take(1, IdKind::Boundary);
        break;
    }
    case Section::Vertices:
        if (take(0, IdKind::Vertex))
            lists(1);
        break;
    case Section::Edges:
        if (take(0, IdKind::Edge)) {
            take(1, IdKind::Vertex);
            take(2, IdKind::Vertex);
            lists(3);
        }
        break;
    case Section::Faces:
        if (take(0, IdKind::Face)) {
            int i = 1;
            while (take(i, IdKind::Edge))
                ++i;
            lists(i);
        }
        break;
    case Section::Bodies:
        if (take(0, IdKind::Body)) {
            int i = 1;
            while (take(i, IdKind::Face))
                ++i;
        }
        break;
    case Section::Read:
        break;
    }
    std::sort(replace.begin(), replace.end(), [](const QPair<int, qint64> &a, const QPair<int, qint64> &b) {
        return a.first > b.first;
    });
    QByteArray out = line;
    for (const auto &r : replace)
        out.replace(list[r.first].begin, list[r.first].end - list[r.first].begin, QByteArray::number(r.second));
    return out;
}

qint64 offsetOf(const IdOffsets &o, IdKind kind)
{
    switch (kind) {
    case IdKind::Vertex:
        return o.vertex;
    case IdKind::Edge:
        return o.edge;
    case IdKind::Face:
        return o.face;
    case IdKind::Body:
        return o.body;
    case IdKind::Constraint:
        return o.constraint;
    case IdKind::Boundary:
        return o.boundary;
    }
    return 0;
}

// Walks every line with its section, as offsetIds and offsetsFor both need.
void forEachLine(const QByteArray &text, const std::function<void(const Line &, Section, bool keyword)> &visit)
{
    Section current = Section::Header;
    for (const Line &line : linesOf(text)) {
        if (current != Section::Read) {
            if (const auto k = keywordOf(contentOf(text, line))) {
                current = *k;
                visit(line, current, true);
                continue;
            }
        }
        visit(line, current, false);
    }
}
}

QVector<SectionSpan> sections(const QByteArray &text)
{
    QVector<SectionSpan> result;
    result << SectionSpan{Section::Header, 0, int(text.size()), -1};
    forEachLine(text, [&](const Line &line, Section section, bool keyword) {
        if (!keyword)
            return;
        result.last().end = line.begin;
        result << SectionSpan{section, line.begin, int(text.size()), line.begin};
    });
    return result;
}

QByteArray sectionName(Section s)
{
    switch (s) {
    case Section::Header:
        return "header";
    case Section::Vertices:
        return "vertices";
    case Section::Edges:
        return "edges";
    case Section::Faces:
        return "faces";
    case Section::Bodies:
        return "bodies";
    case Section::Read:
        return "read";
    }
    return {};
}

IdOffsets offsetsFor(const QByteArray &userText)
{
    QHash<int, qint64> largest;
    forEachLine(userText, [&](const Line &line, Section section, bool keyword) {
        if (keyword)
            return;
        mapIds(contentOf(userText, line), section, [&](IdKind kind, qint64 v) {
            largest[int(kind)] = std::max(largest.value(int(kind)), v);
            return v;
        });
    });
    auto round = [&](IdKind kind) {
        const qint64 m = largest.value(int(kind));
        return m <= 0 ? qint64(0) : (m / 1000 + 1) * 1000;
    };
    IdOffsets o;
    o.vertex = round(IdKind::Vertex);
    o.edge = round(IdKind::Edge);
    o.face = round(IdKind::Face);
    o.body = round(IdKind::Body);
    o.constraint = round(IdKind::Constraint);
    o.boundary = round(IdKind::Boundary);
    return o;
}

QByteArray offsetIds(const QByteArray &text, const IdOffsets &o)
{
    QByteArray out;
    forEachLine(text, [&](const Line &line, Section section, bool keyword) {
        const QByteArray content = contentOf(text, line);
        const QByteArray ending = text.mid(line.contentEnd, line.end - line.contentEnd);
        if (keyword) {
            out += content + ending;
            return;
        }
        out += mapIds(content, section, [&](IdKind kind, qint64 v) {
            return v + offsetOf(o, kind);
        }) + ending;
    });
    return out;
}
}
```

Add the five stub functions from Step 4's note at the end of the namespace.

- [ ] **Step 5: Build; run `evolver-gui-unit.exe datafileDoc`.** Expected: all `PASS`.
- [ ] **Step 6: Commit**

```bash
git add gui/fluid/datafiledoc.h gui/fluid/datafiledoc.cpp gui/tests/test_datafiledoc.cpp gui/CMakeLists.txt
git commit -m "Datafile sections and generated ID offsets"
```

**Done when:** `datafileDoc` passes.

### Task 25: [R3] Datafile document: names, blocks, embedded design

**Tier:** A. **Depends on:** Task 24.

**Read first (only these):** `gui/fluid/datafiledoc.h`, `gui/fluid/datafiledoc.cpp` (Task 24); `gui/fluid/fluiddesign.h` (`toJson`, `fromJson`, `serialize`).

**Rules (RD-14, RD-15):**
- **Markers:** a block is `// >>> design <section>` ... `// <<< design <section>`. A block that creates its section starts `// >>> design <section> new` and holds the keyword line. A block inserted at the end of a file that lacks a final newline adds one and carries ` joined` on its first marker line, so reading removes the newline again.
- **Design block:** `/* evolver-design 1` (plus ` joined` when needed), newline, the design JSON with every `*/` written `*\/`, newline, `*/`, newline. It is always last.
- **Placement:** the header block goes at the end of the user header. A block for an existing section goes at the end of that section. Missing sections are created in datafile order (vertices, edges, faces, bodies, read) just before the next later existing section, or at the end of the file.
- **Generated header:** its first line, when it starts with `// evolver-fluid-design `, is dropped (the provenance is the design block).
- **Collisions:** names declared by `parameter`/`PARAMETER NAME`, `quantity NAME`, `#define NAME`, `define <vertex|edge|facet|body> attribute NAME` and `NAME :=`, in both texts, get `_d` (repeated until unique) at every whole-word use in the generated text. Each rename adds a problem line: `generated name X renamed X_d (the datafile already declares it)`.

**Files:** Modify `gui/fluid/datafiledoc.cpp` (replace the five stubs); extend `gui/tests/test_datafiledoc.cpp`.

- [ ] **Step 1: Failing tests** (append to `datafileDoc`)

```cpp
    QStringList problems;
    const QByteArray file = writeDesignFile(user, generated, nullptr, &problems);
    u.check(problems.join('\n').contains("theta_wall_d"), "colliding parameter renamed and reported");
    u.check(file.contains("// >>> design vertices\n") && file.contains("// <<< design vertices\n"), "vertex block marked");
    u.check(!file.contains("evolver-fluid-design abc"), "the generator's provenance line is not spliced");
    u.check(readDesignFile(file).userText == user, "user text survives byte for byte");

    FluidDesign d = FluidDesign::empty();
    d.name = "close */ comment";
    const QByteArray withDesign = writeDesignFile(user, generated, &d, &problems);
    const DesignFile back = readDesignFile(withDesign);
    u.check(back.design && back.design->name == "close */ comment", "embedded design round-trips, including */");
    u.check(writeDesignFile(back.userText, generated, &*back.design, &problems) == withDesign, "write is idempotent");

    const QByteArray plain = "vertices\n1 0 0 0\n";
    const DesignFile opened = readDesignFile(plain);
    u.check(opened.userText == plain && !opened.design, "a plain datafile is all user text");

    const QByteArray headerOnly = "// nothing yet\n";
    const QByteArray created = writeDesignFile(headerOnly, generated, nullptr, &problems);
    u.check(created.contains("// >>> design vertices new\nvertices\n"), "a missing section is created inside its block");
    u.check(readDesignFile(created).userText == headerOnly, "created sections leave no trace in the user text");

    const QByteArray noNewline = "vertices\n1 0 0 0";
    const QByteArray joined = writeDesignFile(noNewline, generated, &d, &problems);
    u.check(readDesignFile(joined).userText == noNewline, "a file without a final newline round-trips");

    const QByteArray crlfUser = QByteArray(user).replace("\n", "\r\n").replace("faces", "FACETS");
    u.check(readDesignFile(writeDesignFile(crlfUser, generated, nullptr, &problems)).userText == crlfUser, "CRLF user text survives");

    const auto locked = generatedRanges(withDesign);
    bool covers = !locked.isEmpty();
    for (const auto &range : locked) {
        const QByteArray part = withDesign.mid(range.begin, range.end - range.begin);
        covers &= part.startsWith("// >>> design") || part.startsWith("/* evolver-design");
    }
    u.check(covers, "locked ranges are exactly the blocks and the design block");
    u.check(writeDesignFile("", "", nullptr, &problems).isEmpty(), "an empty Untitled.fe writes nothing");
```

- [ ] **Step 2: Build; run; expect FAIL.**
- [ ] **Step 3: Implement.** Replace the stubs. Use the helpers from Task 24 (`linesOf`, `contentOf`, `withoutComment`, `keywordOf`, `sections`, `sectionName`) and add `std::optional<Section> sectionFromName(const QByteArray &)`.

```cpp
namespace {
QSet<QString> declaredNames(const QByteArray &text)
{
    static const QRegularExpression patterns[] = {
        QRegularExpression(R"((?mi)^\s*parameter\s+([A-Za-z_]\w*))"),
        QRegularExpression(R"((?mi)^\s*quantity\s+([A-Za-z_]\w*))"),
        QRegularExpression(R"((?m)^\s*#define\s+([A-Za-z_]\w*))"),
        QRegularExpression(R"((?mi)^\s*define\s+(?:vertex|edge|facet|body)\s+attribute\s+([A-Za-z_]\w*))"),
        QRegularExpression(R"((?m)^\s*([A-Za-z_]\w*)\s*:=)"),
    };
    QSet<QString> names;
    const QString s = QString::fromUtf8(text);
    for (const QRegularExpression &pattern : patterns) {
        auto it = pattern.globalMatch(s);
        while (it.hasNext())
            names << it.next().captured(1);
    }
    return names;
}

bool hasContent(const QByteArray &text)
{
    for (const Line &line : linesOf(text))
        if (!withoutComment(contentOf(text, line)).isEmpty())
            return true;
    return false;
}

std::optional<Section> sectionFromName(const QByteArray &name)
{
    for (Section s : {Section::Header, Section::Vertices, Section::Edges, Section::Faces, Section::Bodies, Section::Read})
        if (sectionName(s) == name)
            return s;
    return std::nullopt;
}

// Inserts `block` at `at`; at the end of a text without a final newline it
// adds one and marks the block's first line " joined".
void insertBlock(QByteArray &out, int at, QByteArray block)
{
    if (at >= out.size() && !out.isEmpty() && !out.endsWith('\n')) {
        const int firstBreak = block.indexOf('\n');
        block.insert(firstBreak, " joined");
        out += '\n';
        out += block;
        return;
    }
    out.insert(at, block);
}
}

QByteArray renameCollisions(const QByteArray &generated, const QByteArray &user, QStringList *problems)
{
    const QSet<QString> mine = declaredNames(generated);
    const QSet<QString> theirs = declaredNames(user);
    QStringList sorted(mine.begin(), mine.end());
    std::sort(sorted.begin(), sorted.end());
    QString text = QString::fromUtf8(generated);
    for (const QString &name : sorted) {
        if (!theirs.contains(name))
            continue;
        QString renamed = name + "_d";
        while (theirs.contains(renamed) || mine.contains(renamed))
            renamed += "_d";
        text.replace(QRegularExpression("\\b" + QRegularExpression::escape(name) + "\\b"), renamed);
        if (problems)
            *problems << QString("generated name %1 renamed %2 (the datafile already declares it)").arg(name, renamed);
    }
    return text.toUtf8();
}

QByteArray designBlock(const FluidDesign &design)
{
    QByteArray json = QJsonDocument(design.toJson()).toJson(QJsonDocument::Indented);
    json.replace("*/", "*\\/");
    if (!json.endsWith('\n'))
        json += '\n';
    return "/* evolver-design 1\n" + json + "*/\n";
}

QByteArray writeDesignFile(const QByteArray &user, const QByteArray &generated, const FluidDesign *design, QStringList *problems)
{
    QByteArray out = user;
    if (hasContent(generated)) {
        const QByteArray shifted = offsetIds(renameCollisions(generated, user, problems), offsetsFor(user));
        QMap<int, QByteArray> chunks;
        for (const SectionSpan &span : sections(shifted)) {
            QByteArray body = shifted.mid(span.begin, span.end - span.begin);
            if (span.section != Section::Header)
                body = body.mid(body.indexOf('\n') + 1);
            else if (body.startsWith("// evolver-fluid-design "))
                body = body.mid(body.indexOf('\n') + 1);
            if (hasContent(body))
                chunks[int(span.section)] += body;
        }
        const QVector<Section> order = {Section::Header, Section::Vertices, Section::Edges, Section::Faces, Section::Bodies, Section::Read};
        for (Section s : order) {
            if (!chunks.contains(int(s)))
                continue;
            QByteArray body = chunks.value(int(s));
            if (!body.endsWith('\n'))
                body += '\n';
            const QByteArray name = sectionName(s);
            const QVector<SectionSpan> spans = sections(out);
            const SectionSpan *existing = nullptr;
            for (const SectionSpan &span : spans)
                if (span.section == s)
                    existing = &span;
            if (existing) {
                insertBlock(out, existing->end, "// >>> design " + name + "\n" + body + "// <<< design " + name + "\n");
                continue;
            }
            int at = int(out.size());
            for (const SectionSpan &span : spans)
                if (int(span.section) > int(s) && span.keywordAt >= 0) {
                    at = span.keywordAt;
                    break;
                }
            insertBlock(out, at, "// >>> design " + name + " new\n" + name + "\n" + body + "// <<< design " + name + "\n");
        }
    }
    if (design) {
        QByteArray block = designBlock(*design);
        insertBlock(out, int(out.size()), block);
    }
    return out;
}

DesignFile readDesignFile(const QByteArray &file)
{
    DesignFile result;
    QByteArray text = file;
    const int at = text.lastIndexOf("/* evolver-design 1");
    if (at >= 0 && (at == 0 || text[at - 1] == '\n')) {
        const int headerEnd = text.indexOf('\n', at);
        const int close = text.indexOf("*/", headerEnd);
        if (headerEnd > 0 && close > 0) {
            const bool joined = text.mid(at, headerEnd - at).contains(" joined");
            const QByteArray json = text.mid(headerEnd + 1, close - headerEnd - 1);
            QString why;
            const auto parsed = FluidDesign::fromJson(QJsonDocument::fromJson(json).object(), &why);
            if (parsed) {
                result.design = parsed;
                int end = close + 2;
                if (end < text.size() && text[end] == '\r')
                    ++end;
                if (end < text.size() && text[end] == '\n')
                    ++end;
                int begin = at;
                if (joined && begin > 0 && text[begin - 1] == '\n')
                    --begin;
                text.remove(begin, end - begin);
            } else {
                result.problems << "The embedded design could not be read: " + why;
            }
        }
    }
    QByteArray out;
    const QVector<Line> list = linesOf(text);
    for (int i = 0; i < list.size(); ++i) {
        const QByteArray content = contentOf(text, list[i]);
        if (!content.startsWith("// >>> design ")) {
            out += text.mid(list[i].begin, list[i].end - list[i].begin);
            continue;
        }
        const QList<QByteArray> words = content.mid(14).split(' ');
        const QByteArray name = words.value(0);
        const bool created = words.contains("new");
        const bool joined = words.contains("joined");
        int j = i + 1;
        while (j < list.size() && contentOf(text, list[j]) != "// <<< design " + name)
            ++j;
        if (created && i + 1 < list.size()) {
            bool userContent = false;
            for (int k = j + 1; k < list.size(); ++k) {
                const QByteArray c = contentOf(text, list[k]);
                if (keywordOf(c) || c.startsWith("// >>> design ") || c.startsWith("/* evolver-design"))
                    break;
                if (!withoutComment(c).isEmpty()) {
                    userContent = true;
                    break;
                }
            }
            if (userContent)
                out += text.mid(list[i + 1].begin, list[i + 1].end - list[i + 1].begin);
        }
        if (joined && out.endsWith('\n'))
            out.chop(1);
        i = j;
    }
    result.userText = out;
    return result;
}

QVector<LockedRange> generatedRanges(const QByteArray &file)
{
    QVector<LockedRange> result;
    const QVector<Line> list = linesOf(file);
    for (int i = 0; i < list.size(); ++i) {
        const QByteArray content = contentOf(file, list[i]);
        if (content.startsWith("// >>> design ")) {
            const QByteArray name = content.mid(14).split(' ').value(0);
            int j = i;
            while (j < list.size() && contentOf(file, list[j]) != "// <<< design " + name)
                ++j;
            const int last = std::min(j, int(list.size()) - 1);
            result << LockedRange{list[i].begin, list[last].end, sectionFromName(name).value_or(Section::Header)};
            i = j;
        } else if (content.startsWith("/* evolver-design 1")) {
            const int close = file.indexOf("*/", list[i].begin);
            int end = close < 0 ? int(file.size()) : close + 2;
            if (end < file.size() && file[end] == '\r')
                ++end;
            if (end < file.size() && file[end] == '\n')
                ++end;
            result << LockedRange{list[i].begin, end, Section::Read};
            break;
        }
    }
    return result;
}
```

- [ ] **Step 4: Build; run `datafileDoc`.** Expected: all `PASS`.
- [ ] **Step 5: Engine check (evidence for Task 31).** In PowerShell, write a throwaway file with the CLI's own input: copy `fe/cube.fe` to `build-21-gui/r3-cube-block.fe` and append the design block printed by a temporary unit-suite line `qDebug().noquote() << designBlock(FluidDesign::empty());` (remove the line afterwards). Then run `printf 'g 5\nprint total_energy\nq\nq\n' | build-native/bin/evolver.exe -p1 -x build-21-gui/r3-cube-block.fe` in Git Bash. Expected: the same final energy as plain `fe/cube.fe` (`5.1124931277274`). Put the output in the report file.
- [ ] **Step 6: Commit**

```bash
git add gui/fluid/datafiledoc.cpp gui/tests/test_datafiledoc.cpp
git commit -m "Generated blocks, name collisions and the embedded design block"
```

**Done when:** `datafileDoc` passes and the engine check matches.

### Task 26: [R3] Design holds the user text; open, save, new

**Tier:** B. **Depends on:** Task 25.

**Read first (only these):**
- `gui/fluid/fluiddesign.h`; `gui/fluid/fluiddesign.cpp` (`toJson`, `serialize`, `sha256Hex`).
- `gui/fluid/designcommands.h` and `gui/fluid/designcommands.cpp`.
- `gui/fluid/designpanel.cpp` lines 72-77 (`applyDesignEdit`), 389-392 (`design.new`), 427-434 (open/save routing), 478-506 (`saveDesign`, `openDesign`, `newDesignFromTemplate`) and 702-713 (`refreshDesignGhosts` provenance).
- `gui/files.cpp` (find `FluidDesign` with grep).
- `gui/tests/test_designcommands.cpp`.

**Rules:**
- `userText` is never part of the design JSON.
- Saving a design with no features and no sketches writes the user text unchanged.
- A generator error never blocks Save: it writes the user text plus the design block, and shows the errors.
- The overwrite refusal for other file kinds stays.

**Files:** Modify `gui/fluid/fluiddesign.h`, `gui/fluid/fluiddesign.cpp`, `gui/fluid/designpanel.cpp`, `gui/fluid/designworkspace.cpp`, `gui/files.cpp`, `gui/tests/test_designcommands.cpp`.

**Produces:** `QByteArray FluidDesign::userText;`, `bool FluidDesign::sameDocument(const FluidDesign &) const;`, `QString Shell::designDisplayName() const;`, `QByteArray Shell::designFileBytes(QStringList *problems) const;` (what Save writes and what the Datafile dock shows).

- [ ] **Step 1: Failing test** (append to the design-commands suite):

```cpp
    FluidDesign target = FluidDesign::empty();
    FluidDesign edited = target;
    edited.userText = "vertices\n1 0 0 0\n";
    SetDesignCommand text(target, target, edited, "Edit datafile", [] {}, -1);
    text.redo();
    u.check(target.userText == edited.userText, "redo applies a text edit");
    text.undo();
    u.check(target.userText.isEmpty(), "undo restores the text");
    u.check(!target.sameDocument(edited) && edited.sameDocument(edited), "sameDocument compares the text too");
    u.check(!QJsonDocument(edited.toJson()).toJson().contains("vertices"), "user text is not part of the design JSON");
```

- [ ] **Step 2: Build; expect compile errors.**
- [ ] **Step 3: Implement.**
  - Add the `userText` field and `sameDocument()`: `return serialize() == other.serialize() && userText == other.userText;`.
  - `applyDesignEdit`: change the early return to `if (after.sameDocument(design)) return;`.
  - `designFileBytes`:

```cpp
QByteArray Shell::designFileBytes(QStringList *problems) const
{
    const bool hasDesign = !design.features.isEmpty() || !design.sketches.isEmpty();
    QByteArray generated;
    if (!design.features.isEmpty()) {
        const auto study = Fluid::generate(design);
        if (study.errors.isEmpty())
            generated = Fluid::emitDatafile(study);
        else if (problems)
            *problems << study.errors;
    }
    return Fluid::writeDesignFile(design.userText, generated, hasDesign ? &design : nullptr, problems);
}
```

  - `saveDesign(path)`: `.evfd` writes `design.serialize()` as today; `.fe` writes `designFileBytes(&problems)` and shows the problems in the status bar.
  - `openDesign(path)`: `.fe` uses `readDesignFile`. With a design, the result is that design with `userText` set. A plain `.fe` gives `FluidDesign::empty()` with `userText` set to the whole file and `name` set to the file's base name. `.evfd` loads as today.
  - `design.new` and `startUntitledDesign()`: an empty design with empty `userText`; the document name is `Untitled.fe` (`designDisplayName()` is the file name or `Untitled.fe`; update the ribbon document name and the window title through it).
  - Save As filters, in this order: `Evolver datafile (*.fe)` then `Fluid design (*.evfd)`.
  - `gui/files.cpp`: a `.fe` whose last 64 KiB contain `/* evolver-design 1` shows the kind "Datafile with design".
  - `refreshDesignGhosts`: when the loaded file contains a design block, provenance matches when that design's `sha256Hex()` equals the current design's; otherwise use the existing first-line rule.
- [ ] **Step 4: Build; run** `designCommands`, `fluidDesign` and `templates`. Expected: pass.
- [ ] **Step 5: Commit**

```bash
git add gui/fluid gui/files.cpp gui/tests/test_designcommands.cpp
git commit -m "Design documents open and save as .fe with the user's text"
```

**Done when:** the suites pass; New gives `Untitled.fe`.

### Task 27: [R3] Datafile dock

**Tier:** C. **Depends on:** Task 26.

**Read first (only these):**
- `gui/fluid/datafiledoc.h`.
- `gui/sourceeditor.cpp` lines 1-140 (an existing `QPlainTextEdit` editor and its highlighter, for style).
- `gui/authoring/editordocument.h` lines 286-300 (`openSource`, `applyText`) and `gui/authoring/sourceimport.h` lines 146-160 (`SourceDiagnostic`).
- `planning/fluid/mockups/Generate.dc.html` (pane layout).

**Rules:**
- Generated blocks and the design block are read-only, and an edit touching them is refused with the message "Generated by the design: edit the design, or Unlink design".
- One typing burst is one Undo entry (merge id `fieldId(design.id, "datafile")`).
- Regenerate 300 ms after the last design change; run generation on a worker thread when it took over 50 ms last time, and apply the result only if the design hash still matches.

**Files:** Create `gui/fluid/datafilepanel.h`, `gui/fluid/datafilepanel.cpp`. Modify `gui/fluid/designworkspace.cpp`, `gui/actions.cpp` (`design.show_datafile`, ribbon STUDY GENERATE order 2, icon `ev-show-datafile`, coverage row `design.workspace`), `gui/shell.h`, `gui/CMakeLists.txt`.

**Produces:**

```cpp
// gui/fluid/datafilepanel.h
#pragma once
#include "datafiledoc.h"
#include "../authoring/sourceimport.h"
#include <QWidget>
#include <functional>
class QPlainTextEdit;
class QListWidget;
class QLabel;

class DatafilePanel : public QWidget {
public:
    explicit DatafilePanel(QWidget *parent = nullptr);
    void setText(const QByteArray &fileText);                   // computes locked ranges itself
    QByteArray text() const;
    void setDiagnostics(const QList<Authoring::SourceDiagnostic> &);
    void highlightLines(int first, int last);                   // 0-based, inclusive
    std::function<void(const QByteArray &userText)> userTextEdited;
    std::function<void(int line)> caretLine;
    std::function<void()> saveAs;
    std::function<void()> unlink;
    std::function<void()> compare;
private:
    QPlainTextEdit *editor = nullptr;
    QListWidget *diagnostics = nullptr;
    QLabel *status = nullptr;
    QVector<Fluid::LockedRange> locked;
    bool touchesLocked(int begin, int end) const;
};
```

Shell: `QDockWidget *designDatafileDock = nullptr; DatafilePanel *datafilePanel = nullptr;`.

- [ ] **Step 1: Build the panel.**
  - **Header row:** "GENERATED DATAFILE" label, the file name, a chip (`datafileLinked`: "Linked · up to date" or "Linked · regenerating"), and buttons `datafileCompare`, `datafileSaveAs` and `datafileUnlink`.
  - **Editor:** a `QPlainTextEdit` (`designDatafileEditor`, monospace) with a line-number gutter and a highlighter. Colours: comments `#8796ad`; section keywords and `PARAMETER`/`constraint`/`boundary`/`quantity`/`#define` `#c9a2f2`; numbers `#f2b97a`.
  - **Locked lines:** one `ExtraSelection` per locked range with the accent at alpha 25.
  - **Refusing edits:** install an event filter on the editor and refuse key presses that would change text when the cursor or selection touches a locked range (`touchesLocked`). Also refuse paste (`insertFromMimeData` via a small `QPlainTextEdit` subclass) and cut/delete there.
  - **Diagnostics:** a `QListWidget` (`datafileDiagnostics`) of "line N: message" entries; clicking one moves the caret there.
- [ ] **Step 2: Editing pause.** 500 ms after the last change (single-shot timer), call `userTextEdited(Fluid::readDesignFile(text()).userText)`. The Shell applies it with `applyDesignEdit(after, "Edit datafile", fieldId(design.id, "datafile"))`, imports the full text into a scratch `Authoring::EditorDocument` with `openSource(bytes, designPath, &why, &diagnostics)`, and calls `setDiagnostics`.
- [ ] **Step 3: Regeneration.** After `renderDesign()`, when `designDatafileDock` is visible, start the 300 ms timer. Then `datafilePanel->setText(designFileBytes(&problems))`, with the threading rule above. `cursorPositionChanged` calls `caretLine(block number)`.
- [ ] **Step 4: Buttons.**
  - Save As calls the existing Save As.
  - Compare opens a `QDialog` with two read-only editors (the last saved file and the current text) side by side.
  - Unlink asks "The generated blocks become ordinary text and the design is cleared. Undo restores it." On yes it sets `userText` to the current text with the marker lines and the design block removed (keep the block content), clears the features and sketches, and applies one Undo entry "Unlink design". Implement this with a small helper `QByteArray Fluid::unlinkedText(const QByteArray &)` in `datafiledoc.cpp`, with one unit test in `datafileDoc`: `unlinkedText(withDesign)` contains `1001 0 0 0 constraint 1001` and no `// >>> design` or `/* evolver-design`.
- [ ] **Step 5: Build; run the unit suites.** Expected: pass.
- [ ] **Step 6: Commit**

```bash
git add gui/fluid/datafilepanel.h gui/fluid/datafilepanel.cpp gui/fluid/datafiledoc.h gui/fluid/datafiledoc.cpp gui/tests/test_datafiledoc.cpp gui/fluid/designworkspace.cpp gui/actions.cpp gui/shell.h gui/CMakeLists.txt
git commit -m "Datafile dock: editable user text, locked generated blocks, diagnostics"
```

**Done when:** builds; the suites pass.

### Task 28: [R3] Datafile geometry and selection sync

**Tier:** B. **Depends on:** Task 27.

**Read first (only these):**
- `gui/authoring/editordocument.h` lines 70-80 (`model()`) and 286-310 (`openSource`, `ownerAt`; owner strings are `"vertex N"`, `"edge N"`, `"facet N"`, `"body N"`, `"constraint N"`, `"parameter NAME"`, `"the header"`, `"the read section"`).
- `gui/fluid/designpanel.cpp` lines 613-636 (how the mesh preview turns a `ModelDocument` into lines and triangles; reuse that pattern).
- `gui/fluid/designscene.h`.
- `gui/theme.h` (`Theme::Scheme::Dark`).

**Rules:** Datafile coordinates are drawn as design length units when the design has no features. When the design has features, use the generated `L0` scaling that `refreshDesignGhosts` uses. Import failures draw nothing and report problems. Never send an engine command.

**Files:** Create `gui/fluid/datafilescene.h`, `gui/fluid/datafilescene.cpp`, `gui/tests/test_datafilescene.cpp`. Modify `gui/fluid/designpanel.cpp` (`renderDesign`), `gui/viewport.cpp` (picks on datafile triangles and lines report their owner), `gui/fluid/browseroverlay.cpp` (a "Datafile" tree group), `gui/CMakeLists.txt`.

**Produces:**

```cpp
// gui/fluid/datafilescene.h
#pragma once
#include "designscene.h"
#include "../theme.h"
namespace Fluid {
struct DatafileScene {
    DesignScene scene;                              // feature id "datafile"
    QHash<QString, QPair<int, int>> ownerLines;     // "facet 3" -> first, last line (0-based)
    QVector<QString> triangleOwner;                 // per scene triangle
    QVector<QString> lineOwner;                     // per scene line
    QStringList problems;
    QStringList summary;                            // "8 vertices", "12 edges", ...
};
DatafileScene datafileScene(const QByteArray &fileText, const Theme::Tokens &);
QString ownerAtLine(const DatafileScene &, int line);
}
```

- [ ] **Step 1: Failing test**

```cpp
// gui/tests/test_datafilescene.cpp
#include "unit.h"
#include "fluid/datafilescene.h"
using namespace Fluid;
UNIT_SUITE(datafileScene)
{
    const QByteArray text =
        "vertices\n1 0 0 0\n2 1 0 0\n3 0 1 0\n"
        "edges\n1 1 2\n2 2 3\n3 3 1\n"
        "faces\n1 1 2 3\n";
    const DatafileScene d = datafileScene(text, Theme::tokens(Theme::Scheme::Dark));
    u.check(d.problems.isEmpty(), "imports without problems");
    u.check(d.scene.triangles.size() == 1 && d.scene.lines.size() == 3, "one facet and three edges");
    u.check(d.triangleOwner.value(0) == "facet 1", "triangle owner");
    u.check(d.ownerLines.value("facet 1") == qMakePair(9, 9), "facet 1 is on line 9");
    u.check(ownerAtLine(d, 5) == "edge 1", "line 5 belongs to edge 1");
    u.check(d.summary.contains("3 vertices"), "summary counts");
    const DatafileScene broken = datafileScene("vertices\n1 0 0\nedges\n1 1 7\n", Theme::tokens(Theme::Scheme::Dark));
    u.check(!broken.problems.isEmpty() && broken.scene.triangles.isEmpty(), "an import failure reports problems and draws nothing");
}
```

If `EditorDocument::ownerAt` labels faces differently than `"facet 1"`, use its exact string in the test and the code, and say so in the report.

- [ ] **Step 2: Build; expect link errors.**
- [ ] **Step 3: Implement `datafileScene`.**
  - Import with a scratch `Authoring::EditorDocument` (`openSource`). On failure, copy the diagnostics into `problems` and return.
  - Evaluate each vertex with the model's advisory evaluator, as the mesh preview does. A non-numeric coordinate adds a problem naming the vertex, and that vertex is skipped.
  - Draw one line per edge, and fan triangles per facet boundary (`DesignTriangle`, wall token colour, alpha 0.35).
  - Fill `ownerLines` by walking each line's start offset through `ownerAt`.
  - Fill `summary` from the model's counts.
- [ ] **Step 4: Wire into the Design view.**
  - In `renderDesign`, when `design.userText` is not empty, append the datafile scene to the viewport scene.
  - Add a Browser group "Datafile" holding: a visibility check for the geometry; the counts; and the declarations (parameters, constraints, boundaries, quantities) as children. Selecting a child calls `datafilePanel->highlightLines(...)` for its lines.
  - A viewport pick on a datafile triangle or line highlights its owner's lines.
  - `datafilePanel->caretLine` selects the owner's triangles and lines in the viewport.
- [ ] **Step 5: Build; run `datafileScene`.** Expected: pass.
- [ ] **Step 6: Commit**

```bash
git add gui/fluid/datafilescene.h gui/fluid/datafilescene.cpp gui/tests/test_datafilescene.cpp gui/fluid/designpanel.cpp gui/viewport.cpp gui/fluid/browseroverlay.cpp gui/CMakeLists.txt
git commit -m "Datafile geometry in the Design viewport with two-way selection"
```

**Done when:** `datafileScene` passes.

### Task 29: [R3] Preview, Apply and Solve from the `.fe`

**Tier:** B. **Depends on:** Task 26.

**Read first (only these):** `gui/fluid/designpanel.cpp` lines 640-700 (`generateDesignStudy`, `previewDesignStudy`, `solveDesignStudy`, `detachDesignStudy`).

**Rules:** Apply needs a saved path. Validation always uses the disposable engine (existing). No new engine command.

**Files:** Modify `gui/fluid/designpanel.cpp`.

- [ ] **Step 1: Change the study paths.**
  - **Preview** validates `designFileBytes(&problems)`. An empty design with empty `userText` says "Nothing to validate yet". A datafile without features validates as it is.
  - **Apply,** for a `.fe` document, saves the file and then loads that path through `applyValidatedSource`; provenance is the embedded block (Task 26). For an `.evfd` document it keeps today's `<name>.generated.fe`.
  - **Solve** runs the generated `fluid_solve` program as today when the design has features. Otherwise it sends nothing and shows "Use STUDY › RUN, or define fluid_solve in the read section".
  - **Detach** opens `designFileBytes` in the Author document.
- [ ] **Step 2: Build; run the unit suites.** Expected: pass.
- [ ] **Step 3: Commit**

```bash
git add gui/fluid/designpanel.cpp
git commit -m "Preview, Apply and Solve from the .fe design document"
```

**Done when:** builds; verified by Task 30.

### Task 30: [R3] Datafile route

**Tier:** B. **Depends on:** Tasks 27-29.

**Read first (only these):** `gui/verify_sketch.cpp` lines 30-48 (skeleton) and 69-74 (independent engine and CLI pattern); `gui/verifycapture.h`; `gui/fluid/datafilepanel.h`; `gui/fluid/datafiledoc.h`.

**Rules:** Real key events in the editor; register the route as in Task 9 (`--verify-design-datafile`, name `design-datafile`).

**Files:** Create `gui/verify_designdatafile.cpp`. Modify `gui/main.cpp`, `gui/shell.h`, `gui/CMakeLists.txt`, `planning/gui/validation/regression-routes.txt`.

- [ ] **Step 1: Write the route.** Checks:
  1. **Open three samples.** For `fe/cube.fe`, `fe/mound.fe` and `fe/tankex.fe`: open in Design. The Datafile dock text equals the file bytes; the viewport scene has the import's facet count; Save into the route directory gives identical bytes. Capture `open-<name>`.
  2. **Edit `cube.fe`.**
     - Click into the line of vertex 1 and type to change one coordinate digit. After 600 ms there is one new Undo entry, the scene vertex moved, and there are no diagnostics.
     - Type an invalid token. A diagnostic appears, and the scene keeps the last valid geometry.
     - Undo restores the text byte for byte.
  3. **Locked blocks.** Through the ribbon, add a Plate and a Box liquid to the opened `cube.fe`. Generated blocks appear. A key press inside a block changes nothing and shows the lock message. `readDesignFile(file).userText` equals the original `cube.fe` bytes.
  4. **Engine.**
     - Save as `cube-design.fe`, then Apply. Check `model_present`, and that the facet count equals the cube's plus the generated facets.
     - A fresh CLI process (`build-native/bin/evolver.exe -p1 -x`) loads the same file; `g 5` there and in the GUI engine give energies equal to 1e-12.
  5. **Selection sync.** Pick a cube facet in the viewport; the editor highlights that facet's line. Put the caret on an edge line; that edge is selected in the viewport.
  6. **Empty Untitled.** `design.new`, then Save As `untitled.fe`, writes a 0-byte file.
  7. **Unlink.** Unlink design leaves no marker or design block. The design is empty, and the text the engine sees is unchanged except for the removed marker and block lines.
- [ ] **Step 2: Run** `regressions.ps1 ... -Routes design-datafile,design-layout,design-start`. Expected: zero `FAIL`.
- [ ] **Step 3: Commit**

```bash
git add gui/verify_designdatafile.cpp gui/main.cpp gui/shell.h gui/CMakeLists.txt planning/gui/validation/regression-routes.txt
git commit -m "Datafile route: open, edit, lock, splice, engine and CLI agreement"
```

**Done when:** the three routes pass.

### Task 31: [R3] Checkpoint R3 (stop for user review)

**Tier:** B. **Depends on:** Tasks 24-30.

**Read first (only these):** `planning/fluid/validation/R2.txt`; `gui/user-guide.html` (Design chapter); `planning/gui/STATUS.md` lines 1-25.

**Files:** Create `planning/fluid/validation/R3.txt` and `R3-captures/`. Modify `gui/user-guide.html` (a "Datafiles in Design" section: opening, editing, locked blocks, Unlink, Apply), `gui/README.md` and `planning/gui/STATUS.md`.

- [ ] **Step 1:** Copy the `design-datafile`, `design-layout` and `design-start` captures into `R3-captures/`.
- [ ] **Step 2:** Write `R3.txt` in R1's format, including Task 25's engine check output and Task 30's CLI agreement numbers. End it with "User review: pending".
- [ ] **Step 3:** Update the guide, README and STATUS ("Redesign: last completed R3, awaiting review; next: write the R4 plan").
- [ ] **Step 4: Commit**

```bash
git add planning/fluid/validation/R3.txt planning/fluid/validation/R3-captures gui/user-guide.html gui/README.md planning/gui/STATUS.md
git commit -m "R3 checkpoint: datafiles in Design"
```

**Controller:** STOP after this task's review. Ask the user to approve `R3-captures/`, record the answer, and then run the final whole-branch review with prompt 9 of DESIGN_REDESIGN_PROMPTS.md (Claude Opus or Codex high). The R4 plan is written in a new session from the "Later phases" table.

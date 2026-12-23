# Visual audit fixes: implementation plan

Prepared 2026-10-18 for the native Surface Evolver Qt 6.8.3 / GCC 13.1.0 GUI.
**Status: planned; no task implemented.** The source is the
[2026-10-18 visual audit](../reviews/2026-10-18/HANDOFF.md) (VA-01 to VA-21:
3 P1, 13 P2, 5 P3). This plan fixes all 21 findings. It also fixes seven
polish defects found while the plan was written (VP-1 to VP-7, below).
Mockups of every changed surface, each beside its audit capture:
[Visual Audit Fixes canvas](https://claude.ai/artifact/CecCkz7QFgb7mrpbFvWoVj)
(14 boards, one per phase row). Where a mockup and a task's text differ,
the task's text wins; mockup numbers and expressions are illustrative.
Use [visual-audit-fix-prompts.md](visual-audit-fix-prompts.md) to execute
and review the plan.

User rulings (2026-10-18), recorded as D-211 by Task 1:

- **VA-01:** after a document switch, the previous report stays visible as a
  read-only *historical* report. It shows an amber banner with the source
  design, time and units, and it uses its own units. Export writes the
  provenance into the file. A new revision of the same applied model still
  clears the report, as it does now.
- **VA-11:** a Design ribbon task tab raises its dock, and raising a Design
  dock selects its ribbon tab. There is one active-task concept.
- **VA-09:** Explore's Selection dock becomes one more tab in the right task
  stack, so the open task gets the full column height.
- **P3 scope:** VA-16 (Study stepper), VA-17 (empty-design start card),
  VA-18 (friendly field labels) and VA-20 (shared chrome spec) are in scope.

## Polish defects found during planning

These defects are not in the audit. Each one is confirmed in the source.

| ID | Defect | Evidence | Task |
| --- | --- | --- | --- |
| VP-1 | The Vanes (Obstacle) history tile has no icon. `roleIcon()` lists 8 icons for 9 roles. | `gui/fluid/historymodel.cpp:7`; screenshot D15 | 4 |
| VP-2 | Theme icons are rasterized only at DPR 1, 1.5 and 2, so DPR 3 (150% Windows scale with factor 2) upscales the 2x pixmap. | `gui/theme.cpp:129` | 4 |
| VP-3 | Ribbon colours are fixed hex values, not theme tokens: group divider `#2a3344`, SKETCH tab text `#7ee2b2`. Both have low contrast in Light. | `gui/ribbon.cpp:106`, `:234` | 21 |
| VP-4 | The collapsed ribbon group buttons (INSPECT, STUDY) draw the menu arrow over their text. | screenshot D15, top right | 21 |
| VP-5 | Fluid setup, Study and Results docks all use the same cube icon. | screenshot F10 dock tabs | 21 |
| VP-6 | The ribbon shows `Untitled.fe` for an unsaved template that is named "Zero-thickness vane tank". | screenshot D15 | 21 |
| VP-7 | Four functions that replace the Design document each repeat the same reset code, and none of them resets the report, the Study status or the sweep status. | `designpanel.cpp:606,795,826`; `designworkspace.cpp:427` | 9 |

## Execution and evidence

Run Tasks 1-27 in order, one per fresh bounded session. Do not use subagents
unless the user asks for them. A controller prepares each brief:

`scripts/sdd/task-brief.ps1 -Task N -Plan planning/gui/archive/2026-10-18-visual-audit-fix-plan.md -Workspace .sdd/visual-fixes`

The worker's whole brief is the extracted task plus the appended Global
Constraints. Each task repeats the interfaces it uses. Read ranges are
snapshots of commit `1443092d`: if an earlier task moved a symbol, find it
with `rg -n` and read the new bounded range. Do not read the whole plan,
whole large source files, the audit REPORT.md, or all the screenshots.

Tiers: **A** gives complete code to transcribe. **B** gives bounded wiring
with exact object names and behaviour. **C** needs a diagnosis; the task
gives the hypotheses, the local steps and the acceptance cases. All tiers
target GPT-6.1 Sol at medium effort. If an interface does not match, write a
NEEDS_CONTEXT report. Do not redesign silently.

Before implementation, the user commits or stashes the existing dirty work
(`fe/vanetank-zero-thickness.fe`, PT2 ring notes and `STATUS.md`). Do not
stage, revert or stash it yourself. Then create branch `visual-audit-fixes`
from `zero-vanes` (or from `main` if `zero-vanes` has been merged).

| Phase | Tasks | Deliverable | Checkpoint evidence |
| --- | --- | --- | --- |
| VF1 | 1-11 | decisions, pure helpers, route skeleton, report ownership, Apply framing, applied-model chips | `planning/gui/validation/VF1.txt`, captures, user approval |
| VF2 | 12-15 | readable Properties, Derived constraints, Results, Fluid setup | `VF2.txt`, captures at 3 sizes x 2 factors, approval |
| VF3 | 16-18 | overlay placement, sketch context, ribbon/dock sync | `VF3.txt`, captures, approval |
| VF4 | 19-22 | live theme icons, history selection, chrome spec and polish, Search | `VF4.txt`, Dark/Light pairs, approval |
| VF5 | 23-24 | Explore layout and responsive Explore forms | `VF5.txt`, captures, approval |
| VF6 | 25-27 | Study stepper, empty start card, docs, full regressions, package | `VF6.txt`, full inventory, approval |

| Task | Tier | Task | Tier | Task | Tier |
| --- | --- | --- | --- | --- | --- |
| 1 decisions | A | 2 responsive helpers | A | 3 overlay placement | A |
| 4 theme helpers | A | 5 report source and display | A | 6 lifecycle model | A |
| 7 field labels | A | 8 visual-fixes route | B | 9 report ownership | B |
| 10 Apply framing | C | 11 applied-model chips | B | 12 Properties form | B |
| 13 Derived constraints | B | 14 Results panel | B | 15 Fluid setup | B |
| 16 overlay wiring | B | 17 sketch context | B | 18 ribbon/dock sync | B |
| 19 live theme icons | B | 20 history selection | B | 21 chrome spec and polish | B |
| 22 Search control | A | 23 Explore layout | B | 24 Explore forms | B |
| 25 Study stepper | B | 26 empty start card | B | 27 closeout | B |

## Global Constraints

These rules and command recipes are appended to every task brief.

- Read `AGENTS.md` and `gui/AGENTS.md` first. D-003, D-142, D-174, D-176,
  D-207, D-208 and D-211 bind this plan. No edits under `src/`, to the
  bridge, or to protocol v1. This plan changes presentation and GUI state
  only. It does not change the physics, the generator or a numerical result.
- The engine is the only numerical authority. Never compute energy, volume or
  any other result in the GUI. Never send a command only to refresh the UI
  (no `recalc`, no `print`). The Design camera stays local: never write the
  engine `view_matrix` from Design (MD-7).
- Every Design document change goes through
  `Shell::applyDesignEdit(after, what, mergeId)`. Presentation state
  (selection, expanded sections, the historical report) is not a document
  change and must not push an Undo entry.
- Keep exact engine strings. A displayed value may be compact, but the exact
  decimal stays available as a tooltip and on Copy, and CSV export keeps the
  exact text.
- Responsive rule (D-211): at a dock width of 300 logical pixels or more, a
  form page never needs a form-level horizontal scroll bar. Prose and state
  reasons wrap. A table or tree may scroll inside its own frame. Use
  `Responsive::tame()` and `FlowLayout` (Task 2) instead of local width hacks.
- Overlay rule (D-211): Design viewport overlays (Browser, HUD, Section tray,
  Sketch Palette, sketch hint, sketch status) are placed only by
  `Fluid::placeOverlays()` (Task 3). No overlay may intersect another one or
  the History bar.
- Colours come from `Theme::tokens(Theme::current())` or the Task 4 helpers.
  Do not add hard-coded hex colours. Selected text must have a contrast of at
  least 4.5:1 with its fill in both themes.
- Every icon that follows the text colour is registered with
  `Theme::themed(...)` (Task 4) so a live theme switch re-rasterizes it.
- Keep existing object names. When you change a visible string, run
  `rg -n "<old text>" gui/verify_*.cpp gui/tests` first and update only the
  assertions that test that visible text.
- All sizes are logical pixels. On this machine Windows is at 150%, so
  `QT_SCALE_FACTOR=1` gives DPR 1.5 and `QT_SCALE_FACTOR=2` gives DPR 3.
  Record the actual DPR. Never call them DPR 1 and 2.
- New `.cpp` files must be listed in `gui/CMakeLists.txt` on `evolver-gui`,
  and pure logic also on `evolver-gui-unit`. Add no new dependency.
- One task per session, no unrelated clean-up. Keep the first failed evidence.
  `git diff --check` is mandatory. Never commit unrelated pre-existing work.
- Real windows only: run routes off the desktop
  (`-qwindowgeometry 1600x960+-4000+-4000`) or minimized, never over the
  user's screen. Never use the offscreen or minimal Qt platform, a software
  renderer or the mock engine for a real-graphics check.
- Per task: build, run the task's unit suite and the task's routes. Per
  phase: run the visual-fixes route at both scale factors, save full-window
  captures, write the phase receipt, then stop for the user's screenshot
  approval. The full regression inventory, the numerics check and the
  package run happen once, in Task 27.

Commands (PowerShell 5.1, repository root). Check exit codes before you
filter output. Run the native and GUI builds in separate shells so the two
compiler runtimes do not mix.

```powershell
# GUI shell: the existing pinned cache build-21-gui (gui/README.md "Pinned Windows kit").
$env:PATH="C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
$env:EVOLVERPATH="$PWD/fe;$PWD/doc"
New-Item -ItemType Directory -Force build-visual-fixes | Out-Null
cmake --build build-21-gui --target evolver-gui evolver-gui-unit --parallel 2 *> build-visual-fixes/gui-build.log
$code=$LASTEXITCODE
Select-String build-visual-fixes/gui-build.log -Pattern 'error:|warning:|Built target' | Select-Object -Last 40
if ($code -ne 0) { Get-Content build-visual-fixes/gui-build.log -Tail 40; throw "GUI build failed: $code" }
# Replace SUITE with the task's suite name. A run that selects zero suites fails.
& build-21-gui/gui/bin/evolver-gui-unit.exe SUITE *> build-visual-fixes/unit-SUITE.log
$code=$LASTEXITCODE
Select-String build-visual-fixes/unit-SUITE.log -Pattern '^FAIL|suites,'
if ($code -ne 0) { throw "Unit failed: $code" }
git diff --check
if ($LASTEXITCODE -ne 0) { throw 'Diff whitespace failed' }
```

The engine is unchanged by this plan. Build `build-native` only if
`build-native/bin/evolver-engine.exe` is missing (native shell, TDM-GCC on
PATH, `cmake --build build-native --parallel 2`).

Affected routes (one call, filtered summary). Replace ROUTES with the task's
comma-separated list:

```powershell
& planning/gui/validation/regressions.ps1 -Build build-21-gui -Engine build-native/bin/evolver-engine.exe -Routes ROUTES -Parallel 1 -Retry 0 -Out build-visual-fixes/routes -Summary build-visual-fixes/routes.txt *> build-visual-fixes/routes.log
$code=$LASTEXITCODE
Get-Content build-visual-fixes/routes.txt
if ($code -ne 0) { Get-Content build-visual-fixes/routes.log -Tail 40; throw "Routes failed: $code" }
```

The visual-fixes route at the second scale factor (phase checkpoints only):

```powershell
$env:QT_SCALE_FACTOR="2"
$out="$PWD/build-visual-fixes/vf-factor2"; Remove-Item -Recurse -Force $out -ErrorAction SilentlyContinue
$p=Start-Process -PassThru -Wait -WindowStyle Normal build-21-gui/gui/bin/evolver-gui.exe -ArgumentList '-qwindowgeometry','1600x960+-4000+-4000','--engine',"$PWD/build-native/bin/evolver-engine.exe",'--model','fe/cube.fe','--directory','.','--verify-visual-fixes',$out
Remove-Item Env:QT_SCALE_FACTOR
Select-String "$out/checks.txt" -Pattern '^FAIL' ; "exit $($p.ExitCode)"
```

Route matrix (exact names from `regression-routes.txt`): Tasks 2-7 units
only. Task 8 `visual-fixes`. Tasks 9, 11, 14 `visual-fixes`,
`fluid-results`, `design-layout`. Task 10 `visual-fixes`, `design-layout`,
`design-workspace`, `navigation`. Tasks 12, 13, 15 `visual-fixes`,
`design-commands`, `fluid-vanes`, `fluid-walls`. Tasks 16-18 `visual-fixes`,
`design-layout`, `sketch`, `sketch-tools`, `section`, `design-interaction`.
Tasks 19-22 `visual-fixes`, `chrome`, `visual-styles`, `design-layout`.
Tasks 23-24 `visual-fixes`, `evolution`, `mesh`, `model`, `analysis`,
`display`, `checkpoints`, `selection`, `usability`. Tasks 25-26
`visual-fixes`, `fluid-results`, `fluid-sweep`, `design-start`. Task 27 the
full inventory.

Visual contract (Dark tokens; Light uses its own tokens from `theme.cpp`):
window `#1b1e24`, panel `#22262e`, raised `#2b3039`, border `#3a404b`, text
`#e6e9ef`, muted `#a3abb8`, accent `#4c9aff`, warning `#f5a524`, error
`#f05252`, finish `#3ecf8e`. The yellow `selection` token remains the
*viewport* selection colour only; panels and the history bar use
`Theme::selectedFill()`. Spacing: panel margins 12, row spacing 8, section
gap 16, control height 28, banner padding 8/12, corner radius 6.

Every task report lists files, the commit or the reason for no commit,
commands with their actual counts, failures and blockers. At Tasks 11, 15,
18, 22, 24 and 27, prepare the phase packet (receipt plus captures), record
the review, and pause for the user's approval before the next phase. No
merge, push, publishing or installation.

## Review Focus

Check that no report, status or chip can describe a design other than the one
it names; that unit conversion of a report uses the report's own units; that
presentation changes never push Design Undo or send an engine command; that
the overlay layout is the only placement code; that forms have no form-level
horizontal scroll at 300 px and wider; that text on every selected fill
reaches 4.5:1; and that the captures are honest about the actual DPR.

## Tasks

### Task 1: Record D-211 and the plan status

**Tier A; phase VF1. Dependencies:** none.

**Read only:** `planning/gui/DECISIONS.md` lines 4415-4460 (D-209, D-210, to
match the format) and `planning/gui/STATUS.md` lines 1-30.

**Allowed edits:** `planning/gui/DECISIONS.md`, `planning/gui/STATUS.md`.

**Implementation.** Append this entry at the end of `DECISIONS.md`
unchanged:

```markdown
## D-211 - Visual audit fixes: report ownership, one task concept, responsive panels, one overlay layout (2026-10-18)

Context: the 2026-10-18 visual audit (planning/gui/reviews/2026-10-18,
VA-01..VA-21) found reports and status chips that describe a different
design, forms that need horizontal scrolling at the default dock width,
viewport overlays that cover each other, and theme and selection contrast
defects. The user chose the options below on 2026-10-18.

Decision:
- A fluid report carries its source (design id, name, hash, units, time,
  session, generation, revision). On a document switch (open, template, new,
  untitled) the report becomes a read-only historical report: an amber banner
  names its source, its values are converted with its own units, and its
  CSV export starts with `# ` provenance lines. A new revision of the same
  applied model still clears the report (FM6 behaviour). The Study and sweep
  status lines reset to the new document's state.
- The status bar names the applied model and says whether it matches the open
  design. Design shows a lifecycle chip: Empty, Not saved, Not applied,
  Changed since Apply, Applied, Running, Reported. No value is recomputed.
- Design ribbon task tabs and Design docks are one active-task concept:
  DESIGN = Properties, FLUID = Fluid setup, MESH = Mesh, STUDY = Study,
  RESULTS = Results. While a sketch is edited the SKETCH tab stays current.
- Explore's Selection dock is tabified with the right task stack.
- Responsive panels: from a dock width of 300 logical pixels, no form-level
  horizontal scroll bar. Forms stack labels above fields below 360 px. Only a
  genuine table or tree scrolls inside its own frame (gui/responsive.*).
- One placement policy for Design viewport overlays (gui/fluid/overlaylayout.*).
  Overlays never intersect; the Design Fit uses the unobscured rectangle.
- Panel and history-bar selection uses Theme::selectedFill() with
  Theme::readableOn() text; the yellow selection token is for the viewport.
- In scope from the P3 recommendations: Study stepper (VA-16), empty-design
  start card (VA-17), friendly field labels with exact keys in tooltips
  (VA-18), and a shared chrome spec (VA-20, planning/gui/chrome-spec.md).

No engine, bridge, protocol, generator or numerical change. Plan:
planning/gui/archive/2026-10-18-visual-audit-fix-plan.md.
```

Insert this paragraph at the top of `STATUS.md`, above the first paragraph:

```markdown
Visual audit fix plan prepared (2026-10-18, D-211): the
[plan](2026-10-18-visual-audit-fix-plan.md) and
[prompts](visual-audit-fix-prompts.md) fix VA-01..VA-21 from the
[2026-10-18 audit](../reviews/2026-10-18/HANDOFF.md) plus VP-1..VP-7, in phases
VF1-VF6 (Tasks 1-27). Not yet implemented.
```

**Tests and commands:** `git diff --check` only.

**Completion/commit:** report to `.sdd/visual-fixes/task-1-report.md`. Commit
message: `docs(gui): record D-211 visual audit fix rulings`.

### Task 2: Add the responsive form helpers

**Tier A; phase VF1. Dependencies:** Task 1.

**Read only:** `gui/CMakeLists.txt` lines 20-60; `gui/tests/unit.h`.

**Allowed edits:** new `gui/responsive.h`, `gui/responsive.cpp`,
`gui/tests/test_responsive.cpp`; `gui/CMakeLists.txt`.

**Implementation.** Transcribe these files exactly.

#### gui/responsive.h

```cpp
// gui/responsive.h
#pragma once
#include <QLayout>
#include <QList>
#include <QVector>
class QScrollArea;
class QWidget;

// D-211 / VA-02, VA-07, VA-08, VA-10, VA-12: panels fit the dock width.
namespace Responsive {
constexpr int StackWidth = 360;   // below this a form puts each label above its field
constexpr int LabelMax = 150;     // widest form label column beside fields
constexpr int FieldMin = 96;      // narrowest editable field
// Pure: the row index of each item when items of these widths flow
// left to right in `available` pixels with `spacing` between them.
// The first item of a row never wraps, even when it alone is too wide.
QVector<int> flowRows(const QVector<int> &widths, int available, int spacing);
// A dock page scroll area: resizable page, no frame, vertical scrolling.
void makeVerticalScroll(QScrollArea *scroll);
// Call after a page is populated. Wraps labels (except property keepWhole),
// caps form label columns, lets fields, combos and item views shrink, and
// switches each QFormLayout between WrapLongRows and WrapAllRows at
// StackWidth of `widthSource` (normally the scroll area's viewport).
void tame(QWidget *page, QWidget *widthSource);
// Pixels by which the page is wider than the visible viewport (0 = fits).
int overflow(const QScrollArea *scroll);
}

// Lays out items left to right and wraps them like words (VA-08 button rows).
class FlowLayout : public QLayout {
public:
    explicit FlowLayout(QWidget *parent = nullptr, int spacing = 6);
    ~FlowLayout() override;
    void addItem(QLayoutItem *item) override;
    int count() const override;
    QLayoutItem *itemAt(int index) const override;
    QLayoutItem *takeAt(int index) override;
    Qt::Orientations expandingDirections() const override;
    bool hasHeightForWidth() const override;
    int heightForWidth(int width) const override;
    void setGeometry(const QRect &rect) override;
    QSize sizeHint() const override;
    QSize minimumSize() const override;
private:
    int arrange(const QRect &rect, bool apply) const;
    QList<QLayoutItem *> items;
    int gap;
};
```

#### gui/responsive.cpp

```cpp
// gui/responsive.cpp
#include "responsive.h"
#include <QAbstractItemView>
#include <QComboBox>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QPointer>
#include <QScrollArea>
#include <QWidget>

QVector<int> Responsive::flowRows(const QVector<int> &widths, int available, int spacing)
{
    QVector<int> rows;
    int row = 0, used = 0;
    for (int w : widths) {
        if (used > 0 && used + spacing + w > available) {
            ++row;
            used = 0;
        }
        used += (used > 0 ? spacing : 0) + w;
        rows.append(row);
    }
    return rows;
}

namespace {
// Switches one form between label-beside-field and label-above-field.
class FormWidth : public QObject {
public:
    // Owned by the form, so a rebuilt page does not leave watchers behind.
    FormWidth(QFormLayout *watchedForm, QWidget *source) : QObject(watchedForm), form(watchedForm)
    {
        source->installEventFilter(this);
        apply(source->width());
    }
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::Resize)
            apply(static_cast<QWidget *>(object)->width());
        return false;
    }
private:
    void apply(int width)
    {
        if (!form)
            return;
        const auto policy = width < Responsive::StackWidth ? QFormLayout::WrapAllRows : QFormLayout::WrapLongRows;
        if (form->rowWrapPolicy() != policy)
            form->setRowWrapPolicy(policy);
    }
    QPointer<QFormLayout> form;
};
}

void Responsive::makeVerticalScroll(QScrollArea *scroll)
{
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setProperty("responsiveScroll", true);
}

void Responsive::tame(QWidget *page, QWidget *widthSource)
{
    if (!page)
        return;
    for (QLabel *label : page->findChildren<QLabel *>()) {
        if (label->property("keepWhole").toBool() || !label->pixmap().isNull())
            continue;
        label->setWordWrap(true);
        label->setMinimumWidth(0);
    }
    for (QComboBox *combo : page->findChildren<QComboBox *>()) {
        combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        combo->setMinimumContentsLength(8);
    }
    for (QAbstractItemView *view : page->findChildren<QAbstractItemView *>()) {
        // A combo box popup lives in its own window; leave it alone.
        if (view->window() != page->window())
            continue;
        view->setSizePolicy(QSizePolicy::Ignored, view->sizePolicy().verticalPolicy());
        view->setMinimumWidth(FieldMin);
    }
    for (QFormLayout *form : page->findChildren<QFormLayout *>()) {
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        for (int row = 0; row < form->rowCount(); ++row)
            if (auto item = form->itemAt(row, QFormLayout::LabelRole))
                if (auto label = qobject_cast<QLabel *>(item->widget())) {
                    label->setWordWrap(true);
                    label->setMaximumWidth(LabelMax);
                }
        if (widthSource && !form->property("responsiveWatched").toBool()) {
            form->setProperty("responsiveWatched", true);
            new FormWidth(form, widthSource);
        }
    }
}

int Responsive::overflow(const QScrollArea *scroll)
{
    const QWidget *page = scroll ? scroll->widget() : nullptr;
    if (!page)
        return 0;
    return qMax(0, page->width() - scroll->viewport()->width());
}

FlowLayout::FlowLayout(QWidget *parent, int spacing) : QLayout(parent), gap(spacing)
{
    setContentsMargins(0, 0, 0, 0);
}

FlowLayout::~FlowLayout()
{
    while (QLayoutItem *item = takeAt(0))
        delete item;
}

void FlowLayout::addItem(QLayoutItem *item) { items.append(item); }
int FlowLayout::count() const { return int(items.size()); }
QLayoutItem *FlowLayout::itemAt(int index) const { return items.value(index); }
QLayoutItem *FlowLayout::takeAt(int index) { return index >= 0 && index < items.size() ? items.takeAt(index) : nullptr; }
Qt::Orientations FlowLayout::expandingDirections() const { return {}; }
bool FlowLayout::hasHeightForWidth() const { return true; }
int FlowLayout::heightForWidth(int width) const { return arrange(QRect(0, 0, width, 0), false); }
QSize FlowLayout::sizeHint() const { return minimumSize(); }

void FlowLayout::setGeometry(const QRect &rect)
{
    QLayout::setGeometry(rect);
    arrange(rect, true);
}

QSize FlowLayout::minimumSize() const
{
    QSize size;
    for (const QLayoutItem *item : items)
        if (!item->isEmpty())
            size = size.expandedTo(item->minimumSize());
    const QMargins m = contentsMargins();
    return size + QSize(m.left() + m.right(), m.top() + m.bottom());
}

int FlowLayout::arrange(const QRect &rect, bool apply) const
{
    const QMargins m = contentsMargins();
    const QRect area = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
    QList<QLayoutItem *> shown;
    QVector<int> widths;
    for (QLayoutItem *item : items)
        if (!item->isEmpty()) {
            shown.append(item);
            widths.append(qMin(item->sizeHint().width(), qMax(1, area.width())));
        }
    const QVector<int> rows = Responsive::flowRows(widths, area.width(), gap);
    int x = area.x(), y = area.y(), row = 0, rowHeight = 0;
    for (int i = 0; i < shown.size(); ++i) {
        if (rows[i] != row) {
            y += rowHeight + gap;
            x = area.x();
            rowHeight = 0;
            row = rows[i];
        }
        const int height = shown[i]->sizeHint().height();
        if (apply)
            shown[i]->setGeometry(QRect(x, y, widths[i], height));
        x += widths[i] + gap;
        rowHeight = qMax(rowHeight, height);
    }
    return y + rowHeight - rect.y() + m.bottom();
}
```

#### gui/tests/test_responsive.cpp

```cpp
// gui/tests/test_responsive.cpp
#include "unit.h"
#include "responsive.h"

UNIT_SUITE(responsiveFlow)
{
    u.check(Responsive::flowRows({}, 300, 6).isEmpty(), "no items, no rows");
    u.check(Responsive::flowRows({100, 100, 100}, 312, 6) == QVector<int>({0, 0, 0}), "three fit exactly with spacing");
    u.check(Responsive::flowRows({100, 100, 100}, 311, 6) == QVector<int>({0, 0, 1}), "one pixel short wraps the third");
    u.check(Responsive::flowRows({400}, 300, 6) == QVector<int>({0}), "a lone wide item stays on row 0");
    u.check(Responsive::flowRows({400, 50}, 300, 6) == QVector<int>({0, 1}), "the item after a wide one wraps");
    u.check(Responsive::flowRows({120, 140, 160, 90}, 300, 8) == QVector<int>({0, 0, 1, 1}), "button row wraps by width");
    u.check(Responsive::StackWidth == 360 && Responsive::LabelMax == 150, "stacking constants match D-211");
}
```

In `gui/CMakeLists.txt` add `responsive.cpp` to `evolver-gui`, and
`responsive.cpp tests/test_responsive.cpp` to `evolver-gui-unit`, following
the existing `target_sources` lines. The unit target already links
Qt6::Widgets; the suite only calls the pure function.

**Tests and commands:** build; unit suite `responsiveFlow`.

**Completion/commit:** `feat(gui): add responsive form helpers and flow layout`.

### Task 3: Add the Design overlay placement

**Tier A; phase VF1. Dependencies:** Task 1.

**Read only:** `gui/fluid/sectionpanel.cpp` lines 165-190,
`gui/fluid/sketchpalette.cpp` lines 340-356, `gui/viewporthud.cpp` lines
110-131, `gui/fluid/browseroverlay.cpp` lines 150-200 (to see the current
placement code this replaces in Task 16).

**Allowed edits:** new `gui/fluid/overlaylayout.h`,
`gui/fluid/overlaylayout.cpp`, `gui/tests/test_overlaylayout.cpp`;
`gui/CMakeLists.txt`.

**Implementation.** Transcribe exactly.

#### gui/fluid/overlaylayout.h

```cpp
// gui/fluid/overlaylayout.h
#pragma once
#include <QMargins>
#include <QRect>
#include <QSize>

namespace Fluid {
// D-211 / VA-13, VA-14, VA-21: one placement policy for the Design viewport
// overlays, in viewportCentre coordinates. An empty size means hidden.
// Bottom row: the Section tray (left lane, sketch status above it), the HUD
// centred in the lane beside it, the sketch hint above the HUD. The HUD is
// lifted above the left lane when the lane beside it is too narrow. The
// Browser (top left) and the Sketch Palette (top right, below the view cube)
// are shortened so they end above any bottom-row overlay in their columns.
struct OverlayRequest {
    QSize centre;
    int historyReserve = 0;   // Shell::historyReserve()
    int cubeReserve = 0;      // height kept free at the top right (view cube)
    QSize browser, hud, section, palette, hint, status;
};
struct OverlayPlacement {
    QRect browser, hud, section, palette, hint, status;
    bool hudLifted = false;   // HUD moved above the left lane
    bool hudCompact = false;  // even the full width is too narrow: use the collapsed HUD
    QMargins fitInsets;       // area covered by overlays; Design Fit frames inside the rest
};
constexpr int OverlayMargin = 14;
constexpr int OverlayGap = 8;
constexpr int BrowserInset = 8;
OverlayPlacement placeOverlays(const OverlayRequest &);
bool overlaysCollide(const OverlayPlacement &);
}
```

#### gui/fluid/overlaylayout.cpp

```cpp
// gui/fluid/overlaylayout.cpp
#include "overlaylayout.h"
#include <QVector>

namespace Fluid {
namespace {
int endX(const QRect &r) { return r.x() + r.width(); }
bool spans(const QRect &r, int left, int right) { return !r.isEmpty() && r.x() < right && endX(r) > left; }
int centred(int width, int laneLeft, int laneRight, int centre)
{
    return qBound(laneLeft, centre - width / 2, qMax(laneLeft, laneRight - width));
}
}

OverlayPlacement placeOverlays(const OverlayRequest &r)
{
    OverlayPlacement p;
    const int W = r.centre.width(), H = r.centre.height();
    const int M = OverlayMargin, G = OverlayGap;
    const int floor = qMax(0, H - r.historyReserve - M);

    // Left lane: Section tray at the bottom, the sketch status chip above it.
    int leftTop = floor, leftEnd = 0;
    if (!r.section.isEmpty()) {
        p.section = QRect(M, qMax(0, floor - r.section.height()), r.section.width(), r.section.height());
        leftTop = p.section.y() - G;
        leftEnd = endX(p.section);
    }
    if (!r.status.isEmpty()) {
        const int base = r.section.isEmpty() ? floor : leftTop;
        p.status = QRect(M, qMax(0, base - r.status.height()), r.status.width(), r.status.height());
        leftTop = p.status.y() - G;
        leftEnd = qMax(leftEnd, endX(p.status));
    }

    // Centre lane: HUD at the bottom, hint above it.
    int laneLeft = leftEnd > 0 ? leftEnd + G : M;
    const int laneRight = W - M;
    int base = floor;
    if (!r.hud.isEmpty() && r.hud.width() > laneRight - laneLeft && leftEnd > 0) {
        p.hudLifted = true;
        laneLeft = M;
        base = leftTop;
    }
    const int lane = qMax(0, laneRight - laneLeft);
    int rowTop = base;
    if (!r.hud.isEmpty()) {
        p.hudCompact = r.hud.width() > lane;
        const int w = qMin(r.hud.width(), lane);
        p.hud = QRect(centred(w, laneLeft, laneRight, W / 2), qMax(0, base - r.hud.height()), w, r.hud.height());
        rowTop = p.hud.y() - G;
    }
    if (!r.hint.isEmpty()) {
        const int w = qMin(r.hint.width(), lane);
        p.hint = QRect(centred(w, laneLeft, laneRight, W / 2), qMax(0, rowTop - r.hint.height()), w, r.hint.height());
    }

    const QRect bottomRow[] = {p.hud, p.hint, p.section, p.status};
    auto limitFor = [&](int left, int right) {
        int limit = floor;
        for (const QRect &below : bottomRow)
            if (spans(below, left, right))
                limit = qMin(limit, below.y() - G);
        return limit;
    };

    if (!r.palette.isEmpty()) {
        const int x = qMax(0, W - M - r.palette.width());
        const int y = M + r.cubeReserve;
        p.palette = QRect(x, y, r.palette.width(), qBound(0, limitFor(x, x + r.palette.width()) - y, r.palette.height()));
    }
    if (!r.browser.isEmpty()) {
        const int x = BrowserInset, y = BrowserInset;
        int w = r.browser.width();
        if (!p.palette.isEmpty())
            w = qMin(w, qMax(0, p.palette.x() - G - x));
        p.browser = QRect(x, y, w, qBound(0, limitFor(x, x + w) - y, r.browser.height()));
    }

    int bottom = floor;
    for (const QRect &rect : bottomRow)
        if (!rect.isEmpty())
            bottom = qMin(bottom, rect.y());
    p.fitInsets = QMargins(p.browser.isEmpty() ? 0 : endX(p.browser) + G, 0,
                           p.palette.isEmpty() ? 0 : W - p.palette.x() + G, qMax(0, H - bottom + G));
    return p;
}

bool overlaysCollide(const OverlayPlacement &p)
{
    const QVector<QRect> rects = {p.browser, p.hud, p.section, p.palette, p.hint, p.status};
    for (int i = 0; i < rects.size(); ++i)
        for (int j = i + 1; j < rects.size(); ++j)
            if (!rects[i].isEmpty() && !rects[j].isEmpty() && rects[i].intersects(rects[j]))
                return true;
    return false;
}
}
```

#### gui/tests/test_overlaylayout.cpp

```cpp
// gui/tests/test_overlaylayout.cpp
#include "unit.h"
#include "fluid/overlaylayout.h"

UNIT_SUITE(overlayPlacement)
{
    using namespace Fluid;
    // viewportCentre sizes measured at 1000x768, 1280x800 and 1600x960 with the
    // Properties dock open (Task 16 records the real values in VF3.txt).
    const QSize centres[] = {QSize(624, 560), QSize(904, 606), QSize(1184, 760)};
    for (const QSize &centre : centres) {
        const QString at = QString("%1x%2").arg(centre.width()).arg(centre.height());
        OverlayRequest r;
        r.centre = centre;
        r.historyReserve = 66;
        r.cubeReserve = 120;
        r.browser = QSize(260, 640);
        r.hud = QSize(580, 44);
        r.section = QSize(430, 140);
        auto p = placeOverlays(r);
        u.check(!overlaysCollide(p), at + " browser, HUD and Section do not collide");
        u.check(p.hud.bottom() < centre.height() - r.historyReserve, at + " HUD stays above the history strip");
        u.check(p.section.x() == OverlayMargin, at + " Section keeps the left lane");
        u.check(!p.hud.isEmpty(), at + " HUD stays visible");

        r.section = QSize();
        r.palette = QSize(340, 720);
        r.hint = QSize(700, 36);
        r.status = QSize(230, 36);
        p = placeOverlays(r);
        u.check(!overlaysCollide(p), at + " sketch overlays do not collide");
        u.check(p.hint.bottom() < p.hud.top(), at + " hint sits above the HUD");
        u.check(p.palette.y() == OverlayMargin + r.cubeReserve, at + " palette starts below the view cube");
        u.check(p.fitInsets.left() > 0 && p.fitInsets.right() > 0 && p.fitInsets.bottom() > 0, at + " Fit avoids covered edges");
    }
    OverlayRequest wide;
    wide.centre = QSize(1600, 800);
    wide.historyReserve = 66;
    wide.hud = QSize(580, 44);
    wide.section = QSize(430, 140);
    const auto w = placeOverlays(wide);
    u.check(!w.hudLifted && w.hud.x() >= w.section.x() + w.section.width(), "wide view keeps the HUD beside Section");
    OverlayRequest narrow = wide;
    narrow.centre = QSize(904, 606);
    const auto n = placeOverlays(narrow);
    u.check(n.hudLifted && n.hud.bottom() < n.section.top(), "narrow view lifts the HUD above Section");
    OverlayRequest tiny = narrow;
    tiny.centre = QSize(420, 500);
    u.check(placeOverlays(tiny).hudCompact, "too narrow for the HUD selects the compact HUD");
    u.check(placeOverlays(OverlayRequest{}).browser.isEmpty(), "empty request places nothing");
}
```

Add `fluid/overlaylayout.cpp` to `evolver-gui`, and `fluid/overlaylayout.cpp
tests/test_overlaylayout.cpp` to `evolver-gui-unit`.

**Tests and commands:** build; unit suite `overlayPlacement`.

**Completion/commit:** `feat(gui): add one placement policy for Design overlays`.

### Task 4: Add theme selection helpers and themed icon registration

**Tier A; phase VF1. Dependencies:** Task 1.

**Read only:** `gui/theme.h` (20 lines), `gui/theme.cpp` (121 lines),
`gui/fluid/historymodel.cpp` lines 1-40, `gui/tests/test_theme.cpp` lines
1-40.

**Allowed edits:** `gui/theme.h`, `gui/theme.cpp`,
`gui/fluid/historymodel.cpp`, `gui/fluid/historymodel.h`,
`gui/tests/test_theme.cpp`.

**Implementation.**

1. In `theme.h`, after the `icon(name, color)` declaration, add:

```cpp
class QAction;
class QAbstractButton;
// D-211 / VA-06, VA-20: panel and history selection. The yellow `selection`
// token stays the viewport's selected-geometry colour.
QColor selectedFill(Scheme);                  // accent blended over panel, opaque
QColor readableOn(const QColor &background);  // the token text colour with the best contrast
// VA-05: set the icon and register it so apply() re-rasterizes it on a live switch.
void themed(QAction *, const QString &name);
void themed(QAbstractButton *, const QString &name);
```

Put the two forward declarations above `namespace Theme {` instead of inside
it.

2. In `theme.cpp` add `#include <QAbstractButton>` and these definitions at
the end:

```cpp
QColor Theme::selectedFill(Scheme scheme)
{
    const auto &t = tokens(scheme);
    const float a = scheme == Scheme::Dark ? 0.32f : 0.18f;
    return QColor::fromRgbF(t.panel.redF() * (1 - a) + t.accent.redF() * a,
                            t.panel.greenF() * (1 - a) + t.accent.greenF() * a,
                            t.panel.blueF() * (1 - a) + t.accent.blueF() * a);
}

QColor Theme::readableOn(const QColor &background)
{
    const QColor candidates[] = {tokens(Scheme::Dark).text, tokens(Scheme::Light).text, QColor(Qt::white), QColor(Qt::black)};
    QColor best = candidates[0];
    double score = 0;
    for (const QColor &c : candidates) {
        const double s = contrast(c, background);
        if (s > score) {
            score = s;
            best = c;
        }
    }
    return best;
}

void Theme::themed(QAction *action, const QString &name)
{
    action->setProperty("themeIcon", name);
    action->setIcon(icon(name));
}

void Theme::themed(QAbstractButton *button, const QString &name)
{
    button->setProperty("themeIcon", name);
    button->setIcon(icon(name));
}
```

3. In `Theme::apply`, inside the `if(!name.isEmpty())` block for widgets, add
`if(auto button=qobject_cast<QAbstractButton *>(widget))button->setIcon(icon(name));`
before the QLabel line.

4. In `Theme::icon(name, color)`, change the DPR list to
`{1.0, 1.5, 2.0, 3.0}` (VP-2).

5. In `historymodel.cpp`, add `"ev-obstacle"` as the ninth entry of `icons`
so the list matches `Role` (`... "ev-constraint", "ev-obstacle"`) (VP-1).

6. Append to `test_theme.cpp`:

```cpp
#include "fluid/historymodel.h"
UNIT_SUITE(themeSelection)
{
    for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
        const auto &t = Theme::tokens(scheme);
        const QString s = scheme == Theme::Scheme::Dark ? "dark" : "light";
        const QColor fill = Theme::selectedFill(scheme);
        u.check(fill.alpha() == 255, s + " selected fill is opaque");
        u.check(Theme::contrast(Theme::readableOn(fill), fill) >= 4.5, s + " selected text >= 4.5:1");
        // The error state also draws a dot (Task 20), so 2:1 is the floor for the outline.
        u.check(Theme::contrast(t.error, fill) >= 2.0, s + " error outline stays visible on the selected fill");
        u.check(Theme::contrast(fill, t.panel) >= 1.2, s + " selected fill differs from panel");
    }
    u.check(Theme::contrast(QColor("#e6e9ef"), QColor("#ffd21a")) < 1.3, "audit pairing (text on yellow) is the defect VA-06 removes");
    for (int role = 0; role <= int(Fluid::Role::Obstacle); ++role) {
        const QString name = Fluid::roleIcon(Fluid::Role(role));
        u.check(!name.isEmpty() && !Theme::icon(name).isNull(), QString("history icon for role %1").arg(role));
    }
}
```

`roleIcon` is defined at `historymodel.cpp:5` inside an anonymous
namespace. Move that function out of the anonymous namespace (keep it in
`namespace Fluid`) and declare `QString roleIcon(Role role);` in
`fluid/historymodel.h` inside `namespace Fluid`. Add `fluid/historymodel.h`
to the allowed edits. `fluid/historymodel.cpp` is already on the unit target
(`gui/CMakeLists.txt:223`).

**Tests and commands:** build; unit suites `themeSelection` and
`themeContrast`.

**Completion/commit:** `feat(gui): add selection colours, themed icons and the obstacle history icon`.

### Task 5: Add report provenance and compact value display

**Tier A; phase VF1. Dependencies:** Task 1.

**Read only:** `gui/fluid/results.h` (27 lines), `gui/fluid/results.cpp`
lines 69-130, `gui/tests/test_results.cpp` lines 1-30.

**Allowed edits:** `gui/fluid/results.h`, `gui/fluid/results.cpp`,
`gui/tests/test_results.cpp`.

**Implementation.**

1. In `results.h` add `#include "fluiddesign.h"` and `#include <QDateTime>`
after the existing includes, and inside `namespace Fluid` after `ResultRow`:

```cpp
// D-211 / VA-01: where a report came from. Conversions use these units, not
// the units of whatever design is open now.
struct ReportSource {
    QString designId, designName, designHash;
    Units units;
    QDateTime made;
    QString session;
    quint64 generation = 0, revision = 0;
};
QString provenanceLine(const ReportSource &);
// The CSV with "# " provenance lines before the existing header (D-211).
QByteArray toCsv(const PhysicalResults &, const ReportSource &);
// VA-07: compact display of an exact decimal (or a comma list of them).
// Text that is not numeric is returned unchanged.
QString displayValue(const QString &exact, int significant = 7);
```

2. In `results.cpp` add at the end of `namespace Fluid`:

```cpp
QString provenanceLine(const ReportSource &s)
{
    const auto u = effectiveUnits(s.units);
    const QString units = u.system == "dimensionless" ? QString("dimensionless") : u.length + ", " + u.tension + ", " + u.pressure;
    return (s.designName.isEmpty() ? QString("Untitled") : s.designName) + " \u00b7 " + s.designHash.left(8) +
           " \u00b7 " + s.made.toString("yyyy-MM-dd HH:mm") + " \u00b7 " + units;
}

QByteArray toCsv(const PhysicalResults &r, const ReportSource &s)
{
    auto clean = [](QString text) { return text.replace('\n', ' ').replace('\r', ' '); };
    QByteArray head;
    head += ("# design," + clean(s.designName) + "\n").toUtf8();
    head += ("# design_id," + clean(s.designId) + "\n").toUtf8();
    head += ("# design_sha256," + s.designHash + "\n").toUtf8();
    head += ("# made," + s.made.toString(Qt::ISODate) + "\n").toUtf8();
    head += ("# engine_generation," + QString::number(s.generation) + ",revision," + QString::number(s.revision) + "\n").toUtf8();
    return head + toCsv(r, s.units);
}

QString displayValue(const QString &exact, int significant)
{
    const QStringList parts = exact.split(", ");
    QStringList shown;
    for (const QString &part : parts) {
        bool ok = false;
        const double v = part.trimmed().toDouble(&ok);
        if (!ok || !std::isfinite(v))
            return exact;
        shown << QString::number(v, 'g', significant);
    }
    return shown.join(", ");
}
```

3. Append to `test_results.cpp`:

```cpp
UNIT_SUITE(resultDisplay)
{
    using Fluid::displayValue;
    u.check(displayValue("3.9999999999999996") == "4", "rounding to 7 significant digits");
    u.check(displayValue("83.781745424842801") == "83.78175", "pressure keeps 7 significant digits");
    u.check(displayValue("0.00090650967512160") == "0.0009065097", "small length keeps significance");
    u.check(displayValue("unavailable") == "unavailable", "text passes through");
    u.check(displayValue("about 3 (summed flat plate estimate)") == "about 3 (summed flat plate estimate)", "annotated text passes through");
    u.check(displayValue("1.25, -2.5, 3.0000000001") == "1.25, -2.5, 3", "centroid lists are formatted per component");
    u.check(displayValue("1e-300") == "1e-300", "tiny values keep exponent form");

    Fluid::ReportSource s;
    s.designId = "abc";
    s.designName = "Sessile drop";
    s.designHash = "0123456789abcdef";
    s.made = QDateTime(QDate(2026, 10, 18), QTime(14, 2));
    s.generation = 3;
    s.revision = 7;
    u.check(Fluid::provenanceLine(s) == QString::fromUtf8("Sessile drop \u00b7 01234567 \u00b7 2026-10-18 14:02 \u00b7 mm, mN/m, Pa"), "provenance line");
    Fluid::PhysicalResults empty;
    const QByteArray csv = Fluid::toCsv(empty, s);
    u.check(csv.startsWith("# design,Sessile drop\n# design_id,abc\n"), "CSV starts with provenance");
    u.check(csv.contains("\nquantity,value,unit\n"), "CSV keeps the original header after provenance");
    u.check(csv.endsWith(Fluid::toCsv(empty, s.units)), "CSV body is unchanged");
}
```

The unit file already includes the results header; add `#include <QDateTime>`
if the compiler asks for it. If `"\u00b7"` inside `QString::fromUtf8` fails on
this compiler, write the middle dot as `QString(QChar(0x00b7))` in both the
code and the test.

**Tests and commands:** build; unit suites `resultDisplay`, then the
existing suites in `test_results.cpp` and `test_report.cpp` (find their
names with `rg -n UNIT_SUITE gui/tests/test_results.cpp gui/tests/test_report.cpp`).

**Completion/commit:** `feat(gui): carry report provenance and compact result values`.

### Task 6: Add the Design lifecycle model

**Tier A; phase VF1. Dependencies:** Task 1.

**Read only:** `gui/fluid/designpanel.cpp` lines 840-975 (Generate, Apply,
Solve, the facts this model summarises).

**Allowed edits:** new `gui/fluid/lifecycle.h`, `gui/fluid/lifecycle.cpp`,
`gui/tests/test_lifecycle.cpp`; `gui/CMakeLists.txt`.

**Implementation.** Transcribe exactly.

#### gui/fluid/lifecycle.h

```cpp
// gui/fluid/lifecycle.h
#pragma once
#include <QString>

namespace Fluid {
// D-211 / VA-04, VA-15, VA-16: where the open design stands relative to the
// applied model. Facts are gathered by Shell from existing state only.
enum class DesignStage { Empty, NotSaved, NotApplied, ChangedSinceApply, Applied, Running, Reported };
struct LifecycleFacts {
    bool hasContent = false;      // features, sketches or datafile text
    bool saved = false;           // the design has a file path
    bool appliedMatches = false;  // engine holds exactly this design (hash and generation)
    bool appliedEarlier = false;  // engine holds an older version of this same file
    bool running = false;         // a solve or another engine command is running
    bool reportCurrent = false;   // the current report belongs to this applied design
    bool engineReady = false;
    bool sweepConfigured = false;
    bool movableWalls = false;    // some wall has a variable offset
    bool threaded = false;        // engine started with -p (D-170)
};
struct NextStep {
    QString label;      // button text, e.g. "Apply"
    QString actionId;   // registry id, e.g. "design.study_apply"; empty = none
    QString reason;     // one sentence shown under the disabled controls
};
DesignStage stageOf(const LifecycleFacts &);
QString stageLabel(DesignStage);
NextStep nextStep(const LifecycleFacts &);
QString reportPrerequisite(const LifecycleFacts &);       // empty when Update report is usable
QString virtualWorkPrerequisite(const LifecycleFacts &);
QString stabilityPrerequisite(const LifecycleFacts &);
QString sweepPrerequisite(const LifecycleFacts &);
}
```

#### gui/fluid/lifecycle.cpp

```cpp
// gui/fluid/lifecycle.cpp
#include "lifecycle.h"

namespace Fluid {
DesignStage stageOf(const LifecycleFacts &f)
{
    if (!f.hasContent)
        return DesignStage::Empty;
    if (f.running && f.appliedMatches)
        return DesignStage::Running;
    if (!f.saved)
        return DesignStage::NotSaved;
    if (f.appliedMatches)
        return f.reportCurrent ? DesignStage::Reported : DesignStage::Applied;
    return f.appliedEarlier ? DesignStage::ChangedSinceApply : DesignStage::NotApplied;
}

QString stageLabel(DesignStage s)
{
    switch (s) {
    case DesignStage::Empty: return "Empty";
    case DesignStage::NotSaved: return "Not saved";
    case DesignStage::NotApplied: return "Not applied";
    case DesignStage::ChangedSinceApply: return "Changed since Apply";
    case DesignStage::Applied: return "Applied";
    case DesignStage::Running: return "Running";
    case DesignStage::Reported: return "Reported";
    }
    return {};
}

NextStep nextStep(const LifecycleFacts &f)
{
    switch (stageOf(f)) {
    case DesignStage::Empty:
        return {"Start a design", {}, "Sketch, create a solid or start from a template."};
    case DesignStage::NotSaved:
        return {"Save", "design.save", "Apply needs a saved design file."};
    case DesignStage::NotApplied:
        return {"Apply", "design.study_apply", "The engine does not hold this design yet."};
    case DesignStage::ChangedSinceApply:
        return {"Apply", "design.study_apply", "The design changed after the last Apply."};
    case DesignStage::Applied:
        return {"Solve", "design.study_solve", "Applied. Solve, then Update report."};
    case DesignStage::Running:
        return {"Stop", "design.study_stop", "Running. Stop requests a safe cancellation."};
    case DesignStage::Reported:
        return {"Update report", "fluid.report", "The report is current for this applied design."};
    }
    return {};
}

QString reportPrerequisite(const LifecycleFacts &f)
{
    const auto stage = stageOf(f);
    if (stage == DesignStage::Running)
        return "Wait for the run to finish, or Stop it.";
    if (stage != DesignStage::Applied && stage != DesignStage::Reported)
        return "Apply this design to get results (STUDY \u203a Apply).";
    if (!f.engineReady)
        return "The engine is busy; wait until it is ready.";
    return {};
}

QString virtualWorkPrerequisite(const LifecycleFacts &f)
{
    const QString report = reportPrerequisite(f);
    if (!report.isEmpty())
        return report;
    if (!f.movableWalls)
        return "No wall has a variable offset. Turn it on in the wall's Properties.";
    return {};
}

QString stabilityPrerequisite(const LifecycleFacts &f)
{
    const QString report = reportPrerequisite(f);
    if (!report.isEmpty())
        return report;
    if (f.threaded)
        return "Restart the engine without -p: threaded constrained Hessian (D-170).";
    return {};
}

QString sweepPrerequisite(const LifecycleFacts &f)
{
    if (!f.sweepConfigured)
        return "Configure a sweep first (Sweep\u2026).";
    const auto stage = stageOf(f);
    if (stage != DesignStage::Applied && stage != DesignStage::Reported)
        return "Apply this design before Run sweep.";
    if (!f.engineReady)
        return "The engine is busy; wait until it is ready.";
    return {};
}
}
```

#### gui/tests/test_lifecycle.cpp

```cpp
// gui/tests/test_lifecycle.cpp
#include "unit.h"
#include "fluid/lifecycle.h"

UNIT_SUITE(designLifecycle)
{
    using namespace Fluid;
    LifecycleFacts f;
    u.check(stageOf(f) == DesignStage::Empty && nextStep(f).actionId.isEmpty(), "empty design has no action");
    f.hasContent = true;
    u.check(stageOf(f) == DesignStage::NotSaved && nextStep(f).actionId == "design.save", "unsaved design asks for Save");
    f.saved = true;
    u.check(stageOf(f) == DesignStage::NotApplied && nextStep(f).label == "Apply", "saved design asks for Apply");
    f.appliedEarlier = true;
    u.check(stageOf(f) == DesignStage::ChangedSinceApply, "older applied version is Changed since Apply");
    f.appliedMatches = true;
    f.engineReady = true;
    u.check(stageOf(f) == DesignStage::Applied && nextStep(f).actionId == "design.study_solve", "applied design asks for Solve");
    u.check(reportPrerequisite(f).isEmpty(), "Update report usable once applied and ready");
    u.check(virtualWorkPrerequisite(f).contains("variable offset"), "virtual work explains missing movable wall");
    f.movableWalls = true;
    u.check(virtualWorkPrerequisite(f).isEmpty(), "virtual work usable with a movable wall");
    f.threaded = true;
    u.check(stabilityPrerequisite(f).contains("-p"), "stability explains the threaded refusal");
    f.running = true;
    u.check(stageOf(f) == DesignStage::Running && nextStep(f).actionId == "design.study_stop", "running offers Stop");
    u.check(reportPrerequisite(f).startsWith("Wait"), "report waits for the run");
    f.running = false;
    f.reportCurrent = true;
    u.check(stageOf(f) == DesignStage::Reported && stageLabel(stageOf(f)) == "Reported", "reported stage");
    u.check(sweepPrerequisite(f).startsWith("Configure"), "sweep asks for configuration first");
    f.sweepConfigured = true;
    u.check(sweepPrerequisite(f).isEmpty(), "configured sweep on an applied design can run");
    LifecycleFacts other;
    other.hasContent = other.saved = true;
    u.check(reportPrerequisite(other).startsWith("Apply this design"), "unapplied design names Apply");
    for (int s = 0; s <= int(DesignStage::Reported); ++s)
        u.check(!stageLabel(DesignStage(s)).isEmpty(), QString("label for stage %1").arg(s));
}
```

Add `fluid/lifecycle.cpp` to both targets and the test to the unit target.

**Tests and commands:** build; unit suite `designLifecycle`.

**Completion/commit:** `feat(gui): add the Design lifecycle model`.

### Task 7: Add friendly field labels

**Tier A; phase VF1. Dependencies:** Task 1.

**Read only:** `gui/fluid/designpanel.cpp` lines 336-404 (the keys shown as
raw labels).

**Allowed edits:** new `gui/fluid/fieldlabels.h`,
`gui/fluid/fieldlabels.cpp`, `gui/tests/test_fieldlabels.cpp`;
`gui/CMakeLists.txt`.

**Implementation.** Transcribe exactly.

```cpp
// gui/fluid/fieldlabels.h
#pragma once
#include <QString>

namespace Fluid {
// D-211 / VA-18: display label for a feature dimension or design key. The
// exact key stays available in fieldTooltip() and in object names.
QString fieldLabel(const QString &key);
QString fieldTooltip(const QString &key);
}
```

```cpp
// gui/fluid/fieldlabels.cpp
#include "fieldlabels.h"
#include <QHash>
#include <QStringList>

namespace Fluid {
QString fieldLabel(const QString &key)
{
    static const QHash<QString, QString> known = {
        {"origin_x", "Origin X"}, {"origin_y", "Origin Y"}, {"origin_z", "Origin Z"},
        {"axis_x", "Rotation axis X"}, {"axis_y", "Rotation axis Y"}, {"axis_z", "Rotation axis Z"},
        {"angle", "Rotation angle (deg)"}, {"mesh", "Mesh length"}, {"profile_index", "Profile"},
        {"high_aspect", "Top dome aspect"}, {"low_aspect", "Bottom dome aspect"},
        {"half_thickness", "Half thickness"}, {"inner_radius", "Inner radius"},
        {"top_shift_x", "Top shift X"}, {"top_shift_y", "Top shift Y"},
        {"support_radius", "Support radius"}, {"contact_angle", "Contact angle (deg)"},
        {"target_volume", "Target volume"}, {"ambient_pressure", "Ambient pressure"},
        {"gx", "Gravity X"}, {"gy", "Gravity Y"}, {"gz", "Gravity Z"},
    };
    if (known.contains(key))
        return known.value(key);
    QStringList words = key.split('_', Qt::SkipEmptyParts);
    for (QString &word : words)
        if (word.size() == 1)
            word = word.toUpper();
    if (words.isEmpty())
        return key;
    words[0][0] = words[0][0].toUpper();
    return words.join(' ');
}

QString fieldTooltip(const QString &key)
{
    return "Key: " + key;
}
}
```

```cpp
// gui/tests/test_fieldlabels.cpp
#include "unit.h"
#include "fluid/fieldlabels.h"

UNIT_SUITE(fieldLabels)
{
    using Fluid::fieldLabel;
    u.check(fieldLabel("origin_x") == "Origin X", "origin");
    u.check(fieldLabel("high_aspect") == "Top dome aspect", "dome aspect");
    u.check(fieldLabel("profile_index") == "Profile", "profile index");
    u.check(fieldLabel("tip_radius") == "Tip radius", "fallback capitalizes the first word");
    u.check(fieldLabel("copy_axis_x") == "Copy axis X", "fallback upper-cases a one-letter axis");
    u.check(fieldLabel("radius") == "Radius", "single word");
    u.check(fieldLabel("") == "", "empty key");
    u.check(Fluid::fieldTooltip("origin_x") == "Key: origin_x", "tooltip keeps the exact key");
}
```

Add `fluid/fieldlabels.cpp` to both targets and the test to the unit target.

**Tests and commands:** build; unit suite `fieldLabels`.

**Completion/commit:** `feat(gui): add friendly Design field labels`.

### Task 8: Create the visual-fixes real-window route

**Tier B; phase VF1. Dependencies:** Tasks 2-7.

**Read only:** `gui/verify_designlayout.cpp` lines 1-120 (helpers and the
start of the route), `gui/main.cpp` lines 125-140, 195-200 and 395-406,
`gui/shell.h` lines 975-991, `gui/CMakeLists.txt` line 146,
`planning/gui/validation/regressions.ps1` lines 44-55,
`gui/verifycapture.h`.

**Allowed edits:** new `gui/verify_visualfixes.cpp`; `gui/main.cpp`,
`gui/shell.h` (one declaration), `gui/CMakeLists.txt`,
`planning/gui/validation/regression-routes.txt`,
`planning/gui/validation/regressions.ps1` (add `visual-fixes` to `$serial`).

**Implementation.** Register `--verify-visual-fixes DIR` exactly like
`--verify-design-layout`: a `QString verifyVisualFixesDir`, the option
branch, and a `QTimer::singleShot(1000, ...)` that exits with
`verifyVisualFixes(shell,*engine,dir)`. Declare
`int verifyVisualFixes(Shell &,Engine &,const QString &);` beside
`verifyDesignLayout` in `shell.h`. Append the line `visual-fixes` to
`regression-routes.txt`.

`verify_visualfixes.cpp` starts with the same `check`, `wait` and `settle`
lambdas as `verify_designlayout.cpp`, plus these helpers (write them as
lambdas in the function):

| Helper | Behaviour |
| --- | --- |
| `sizes` | `{QSize(1000,768), QSize(1280,800), QSize(1600,960)}` |
| `resizeTo(QSize)` | `shell.showNormal(); shell.resize(size); QTest::qWait(250);` and record `actual DPR = shell.devicePixelRatioF()` in checks.txt as an `INFO` line (not PASS/FAIL) |
| `capture(stem)` | `Verify::captureWindow(&shell, out, stem)`; `check(ok, "capture "+stem)` |
| `noFormOverflow(QScrollArea*, name)` | `check(scroll && Responsive::overflow(scroll)==0 && !scroll->horizontalScrollBar()->isVisible(), name+" has no form-level horizontal scroll")` |
| `noCollisions(name)` | reads the geometry of `designBrowser`, the viewport HUD, `designSectionPanel`, `sketchPalette`, its hint and status widgets (visible ones only), maps each to `viewportCentre` coordinates and checks that no two intersect and none intersects the `designHistory` geometry |
| `contrastAtLeast(QColor fg, QColor bg, double, name)` | `check(Theme::contrast(fg,bg)>=limit, ...)` |
| `setTheme(int)` | triggers the `QAction` named `themeScheme1` (Dark) or `themeScheme2` (Light), then `QTest::qWait(150)` |

In this task the route only proves the harness: it waits for the engine,
switches to Design (`workspaceMode` index 2), resizes to each size, captures
`VF0-<w>x<h>`, switches back to Explore, and returns `passed ? 0 : 1`. Later
tasks append one block each, named `VF-<task>`. Each block starts with
`log << "BLOCK VF-<task>\n";` so a reader can find it. Writes all output only
under the route directory; no source file or user setting is changed.

Add `verify_visualfixes.cpp` to `evolver-gui` beside
`verify_designlayout.cpp`, and add `'visual-fixes'` to the `$serial` list in
`regressions.ps1` (the route resizes the window and switches the theme).

**Tests and commands:** build; route `visual-fixes`.

**Completion/commit:** `test(gui): add the visual-fixes real-window route`.

### Task 9: Bind reports and Study status to their design

**Tier B; phase VF1. Dependencies:** Tasks 5, 6, 8. Fixes VA-01, VP-7.

**Read only:** `gui/fluid/resultspanel.cpp` (95 lines),
`gui/fluid/designpanel.cpp` lines 60-75, 598-620, 795-860,
`gui/fluid/designworkspace.cpp` lines 425-445, `gui/shell.h` lines 200-260,
`gui/fluid/results.h`.

**Allowed edits:** `gui/shell.h`, `gui/fluid/resultspanel.cpp`,
`gui/fluid/designpanel.cpp`, `gui/fluid/designworkspace.cpp`,
`gui/verify_visualfixes.cpp`, `gui/verify_fluidresults.cpp` (CSV assertion
only).

**Implementation.**

1. `shell.h`: add members
   `std::optional<Fluid::ReportSource> fluidResultsSource;` and
   `struct HistoricalReport { Fluid::PhysicalResults results; Fluid::ReportSource source; };`
   `std::optional<HistoricalReport> fluidHistoricalReport;`
   and a private method
   `void replaceDesignDocument(const Fluid::FluidDesign &next, const QString &path);`.
2. `replaceDesignDocument` does exactly what the four replacement paths do
   now (`finishSketch()`, assign `design`, `designPath`, clear
   `designSelection`, `designHidden`, `designMeshPreview=false`,
   `designUndo.clear(); designUndo.setClean();`) and then:
   - If `fluidResults && fluidResultsSource && fluidResultsSource->designId != next.id`,
     move them into `fluidHistoricalReport` (results plus source). If the
     new design has the same id, keep the existing behaviour (the next
     revision check clears it).
   - `fluidResults.reset(); fluidResultsSource.reset();`
     `fluidResultsStatus.clear(); studyStatus.clear();`
   - If a seed sweep runs, call the existing `cancelSeedSweep()` and set
     `fluidSweepStatus="Design replaced; earlier seed results are historical."`.
   - It does not call `renderDesign()`; callers keep their own render and
     `viewport->fit()` calls.
   Replace the duplicated bodies in `openDesign`, `newDesignFromTemplate`,
   the `operation=="new"` branch and `startUntitledDesign` with a call to
   this method. Keep each caller's discard prompt, workspace switch, status
   message, `renderFiles()` and fit.
3. Record the source in `finishFluidResults` where
   `fluidResultsStatus="Explicit report"` is set (and in the stability
   branch): `fluidResultsSource=Fluid::ReportSource{design.id, design.name,
   design.sha256Hex(), design.units, QDateTime::currentDateTime(),
   engine->session, engine->stateGeneration, engine->stateRevision};`.
   Clear `fluidResultsSource` wherever `fluidResults.reset()` is called.
   Recording a new current report clears `fluidHistoricalReport`.
4. `buildFluidResults`: convert rows with `fluidResultsSource ?
   fluidResultsSource->units : design.units`. When there is no current
   report but `fluidHistoricalReport` exists, show its rows converted with
   `fluidHistoricalReport->source.units`, and above the table a banner
   `QFrame` named `fluidResultsHistorical` (raised token fill, 1 px warning
   border, radius 6, padding 8/12) with three lines:
   **Historical report** (bold), `From: ` + `Fluid::provenanceLine(source)`,
   and `Not the open design. Values use the report's own units.` plus a
   flat `Dismiss` button (`fluidResultsDismiss`) that resets
   `fluidHistoricalReport` and re-renders. Update report, Virtual work and
   Check stability stay disabled for a historical report (Task 14 adds the
   visible reason).
5. `exportFluidResults(path)`: write `Fluid::toCsv(results, source)` for the
   current report (with `fluidResultsSource`) or the historical one. The
   default file name in the dialog is
   `<designName>-report-<yyyyMMdd-HHmm>.csv` from the source.
6. `verify_fluidresults.cpp`: the existing `csvExact` assertion compares the
   exported file with `toCsv(sessileResult, units)`. Change only that
   comparison to strip leading lines that start with `# ` from the file
   before comparing, and add one check that the file starts with
   `# design,`.
7. Route block `VF-9` in `verify_visualfixes.cpp`: open the sessile-drop
   template through `newDesignFromTemplate` (find the resource path with
   `rg -n "sessile" gui/fluid/templates.cpp`), save it into the route
   directory with `saveDesign`, run `previewDesignStudy(true)` (Apply) and
   wait for `studyStatus` to start with `Applied`, run
   `solveDesignStudy()` and wait until the engine is ready, run
   `updateFluidReport()` and wait for `fluidResultsStatus=="Explicit report"`.
   Record the displayed "Drop height up" value text. Then open the
   zero-thickness vane template (no Apply). Check:
   `fluidResults` is empty; `fluidHistoricalReport` names the drop design;
   the banner is visible and contains the drop design name; the Drop height
   row shows the same value text as before the switch (own units); the
   Study status label `designStudyStatus` no longer says "Solve
   submitted"; Update report is disabled. Export to the route directory and
   check the first line is `# design,` + drop name. Click Dismiss and check
   the table has zero rows. Open a new empty design (`startUntitledDesign`)
   and check there is no banner. Capture `VF9-historical`.

| Input | Effect | Undo |
| --- | --- | --- |
| Open/template/new/untitled with a current report | report becomes historical; Study status cleared | none |
| Dismiss | historical report removed | none |
| Export CSV | provenance lines, then the unchanged CSV | none |
| Next engine revision, same design | current report cleared (unchanged FM6 rule) | none |

**Tests and commands:** build; units `resultDisplay`; routes
`visual-fixes`, `fluid-results`, `design-layout`.

**Completion/commit:** `fix(gui): keep earlier reports as named historical reports`.

### Task 10: Keep the Design view framed across Apply

**Tier C; phase VF1. Dependencies:** Tasks 3, 8, 9. Fixes VA-03.

**Read only:** `gui/viewport.cpp` lines 120-160, 450-520, `gui/viewport.h`
lines 120-140 and 285-300, `gui/fluid/designpanel.cpp` lines 96-160
(`refreshDatafileScene`) and 860-930 (Apply), the function
`applyValidatedSource` (find with `rg -n "applyValidatedSource" gui`), and
`gui/fluid/designworkspace.cpp` lines 742-800.

**Allowed edits:** `gui/viewport.cpp`, `gui/viewport.h`,
`gui/fluid/designpanel.cpp`, `gui/fluid/designworkspace.cpp`,
`gui/verify_visualfixes.cpp`.

**Known facts.** Before Apply the drop is visible. After Apply the Browser
still counts 4108 triangles, but only the origin guides are visible. Fit
restores the view. In Local camera mode `Viewport::setSnapshot` keeps the
local camera, so an engine camera is not the obvious cause. The datafile
scene uses `datafileUnitScale(...)` when the design has no generated text in
the cache and `generated.l0` when it has. Apply generates and stores that
text, so the scene coordinates can change scale while the camera stays.

**Local steps.**

1. Add a temporary route probe in block `VF-10`: open the sessile template,
   Fit, save to the route directory, then record to checks.txt (as `INFO`
   lines) the design-scene bounds (`viewport->activeScene().bounds(low,
   high)`), the local camera matrix, and `datafileSceneKey` before and
   after Apply. Run it once and keep that output in the task report.
2. Decide the cause from the probe: (a) the scene changed scale or origin,
   (b) the camera changed, or (c) something else. Write the evidence in the
   report before you edit code.
3. Fix it at the source. For (a): keep the Design scene in one coordinate
   system across Apply (the same scale before and after a generated text
   arrives), so the camera stays valid. For (b): find the camera writer and
   keep the local camera untouched by Apply. If neither can be fixed at the
   source, use the fallback: after Apply finishes, if the design scene
   bounds changed and none of the old visible geometry is inside the view,
   call the Design Fit once with the Task 3 insets. Record which path you
   used in the report.
4. Add `bool Viewport::fit(const QMargins &insets)` (Local camera only) that
   frames the bounds inside the rectangle left after `insets`; the existing
   `fit()` calls it with zero insets. Task 16 supplies the real insets.

**Acceptance (route block VF-10, both scale factors):** before Apply and
after Apply the projected design bounds are inside the viewport and cover at
least 10% of its width; the local camera matrix is unchanged after Apply
unless the fallback ran (then the check names the fallback); no
`view_matrix` command appears in History during Apply; switching to Explore
shows the engine snapshot (`viewport->hasSnapshot()`) with the engine
camera. Captures `VF10-before-apply`, `VF10-after-apply`.

**Tests and commands:** build; routes `visual-fixes`, `design-layout`,
`design-workspace`, `navigation`.

**Completion/commit:** `fix(gui): keep the Design view framed across Apply`.

### Task 11: Name the applied model in the status bar

**Tier B; phase VF1 checkpoint. Dependencies:** Tasks 6, 9, 10. Fixes VA-04.

**Read only:** `gui/workflow.cpp` lines 176-195, `gui/shell.cpp` lines
420-440, `gui/fluid/designpanel.cpp` lines 975-990 (`refreshDesignGhosts`),
`gui/fluid/lifecycle.h`.

**Allowed edits:** `gui/workflow.cpp`, `gui/shell.cpp`, `gui/shell.h`,
`gui/fluid/designworkspace.cpp`, `gui/fluid/designpanel.cpp`,
`gui/verify_visualfixes.cpp`, `planning/gui/validation/VF1.txt` (new).

**Implementation.**

1. Add `Fluid::LifecycleFacts Shell::designFacts() const`. Fill it only from
   existing state: `hasContent` (features, sketches or `userText`),
   `saved = !designPath.isEmpty()`,
   `appliedMatches = loadedDesignHash==design.sha256Hex() && engine &&
   loadedDesignGeneration==engine->stateGeneration`,
   `appliedEarlier = !loadedDesignPath.isEmpty() && loadedDesignPath==designPath && !appliedMatches`,
   `running = engine && engine->busy()`, `reportCurrent = fluidResults && fluidResultsSource && fluidResultsSource->designHash==design.sha256Hex()`,
   `engineReady = engine && engine->ready && !engine->busy() && engine->inputContext().isEmpty()`,
   `sweepConfigured` from the existing sweep settings check used by
   `canRunSweep()`, `movableWalls` = any feature with a non-empty
   `variableOffset`, `threaded` = engine options contain `-p`.
2. Status bar, Design mode only: insert before `workflowEnergy` a muted
   label `appliedModelLabel` with text `Applied: <file name>` (file name of
   the loaded model path, or `Applied: none`), and a chip
   `designLifecycleChip` with `Fluid::stageLabel(stageOf(designFacts()))`.
   Chip colours: finish token for Applied and Reported, warning token for
   Not applied, Changed since Apply and Not saved, muted for Empty, accent
   for Running. The chip tooltip is `Fluid::nextStep(facts).reason`.
3. In Design mode the energy chip shows `Energy ` + `QString::number(value,'g',10)`
   and keeps the exact text in its tooltip; Explore keeps today's text.
   When the applied model is not this design, prefix the energy, residual
   and counts chips' tooltips with `Applied model, not the open design.`
4. Refresh these labels wherever the status chips refresh now and after
   `renderDesign()`. Hide both new labels outside Design.
5. Route block `VF-11`: empty design (chip `Empty`, label names the cube
   model or none); unsaved template (`Not saved`); saved, unapplied
   template (`Not applied`); after Apply (`Applied`, label names the
   generated file); after an edit (`Changed since Apply`); after Update
   report (`Reported`). Each state also checks that no command was sent to
   refresh the chips (History count unchanged). Capture `VF11-footer` at
   each window size.
6. Phase checkpoint: run units (all), the VF1 routes, the visual-fixes
   route at factor 2 (command above), write `VF1.txt` with the commit list,
   counts, actual DPRs and capture names, then stop for user approval.

**Tests and commands:** build; all units; routes `visual-fixes`,
`fluid-results`, `design-layout`, `design-workspace`.

**Completion/commit:** `feat(gui): name the applied model and the Design stage`.

### Task 12: Make Design Properties readable at the dock width

**Tier B; phase VF2. Dependencies:** Tasks 2, 7, 11. Fixes VA-02 and the
Design part of VA-18.

**Read only:** `gui/fluid/designpanel.cpp` lines 330-420,
`gui/fluid/designworkspace.cpp` lines 520-535 (`propertiesScroll`),
`gui/fluid/roleproperties.cpp` lines 1-80, `gui/responsive.h`,
`gui/fluid/fieldlabels.h`.

**Allowed edits:** `gui/fluid/designpanel.cpp`,
`gui/fluid/designworkspace.cpp`, `gui/fluid/roleproperties.cpp`,
`gui/fluid/seedmap.cpp` (size policy only), `gui/verify_visualfixes.cpp`.

**Implementation.**

1. Call `Responsive::makeVerticalScroll(propertiesScroll)` where it is
   created. At the end of the Properties build (after `addRoleProperties`
   and the Role/Fluid rows), call
   `Responsive::tame(panel, propertiesScroll->viewport())`.
2. Labels: every dimension and transform row uses
   `Fluid::fieldLabel(key)` as its visible label, sets the row label's
   tooltip to `Fluid::fieldTooltip(key)`, and keeps the object name
   `designProperty_<key>`. Rename the optional rows: `Target volume`
   with the placeholder `optional, <length unit>^3`; `Support radius`,
   `Inner radius`, `Top shift X/Y` with the placeholder `optional`.
3. Group the rows in three titled sections, using a bold muted QLabel and
   16 px top spacing: **Feature** (Name, Kind, Extent/Distance, profile,
   dimensions, target volume), **Placement** (Origin X/Y/Z, Rotation axis
   X/Y/Z, Rotation angle, Mesh length), **Role** (Role, Fluid, and the role
   rows from `addRoleProperties`). Keep row order inside each section.
   Origin X/Y/Z and Rotation axis X/Y/Z each share one row: a 3-column
   QGridLayout of label-above-field pairs (field minimum width 64), spanning
   the form width. Rotation angle and Mesh length share one 2-column row.
4. Kind and the read-only Extent label: QLabel, word wrap, selectable text.
5. Seed map widget (Gas): keep its own minimum height; set its horizontal
   size policy to `Expanding` with minimum width 240 so it does not set the
   form width.

| Width of Properties viewport | Layout |
| --- | --- |
| < 360 | label above field for every row |
| >= 360 | label column at most 150 px, wrapped; fields fill the rest |

6. Route block `VF-12`: at 1280x800 and 1000x768 select Gas in the vane
   template and Tank and Vanes in turn. For each: `noFormOverflow`
   (Properties), each visible `designProperty_*` editor is at least
   `Responsive::FieldMin` wide (64 for the X/Y/Z triples) and fully inside
   the viewport's x range,
   and the label for `origin_x` reads `Origin X` with tooltip
   `Key: origin_x`. Captures `VF12-gas-<w>x<h>`.

**Tests and commands:** build; units `fieldLabels`; routes `visual-fixes`,
`design-commands`, `fluid-vanes`, `fluid-walls`.

**Completion/commit:** `fix(gui): fit Design Properties to the dock width`.

### Task 13: Show derived constraints as one readable block

**Tier B; phase VF2. Dependencies:** Task 12. Fixes VA-12.

**Read only:** `gui/fluid/roleproperties.cpp` (find `designVaneDerived` with
`rg -n designVaneDerived gui/fluid/roleproperties.cpp`, read 120 lines
around it), `gui/responsive.h`.

**Allowed edits:** `gui/fluid/roleproperties.cpp`,
`gui/verify_visualfixes.cpp`.

**Implementation.** Keep the object names `designVaneDerived`,
`designVaneWindow`, `designVaneSectorCount`, `designVaneConstraintList`,
`designVaneError`.

1. Title the group `Derived constraints (read-only)`. Remove its maximum
   height and any inner QScrollArea, so the Properties scroll area is the
   only vertical scroll owner.
2. Show the window bounds as two wrapped label lines:
   `Radius r: <lo> .. <hi>` and `Height z: <lo> .. <hi>` (model units).
3. Replace the two-column tree by one row per constraint: a bold type line
   (`Sector lock +x`) and below it the exact expression in a monospace,
   selectable, word-wrapped QLabel. Keep `designVaneConstraintList` as the
   object name of the container widget and set its `rowCount` property to
   the number of rows, so existing route assertions can count rows. Run
   `rg -n designVaneConstraintList gui/verify_*.cpp` first and update any
   assertion that used `QTreeWidget` API to read the new labels instead.
4. Add a flat button `Copy details` (`designVaneCopyDerived`) that copies
   the window lines and every `type: expression` line to the clipboard.

Route block `VF-13`: select Vanes at 1280x800; no form overflow; the window
z label contains both bounds; the first expression label's full text is
visible (its `sizeHint().width()` is not larger than its width, or it wraps);
Copy details puts the same text on the clipboard. Capture `VF13-vanes`.

**Tests and commands:** build; routes `visual-fixes`, `fluid-vanes`,
`design-commands`.

**Completion/commit:** `fix(gui): show derived vane constraints without nested scrolling`.

### Task 14: Make Results readable and explain disabled actions

**Tier B; phase VF2. Dependencies:** Tasks 5, 6, 9, 11. Fixes VA-07 and VA-15.

**Read only:** `gui/fluid/resultspanel.cpp`, `gui/fluid/sweeppanel.cpp`
lines 130-170, `gui/fluid/designpanels.cpp` lines 541-601,
`gui/fluid/lifecycle.h`, `gui/fluid/results.h`.

**Allowed edits:** `gui/fluid/resultspanel.cpp`,
`gui/fluid/sweeppanel.cpp`, `gui/fluid/designpanels.cpp`,
`gui/verify_visualfixes.cpp`.

**Implementation.**

1. Table `fluidResultsTable` keeps 3 columns. Header modes: Quantity
   `Stretch`, Value `ResizeToContents`, Unit `ResizeToContents`. Turn on
   `setWordWrap(true)` and `resizeRowsToContents()`; hide the vertical
   header. The Value cell shows `Fluid::displayValue(row.value)`; its
   tooltip and `Qt::UserRole` hold the exact text. Rows whose display
   differs from the exact text get a muted `≈` prefix only in the tooltip
   title (`Exact: …`), not in the cell.
2. Context menu on the table: `Copy value` (exact), `Copy row` (quantity,
   exact value, unit, tab-separated). Ctrl+C copies the selected rows the
   same way.
3. Below 360 px of table width, switch to a stacked list: hide the Unit
   column and append the unit to the value text (`83.78175 Pa`). The model
   values and the CSV stay unchanged.
4. Hide the wall combo `fluidResultsWall` when it has no items. Under the
   action buttons add one muted, wrapped label `fluidResultsNextStep` with
   the first non-empty of `reportPrerequisite`, `virtualWorkPrerequisite`,
   `stabilityPrerequisite` (Task 6) for the current `designFacts()`. A
   historical report shows `Historical report: Apply the open design to
   get its own results.` Keep each button's specific tooltip.
5. Study: under `designStudyRunSweep` add `designStudySweepNextStep` with
   `sweepPrerequisite(designFacts())` when Run sweep is disabled. Sweep
   tab: keep its existing empty-plot prompt.
6. The status label `fluidResultsStatus` for a current report reads
   `Explicit report · ` + `Fluid::provenanceLine(*fluidResultsSource)`,
   then the warnings on the following lines.
7. Unknown capability (`Actions::availability` reports unknown) shows
   `Engine capability not yet published` instead of a prerequisite, so
   unknown stays distinct from unavailable.

Route block `VF-14`: with the drop report at 1280x800 (dock width about 330)
check the Unit column is fully visible (its section's right edge is inside
the table viewport), no horizontal scroll bar on the table or form, the
Drop pressure cell text equals `displayValue(exact)` and its tooltip
contains the exact text; Copy value puts the exact text on the clipboard.
On an unapplied template check `fluidResultsNextStep` is visible and starts
with `Apply this design`, and the wall combo is hidden. Captures
`VF14-results-<w>x<h>` at both factors.

**Tests and commands:** build; units `resultDisplay`, `designLifecycle`;
routes `visual-fixes`, `fluid-results`, `fluid-sweep`.

**Completion/commit:** `fix(gui): show units and next steps in Results`.

### Task 15: Split Fluid setup into readable sections

**Tier B; phase VF2 checkpoint. Dependencies:** Tasks 2, 7. Fixes VA-08.

**Read only:** `gui/fluid/designpanels.cpp` lines 22-80 and 160-470,
`gui/responsive.h`.

**Allowed edits:** `gui/fluid/designpanels.cpp`,
`gui/verify_visualfixes.cpp`, `planning/gui/validation/VF2.txt` (new).

**Implementation.** Keep every existing object name and handler.

1. `designPanelDock` scroll areas use `Responsive::makeVerticalScroll`.
   `renderDesignPanels` calls `Responsive::tame(page, scroll->viewport())`
   after each form is built.
2. Fluid setup sections, in this order, each a bold muted header row:
   **Units** (system, the five unit combos, the hint, length scale);
   **Fill tank** (Tank, Fill fluid, Fill height/fraction, Fill fraction,
   Fill tank button); **Selected feature** (only when a feature is
   selected: role, bubble model, ambient pressure); **Materials** (the
   fluids table, the library combo and the three buttons); **Interfaces and
   contact angles** (pair tensions and contact angles); **Gravity**
   (enabled, magnitude or Bond, direction, Gravity X/Y/Z via
   `fieldLabel("gx")` etc., settling hint); **Scales** (the live scales
   label).
3. Put the library combo and the three fluid buttons in a `FlowLayout`
   (spacing 6) inside one row widget, so they wrap.
4. The fluids table: horizontal header `Stretch` on Name,
   `ResizeToContents` on the others, word-wrapped headers, max height 160.
   It may scroll inside its frame.
5. The scales label (`designScales`) uses one line per fact, word wrap,
   selectable text.

Route block `VF-15`: sessile template, Drop selected, Fluid setup raised, at
1000x768, 1280x800 and 1600x960: `noFormOverflow`; `designAddCustomFluid`
and `designRemoveFluid` fully inside the viewport's x range; the units hint
label's height is at least two lines at 1280x800 (it wraps instead of being
clipped). Captures `VF15-fluid-<w>x<h>`.

Phase checkpoint: all units, VF2 routes, factor 2 run, `VF2.txt`, stop for
approval.

**Tests and commands:** build; routes `visual-fixes`, `design-commands`,
`fluid-walls`, `fluid-results`.

**Completion/commit:** `fix(gui): split Fluid setup into sections that fit the dock`.

### Task 16: Place Design overlays with one layout

**Tier B; phase VF3. Dependencies:** Tasks 3, 10. Fixes VA-21 and VA-14.

**Read only:** `gui/fluid/overlaylayout.h`, `gui/fluid/sectionpanel.cpp`
lines 95-190, `gui/viewporthud.cpp` lines 100-131,
`gui/fluid/sketchpalette.cpp` lines 330-360, `gui/fluid/browseroverlay.cpp`
lines 80-100 and 150-228, `gui/fluid/historybar.cpp` lines 19-45,
`gui/fluid/designworkspace.cpp` lines 775-800.

**Allowed edits:** `gui/shell.h`, `gui/fluid/designworkspace.cpp`,
`gui/fluid/sectionpanel.cpp`, `gui/viewporthud.cpp`, `gui/viewporthud.h`,
`gui/fluid/sketchpalette.cpp`, `gui/fluid/sketchpalette.h`,
`gui/fluid/browseroverlay.cpp`, `gui/fluid/browseroverlay.h`,
`gui/viewport.cpp`, `gui/verify_visualfixes.cpp`.

**Implementation.**

1. Add `void Shell::layoutDesignOverlays()`. It builds a
   `Fluid::OverlayRequest` from the visible widgets' `sizeHint()` (the
   Browser's requested panel size, the HUD's expanded size, the Section
   tray, the palette, the hint and status labels), `historyReserve()` and
   the view-cube reserve (`128` when the cube is shown, as in
   `viewport.cpp`). It calls `placeOverlays` and sets each widget's
   geometry. If `hudCompact`, the HUD shows its collapsed form and the
   request is computed again. If the hint was narrowed, set the hint
   label's height to `heightForWidth(width)` and compute again (at most
   two passes). The palette gets `setMaximumHeight(rect.height())`;
   wrap the palette's content in a QScrollArea so it scrolls when
   shortened. It stores `placement.fitInsets` in
   `viewport->setProperty("designFitInsets", ...)` (a QRect with the four
   margins) and the Design Fit uses them (Task 10's `fit(insets)`).
2. Remove the old `reposition()` placement code in Section, HUD (Design
   mode only; Explore keeps the existing HUD placement), palette, hint,
   status and the Browser's own `setGeometry`. Each of those now calls
   `shell->layoutDesignOverlays()` instead. Call it also on
   `viewportCentre` resize, Browser collapse/expand, Section open/close,
   sketch enter/finish and HUD expand/collapse.
3. Browser header: the count label `designTriangleCount` shows
   `16 804 triangles` with a thin-space group separator
   (`QLocale::c()` grouping is not used; format manually), elides on the
   right if needed, and its tooltip holds the full sentence
   `16804 display triangles`. The mode label stays
   `Design · local camera`.
4. Below a viewportCentre width of 760 px the Browser starts collapsed
   when Design opens; the user's expand choice is kept until Design is
   left.

Route block `VF-16`: for each of the three sizes, with the vane template:
(a) HUD expanded and Section open, (b) sketch editing with palette, hint and
status shown, (c) Browser expanded. Each state calls `noCollisions`, checks
the History bar is visible and that Home, Fit and Section Done are visible
and not covered (their global rectangles are inside the window and inside
no other overlay). After a Design Fit, the projected design bounds lie
inside the viewport minus `designFitInsets`. Captures `VF16-<state>-<w>x<h>`.

**Tests and commands:** build; units `overlayPlacement`; routes
`visual-fixes`, `design-layout`, `section`, `sketch`, `sketch-tools`,
`design-interaction`.

**Completion/commit:** `fix(gui): place Design overlays with one collision-free layout`.

### Task 17: Make the sketch the edited object

**Tier B; phase VF3. Dependencies:** Task 16. Fixes VA-13.

**Read only:** `gui/fluid/designworkspace.cpp` lines 120-225, the sketch
Properties branch in `gui/fluid/designpanel.cpp` (find with
`rg -n "design.sketch\(|sketchProfile" gui/fluid/designpanel.cpp`, read 80
lines), `gui/fluid/historybar.cpp` lines 95-125.

**Allowed edits:** `gui/shell.h`, `gui/fluid/designworkspace.cpp`,
`gui/fluid/designpanel.cpp`, `gui/verify_visualfixes.cpp`.

**Implementation.**

1. `editSketch(id)`: store the previous selection in a new member
   `designSelectionBeforeSketch`, set `designSelection = id`, scroll
   Properties to the top, and call `renderDesign()` once after the
   controller is set up. The Browser and History bar then highlight the
   sketch.
2. Properties in sketch mode starts with a header row:
   `Editing Sketch 1` (bold) and a muted line naming the plane
   (`Plane: XZ` or the face/construction plane name). Below the existing
   sketch fields add a read-only `Used by` line listing the features whose
   sketch id is this sketch, and, when a feature was selected before,
   the muted line `<name> stays selected underneath and returns when you
   finish the sketch.` Feature fields of other objects are never shown
   while `sketchEditing` is set.
3. `finishSketch()`: restore `designSelectionBeforeSketch` if that feature
   still exists, then clear the member.
4. On sketch entry, the camera animation already turns to the plane. If the
   sketch plane is inside a solid tank (any visible Wall feature), lower
   the Design scene opacity of non-sketch features to 0.35 while editing
   (presentation only; use the existing ghost/hidden mechanism if one
   exists, otherwise a viewport property read by the Design scene
   renderer). Restore it on finish.

Route block `VF-17`: select Gas, scroll Properties down, edit Sketch 1.
Check `designSelection` is the sketch id, Properties shows `Editing Sketch 1`
at the top, no `designProperty_origin_x` editor is visible, the hint label
text is fully visible (not covered, Task 16 collision check passes), and
after Finish the selection is Gas again. Capture `VF17-sketch-1280x800`.

**Tests and commands:** build; routes `visual-fixes`, `sketch`,
`sketch-tools`, `design-interaction`.

**Completion/commit:** `fix(gui): select and describe the sketch being edited`.

### Task 18: Make ribbon task tabs and Design docks one concept

**Tier B; phase VF3 checkpoint. Dependencies:** Task 17. Fixes VA-11.

**Read only:** `gui/ribbon.h`, `gui/ribbon.cpp` lines 60-70 and 200-241,
`gui/fluid/designpanels.cpp` lines 22-61, `gui/fluid/designworkspace.cpp`
lines 445-500.

**Allowed edits:** `gui/ribbon.h`, `gui/ribbon.cpp`, `gui/shell.h`,
`gui/fluid/designpanels.cpp`, `gui/fluid/designworkspace.cpp`,
`gui/verify_visualfixes.cpp`, `planning/gui/validation/VF3.txt` (new).

**Implementation.**

1. `RibbonBar`: add `std::function<void(const QString &)> tabActivated;`.
   Call it from the `QTabBar::currentChanged` handler only when the change
   came from the user (not from `setCurrentTab`); use a `bool settingTab`
   guard in `setCurrentTab`.
2. Shell mapping (one table in `designworkspace.cpp`):

| Ribbon tab | Dock raised |
| --- | --- |
| DESIGN | Properties |
| FLUID | Fluid setup |
| MESH | Mesh |
| STUDY | Study |
| RESULTS | Results |
| SKETCH | none (Properties shows the sketch) |

3. `tabActivated(name)`: raise the mapped dock with `showDesignPanel` (or
   `propertiesDock->show(); raise()`). Do nothing while a command dialog
   is open.
4. Reverse: in `designPanelDock`'s `visibilityChanged(true)` and the
   Properties dock's, set the ribbon tab to the mapped name with
   `ribbon->setCurrentTab(name)`, unless `sketchEditing` is set (the
   SKETCH tab stays) or `syncingTask` is true. Use a `bool syncingTask`
   guard around both directions so they never recurse.
5. The ribbon RESULTS tab gets the actions `Export CSV` and `Update report`
   if they exist in the registry under the RESULTS tab (do not add new
   registry entries in this task; if they are not registered, leave the
   group as it is and note it in the report).

Route block `VF-18`: for each tab click DESIGN, FLUID, MESH, STUDY, RESULTS
(via `QTabBar::setCurrentIndex` on `designRibbonTabs`, which emits like a
user click) check the mapped dock is visible and raised (its
`visibleRegion()` is not empty). Then raise each dock by clicking its tab
in the dock tab bar and check the ribbon tab follows. In sketch mode raise
Results and check the ribbon tab stays SKETCH. Capture `VF18-results-tab`.

Phase checkpoint: all units, VF3 routes, factor 2 run, `VF3.txt`, stop for
approval.

**Tests and commands:** build; units `ribbonModel`; routes `visual-fixes`,
`design-layout`, `design-commands`, `sketch`.

**Completion/commit:** `feat(gui): link Design ribbon task tabs to their docks`.

### Task 19: Refresh every themed icon on a live theme switch

**Tier B; phase VF4. Dependencies:** Task 4. Fixes VA-05.

**Read only:** `gui/theme.h`, `gui/theme.cpp` lines 23-50 and the new
`themed` functions, `gui/ribbon.cpp` lines 29-96 and 120-197,
`gui/fluid/browseroverlay.cpp` lines 85-90, `gui/shell.cpp` lines 834-845,
and the list of `Theme::icon(` call sites
(`rg -n "Theme::icon\(" gui --glob "!verify_*"`).

**Allowed edits:** `gui/ribbon.cpp`, `gui/fluid/browseroverlay.cpp`,
`gui/shell.cpp`, `gui/fluid/designworkspace.cpp`, `gui/docktitle.cpp`,
`gui/viewporthud.cpp`, other files from the call-site list only where an
icon follows the text colour, `gui/verify_visualfixes.cpp`.

**Implementation.**

1. Replace `setIcon(Theme::icon(name))` with `Theme::themed(object, name)`
   for every QAction, QToolButton and QPushButton whose icon follows the
   text colour: the ribbon workspace button, the quick actions
   (save/undo/redo), every ribbon group action (`menu->addAction(...)`:
   create the action, then `Theme::themed(action, spec->icon)`), the
   collapsed group button (`Theme::themed(collapsed, firstSpecIcon)`), the
   Browser collapse button and the Search button.
2. Icons with fixed accent colours (for example `ev-liquid` with
   `#5aa9ff`) also use `themed`: only `currentColor` changes.
3. QTreeWidgetItem icons in the Browser are not widgets: after
   `Theme::apply` in the theme action handler, call `renderDesign()` when
   the Design workspace exists, so the Browser tree and History bar rebuild
   with new icons.
4. Light theme check indicators in the Browser: if the Browser style sheet
   sets an indicator colour, use theme tokens; the indicator must be
   visible on the Light panel (border token).
5. Disabled icons: keep Qt's generated disabled mode; verify by capture.

Route block `VF-19`: in Design with the vane template, switch Dark, Light,
Dark with `setTheme`. After each switch, for 6 ribbon buttons
(`ribbon_design_sketch_new`, `designCreateDomedTank`, `ribbon_save`,
`ribbon_undo`, `ribbonWorkspace`, `browserCollapse`) render the icon pixmap
at 24 px and check that the mean colour of its opaque pixels has a contrast
of at least 3:1 with the ribbon background (`raised` or `window` token).
Capture `VF19-light`, `VF19-dark`. Record that a cold Light launch is a
separate manual check (start with `QSettings` theme `light`) in the report.

**Tests and commands:** build; units `themeContrast`, `themeSelection`;
routes `visual-fixes`, `chrome`, `visual-styles`.

**Completion/commit:** `fix(gui): re-colour ribbon and Browser icons on theme change`.

### Task 20: Give history selection readable contrast

**Tier B; phase VF4. Dependencies:** Tasks 4, 19. Fixes VA-06 (and VP-1 in
the view).

**Read only:** `gui/fluid/historybar.cpp` lines 1-130,
`gui/fluid/browseroverlay.cpp` lines 30-66 (row backing paint), `gui/theme.h`.

**Allowed edits:** `gui/fluid/historybar.cpp`, `gui/fluid/browseroverlay.cpp`,
`gui/verify_visualfixes.cpp`.

**Implementation.**

| Tile state | Fill | Border | Text and icon |
| --- | --- | --- | --- |
| normal | `panel` | 1 px `border` | `text` |
| hover | `raised` | 1 px `border` | `text` |
| selected | `Theme::selectedFill(scheme)` | 2 px `accent` | `Theme::readableOn(fill)` |
| error | normal or selected fill | 1.5 px `error` | `error` on normal; `readableOn` on selected, plus a 6 px `error` dot before the icon |
| suppressed | as above | as above | 50% opacity and strike-out (unchanged) |

1. Paint each tile fill explicitly with the table colours (no
   `Qt::NoBrush`, so Light no longer shows black tiles). Paint the icon with
   `Theme::icon(item.icon, textColour)` so the icon matches the text.
2. Add a 3 px accent bar along the bottom edge of the selected tile as the
   non-colour cue.
3. Empty strip: when there are no items, paint the muted text
   `Feature history appears here` centred (Task 26 may replace it).
4. Browser selected rows: use the same `selectedFill` for the whole row
   (remove the separate bright block at the left edge) and `readableOn`
   for the text.

Route block `VF-20`: select Gas and Drop in both themes; read the selected
tile's fill and text colours from the same functions the painter uses and
check contrast >= 4.5; grab the History bar and check the pixel at the
selected tile's interior (2 px inside) is within 12/channel of the expected
fill. Check that every history tile's icon is not null (VP-1). Captures
`VF20-history-dark`, `VF20-history-light`.

**Tests and commands:** build; units `themeSelection`; routes
`visual-fixes`, `design-layout`, `design-interaction`.

**Completion/commit:** `fix(gui): readable selection in the history bar and Browser`.

### Task 21: Write the chrome spec and apply the small chrome fixes

**Tier B; phase VF4. Dependencies:** Tasks 19, 20. Fixes VA-20, VP-3, VP-4,
VP-5, VP-6.

**Read only:** `gui/ribbon.cpp` lines 18-110 and 159-241, `gui/docktitle.cpp`,
`gui/fluid/designpanels.cpp` lines 22-45, `gui/fluid/designworkspace.cpp`
lines 440-450, `gui/viewporthud.cpp` lines 1-60.

**Allowed edits:** new `planning/gui/chrome-spec.md`; `gui/ribbon.cpp`,
`gui/theme.cpp` (style sheet only), `gui/docktitle.cpp`,
`gui/fluid/designpanels.cpp`, `gui/fluid/designworkspace.cpp`,
`gui/verify_visualfixes.cpp`.

**Implementation.**

1. Write `planning/gui/chrome-spec.md` (at most 80 lines) with this table
   and the rules under it:

| Element | Rest | Hover | Active / selected | Disabled |
| --- | --- | --- | --- | --- |
| Ribbon task tab | text `muted`, no fill | text `text`, fill `raised` | text `text`, 2 px `accent` underline | `muted` at 50% |
| SKETCH contextual tab | text `finish` | as task tab | `finish` underline | - |
| Dock tab | text `muted` | fill `raised` | fill `panel`, 2 px `accent` top line | - |
| HUD button | icon `text` | fill `raised` | fill `selectedFill` | Qt disabled icon |
| History tile | Task 20 table | | | |
| Browser row | no fill | fill `raised` | `selectedFill` + `readableOn` | `muted` |

   Rules: task names in Title case in docks and UPPER case only on ribbon
   tabs; icon sizes 16 (tabs, Browser), 20 (HUD), 22 (ribbon); spacing as
   in the plan's visual contract; workspace switch reads
   `Design workspace ▾` in Design and `Explore / Evolve ▾` in Explore.
2. Ribbon: replace `#2a3344` (group divider) with the `border` token and
   `#7ee2b2` (SKETCH tab) with the `finish` token; apply the task-tab
   states through the application style sheet in `Theme::apply`
   (`QTabBar#designRibbonTabs::tab` rules), so they update on a live switch.
3. VP-4: collapsed group buttons reserve the menu indicator width the same
   way the group labels do (reuse the measured `indicator` value:
   `padding-right: indicator+6`, `menu-indicator` subcontrol position).
4. VP-5: dock icons `ev-fluids` (Fluid setup), `ev-mesh` (Mesh), `ev-run`
   (Study), `ev-results` (Results), registered with `Theme::themed`/the
   dock `themeIcon` property.
5. VP-6: the ribbon document label shows the file name when the design is
   saved, otherwise `<design name> — unsaved` (or `Untitled — unsaved`).
6. Workspace button text: `Design workspace` (the `DESIGN` tab stays).

Route block `VF-21`: capture Explore and Design top bars in both themes
(`VF21-chrome-<theme>-<workspace>`); check the collapsed INSPECT/STUDY
button text rectangle does not intersect its menu indicator rectangle
(from `QStyle::subControlRect`) when collapsed at 1000x768; check dock
window icons differ between Fluid setup, Study and Results; check the
document label for the unsaved vane template contains `Zero-thickness vane
tank — unsaved`.

**Tests and commands:** build; units `ribbonModel`, `themeContrast`; routes
`visual-fixes`, `chrome`, `visual-styles`, `design-layout`.

**Completion/commit:** `feat(gui): apply the shared chrome spec to ribbon and docks`.

### Task 22: Separate the Search label from its shortcut

**Tier A; phase VF4 checkpoint. Dependencies:** Task 19. Fixes VA-19.

**Read only:** `gui/shell.cpp` lines 140-172.

**Allowed edits:** `gui/shell.cpp`, `gui/verify_visualfixes.cpp`,
`planning/gui/validation/VF4.txt` (new).

**Implementation.** Replace the `ribbonSearch` QPushButton construction
(from `auto ribbonSearch = new QPushButton("Search actions");` through
`cornerLayout->addWidget(ribbonSearch);`) with:

```cpp
    auto ribbonSearch = new QToolButton;
    ribbonSearch->setObjectName("ribbonSearch");
    ribbonSearch->setAutoRaise(true);
    ribbonSearch->setFixedWidth(270);
    ribbonSearch->setAccessibleName("Search actions (Ctrl+Shift+A)");
    ribbonSearch->setToolTip("Search actions (Ctrl+Shift+A)");
    auto searchLayout = new QHBoxLayout(ribbonSearch);
    searchLayout->setContentsMargins(8, 0, 8, 0);
    searchLayout->setSpacing(8);
    auto searchIcon = new QLabel;
    searchIcon->setObjectName("ribbonSearchIcon");
    searchIcon->setProperty("themeIcon", "ev-search");
    searchIcon->setPixmap(Theme::icon("ev-search").pixmap(16, 16));
    auto searchText = new QLabel("Search actions");
    searchText->setObjectName("ribbonSearchText");
    auto searchHint = new QLabel("Ctrl+Shift+A");
    searchHint->setObjectName("ribbonSearchHint");
    // Disabled text is the muted token (Theme::apply), and follows a live switch.
    searchHint->setEnabled(false);
    for (auto label : {searchIcon, searchText, searchHint})
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
    searchLayout->addWidget(searchIcon);
    searchLayout->addWidget(searchText);
    searchLayout->addStretch();
    searchLayout->addWidget(searchHint);
    connect(ribbonSearch, &QToolButton::clicked, this, &Shell::openActionSearch);
    cornerLayout->addWidget(ribbonSearch);
```

`Theme::apply` already refreshes QLabel pixmaps that carry `themeIcon`.
Run `rg -n "ribbonSearch" gui` first: if any code casts it to
`QPushButton`, change that cast to `QAbstractButton`.

Route block `VF-22`: in both workspaces and both themes check
`ribbonSearchText` and `ribbonSearchHint` geometries do not intersect and
are at least 8 px apart; clicking `ribbonSearch` opens the action search
(the existing search dialog object is visible) and Escape closes it; the
accessible name is unchanged.

Phase checkpoint: all units, VF4 routes, factor 2 run, `VF4.txt`, stop for
approval with Dark/Light pairs.

**Tests and commands:** build; routes `visual-fixes`, `chrome`, `actions`.

**Completion/commit:** `fix(gui): space the Search label and its shortcut`.

### Task 23: Give Explore task panels the right column

**Tier B; phase VF5. Dependencies:** Task 2. Fixes VA-09.

**Read only:** `gui/inspector.cpp` lines 95-125 (Selection dock),
`gui/shell.cpp` lines 470-480 (initial sizes), `gui/workflow.cpp` lines
395-410, `gui/evolution.cpp` lines 160-200 and 380-410, `gui/mesh.cpp`
lines 300-330.

**Allowed edits:** `gui/inspector.cpp`, `gui/shell.cpp`, `gui/evolution.cpp`,
`gui/mesh.cpp`, `gui/analysis.cpp`, `gui/verify_visualfixes.cpp`.

**Implementation.**

1. After all right-area docks exist, tabify `selectionDock` with
   `inspectorDock` (the right task stack), so it is one more tab. Keep
   `inspectorDock` raised at start.
2. Initial sizes: Console `resizeDocks({consoleDock},{180},Qt::Vertical)`;
   right column width 360. `initialLayout` is captured after this, so
   Window > Reset layout gives the new default. Saved user layouts are not
   overwritten; README notes that Reset layout applies the new default once.
3. Evolution: move the run controls (run count, Run, Step, Stop and the
   convergence options) to the top of the page; put "Published solver
   state" in a collapsible section (a checkable QToolButton header with an
   arrow, collapsed by default, state kept for the session in a member).
   Keep object names.
4. Mesh: whole-model operations (refine, equiangulate, average, …) first;
   counters as one compact line at the top (`V 14 · E 36 · F 24`),
   detailed counters in a collapsed section.
5. Analysis: the introductory paragraph becomes one muted line with a
   `Manual` link; quantities start immediately below.

Route block `VF-23`: Window > Reset layout at 1280x800; Selection is
tabified with Inspector (`shell.tabifiedDockWidgets(inspectorDock)`
contains it); open Evolution and check the Run button (find its object
name with `rg -n "setObjectName" gui/evolution.cpp`) is inside the visible
region of the dock without scrolling; same for Mesh's refine button; the
Console input is visible. Captures `VF23-evolution`, `VF23-mesh` at
1280x800 and 1600x960.

**Tests and commands:** build; routes `visual-fixes`, `evolution`, `mesh`,
`selection`, `usability`, `workflow`.

**Completion/commit:** `fix(gui): show Explore task controls on entry`.

### Task 24: Fit Explore forms to the dock width

**Tier B; phase VF5 checkpoint. Dependencies:** Tasks 2, 7, 23. Fixes VA-10
and the Explore part of VA-18.

**Read only:** the scroll-area construction lines found by
`rg -n "new QScrollArea" gui/evolution.cpp gui/analysis.cpp gui/model.cpp gui/display.cpp gui/checkpoints.cpp gui/mesh.cpp gui/files.cpp gui/inspector.cpp`
(20 lines around each), `gui/display.cpp` lines 170-230 (Manual links),
`gui/inspector.cpp` lines 95-140.

**Allowed edits:** those eight files, `gui/verify_visualfixes.cpp`, and route
files whose visible-text assertions change (see Global Constraints).

**Implementation.**

1. For each of the eight panels: `Responsive::makeVerticalScroll(scroll)`
   and `Responsive::tame(page, scroll->viewport())` after the page is
   built. Panels rebuilt later call `tame` again after rebuilding.
2. Manual links: each `Manual: <anchor>` QLabel shows `Manual` with the
   anchor in its tooltip, right-aligned in its row. Keep the href.
3. Long exact data (file paths, expressions) stays in selectable labels
   with `keepWhole` set and `Qt::ElideMiddle` through `QFontMetrics::elidedText`,
   full text in the tooltip.
4. Inspector: keep State, Representation, Model type, Space dimension and
   the counts at the top; move `Generation / revision` and `Real format`
   into a collapsed `Engine details` section (VA-18).

Route block `VF-24`: Reset layout at 1280x800 and 1600x960; for Evolution,
Analysis, Model, Display, Checkpoints, Mesh, Files and Inspector, raise the
dock and run `noFormOverflow`. Captures `VF24-<panel>` at 1280x800.

Phase checkpoint: all units, VF5 routes, factor 2 run, `VF5.txt`, approval.

**Tests and commands:** build; routes `visual-fixes`, `evolution`, `mesh`,
`model`, `analysis`, `display`, `checkpoints`, `files`, `selection`.

**Completion/commit:** `fix(gui): wrap Explore panel text instead of scrolling sideways`.

### Task 25: Turn Study into a stepper with one next action

**Tier B; phase VF6. Dependencies:** Tasks 6, 11, 14. Fixes VA-16.

**Read only:** `gui/fluid/designpanels.cpp` lines 541-601,
`gui/fluid/lifecycle.h`, `gui/actions.cpp` lines 2580-2620 (STUDY ribbon
titles).

**Allowed edits:** `gui/fluid/designpanels.cpp`, `gui/verify_visualfixes.cpp`.

**Implementation.** Keep every button object name and handler.

1. Top: a status card `designStudyCard` (raised fill, radius 6, padding 12):
   the stage chip (`stageLabel`), the `designStudyStatus` text, and one
   primary button `designStudyNext` labelled `nextStep(facts).label` that
   runs `nextStep(facts).actionId` (through `runDesignAction` for `design.*`
   ids and `updateFluidReport()` for `fluid.report`). The primary button
   uses the accent fill with `Theme::readableOn(accent)` text; when it is
   Stop it uses the error fill with `Theme::readableOn(error)` text.
   Hidden when the action id is empty.
2. Then three sections with bold muted headers:
   **1 Prepare**: Generate, Preview (side by side in a FlowLayout).
   **2 Run**: Apply, Solve, Stop (side by side). Stop is enabled only while
   running and shows the error token text when enabled.
   **Advanced**: Sweep…, Run sweep, Detach to element editor, and the sweep
   next-step label from Task 14.
3. Settings (Refinements, Iterations per stage, Convergence tolerance)
   follow under a **Solver settings** header.
4. Button titles match the STUDY ribbon titles from the registry
   (`Actions::find(id)->title`), so the two arrangements use one vocabulary.

| Stage | Primary button |
| --- | --- |
| Empty | hidden |
| Not saved | Save |
| Not applied / Changed since Apply | Apply |
| Applied | Solve |
| Running | Stop |
| Reported | Update report |

Route block `VF-25`: for the six stages reached in Task 11's sequence,
check `designStudyNext` text matches the table, that clicking it in the
Not applied stage starts Apply (status becomes `Validating before Apply...`)
and that no command was sent for any stage change except the explicit
click. Captures `VF25-study-<stage>`.

**Tests and commands:** build; units `designLifecycle`; routes
`visual-fixes`, `fluid-results`, `fluid-sweep`, `design-commands`.

**Completion/commit:** `feat(gui): show Study as a stepper with one next action`.

### Task 26: Offer a start card in an empty Design

**Tier B; phase VF6. Dependencies:** Tasks 16, 20. Fixes VA-17.

**Read only:** `gui/fluid/historybar.cpp` lines 95-115,
`gui/fluid/designworkspace.cpp` lines 425-445 and 742-800, the template
dialog code (`rg -n "new_template" gui/fluid/designpanel.cpp`, 40 lines).

**Allowed edits:** new `gui/fluid/startcard.h`, `gui/fluid/startcard.cpp`;
`gui/CMakeLists.txt`, `gui/shell.h`, `gui/fluid/designworkspace.cpp`,
`gui/fluid/historybar.cpp`, `gui/verify_visualfixes.cpp`.

**Implementation.**

1. `StartCard` (QFrame child of `viewportCentre`, object name
   `designStartCard`, raised fill at 94% opacity, radius 8, padding 16,
   width 360): title `Start a design`, three buttons in a column, each with
   an icon and a muted one-line description:
   `Sketch on a plane` (`design.sketch_new`, `ev-sketch`),
   `Create a solid` (opens the CREATE group menu or runs
   `design.create_domed_tank` if no menu route exists; note which in the
   report), `Start from a template` (`design.new_template`, `ev-library`;
   its description counts the entries returned by the template list in
   `fluid/templates.cpp`, for example `Sessile drop, tanks, vanes and 12 more.`).
   A flat `Dismiss` link hides it for the session.
2. Shown only when the design has no features, sketches and datafile text,
   and Design is active. Hidden as soon as content exists. Placement:
   centred in the unobscured rectangle from Task 16's insets; add it to the
   overlay request as a centre item that other overlays do not need to
   avoid (it hides when sketching starts).
3. History bar: when empty, the strip height shrinks to 36 px and shows
   `Features you add appear here, in build order.` (muted, centred).
   `historyReserve()` follows the shrunk height.

Route block `VF-26`: new untitled design at all three sizes: card visible,
centred, not colliding with Browser or HUD; each button triggers its action
(sketch plane chooser appears; template dialog opens and is cancelled);
after a sketch exists the card is hidden; Dismiss hides it until Design is
re-entered in a new session. Captures `VF26-empty-<w>x<h>`.

**Tests and commands:** build; routes `visual-fixes`, `design-start`,
`design-layout`, `sketch`.

**Completion/commit:** `feat(gui): add a start card to the empty Design view`.

### Task 27: Close out documentation, regressions and the package

**Tier B; phase VF6 checkpoint. Dependencies:** Tasks 1-26.

**Read only:** `gui/README.md` Design and Explore sections (find with
`rg -n "^#" gui/README.md`), `gui/user-guide.html` matching sections,
`planning/gui/STATUS.md` lines 1-30, `packaging/windows/stage.ps1` usage
header.

**Allowed edits:** `gui/README.md`, `gui/user-guide.html`,
`planning/gui/STATUS.md`, `planning/gui/validation/VF6.txt` (new),
`planning/gui/reviews/2026-10-18/HANDOFF.md` (status line only),
`gui/commands/coverage.csv` only if a row changed.

**Implementation.**

1. Document the user-visible changes: historical reports and CSV
   provenance lines; the applied-model label and the Design stage chip;
   ribbon tab and dock linking; the Study stepper; the start card; the
   Explore Selection tab and "Reset layout once"; Copy value in Results.
2. Run all units, the full regression inventory
   (`regressions.ps1` without `-Routes`), the visual-fixes route at factor
   2, `planning/gui/validation/24-numerical.py` (numbers must be
   unchanged: this plan changes no numerical path), and
   `V14-coverage.py` (expect no change).
3. Build the package with `packaging/windows/stage.ps1` into a local
   folder (`build-package-visual-fixes`). Do not publish it and do not run
   `selftest.ps1` unless the user approves replacing the installed copy.
4. Write `VF6.txt` with counts and capture names. Update the top paragraph
   of `STATUS.md` (implemented, evidence links, open items) and add one
   status line at the top of the audit `HANDOFF.md`:
   `Fixed by D-211 (visual audit fix plan); see VF1-VF6 receipts.`
5. Stop for the user's final approval.

**Tests and commands:** everything in step 2.

**Completion/commit:** `docs(gui): document the visual audit fixes and record VF6`.

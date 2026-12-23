# Zero-thickness vanes implementation plan

Prepared 2026-10-16 for native Surface Evolver, Qt 6.8.3 / GCC 13.1.0.
**Status (2026-10-18): Tasks 1-22 implemented on branch `zero-vanes`;
final user acceptance and independent review pending.** Evidence:
[ZV1](../validation/ZV1.txt), [ZV2](../validation/ZV2.txt), [ZV3](../validation/ZV3.txt),
[ZV4](../validation/ZV4.txt). Phase A is accepted (D-205/D-206);
the workflow is selected (D-207). This plan replaces Phase C's older ring-only
instructions in [the ring handoff](../validation/PT2-ring-handoff.md).
Use [zero-vanes-prompts.md](zero-vanes-prompts.md) for execution and review.

Goal: sketch a vane outline in its plane, assign Obstacle with Thickness
"Zero (vane)", derive sector locks and window constraints, extrude a Gas annulus,
choose its connectivity in a seed map, and compare valid liquid-centroid z states
across disposable-engine seed sweeps. Finite plates retain their existing path.
No separate Split operation or Browser Seeds group is introduced.

## Execution and evidence

Run Tasks 1-22 sequentially in fresh bounded sessions. No subagents unless the
user explicitly asks. A controller can prepare briefs without delegation:

`scripts/sdd/task-brief.ps1 -Task N -Plan planning/fluid/archive/2026-10-16-zero-thickness-vanes-plan.md -Workspace .sdd/zero-vanes`

The extracted task plus appended Global Constraints is the worker's full brief.
Each task repeats its consumed interfaces; read ranges are snapshots of this
checkout, so relocate a named symbol with rg if earlier tasks move it. Do not
read the entire plan, giant source files, parser outputs or all test transcripts.
Tier A means complete transcribed code; B means bounded wiring; C means new
algorithm/lifecycle/UI behavior with explicit acceptance cases. All tiers target
GPT-6.1 Sol medium effort. Split C work into the listed local steps and request
missing context for a concrete mismatch; do not silently redesign or change model.

The earlier handoff reports 500K default/~1M maximum context and 128K output.
Those are historical working assumptions, not independently verified service
limits. Work well below them: <=600 source lines per read batch, one task per
session, <=12,000 tool-output tokens (prefer <=4,000), filtered builds, one named
unit suite per iteration, compact checks and report. A long Tier A brief is a
transcription artifact; read its header, source and tests in separate batches.

The drafts were previously compiled and passed 61 checks (20/25/16), according
to the complete [draft handoff](zero-vanes-draft/HANDOFF.md). This planning pass
does not claim to have recompiled them or verified Tasks 5-7. The CLI rerun receipt
is [probe results](../validation/ZV-plan-probe.md); distinguish its outcome from
the draft unit evidence and the future full-generator gates.
The planning probe agrees in energy but fails mesh/convergence validity; this
is a known ZV1 blocker to diagnose, not a passing generated-physics result.

Before implementation: inspect git status. User-owned uncommitted work includes
D-204 and the Phase A records. The user must first commit or stash that work;
do not stage/revert/stash it yourself. Then create branch zero-vanes. Planning
changes in this pass remain uncommitted. Task commit instructions below apply
only when implementation is authorized on that prepared branch.

| Phase | Tasks | Deliverable | Checkpoint |
| --- | --- | --- | --- |
| ZV1 | 1-9 | records, pure units, complete generator, CLI numerics | ZV1.txt, hand equivalence and honest numerical status |
| ZV2 | 10-15 | thickness/extent controls, clipped scene, seed map | real-window captures at factors 1/1.5/2 |
| ZV3 | 16-21 | audited multi-seed sweeps, results, template/guide | cancellation, isolation, row/range evidence |
| ZV4 | 22 | coverage, full regressions, numerical replay, package | final review and acceptance packet |

| Task | Tier | Task | Tier |
| --- | --- | --- | --- |
| 1 records | B | 2 VaneSet | A |
| 3 seam seed | A | 4 seam program | A |
| 5 freebody branch | B | 6 extent geometry | B |
| 7 generator | C | 8 equivalence | B |
| 9 CLI gate | B | 10 obstacle Properties | B |
| 11 Extrude controls | B | 12 scene | B |
| 13 seed map | C | 14 Gas Properties | B |
| 15 Design route | B | 16 audit/results model | B |
| 17 Sweep configuration | B | 18 seed runner | C |
| 19 Results UI | B | 20 template/guide | B |
| 21 sweep route | B | 22 release checks | B |

## Global Constraints

These rules and command recipes are appended to every task brief.

- Read AGENTS.md and gui/AGENTS.md; preserve CLAUDE.md/Claude configuration.
  D-205 through D-209 are binding. No edits under src/, to the bridge, or to
  protocol v1 in this plan. A real incompatibility needs a documented ruling.
- Engine numbers remain authoritative; Design geometry is local preview only.
  Applied-model changes go through Shell::dispatch(command, origin). A seed
  runner owns private Engine objects and a logged dispatcher for their commands;
  it never reloads or submits to Shell's applied engine (D-208).
- Every document mutation uses Shell::applyDesignEdit(after, what, mergeId).
  Dialog previews use previewDesign; Cancel edits nothing, OK gives one Undo.
  Seed-map hover/focus are presentation, clicks are one document edit.
- JSON format_version stays 1. Missing thickness means finite; missing extent
  means distance; missing seed_state means ringState(count); missing variants
  means standardSeeds(count); pushSteps defaults to 30. Write new keys only when
  non-default. Existing designs/templates serialize unchanged. Do not silently
  repair malformed saved seed states. Preserve existing half_thickness when
  switching modes so returning to Finite restores it.
- v1 zero-vane scope: dimensionless, one active fixed-volume Gas Extrude annulus,
  one active DomedTank, one active radial zero obstacle, >=2 copies, coaxial
  tank/extrusion/copy axis, one rectangular opening clipped by the tank section.
  No mixed finite plate obstacles, arbitrary multiple openings, open profiles,
  extra physical fluids/bodies or silent fallback to thick plates. Refuse with
  a feature-named actionable reason. Ghosts/construction geometry may remain.
- Geometry uses explicit frames and length units once. The tank stays constraint
  label 1; generated identifiers zv_lock_*, zv_plane_*, zv_win_*, zv_height are
  legal labels. Per-element constraints on vertices/edges/facets are essential
  for inheritance. Check orientation on every triangle, closed manifold, positive
  signed volume and chi (ring 0; supported connected open seed 2).
- No fluid_obstacle_refine/check/guard for zero vanes; keep those for finite plates.
  Typed generated Program text only. FLUID_SWEEP remains exactly 14 comma-separated
  fields including marker; audit is a separate FLUID_SEAM_AUDIT with 19 fields.
- Keep CLI stdin command lines <=190 characters: the legacy command response
  buffer is 200 bytes. Put long generated procedures in the datafile and split
  endpoint prints, as the planning rerun receipt does; preserve original inputs.
- Freeze numerical tolerances before running: reference agreement 0.5% relative
  energy and 0.01 RD absolute liquid centroid z; generated engine vs identical
  fresh CLI schedule 1e-12 relative energy. Report volume target/residual and
  constraints, topology, mesh, wall/collapse/convergence status independently.
  No tolerance adjustment or calling an incomplete/invalid row passing.
- Validity follows V25c: constraint residual 1e-8, volume relative error <=1e-7,
  no degenerate facets <=1e-12, edge ratio <=10, area ratio <=100, converged,
  correct chi, no wall contact or collapsed crossing, area >=0.998 free sphere,
  buoyancy sign when Bo>0. Draft mesh floor is 0.75*meshTarget; for reference
  acceptance also require >=3000 facets. Keep both checks explicit.
- Range = min/max valid post-push states for the same fill and Bond. Baseline,
  pending, failed, stopped or malformed rows are visible but excluded. If no
  push is requested label a baseline-only summary explicitly; it is not V25c's
  post-push range. No valid members => unresolved, never interpolate over it.
- Use Theme tokens, not hard-coded dark-only palettes. All sizes below are logical
  pixels. No new dependency. Explicitly list new cpp files on GUI/unit targets.
  Work on one task, no unrelated cleanup, preserve first failed evidence.
- Each executable task builds both native targets, runs native CLI smoke and
  affected real-window routes once available (see gate matrix below). Compact
  tracked evidence only; raw logs/captures under build-zero-vanes/ are untracked.
  git diff --check is mandatory. Never commit unrelated pre-existing work.

Commands (PowerShell 5.1, repository root; inspect exit codes before filtering).
Run Native and GUI in separate shells, so the two compiler runtimes do not mix:

```powershell
# Native shell; preserve the established build-native TDM-GCC cache.
$env:PATH="C:/Users/Henry/TDM-GCC-64/bin;$env:PATH"
$env:EVOLVERPATH="$PWD/fe;$PWD/doc"
New-Item -ItemType Directory -Force build-zero-vanes | Out-Null
cmake --build build-native --parallel 2 *> build-zero-vanes/native-build.log
$code=$LASTEXITCODE
Get-Content build-zero-vanes/native-build.log -Tail 40
if ($code -ne 0) { throw "Native build failed: $code" }
cmake "-DEVOLVER_EXECUTABLE=$PWD/build-native/bin/evolver.exe" -P scripts/smoke.cmake *> build-zero-vanes/smoke.log
$code=$LASTEXITCODE
Get-Content build-zero-vanes/smoke.log -Tail 20
if ($code -ne 0) { throw "Smoke failed: $code" }
# The explicit executable override keeps the native smoke on this cache.
```

```powershell
# GUI shell; existing pinned cache build-21-gui. Exact setup: gui/README.md:724-768.
$env:PATH="C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
$env:EVOLVERPATH="$PWD/fe;$PWD/doc"
New-Item -ItemType Directory -Force build-zero-vanes | Out-Null
cmake --build build-21-gui --target evolver-gui evolver-gui-unit --parallel 2 *> build-zero-vanes/gui-build.log
$code=$LASTEXITCODE
Select-String build-zero-vanes/gui-build.log -Pattern 'error:|warning:|Built target' | Select-Object -Last 40
if ($code -ne 0) { Get-Content build-zero-vanes/gui-build.log -Tail 40; throw "GUI build failed: $code" }
# Substitute the task's exact suite for SUITE; zero selected suites is a failure.
& build-21-gui/gui/bin/evolver-gui-unit.exe SUITE *> build-zero-vanes/unit-SUITE.log
$code=$LASTEXITCODE
Select-String build-zero-vanes/unit-SUITE.log -Pattern '^FAIL|suites,|passed,|failed'
if ($code -ne 0) { throw "Unit failed: $code" }
git diff --check
if ($LASTEXITCODE -ne 0) { throw 'Diff whitespace failed' }
```

Run affected routes with the existing runner (one call, filtered summary):

```powershell
& planning/gui/validation/regressions.ps1 -Build build-21-gui -Engine build-native/bin/evolver-engine.exe -Routes fluid-sweep,design-commands -Parallel 1 -Retry 0 -Out build-zero-vanes/affected -Summary build-zero-vanes/affected.txt *> build-zero-vanes/affected.log
$code=$LASTEXITCODE
Get-Content build-zero-vanes/affected.txt
if ($code -ne 0) { Get-Content build-zero-vanes/affected.log -Tail 40; throw "Routes failed: $code" }
```

Gate matrix (use exact registered names from regression-routes.txt; a missing
name is a brief defect to resolve, not a skipped pass): Tasks 2-4 units and
fluid-sweep; 5-9 tank-reference, fluid-physics, fluid-sweep; 10-14 design-commands,
design-layout, fluid-walls plus fluid-vanes once Task 15 registers it; 15
fluid-vanes plus those three; 16-19 fluid-sweep, fluid-results, fluid-vanes;
20 fluid-templates, tank-reference, fluid-vanes; 21 those plus fluid-sweep and
fluid-results; 22 full inventory. Run all units at checkpoints and before final
release, not repeatedly on unchanged code between tasks.

Visual contract copied into affected tasks below: dark window #1b1e24, panel
#22262e, raised #2b3039, border #3a404b, text #e6e9ef, muted #a3abb8, accent
#4c9aff, selection #ffd21a, warning/caps #f5a524, error #f05252, seam #39c5bb,
obstacle #ffb454 alpha .40, fluid #4b9cdb alpha .55, finish #3ecf8e. Pin Dark
and Legacy for pixel evidence, sample fill interiors >=2 physical px from
edges; compare alpha-composited expected RGB within 12/channel. Assert actual
DPR and record requested QT_SCALE_FACTOR separately; do not claim DPR 1 if
Windows 150% makes it 1.5. Real exposed off-desktop hardware OpenGL only.

Every task report lists files, commit or no-commit reason, commands and actual
counts, numerical values/tolerances, failures and blockers. At Tasks 9/15/21/22
prepare the concrete packet, record review, then pause for user checkpoint
approval before the next phase. Capture approval is distinct from numerical
acceptance and release. No merge, push, publishing or user installation.

## Review Focus

Check frame/unit conversion, target volume, seam/cap orientation and inheritance;
typed Program symbol binding; strict streaming row/audit association; bounded
engine lifecycle and cancellation; isolation from the applied model; default
JSON compatibility; accessible map input and one-edit Undo; actual-DPR capture
honesty. Draft unit success is not evidence of full-generator physics success.

## Tasks

### Task 1: Record workflow and continuation contracts

**Tier B; phase ZV1. Dependencies:** planning baseline.

**Read only these ranges** (plus appended Global Constraints):

- `planning/fluid/archive/zero-vanes-draft/HANDOFF.md:1-119`
- `planning/gui/DECISIONS.md:4337-4437`
- `planning/gui/STATUS.md:1-28`
- `planning/fluid/validation/PT2-ring-handoff.md:1-45`

**Allowed edits:** planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/fluid/validation/PT2-ring-handoff.md; this plan and prompts only if correcting a demonstrated mismatch.

**Rules and implementation:**

D-207 selects sketch-in-vane-plane Obstacle + Zero (vane) and the Gas seed map
(no Split or Browser Seeds group). D-208 requires fresh disposable engines per
seed, logged shared dispatch semantics and separate 19-field audits; applied
model stays intact. D-209 requires typed Program imports and the existing optional
display arrays, with no protocol additions. These entries and continuation links
are written by this planning pass: inspect and retain them, do not duplicate or
renumber them. Preserve D-204/D-205/D-206 and their evidence. Update stale active
"choose workflow/Phase A only" pointers, marking older Phase C text historical.
Check the probe receipt; a failed rerun stays visible and blocks ZV1 numerical
acceptance, while implementation can diagnose it. Record branch baseline and
draft hashes in the ledger.

**Tests and commands:** Documentation-only: validate links, headings and git diff --check; no rebuild.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-1-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `docs: record zero-vane workflow and execution contracts`. Do not advance past a failing required gate.

### Task 2: Transcribe VaneSet and window derivation

**Tier A; phase ZV1. Dependencies:** Tasks 1-1.

**Read only these ranges** (plus appended Global Constraints):

- `gui/tests/unit.h:1-32`
- `gui/CMakeLists.txt:1-100`
- `gui/fluid/containment.h:1-24`

**Allowed edits:** gui/fluid/vaneset.h, gui/fluid/vaneset.cpp, gui/tests/test_zerovanes.cpp, gui/CMakeLists.txt.

**Rules and implementation:**

Create gui/fluid/vaneset.h and .cpp from the complete code below. Create
gui/tests/test_zerovanes.cpp using the complete test segment below; preserve
earlier suites and keep only one copy of the common helpers/includes. Each new
header include appears only once. Task 2's helper block deliberately excludes
future source headers; Tasks 3/4 add their own headers. List the new logic source
on both GUI and unit targets, and the test file on the unit target once.
Do not add the throwaway zz_seamemit.cpp to production or the unit target.

Frame: copy k rotates e1 by 2*pi*k/count around the axis; (s,t) maps to
point+direction(k)*s+axis*t. The homework opening is s=[.15,1], t=[-.6,.95].
Expected locks: y,x,-x,-y; planes y,x (opposites reuse); radial windows
(x-.15)*(1-x), (y-.15)*(1-y), (-x-.15)*(1+x), (-y-.15)*(1+y);
height (.95-z)*(z+.6). Refuse a plane not containing the axis, outline spanning
both half-planes, count<2, non-coaxial container, or non-rectangular opening.

These are complete copied interfaces and implementations, not pseudocode.
Read in batches: header; cpp lines 1-220; remaining cpp; then tests.
Draft source byte hashes at planning time:
vaneset.h 78aae98183a4670f25a9163d840ff1f0d5da1df975aa33125adbaf4facdf43ff;
vaneset.cpp 8e57da5c5bd181fb3e371b2819ca1a212d660518c6381d517244c400fdff471a.

#### gui/fluid/vaneset.h
```cpp
#pragma once
#include "containment.h"
#include "obstacle.h"
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>
#include <optional>
namespace Fluid {
// D-206/D-207: radial zero-thickness vanes, in model units. A vane lies in
// a half-plane through the copy axis; copy k is copy 0 turned by
// 2*pi*k/count about the axis. (s, t) are the radial and axial coordinates
// of one half-plane: x = point + direction(k)*s + axis*t.
struct VaneWindow {
    double s0 = 0;   // inner radial edge of the opening
    double s1 = 0;   // the container's largest radius
    double t0 = 0;   // lower axial edge
    double t1 = 0;   // upper axial edge
};
struct VaneSet {
    Vec3 point;
    Vec3 axis{0, 0, 1};
    Vec3 e1{1, 0, 0};                    // radial direction of copy 0
    Vec3 e2{0, 1, 0};                    // axis x e1
    int count = 0;
    QVector<QVector<QPointF>> pieces;   // convex vane pieces in (s, t), counter-clockwise
    VaneWindow window;
};
struct VaneConstraint {
    QString name;
    QString expression;                 // the constraint is expression = 0, or expression >= 0
    bool nonnegative = false;
};
struct VaneConstraints {
    QVector<VaneConstraint> list;       // distinct, in emission order
    QVector<QStringList> sectorLocks;   // per sector k, between copies k and k+1
    QVector<QStringList> seam;          // per copy k: plane, radial window, axial window
    QStringList planes;                 // per copy k
    QStringList radial;                 // per copy k
    QString axial;
};
QString shortest(double);
QString linearText(Vec3 coefficients, double constant);
Vec3 vaneDirection(const VaneSet &, int copy);
Vec3 vaneNormal(const VaneSet &, int copy);
QString vaneLabel(const VaneSet &, int copy);
std::optional<VaneSet> radialVanes(const PlateObstacle &, Vec3 axisPoint, Vec3 axisDirection, int count, QString *error);
// The convex half-section {s >= 0, inside} of a container coaxial with the vanes, counter-clockwise in (s, t).
std::optional<QVector<QPointF>> sectionPolygon(const VaneSet &, const Containment &, int samples, QString *error);
// The opening must be the section clipped by one rectangle [s0, s1] x [t0, t1].
std::optional<VaneWindow> vaneWindow(const VaneSet &, const Containment &, QString *error);
VaneConstraints vaneConstraints(const VaneSet &);
QVector<QPointF> clipConvex(const QVector<QPointF> &subject, const QVector<QPointF> &clip);
// One half-plane's vane and opening, clipped by the section (needs set.window).
QVector<QVector<QPointF>> vaneRegion(const VaneSet &, const QVector<QPointF> &section);
QVector<QPointF> windowRegion(const VaneSet &, const QVector<QPointF> &section);
}
```

#### gui/fluid/vaneset.cpp
```cpp
#include "vaneset.h"
#include "vecmath.h"
#include <QMap>
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
double cross2(QPointF o, QPointF a, QPointF b)
{
    return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
}
bool insideConvex(const QVector<QPointF> &polygon, QPointF p)
{
    for (int i = 0; i < polygon.size(); ++i) {
        if (cross2(polygon[i], polygon[(i + 1) % polygon.size()], p) < -1e-12)
            return false;
    }
    return !polygon.isEmpty();
}
bool inVane(const VaneSet &set, QPointF p)
{
    for (const auto &piece : set.pieces) {
        if (insideConvex(piece, p))
            return true;
    }
    return false;
}
std::optional<double> snap(double value, const QVector<double> &candidates, double tolerance)
{
    std::optional<double> best;
    for (double candidate : candidates) {
        const double distance = std::fabs(candidate - value);
        if (distance <= tolerance && (!best || distance < std::fabs(*best - value)))
            best = candidate;
    }
    return best;
}
QString minusConstant(const QString &expression, double constant)
{
    if (constant == 0)
        return expression;
    if (constant > 0)
        return expression + "-" + shortest(constant);
    return expression + "+" + shortest(-constant);
}
QString constantMinus(double constant, const QString &expression)
{
    static const QStringList bare{"x", "y", "z"};
    if (bare.contains(expression))
        return shortest(constant) + "-" + expression;
    if (expression.startsWith('-') && bare.contains(expression.mid(1)))
        return shortest(constant) + "+" + expression.mid(1);
    return shortest(constant) + "-(" + expression + ")";
}
QVector<QPointF> rectangle(double s0, double s1, double t0, double t1)
{
    return {QPointF(s0, t0), QPointF(s1, t0), QPointF(s1, t1), QPointF(s0, t1)};
}
}
QString shortest(double value)
{
    if (value == 0)
        return "0";
    for (int precision = 1; precision <= 17; ++precision) {
        const QString text = QString::number(value, 'g', precision);
        if (text.toDouble() == value)
            return text;
    }
    return QString::number(value, 'g', 17);
}
QString linearText(Vec3 coefficients, double constant)
{
    const double c[] = {coefficients.x, coefficients.y, coefficients.z};
    const QStringList names{"x", "y", "z"};
    QString text;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(c[i]) < 1e-12)
            continue;
        QString term;
        if (std::fabs(c[i] - 1) < 1e-12)
            term = names[i];
        else if (std::fabs(c[i] + 1) < 1e-12)
            term = "-" + names[i];
        else
            term = shortest(c[i]) + "*" + names[i];
        if (!text.isEmpty() && !term.startsWith('-'))
            text += "+";
        text += term;
    }
    if (std::fabs(constant) > 1e-15) {
        if (!text.isEmpty() && constant > 0)
            text += "+";
        text += shortest(constant);
    }
    return text.isEmpty() ? QString("0") : text;
}
Vec3 vaneDirection(const VaneSet &set, int copy)
{
    const double angle = 2 * std::acos(-1.0) * copy / set.count;
    return set.e1 * std::cos(angle) + set.e2 * std::sin(angle);
}
Vec3 vaneNormal(const VaneSet &set, int copy)
{
    return cross(set.axis, vaneDirection(set, copy));
}
QString vaneLabel(const VaneSet &set, int copy)
{
    const Vec3 d = vaneDirection(set, copy);
    const Vec3 axes[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const QStringList names{"x", "y", "z"};
    for (int i = 0; i < 3; ++i) {
        if (norm(d - axes[i]) < 1e-9)
            return "+" + names[i];
        if (norm(d + axes[i] * 1) < 1e-9)
            return "-" + names[i];
    }
    return QString::number(360.0 * copy / set.count, 'g', 6) + QChar(0x00b0);
}
std::optional<VaneSet> radialVanes(const PlateObstacle &plate, Vec3 axisPoint, Vec3 axisDirection, int count, QString *error)
{
    auto fail = [&](const QString &why) -> std::optional<VaneSet> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    if (count < 2)
        return fail("zero-thickness vanes need at least 2 copies");
    const double length = norm(axisDirection);
    if (!(length > 0) || !std::isfinite(length))
        return fail("copy axis must be finite and nonzero");
    VaneSet set;
    set.count = count;
    set.point = axisPoint;
    set.axis = axisDirection * (1 / length);
    const Vec3 normal = unit(plate.n);
    if (std::fabs(dot(normal, set.axis)) > 1e-9)
        return fail("vane plane must contain the copy axis");
    QVector<Vec3> corners;
    double scale = 1;
    for (const auto &piece : plate.pieces) {
        for (const auto &p : piece) {
            const Vec3 x = plate.origin + plate.eu * p.x() + plate.ev * p.y();
            corners.append(x);
            scale = std::max(scale, norm(x - axisPoint));
        }
    }
    if (corners.isEmpty())
        return fail("vane outline is empty");
    if (std::fabs(dot(axisPoint - plate.origin, normal)) > 1e-9 * scale)
        return fail("vane plane must contain the copy axis");
    Vec3 radial = unit(cross(normal, set.axis));
    double low = 0;
    double high = 0;
    for (const auto &x : corners) {
        const double s = dot(x - axisPoint, radial);
        low = std::min(low, s);
        high = std::max(high, s);
    }
    const double tolerance = 1e-9 * scale;
    if (low < -tolerance && high > tolerance)
        return fail("vane outline must lie on one side of the copy axis");
    if (std::max(high, -low) <= tolerance)
        return fail("vane outline has no radial extent");
    if (high <= tolerance)
        radial = radial * -1;
    set.e1 = radial;
    set.e2 = cross(set.axis, set.e1);
    for (const auto &piece : plate.pieces) {
        QVector<QPointF> local;
        for (const auto &p : piece) {
            const Vec3 x = plate.origin + plate.eu * p.x() + plate.ev * p.y();
            local.append(QPointF(dot(x - axisPoint, set.e1), dot(x - axisPoint, set.axis)));
        }
        double area = 0;
        for (int i = 0; i < local.size(); ++i) {
            const QPointF a = local[i];
            const QPointF b = local[(i + 1) % local.size()];
            area += a.x() * b.y() - b.x() * a.y();
        }
        if (area < 0)
            std::reverse(local.begin(), local.end());
        set.pieces.append(local);
    }
    return set;
}
std::optional<QVector<QPointF>> sectionPolygon(const VaneSet &set, const Containment &container, int samples, QString *error)
{
    auto fail = [&](const QString &why) -> std::optional<QVector<QPointF>> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    const double alignment = dot(unit(container.axis), set.axis);
    const Vec3 offset = container.c0 - set.point;
    const double size = std::max(1.0, container.R);
    if (std::fabs(std::fabs(alignment) - 1) > 1e-9 || norm(offset - set.axis * dot(offset, set.axis)) > 1e-9 * size)
        return fail("the vanes' copy axis must be the tank axis");
    if (container.pieces.isEmpty() || samples < 2)
        return fail("the tank has no section");
    const double shift = dot(offset, set.axis);
    const double sign = alignment > 0 ? 1 : -1;
    QVector<QPointF> side;
    for (const auto &piece : container.pieces) {
        for (int i = 0; i <= samples; ++i) {
            const double s = piece.sFrom + (piece.sTo - piece.sFrom) * i / samples;
            double r2 = 0;
            double power = 1;
            for (double coefficient : piece.r2) {
                r2 += coefficient * power;
                power *= s - piece.polynomialOrigin;
            }
            side.append(QPointF(std::sqrt(std::max(0.0, r2)), shift + sign * s));
        }
    }
    if (sign < 0)
        std::reverse(side.begin(), side.end());
    QVector<QPointF> polygon{QPointF(0, side.first().y())};
    for (const auto &p : side) {
        if (std::hypot(p.x() - polygon.last().x(), p.y() - polygon.last().y()) > 1e-12)
            polygon.append(p);
    }
    if (polygon.last().x() > 1e-12)
        polygon.append(QPointF(0, side.last().y()));
    for (int i = 0; i < polygon.size(); ++i) {
        const QPointF a = polygon[i];
        const QPointF b = polygon[(i + 1) % polygon.size()];
        const QPointF c = polygon[(i + 2) % polygon.size()];
        if (cross2(a, b, c) < -1e-9 * size * size)
            return fail("the tank section is not convex");
    }
    return polygon;
}
std::optional<VaneWindow> vaneWindow(const VaneSet &set, const Containment &container, QString *error)
{
    auto fail = [&](const QString &why) -> std::optional<VaneWindow> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    const auto section = sectionPolygon(set, container, 64, error);
    if (!section)
        return std::nullopt;
    double sMax = 0;
    double tMin = section->first().y();
    double tMax = tMin;
    for (const auto &p : *section) {
        sMax = std::max(sMax, p.x());
        tMin = std::min(tMin, p.y());
        tMax = std::max(tMax, p.y());
    }
    const int cells = 400;
    const double ds = sMax / cells;
    const double dt = (tMax - tMin) / cells;
    if (!(ds > 0) || !(dt > 0))
        return fail("the tank has no section");
    double s0 = INFINITY;
    double t0 = INFINITY;
    double t1 = -INFINITY;
    for (int i = 0; i < cells; ++i) {
        for (int j = 0; j < cells; ++j) {
            const QPointF p((i + 0.5) * ds, tMin + (j + 0.5) * dt);
            if (!insideConvex(*section, p) || inVane(set, p))
                continue;
            s0 = std::min(s0, p.x());
            t0 = std::min(t0, p.y());
            t1 = std::max(t1, p.y());
        }
    }
    if (!std::isfinite(s0))
        return fail("the vanes leave no opening");
    QVector<double> sCandidates{0};
    QVector<double> tCandidates{tMin, tMax};
    for (const auto &piece : set.pieces) {
        for (const auto &p : piece) {
            sCandidates.append(p.x());
            tCandidates.append(p.y());
        }
    }
    const auto snappedS0 = snap(s0 - ds / 2, sCandidates, 1.5 * ds);
    const auto snappedT0 = snap(t0 - dt / 2, tCandidates, 1.5 * dt);
    const auto snappedT1 = snap(t1 + dt / 2, tCandidates, 1.5 * dt);
    if (!snappedS0 || !snappedT0 || !snappedT1)
        return fail("the opening's edges must follow vane edges");
    VaneWindow window{*snappedS0, sMax, *snappedT0, *snappedT1};
    for (int i = 0; i < cells; ++i) {
        for (int j = 0; j < cells; ++j) {
            const QPointF p((i + 0.5) * ds, tMin + (j + 0.5) * dt);
            if (!insideConvex(*section, p))
                continue;
            if (std::fabs(p.x() - window.s0) < ds || std::fabs(p.y() - window.t0) < dt || std::fabs(p.y() - window.t1) < dt)
                continue;
            const bool expected = p.x() >= window.s0 && p.y() >= window.t0 && p.y() <= window.t1;
            if (expected == inVane(set, p))
                return fail("the opening between vanes must be one rectangle of the vane plane, clipped by the tank");
        }
    }
    return window;
}
VaneConstraints vaneConstraints(const VaneSet &set)
{
    VaneConstraints out;
    QMap<QString, QString> names;
    int locks = 0;
    int planes = 0;
    int radial = 0;
    auto add = [&](const QString &prefix, int *counter, const QString &expression, bool nonnegative) {
        const QString key = expression + (nonnegative ? "|>=" : "|=");
        if (names.contains(key))
            return names.value(key);
        const QString name = counter ? prefix + QString::number(++*counter) : prefix;
        names[key] = name;
        out.list.append({name, expression, nonnegative});
        return name;
    };
    auto side = [&](Vec3 normal) {
        return linearText(normal, -dot(normal, set.point));
    };
    for (int k = 0; k < set.count; ++k) {
        const int next = (k + 1) % set.count;
        QStringList sector;
        sector.append(add("zv_lock_", &locks, side(vaneNormal(set, k)), true));
        sector.append(add("zv_lock_", &locks, side(vaneNormal(set, next) * -1), true));
        sector.removeDuplicates();
        out.sectorLocks.append(sector);
    }
    for (int k = 0; k < set.count; ++k) {
        Vec3 normal = vaneNormal(set, k);
        const double c[] = {normal.x, normal.y, normal.z};
        for (double value : c) {
            if (std::fabs(value) < 1e-12)
                continue;
            if (value < 0)
                normal = normal * -1;
            break;
        }
        out.planes.append(add("zv_plane_", &planes, side(normal), false));
    }
    for (int k = 0; k < set.count; ++k) {
        const QString s = side(vaneDirection(set, k));
        const QString expression = "(" + minusConstant(s, set.window.s0) + ")*(" + constantMinus(set.window.s1, s) + ")";
        out.radial.append(add("zv_win_", &radial, expression, true));
    }
    const QString t = side(set.axis);
    out.axial = add("zv_height", nullptr, "(" + constantMinus(set.window.t1, t) + ")*(" + minusConstant(t, set.window.t0) + ")", true);
    for (int k = 0; k < set.count; ++k)
        out.seam.append({out.planes[k], out.radial[k], out.axial});
    return out;
}
QVector<QPointF> clipConvex(const QVector<QPointF> &subject, const QVector<QPointF> &clip)
{
    QVector<QPointF> output = subject;
    for (int i = 0; i < clip.size() && !output.isEmpty(); ++i) {
        const QPointF a = clip[i];
        const QPointF b = clip[(i + 1) % clip.size()];
        const QVector<QPointF> input = output;
        output.clear();
        for (int j = 0; j < input.size(); ++j) {
            const QPointF p = input[j];
            const QPointF q = input[(j + 1) % input.size()];
            const double dp = cross2(a, b, p);
            const double dq = cross2(a, b, q);
            if (dp >= 0)
                output.append(p);
            if ((dp >= 0) != (dq >= 0)) {
                const double u = dp / (dp - dq);
                output.append(p + (q - p) * u);
            }
        }
    }
    return output;
}
QVector<QVector<QPointF>> vaneRegion(const VaneSet &set, const QVector<QPointF> &section)
{
    double tMin = section.isEmpty() ? 0 : section.first().y();
    double tMax = tMin;
    for (const auto &p : section) {
        tMin = std::min(tMin, p.y());
        tMax = std::max(tMax, p.y());
    }
    const auto &w = set.window;
    QVector<QVector<QPointF>> boxes;
    if (w.s0 > 0)
        boxes.append(rectangle(0, w.s0, w.t0, w.t1));
    if (w.t0 > tMin)
        boxes.append(rectangle(0, w.s1, tMin, w.t0));
    if (w.t1 < tMax)
        boxes.append(rectangle(0, w.s1, w.t1, tMax));
    QVector<QVector<QPointF>> out;
    for (const auto &box : boxes) {
        const auto clipped = clipConvex(box, section);
        if (clipped.size() >= 3)
            out.append(clipped);
    }
    return out;
}
QVector<QPointF> windowRegion(const VaneSet &set, const QVector<QPointF> &section)
{
    const auto &w = set.window;
    return clipConvex(rectangle(w.s0, w.s1, w.t0, w.t1), section);
}
}
```

#### Test segment for gui/tests/test_zerovanes.cpp
```cpp
#include "unit.h"
#include "fluid/convexpieces.h"
#include "fluid/containment.h"
#include "fluid/vaneset.h"
#include "fluid/vecmath.h"
#include <QMap>
#include <QSet>
#include <cmath>
using namespace Fluid;
namespace {
// fe/vanetank-zero-thickness.fe: RD 1, HC 0.6, BB 0.5, VW 0.15, UVH 0.35, FILL 0.8, SA 0.9, SB 0.3.
const double Pi = std::acos(-1.0);
const double VTank = 2 * Pi * 0.6 + 4.0 / 3 * Pi * 0.5;
const double SH = (1 - 0.8) * VTank / (4 * (0.81 - 0.09));
PlateObstacle homeworkVane()
{
    const QVector<QPointF> outline{{0, -1.3}, {1.3, -1.3}, {1.3, -0.6}, {0.15, -0.6}, {0.15, 0.95}, {1.3, 0.95}, {1.3, 1.3}, {0, 1.3}};
    PlateObstacle plate;
    plate.origin = {0, 0, 0};
    plate.eu = {1, 0, 0};
    plate.ev = {0, 0, 1};
    plate.n = cross(plate.eu, plate.ev);
    QString error;
    plate.pieces = convexPieces(outline, &error);
    return plate;
}
Containment homeworkTank()
{
    return domedTank({0, 0, 0}, {0, 0, 1}, 1, 1.2, 0.5, 0.5);
}
VaneSet homeworkSet()
{
    QString error;
    auto set = radialVanes(homeworkVane(), {0, 0, 0}, {0, 0, 1}, 4, &error);
    set->window = *vaneWindow(*set, homeworkTank(), &error);
    return *set;
}
QVector<Vec3> diamond(double r, double z)
{
    return {{r, 0, z}, {0, r, z}, {-r, 0, z}, {0, -r, z}};
}
QString key(Vec3 p)
{
    auto c = [](double v) { return QString::number(std::round(v * 1e9) / 1e9 + 0.0, 'f', 9); };
    return c(p.x) + "," + c(p.y) + "," + c(p.z);
}
}
UNIT_SUITE(fluidVaneSet)
{
    u.check(shortest(0.15) == "0.15" && shortest(-0.6) == "-0.6" && shortest(1) == "1", "shortest round-trip text");
    u.check(linearText({0, -1, 0}, 0) == "-y" && linearText({0.5, 0, 0}, -0.25) == "0.5*x-0.25" && linearText({0, 0, 0}, 0) == "0", "linear text");
    QString error;
    const auto set = radialVanes(homeworkVane(), {0, 0, 0}, {0, 0, 1}, 4, &error);
    u.check(set.has_value(), "homework vane accepted: " + error);
    if (!set)
        return;
    u.check(norm(set->e1 - Vec3{1, 0, 0}) < 1e-12 && norm(set->e2 - Vec3{0, 1, 0}) < 1e-12, "copy 0 points along +x");
    u.check(vaneLabel(*set, 0) == "+x" && vaneLabel(*set, 1) == "+y" && vaneLabel(*set, 2) == "-x" && vaneLabel(*set, 3) == "-y", "axis labels");
    const auto window = vaneWindow(*set, homeworkTank(), &error);
    u.check(window.has_value(), "window derived: " + error);
    if (!window)
        return;
    u.near(window->s0, 0.15, 0, "window s0");
    u.near(window->s1, 1, 1e-12, "window s1");
    u.near(window->t0, -0.6, 0, "window t0");
    u.near(window->t1, 0.95, 0, "window t1");
    auto placed = *set;
    placed.window = *window;
    const auto vc = vaneConstraints(placed);
    QStringList listed;
    for (const auto &c : vc.list)
        listed.append(c.name + ":" + c.expression + (c.nonnegative ? ">=" : "="));
    const QStringList expected{"zv_lock_1:y>=", "zv_lock_2:x>=", "zv_lock_3:-x>=", "zv_lock_4:-y>=", "zv_plane_1:y=", "zv_plane_2:x=",
        "zv_win_1:(x-0.15)*(1-x)>=", "zv_win_2:(y-0.15)*(1-y)>=", "zv_win_3:(-x-0.15)*(1+x)>=", "zv_win_4:(-y-0.15)*(1+y)>=",
        "zv_height:(0.95-z)*(z+0.6)>="};
    u.check(listed == expected, "constraints equal the hand file's: " + listed.join(" "));
    u.check(vc.sectorLocks.value(0) == QStringList{"zv_lock_1", "zv_lock_2"} && vc.sectorLocks.value(3) == QStringList{"zv_lock_2", "zv_lock_4"}, "sector locks Q1 and Q4");
    u.check(vc.seam.value(2) == QStringList{"zv_plane_1", "zv_win_3", "zv_height"}, "seam constraints of the -x copy");
    const auto section = sectionPolygon(placed, homeworkTank(), 64, &error);
    u.check(section && section->first() == QPointF(0, -1.1) && section->last() == QPointF(0, 1.1), "section runs pole to pole");
    if (section) {
        const auto vanes = vaneRegion(placed, *section);
        u.check(vanes.size() == 3, "vane region is strip, bottom cap and top cap");
        double area = 0;
        const auto opening = windowRegion(placed, *section);
        for (int i = 0; i < opening.size(); ++i)
            area += opening[i].x() * opening[(i + 1) % opening.size()].y() - opening[(i + 1) % opening.size()].x() * opening[i].y();
        double reference = 0.85 * 1.2;
        for (int i = 0; i < 20000; ++i) {
            const double t = 0.6 + 0.35 * (i + 0.5) / 20000;
            reference += (std::sqrt(1 - std::pow((t - 0.6) / 0.5, 2)) - 0.15) * 0.35 / 20000;
        }
        u.near(area / 2, reference, 2e-3, "opening area");
    }
    u.check(!radialVanes(homeworkVane(), {0, 0, 0}, {0, 0, 1}, 1, &error) && error.contains("at least 2"), "one copy refused");
    u.check(!radialVanes(homeworkVane(), {0, 0, 0}, {0, 1, 0}, 4, &error) && error.contains("contain the copy axis"), "plane without the axis refused");
    auto both = homeworkVane();
    for (auto &piece : both.pieces)
        for (auto &p : piece)
            p.setX(p.x() - 0.5);
    u.check(!radialVanes(both, {0, 0, 0}, {0, 0, 1}, 4, &error) && error.contains("one side"), "outline across the axis refused");
    PlateObstacle notch = homeworkVane();
    notch.pieces.append({{0.5, 0.1}, {0.6, 0.1}, {0.6, 0.2}, {0.5, 0.2}});
    auto notched = radialVanes(notch, {0, 0, 0}, {0, 0, 1}, 4, &error);
    u.check(notched && !vaneWindow(*notched, homeworkTank(), &error) && error.contains("one rectangle"), "opening that is not a rectangle refused");
}
```


**Tests and commands:** Build both targets and run the named unit suite(s) `fluidVaneSet` with the appended filtered commands; native smoke and affected routes use the appended gate matrix. Expect 20 checks in this suite, zero failures; across Tasks 2-4 expect 61. A different count needs explanation, not a rewritten expected count.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-2-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(fluid): add vaneset zero-vane logic`. Do not advance past a failing required gate.

### Task 3: Transcribe the seam seed and presets

**Tier A; phase ZV1. Dependencies:** Tasks 1-2.

**Read only these ranges** (plus appended Global Constraints):

- `gui/tests/unit.h:1-32`
- `gui/CMakeLists.txt:1-100`
- `gui/fluid/mesher.h:1-13`

**Allowed edits:** gui/fluid/seamseed.h, gui/fluid/seamseed.cpp, gui/tests/test_zerovanes.cpp, gui/CMakeLists.txt.

**Rules and implementation:**

Create gui/fluid/seamseed.h and .cpp from the complete code below. Append to
gui/tests/test_zerovanes.cpp using the complete test segment below; preserve
earlier suites and keep only one copy of the common helpers/includes. Each new
header include appears only once. Task 2's helper block deliberately excludes
future source headers; Tasks 3/4 add their own headers. List the new logic source
on both GUI and unit targets, and the test file on the unit target once.
Do not add the throwaway zz_seamemit.cpp to production or the unit target.

keep[k] retains sector k (copy k to k+1); open[k] joins sectors k-1 and k at
copy k only when both kept. Closed crossings have independent outward-facing
caps. Invalid/disconnected states are refused; no orphan seam. Defaults W4 ring,
W3,W2,W1 come from standardSeeds(4), not an invented bit pattern. W4 V/E/F
32/96/64, W3 38/108/72, W2 30/84/56, W1 22/60/40. Compare coordinate-tag sets
and signed edge references, not just counts. JSON strings: keep=1101;open=1100;
variant lines name|state|0/1.

These are complete copied interfaces and implementations, not pseudocode.
Read in batches: header; cpp lines 1-220; remaining cpp; then tests.
Draft source byte hashes at planning time:
seamseed.h eff0ae5e1114fe6436c056c387594a894dcd1a10da72c61fafb31f3ea9a16ec5;
seamseed.cpp 25521f426324ba0852fc1b2e218d20b3c8102e3aca19dd05fd155886039925cf.

#### gui/fluid/seamseed.h
```cpp
#pragma once
#include "mesher.h"
#include "vaneset.h"
#include <QMap>
#include <QPair>
#include <optional>
namespace Fluid {
// D-207: the seed decides which vane windows the bubble crosses. keep[k]
// keeps sector k, between copies k and k+1; open[k] makes the crossing at
// copy k, between sectors k-1 and k, a seam. A closed crossing gives each
// kept neighbour its own flat cap on the vane plane.
struct SeedState {
    QVector<bool> keep;
    QVector<bool> open;
};
struct SeedVariant {
    QString name;
    SeedState state;
    bool sweep = true;
};
struct SeedSummary {
    bool valid = false;
    QString name;                      // "W4 ring", "W3", "W2", "W1" for count 4; "custom" otherwise
    QString why;                       // empty when valid
    int kept = 0;
    int crossings = 0;
    int components = 0;
    int euler = 2;
    QVector<bool> effectiveOpen;       // open and both neighbours kept
    double volumeFraction = 0;         // kept / count
};
SeedState ringState(int count);
QVector<SeedVariant> standardSeeds(int count);
SeedSummary summarizeSeed(const SeedState &, int count);
QString seedStateText(const SeedState &);                    // "keep=1101;open=1100"
std::optional<SeedState> parseSeedState(const QString &, int count);
QString seedVariantsText(const QVector<SeedVariant> &);      // one "name|state|0 or 1" per line
QVector<SeedVariant> parseSeedVariants(const QString &, int count);
struct SeamSeed {
    SurfaceMesh mesh;                                     // model units
    QVector<QStringList> vertexConstraints;               // per mesh vertex
    QVector<QStringList> triangleConstraints;             // per mesh triangle
    QMap<QPair<int, int>, QStringList> edgeConstraints;   // key: (lower, higher) vertex index
    QVector<int> triangleSector;
    QVector<bool> triangleCap;
    QVector<QVector<QPointF>> sectorPolygons;             // per sector, (u, v) on e1/e2, counter-clockwise
    QVector<double> innerRadius;                          // per copy
    QVector<double> outerRadius;                          // per copy
    double volume = 0;
    int edges = 0;
    int euler = 0;
    QStringList errors;
};
// outer and hole: closed loops, any orientation, on a plane perpendicular to
// set.axis. t0 < t1: the extrusion ends along set.axis, measured from set.point.
SeamSeed seamSeed(const VaneSet &, const VaneConstraints &, const QVector<Vec3> &outer, const QVector<Vec3> &hole,
                  double t0, double t1, const SeedState &);
}
```

#### gui/fluid/seamseed.cpp
```cpp
#include "seamseed.h"
#include "vecmath.h"
#include <QSet>
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
const double Pi = std::acos(-1.0);
double wrapped(double angle)
{
    while (angle <= -Pi)
        angle += 2 * Pi;
    while (angle > Pi)
        angle -= 2 * Pi;
    return angle;
}
double ccwFrom(double from, double angle)
{
    double d = std::fmod(angle - from, 2 * Pi);
    if (d < 0)
        d += 2 * Pi;
    return d;
}
double angleOf(QPointF p)
{
    return std::atan2(p.y(), p.x());
}
double cross2(QPointF a, QPointF b)
{
    return a.x() * b.y() - a.y() * b.x();
}
std::optional<QVector<QPointF>> aroundAxis(QVector<QPointF> loop, const QString &name, QStringList *errors)
{
    if (loop.size() > 1 && std::hypot(loop.first().x() - loop.last().x(), loop.first().y() - loop.last().y()) < 1e-12)
        loop.removeLast();
    if (loop.size() < 3) {
        errors->append(name + " needs at least three points");
        return std::nullopt;
    }
    double total = 0;
    int sign = 0;
    for (int i = 0; i < loop.size(); ++i) {
        const QPointF a = loop[i];
        const QPointF b = loop[(i + 1) % loop.size()];
        if (std::hypot(a.x(), a.y()) < 1e-9) {
            errors->append(name + " touches the vane axis");
            return std::nullopt;
        }
        const double step = wrapped(angleOf(b) - angleOf(a));
        const int s = step > 1e-15 ? 1 : (step < -1e-15 ? -1 : 0);
        if (s == 0 || (sign != 0 && s != sign)) {
            errors->append(name + " must go once around the vane axis without turning back");
            return std::nullopt;
        }
        sign = s;
        total += step;
    }
    if (std::fabs(std::fabs(total) - 2 * Pi) > 1e-6) {
        errors->append(name + " must go once around the vane axis");
        return std::nullopt;
    }
    if (total < 0)
        std::reverse(loop.begin(), loop.end());
    return loop;
}
QPointF hit(const QVector<QPointF> &loop, double angle)
{
    const QPointF d(std::cos(angle), std::sin(angle));
    for (int i = 0; i < loop.size(); ++i) {
        const QPointF a = loop[i];
        const QPointF b = loop[(i + 1) % loop.size()];
        const double from = angleOf(a);
        if (ccwFrom(from, angle) <= ccwFrom(from, angleOf(b)) + 1e-15) {
            const double denominator = cross2(d, b - a);
            if (std::fabs(denominator) < 1e-300)
                continue;
            const double lambda = -cross2(d, a) / denominator;
            return a + (b - a) * lambda;
        }
    }
    return QPointF();
}
QVector<QPointF> chain(const QVector<QPointF> &loop, double from, double span)
{
    QVector<QPointF> out{hit(loop, from)};
    QVector<QPair<double, QPointF>> inner;
    for (const auto &p : loop) {
        const double offset = ccwFrom(from, angleOf(p));
        if (offset > 1e-12 && offset < span - 1e-12)
            inner.append({offset, p});
    }
    std::sort(inner.begin(), inner.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (const auto &item : inner)
        out.append(item.second);
    out.append(hit(loop, from + span));
    QVector<QPointF> unique;
    for (const auto &p : out) {
        if (unique.isEmpty() || std::hypot(p.x() - unique.last().x(), p.y() - unique.last().y()) > 1e-12)
            unique.append(p);
    }
    return unique;
}
}
SeedState ringState(int count)
{
    return {QVector<bool>(count, true), QVector<bool>(count, true)};
}
QVector<SeedVariant> standardSeeds(int count)
{
    QVector<SeedVariant> out;
    if (count < 2)
        return out;
    out.append({"W" + QString::number(count) + " ring", ringState(count), true});
    SeedState c = ringState(count);
    c.open[count - 1] = false;
    out.append({"W" + QString::number(count - 1), c, true});
    for (int k = count - 2; k >= 1; --k) {
        SeedState s{QVector<bool>(count, false), QVector<bool>(count, false)};
        for (int g = 2 - k; g <= 1; ++g) {
            const int gate = ((g % count) + count) % count;
            s.open[gate] = true;
            s.keep[gate] = true;
            s.keep[(gate + count - 1) % count] = true;
        }
        out.append({"W" + QString::number(k), s, true});
    }
    return out;
}
SeedSummary summarizeSeed(const SeedState &state, int count)
{
    SeedSummary out;
    if (count < 2 || state.keep.size() != count || state.open.size() != count) {
        out.why = "the seed does not match the vane count";
        return out;
    }
    QVector<int> parent(count);
    for (int i = 0; i < count; ++i)
        parent[i] = i;
    auto find = [&](int a) {
        while (parent[a] != a)
            a = parent[a] = parent[parent[a]];
        return a;
    };
    out.effectiveOpen = QVector<bool>(count, false);
    for (int k = 0; k < count; ++k) {
        const int before = (k + count - 1) % count;
        out.effectiveOpen[k] = state.open[k] && state.keep[before] && state.keep[k];
        if (out.effectiveOpen[k]) {
            parent[find(before)] = find(k);
            ++out.crossings;
        }
    }
    QSet<int> roots;
    for (int q = 0; q < count; ++q) {
        if (!state.keep[q])
            continue;
        ++out.kept;
        roots.insert(find(q));
    }
    out.components = int(roots.size());
    out.euler = out.kept == count && out.crossings == count ? 0 : 2;
    out.volumeFraction = double(out.kept) / count;
    if (out.kept == 0)
        out.why = "Keep at least one sector.";
    else if (out.components != 1)
        out.why = "The kept sectors form " + QString::number(out.components) + " separate pieces. Open a crossing between them or drop one.";
    out.valid = out.why.isEmpty();
    out.name = "custom";
    for (const auto &standard : standardSeeds(count)) {
        if (standard.state.keep == state.keep && standard.state.open == state.open)
            out.name = standard.name;
    }
    return out;
}
QString seedStateText(const SeedState &state)
{
    QString keep;
    QString open;
    for (bool k : state.keep)
        keep += k ? '1' : '0';
    for (bool o : state.open)
        open += o ? '1' : '0';
    return "keep=" + keep + ";open=" + open;
}
std::optional<SeedState> parseSeedState(const QString &text, int count)
{
    const auto parts = text.trimmed().split(';');
    if (parts.size() != 2 || !parts[0].startsWith("keep=") || !parts[1].startsWith("open="))
        return std::nullopt;
    const QString keep = parts[0].mid(5);
    const QString open = parts[1].mid(5);
    if (keep.size() != count || open.size() != count)
        return std::nullopt;
    SeedState state;
    for (int i = 0; i < count; ++i) {
        if ((keep[i] != '0' && keep[i] != '1') || (open[i] != '0' && open[i] != '1'))
            return std::nullopt;
        state.keep.append(keep[i] == '1');
        state.open.append(open[i] == '1');
    }
    return state;
}
QString seedVariantsText(const QVector<SeedVariant> &variants)
{
    QStringList lines;
    for (const auto &v : variants)
        lines.append(v.name + "|" + seedStateText(v.state) + "|" + (v.sweep ? "1" : "0"));
    return lines.join('\n');
}
QVector<SeedVariant> parseSeedVariants(const QString &text, int count)
{
    QVector<SeedVariant> out;
    for (const auto &line : text.split('\n', Qt::SkipEmptyParts)) {
        const auto parts = line.split('|');
        if (parts.size() != 3 || parts[0].trimmed().isEmpty())
            continue;
        const auto state = parseSeedState(parts[1], count);
        if (!state)
            continue;
        out.append({parts[0].trimmed(), *state, parts[2].trimmed() == "1"});
    }
    return out;
}
SeamSeed seamSeed(const VaneSet &set, const VaneConstraints &constraints, const QVector<Vec3> &outer3,
                  const QVector<Vec3> &hole3, double t0, double t1, const SeedState &state)
{
    SeamSeed out;
    const int n = set.count;
    const auto summary = summarizeSeed(state, n);
    if (!summary.valid) {
        out.errors.append(summary.why);
        return out;
    }
    if (!(t1 > t0)) {
        out.errors.append("the starting gas needs a positive height");
        return out;
    }
    if (constraints.sectorLocks.size() != n || constraints.seam.size() != n) {
        out.errors.append("vane constraints do not match the vane count");
        return out;
    }
    auto flat = [&](const QVector<Vec3> &loop) {
        QVector<QPointF> points;
        for (const auto &p : loop) {
            const Vec3 r = p - set.point;
            if (std::fabs(dot(r, set.axis) - dot(loop.first() - set.point, set.axis)) > 1e-9 * std::max(1.0, norm(r)))
                return QVector<QPointF>();
            points.append(QPointF(dot(r, set.e1), dot(r, set.e2)));
        }
        return points;
    };
    const auto outerFlat = flat(outer3);
    const auto holeFlat = flat(hole3);
    if (outerFlat.isEmpty() || holeFlat.isEmpty()) {
        out.errors.append("sketch the starting gas on a plane perpendicular to the vane axis, as one loop with one hole");
        return out;
    }
    const auto outer = aroundAxis(outerFlat, "the outer loop", &out.errors);
    const auto hole = aroundAxis(holeFlat, "the inner loop", &out.errors);
    if (!outer || !hole)
        return out;
    const double span = 2 * Pi / n;
    QVector<double> rays;
    for (int k = 0; k < n; ++k)
        rays.append(std::atan2(dot(vaneDirection(set, k), set.e2), dot(vaneDirection(set, k), set.e1)));
    for (int k = 0; k < n; ++k) {
        const QPointF o = hit(*outer, rays[k]);
        const QPointF i = hit(*hole, rays[k]);
        out.outerRadius.append(std::hypot(o.x(), o.y()));
        out.innerRadius.append(std::hypot(i.x(), i.y()));
        if (!(out.innerRadius[k] < out.outerRadius[k] - 1e-12))
            out.errors.append("the inner loop must stay inside the outer loop");
    }
    for (const auto &p : *hole) {
        const double r = std::hypot(p.x(), p.y());
        const QPointF o = hit(*outer, angleOf(p));
        if (!(r < std::hypot(o.x(), o.y()) - 1e-12))
            out.errors.append("the inner loop must stay inside the outer loop");
    }
    out.errors.removeDuplicates();
    if (!out.errors.isEmpty())
        return out;
    // Vertex identity: a ray point is shared when its crossing is open.
    QMap<QString, int> index;
    auto vertex = [&](const QString &key, QPointF p, double t, const QStringList &tags) {
        if (index.contains(key))
            return index.value(key);
        MeshVertex v;
        v.p = set.point + set.e1 * p.x() + set.e2 * p.y() + set.axis * t;
        const double size = std::max(1.0, norm(v.p));
        for (double *component : {&v.p.x, &v.p.y, &v.p.z}) {
            if (std::fabs(*component) < 1e-14 * size)
                *component = 0;
        }
        out.mesh.vertices.append(v);
        out.vertexConstraints.append(tags);
        index[key] = int(out.mesh.vertices.size()) - 1;
        return index.value(key);
    };
    int faceId = 0;
    auto addFace = [&](const QVector<int> &corners, int sector, bool cap) {
        Vec3 centre;
        for (int c : corners)
            centre = centre + out.mesh.vertices[c].p;
        centre = centre * (1.0 / corners.size());
        MeshVertex middle;
        middle.p = centre;
        out.mesh.vertices.append(middle);
        out.vertexConstraints.append(constraints.sectorLocks[sector]);
        const int c = int(out.mesh.vertices.size()) - 1;
        for (int i = 0; i < corners.size(); ++i) {
            MeshTriangle triangle;
            triangle.v[0] = c;
            triangle.v[1] = corners[i];
            triangle.v[2] = corners[(i + 1) % corners.size()];
            triangle.face = faceId;
            out.mesh.triangles.append(triangle);
            out.triangleConstraints.append(constraints.sectorLocks[sector]);
            out.triangleSector.append(sector);
            out.triangleCap.append(cap);
        }
        ++faceId;
    };
    out.sectorPolygons.resize(n);
    for (int q = 0; q < n; ++q) {
        const auto oc = chain(*outer, rays[q], span);
        const auto ic = chain(*hole, rays[q], span);
        QVector<QPointF> polygon = oc;
        for (int i = ic.size() - 1; i >= 0; --i)
            polygon.append(ic[i]);
        out.sectorPolygons[q] = polygon;
        if (!state.keep[q])
            continue;
        QPointF middle;
        for (const auto &p : polygon)
            middle += p;
        middle /= polygon.size();
        for (int i = 0; i < polygon.size(); ++i) {
            if (cross2(polygon[i] - middle, polygon[(i + 1) % polygon.size()] - middle) <= 1e-15) {
                out.errors.append("sector " + QString::number(q + 1) + " of the starting gas cannot be fanned from its centre; add corners on the vane planes");
                return out;
            }
        }
        const int next = (q + 1) % n;
        const QStringList &locks = constraints.sectorLocks[q];
        auto key = [&](bool isOuter, int j, int last, bool top) {
            const QString level = top ? "t" : "b";
            const QString loop = isOuter ? "o" : "i";
            if (j == 0 || j == last) {
                const int ray = j == 0 ? q : next;
                const QString base = "R" + QString::number(ray) + loop + level;
                return summary.effectiveOpen[ray] ? base : base + "S" + QString::number(q);
            }
            return "S" + QString::number(q) + loop + QString::number(j) + level;
        };
        auto tags = [&](int j, int last) {
            if (j == 0 || j == last) {
                const int ray = j == 0 ? q : next;
                if (summary.effectiveOpen[ray])
                    return constraints.seam[ray];
            }
            return locks;
        };
        auto at = [&](bool isOuter, int j, bool top) {
            const auto &c = isOuter ? oc : ic;
            const int last = c.size() - 1;
            return vertex(key(isOuter, j, last, top), c[j], top ? t1 : t0, tags(j, last));
        };
        const int lastOuter = oc.size() - 1;
        const int lastInner = ic.size() - 1;
        QVector<int> top;
        for (int j = 0; j <= lastOuter; ++j)
            top.append(at(true, j, true));
        for (int j = lastInner; j >= 0; --j)
            top.append(at(false, j, true));
        addFace(top, q, false);
        QVector<int> bottom;
        for (int j = 0; j <= lastOuter; ++j)
            bottom.append(at(true, j, false));
        for (int j = lastInner; j >= 0; --j)
            bottom.append(at(false, j, false));
        std::reverse(bottom.begin(), bottom.end());
        addFace(bottom, q, false);
        for (int j = 0; j < lastOuter; ++j)
            addFace({at(true, j, false), at(true, j + 1, false), at(true, j + 1, true), at(true, j, true)}, q, false);
        for (int j = 0; j < lastInner; ++j)
            addFace({at(false, j + 1, false), at(false, j, false), at(false, j, true), at(false, j + 1, true)}, q, false);
        if (!summary.effectiveOpen[q])
            addFace({at(true, 0, false), at(true, 0, true), at(false, 0, true), at(false, 0, false)}, q, true);
        if (!summary.effectiveOpen[next])
            addFace({at(false, lastInner, false), at(false, lastInner, true), at(true, lastOuter, true), at(true, lastOuter, false)}, q, true);
    }
    // Edge constraints: corner-corner edges on one open ray carry its seam; every other edge its sector's locks.
    QMap<int, int> rayOfVertex;
    for (auto it = index.cbegin(); it != index.cend(); ++it) {
        if (it.key().startsWith('R') && !it.key().contains('S'))
            rayOfVertex[it.value()] = it.key().mid(1, it.key().size() - 3).toInt();
    }
    for (int t = 0; t < out.mesh.triangles.size(); ++t) {
        const auto &triangle = out.mesh.triangles[t];
        for (int j = 0; j < 3; ++j) {
            const int a = triangle.v[j];
            const int b = triangle.v[(j + 1) % 3];
            const auto edgeKey = qMakePair(std::min(a, b), std::max(a, b));
            QStringList tags = out.triangleConstraints[t];
            if (rayOfVertex.contains(a) && rayOfVertex.contains(b) && rayOfVertex.value(a) == rayOfVertex.value(b))
                tags = constraints.seam[rayOfVertex.value(a)];
            if (!out.edgeConstraints.contains(edgeKey))
                out.edgeConstraints[edgeKey] = tags;
        }
    }
    for (const auto &triangle : out.mesh.triangles) {
        const Vec3 a = out.mesh.vertices[triangle.v[0]].p - set.point;
        const Vec3 b = out.mesh.vertices[triangle.v[1]].p - set.point;
        const Vec3 c = out.mesh.vertices[triangle.v[2]].p - set.point;
        out.volume += dot(a, cross(b, c)) / 6;
    }
    out.edges = int(out.edgeConstraints.size());
    out.euler = int(out.mesh.vertices.size()) - out.edges + int(out.mesh.triangles.size());
    if (!(out.volume > 0))
        out.errors.append("the starting gas faces are not oriented outward");
    return out;
}
}
```

#### Test segment for gui/tests/test_zerovanes.cpp
```cpp
#include "unit.h"
#include "fluid/convexpieces.h"
#include "fluid/containment.h"
#include "fluid/vaneset.h"
#include "fluid/vecmath.h"
#include <QMap>
#include <QSet>
#include <cmath>
#include "fluid/seamseed.h"
using namespace Fluid;
namespace {
// fe/vanetank-zero-thickness.fe: RD 1, HC 0.6, BB 0.5, VW 0.15, UVH 0.35, FILL 0.8, SA 0.9, SB 0.3.
const double Pi = std::acos(-1.0);
const double VTank = 2 * Pi * 0.6 + 4.0 / 3 * Pi * 0.5;
const double SH = (1 - 0.8) * VTank / (4 * (0.81 - 0.09));
PlateObstacle homeworkVane()
{
    const QVector<QPointF> outline{{0, -1.3}, {1.3, -1.3}, {1.3, -0.6}, {0.15, -0.6}, {0.15, 0.95}, {1.3, 0.95}, {1.3, 1.3}, {0, 1.3}};
    PlateObstacle plate;
    plate.origin = {0, 0, 0};
    plate.eu = {1, 0, 0};
    plate.ev = {0, 0, 1};
    plate.n = cross(plate.eu, plate.ev);
    QString error;
    plate.pieces = convexPieces(outline, &error);
    return plate;
}
Containment homeworkTank()
{
    return domedTank({0, 0, 0}, {0, 0, 1}, 1, 1.2, 0.5, 0.5);
}
VaneSet homeworkSet()
{
    QString error;
    auto set = radialVanes(homeworkVane(), {0, 0, 0}, {0, 0, 1}, 4, &error);
    set->window = *vaneWindow(*set, homeworkTank(), &error);
    return *set;
}
QVector<Vec3> diamond(double r, double z)
{
    return {{r, 0, z}, {0, r, z}, {-r, 0, z}, {0, -r, z}};
}
QString key(Vec3 p)
{
    auto c = [](double v) { return QString::number(std::round(v * 1e9) / 1e9 + 0.0, 'f', 9); };
    return c(p.x) + "," + c(p.y) + "," + c(p.z);
}
}
UNIT_SUITE(fluidSeamSeed)
{
    const auto set = homeworkSet();
    const auto vc = vaneConstraints(set);
    const auto ring = seamSeed(set, vc, diamond(0.9, 0), diamond(0.3, 0), -SH, SH, ringState(4));
    u.check(ring.errors.isEmpty(), "ring seed builds: " + ring.errors.join("; "));
    u.check(ring.mesh.vertices.size() == 32 && ring.mesh.triangles.size() == 64 && ring.edges == 96 && ring.euler == 0, "ring: 32/96/64, Euler 0");
    u.near(ring.volume, 0.2 * VTank, 1e-12, "ring volume is the gas volume at fill 0.8");
    // Hand file seed: vertices 11-26, edges 21-52, faces 1-16 (constraint 1 is global and omitted).
    const QMap<QString, QString> rename{{"ypos", "zv_lock_1"}, {"xpos", "zv_lock_2"}, {"xneg", "zv_lock_3"}, {"yneg", "zv_lock_4"},
        {"yzero", "zv_plane_1"}, {"xzero", "zv_plane_2"}, {"xpv", "zv_win_1"}, {"ypv", "zv_win_2"}, {"xnv", "zv_win_3"},
        {"ynv", "zv_win_4"}, {"vz", "zv_height"}};
    QMap<int, Vec3> hv;
    QMap<int, QStringList> hvTags;
    const double r[] = {0.9, 0.3};
    for (int ring2 = 0; ring2 < 2; ++ring2) {
        for (int level = 0; level < 2; ++level) {
            for (int k = 0; k < 4; ++k) {
                const int id = 11 + ring2 * 8 + level * 4 + k;
                const double z = level ? SH : -SH;
                const Vec3 p[] = {{r[ring2], 0, z}, {0, r[ring2], z}, {-r[ring2], 0, z}, {0, -r[ring2], z}};
                hv[id] = p[k];
                const QStringList tags[] = {{"yzero", "xpv", "vz"}, {"xzero", "ypv", "vz"}, {"yzero", "xnv", "vz"}, {"xzero", "ynv", "vz"}};
                hvTags[id] = tags[k];
            }
        }
    }
    struct HandEdge { int tail, head; QStringList tags; };
    const QStringList q1{"xpos", "ypos"};
    const QStringList q2{"xneg", "ypos"};
    const QStringList q3{"xneg", "yneg"};
    const QStringList q4{"xpos", "yneg"};
    const QStringList quads[] = {q1, q2, q3, q4};
    QMap<int, HandEdge> he;
    for (int k = 0; k < 4; ++k) {
        he[21 + k] = {11 + k, 11 + (k + 1) % 4, quads[k]};
        he[25 + k] = {15 + k, 15 + (k + 1) % 4, quads[k]};
        he[29 + k] = {11 + k, 15 + k, hvTags[11 + k]};
        he[33 + k] = {19 + k, 19 + (k + 1) % 4, quads[k]};
        he[37 + k] = {23 + k, 23 + (k + 1) % 4, quads[k]};
        he[41 + k] = {19 + k, 23 + k, hvTags[11 + k]};
        he[45 + k] = {19 + k, 11 + k, hvTags[11 + k]};
        he[49 + k] = {23 + k, 15 + k, hvTags[11 + k]};
    }
    QVector<QPair<QVector<int>, QStringList>> hf;
    for (int k = 0; k < 4; ++k) {
        const int n = (k + 1) % 4;
        hf.append({{21 + k, 29 + n, -(25 + k), -(29 + k)}, quads[k]});
        hf.append({{-(33 + k), 41 + k, 37 + k, -(41 + n)}, quads[k]});
        hf.append({{33 + k, 45 + n, -(21 + k), -(45 + k)}, quads[k]});
        hf.append({{-(37 + k), 49 + k, 25 + k, -(49 + n)}, quads[k]});
    }
    auto mapped = [&](QStringList tags) {
        for (auto &t : tags)
            t = rename.value(t, t);
        tags.sort();
        return tags;
    };
    QMap<QString, QStringList> expectedVertex;
    for (auto it = hv.cbegin(); it != hv.cend(); ++it)
        expectedVertex[key(it.value())] = mapped(hvTags[it.key()]);
    QSet<QString> expectedTriangles;
    QMap<QString, QStringList> expectedEdges;
    for (const auto &face : hf) {
        QVector<Vec3> corners;
        for (int signedEdge : face.first) {
            const auto &e = he[std::abs(signedEdge)];
            corners.append(hv[signedEdge > 0 ? e.tail : e.head]);
        }
        Vec3 centre;
        for (const auto &c : corners)
            centre = centre + c;
        centre = centre * 0.25;
        expectedVertex[key(centre)] = mapped(face.second);
        for (int i = 0; i < 4; ++i) {
            const QString a = key(centre);
            const QString b = key(corners[i]);
            const QString c = key(corners[(i + 1) % 4]);
            expectedTriangles.insert(a + "|" + b + "|" + c);
            expectedEdges[a < b ? a + "|" + b : b + "|" + a] = mapped(face.second);
        }
    }
    for (const auto &e : he)
        expectedEdges[key(hv[e.tail]) < key(hv[e.head]) ? key(hv[e.tail]) + "|" + key(hv[e.head]) : key(hv[e.head]) + "|" + key(hv[e.tail])] = mapped(e.tags);
    QMap<QString, QStringList> actualVertex;
    for (int i = 0; i < ring.mesh.vertices.size(); ++i) {
        auto tags = ring.vertexConstraints[i];
        tags.sort();
        actualVertex[key(ring.mesh.vertices[i].p)] = tags;
    }
    u.check(actualVertex == expectedVertex, "vertex positions and constraints equal the hand seed");
    QSet<QString> actualTriangles;
    for (const auto &t : ring.mesh.triangles) {
        const QString a = key(ring.mesh.vertices[t.v[0]].p);
        const QString b = key(ring.mesh.vertices[t.v[1]].p);
        const QString c = key(ring.mesh.vertices[t.v[2]].p);
        actualTriangles.insert(a + "|" + b + "|" + c);
    }
    u.check(actualTriangles == expectedTriangles, "64 oriented triangles equal the hand seed fanned at face centres");
    QMap<QString, QStringList> actualEdges;
    for (auto it = ring.edgeConstraints.cbegin(); it != ring.edgeConstraints.cend(); ++it) {
        const QString a = key(ring.mesh.vertices[it.key().first].p);
        const QString b = key(ring.mesh.vertices[it.key().second].p);
        auto tags = it.value();
        tags.sort();
        actualEdges[a < b ? a + "|" + b : b + "|" + a] = tags;
    }
    u.check(actualEdges == expectedEdges, "96 edges and their constraints equal the hand seed");
    const auto seeds = standardSeeds(4);
    QStringList names;
    for (const auto &s : seeds)
        names.append(s.name + "=" + seedStateText(s.state));
    u.check(names == QStringList{"W4 ring=keep=1111;open=1111", "W3=keep=1111;open=1110", "W2=keep=1101;open=1100", "W1=keep=1100;open=0100"},
        "standard seeds match PT2-ring-seeds.cjs: " + names.join(" "));
    const int expectedCounts[][4] = {{32, 64, 96, 0}, {38, 72, 108, 2}, {30, 56, 84, 2}, {22, 40, 60, 2}};
    const double fractions[] = {1, 1, 0.75, 0.5};
    for (int i = 0; i < seeds.size(); ++i) {
        const auto seed = seamSeed(set, vc, diamond(0.9, 0), diamond(0.3, 0), -SH, SH, seeds[i].state);
        const auto summary = summarizeSeed(seeds[i].state, 4);
        u.check(seed.errors.isEmpty() && summary.valid && summary.name == seeds[i].name, seeds[i].name + " valid and named");
        u.check(seed.mesh.vertices.size() == expectedCounts[i][0] && seed.mesh.triangles.size() == expectedCounts[i][1]
            && seed.edges == expectedCounts[i][2] && seed.euler == expectedCounts[i][3] && summary.euler == expectedCounts[i][3],
            seeds[i].name + " counts " + QString::number(seed.mesh.vertices.size()) + "/" + QString::number(seed.edges) + "/" + QString::number(seed.mesh.triangles.size()));
        u.near(seed.volume, fractions[i] * 0.2 * VTank, 1e-12, seeds[i].name + " volume");
    }
    const auto parsed = parseSeedState("keep=1101;open=1100", 4);
    u.check(parsed && parsed->keep == seeds[2].state.keep && parsed->open == seeds[2].state.open, "seed state text round trip");
    u.check(!parseSeedState("keep=11;open=11", 4) && !parseSeedState("keep=1121;open=1100", 4), "malformed seed state refused");
    const auto variants = parseSeedVariants(seedVariantsText(seeds), 4);
    u.check(variants.size() == 4 && variants[2].name == "W2" && variants[2].sweep, "variant list round trip");
    SeedState split{{true, false, true, false}, {false, false, false, false}};
    const auto splitSummary = summarizeSeed(split, 4);
    u.check(!splitSummary.valid && splitSummary.why.contains("2 separate pieces"), "two separate pieces refused");
    const auto off = seamSeed(set, vc, diamond(0.9, 0), {{0.5, 0.1, 0}, {0.6, 0.1, 0}, {0.6, 0.2, 0}}, -SH, SH, ringState(4));
    u.check(!off.errors.isEmpty() && off.errors.join(" ").contains("once around"), "inner loop not around the axis refused");
    const auto inverted = seamSeed(set, vc, diamond(0.3, 0), diamond(0.9, 0), -SH, SH, ringState(4));
    u.check(inverted.errors.join(" ").contains("inside the outer loop"), "inner loop outside the outer loop refused");
}
```


**Tests and commands:** Build both targets and run the named unit suite(s) `fluidSeamSeed` with the appended filtered commands; native smoke and affected routes use the appended gate matrix. Expect 25 checks in this suite, zero failures; across Tasks 2-4 expect 61. A different count needs explanation, not a rewritten expected count.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-3-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(fluid): add seamseed zero-vane logic`. Do not advance past a failing required gate.

### Task 4: Transcribe V25c procedures and audit classifier

**Tier A; phase ZV1. Dependencies:** Tasks 1-3.

**Read only these ranges** (plus appended Global Constraints):

- `gui/tests/unit.h:1-32`
- `gui/CMakeLists.txt:1-100`
- `gui/fluid/sweep.h:1-17`

**Allowed edits:** gui/fluid/seamprogram.h, gui/fluid/seamprogram.cpp, gui/tests/test_zerovanes.cpp, gui/CMakeLists.txt.

**Rules and implementation:**

Create gui/fluid/seamprogram.h and .cpp from the complete code below. Append to
gui/tests/test_zerovanes.cpp using the complete test segment below; preserve
earlier suites and keep only one copy of the common helpers/includes. Each new
header include appears only once. Task 2's helper block deliberately excludes
future source headers; Tasks 3/4 add their own headers. List the new logic source
on both GUI and unit targets, and the test file on the unit target once.
Do not add the throwaway zz_seamemit.cpp to production or the unit target.

Preserve the exact V25c schedule, audit calculations and typed syntax. Use
u;u;u and V;V;V rather than u 3 or V 3; g-variable pushes use an explicit
for loop with g 1. FLUID_SWEEP has 14 fields and immediately following audit
has 19. Tank label stays 1; constraint label+1 selects display entries. Arrays
gui_constraint_view real[10], numbers integer[16], patches real[16][7] are
existing conventions: guard shown/patch counts <=16 and refuse overflow in Task 7.
Known draft limitations for later integration hardening: audit integers currently
round numeric input, and topology classification trusts topologyFailed. Task 16
must reject fractional/out-of-range fields and check actual chi explicitly.
Do not silently alter this verified transcription while copying it.

These are complete copied interfaces and implementations, not pseudocode.
Read in batches: header; cpp lines 1-220; remaining cpp; then tests.
Draft source byte hashes at planning time:
seamprogram.h 92870dbcd56e84e3f308621f5abadc20453739cd8c21cea8ddae929ff6ef058d;
seamprogram.cpp cb6fd1cc6367005f9967159360cc56a6036731739f2e2b33edf7474d6b8e5b95.

#### gui/fluid/seamprogram.h
```cpp
#pragma once
#include "vaneset.h"
#include <array>
#include <optional>
namespace Fluid {
// D-207/D-209: the Evolver procedures of a zero-thickness vane study,
// generalized from fe/vanetank-zero-thickness.fe (V25c). The text imports
// as typed Program blocks: no "u 3", "V 3" or "g <variable>".
struct SeamPatch {
    QString constraint;                  // label whose number + 1 selects it
    std::array<double, 6> box{};         // xmin, xmax, ymin, ymax, zmin, zmax
};
struct SeamProgramInputs {
    VaneSet set;
    VaneConstraints constraints;
    QString tankExpression;              // containment left side in x, y, z; positive inside
    QString tankConstraint = "1";        // the tank constraint label
    double tankVolume = 0;
    Vec3 tankMoment;                     // first moment of the tank volume
    double startFill = 0.8;              // liquid fill of fluid_solve
    double bond = 0;
    Vec3 acceleration;                   // unit; zero when gravity is off
    int refinements = 3;
    int initialFacets = 64;
    QString seedName = "W4 ring";
    int seedEuler = 0;
    double from = 0.8;
    double to = 0.2;
    double step = 0.05;
    QVector<Vec3> pushes;                // unit directions
    double pushBond = 0.1;
    int pushSteps = 30;
    int maxIterations = 2000;
    int polishIterations = 1500;
    QStringList moments;                 // gas body x, y, z moment quantity names
    QVector<SeamPatch> patches;          // empty: no gui_constraint display arrays
    QStringList displayConstraints;      // labels shown with the tank (planes)
};
int seamMeshTarget(const SeamProgramInputs &);
QString seamProgramText(const SeamProgramInputs &);
struct SeamAudit {
    QString seed;
    int bad = 0;
    int missing = 0;
    int degenerate = 0;
    double edgeRatio = 0;
    double areaRatio = 0;
    double volumeError = 0;
    int iterations = 0;
    int converged = 0;
    double change = 0;
    int euler = 0;
    int topologyFailed = 0;
    int wall = 0;
    int windows = 0;
    double width = 0;
    int collapsed = 0;
    int facets = 0;
    double area = 0;
};
std::optional<SeamAudit> parseSeamAudit(const QString &line);
// "valid" or the first failed check: topology, constraint, collapsed crossing,
// wall contact, not converged, mesh, volume, area, buoyancy.
QString seamRowState(const SeamAudit &, int meshTarget, double bond, Vec3 acceleration, Vec3 tankCentroid,
                     Vec3 gasCentroid, Vec3 liquidCentroid, double gasVolume);
}
```

#### gui/fluid/seamprogram.cpp
```cpp
#include "seamprogram.h"
#include "vecmath.h"
#include <QRegularExpression>
#include <cmath>
namespace Fluid {
namespace {
QString at(QString expression, const QString &element)
{
    static const QRegularExpression coordinate("\\b([xyz])\\b");
    return expression.replace(coordinate, element + ".\\1");
}
QString pushLabel(Vec3 d)
{
    const Vec3 axes[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const QStringList names{"x", "y", "z"};
    for (int i = 0; i < 3; ++i) {
        if (norm(d - axes[i]) < 1e-12)
            return "+" + names[i];
        if (norm(d + axes[i]) < 1e-12)
            return "-" + names[i];
    }
    return "push";
}
}
int seamMeshTarget(const SeamProgramInputs &in)
{
    int target = in.initialFacets;
    for (int i = 0; i < in.refinements; ++i)
        target *= 4;
    return target;
}
QString seamProgramText(const SeamProgramInputs &in)
{
    const auto &c = in.constraints;
    const auto &w = in.set.window;
    QString text;
    text += "// Zero-thickness vane study (D-206, D-207). Generated from the design.\n";
    text += "fluid_seed_name := \"" + in.seedName + "\";\n";
    text += "fluid_seed_chi := " + QString::number(in.seedEuler) + ";\n";
    text += "fluid_mesh_target := " + QString::number(seamMeshTarget(in)) + ";\n";
    for (const char *name : {"fluid_mesh_passes", "fluid_topo_chi", "fluid_topo_failed", "fluid_relax_iterations",
             "fluid_relax_converged", "fluid_relax_change", "fluid_audit_failures", "fluid_prepared"})
        text += QString(name) + " := 0;\n";
    text += "target_tolerance := 1e-7;\n";
    text += "volgrads_every on;\n";
    text += "set facet backcolor red;\n";
    if (!in.patches.isEmpty()) {
        text += "define gui_constraint_view real[10];\n";
        text += "define gui_constraint_numbers integer[16];\n";
        text += "define gui_constraint_patches real[16][7];\n";
        text += "gui_constraint_view[2] := 32;\n";
        text += "gui_constraint_view[9] := " + in.tankConstraint + "+1;\n";
        QStringList shown{in.tankConstraint};
        for (const auto &name : in.displayConstraints) {
            if (!shown.contains(name))
                shown.append(name);
        }
        for (int i = 0; i < shown.size(); ++i)
            text += "gui_constraint_numbers[" + QString::number(i + 1) + "] := " + shown[i] + "+1;\n";
        for (int i = 0; i < in.patches.size(); ++i) {
            const QString row = "gui_constraint_patches[" + QString::number(i + 1) + "]";
            text += row + "[1] := " + in.patches[i].constraint + "+1;\n";
            for (int j = 0; j < 6; ++j)
                text += row + "[" + QString::number(j + 2) + "] := " + shortest(in.patches[i].box[j]) + ";\n";
        }
    }
    text += "function real fluid_tankf(real xx, real yy, real zz)\n{\n  return "
        + QString(in.tankExpression).replace(QRegularExpression("\\b([xyz])\\b"), "\\1\\1") + ";\n}\n";
    text += "procedure fluid_topocheck()\n{\n"
            "  fluid_topo_chi := sum(vertex where not fixed,valence > 0)-sum(edge,not fixed)+facet_count;\n"
            "  if fluid_topo_chi != fluid_seed_chi then fluid_topo_failed := 1;\n}\n";
    text += "procedure fluid_meshmaint()\n{\n"
            "  local hh, uu, vv, ww, common;\n"
            "  hh := sqrt(4*total_area/(sqrt(3)*fluid_mesh_target));\n"
            "  foreach edge ee where not fixed and length < 0.35*hh do\n"
            "  { uu := ee.vertex[1].id; vv := ee.vertex[2].id; common := 0;\n"
            "    foreach vertex[uu].edge ue do\n"
            "    { ww := (ue.vertex[1].id == uu) ? ue.vertex[2].id : ue.vertex[1].id;\n"
            "      if ww != vv then common += sum(vertex[vv].edge ve,sum(ve.vertex,id == ww));\n"
            "    };\n"
            "    if common == 2 and ee.valence == 2 then delete edge[ee.id];\n"
            "  };\n"
            "  u; u; u;\n"
            "  if facet_count < 40000 then\n"
            "  { refine edge where not fixed and length > 1.8*hh; };\n"
            "  u; u; u; V;\n"
            "  fluid_mesh_passes += 1;\n"
            "  fluid_topocheck();\n}\n";
    text += "procedure fluid_relax(integer maxit)\n{\n"
            "  local it, olde, lastmaint;\n"
            "  it := 0; lastmaint := -1000; fluid_relax_converged := 0;\n"
            "  do\n"
            "  { if it-lastmaint >= 100 and (min(facet,area) <= 1e-12 or\n"
            "       max(edge where not fixed,length) > 10*min(edge where not fixed,length) or\n"
            "       max(facet,area) > 100*min(facet,area)) then\n"
            "    { fluid_meshmaint(); lastmaint := it;\n"
            "      if fluid_topo_failed then break;\n"
            "    };\n"
            "    olde := total_energy;\n"
            "    g 10; it += 10;\n"
            "    if breakflag != 0 then break;\n"
            "    if it imod 20 == 0 then { u; };\n"
            "    fluid_relax_change := abs(total_energy-olde)/(1+abs(total_energy));\n"
            "    if fluid_relax_change < 1e-7 and it-lastmaint >= 30 and min(facet,area) > 1e-12 and\n"
            "       max(edge where not fixed,length) <= 10*min(edge where not fixed,length) and\n"
            "       max(facet,area) <= 100*min(facet,area) then\n"
            "    { fluid_relax_converged := 1; break; };\n"
            "  } while it < maxit;\n"
            "  fluid_relax_iterations := it;\n}\n";
    text += "procedure fluid_polish(integer maxit)\n{\n"
            "  if not fluid_relax_converged then\n"
            "  { normal_motion on; fluid_relax(maxit); normal_motion off; };\n}\n";
    text += "procedure fluid_rampbond(real bnew)\n{\n"
            "  local kk, bstart;\n"
            "  bstart := fluid_bond;\n"
            "  if bstart == bnew then return;\n"
            "  for (kk := 1; kk <= 10; kk += 1)\n"
            "  { fluid_bond := bstart+(bnew-bstart)*kk/10; recalc; g 20; u; V; };\n}\n";
    text += "procedure fluid_setfill(real fnew)\n{\n"
            "  local kk, v0, v1;\n"
            "  v0 := body[1].target; v1 := (1-fnew)*fluid_tank_volume;\n"
            "  for (kk := 1; kk <= 10; kk += 1)\n"
            "  { body[1].target := v0+(v1-v0)*kk/10; g 10; u; V; };\n"
            "  fluid_fill := fnew; V; V; V; u; u; u;\n}\n";
    text += "procedure fluid_pushrelax(real dx, real dy, real dz, real mag, integer steps, integer maxit)\n{\n"
            "  local bsave, axs, ays, azs, dn, gx, gy, gz, gg;\n"
            "  bsave := fluid_bond; axs := fluid_ax; ays := fluid_ay; azs := fluid_az;\n"
            "  dn := sqrt(dx^2+dy^2+dz^2);\n"
            "  gx := bsave*axs+mag*dx/dn; gy := bsave*ays+mag*dy/dn; gz := bsave*azs+mag*dz/dn;\n"
            "  fluid_bond := sqrt(gx^2+gy^2+gz^2); fluid_ax := gx/fluid_bond; fluid_ay := gy/fluid_bond; fluid_az := gz/fluid_bond;\n"
            "  recalc; for (gg := 1; gg <= steps; gg += 1) { g 1; };\n"
            "  fluid_bond := bsave; fluid_ax := axs; fluid_ay := ays; fluid_az := azs; recalc;\n"
            "  fluid_relax(maxit);\n}\n";
    // The audit: every carried constraint, quality, wall contacts and crossing widths.
    QString check;
    QStringList space;
    for (const auto &k : c.list) {
        const QString value = at(k.expression, "vv");
        if (k.nonnegative)
            check += "    if vv.on_constraint " + k.name + " and " + value + " < -1e-8 then bad := 1;\n";
        else
            check += "    if vv.on_constraint " + k.name + " and abs(" + value + ") > 1e-8 then bad := 1;\n";
        if (k.name.startsWith("zv_lock_") || k.name.startsWith("zv_plane_"))
            space.append("vv.on_constraint " + k.name);
    }
    QStringList planes = c.planes;
    planes.removeDuplicates();
    QStringList offPlanes;
    for (const auto &p : planes)
        offPlanes.append("not on_constraint " + p);
    const QString axial = linearText(in.set.axis, -dot(in.set.axis, in.set.point));
    QStringList wall;
    for (int k = 0; k < in.set.count; ++k) {
        const Vec3 n = vaneNormal(in.set, k);
        const Vec3 d = vaneDirection(in.set, k);
        wall.append("(abs(" + at(linearText(n, -dot(n, in.set.point)), "vv") + ") <= 1e-8 and "
            + at(linearText(d, -dot(d, in.set.point)), "vv") + " >= " + shortest(w.s0) + ")");
    }
    text += "procedure fluid_sectorcheck()\n{\n"
            "  local bad, has_space, ww;\n"
            "  fluid_audit_bad := 0; fluid_audit_missing := 0;\n"
            "  foreach vertex vv where not fixed do\n"
            "  { bad := fluid_tankf(vv.x,vv.y,vv.z) < -1e-8;\n"
        + check +
            "    fluid_audit_bad += bad;\n"
            "    has_space := " + space.join(" or ") + ";\n"
            "    if not has_space then fluid_audit_missing += 1;\n"
            "  };\n"
            "  fluid_audit_degenerate := sum(facet,area <= 1e-12);\n"
            "  fluid_audit_edge_ratio := (min(edge where not fixed,length) > 0) ?\n"
            "    max(edge where not fixed,length)/min(edge where not fixed,length) : 1e300;\n"
            "  fluid_audit_area_ratio := (min(facet,area) > 0) ?\n"
            "    max(facet,area)/min(facet,area) : 1e300;\n"
            "  fluid_audit_wall := 0;\n"
            "  foreach vertex vv where not fixed and " + offPlanes.join(" and ") + " and "
        + axial + " >= " + shortest(w.t0) + " and " + axial + " <= " + shortest(w.t1) + " do\n"
            "  { if " + wall.join(" or ") + " then fluid_audit_wall += 1; };\n"
            "  fluid_audit_windows := 0; fluid_audit_width := 1e300; fluid_audit_collapsed := 0;\n";
    for (int k = 0; k < in.set.count; ++k) {
        const QString name = c.radial[k];
        const Vec3 d = vaneDirection(in.set, k);
        const QString s = linearText(d, -dot(d, in.set.point));
        const QString where = "vertex where on_constraint " + name;
        text += "  if sum(" + where + ",1) > 0 then\n"
                "  { ww := minimum(max(" + where + "," + s + ")-min(" + where + "," + s + "),\n"
                "                  max(" + where + "," + axial + ")-min(" + where + "," + axial + "));\n"
                "    fluid_audit_windows += 1; fluid_audit_width := minimum(fluid_audit_width,ww);\n"
                "    if ww < " + shortest(0.01 * w.s1) + " then fluid_audit_collapsed += 1; };\n";
    }
    text += "  fluid_topocheck();\n"
            "  fluid_audit_failures := (fluid_audit_bad > 0)+(fluid_audit_missing > 0)+(fluid_audit_degenerate > 0)+\n"
            "    (fluid_audit_edge_ratio > 10)+(fluid_audit_area_ratio > 100)+\n"
            "    (abs(body[1].volume-body[1].target)/body[1].target > 1e-7)+(fluid_relax_converged == 0)+\n"
            "    (fluid_topo_failed != 0)+(fluid_audit_wall > 0)+(fluid_audit_collapsed > 0)+\n"
            "    (facet_count < 0.75*fluid_mesh_target);\n}\n";
    text += "procedure fluid_audit_print()\n{\n"
            "  printf \"FLUID_SEAM_AUDIT,%s,%d,%d,%d,%.12g,%.12g,%.12g,%d,%d,%.12g,%d,%d,%d,%d,%.6g,%d,%d,%.12g\\n\",\n"
            "    fluid_seed_name,fluid_audit_bad,fluid_audit_missing,fluid_audit_degenerate,\n"
            "    fluid_audit_edge_ratio,fluid_audit_area_ratio,abs(body[1].volume-body[1].target)/body[1].target,\n"
            "    fluid_relax_iterations,fluid_relax_converged,fluid_relax_change,fluid_topo_chi,fluid_topo_failed,\n"
            "    fluid_audit_wall,fluid_audit_windows,fluid_audit_width,fluid_audit_collapsed,facet_count,total_area;\n}\n";
    text += "procedure fluid_gomesh()\n{\n  conj_grad on;\n  g 20;\n";
    for (int i = 0; i < in.refinements; ++i)
        text += QString("  r; g ") + (i + 1 == in.refinements ? "30" : "20") + "; u; V; V; V;\n";
    text += "  fluid_relax(600);\n}\n";
    text += "procedure fluid_prepare(real fstart)\n{\n"
            "  fluid_gomesh();\n"
            "  fluid_setfill(fstart);\n"
            "  fluid_rampbond(" + shortest(in.bond) + ");\n"
            "  fluid_prepared := 1;\n}\n";
    text += "fluid_solve := {\n"
            "  fluid_prepare(" + shortest(in.startFill) + ");\n"
            "  fluid_relax(" + QString::number(in.maxIterations) + ");\n"
            "  fluid_polish(" + QString::number(in.polishIterations) + ");\n"
            "  fluid_sectorcheck();\n"
            "  fluid_audit_print();\n}\n";
    const QString gx = in.moments.value(0);
    const QString gy = in.moments.value(1);
    const QString gz = in.moments.value(2);
    auto row = [&](const QString &label) {
        return "    vgas := body[1].volume; vliquid := fluid_tank_volume-vgas;\n"
               "    xgas := " + gx + ".value/vgas; ygas := " + gy + ".value/vgas; zgas := " + gz + ".value/vgas;\n"
               "    xliquid := (" + shortest(in.tankMoment.x) + "-" + gx + ".value)/vliquid;\n"
               "    yliquid := (" + shortest(in.tankMoment.y) + "-" + gy + ".value)/vliquid;\n"
               "    zliquid := (" + shortest(in.tankMoment.z) + "-" + gz + ".value)/vliquid;\n"
               "    printf \"FLUID_SWEEP,%.10g,%.10g,%s,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%.10g,%d,%d\\n\",\n"
               "      sweepvalue,fluid_bond,\"" + label + "\",vgas,xgas,ygas,zgas,xliquid,yliquid,zliquid,total_energy,\n"
               "      fluid_audit_failures,fluid_relax_iterations;\n"
               "    fluid_audit_print();\n";
    };
    const double intervals = std::round(std::fabs(in.to - in.from) / in.step);
    const QString last = QString::number(int(intervals));
    const double signedStep = in.to < in.from ? -in.step : in.step;
    text += "procedure fluid_sweep()\n{\n"
            "  local index, sweepvalue, vgas, vliquid, xgas, ygas, zgas, xliquid, yliquid, zliquid;\n"
            "  fluid_prepare(" + shortest(in.from) + ");\n";
    if (in.to > in.from)
        text += "  fluid_relax(3000); fluid_polish(3000);\n";
    text += "  for (index := 0; index <= " + last + "; index += 1)\n  {\n"
            "    if breakflag != 0 then return;\n"
            "    sweepvalue := (index == " + last + " ? " + shortest(in.to) + " : " + shortest(in.from) + "+(" + shortest(signedStep) + ")*index);\n"
            "    if index > 0 then fluid_setfill(sweepvalue);\n"
            "    fluid_relax(" + QString::number(in.maxIterations) + "); fluid_polish(" + QString::number(in.polishIterations) + ");\n"
            "    fluid_sectorcheck();\n"
        + row(in.seedName);
    for (const auto &push : in.pushes) {
        text += "    if breakflag != 0 then return;\n"
                "    fluid_pushrelax(" + shortest(push.x) + "," + shortest(push.y) + "," + shortest(push.z) + "," + shortest(in.pushBond)
            + "," + QString::number(in.pushSteps) + "," + QString::number(in.polishIterations) + "); fluid_polish(" + QString::number(in.polishIterations) + ");\n"
                "    fluid_sectorcheck();\n"
            + row(in.seedName + " " + pushLabel(push));
    }
    text += "  };\n}\n";
    return text;
}
std::optional<SeamAudit> parseSeamAudit(const QString &line)
{
    const auto f = line.trimmed().split(',');
    if (f.size() != 19 || f[0] != "FLUID_SEAM_AUDIT")
        return std::nullopt;
    bool ok = true;
    auto real = [&](int i) {
        bool good = false;
        const double v = f[i].toDouble(&good);
        ok = ok && good && std::isfinite(v);
        return v;
    };
    auto integer = [&](int i) {
        bool good = false;
        const double v = f[i].toDouble(&good);
        ok = ok && good && std::isfinite(v);
        return int(std::lround(v));
    };
    SeamAudit a;
    a.seed = f[1].trimmed();
    a.bad = integer(2);
    a.missing = integer(3);
    a.degenerate = integer(4);
    a.edgeRatio = real(5);
    a.areaRatio = real(6);
    a.volumeError = real(7);
    a.iterations = integer(8);
    a.converged = integer(9);
    a.change = real(10);
    a.euler = integer(11);
    a.topologyFailed = integer(12);
    a.wall = integer(13);
    a.windows = integer(14);
    a.width = real(15);
    a.collapsed = integer(16);
    a.facets = integer(17);
    a.area = real(18);
    if (!ok)
        return std::nullopt;
    return a;
}
QString seamRowState(const SeamAudit &a, int meshTarget, double bond, Vec3 acceleration, Vec3 tankCentroid,
                     Vec3 gasCentroid, Vec3 liquidCentroid, double gasVolume)
{
    if (a.topologyFailed)
        return "topology";
    if (a.bad || a.missing)
        return "constraint";
    if (a.collapsed)
        return "collapsed crossing";
    if (a.wall)
        return "wall contact";
    if (!a.converged)
        return "not converged";
    if (a.degenerate || !(a.edgeRatio <= 10) || !(a.areaRatio <= 100) || a.facets < 0.75 * meshTarget)
        return "mesh";
    if (!(a.volumeError <= 1e-7))
        return "volume";
    const double sphere = std::cbrt(36 * std::acos(-1.0) * gasVolume * gasVolume);
    if (a.area < 0.998 * sphere)
        return "area";
    if (bond > 0 && norm(acceleration) > 0) {
        if (!(dot(gasCentroid - tankCentroid, acceleration) > 0) || !(dot(liquidCentroid - tankCentroid, acceleration) < 0))
            return "buoyancy";
    }
    return "valid";
}
}
```

#### Test segment for gui/tests/test_zerovanes.cpp
```cpp
#include "unit.h"
#include "fluid/convexpieces.h"
#include "fluid/containment.h"
#include "fluid/vaneset.h"
#include "fluid/vecmath.h"
#include <QMap>
#include <QSet>
#include <cmath>
#include "fluid/seamseed.h"
#include "fluid/seamprogram.h"
#include "authoring/programsource.h"
using namespace Fluid;
namespace {
// fe/vanetank-zero-thickness.fe: RD 1, HC 0.6, BB 0.5, VW 0.15, UVH 0.35, FILL 0.8, SA 0.9, SB 0.3.
const double Pi = std::acos(-1.0);
const double VTank = 2 * Pi * 0.6 + 4.0 / 3 * Pi * 0.5;
const double SH = (1 - 0.8) * VTank / (4 * (0.81 - 0.09));
PlateObstacle homeworkVane()
{
    const QVector<QPointF> outline{{0, -1.3}, {1.3, -1.3}, {1.3, -0.6}, {0.15, -0.6}, {0.15, 0.95}, {1.3, 0.95}, {1.3, 1.3}, {0, 1.3}};
    PlateObstacle plate;
    plate.origin = {0, 0, 0};
    plate.eu = {1, 0, 0};
    plate.ev = {0, 0, 1};
    plate.n = cross(plate.eu, plate.ev);
    QString error;
    plate.pieces = convexPieces(outline, &error);
    return plate;
}
Containment homeworkTank()
{
    return domedTank({0, 0, 0}, {0, 0, 1}, 1, 1.2, 0.5, 0.5);
}
VaneSet homeworkSet()
{
    QString error;
    auto set = radialVanes(homeworkVane(), {0, 0, 0}, {0, 0, 1}, 4, &error);
    set->window = *vaneWindow(*set, homeworkTank(), &error);
    return *set;
}
QVector<Vec3> diamond(double r, double z)
{
    return {{r, 0, z}, {0, r, z}, {-r, 0, z}, {0, -r, z}};
}
QString key(Vec3 p)
{
    auto c = [](double v) { return QString::number(std::round(v * 1e9) / 1e9 + 0.0, 'f', 9); };
    return c(p.x) + "," + c(p.y) + "," + c(p.z);
}
}
UNIT_SUITE(fluidSeamProgram)
{
    SeamProgramInputs in;
    in.set = homeworkSet();
    in.constraints = vaneConstraints(in.set);
    in.tankExpression = "1-(x^2+y^2)";
    in.tankVolume = VTank;
    in.bond = 0.3;
    in.acceleration = {0, 1, 0};
    in.seedName = "W2";
    in.seedEuler = 2;
    in.pushes = {{1, 0, 0}};
    in.moments = {"moment_Gas_x", "moment_Gas_y", "moment_Gas_z"};
    in.patches = {{"zv_plane_1", {0, 0.15, 0, 0, -0.6, 0.95}}};
    in.displayConstraints = {"zv_plane_1", "zv_plane_2"};
    const QString text = seamProgramText(in);
    u.check(seamMeshTarget(in) == 4096, "mesh target 64*4^3");
    u.check(text.contains("fluid_seed_name := \"W2\";") && text.contains("fluid_seed_chi := 2;"), "seed identity");
    u.check(text.contains("if vv.on_constraint zv_win_1 and (vv.x-0.15)*(1-vv.x) < -1e-8 then bad := 1;"), "window check text");
    u.check(text.contains("if vv.on_constraint zv_plane_2 and abs(vv.x) > 1e-8 then bad := 1;"), "plane check text");
    u.check(text.contains("return 1-(xx^2+yy^2);"), "tank function");
    u.check(text.contains("fluid_pushrelax(1,0,0,0.1,30,1500); fluid_polish(1500);"), "V25c push row");
    u.check(text.contains("\"W2 +x\""), "push row label");
    u.check(text.contains("  r; g 20; u; V; V; V;\n  r; g 20; u; V; V; V;\n  r; g 30; u; V; V; V;\n"), "hand gomesh schedule");
    u.check(!text.contains("u 3") && !text.contains("V 3") && !text.contains("g steps"), "no opaque forms");
    const auto imported = Authoring::importProgramText(text.toUtf8());
    QStringList opaque;
    for (const auto &o : imported.opaque)
        opaque.append(o.label);
    u.check(imported.valid && imported.opaque.isEmpty(), "imports as typed Program blocks: " + opaque.join("; "));
    const auto audit = parseSeamAudit("FLUID_SEAM_AUDIT,W2,0,0,0,4.64,9.8,5e-10,350,1,1.2e-8,2,0,0,2,0.812876,0,4726,5.58051");
    u.check(audit && audit->seed == "W2" && audit->facets == 4726 && audit->windows == 2, "audit line parsed");
    u.check(!parseSeamAudit("FLUID_SEAM_AUDIT,W2,0") && !parseSeamAudit("FLUID_SWEEP,1,2"), "short or foreign lines refused");
    if (audit) {
        const Vec3 zero;
        u.check(seamRowState(*audit, 4096, 0, zero, zero, {0.37, 0.37, 0.01}, {-0.09, -0.09, 0}, 1.17286) == "valid", "valid row");
        auto wall = *audit;
        wall.wall = 15;
        u.check(seamRowState(wall, 4096, 0, zero, zero, zero, zero, 1.17286) == "wall contact", "wall contact row");
        auto collapsed = *audit;
        collapsed.collapsed = 1;
        collapsed.wall = 3;
        u.check(seamRowState(collapsed, 4096, 0, zero, zero, zero, zero, 1.17286) == "collapsed crossing", "collapse outranks wall contact");
        u.check(seamRowState(*audit, 4096, 0.3, {0, 1, 0}, zero, {0, -0.1, 0}, {0, 0.1, 0}, 1.17286) == "buoyancy", "buoyancy sign checked");
    }
}
```


**Tests and commands:** Build both targets and run the named unit suite(s) `fluidSeamProgram` with the appended filtered commands; native smoke and affected routes use the appended gate matrix. Expect 16 checks in this suite, zero failures; across Tasks 2-4 expect 61. A different count needs explanation, not a rewritten expected count.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-4-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(fluid): add seamprogram zero-vane logic`. Do not advance past a failing required gate.

### Task 5: Route zero obstacles through FreeBodyConstraints

**Tier B; phase ZV1. Dependencies:** Tasks 1-4.

**Read only these ranges** (plus appended Global Constraints):

- `gui/fluid/freebody.h:1-34`
- `gui/fluid/freebody.cpp:200-464`
- `gui/fluid/obstacleprofiles.h:1-9`
- `gui/fluid/obstacle.h:1-29`
- `gui/tests/test_freebody.cpp:1-110`

**Allowed edits:** gui/fluid/freebody.h/.cpp, gui/tests/test_zerovanegen.cpp, gui/CMakeLists.txt.

**Rules and implementation:**

Add these parallel provenance vectors to FreeBodyConstraints (all geometry in
model units, before copy expansion):
```cpp
QVector<PlateObstacle> zeroPlates;
QVector<Id> zeroFeatures;
QVector<Vec3> zeroAxisPoints, zeroAxisDirections;
QVector<int> zeroCounts;
```

Implement in three local edits: (1) move count and nested-parenthesis-aware CSV
axis parsing above the finite-thickness branch, after finite polygon validation;
(2) rotate the base plate once and translate origin once, common to both modes;
(3) for dims.value("thickness")=="zero", validate integer count 2..1000,
finite point/direction and radialVanes compatibility, append one base descriptor
and aligned metadata, then continue. Do not parse/evaluate half_thickness for
zero mode or append plate distance constraints/ordinary obstacles. Reject unknown
nonempty thickness modes. For finite mode preserve all old thickness validation,
copy expansion and physical-union behavior, including the reserved L check.
Do not move the placement twice. sketchObstaclePlate already returns a frame;
retain its exact local/global semantics. The generator and scene consume the
same zero arrays; no independent re-parsing of copy placement.

Write fluidZeroFreeBody: homework sketch -> one zero plate/four copies and no
finite obstacles; missing thickness retains existing field text; zero ignores
invalid unused half_thickness; translated/rotated base maps exactly once;
invalid copy axis/count/unsupported outline returns feature-named error;
finite opposing copies still union as before.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidZeroFreeBody`, `fluidGeneratorFreeBody`, `fluidObstacleUnion` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-5-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(fluid): collect zero-thickness radial obstacle descriptors`. Do not advance past a failing required gate.

### Task 6: Resolve Extrude distance, volume and liquid-fill extents

**Tier B; phase ZV1. Dependencies:** Tasks 1-5.

**Read only these ranges** (plus appended Global Constraints):

- `gui/fluid/profiles.h:1-29`
- `gui/fluid/profiles.cpp:387-486`
- `gui/fluid/evaluator.h:1-16`
- `gui/fluid/tankvolume.h:1-13`
- `gui/fluid/fluiddesign.h:1-80`
- `gui/fluid/units.h:1-17`

**Allowed edits:** gui/fluid/profiles.h/.cpp, gui/tests/test_zeroextent.cpp, gui/CMakeLists.txt.

**Rules and implementation:**

Add this geometry helper, shared by extrusion evaluation and Task 11's readout:
```cpp
// areaSI includes outer loop minus holes; result is full extrusion length in SI.
std::optional<double> extrudeExtentLength(const FluidDesign &, const Feature &,
    const Evaluator &, double areaSI, QString *error);
```

Replace only e.length(f.distance) in sketchSolid's Extrude branch with this
helper after computing profile net area (use existing exact segment area
calculation, not polygon sampling). distance/default delegates to old length
evaluation; volume evaluates positive volume in design length cubed, converts
once to SI^3 and divides by areaSI; fill evaluates 0<f<1 as liquid fraction,
requires one active DomedTank, computes Vgas=(1-f)*Vtank and length=Vgas/areaSI.
Vtank=pi*R^2*(L+(2/3)*R*(low+high)); use domedTankMoments for the same result
and placement. Feature distance remains the saved distance in default mode;
dims[extent] is distance|volume|fill and extent_value holds the other expression.
Reject nonfinite, zero/negative area, invalid expression, f endpoints, ambiguous
tank and unknown mode. Symmetric still means bottom=-length/2, top=+length/2.
Seed keep-fraction does not change this base annulus length; setfill ramps open
seeds to the full target just like V25c. Do not stretch selected sectors to
recover target volume before prepare.

fluidZeroExtent: default distance byte/geometry compatibility; volume=area*length;
annulus holes subtracted; circle/arc exact area; fill .8 tank R1,L1.2,aspects.5
=> Vgas=.2*(1.2*pi+2*pi/3); asymmetric dome moments; mm/SI/dimensionless scale
conversion; symmetric caps; invalid/ambiguous cases; changing tank dimensions
updates derived length.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidZeroExtent`, `sketchProfiles`, `fluidDomedGeometry`, `fluidTankVolume` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-6-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(fluid): support volume and fill based extrusion extents`. Do not advance past a failing required gate.

### Task 7: Generate a complete typed zero-vane study

**Tier C; phase ZV1. Dependencies:** Tasks 1-6.

**Read only these ranges** (plus appended Global Constraints):

- `gui/fluid/generator.h:1-45`
- `gui/fluid/generator.cpp:923-1010`
- `gui/fluid/bodymoments.h:1-10`
- `gui/fluid/freebody.h:1-34`
- `gui/authoring/modeldocument.h:1-180`
- `gui/fluid/sweepintegration.cpp:1-105`
- `planning/fluid/archive/zero-vanes-draft/zz_seamemit.cpp:1-124`
- `planning/fluid/validation/ZV-plan-probe.md:1-160` (planning rerun and known blocker)

**Allowed edits:** gui/fluid/zerovanegen.h/.cpp, gui/fluid/generator.h/.cpp, gui/fluid/sweepintegration.cpp, gui/tests/test_zerovanegen.cpp, gui/CMakeLists.txt.

**Rules and implementation:**

Do this in bounded local steps: layout/validation; typed geometry emission;
quantities and program wiring; generator dispatch and negative tests. Each
step builds and runs fluidZeroVaneGenerator. This is Tier C: no complete
full-generator draft was verified in the planning pass. Diagnose the planning
probe's failed mesh/convergence audit before claiming physics acceptance:
compare initial mesh/tag ordering, schedule, tiny edges/facets and inheritance
against the hand run. A required correction to Tier A code is a separately
reported scoped fix with evidence and the same frozen thresholds; numerical
energy agreement alone is insufficient. The throwaway emitter
is a mapping example, not a production generator or provenance implementation.

New copied contract (zerovanegen.h includes generator.h, freebody.h, seamseed.h):
```cpp
struct ZeroVaneLayout {
    Id bodyFeature, obstacleFeature, containerFeature;
    Containment container;
    VaneSet set;
    VaneConstraints constraints;
    SeedState state;
    SeedSummary summary;
    SeamSeed seed;
    double tankVolume = 0;
    Vec3 tankMoment;
    QStringList errors;
};
bool zeroVaneDesign(const FluidDesign &); // any active thickness=zero Obstacle
ZeroVaneLayout zeroVaneLayout(const FluidDesign &);
GeneratedStudy generateZeroVanes(const FluidDesign &, const GenerateOptions & = {});
```

Add GeneratedStudy::SeamInfo seam with this copied interface (include
seamprogram.h for the audit inputs and seamseed.h for seed records):
```cpp
struct SeamInfo {
    bool enabled = false;
    Id bodyFeature, obstacleFeature, containerFeature;
    VaneSet set;
    VaneConstraints constraints;
    SeedState state;
    QVector<SeedVariant> variants;
    int meshTarget = 0, expectedEuler = 0;
    double tankVolume = 0;
    Vec3 tankMoment;
    Vec3 acceleration;
};
SeamInfo seam;
```

1. zeroVaneDesign must detect malformed zero designs too, so they route to a
clear rejection instead of generic thick-plate fallback. zeroVaneLayout uses
evaluate/bodySolids and freeBodyConstraints's zero descriptors, exact extrusion
profile/frame and annulus holes, not a name-based homework special case. Enforce
the v1 limits in Global Constraints, explicit dimensionless scale, coaxial tank
and normal, one connected valid seed, no intersecting/unsupported loops. Parse
seed_state strictly (empty => ring) and variants without dropping malformed
records. Compute window with vaneWindow, constraints with vaneConstraints,
mesh with seamSeed. Fill tank moments via containmentMoments. Validate every
triangle's outward orientation relative to the known seed patch; total signed
volume alone is insufficient. Verify all seed vertices satisfy all carried
constraints/tank within 1e-8; refuse degenerate/improper starts.
2. Populate Authoring ModelDocument records using stable generated author IDs;
constraint 1 global nonnegative containment, then distinct named vane constraints;
vertices with per-vertex tags, canonical undirected edge map and signed face refs,
facets with triangle tags, positive-volume body 1 target=seed.volume. Assign tags
to edges even when neither current endpoint needs an equality; refinement must
inherit. Follow zz_seamemit's canonical edge ordering exactly. No hand .fe text
concatenation as the public generator, no opaque blocks.
3. Emit the dimensionless gas energy and acceleration quantity with the same sign
as V25c; call addBodyMoments(study) before seamProgramText, supply its actual
moment names. Set bodyNames/bodyFeatures/bodyFeatureMembers, container identities,
containers, containerBodies/containerBodyFeatures/containerPhases, bodyBondLoads,
requestedBaseBond and seam metadata so Results/complement/provenance work.
Define fluid_bond, ax/ay/az, fill/tank_volume controls with one symbol identity;
Program assignments to header parameters must bind, not collide. Reuse/refactor
appendProcedures into a shared internal typed append helper if necessary, retaining
all existing finite-obstacle collision tests; do not remove collision checks.
Import seamProgramText, require valid and opaque.empty(), bind procedure calls,
use Scales from effectiveUnits. No duplicate globals or repeated solve hooks.
4. Build display patches from tank bounds and each clipped vaneRegion piece;
plane labels may be shared by opposite copies but boxes stay separate. Respect
the 16-row display-array bounds (refuse overflow). Set tank guard/selection as
the accepted D-203 display convention. Patches are finite, no infinite plane fill.
5. In generateEffective branch before generateBodies/canonical/obstacleHooks/
integrateSweepProcedures: zeroVaneDesign -> generateZeroVanes, append experimental
warnings and return. Outer generate still adds stored design ID/hash provenance.
Do not call generic obstacle hooks or integrateSweep a second time. Retain report
procedure binding through a shared helper or inside the new path; verify
fluid_report()/Results operate on the zero study.

fluidZeroVaneGenerator covers complete emit/import, all unsupported combinations,
empty vs malformed seed strings, mismatched scopes, 16-row overflow, transformed
layout, parameter collisions, report moments and no finite-obstacle procedures.
Task 8 supplies the independent exact hand comparison.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidZeroVaneGenerator`, `fluidSweepIntegration`, `fluidGenerator` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-7-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(fluid): generate typed zero-vane studies`. Do not advance past a failing required gate.

### Task 8: Prove generator equivalence to the accepted hand seed

**Tier B; phase ZV1. Dependencies:** Tasks 1-7.

**Read only these ranges** (plus appended Global Constraints):

- `gui/tests/test_zerovanes.cpp:1-50` (created by an earlier task; relocate its named interface if shorter)
- `gui/tests/test_tankphysicsgate.cpp:1-110`
- `planning/fluid/archive/zero-vanes-draft/zz_seamemit.cpp:1-124`
- `planning/fluid/validation/PT2-ring-seeds.cjs:1-180`
- `gui/fluid/generator.h:1-45`
- `gui/fluid/templates.h:1-15`

**Allowed edits:** gui/tests/test_zerovanegen.cpp, gui/tests/zerovanefixture.h, gui/CMakeLists.txt, planning/fluid/validation/ZV1-equivalence.txt.

**Rules and implementation:**

Create a reusable dimensionless fixture through production command/sketch
interfaces with stable IDs, not a copied .fe or an opaque imported document.
Tank R1,L1.2,aspects .5, axis z at origin. Vane in XZ:
(0,-1.3),(1.3,-1.3),(1.3,-.6),(.15,-.6),(.15,.95),(1.3,.95),
(1.3,1.3),(0,1.3); copies4 about z. Gas annulus outer diamond
(+/- .9,0),(0,+/- .9), inner diamond at .3; symmetric distance 2*SH,
SH=.2*Vtank/[4*(.81-.09)]. Role Gas, fixed volume; gravity Bo0/+y.

Expose test-only emission by environment ZV_EMIT_DIR in the named suite,
writing generated-W1..W4.fe plus a manifest JSON (hashes, seed, Euler, target,
mesh target, generation settings). This is a test hook, not production global
state. Also emit generated-W2-Bo03.fe with baked +y Bo.3, W2-Bo0.fe (same bytes
as generated-W2.fe) and W4-Bo0-fill020.fe whose program starts fresh at .20
with in.from=.20; preserve the original .80-seeded geometry in that low-fill
model so prepare matches V25c's gomesh then fill ramp. Include the case/model
mapping in manifest.json; Task9 must not silently run a Bo0 program for Bo.3.
Read the hand reference through its Authoring importer where possible,
compare parsed coordinates rounded only for matching at 1e-12, signed oriented
edges/triangles and every vertex/edge/facet tag by the explicit name map in
Task 2. Never compare internal AuthorId identity. W4 equals hand exactly
32/96/64; W1/W2/W3 match independent PT2-ring-seeds.cjs connectivity/counts.
Test outward orientation, all edges valence2, Euler, constraint formulas and
initial volume per seed. Verify typed program round-trip with zero opaque blocks,
existing display arrays finite patches and correct moments. Repeat with a
nontrivial common rigid transform: local constraints/coordinates transform once.
Check finite old fixture emits identical bytes. Record fields compared and exact
counts in compact ZV1-equivalence.txt, not merely 'looks equivalent'.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidZeroVaneEquivalence`, `fluidZeroVaneGenerator` with the appended filtered commands; native smoke and affected routes use the appended gate matrix. Run the suite with ZV_EMIT_DIR=build-zero-vanes/emitted to supply Task 9. Preserve the accepted fe/vanetank-zero-thickness.fe unchanged.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-8-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `test(fluid): compare zero-vane emission with hand reference`. Do not advance past a failing required gate.

### Task 9: Run fresh CLI numerical gates and prepare ZV1 checkpoint

**Tier B; phase ZV1. Dependencies:** Tasks 1-8.

**Read only these ranges** (plus appended Global Constraints):

- `planning/fluid/validation/PT2-ring-phaseA-V25-results.md:1-145`
- `planning/fluid/validation/PT2-ring-phaseA-V25-settings.md:95-125`
- `planning/fluid/validation/PT2-ring-phaseA-V25c-sweep.cmd:1-20`
- `planning/fluid/validation/PT2-ring-audit.cjs:1-177`
- `planning/fluid/archive/zero-vanes-draft/row.cmd:1-5`
- `planning/fluid/archive/zero-vanes-draft/zz_seamemit.cpp:10-50`

**Allowed edits:** planning/fluid/validation/ZV-cli.cjs, planning/fluid/validation/ZV-audit.cjs, planning/fluid/validation/ZV1.txt, planning/gui/validation/zero-vanes-ZV1/checks.txt.

**Rules and implementation:**

Implement a Node child_process.spawn runner with explicit exe/args/cwd/env,
both pipes drained to files under build-zero-vanes/cli, bounded 5400s per case,
record pid/start/end/exit/signal, input hashes, counts and timeout. Never use
execSync or dump full iteration logs to tools. Interface:
node planning/fluid/validation/ZV-cli.cjs --exe build-native/bin/evolver.exe
--models build-zero-vanes/emitted --out build-zero-vanes/cli --summary
planning/fluid/validation/ZV1.txt. Fail on missing row/audit, nonzero exit,
timeout, invalid row, or any tolerance violation. No widening or retries hidden.

Run these fixed cases using generated emission and independent hand seeds, each
fresh. W2 Bo0 f.80: fluid_prepare(.8); relax2000/polish1500; sectorcheck/audit;
reference E=5.58068, liquid z=-.0020 (user's pre-push comparison).
W2 Bo.3 f.80: prepare +y Bo.3, relax/polish, transverse +x push
(.1,30,1500), polish/sectorcheck: post-push E=5.42001,z=-.0289.
W4 Bo0 f.20: fresh ring low-fill schedule per V25c sweep-up (settle3000 /
polish3000 then relax2000/polish1500); relaxed reference
E=15.5895651197, liquid z=-.59341036073, facets3986, chi0, valid baseline.
This row was recovered during planning from .sdd/tank/phaseA-v25c/rows.csv:36;
file SHA256 3c597ec3c3533705d379b6883b1ae1be9db09fec20e48d79c9e13efde0b5025b.
The same accepted results record freezes that file hash. Its W4-shake row at
line37 is invalid (volume+unconverged), E15.5922784595,z=-.593074797901;
never substitute it as a valid post-push state. Reference-only local logs may
be absent on another machine: use the frozen baseline numbers above and
reproduce the accepted hand schedule; keep provenance receipt in ZV1.txt.
Do not use the .25 ring energy as the .20 reference or claim a valid range.
For each, independent generated-engine run and fresh CLI receive identical
commands, compare 1e-12 relative energy and volume/constraint diagnostics.
Reference comparisons use .005 relative E and .01 RD absolute z. Dump meshes
for PT2-ring-audit.cjs independent topology/tag/quality checks. That script
requires hand names and RD/HC/BB/VW/UVH/SEED_CHI metadata; it cannot consume
generated dumps unchanged. ZV-audit.cjs must create a separate normalized copy
under build-zero-vanes/ (never alter the real dump): map zv_lock_1..4 to
ypos,xpos,xneg,yneg, zv_plane_1/2 to yzero,xzero, zv_win_1..4 to
xpv,ypv,xnv,ynv and zv_height to vz using whole identifier tokens; add explicit
PARAMETER RD=1, HC=.6, BB=.5, VW=.15, UVH=.35, SEED_CHI=expectedEuler
only when absent. Freeze/hash this mapping, refuse conflicting metadata and
apply it only to the aligned homework reference gate, not arbitrary geometry.
Call the unchanged independent auditor on that copy, preserving coordinates,
topology and all tags. Record both hashes and auditor output. Include volume
target, actual/residual, chi, facets, convergence, constraint/wall/collapse flags.
Low-fill unresolved post-push is expected history; report separately from the
valid relaxed-row generation gate. ZV1 cannot claim all post-push fills resolved.

Exact filtered execution (background process so the session can keep reporting):
```powershell
$env:EVOLVERPATH="$PWD/fe;$PWD/doc"
$p=Start-Process node -ArgumentList 'planning/fluid/validation/ZV-cli.cjs','--exe','build-native/bin/evolver.exe','--models','build-zero-vanes/emitted','--out','build-zero-vanes/cli','--summary','planning/fluid/validation/ZV1.txt' -RedirectStandardOutput build-zero-vanes/cli-run.log -RedirectStandardError build-zero-vanes/cli-run.err -WindowStyle Hidden -PassThru
$p.Id
# Later, inspect bounded status; never wait >60s without a user update.
Get-Content planning/fluid/validation/ZV1.txt -Tail 35
Get-Content build-zero-vanes/cli-run.err -Tail 15
```

Prepare ZV1 evidence and all-unit summary, then checkpoint review/approval.
Failure requires diagnosis and a scoped fix, not a passing label.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidZeroVaneEquivalence`, `fluidZeroVaneGenerator` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-9-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `test(fluid): gate zero-vane generator against V25c CLI rows`. Do not advance past a failing required gate.

### Task 10: Add Obstacle Thickness and derived constraints Properties

**Tier B; phase ZV2. Dependencies:** Tasks 1-9.

**Read only these ranges** (plus appended Global Constraints):

- `gui/fluid/roleproperties.cpp:1-130`
- `gui/fluid/designpanels.cpp:1-150`
- `gui/fluid/freebody.h:1-34`
- `gui/fluid/vaneset.h:1-200` (created by an earlier task; relocate its named interface if shorter)
- `gui/theme.h:1-20`

**Allowed edits:** gui/fluid/roleproperties.cpp, gui/fluid/designpanels.cpp, gui/shell.h only declarations if needed.

**Rules and implementation:**

Consume zeroVaneLayout(design) and VaneConstraints, never evaluate Evolver
runtime state. Add QComboBox designObstacleThickness labelled Thickness, choices
Finite / Zero (vane), data finite/zero, min width160, height28. Place above
existing designObstacleHalfThickness. Finite is default and removes thickness
key; Zero writes thickness=zero, hides Half thickness plus its error/validation
row, preserves its old saved value. Copies/Copy axis remain in both modes.
Switching zero with count1 shows an actionable 'At least 2 copies required';
do not auto-change count. Local geometry preview updates once per accepted edit.

Below copy axis add collapsible QGroupBox designVaneDerived, title Derived
constraints, initially expanded only for zero, max height200 with scroll.
Read-only labels designVaneWindow and designVaneSectorCount; read-only tree
designVaneConstraintList columns Type / Expression widths80/remaining, row22,
show Sector lock, Seam plane, Window, Height grouped by semantic labels
(+x/+y/-x/-y for homework). Window text: r = 0.15 .. 1; z = -0.6 .. 0.95
in model units. Read-only status designVaneError word-wrapped. No editable
constraint ID/expression inputs. Panel minimum width300; margins12/spacing8;
label width112, field min width160; overflow scrolls, never clips.

| Input | Effect | Undo |
| --- | --- | --- |
| Thickness activated | applyDesignEdit; rebuild rows/scene once | one |
| Copies committed | existing handler, rederive window/map | one |
| Axis activated | existing handler, rederive or feature-named error | one |
| Expand derived block | presentation only | none |

Use dark panel #22262e/border #3a404b/text #e6e9ef/muted #a3abb8;
invalid text #f05252, seam swatch #39c5bb via theme equivalents. Test legacy
finite property controls still behave. Route assertions are added in Task 15;
until then exercise this production UI manually off-desktop and record it.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidZeroFreeBody`, `fluidZeroVaneGenerator` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-10-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(gui): expose zero-vane obstacle mode and derived constraints`. Do not advance past a failing required gate.

### Task 11: Add Extrude Extent choice and computed distance readout

**Tier B; phase ZV2. Dependencies:** Tasks 1-10.

**Read only these ranges** (plus appended Global Constraints):

- `gui/fluid/designcommandmodel.cpp:130-260`
- `gui/fluid/designcommandmodel.cpp:318-435`
- `gui/fluid/commandsession.cpp:1-140`
- `gui/fluid/commanddialog.cpp:100-190`
- `gui/fluid/commandhandles.cpp:1-100`
- `gui/fluid/profiles.h:1-29`

**Allowed edits:** gui/fluid/designcommandmodel.cpp, gui/fluid/commandsession.cpp, gui/fluid/commanddialog.cpp, gui/fluid/commandhandles.cpp, gui/tests/test_zeroextent.cpp.

**Rules and implementation:**

CommandField contract is {key,label,value,type,choices}; add Choice key extent
for closed Gas Extrude only, after profile/role and before distance, choices
Distance / Volume / Liquid fill fraction (map to distance|volume|fill on save).
Object commandField_extent is min160x28; reuse commandField_distance for the
expression row but relabel Distance / Gas volume / Liquid fill fraction.
Do not store volume/fill into Feature::distance. Save non-distance into dims
extent and extent_value. Return to Distance removes both keys and restores
the saved distance. CommandSession keeps typed values when extent changes;
rebuild rows by queued invocation as axis_source does, avoiding deleted-widget
callbacks. Role changes away from Gas hide unsupported modes with a clear
validation message if a non-default mode is still selected; no silent conversion.

Add QLabel commandExtentDistance under expression row, min height20, muted
#a3abb8, text 'Computed distance: <value> <length unit>' for volume/fill using
extrudeExtentLength(design,feature,evaluator,areaSI,&why). In distance mode hide
it. Fill hint 'Liquid fraction; gas volume = (1-fill) x tank volume'. Invalid
expression shows existing error #f05252, disables commandDialogOk, preserves
draft and focus; Cancel edits nothing. Symmetric still uses total extent.
Disable distance drag handles for non-distance modes with tooltip 'Change the
extent value in the dialog'; no inverse volume/fill calculation by gizmo.
Margins12/spacing8, row min28, expression width>=160, derived row wraps.

Tests: CommandSession before() unchanged on all previews; switch modes retains
values, Cancel no hash/Undo change, OK one edit and expected dims, default old
documents unchanged, gas volume vs liquid fraction labels, invalid endpoints,
height matches geometry/helper to 1e-12. Add route coverage in Task 15.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidZeroExtent`, `designCommandModel`, `designCommandHandles` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-11-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(gui): expose extrusion volume and liquid-fill extents`. Do not advance past a failing required gate.

### Task 12: Render clipped vanes, window outlines and seam seed preview

**Tier B; phase ZV2. Dependencies:** Tasks 1-11.

**Read only these ranges** (plus appended Global Constraints):

- `gui/fluid/designscene.h:1-23`
- `gui/fluid/designscene.cpp:1-114`
- `gui/fluid/zerovanegen.h:1-200` (created by an earlier task; relocate its named interface if shorter)
- `gui/viewport.cpp:1-65`
- `gui/theme.h:1-20`
- `gui/tests/test_designscene.cpp:1-55`

**Allowed edits:** gui/fluid/designscene.h/.cpp, gui/tests/test_zerovanescene.cpp, gui/CMakeLists.txt; viewport renderer only if cap tint requires an additive scene field.

**Rules and implementation:**

Consume zeroVaneLayout once per tessellation. For each copy transform
vaneRegion/windowRegion clipped by sectionPolygon, use actual world frame;
no rectangular unbounded plate proxy. Triangulate each convex vane piece with
the existing scene tessellation style; alpha .40 orange #ffb454. Draw window
perimeter teal #39c5bb at 2 logical px and seam edges in contactLines. The
physical mesh is seed.mesh, fluid #4b9cdb alpha .55; cap triangles from
triangleCap are amber #f5a524 alpha .55 and carry the Gas feature pick identity.
Avoid duplicate internal radial lines, depth fighting and caps on open crossings.
Selection outline #ffd21a takes priority without recoloring numerical tags.
Hidden obstacle hides its rendered vane and window only; hidden Gas hides seed.
Every finite vertex is included in fit bounds. Section clipping and local camera
still work. Unsupported zero layout shows the Properties diagnostic and omits
invalid geometry; it must not render the old finite-plate fallback.

fluidZeroVaneScene tests: four clipped copies all within tank section, no vane
face inside opening, nonempty teal contact lines, W4 no amber caps, W2 two cap
boundaries, hidden and selected identities, one common rigid transform, finite
bounds and no document mutation. Pixel checks in Task 15 sample vane interior,
window line neighbourhood and open/closed seed caps under pinned Legacy/Dark;
pure tests verify geometry/tags independently of pixels.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidZeroVaneScene`, `fluidZeroVaneGenerator` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-12-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(gui): preview clipped zero vanes and seam seed caps`. Do not advance past a failing required gate.

### Task 13: Implement the accessible seed map widget

**Tier C; phase ZV2. Dependencies:** Tasks 1-12.

**Read only these ranges** (plus appended Global Constraints):

- `gui/fluid/seamseed.h:1-200` (created by an earlier task; relocate its named interface if shorter)
- `gui/fluid/seamseed.cpp:1-112` (created by an earlier task; relocate its named interface if shorter)
- `gui/fluid/sketchpalette.h:1-35`
- `gui/theme.h:1-20`
- `gui/fluid/sweepplot.cpp:1-52`

**Allowed edits:** gui/fluid/seedmap.h/.cpp, gui/tests/test_seedmap.cpp, gui/CMakeLists.txt.

**Rules and implementation:**

New widget copied interface (namespace Fluid; QWidget without Q_OBJECT is
acceptable, following existing std::function callbacks):
```cpp
class SeedMap : public QWidget {
public:
    explicit SeedMap(QWidget *parent = nullptr);
    void setSeed(const VaneSet &, const SeedState &);
    SeedState seed() const;
    SeedSummary summary() const;
    std::function<void(const SeedState &)> edited;
    QSize sizeHint() const override; // 280 x 260
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
};
```

Local step1: pure hit layout functions/test suite fluidSeedMapGeometry; step2
painting/focus/keyboard; step3 real production interaction in Task 15. Keep
widget file <=400 lines by extracting geometry helpers if needed. No engine.

Object designSeedMap, minimum240x240, preferred280x260, expanding horizontally,
strong focus, accessible name 'Starting shape seed map'. Draw disk centre
(width/2,(height-24)/2), radius min(width,height-24)/2-24; outer circle radius r,
inner hole .34r, count equal sectors ordered from set.e1 toward set.e2; copy0
at 3 o'clock, positive quarter-turn upward. Labels '+x', '+y', '-x', '-y' for
aligned homework, generic 'Vane N' otherwise. Footer height24, summary kept /
crossed windows. Radial separators 2px; crossing toggles are 12x12 circles at
.72r, hit disks radius10px. Hit priority toggle, then annular sector; hole,
outer label/margin and right-click are no-ops. Do not infer 3D camera changes.

| Action | State transition | Feedback |
| --- | --- | --- |
| Sector click | toggle keep[k]; clear adjacent open bits when removing | one edited callback |
| Window click with two neighbours kept | toggle open[k] | teal open / amber capped |
| Window click with absent neighbour | unchanged | tooltip 'Keep both adjacent sectors first' |
| Arrow keys | previous/next focus among count sectors then count windows | 2px accent focus ring |
| Space/Enter | activate focused item like click | one callback |
| Escape | clear hover/focus item; retain saved state | no callback |
| setSeed | replace displayed value, no edited callback | redraw |

Keep proposed invalid states visible with error summary; parent controls decide
whether to commit/refuse. Invalid state must not generate silently. Empty sector
fill #2b3039, kept #4b9cdb alpha .55, open teal #39c5bb, closed amber #f5a524,
vanes #ffb454 alpha .40, outline #3a404b, text #e6e9ef, hover #4c9aff alpha .20,
invalid #f05252. Use Theme equivalents for Light/System. Never rely on color
alone: open circle has connection stroke, closed has a cap bar; legends say
'Kept sector', 'Open window', 'Cap'. No editable IDs or new Browser group.

fluidSeedMapGeometry: centre/hole/outside misses, four-copy angular boundaries,
toggle priority, n=2/3/4/8/36, rotation frame labels, resize 240/280/420,
removing sector clears both adjacent openings, disconnected candidate has
invalid summary, keyboard parity, one callback, setSeed zero callbacks. Pixel
route probes empty/kept interiors, cap/open glyphs and focus; do not compare
antialiased 1px boundaries.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidSeedMapGeometry`, `fluidSeamSeed` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-13-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(gui): add starting-shape seed map widget`. Do not advance past a failing required gate.

### Task 14: Wire Gas Properties presets and saved seed variants

**Tier B; phase ZV2. Dependencies:** Tasks 1-13.

**Read only these ranges** (plus appended Global Constraints):

- `gui/fluid/designpanels.cpp:1-200`
- `gui/fluid/roleproperties.cpp:1-125`
- `gui/fluid/seamseed.h:1-200` (created by an earlier task; relocate its named interface if shorter)
- `gui/fluid/fluiddesign.h:1-80`
- `gui/fluid/designcommands.h:1-21`
- `gui/fluid/seedmap.h:1-200` (created by an earlier task; relocate its named interface if shorter)

**Allowed edits:** gui/fluid/roleproperties.cpp, gui/fluid/designpanels.cpp, gui/shell.h for helper declarations, gui/tests/test_seedvariants.cpp, gui/CMakeLists.txt.

**Rules and implementation:**

Only a compatible Gas Extrude shows group designGasStartingShape titled
Starting shape; finite designs retain existing Properties. Put designSeedMap,
then QComboBox designSeedPreset with W4 ring/W3/W2/W1/Custom (for count4;
otherwise derive available standardSeeds), height28 min width160, then
designSeedSummary word-wrap min40. Default ring is omitted from seed_state.
Preset/map commits normalized seedStateText through applyDesignEdit, one Undo;
ring clears the key. If map transition invalid, show candidate/error in the
widget with Revert button designSeedRevert; don't commit candidate to design.
Choosing valid preset clears candidate. Regeneration never uses a candidate.
Changing selection or Undo resets widget from saved design.

QTableWidget designSeedVariants columns Use / Name / Starting shape; row26,
height112..180, headers widths40/96/remaining, names max48 chars. Buttons
designSeedAddVariant 'Save current', designSeedRemoveVariant 'Remove' 104x28.
Save current opens name input designSeedVariantName min160x28, proposes next
unique 'Variant N', rejects empty, duplicate, pipe, comma, quote, newline or
control chars; also validate UTF-8 label length <=64 bytes for audit safety.
Use checkbox toggles sweep flag; Remove only selected saved variant. Store
seed_variants as lines name|keep=...;open=...|0/1, omit if exactly standard
default list. Preserve stable order; no duplicate state/name silently accepted.
Invalid saved state or variant leaves a clear error and generation blocked;
changing copies must explain length mismatch and offer explicit Reset presets
(designSeedResetPresets) as one edit, never truncate bit strings implicitly.

Interaction tests: preset->map->one Undo, custom valid transition, invalid
candidate no hash/engine change, save/rename/use/remove roundtrip, Cancel no
change, count change mismatch/reset, old default serialization byte unchanged.
Colors/margins: panel #22262e, row padding4, spacing8, border #3a404b;
valid summary #3ecf8e, invalid #f05252 with words, other text #e6e9ef.
No engine submission or standalone Split operation.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidSeedVariants`, `fluidDesignJson`, `fluidSeamSeed` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-14-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(gui): edit and save gas seed presets and sweep variants`. Do not advance past a failing required gate.

### Task 15: Add the real-window Design vane route and ZV2 captures

**Tier B; phase ZV2. Dependencies:** Tasks 1-14.

**Read only these ranges** (plus appended Global Constraints):

- `gui/verify_fluidsweep.cpp:1-135`
- `gui/verify_designcommands.cpp:1-150`
- `gui/main.cpp:1-125`
- `gui/shell.h:960-985`
- `planning/gui/validation/regressions.ps1:1-85`

**Allowed edits:** gui/verify_fluidvanes.cpp, gui/main.cpp, gui/shell.h, gui/CMakeLists.txt, planning/gui/validation/regression-routes.txt, planning/gui/validation/zero-vanes-ZV2/checks.txt, planning/fluid/validation/ZV2.txt.

**Rules and implementation:**

Register --verify-fluid-vanes DIR and verifyFluidVanes(Shell&,Engine&,const
QString&); add fluid-vanes once to the route list. Route creates the homework
fixture via actual Design controls: sketch vane, finish, Obstacle/Zero, copies4,
Gas annulus Extrude fill .8 symmetric; use presets/map/variant table. Reuse test
fixture coordinates but never seed private widgets or rewrite JSON to avoid UI.
Assert object names, actual input, derived expressions, error/Undo behavior,
per-triangle orientation, clipped orange vanes, teal windows, W4 no amber caps,
W2 cap visibility. Apply generated file through production dispatcher; compare
an independent typed engine and fresh CLI at identical schedule to 1e-12.
Do not require the entire long physics schedule on every DPI capture; Task 9
owns reference numerics. Prove command preview and map edits leave applied
engine generation/revision/energy unchanged until Apply.

Pixel/layout checks: pin Dark and Legacy; exposed off-desktop window1600x960.
Properties width320..420, map >=240x240, no label/control intersect/clipping,
command row >=28, Browser/viewport retains existing Design layout budgets.
Probe orange interior >=2 physical px from border, teal segment neighbourhood
away from joins, blue kept sector, raised empty sector, amber cap, yellow
selected outline and accent focus. Use actual background/alpha composition,
12/channel tolerance, no screenshot-wide threshold or text antialias probes.
Capture whole-window and map/Properties crops for ring, W2, invalid map,
derived block and Extrude fill at requested factors1/1.5/2. Record actual DPR,
logical/physical image sizes and probe coordinates/colors in checks.txt.

Exact launch pattern for each factor (start background, poll process and tail
compact output; leave exposed, never Qt offscreen/minimal):
```powershell
$env:QT_SCALE_FACTOR='1' # repeat with '1.5', '2' in fresh processes
$p=Start-Process build-21-gui/gui/bin/evolver-gui.exe -ArgumentList '--engine','build-native/bin/evolver-engine.exe','--directory',"$PWD",'--verify-fluid-vanes','build-zero-vanes/zv2-scale1','-qwindowgeometry','1600x960+-4000+-4000' -RedirectStandardOutput build-zero-vanes/zv2-scale1.log -RedirectStandardError build-zero-vanes/zv2-scale1.err -WindowStyle Hidden -PassThru
$p.Id
Get-Content build-zero-vanes/zv2-scale1/checks.txt -Tail 35
```

Start-Process Hidden is required for launcher hygiene, but the route must show
and expose its Qt window off-desktop before any pixels; assert isExposed().
No software renderer. Compact ZV2.txt links an index of raw capture paths/hashes
and reports NOT RUN/blocked explicitly. Run all units and affected routes,
then checkpoint capture review/approval.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidZeroVaneScene`, `fluidSeedMapGeometry`, `fluidSeedVariants` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-15-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `test(gui): verify zero-vane design workflow and DPI captures`. Do not advance past a failing required gate.

### Task 16: Associate seam audits with rows and filter valid result bands

**Tier B; phase ZV3. Dependencies:** Tasks 1-15.

**Read only these ranges** (plus appended Global Constraints):

- `gui/fluid/sweep.h:1-17`
- `gui/fluid/sweep.cpp:115-191`
- `gui/fluid/seamprogram.h:1-200` (created by an earlier task; relocate its named interface if shorter)
- `gui/fluid/seamprogram.cpp:256-323` (created by an earlier task; relocate its named interface if shorter)
- `gui/fluid/sweepplotmodel.cpp:1-40`
- `gui/fluid/sweeppanel.cpp:65-96`
- `gui/tests/test_sweep.cpp:128-170`

**Allowed edits:** gui/fluid/sweep.h/.cpp, gui/fluid/seamprogram.cpp, gui/fluid/sweepplot.h, gui/fluid/sweepplotmodel.cpp, gui/fluid/sweeppanel.cpp, gui/tests/test_seamrows.cpp, gui/CMakeLists.txt.

**Rules and implementation:**

Keep the 14-field parser compatible with existing finite sweep rows. Extend
SweepRow with the copied fields (include seamprogram.h in sweep.h):
```cpp
QString seed, state; // zero rows: pending audit, valid, or failure reason
bool seam = false, postPush = false;
std::optional<SeamAudit> audit;
int expectedEuler = 0, meshTarget = 0;
QString runId; // session-owned seed run, never inferred only from label
```

Add stateful parser interface in a new helper if needed:
```cpp
struct SeamRowContext {
    QString runId, seed;
    QSet<QString> postPushStarts; // exact labels emitted for this generated run
    int expectedEuler = 0, meshTarget = 0;
    double bond = 0, tankVolume = 0;
    Vec3 acceleration, tankMoment;
};
class SeamRowCollector {
public:
    explicit SeamRowCollector(const SeamRowContext &);
    void append(const QString &chunk);
    void finish(); // incomplete row becomes missing audit; never valid
    QVector<SweepRow> rows() const;
};
```

Association: newline buffer across arbitrary chunks/CRLF; accept only inside
the run's begin/end markers; each FLUID_SWEEP creates pending row; its next
audit must have matching seed and belong to the same run, then attach once.
Ordinary iteration lines may intervene, but a new sweep row/end before the audit
marks previous missing audit. Ignore/reject orphan, duplicate or mismatched audits
with diagnostic; never borrow the next seed's audit. Cap line/buffer at64KiB.
Run seed metadata determines baseline vs postPush (exact generated labels,
not arbitrary string suffix guessing). Strictly parse all finite numeric fields;
reject fractional/out-of-int-range counters and counts<0, converged not0/1,
empty/unsafe seed, wrong field count, NaN/Inf, duplicate attachment. Harden
parseSeamAudit without changing valid V25c text. Check audit.euler equals
expectedEuler in addition to topologyFailed; enforce >=3000 facet floor for
reference rows as well as .75*meshTarget. No missing audit is 'valid'.

sweepCsv keeps legacy columns/order, appends seed,state,post_push,run_id and
all audit columns with units/count labels. Quote every text field including
comma/quotes/newlines; missing audit fields are empty, not zero. 17-digit
numbers preserve engine output. sweepPlotModel groups by (Bond,seed,start),
only valid postPush zero rows form ranges at a fill, and no line bridges an
invalid/missing fill. Retain all valid samples for min/max, even repeated start
labels; do not overwrite rows in a map keyed only by start. Legacy rows keep
prior behavior. One valid member ->
visible degenerate range/point, zero -> gap/unresolved. Independent Bond groups
never merge. Extend SweepSeries with seed,bond and a segment identity if needed.

fluidSeamRows tests every chunk boundary, missing/extra/malformed/orphan audit,
seed mismatch, cancellation midway, strict numeric counters/chi, a valid case
and each failure reason, CSV escaping/precision, two valid postPush z extrema,
baseline excluded, invalid extreme excluded, no cross-Bo band or gap bridge,
legacy parse/CSV prefix intact.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidSeamRows`, `fluidSweepParser`, `fluidSeamProgram` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-16-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(fluid): attach seam audits and filter valid sweep ranges`. Do not advance past a failing required gate.

### Task 17: Configure push steps and Starting shapes in Sweep

**Tier B; phase ZV3. Dependencies:** Tasks 1-16.

**Read only these ranges** (plus appended Global Constraints):

- `gui/fluid/fluiddesign.h:45-80`
- `gui/fluid/fluiddesign.cpp:1-242`
- `gui/fluid/sweepdialog.cpp:1-83`
- `gui/fluid/seamseed.h:1-200` (created by an earlier task; relocate its named interface if shorter)
- `gui/fluid/sweepintegration.cpp:110-185`

**Allowed edits:** gui/fluid/fluiddesign.h/.cpp, gui/fluid/sweepdialog.cpp, gui/fluid/zerovanegen.cpp, gui/tests/test_seedvariants.cpp, gui/tests/test_seamrows.cpp.

**Rules and implementation:**

Add int pushSteps=30 to SweepSettings; JSON push_steps written only !=30,
load missing as30, reject noninteger, <=0 or >1000000. seamProgram inputs take
this value, replacing only the previous implicit30. Do not change existing
finite-obstacle iteration semantics without explicit coverage.

Sweep dialog adds QSpinBox designSweepPushSteps label 'Push steps', range1..
1000000, step1, no keyboard tracking, min96x28, after Push Bond. Starting
shapes QGroupBox designSweepSeeds contains checkable list designSweepStartingShapes,
row26, min height104/max156, preset/variant label plus summary 'N sectors,
M windows'; selection from Gas feature seed_variants sweep flags. For finite
designs group hidden. Always offer current saved state if not in variants,
label 'Current'; do not duplicate matching states. Save selection as variants
on the Gas feature in the same Configure Sweep applyDesignEdit as all Sweep
settings. At least one valid shape required. Disabled invalid entries show
reason; no auto-drop invalid selections. Names validated as Task14.

Dialog 520x720 preferred, minimum480x600, scrollable form when height limited;
buttons bottom fixed height32, error wraps above buttons, spacing8/margins12.
Panel #22262e, checked accent #4c9aff, muted summaries #a3abb8, invalid #f05252.
Cancel returns identical design/hash/Undo; OK validates whole candidate and
commits one edit. Legend: 'Each starting shape runs in a fresh engine. The
applied model stays available. Ranges use valid states after selected pushes.'
Tests default JSON bytes, non-default roundtrip, all-invalid/none selected,
selected variants and pushSteps reach generation, stale document guard,
one-Undo Configure Sweep. Task21 adds production route interaction.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidDesignJson`, `fluidSeedVariants`, `fluidSeamRows` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-17-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(gui): configure seed sweep starts and push step count`. Do not advance past a failing required gate.

### Task 18: Run each seed in a disposable engine

**Tier C; phase ZV3. Dependencies:** Tasks 1-17.

**Read only these ranges** (plus appended Global Constraints):

- `gui/authoring/validation.h:1-66`
- `gui/authoring/validation.cpp:1-141`
- `gui/engine.h:1-120`
- `gui/fluid/sweeppanel.cpp:65-96`
- `gui/shell.h:218-245`
- `gui/fluid/seamprogram.h:1-200` (created by an earlier task; relocate its named interface if shorter)

**Allowed edits:** gui/fluid/seedsweeprunner.h/.cpp, gui/fluid/sweeppanel.cpp, gui/shell.h, gui/shell.cpp only cleanup/Stop hooks, gui/tests/test_seedsweepstate.cpp, gui/CMakeLists.txt.

**Rules and implementation:**

Use DisposableValidation's temp-file/process ownership pattern, not that
class directly: it stops the engine immediately after load and has a60s
timeout unsuitable for these runs. No permload/load on the applied engine.
Copied runner contract (include Engine forward declaration and <memory>):
```cpp
struct SeedSweepRequest {
    FluidDesign design; // immutable snapshot
    QVector<SeedVariant> seeds;
    QString executable, directory;
    QString designHash;
    int timeoutMs = 5400000; // per seed; monotonic elapsed time
};
class SeedSweepRunner : public QObject {
public:
    explicit SeedSweepRunner(QObject *parent = nullptr);
    ~SeedSweepRunner();
    void start(const SeedSweepRequest &);
    void cancel();
    bool active() const;
    std::function<void(const SweepRow &)> rowAdded;
    std::function<void(const QString &, const QString &)> historyCommand;
    std::function<void(const QString &)> finished;
};
```

Step1 pure lifecycle state + unit tests; step2 private Engine/temp candidate;
step3 streaming/History/Stop integration and real-engine route. State sequence:
Idle -> Generating -> Loading -> Running -> Draining -> StoppingChild -> Next
or Finished. Sequential seeds, one private child at a time. Each design copy
sets only chosen seed_state, regenerates with its own hash/provenance and
seam metadata, writes via QSaveFile into owned QTemporaryDir. Absolute executable,
explicit working directory/EVOLVERPATH, Engine options -p1,-x. Load ready check
requires model_present and no diagnostic. Dispatch exactly one wrapped
fluid_sweep() command through a runner dispatcher which records command/origin
into History via historyCommand and then Engine::submit; validate ready/busy/input
context just as Shell dispatch does. Do not call Shell::dispatch to the wrong
engine or duplicate the numerical command in the applied engine merely to log it.

Use per-run UUID BEGIN/END markers and SeamRowCollector, populating exact
postPushStarts from the generated schedule. commandFinished may
precede stdout; wait for END plus successful boundary, with bounded drain timeout
(5s after boundary; record missing END as failure). Incrementally emit finalized
rows once; pending row retained on cancel as 'stopped/missing audit'. Never
parse old engine stdout or use a new seed context for prior bytes. Errors and
unexpected exit retain partial evidence and move to next only if cancellation
was not requested; finish summary lists failed seeds. Timeout requests cancel,
wait5s then forceTerminate with explicit status, no unbounded wait.

Cancel stops scheduling next seeds immediately, invokes Engine::cancel on the
current child, drains/owns teardown; user Stop targets runner when active, not
Shell's model. Destruction cancels/terminates owned child and invalidates queued
callbacks via QObject context/run token. UI stays responsive (max event-loop gap
100ms during real route). Block second runner and document Apply while runner
active; allow ordinary local view navigation. Any design edit marks results
historical and cancels safely; applied engine replacement doesn't retarget child.
Keep snapshot hash + each generated seed hash separately. At finish compare
applied PID/session/generation/revision/state/energy and model hash to start;
runner itself must not change them. No permanent process or temp file leak.

fluidSeedSweepState tests transition guards, timeout/cancel all states, late
callbacks, bad generate/load, failed seed then next, drain ordering, duplicate
END and no next after Stop. Real engine proof belongs to Task21, never a mock
claim. Update canRunSweep for seam design to gate runner eligibility without
requiring a reload of each seed onto the applied model; retain initial applied
provenance requirement and finite sweep behavior.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidSeedSweepState`, `fluidSeamRows`, `fluidSweepIntegration` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-18-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(gui): isolate zero-vane seed sweeps in disposable engines`. Do not advance past a failing required gate.

### Task 19: Show seed validity and liquid-z ranges in Results

**Tier B; phase ZV3. Dependencies:** Tasks 1-18.

**Read only these ranges** (plus appended Global Constraints):

- `gui/fluid/sweeppanel.cpp:1-68`
- `gui/fluid/sweepplot.h:1-23`
- `gui/fluid/sweepplot.cpp:1-52`
- `gui/fluid/resultspanel.cpp:1-95`
- `gui/theme.h:1-20`

**Allowed edits:** gui/fluid/sweeppanel.cpp, gui/fluid/sweepplot.cpp, gui/fluid/sweepplot.h, gui/fluid/resultspanel.cpp.

**Rules and implementation:**

Keep fluidSweepTable and existing13 columns; append Seed, State, Chi, Facets,
Wall, Collapsed, Volume error. Starting width State140, Seed96, numeric72;
rows26, table min200/max340 high, horizontal scroll, read-only selectable cells,
header tooltips explain units. State pending/missing/stopped stays explicit;
valid green #3ecf8e; failures #f05252 with icon/text and faint tint, pending
warning #f5a524. Never recolor a failed row as 'converged' from iterations alone.
Hover State tooltip lists actual audit values and thresholds. Missing values
display em dash and CSV empty. Preserve engine decimal precision in tooltip.

For seam results default fluidSweepColumn to Liquid centroid z (index2) on
first new run; preserve user's later choice. Plot keeps seven columns; draw
each seed/start series with distinct marker shapes plus labels, valid postPush
range as accent #4c9aff alpha .15 and solid boundary, failed rows hollow red
markers excluded from range. At unresolved fills draw gap and 'unresolved'
annotation; no connecting band across invalid rows. Baselines use muted markers
and legend. Axis label 'Liquid centroid z [RD]' for L0=RD dimensionless
fixture (otherwise '[model length]'), fill label 'Liquid fill fraction'.
Do not label generic dimensionless model length RD without the scale metadata.

Add fluidSweepRangeSummary QLabel min36 wordwrap, text at selected fill:
'f=0.80: liquid z <low> .. <high> [model length]; N valid post-push states';
none -> 'f=...: unresolved; no valid post-push states'. Status fluidSweepStatus
also identifies the expected state as the valid post-push member of lowest
energy at that fill/Bond (all valid members still contribute to the range).
The run progress text
shows 'Starting shape i/N: name', running/stopping/finished/partial and historical
snapshot notice; no 'applied model changed' if only child exits. Banner
fluidSweepWarning explains branch failure: 'Try another starting shape; invalid
states are excluded from the range.' Do not advise thick-plate refinement for
zero seam failures. Export button stays enabled for partial rows. All model
values originate in audited engine output; min/max is display aggregation.
Tests use Task16 fixtures; Task21 pixel-checks green/red/amber markers, actual
legend labels, summary membership, no clipped table or banner at320px dock.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidSeamRows`, `fluidSeedSweepState` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-19-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `feat(gui): display audited seed states and liquid centroid ranges`. Do not advance past a failing required gate.

### Task 20: Author template 15 and document the zero-vane workflow

**Tier B; phase ZV3. Dependencies:** Tasks 1-19.

**Read only these ranges** (plus appended Global Constraints):

- `gui/fluid/templates.h:1-15`
- `gui/fluid/templates.cpp:1-79`
- `gui/verify_fluidtemplates.cpp:1-170`
- `gui/README.md:1-115`
- `reference/collicott-guide/ch19-tanks-pmds.md:1-112`
- `fe/AGENTS.md:1-16`
- `doc/AGENTS.md:1-12`

**Allowed edits:** gui/fluid/templates.cpp, gui/fluid/templates/15-zero-vane-tank.fe and generated companion artifacts used by existing templates, gui/verify_fluidtemplates.cpp, gui/README.md, gui/user-guide.html, reference/collicott-guide/ch19-tanks-pmds.md, reference/collicott-guide/gates-and-gaps.md, planning/fluid/validation/PT2-ring-handoff.md.

**Rules and implementation:**

Author template15 via --author-fluid-templates DIR and production Design
controls using Task8 homework fixture; do not hand-edit generated JSON. Display
name 'Zero-thickness vane tank'. Dimensionless RD1,L1.2,aspect.5, four zero
vanes/window r.15 z[-.6,.95], Gas annulus, fill .8, W4 default class start,
variants W1..W4; +y Bo=.3 configurable; sweep .8 to.2 step.05, pushSteps30.
Explain ring at high fill may fail and W2 is a valid high-fill starting shape.
Template must not advertise every fill solved. Keep old templates/files intact
until all named consumers of fe/vanetank.fe and fe/vanetank-ring.fe have been
inventoried/migrated; no destructive rename under this task. Record any deferred
Phase B rename explicitly in handoff and Task22 scope. Regenerate only15.

Guide anchor #fluid-zero-vanes: exact click sequence vane-plane sketch ->
Obstacle/Zero -> Copies/axis -> Derived constraints -> annulus Gas Extrude/
Liquid fill -> Starting shape seed map/presets/variants -> Apply -> Sweep
Starting shapes/pushes -> Results State/liquid z/range/CSV. Explain open window
vs cap, sector locks generated automatically, no thick-plate crossings routine,
invalid branch vs solver convergence, disposable-engine isolation and Stop.
Update README command/route/template inventory. Add links in Collicott topic
notes to the accepted reference and new implementation gate, preserving PDF ban
and unresolved fills/vertical-push/mesh-study caveats. Respect fe/doc AGENTS if
any artifacts land there. Tests template15 generates typed zero-vane study,
matches constraints and numerical gate, existing14 unchanged, guide anchors
exist.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidTemplates`, `fluidZeroVaneEquivalence` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-20-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `docs(gui): add zero-vane template and workflow guide`. Do not advance past a failing required gate.

### Task 21: Verify multi-seed sweeps, isolation and ZV3 captures

**Tier B; phase ZV3. Dependencies:** Tasks 1-20.

**Read only these ranges** (plus appended Global Constraints):

- `gui/verify_fluidvanes.cpp:1-220` (created by an earlier task; relocate its named interface if shorter)
- `gui/verify_fluidsweep.cpp:1-135`
- `gui/fluid/seedsweeprunner.h:1-200` (created by an earlier task; relocate its named interface if shorter)
- `gui/fluid/sweep.h:1-17`
- `gui/engine.h:1-120`

**Allowed edits:** gui/verify_fluidvanes.cpp, gui/verify_fluidsweep.cpp if shared finite regressions, planning/gui/validation/zero-vanes-ZV3/checks.txt, planning/fluid/validation/ZV3.txt.

**Rules and implementation:**

Extend --verify-fluid-vanes (do not register a duplicate route). Drive
production Sweep dialog Starting shapes W2/W4, pushSteps30, OK one Undo, run
real disposable engines. Small endpoint-only schedules can exercise streaming;
use Task9 full numerical schedule for acceptance, never lower the required
mesh/convergence thresholds to shorten the route. Assert rows/audits/CSV exactly
match independent typed-engine and fresh-CLI replays to1e-12 energy for identical
commands, with diagnostics/centroids recorded. Seed-generated design hashes
differ appropriately while source snapshot hash remains stable.

Capture applied PID/session/generation/revision/energy/volume/model hash before
run and after every child; prove unchanged. Record private PIDs all distinct,
exit0 on normal completion, no living child after finish/Stop/owner close.
Stop before load-ready, midway through iterations, between seeds, and during
stdout drain; retain finalized partial rows, missing audit stays invalid,
no next seed after cancellation. Exercise timeout/error via a bounded test
runner hook (not production artificial failure flags in user flow) and label
it separately from normal physics. Max UI event-loop gap100ms, UI navigation
works. Close/reopen owner after cancel; no dangling callbacks/temp leaks.
Edit document while running -> historical results/cancel, no applied reload.
Legacy finite fluid-sweep route remains unchanged and passes.

Results tests two valid postPush members -> correct z range, invalid extreme
excluded, zero members unresolved, baseline excluded, no cross-Bo grouping,
CSV includes all failures and safe quoting. For UI behavior where the accepted
physics provides only one valid state, inject parser fixture rows at the model
boundary as a labelled UI-only case; do not claim multiple physical solutions.
Capture table/plot/summary, invalid red row, progress and partial Stop at
factors1/1.5/2, requested vs actual DPR. Repeat Task15 pixel rules and probes:
valid text green, invalid red, cap amber, gap has no band, focus/legends visible;
check bounds at1600x960 and Properties/Results dock320px.

Use Task15 background launch with output directories zv3-scale1/1p5/2;
filtered checks only. Run all units, affected gate matrix; ZV3.txt lists
case schedules, exit status, count and raw capture hashes. Checkpoint review
and user capture approval before Task22.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidSeedSweepState`, `fluidSeamRows`, `fluidTemplates` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-21-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `test(gui): gate isolated seed sweeps and audited results`. Do not advance past a failing required gate.

### Task 22: Close coverage, regressions, numerics and package evidence

**Tier B; phase ZV4. Dependencies:** Tasks 1-21.

**Read only these ranges** (plus appended Global Constraints):

- `planning/gui/validation/regressions.ps1:1-100`
- `planning/gui/validation/regression-routes.txt:1-122`
- `gui/commands/coverage.csv:195-208`
- `packaging/windows/stage.ps1:1-80`
- `packaging/windows/selftest.ps1:1-95`
- `planning/gui/STATUS.md:1-60`

**Allowed edits:** gui/commands/coverage.csv, generated coverage summaries from V14-coverage.py, planning/gui/validation/zero-vanes-ZV4/, planning/fluid/validation/ZV4.txt, planning/gui/STATUS.md, planning/fluid/validation/PT2-ring-handoff.md, this plan execution status; packaging metadata only as generated by existing scripts.

**Rules and implementation:**

Inventory every task and checkpoint; resolve Critical/Important review findings.
Update existing coverage rows design.workspace/design.roles/design.study,
fluid.study_solve/fluid.results with the new route evidence; no invented action
rows for private helpers. Regenerate via planning/gui/validation/V14-coverage.py
using an available Python interpreter (discover it, don't assume python alias
works). If unavailable, report blocked and do not hand-forge generated tallies.
Build both pinned caches, all gui-unit CTest, protocol CTest and real-engine
protocol harness from gui/README (unchanged protocol still regression-tested),
native CLI smoke and Task9 numerical replay. Full regression inventory once,
off-desktop real hardware, -Retry0; compare actual route count dynamically,
never copy historical113/107 counts. Preserve first failures and run only
scoped reruns after a fix with both attempts recorded.

Exact full batch:
```powershell
& planning/gui/validation/regressions.ps1 -Build build-21-gui -Engine build-native/bin/evolver-engine.exe -Parallel 4 -Retry 0 -Out build-zero-vanes/full -Summary planning/gui/validation/zero-vanes-ZV4/routes.txt *> build-zero-vanes/full.log
$code=$LASTEXITCODE
Get-Content planning/gui/validation/zero-vanes-ZV4/routes.txt
if ($code -ne 0) { Get-Content build-zero-vanes/full.log -Tail 40; throw "Full batch failed: $code" }
ctest --test-dir build-21-gui -R gui-unit --output-on-failure *> build-zero-vanes/all-units.log
$code=$LASTEXITCODE
Get-Content build-zero-vanes/all-units.log -Tail 25
if ($code -ne 0) { throw "All units failed: $code" }
& packaging/windows/stage.ps1 -GuiBuild build-21-gui -EngineBuild build-native -Out build-package-zero-vanes *> build-zero-vanes/package.log
$code=$LASTEXITCODE
Get-Content build-zero-vanes/package.log -Tail 35
if ($code -ne 0) { throw "Package failed: $code" }
```

Inspect selftest parameters first and run only non-destructive portable checks;
never install/uninstall over the user's existing installation. Record installer
and clean-machine gates NOT RUN if not authorized/available, never release PASS.
Record staged exe hashes, manifest match, toolkit/input hashes and all missing
tools. No merge/push/install. STATUS points to accepted implementation/evidence
or explicit remaining blockers; do not mark complete just because package
exists. Old reference-file rename is either a separately reviewed migration
with every consumer updated and gates rerun, or explicitly deferred here.
Unresolved Phase A fills, vertical pushes and mesh study remain distinct open
physics work unless actually completed in this branch. Prepare final packet:
coverage, units, protocol, native smoke, routes, ZV1-3 acceptance, numerical
table with target/residuals, capture index, package hashes and limitations.
Final checkpoint review and user acceptance conclude the implementation.

**Tests and commands:** Build both targets and run the named unit suite(s) `fluidZeroVaneEquivalence`, `fluidSeamRows`, `fluidSeedSweepState` with the appended filtered commands; native smoke and affected routes use the appended gate matrix.

**Completion/commit:** self-review the scoped diff, write .sdd/zero-vanes/task-22-report.md with actual evidence and concerns; stage only this task's allowed files. Commit message: `test(gui): validate and package zero-thickness vane workflow`. Do not advance past a failing required gate.

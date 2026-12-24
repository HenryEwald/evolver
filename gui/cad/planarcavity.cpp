#include "planarcavity.h"
#include "recognise.h"
#include "../authoring/modeldocument.h"
#include "../fluid/evaluator.h"
#include "../fluid/faceconvert.h"
#include "../fluid/freebody.h"
#include "../fluid/tankfamily.h"
#include "../fluid/units.h"
#include "../fluid/vecmath.h"
#include <QHash>
#include <algorithm>
#include <cmath>
#include <numeric>
namespace Cad {
using namespace Fluid;
namespace {
quint64 edgeKey(int a, int b)
{
    return (quint64(quint32(std::min(a, b))) << 32) | quint32(std::max(a, b));
}
QString directionText(const Vec3 &n)
{
    const double c[] = {n.x, n.y, n.z};
    for (int k = 0; k < 3; ++k)
        if (std::fabs(c[k]) > 1 - 1e-9)
            return (c[k] > 0 ? QString("+") : QString(QChar(0x2212))) + "XYZ"[k];
    const auto text = [](double x) { return QString::number(std::fabs(x) < 5e-4 ? 0 : x, 'g', 3); };
    return "(" + text(n.x) + ", " + text(n.y) + ", " + text(n.z) + ")";
}
// The one closed chain of a group's directed boundary edges; empty when they form none or several.
QVector<int> boundaryLoop(const TriMesh &m, const QVector<int> &triangles, const QVector<int> &groupOf, const QHash<quint64, QVector<int>> &uses, int group)
{
    QHash<int, int> next;
    int count = 0;
    for (int t : triangles)
        for (int k = 0; k < 3; ++k) {
            const int a = m.t[t][k], b = m.t[t][(k + 1) % 3];
            const auto pair = uses.value(edgeKey(a, b));
            const int other = pair[0] == t ? pair[1] : pair[0];
            if (groupOf[other] == group)
                continue;
            if (next.contains(a))
                return {};
            next[a] = b;
            ++count;
        }
    if (next.isEmpty())
        return {};
    QVector<int> loop;
    const int start = next.cbegin().key();
    int at = start;
    do {
        loop.append(at);
        if (!next.contains(at) || loop.size() > count)
            return {};
        at = next[at];
    } while (at != start);
    return loop.size() == count ? loop : QVector<int>();
}
}
CavityMesh planarCavity(const RefData &file, double metres, double tolerance, double perUnit, const QString &unitName)
{
    CavityMesh out;
    out.data = file;
    out.data.faces.clear();
    auto refuse = [&](const QString &check, const QString &why) {
        out.ok = false;
        out.check = check;
        out.why = why;
        out.groups.clear();
        out.data.faces.clear();
        return out;
    };
    const QString suffix = unitName.isEmpty() ? QString() : " " + unitName;
    auto length = [&](double si) { return QString::number(si / perUnit, 'g', 4) + suffix; };
    auto at = [&](const Vec3 &p) {
        const auto text = [&](double x) { x /= perUnit; return QString::number(std::fabs(x) < 1e-9 ? 0 : x, 'g', 4); };
        return "(" + text(p.x) + ", " + text(p.y) + ", " + text(p.z) + ")" + suffix;
    };
    auto &m = out.data.mesh;
    // 1. Scale.
    if (!(metres > 0) || !std::isfinite(metres))
        return refuse("scale", "Choose the file's length unit");
    if (m.t.isEmpty())
        return refuse("scale", "The file has no facets");
    out.facets = m.t.size();
    if (out.facets > MaxCavityFacets)
        return refuse("planes", QString("The file has %1 facets and at most %2 are supported; planar walls need only a few").arg(out.facets).arg(MaxCavityFacets));
    Vec3 low{INFINITY, INFINITY, INFINITY}, high = low * -1;
    for (auto &p : m.v) {
        p = p * metres;
        if (!std::isfinite(norm(p)))
            return refuse("scale", "The file has a corner that is not finite");
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }
    out.size = high - low;
    const double diagonal = norm(out.size), smallest = std::min({out.size.x, out.size.y, out.size.z});
    if (!unitName.isEmpty())   // a dimensionless design has no physical size to check
        if (diagonal < 1e-6 || diagonal > 100)
            return refuse("scale", "The part is " + length(diagonal) + " across in this length unit; choose the unit the file was written in");
    if (!(tolerance > 0) || !std::isfinite(tolerance))
        return refuse("scale", "The group tolerance must be a positive length");
    if (smallest <= 100 * tolerance)
        return refuse("scale", "The part is only " + length(smallest) + " thick, too thin for the group tolerance " + length(tolerance));
    // 2. Closed, one shell, manifold. The repair must not turn facets here: that would hide them.
    const auto raw = inspect(m);
    const auto healed = heal(m, 1e-6 * diagonal, false);
    out.data.report = healed;
    QHash<quint64, QVector<int>> uses;
    for (int i = 0; i < m.t.size(); ++i)
        for (int k = 0; k < 3; ++k)
            uses[edgeKey(m.t[i][k], m.t[i][(k + 1) % 3])].append(i);
    auto middle = [&](quint64 key) { return (m.v[int(key >> 32)] + m.v[int(key & 0xffffffffu)]) * 0.5; };
    // The reported edge is the lowest key, so the message does not depend on hash order.
    auto first = [&](auto bad) {
        quint64 best = ~quint64(0);
        for (auto i = uses.cbegin(); i != uses.cend(); ++i)
            if (bad(i.value().size()))
                best = std::min(best, i.key());
        return best;
    };
    if (healed.nonManifoldEdges > 0)
        return refuse("manifold", QString("Nonmanifold: %1 edge%2 shared by more than two facets, the first near %3")
            .arg(healed.nonManifoldEdges).arg(healed.nonManifoldEdges == 1 ? " is" : "s are").arg(at(middle(first([](qsizetype n) { return n > 2; })))));
    if (raw.nonManifoldEdges > 0)
        return refuse("manifold", "Nonmanifold: the file has the same facet twice");
    if (healed.openEdges > 0)
        return refuse("closed", QString("The shell leaks: %1 open edge%2, the first near %3")
            .arg(healed.openEdges).arg(healed.openEdges == 1 ? "" : "s").arg(at(middle(first([](qsizetype n) { return n == 1; })))));
    if (healed.components > 1)
        return refuse("closed", QString("The file has %1 separate shells; export only the inner cavity").arg(healed.components));
    out.closed = true;
    // 3. Orientation. All facets facing inward is one consistent convention; a mixture is not.
    if (healed.flipped > 0 && healed.flipped < m.t.size())
        return refuse("normals", QString("Inconsistent normals: %1 of %2 facets face the other way from their neighbors")
            .arg(std::min<int>(healed.flipped, m.t.size() - healed.flipped)).arg(m.t.size()));
    out.turned = healed.flipped > 0;
    out.data.report = heal(m, 0, true);
    uses.clear();
    for (int i = 0; i < m.t.size(); ++i)
        for (int k = 0; k < 3; ++k)
            uses[edgeKey(m.t[i][k], m.t[i][(k + 1) % 3])].append(i);
    QVector<Vec3> areas(m.t.size());
    const Vec3 middleOfBox = (low + high) * 0.5;
    Vec3 moment;
    for (int i = 0; i < m.t.size(); ++i) {
        const Vec3 a = m.v[m.t[i][0]] - middleOfBox, b = m.v[m.t[i][1]] - middleOfBox, c = m.v[m.t[i][2]] - middleOfBox;
        areas[i] = cross(b - a, c - a) * 0.5;
        const double v = dot(a, cross(b, c)) / 6;
        out.capacity += v;
        moment = moment + (a + b + c) * (v / 4);
    }
    if (!(out.capacity > 0) || !std::isfinite(out.capacity))
        return refuse("scale", "The shell encloses no volume");
    out.centroid = middleOfBox + moment * (1 / out.capacity);
    // 4. Convexity, edge by edge. A sliver's own plane is unreliable, so both neighbors must rise.
    double deepest = 0;
    Vec3 where;
    auto keys = uses.keys();
    std::sort(keys.begin(), keys.end());
    for (const quint64 key : keys) {
        const auto pair = uses.value(key);
        double rise[2] = {INFINITY, INFINITY};
        for (int side = 0; side < 2; ++side) {
            const int t = pair[side], other = pair[1 - side];
            if (!(norm(areas[t]) > 0))
                continue;
            for (int k : m.t[other])
                if (k != int(key >> 32) && k != int(key & 0xffffffffu))
                    rise[side] = dot(m.v[k] - m.v[m.t[t][0]], unit(areas[t]));
        }
        const double height = std::min(rise[0], rise[1]);
        if (std::isfinite(height) && height > tolerance && height > deepest) {
            deepest = height;
            where = middle(key);
        }
    }
    if (deepest > 0)
        return refuse("convex", "Not convex: the walls fold inward by " + length(deepest) + " at the edge near " + at(where) + ", a recess or a step");
    // 5. Coplanar groups: from the largest facet across shared edges.
    QVector<int> order(m.t.size()), groupOf(m.t.size(), -1);
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return norm(areas[a]) > norm(areas[b]) * (1 + 1e-9); });
    for (int seed : order) {
        if (groupOf[seed] >= 0)
            continue;
        if (!(norm(areas[seed]) > 0))
            return refuse("planes", "A facet near " + at(m.v[m.t[seed][0]]) + " has no area and lies on no wall");
        const int g = out.data.faces.size();
        const Vec3 n = unit(areas[seed]), p = m.v[m.t[seed][0]];
        RefFace face;
        face.index = g;
        QVector<int> queue{seed};
        groupOf[seed] = g;
        for (int head = 0; head < queue.size(); ++head)
            for (int k = 0; k < 3; ++k)
                for (int j : uses.value(edgeKey(m.t[queue[head]][k], m.t[queue[head]][(k + 1) % 3]))) {
                    if (groupOf[j] >= 0 || dot(areas[j], n) < 0)
                        continue;
                    bool flat = true;
                    for (int v : m.t[j])
                        flat = flat && std::fabs(dot(m.v[v] - p, n)) <= tolerance;
                    if (flat) {
                        groupOf[j] = g;
                        queue.append(j);
                    }
                }
        std::sort(queue.begin(), queue.end());
        face.triangles = queue;
        Vec3 total, centre;
        for (int t : queue) {
            const double a = norm(areas[t]);
            total = total + areas[t];
            centre = centre + (m.v[m.t[t][0]] + m.v[m.t[t][1]] + m.v[m.t[t][2]]) * (a / 3);
            face.area += a;
        }
        face.surface.type = SurfaceType::Plane;
        face.surface.axis = unit(total);
        face.surface.point = centre * (1 / face.area);
        out.data.faces.append(face);
        if (out.data.faces.size() > 2000)
            break;
    }
    const int planes = out.data.faces.size();
    if (planes > MaxCavityPlanes)
        return refuse("planes", QString("The walls form %1%2 planes and at most %3 are supported; a curved wall needs a tank shape instead")
            .arg(planes > 2000 ? "more than " : "").arg(std::min(planes, 2000)).arg(MaxCavityPlanes));
    // Every corner must be inside every fitted plane: this also catches a recess wider than one edge.
    for (const auto &face : out.data.faces)
        for (const auto &p : m.v)
            if (const double d = dot(p - face.surface.point, face.surface.axis); d > 4 * tolerance)
                return refuse("convex", "Not convex: the corner " + at(p) + " lies " + length(d) + " outside another wall");
    out.convex = true;
    for (int a = 0; a < planes; ++a)
        for (int b = a + 1; b < planes; ++b)
            if (dot(out.data.faces[a].surface.axis, out.data.faces[b].surface.axis) > std::cos(0.5 * M_PI / 180))
                return refuse("planes", "Two walls near " + at(out.data.faces[b].surface.point) + " are less than 0.5 degrees apart; use a larger group tolerance or a flat wall");
    int sides = 0;
    out.clearance = INFINITY;
    for (auto &face : out.data.faces) {
        const auto &s = face.surface;
        const auto chain = boundaryLoop(m, face.triangles, groupOf, uses, face.index);
        QVector<Vec3> points;
        for (int v : chain)
            points.append(m.v[v] - s.axis * dot(m.v[v] - s.point, s.axis));
        for (int v = 0; v < m.v.size(); ++v)
            if (chain.contains(v))
                face.residual = std::max(face.residual, std::fabs(dot(m.v[v] - s.point, s.axis)));
        // Points in the middle of a straight wall edge are mesh, not corners.
        for (int i = 0; i < points.size() && points.size() > 3;) {
            const Vec3 a = points[(i + points.size() - 1) % points.size()], b = points[(i + 1) % points.size()], along = b - a;
            const Vec3 off = points[i] - a;
            if (norm(along) > 0 && norm(off - along * (dot(off, along) / dot(along, along))) <= 1e-3 * tolerance)
                points.removeAt(i);
            else
                ++i;
        }
        if (points.size() < 3)
            return refuse("planes", "The wall near " + at(s.point) + " has no single outline");
        face.loops = {{points, QVector<int>(points.size(), 0)}};
        face.fingerprint = fingerprint(face);
        out.clearance = std::min(out.clearance, dot(s.point - out.centroid, s.axis));
        CavityGroup g;
        g.inward = s.axis * -1;
        g.direction = directionText(g.inward);
        g.kind = g.inward.z > 1 - 1e-9 ? "Floor" : g.inward.z < -1 + 1e-9 ? "Lid" : "Sides";
        g.name = g.kind == "Sides" ? QString("Side %1").arg(++sides) : g.kind;
        g.facets = face.triangles.size();
        g.face = face.index;
        out.groups.append(g);
    }
    out.ok = true;
    return out;
}
QStringList cavityPotentials(const FluidDesign &d)
{
    QStringList out{"Uniform gravity", "Zero gravity"};
    if (!d.acceleration.model.isEmpty())
        out.append("Gravity gradient");
    return out;
}
CavityDesign cavityDesign(const FluidDesign &before, const CavityMesh &mesh, const CavityOptions &options, const Id &reference, const QStringList &ids)
{
    CavityDesign out;
    auto refuse = [&](const QString &why) {
        out.design.reset();
        out.why = why;
        return out;
    };
    if (!mesh.ok)
        return refuse(mesh.why);
    auto d = before;
    auto id = [&](int k) { return ids.value(k).isEmpty() ? Authoring::newAuthorId() : ids[k]; };
    auto unique = [&](const QString &base) {
        QString name = base;
        for (int k = 2; std::any_of(d.features.cbegin(), d.features.cend(), [&](const Feature &f) { return f.name == name; }); ++k)
            name = base + " " + QString::number(k);
        return name;
    };
    if (options.potential == "Uniform gravity") {
        d.gravity.enabled = true;
        d.acceleration = {};
        d.acceleration.spin = before.acceleration.spin;
    } else if (options.potential == "Zero gravity") {
        d.gravity.enabled = false;
        d.acceleration = {};
        d.acceleration.spin = before.acceleration.spin;
    } else if (!options.potential.isEmpty() && !cavityPotentials(before).contains(options.potential))
        return refuse("Choose a potential");
    const double perUnit = toSI(Quantity::Length, effectiveUnits(d.units).length, 1);
    const Id cavity = id(0);
    for (const auto &g : mesh.groups) {
        const auto &face = mesh.data.faces[g.face];
        SourceFace source;
        source.index = face.index;
        source.key = QString::fromUtf8(face.fingerprint);
        source.face.surface = face.surface;
        source.face.loops = face.loops;
        source.sample = face.surface.point;
        auto wall = patchFromFace(source, perUnit, Role::Wall, unique(options.name + " " + g.name.toLower()));
        wall.id = id(2 + int(out.walls.size()));
        wall.dims["cavity"] = cavity;
        wall.link = {reference, QString::number(face.index), source.key};
        d.features.append(wall);
        out.walls.append(wall.id);
    }
    if (options.seed) {
        // Half the way from the centroid to the nearest wall.
        out.seedRadius = 0.5 * mesh.clearance;
        const auto number = [&](double si) { const double x = si / perUnit; return QString::number(std::fabs(x) < 1e-9 ? 0 : x, 'g', 12); };
        Feature gas;
        if (!gasStartFluid(d, &gas.fluid, &out.why, &out.note))
            return refuse(out.why);
        gas.id = id(1);
        gas.name = unique("Bubble");
        gas.kind = FeatureKind::Sphere;
        gas.role = Role::Gas;
        gas.dims["radius"] = QString::number(out.seedRadius / perUnit, 'g', 4);
        gas.origin = {number(mesh.centroid.x), number(mesh.centroid.y), number(mesh.centroid.z)};
        gas.meshLength = "(" + gas.dims["radius"] + ")/4";
        d.features.append(gas);
        out.gas = gas.id;
    }
    // The generator's own reading of the walls must agree before Create.
    FluidDesign alone = d;
    alone.features.removeIf([&](const Feature &f) { return !out.walls.contains(f.id) && f.id != out.gas; });
    QStringList errors;
    const auto solids = evaluate(alone, &errors);
    const Evaluator e(d);
    if (errors.isEmpty() && options.seed) {
        const auto fields = freeBodyConstraints(alone, solids, 1, [&](const QString &x) { return e.value(x, nullptr).value_or(NAN); });
        errors += fields.errors;
        if (errors.isEmpty() && fields.constraints.size() != out.walls.size())
            errors.append("The gas start is not inside every wall");
    }
    if (!errors.isEmpty())
        return refuse(errors.first());
    out.design = d;
    return out;
}
}

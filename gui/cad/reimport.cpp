#include "reimport.h"
#include "faceselect.h"
#include "refplacement.h"
#include "../fluid/faceconvert.h"
#include "../fluid/units.h"
#include "../fluid/vecmath.h"
#include <cmath>
#include <limits>

namespace Cad {
using namespace Fluid;
namespace {
Vec3 centroid(const RefData &d, const RefFace &f)
{
    Vec3 c;
    int n = 0;
    for (int t : f.triangles)
        if (t >= 0 && t < d.mesh.t.size())
            for (int k : d.mesh.t[t]) {
                c = c + d.mesh.v[k];
                ++n;
            }
    return n ? c * (1.0 / n) : f.surface.point;
}
bool same(const QString &a, const QString &b)
{
    bool okA = false, okB = false;
    const double x = a.toDouble(&okA), y = b.toDouble(&okB);
    if (okA && okB)
        return std::fabs(x - y) <= 1e-9 * std::max({1.0, std::fabs(x), std::fabs(y)});
    return a.trimmed() == b.trimmed();
}
// Largest distance between matching loop points (design units), or -1 when the loops differ in shape.
double loopShift(const QVector<PatchLoop> &a, const QVector<PatchLoop> &b)
{
    if (a.size() != b.size())
        return -1;
    double worst = 0;
    for (int i = 0; i < a.size(); ++i) {
        if (a[i].points.size() != b[i].points.size())
            return -1;
        for (int k = 0; k < a[i].points.size(); ++k) {
            const auto &p = a[i].points[k], &q = b[i].points[k];
            worst = std::max(worst, std::hypot(p.x.toDouble() - q.x.toDouble(), p.y.toDouble() - q.y.toDouble(), p.z.toDouble() - q.z.toDouble()));
        }
    }
    return worst;
}
QString loopsText(const QVector<PatchLoop> &loops)
{
    int points = 0;
    for (const auto &l : loops)
        points += l.points.size();
    return QString("%1 loop%2, %3 points").arg(loops.size()).arg(loops.size() == 1 ? "" : "s").arg(points);
}
}

int matchFace(const RefData &before, int face, const RefData &after)
{
    if (face < 0 || face >= before.faces.size())
        return -1;
    const RefFace &old = before.faces[face];
    for (int i = 0; i < after.faces.size(); ++i)
        if (!old.fingerprint.isEmpty() && after.faces[i].fingerprint == old.fingerprint && after.faces[i].surface.type == old.surface.type)
            return i;
    const Vec3 c = centroid(before, old);
    const double size = std::sqrt(std::max(old.area, 1e-30));
    int best = -1;
    double score = std::numeric_limits<double>::max();
    for (int i = 0; i < after.faces.size(); ++i) {
        const RefFace &f = after.faces[i];
        if (f.surface.type != old.surface.type || f.freeform != old.freeform)
            continue;
        double s = norm(centroid(after, f) - c) + std::fabs(f.surface.radius - old.surface.radius) + std::fabs(f.surface.minor - old.surface.minor)
                 + std::fabs(std::sqrt(std::max(f.area, 0.0)) - size);
        if (old.surface.type != SurfaceType::Sphere)
            s += size * (1 - std::fabs(dot(unit(f.surface.axis), unit(old.surface.axis))));
        if (s < score) {
            score = s;
            best = i;
        }
    }
    return best;
}

ReimportReview reviewReimport(const FluidDesign &d, const ReferenceBody &r, const RefData &before, const RefData &after)
{
    ReimportReview out;
    QString why;
    const auto place = placement(d, r, &why);
    const double perUnit = toSI(Quantity::Length, effectiveUnits(d.units).length, 1);
    for (const auto &f : d.features) {
        if (f.link.reference != r.id)
            continue;
        ++out.linked;
        if (f.link.face.isEmpty()) {
            out.notes << f.name + ": converted from the whole body; run Convert body again to follow the file.";
            continue;
        }
        if (!place) {
            out.notes << f.name + ": " + why;
            continue;
        }
        int oldFace = f.link.face.toInt();
        if (oldFace < 0 || oldFace >= before.faces.size() || (!f.link.key.isEmpty() && QString::fromUtf8(before.faces[oldFace].fingerprint) != f.link.key))
            for (int i = 0; i < before.faces.size(); ++i)
                if (QString::fromUtf8(before.faces[i].fingerprint) == f.link.key)
                    oldFace = i;
        const int newFace = matchFace(before, oldFace, after);
        if (newFace < 0) {
            out.notes << f.name + ": no face of the same type in the file; the feature keeps its values.";
            continue;
        }
        out.links.insert(f.id, FeatureLink{r.id, QString::number(newFace), QString::fromUtf8(after.faces[newFace].fingerprint)});
        if (f.kind != FeatureKind::Patch) {
            out.notes << f.name + ": refit by hand (only converted faces are refitted).";
            continue;
        }
        const auto oldSource = sourceFaces(before, *place, {oldFace});
        const auto newSource = sourceFaces(after, *place, {newFace});
        if (oldSource.isEmpty() || newSource.isEmpty())
            continue;
        const Feature imported = patchFromFace(oldSource[0], perUnit, f.role, f.name);
        const Feature file = patchFromFace(newSource[0], perUnit, f.role, f.name);
        out.outlines.insert(f.id, file.loops);
        QStringList keys = imported.dims.keys();
        for (const auto &k : file.dims.keys())
            if (!keys.contains(k))
                keys << k;
        for (const auto &key : keys) {
            if (key == "surface")
                continue;
            LinkedValue v;
            v.feature = f.id;
            v.featureName = f.name;
            v.key = key;
            v.now = f.dims.value(key);
            v.imported = imported.dims.value(key);
            v.file = file.dims.value(key);
            v.newFace = newFace;
            v.changed = !same(v.imported, v.file);
            v.kept = !same(v.now, v.imported);
            out.differences += v.changed;
            out.values << v;
        }
        LinkedValue outline;
        outline.feature = f.id;
        outline.featureName = f.name;
        outline.key = "outline";
        outline.now = loopsText(f.loops);
        outline.imported = loopsText(imported.loops);
        const double shift = loopShift(imported.loops, file.loops);
        outline.file = loopsText(file.loops) + (shift < 0 ? QString(", reshaped") : shift > 0 ? QString(", moved %1").arg(shift, 0, 'g', 3) : QString());
        outline.newFace = newFace;
        outline.changed = shift != 0;
        outline.kept = loopShift(f.loops, imported.loops) != 0;
        out.differences += outline.changed;
        out.values << outline;
    }
    return out;
}

FluidDesign applyReimport(const FluidDesign &d, const Id &reference, const ReimportReview &review, const QVector<bool> &accept, const QString &sha256,
                          const QString &cache)
{
    FluidDesign after = d;
    for (auto &f : after.features) {
        if (f.link.reference != reference)
            continue;
        if (review.links.contains(f.id))
            f.link = review.links.value(f.id);
        for (int i = 0; i < review.values.size(); ++i) {
            const auto &v = review.values[i];
            if (v.feature != f.id || !v.changed || i >= accept.size() || !accept[i])
                continue;
            if (v.key == "outline")
                f.loops = review.outlines.value(f.id);
            else if (v.file.isEmpty())
                f.dims.remove(v.key);
            else
                f.dims[v.key] = v.file;
        }
    }
    for (auto &r : after.references)
        if (r.id == reference) {
            r.source.sha256 = sha256;
            if (!cache.isEmpty())
                r.cache = cache;
        }
    return after;
}

FluidDesign unlinkReference(const FluidDesign &d, const Id &reference)
{
    FluidDesign after = d;
    for (auto &f : after.features)
        if (f.link.reference == reference)
            f.link = {};
    for (auto &s : after.sketches)
        if (s.source.reference == reference)
            s.source = {};
    return after;
}
}

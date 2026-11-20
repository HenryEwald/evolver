#include "obstacleprofiles.h"
#include "convexpieces.h"
#include "profiles.h"
#include "sketchsolver.h"
#include "vecmath.h"
#include <QRegularExpression>
#include <QSet>
namespace Fluid {
std::optional<PlateObstacle> sketchObstaclePlate(const FluidDesign &design, const Feature &feature,
    double scale, double lengthUnit, QStringList *errors)
{
    auto refuse = [&](const QString &why) -> std::optional<PlateObstacle> {
        if (errors)
            errors->append(feature.name + ": " + why);
        return {};
    };
    const Sketch *source = nullptr;
    for (const auto &sketch : design.sketches)
        if (sketch.id == feature.sketch)
            source = &sketch;
    if (!source)
        return refuse("missing obstacle sketch");
    auto sketch = *source;
    Evaluator evaluator(design);
    const auto status = solve(sketch, evaluator);
    QStringList problems;
    const auto loops = profiles(sketch, &problems);
    QString why;
    const auto basis = sketchPlaneFrame(design, sketch, &why);
    if (status.status == SketchStatus::Conflicting || !problems.isEmpty() || !basis)
        return refuse("obstacle needs a closed simple planar profile: " + problems.join("; ") + why);
    QVector<int> indices;
    if (feature.dims.contains("profile_indices")) {
        const auto tokens = feature.dims.value("profile_indices").split(',');
        QSet<int> seen;
        const QRegularExpression integer("^[0-9]+$");
        for (const auto &token : tokens) {
            bool valid = false;
            const int index = token.trimmed().toInt(&valid);
            if (!integer.match(token.trimmed()).hasMatch() || !valid || index < 0 || seen.contains(index))
                return refuse("obstacle profile_indices requires distinct nonnegative integer indices");
            seen.insert(index);
            indices.append(index);
        }
    } else {
        const auto index = evaluator.value(feature.dims.value("profile_index", "0"), &why);
        if (!index || !std::isfinite(*index) || *index < 0 || std::floor(*index) != *index || *index >= loops.size())
            return refuse("obstacle needs a closed simple planar profile: " + why);
        indices.append(int(*index));
    }
    PlateObstacle plate;
    plate.origin = basis->origin * lengthUnit;
    plate.eu = basis->eu;
    plate.ev = basis->ev;
    plate.n = basis->n;
    // A zero-thickness vane may be a frame around its opening (vaneWindow
    // checks that the opening is one rectangle); finite plates keep no holes.
    const bool zero = feature.dims.value("thickness") == "zero";
    for (int index : indices) {
        if (index >= loops.size() || (!zero && !loops[index].holes.isEmpty()))
            return refuse("obstacle needs closed simple planar profiles without holes");
        auto corners = [&](const QVector<ProfileSegment> &loop, QVector<QPointF> *out) {
            for (const auto &segment : loop) {
                if (segment.kind != EntityKind::Line)
                    return false;
                out->append(segment.a * scale);
            }
            return true;
        };
        QVector<QPointF> outline;
        QVector<QVector<QPointF>> holes(loops[index].holes.size());
        if (!corners(loops[index].outer, &outline))
            return refuse("obstacle outline requires line segments");
        for (int h = 0; h < holes.size(); ++h)
            if (!corners(loops[index].holes[h], &holes[h]))
                return refuse("obstacle outline requires line segments");
        const auto pieces = convexPieces(outline, holes, &why);
        if (!why.isEmpty())
            return refuse(why);
        plate.pieces += pieces;
    }
    return plate;
}
}

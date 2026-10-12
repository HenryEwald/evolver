#include "designsketchscene.h"
#include "profiles.h"
#include "sketchgeom.h"
#include "units.h"
#include "vecmath.h"

namespace Fluid {
void appendSketchScene(DesignScene &scene, const FluidDesign &design, const QSet<Id> &hidden,
                       const Id &editing, QStringList *errors)
{
    const double scale = toSI(Quantity::Length, effectiveUnits(design.units).length, 1);
    for (const auto &sketch : design.sketches) {
        if (hidden.contains(sketch.id) || sketch.id == editing)
            continue;
        QString why;
        const auto basis = sketchPlaneFrame(design, sketch, &why);
        if (!basis) {
            if (errors)
                errors->append(sketch.name + ": " + why);
            continue;
        }
        const auto embed = [&](QPointF point) {
            return basis->origin + basis->eu * (point.x() * scale) + basis->ev * (point.y() * scale);
        };
        const auto edge = [&](Vec3 a, Vec3 b, int entity, bool construction) {
            const std::array<float, 6> line = {float(a.x), float(a.y), float(a.z), float(b.x), float(b.y), float(b.z)};
            const DesignEdge item{line, sketch.id, entity, construction};
            scene.sketchEdges.append(item);
            scene.pickEdges.append(item);
            for (int k = 0; k < 3; ++k) {
                scene.low[k] = qMin(scene.low[k], qMin(double(line[k]), double(line[k + 3])));
                scene.high[k] = qMax(scene.high[k], qMax(double(line[k]), double(line[k + 3])));
            }
        };
        QSet<int> used;
        for (const auto &entity : sketch.entities) {
            const auto points = entitySamples(sketch, entity, 96);
            for (int i = 1; i < points.size(); ++i)
                edge(embed(points[i - 1]), embed(points[i]), entity.id, entity.construction);
            for (int id : entityPointIds(entity))
                used.insert(id);
        }
        for (const auto &point : sketch.points)
            if (point.id != 0 && !used.contains(point.id))
                edge(embed({point.x, point.y}), embed({point.x, point.y}), -1, false);
    }
}
}

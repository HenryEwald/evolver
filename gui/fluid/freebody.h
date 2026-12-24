#pragma once
#include "containment.h"
#include "geometry.h"
#include "mesher.h"
#include "obstacle.h"
#include <QSet>
namespace Fluid {
struct GeneratedStudy;
struct FreeBodyConstraints {
    QVector<Authoring::Constraint> constraints;
    QVector<QSet<Id>> appliesTo; // physical body feature ids, aligned with constraints
    QVector<Id> features;       // owning wall/obstacle, aligned with constraints
    QVector<PlateObstacle> obstacles;
    QVector<PlateObstacle> zeroPlates; // base geometry before radial copy expansion, in model units
    QVector<Id> zeroFeatures;
    QVector<Vec3> zeroAxisPoints, zeroAxisDirections;
    QVector<int> zeroCounts;
    QVector<Containment> containers;
    QVector<Id> obstacleFeatures, containerFeatures;
    QMap<Id, QString> unsupportedContainers; // caller defers these until contact discovery
    QStringList errors, warnings;
};
// SE-FIT D2: a plane Patch wall that belongs to an imported planar cavity
// (dims cavity = the cavity's id, shared by its walls).
bool planarCavityWall(const Feature &);
FreeBodyConstraints freeBodyConstraints(const FluidDesign &, const QVector<Solid> &, double lengthUnit,
                                        const std::function<double(const QString &)> &value);
// Mesh is in SI; fields and the clearance margin are in model coordinates.
QStringList freeBodyFeasibility(const FreeBodyConstraints &, const SurfaceMesh &, double lengthUnit,
                                const Feature &, const FluidDesign &);
QVector<Solid> bodySolids(const FluidDesign &, QStringList *errors);
void joinLiquids(const FluidDesign &, QVector<Solid> &);
FreeBodyConstraints attachFreeBodyConstraints(GeneratedStudy &, const FluidDesign &, const QVector<Solid> &,
    const Solid &, const QSet<Id> &wettedWalls, const std::function<double(const QString &)> &value);
void obstacleSolveHooks(GeneratedStudy &);
void freeBodyBudget(GeneratedStudy &);
void mergeFreeBodyGeometry(GeneratedStudy &, const GeneratedStudy &, const QMap<Id, Id> &declarations);
void canonicalFreeBodyGeometry(GeneratedStudy &, const FluidDesign &);
QStringList validateFreeBodyStart(const FreeBodyConstraints &, const SurfaceMesh &, const Solid &, double h,
                                 double lengthUnit, const Feature &, const FluidDesign &);
}

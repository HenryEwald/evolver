#pragma once
#include "generator.h"
#include <optional>
namespace Fluid {
// Geometry-only reference for one group's emitted rim procedure. A midpoint
// inside the excluded solid with normal coordinate n!=0 and in-plane rim
// distance d > h-|n| moves straight along the normal to the face (its true
// nearest feasible point). When d <= h-|n|, or n==0, it deliberately moves
// to the rounded exposed rim keeping n, which avoids folding onto an endpoint
// already on the face. An n==0 midpoint deeper than h is refused.
std::optional<Vec3> obstacleRimPoint(const PlateObstacle &, Vec3 midpoint);
// Clearance accepted by the emitted post-move audit.
double obstacleMidpointTolerance(const PlateObstacle &);
// Reference for fluid_obstacle_midpoint: three passes over every group,
// then the same clearance audit. Empty when the emitted code refuses.
std::optional<Vec3> obstacleMidpoint(const QVector<PlateObstacle> &groups, Vec3 midpoint);
// The distinct physical groups the emitted procedures project against.
QVector<PlateObstacle> obstacleProjectionGroups(const GeneratedStudy &);
QString obstacleProjectionText(const GeneratedStudy &);
}

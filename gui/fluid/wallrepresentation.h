#pragma once
#include "geometry.h"
#include "revolvedprofile.h"
namespace Fluid {
std::optional<RevolvedProfile> wallProfile(const Face &, double scale, QStringList *errors);
QString profileRadiusText(const RevolvedProfile &, const QString &s, QStringList *errors, bool slope = false);
QPair<QString, QString> profileParameterText(const RevolvedProfile &, const QString &parameter);
double closestProfileParameter(const RevolvedProfile &, double s, double rho);
double profileResidual(const RevolvedProfile &, double s, double rho);
QString axialText(const RevolutionFrame &);
QString radialText(const RevolutionFrame &);
// Task 62a (C1, I1): the persisted keys and the chooser labels of the wall
// representations. A family without a passing reference gate is labelled
// experimental: Boundary always, Level-set (and Auto, which picks it) on a
// spline wall.
QStringList wallRepresentationKeys();
QStringList wallRepresentationLabels(bool splineWall);
QString wallRepresentationKey(const QString &label);   // either label set; empty when unknown
bool isSplineWall(const FluidDesign &, const Feature &);   // a Revolve whose sketch has a spline
bool isSplineSketch(const FluidDesign &, const Id &sketch);
QStringList experimentalWallWarnings(const FluidDesign &);   // warnings for unsuppressed experimental walls
}

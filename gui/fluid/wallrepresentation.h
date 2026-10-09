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
}

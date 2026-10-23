#pragma once
#include "vaneset.h"
namespace Fluid {
// Combine coaxial uniformly spaced groups; refuse ambiguous/duplicate rays.
std::optional<VaneSet> vaneProfiles(const QVector<VaneSet> &, const QStringList &features,
                                  const Containment &, QString *error);
// Positive in the opening, negative in vane material. Model coordinates.
QString vaneOpeningText(const VaneSet &, int copy);
QString vaneSegmentCutText(const VaneSet &, int copy); // generated exact polygon clipping audit
QString vaneInteriorAuditText(const VaneSet &, const QString &constraint, int copy);
double vaneOpeningValue(const VaneSet &, int copy, Vec3 point); // advisory seed validation only
// A rectangular starting seam must not cut vane material between vertices.
bool vaneSeedClear(const VaneSet &, int copy, double s0, double s1, double t0, double t1);
// Conservative display approximation only; physics uses the polygon partition.
QVector<QVector<QPointF>> vaneDisplayRegion(const VaneSet &, const QVector<QPointF> &, int copy);
}

// gui/fluid/sketchinfer.h
#pragma once
#include "sketchsnap.h"
namespace Fluid {
struct SketchSelection {
    QVector<int> points;
    QVector<int> entities;
    QVector<int> constraints;
    bool isEmpty() const { return points.isEmpty() && entities.isEmpty() && constraints.isEmpty(); }
};
int nextPointId(const Sketch &);
int nextEntityId(const Sketch &);
int nextConstraintId(const Sketch &);
// RD-6: constraints implied by the just-drawn line `lineId`. Endpoint and
// centre snaps already share their point, so they add nothing.
QVector<SketchConstraint> inferLine(const Sketch &, int lineId, const Snap &startSnap, const Snap &endSnap,
                                    int previousLine, int firstConstraintId, double toleranceDegrees = 3);
// RD-7: what a constraint button adds for this selection; empty, with `why`
// set, when the selection does not fit.
QVector<SketchConstraint> constraintsForSelection(const Sketch &, ConstraintKind, const SketchSelection &,
                                                  int firstConstraintId, QString *why);
bool constraintApplicable(const Sketch &, ConstraintKind, const SketchSelection &);
}

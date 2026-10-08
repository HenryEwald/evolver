// gui/fluid/sketchgeom.h
#pragma once
#include "spline.h"
#include <QStringList>

namespace Fluid {
// Shared sketch geometry used by snapping, selection, drawing, profiles and
// the edit tools (R4), so every entity kind is handled in one place.
const SketchEntity *findEntity(const Sketch &, int id);
SketchEntity *findEntity(Sketch &, int id);
const SketchPoint *findPoint(const Sketch &, int id);
QPointF pointAt(const Sketch &, int id);
// Every point an entity uses: ends, centre, fit and handle points; no -1,
// no repeats.
QVector<int> entityPointIds(const SketchEntity &);
// A polyline along the entity, from its start to its end (a circle is
// closed, starting at angle 0). Lines give their two ends.
QVector<QPointF> entitySamples(const Sketch &, const SketchEntity &, int perPiece = 32);
// Arc sweep from start to end, counterclockwise, in (0, 2 pi].
double arcSweep(const Sketch &, const SketchEntity &);
// One message per entity or constraint that names a missing point or
// entity, has the wrong number of references, or references the wrong kind
// of entity. Empty when the sketch is consistent.
QStringList danglingReferences(const Sketch &);
}

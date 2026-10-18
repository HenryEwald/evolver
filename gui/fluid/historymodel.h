// gui/fluid/historymodel.h
// Pure model of the Design History bar (R5, RD-18): the document's sketches
// and features in order, and the three edits the bar offers. No widget.
#pragma once
#include "fluiddesign.h"
#include <QVector>
namespace Fluid {
QString roleIcon(Role role);
struct HistoryItem {
    Id id;
    QString name;
    QString icon;
    bool isSketch = false;
    bool suppressed = false;
    bool error = false;         // a sweep whose sketch no longer exists
    int featureIndex = -1;      // index into FluidDesign::features; -1 for a sketch
};
// Sketches in document order, then features in document order.
QVector<HistoryItem> historyItems(const FluidDesign &);
// The design with feature `from` moved so it ends at index `to`; unchanged when either index is out of range.
FluidDesign moveFeature(const FluidDesign &, int from, int to);
// The design with the feature's suppressed flag flipped.
FluidDesign toggleSuppressed(const FluidDesign &, const Id &feature);
// The design without the feature and without the contact angles that name it as their wall.
FluidDesign deleteFeature(const FluidDesign &, const Id &feature);
}

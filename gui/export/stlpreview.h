#pragma once
// SE-FIT Screen 12 (D-EXP-5): the STL export plan drawn in the viewport.
// Pure conversion from a plan to a design scene in model units, so the
// viewport's engine camera frames it like the live surface. Nothing is read
// from the viewport: the plan's triangles are the exact export triangles.
#include "stlexport.h"
#include "../fluid/designscene.h"
#include "../theme.h"
#include <QFontMetricsF>
#include <QRectF>
#include <functional>

namespace StlExport {

// Wireframe edges are drawn only up to this many triangles.
constexpr int kPreviewWireframeTriangles = 50000;

struct PreviewCounts { int original = 0, copies = 0, boundary = 0, seam = 0; };

// Triangles of copy 0 use frontTint, other copies `finish`; open boundary
// edges go to windowLines (edgeConstraint, 2 px), seam edges shared by
// different copies to pinnedLines (accent, 3 px), triangle edges to meshLines.
// scale > 0 divides the plan's output units back to model units.
Fluid::DesignScene previewScene(const Plan &plan, double scale, const Theme::Tokens &tokens,
                                PreviewCounts *counts = nullptr);
// The viewport chip: "STL preview · <label>" and the written triangle count.
QString previewChip(const Plan &plan, const QString &label);

// D-EXP-6: names for the viewport labels, so copies are not told apart by
// colour alone. Copy 0 is "Original"; a copy whose matrix has det < 0 is
// "Reflected copy", any other "Copy"; numbered when there is more than one.
QStringList previewCopyNames(const Plan &plan);
// Open boundary segments grouped into connected loops (endpoints compared
// exactly: welded vertices are snapped to one coordinate). Indices into lines.
QVector<QVector<int>> previewLoops(const QVector<std::array<float, 6>> &lines);
struct PreviewLabel {
    enum Kind { Copy, Loop, Seam } kind = Copy;
    int index = 0;          // copy index or loop number (0-based)
    QString text;
    QPointF anchor;         // projected point the label names
    QRectF box;             // text box in viewport pixels
};
// Labels for each copy (below its lowest projected point), each open loop
// and the merged seam (outward from the projected centre, at the farthest
// projected point). Boxes stay inside area and never overlap one another or
// the rectangles in avoid. project returns false for a point it cannot place.
QVector<PreviewLabel> previewLabels(const Fluid::DesignScene &scene, const QStringList &copyNames,
                                    const std::function<bool(const float *, QPointF *)> &project,
                                    const QRectF &area, const QFontMetricsF &metrics,
                                    const QVector<QRectF> &avoid = {});

}

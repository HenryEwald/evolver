#pragma once
// SE-FIT E5 (D-EXP-8): what the read-only sequence preview draws over the
// export preview: a mean-curvature legend over a fixed or per-frame range,
// volume-centroid and mass-center markers, or an "Unsupported ..." line. The
// numbers come from ReviewOverlay (engine values); the viewport only paints
// them. Cleared by every Viewport::setExportPreview call, so another preview
// never inherits a stale legend.
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>
#include <array>
#include <functional>

class QPainter;
namespace Theme { struct Tokens; }

namespace StlExport {

struct PreviewOverlay {
    bool legend = false;
    QString legendTitle;                         // e.g. "Mean curvature (1/model length)"
    double low = 0, high = 0;                    // legend range, colour ramp ends
    QString legendNote;                          // e.g. "Fixed across 3 frames"
    QString text;                                // shown instead of a legend (e.g. "Unsupported: ...")
    QVector<std::array<double, 3>> centroids;    // model coordinates
    bool massCenter = false;
    std::array<double, 3> massPoint{0, 0, 0};
    bool isEmpty() const { return !legend && text.isEmpty() && centroids.isEmpty() && !massCenter; }
};

using ProjectPoint = std::function<bool(const float *, QPointF *)>;
// Paints the overlay in area, keeping clear of avoid; returns the legend
// plate's box (empty when no plate was drawn).
QRectF paintPreviewOverlay(QPainter &painter, const PreviewOverlay &overlay, const ProjectPoint &project,
                           const QRectF &area, const QVector<QRectF> &avoid, const Theme::Tokens &t);

}

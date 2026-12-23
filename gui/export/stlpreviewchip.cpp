// SE-FIT Screen 12 (D-EXP-5): Viewport member kept beside the export code.
#include "../viewport.h"
#include "../theme.h"
#include "../viewcube.h"
#include "stlpreview.h"
#include <QFontMetricsF>
#include <QMatrix4x4>
#include <QVector4D>
#include <QPainter>
#include <algorithm>
#include <cmath>

// Drawn over the export preview in the upper left, like a view title, with
// D-EXP-6 labels naming each copy, open loop and the merged seam.
void Viewport::paintExportPreviewChip(QPainter &painter)
{
    exportPreviewLabelTexts.clear();
    exportPreviewLabelBoxes.clear();
    exportPreviewChipBox = QRect();
    exportPreviewLegendBox = QRectF();
    if (exportPreviewChip.isEmpty()) return;
    const auto &t = Theme::tokens(Theme::current());
    painter.save();
    QFont font = painter.font();
    const QFontMetrics fm(font);
    const QStringList lines = exportPreviewChip.split('\n');
    int w = 0;
    for (const auto &l : lines) w = std::max(w, fm.horizontalAdvance(l));
    const int pad = 8, lineH = fm.height();
    QRect box(12, 12, w + 2 * pad, lines.size() * lineH + 2 * pad - 2);
    // Overlays floating over the viewport: sibling widgets (in Design the
    // Browser at the upper left, the navigation bar) and the view cube.
    QVector<QRectF> avoid;
    if (QWidget *host = parentWidget())
        for (QWidget *o : host->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
            if (o != this && o->isVisible() && o->geometry().intersects(geometry()))
                avoid << QRectF(o->geometry().translated(-geometry().topLeft()));
    for (QWidget *o : findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
        if (o->isVisible()) avoid << QRectF(o->geometry());
    if (presentation.showCube && activeScene().spaceDimension >= 3) {
        const auto cube = ViewCube::layout(rect());
        avoid << cube.cube.united(cube.home).united(cube.rollLeft).united(cube.rollRight);
    }
    // The chip goes right of an overlay at the upper left, not underneath it.
    for (const auto &over : avoid)
        if (over.intersects(QRectF(box))) box.moveLeft(int(std::ceil(over.right())) + 13);
    exportPreviewChipBox = box;
    QColor ground = t.raised; ground.setAlphaF(0.92);
    painter.setPen(QPen(t.border, 1));
    painter.setBrush(ground);
    painter.drawRoundedRect(QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
    for (int i = 0; i < lines.size(); ++i) {
        painter.setPen(i == 0 ? t.text : t.mutedText);
        painter.drawText(QRect(box.left() + pad, box.top() + pad + i * lineH, w, lineH), Qt::AlignLeft | Qt::AlignVCenter, lines[i]);
    }
    // Labels: projected through exactly the camera the preview was drawn with.
    const Camera cam = cameraMode == CameraMode::Local ? exportPreviewCamera() : camera;
    if (!cam.isEmpty()) {
        const QMatrix4x4 clip = projectionMatrix() * cam.modelView();
        const auto project = [&](const float *p, QPointF *pixel) {
            const QVector4D v = clip * QVector4D(p[0], p[1], p[2], 1.f);
            if (v.w() == 0.f) return false;
            const double z = v.z() / v.w();
            *pixel = QPointF((v.x() / v.w() + 1) * 0.5 * std::max(1, width()), (1 - v.y() / v.w()) * 0.5 * std::max(1, height()));
            return z >= -1.0 && z <= 1.0;
        };
        avoid << QRectF(box).adjusted(-4, -4, 4, 4);
        const auto labels = StlExport::previewLabels(exportPreview, exportPreviewCopyNames, project,
                                                     QRectF(rect()).adjusted(8, 8, -8, -8), QFontMetricsF(font), avoid);
        painter.setRenderHint(QPainter::Antialiasing, true);
        for (const auto &l : labels) {
            const QColor mark = l.kind == StlExport::PreviewLabel::Copy ? (l.index == 0 ? t.frontTint : t.finish)
                                : l.kind == StlExport::PreviewLabel::Loop ? t.edgeConstraint : t.accent;
            if (l.kind != StlExport::PreviewLabel::Copy) {
                // Leader from the box edge nearest the anchor to the anchor.
                const QPointF from(std::clamp(l.anchor.x(), l.box.left(), l.box.right()),
                                   std::clamp(l.anchor.y(), l.box.top(), l.box.bottom()));
                painter.setPen(QPen(mark, 1));
                painter.drawLine(from, l.anchor);
                painter.setBrush(mark);
                painter.drawEllipse(l.anchor, 2.5, 2.5);
            }
            QColor plate = t.raised; plate.setAlphaF(0.85);
            painter.setPen(QPen(mark, 1));
            painter.setBrush(plate);
            painter.drawRoundedRect(l.box.adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
            painter.setPen(t.text);
            painter.drawText(l.box, Qt::AlignCenter, l.text);
            exportPreviewLabelTexts << l.text;
            exportPreviewLabelBoxes << l.box;
        }
        // D-EXP-8: sequence overlays, through the same projection.
        for (const auto &b : exportPreviewLabelBoxes) avoid << b;
        exportPreviewLegendBox = StlExport::paintPreviewOverlay(painter, exportPreviewOverlay, project,
                                                                QRectF(rect()).adjusted(12, 12, -12, -12), avoid, t);
    }
    painter.restore();
}

// D-EXP-6: in Design (CameraMode::Local) the export preview is drawn through a
// copy of the design camera fitted to the plan's bounds, like Viewport::fit(
// const QMargins &): keep the orientation, refit scale and centre, then honour
// designFitInsets. Paint time only: the design camera itself never changes.
Camera Viewport::exportPreviewCamera() const
{
    Camera c = camera;
    if (c.isEmpty()) return c;
    const double *low = exportPreview.low, *high = exportPreview.high;
    const CameraParts before = c.dimension == 4 ? c.decompose() : CameraParts();
    c.fit(low, high);
    if (c.dimension == 4 && before.similarity) {
        CameraParts parts = c.decompose();
        double mid[3];
        for (int i = 0; i < 3; ++i) mid[i] = (low[i] + high[i]) / 2;
        double extent = 0;
        for (int corner = 0; corner < 8; ++corner)
            for (int i = 0; i < 2; ++i) {
                double r = 0;
                for (int j = 0; j < 3; ++j)
                    r += before.rotation[i][j] * (((corner >> j) & 1 ? high[j] : low[j]) - mid[j]);
                extent = std::max(extent, std::abs(r));
            }
        if (extent > 0) parts.scale = 0.85 / extent;
        for (int i = 0; i < 3; ++i) {
            for (int j = 0; j < 3; ++j) parts.rotation[i][j] = before.rotation[i][j];
            double r = 0;
            for (int j = 0; j < 3; ++j) r += before.rotation[i][j] * mid[j];
            parts.translation[i] = -parts.scale * r;
        }
        c.compose(parts);
    }
    const QRect encoded = property("designFitInsets").toRect();
    const QMargins insets(encoded.x(), encoded.y(), encoded.width(), encoded.height());
    const QRect available = rect().marginsRemoved(insets);
    if (!insets.isNull() && available.width() > 0 && available.height() > 0) {
        c.zoom(std::min(double(available.width()) / std::max(1, width()),
                        double(available.height()) / std::max(1, height())));
        double target[3], centre[3], shift[3];
        c.viewPointAtPixel(available.x() + available.width() / 2.0,
                           available.y() + available.height() / 2.0, width(), height(), target);
        c.viewPointAtPixel(width() / 2.0, height() / 2.0, width(), height(), centre);
        for (int i = 0; i < 3; ++i) shift[i] = target[i] - centre[i];
        c.apply(Camera::translationMatrix(c.dimension, shift));
    }
    return c;
}

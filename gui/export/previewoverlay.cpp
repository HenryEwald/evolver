// SE-FIT E5 (D-EXP-8): see previewoverlay.h.
#include "previewoverlay.h"
#include "reviewoverlay.h"
#include "../theme.h"
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <algorithm>

namespace StlExport {
namespace {
QString number(double v) { return QString::number(v, 'g', 4); }

void crosshair(QPainter &p, const QPointF &c)
{
    for (const auto &[colour, width] : {std::pair<QColor, double>{QColor(0, 0, 0, 170), 4.0}, {QColor(Qt::white), 2.0}}) {
        p.setPen(QPen(colour, width, Qt::SolidLine, Qt::FlatCap));
        p.drawLine(c + QPointF(-9, 0), c + QPointF(9, 0));
        p.drawLine(c + QPointF(0, -9), c + QPointF(0, 9));
    }
}
void ring(QPainter &p, const QPointF &c)
{
    p.setBrush(Qt::NoBrush);
    for (const auto &[colour, width] : {std::pair<QColor, double>{QColor(0, 0, 0, 170), 4.0}, {QColor(Qt::white), 2.0}}) {
        p.setPen(QPen(colour, width));
        p.drawEllipse(c, 6.5, 6.5);
    }
}
}

QRectF paintPreviewOverlay(QPainter &painter, const PreviewOverlay &o, const ProjectPoint &project, const QRectF &area,
                           const QVector<QRectF> &avoid, const Theme::Tokens &t)
{
    if (o.isEmpty()) return {};
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    // Markers first, so the legend plate stays readable above them.
    for (const auto &c : o.centroids) {
        const float p[3] = {float(c[0]), float(c[1]), float(c[2])};
        QPointF px;
        if (project && project(p, &px) && area.contains(px)) crosshair(painter, px);
    }
    if (o.massCenter) {
        const float p[3] = {float(o.massPoint[0]), float(o.massPoint[1]), float(o.massPoint[2])};
        QPointF px;
        if (project && project(p, &px) && area.contains(px)) ring(painter, px);
    }

    const QFontMetricsF fm(painter.font());
    const double pad = 8, lineH = fm.height(), barH = 10;
    const double maxText = 260;
    QStringList textLines;
    if (!o.legend && !o.text.isEmpty()) {
        // Word wrap the unsupported reason to the plate width.
        QString line;
        for (const QString &word : o.text.split(' ', Qt::SkipEmptyParts)) {
            const QString next = line.isEmpty() ? word : line + ' ' + word;
            if (!line.isEmpty() && fm.horizontalAdvance(next) > maxText) { textLines << line; line = word; }
            else line = next;
        }
        if (!line.isEmpty()) textLines << line;
    }
    QStringList entries;
    if (!o.centroids.isEmpty()) entries << "Volume centroid";
    if (o.massCenter) entries << "Mass center";
    double w = 156;
    if (o.legend) w = std::max({w, fm.horizontalAdvance(o.legendTitle), fm.horizontalAdvance(o.legendNote)});
    for (const auto &l : textLines) w = std::max(w, fm.horizontalAdvance(l));
    for (const auto &e : entries) w = std::max(w, fm.horizontalAdvance(e) + 24);
    w = std::min(w, maxText + 4);
    double h = 0;
    if (o.legend) h += lineH + 4 + barH + 2 + lineH + (o.legendNote.isEmpty() ? 0 : lineH);
    h += textLines.size() * lineH;
    if (!entries.isEmpty()) h += (h > 0 ? 6 : 0) + entries.size() * lineH;
    QRectF box(area.right() - w - 2 * pad, area.bottom() - h - 2 * pad, w + 2 * pad, h + 2 * pad);
    // Lift the plate above anything floating at the lower right (navigation bar).
    for (int pass = 0; pass < 4; ++pass)
        for (const auto &a : avoid)
            if (a.intersects(box)) box.moveBottom(a.top() - 6);
    QColor ground = t.raised;
    ground.setAlphaF(0.9);
    painter.setPen(QPen(t.border, 1));
    painter.setBrush(ground);
    painter.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
    double y = box.top() + pad;
    const double x = box.left() + pad;
    if (o.legend) {
        painter.setPen(t.text);
        painter.drawText(QRectF(x, y, w, lineH), Qt::AlignLeft | Qt::AlignVCenter, o.legendTitle);
        y += lineH + 4;
        QLinearGradient g(x, 0, x + w, 0);
        for (int i = 0; i <= 8; ++i) g.setColorAt(i / 8.0, ReviewOverlay::ramp(i / 8.0));
        painter.setPen(QPen(t.border, 1));
        painter.setBrush(g);
        painter.drawRect(QRectF(x, y, w, barH));
        y += barH + 2;
        painter.setPen(t.text);
        painter.drawText(QRectF(x, y, w, lineH), Qt::AlignLeft | Qt::AlignVCenter, number(o.low));
        painter.drawText(QRectF(x, y, w, lineH), Qt::AlignRight | Qt::AlignVCenter, number(o.high));
        y += lineH;
        if (!o.legendNote.isEmpty()) {
            painter.setPen(t.mutedText);
            painter.drawText(QRectF(x, y, w, lineH), Qt::AlignLeft | Qt::AlignVCenter, o.legendNote);
            y += lineH;
        }
    }
    painter.setPen(t.text);
    for (const auto &l : textLines) {
        painter.drawText(QRectF(x, y, w, lineH), Qt::AlignLeft | Qt::AlignVCenter, l);
        y += lineH;
    }
    if (!entries.isEmpty()) {
        if (y > box.top() + pad) y += 6;
        for (const auto &e : entries) {
            const QPointF mark(x + 8, y + lineH / 2);
            painter.save();
            if (e == "Volume centroid") {
                painter.setPen(QPen(t.text, 2));
                painter.drawLine(mark + QPointF(-6, 0), mark + QPointF(6, 0));
                painter.drawLine(mark + QPointF(0, -6), mark + QPointF(0, 6));
            } else {
                painter.setPen(QPen(t.text, 2));
                painter.setBrush(Qt::NoBrush);
                painter.drawEllipse(mark, 5, 5);
            }
            painter.restore();
            painter.setPen(t.text);
            painter.drawText(QRectF(x + 24, y, w - 24, lineH), Qt::AlignLeft | Qt::AlignVCenter, e);
            y += lineH;
        }
    }
    painter.restore();
    return box;
}

}

#include "distributionplot.h"
#include "../theme.h"
#include <QHelpEvent>
#include <QPainter>
#include <QToolTip>
#include <algorithm>

namespace { QString shown(double x) { return QString::number(x, 'g', 3); } }
DistributionPlot::DistributionPlot(QWidget *parent) : QWidget(parent)
{
    setObjectName("meshDistributionPlot"); setAccessibleName("Mesh distribution"); setFixedHeight(130);
}
void DistributionPlot::setContent(const Content &x)
{
    c = x; QStringList text;
    if (c.after) for (int i = 0; i < c.after->counts.size(); ++i)
        text << QString("%1 to %2: %3").arg(shown(c.after->edges[i] * c.factor), shown(c.after->edges[i + 1] * c.factor)).arg(c.after->counts[i]) + (c.before ? QString(" (before %1)").arg(c.before->counts[i]) : QString());
    setAccessibleDescription(c.after ? (c.outdated ? "Outdated. " : "") + ("Counts by " + c.unit) + ". " + text.join("; ") : QString("No measurement"));
    update();
}
QRectF DistributionPlot::area() const { const int line = fontMetrics().height(); return QRectF(rect()).adjusted(10, line + 12, -10, -line - 8); }
void DistributionPlot::paintEvent(QPaintEvent *)
{
    QPainter p(this); const auto &t = Theme::tokens(Theme::current());
    p.fillRect(rect(), t.window); p.setPen(t.border); p.drawRect(rect().adjusted(0, 0, -1, -1));
    if (!c.after || c.after->counts.isEmpty()) { p.setPen(t.mutedText); p.drawText(rect(), Qt::AlignCenter, "No measurement"); return; }
    const auto plot = area(); const int line = fontMetrics().height(); const double unit = fontMetrics().height() * 0.6;
    // Legend: filled for the measurement, outlined for the one before it.
    p.setPen(t.text); p.drawText(QRectF(10, 5, plot.width(), line), Qt::AlignLeft | Qt::AlignVCenter, "Count");
    double right = plot.right();
    const auto entry = [&](const QString &name, bool filled) {
        const double w = fontMetrics().horizontalAdvance(name); right -= w; p.setPen(t.text); p.drawText(QRectF(right, 5, w + 2, line), Qt::AlignLeft | Qt::AlignVCenter, name);
        right -= unit + 5; const QRectF box(right, 5 + (line - unit) / 2, unit, unit);
        if (filled && !c.outdated) p.fillRect(box, t.accent); else { p.setPen(QPen(t.mutedText, 1, filled ? Qt::DashLine : Qt::SolidLine)); p.drawRect(box); }
        right -= 14;
    };
    entry(c.outdated ? "Outdated" : c.before ? "After" : "This check", true); if (c.before) entry("Before", false);
    int most = 1; for (const auto *h : {&c.before, &c.after}) if (*h) for (int n : (*h)->counts) most = std::max(most, n);
    const double low = c.after->edges.first(), span = c.after->edges.last() - low;
    const auto x = [&](double v) { return plot.left() + (v - low) / span * plot.width(); };
    const auto bar = [&](const Fluid::Histogram &h, int i, double inset) {
        const double a = x(h.edges[i]) + inset, b = x(h.edges[i + 1]) - inset, y = plot.bottom() - double(h.counts[i]) / most * plot.height();
        return QRectF(a, y, std::max(1.0, b - a), plot.bottom() - y);
    };
    const auto draw = [&](const Fluid::Histogram &h, bool filled) {
        for (int i = 0; i < h.counts.size(); ++i) if (h.counts[i]) {
            if (filled && !c.outdated) p.fillRect(bar(h, i, 4), t.accent);
            else { p.setPen(QPen(t.mutedText, 1, filled ? Qt::DashLine : Qt::SolidLine)); p.setBrush(Qt::NoBrush); p.drawRect(bar(h, i, filled ? 4 : 1.5)); }
        }
    };
    draw(*c.after, true); if (c.before) draw(*c.before, false);
    p.setPen(t.border); p.drawLine(plot.bottomLeft(), plot.bottomRight());
    // Axis ends, and the target where it lies inside the bins.
    const QRectF labels(plot.left(), plot.bottom() + 3, plot.width(), line); p.setPen(t.text);
    const auto lowText = shown(low * c.factor), highText = shown((low + span) * c.factor) + ' ' + c.unit;
    p.drawText(labels, Qt::AlignLeft | Qt::AlignTop, lowText); p.drawText(labels, Qt::AlignRight | Qt::AlignTop, highText);
    if (std::isfinite(c.marker) && c.marker >= low && c.marker <= low + span) {
        const double at = x(c.marker); p.setPen(QPen(t.warning, 1.5, Qt::DashLine)); p.drawLine(QPointF(at, plot.top()), QPointF(at, plot.bottom()));
        const auto text = shown(c.marker * c.factor); const double w = fontMetrics().horizontalAdvance(text), left = at - w / 2;
        if (left > plot.left() + fontMetrics().horizontalAdvance(lowText) + 6 && left + w < plot.right() - fontMetrics().horizontalAdvance(highText) - 6) { p.setPen(t.text); p.drawText(QRectF(left, labels.top(), w + 2, line), Qt::AlignLeft | Qt::AlignTop, text); }
    }
}
bool DistributionPlot::event(QEvent *e)
{
    if (e->type() == QEvent::ToolTip && c.after && !c.after->counts.isEmpty()) {
        const auto *help = static_cast<QHelpEvent *>(e); const auto plot = area(); const auto &h = *c.after;
        const double v = h.edges.first() + (help->pos().x() - plot.left()) / plot.width() * (h.edges.last() - h.edges.first());
        for (int i = 0; i < h.counts.size(); ++i) if (v >= h.edges[i] && v < h.edges[i + 1]) {
            QToolTip::showText(help->globalPos(), QString("%1 to %2 %3: %4").arg(shown(h.edges[i] * c.factor), shown(h.edges[i + 1] * c.factor), c.unit).arg(h.counts[i]) + (c.before ? QString(", before %1").arg(c.before->counts[i]) : QString()), this);
            return true;
        }
        QToolTip::hideText(); return true;
    }
    return QWidget::event(e);
}

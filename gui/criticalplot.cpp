#include "criticalplot.h"
#include "theme.h"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace Critical {

QColor typeColor(PointType t, bool dark)
{
    switch (t) {
    case PointType::Minimum: return dark ? QColor("#4cc27a") : QColor("#23864a");
    case PointType::Saddle: return dark ? QColor("#f07a86") : QColor("#c43c4c");
    case PointType::Marginal: return dark ? QColor("#f2c14e") : QColor("#b07d12");
    case PointType::NotCritical: return dark ? QColor("#a98ce8") : QColor("#6d4fc2");
    case PointType::Unknown: break;
    }
    return dark ? QColor("#7d838a") : QColor("#9aa0a6");
}

QString typeMark(PointType t, int index)
{
    switch (t) {
    case PointType::Minimum: return "Min";
    case PointType::Saddle: return index > 0 ? "S" + QString::number(index) : "S";
    case PointType::Marginal: return "~";
    case PointType::NotCritical: return "x";
    case PointType::Unknown: break;
    }
    return "?";
}

namespace {
QVector<double> ticks(double lo, double hi, int count)
{
    if (!(hi > lo)) return {lo};
    const double raw = (hi - lo) / std::max(1, count), power = std::pow(10.0, std::floor(std::log10(raw)));
    double step = power;
    for (double f : {1.0, 2.0, 5.0, 10.0}) if (f * power >= raw) { step = f * power; break; }
    QVector<double> out;
    for (double t = std::ceil(lo / step) * step; t <= hi + 1e-9 * step; t += step) out.append(std::abs(t) < 1e-12 * step ? 0 : t);
    return out;
}
QString label(double v) { return QString::number(v, 'g', 4); }
// Enough significant digits that neighbouring ticks read differently: an
// energy that falls by 1e-4 around 20.66 needs 20.6555, not 20.66 five times.
int tickDigits(const QVector<double> &ticks)
{
    if (ticks.size() < 2) return 4;
    double big = 0; for (double t : ticks) big = std::max(big, std::abs(t));
    const double step = std::abs(ticks[1] - ticks[0]);
    if (!(step > 0) || !(big > 0)) return 4;
    return std::max(4, int(std::ceil(std::log10(big / step))) + 1);
}
}

LinePlot::LinePlot(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(300, 180);
}

void LinePlot::setSeries(const QVector<PlotSeries> &s)
{
    lines = s;
    update();
}

QRectF LinePlot::dataRange() const
{
    double x0 = INFINITY, x1 = -INFINITY, y0 = INFINITY, y1 = -INFINITY;
    for (const auto &s : lines)
        for (const auto &p : s.points) {
            if (!std::isfinite(p.x()) || !std::isfinite(p.y())) continue;
            if (logY && !(p.y() > 0)) continue;
            const double y = logY ? std::log10(p.y()) : p.y();
            x0 = std::min(x0, p.x()); x1 = std::max(x1, p.x()); y0 = std::min(y0, y); y1 = std::max(y1, y);
        }
    if (std::isfinite(markerY) && (!logY || markerY > 0)) {
        const double y = logY ? std::log10(markerY) : markerY;
        if (std::isfinite(y0)) { y0 = std::min(y0, y); y1 = std::max(y1, y); }
    }
    if (zeroLine && !logY && std::isfinite(y0)) { y0 = std::min(y0, 0.0); y1 = std::max(y1, 0.0); }
    if (!std::isfinite(x0)) return {};
    if (x1 == x0) { x0 -= 0.5; x1 += 0.5; }
    if (y1 == y0) { y0 -= logY ? 0.5 : std::max(0.5, std::abs(y0) * 0.1); y1 += logY ? 0.5 : std::max(0.5, std::abs(y1) * 0.1); }
    const double pad = (y1 - y0) * 0.06;
    return QRectF(QPointF(x0, y0 - pad), QPointF(x1, y1 + pad));
}

void LinePlot::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto &t = Theme::tokens(Theme::current());
    p.fillRect(rect(), palette().base());
    const QRectF r = dataRange();
    // The y tick labels come first: their width sets the left margin, so a
    // seven-digit energy does not run into the rotated axis label.
    QVector<double> yt;
    if (!r.isNull()) {
        if (logY) { for (double e = std::ceil(r.top()); e <= r.bottom() + 1e-9; e += std::max(1.0, std::ceil((r.bottom() - r.top()) / 6))) yt.append(e); }
        else yt = ticks(r.top(), r.bottom(), 5);
    }
    // Past eight digits the labels would not fit, so they read as offsets
    // from the lowest tick, which is printed once inside the plot.
    const int digits = logY ? 0 : tickDigits(yt);
    const bool offsets = !logY && digits > 8 && !yt.isEmpty();
    QStringList ytext; int widest = 0;
    for (double y : yt) {
        ytext << (logY ? "1e" + QString::number(int(std::lround(y))) : offsets ? (y == yt.first() ? QString("0") : "+" + QString::number(y - yt.first(), 'g', 3)) : QString::number(y, 'g', digits));
        widest = std::max(widest, p.fontMetrics().horizontalAdvance(ytext.last()));
    }
    const int left = std::max(62, widest + (yLabel.isEmpty() ? 12 : 28));
    const QRectF a = QRectF(rect()).adjusted(left, title.isEmpty() ? 12 : 26, -14, -40);
    p.setPen(t.text);
    if (!title.isEmpty()) p.drawText(QRectF(8, 4, width() - 16, 18), Qt::AlignLeft | Qt::AlignVCenter, title);
    p.setPen(t.mutedText);
    p.drawRect(a);
    if (r.isNull()) { p.drawText(a, Qt::AlignCenter | Qt::TextWordWrap, empty); return; }
    const auto at = [&](double x, double y) {
        return QPointF(a.left() + a.width() * (x - r.left()) / r.width(), a.bottom() - a.height() * (y - r.top()) / r.height());
    };
    // Grid and tick labels.
    p.setPen(QPen(t.gridMinor, 1));
    const auto xt = ticks(r.left(), r.right(), 6);
    for (double x : xt) p.drawLine(at(x, r.top()), at(x, r.bottom()));
    for (double y : yt) p.drawLine(at(r.left(), y), at(r.right(), y));
    p.setPen(t.text);
    for (double x : xt) { const auto s = at(x, r.top()); p.drawText(QRectF(s.x() - 30, a.bottom() + 2, 60, 14), Qt::AlignHCenter | Qt::AlignTop, label(x)); }
    for (int i = 0; i < yt.size(); ++i) { const auto s = at(r.left(), yt[i]); p.drawText(QRectF(2, s.y() - 8, a.left() - 6, 16), Qt::AlignRight | Qt::AlignVCenter, ytext[i]); }
    if (offsets) p.drawText(QRectF(a.left() + 4, a.top() + 2, a.width() - 8, 14), Qt::AlignLeft | Qt::AlignTop, "offsets from " + QString::number(yt.first(), 'g', 15));
    p.drawText(QRectF(a.left(), a.bottom() + 16, a.width(), 14), Qt::AlignHCenter, xLabel);
    if (!yLabel.isEmpty()) { p.save(); p.translate(10, a.center().y()); p.rotate(-90); p.drawText(QRectF(-a.height() / 2, -8, a.height(), 16), Qt::AlignCenter, yLabel); p.restore(); }
    // The legend's box, top right inside the plot area. Marker labels keep
    // clear of it, and it has a backing so a line through it stays readable.
    int legendWidth = 0, legendRows = 0;
    for (const auto &s : lines) if (!s.name.isEmpty()) { legendWidth = std::max(legendWidth, fontMetrics().horizontalAdvance(s.name)); ++legendRows; }
    const QRectF legendBox = legendRows ? QRectF(a.right() - legendWidth - 30, a.top() + 4, legendWidth + 26, std::min<double>(legendRows * 15, a.height() - 8)) : QRectF();
    if (zeroLine && !logY && r.top() < 0 && r.bottom() > 0) { p.setPen(QPen(t.mutedText, 1)); p.drawLine(at(r.left(), 0), at(r.right(), 0)); }
    if (std::isfinite(markerY) && (!logY || markerY > 0)) {
        const double y = logY ? std::log10(markerY) : markerY;
        p.setPen(QPen(t.mutedText, 1, Qt::DashLine)); p.drawLine(at(r.left(), y), at(r.right(), y));
        QRectF text(a.left() + 4, at(r.left(), y).y() - 15, a.width() - 8, 14);
        if (text.intersects(legendBox)) text.setRight(legendBox.left() - 6);
        p.setPen(t.mutedText); p.drawText(text, Qt::AlignRight | Qt::AlignVCenter, markerYLabel);
    }
    if (std::isfinite(markerX) && markerX >= r.left() && markerX <= r.right()) {
        p.setPen(QPen(t.warning, 1.5, Qt::DashLine)); p.drawLine(at(markerX, r.top()), at(markerX, r.bottom()));
        QRectF text(at(markerX, r.bottom()).x() + 4, a.top() + 2, 160, 14);
        if (text.intersects(legendBox)) text.moveTop(legendBox.bottom() + 2);
        p.setPen(t.text); p.drawText(text, Qt::AlignLeft | Qt::AlignVCenter, markerLabel);
    }
    p.save();
    p.setClipRect(a.adjusted(-6, -6, 6, 6));
    for (const auto &s : lines) {
        QPainterPath path; bool open = false;
        for (const auto &q : s.points) {
            const bool ok = std::isfinite(q.x()) && std::isfinite(q.y()) && (!logY || q.y() > 0);
            if (!ok) { open = false; continue; }
            const auto pt = at(q.x(), logY ? std::log10(q.y()) : q.y());
            if (open) path.lineTo(pt); else { path.moveTo(pt); open = true; }
        }
        p.setPen(QPen(s.color, s.width, s.style)); p.setBrush(Qt::NoBrush); p.drawPath(path);
        if (s.markers) {
            p.setPen(QPen(palette().base().color(), 1.5)); p.setBrush(s.color);
            for (const auto &q : s.points)
                if (std::isfinite(q.x()) && std::isfinite(q.y()) && (!logY || q.y() > 0)) p.drawEllipse(at(q.x(), logY ? std::log10(q.y()) : q.y()), 3.5, 3.5);
        }
    }
    p.restore();
    // Legend, top right inside the plot area: text in text ink, the swatch carries the series.
    if (legendRows) { QColor backing = palette().base().color(); backing.setAlphaF(0.85); p.fillRect(legendBox.adjusted(-2, -1, 2, 1), backing); }
    double y = a.top() + 4;
    for (const auto &s : lines) {
        if (s.name.isEmpty()) continue;
        const int w = fontMetrics().horizontalAdvance(s.name);
        const QRectF box(a.right() - w - 30, y, w + 26, 14);
        p.setPen(QPen(s.color, 2, s.style)); p.drawLine(QPointF(box.left() + 2, box.center().y()), QPointF(box.left() + 18, box.center().y()));
        p.setPen(t.text); p.drawText(box.adjusted(22, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, s.name);
        y += 15;
        if (y > a.bottom() - 14) break;
    }
}

}

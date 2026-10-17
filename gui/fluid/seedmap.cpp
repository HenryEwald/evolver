#include "seedmap.h"
#include "../theme.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <cmath>
namespace Fluid {
namespace {
const double Pi = std::acos(-1.0);
QPointF polar(const SeedMapLayout &l, double angle, double radius)
{
    return l.centre + QPointF(std::cos(angle), -std::sin(angle)) * radius;
}
// The fluid and vane colours have no Theme token; the plan fixes them (D-207).
QColor fluidColor() { QColor c("#4b9cdb"); c.setAlphaF(0.55); return c; }
QColor vaneColor() { QColor c("#ffb454"); c.setAlphaF(0.40); return c; }
}

SeedMapLayout seedMapLayout(QSize size, int count)
{
    SeedMapLayout l;
    l.count = count;
    l.centre = QPointF(size.width() / 2.0, (size.height() - 24) / 2.0);
    l.radius = std::min(double(size.width()), double(size.height() - 24)) / 2 - 24;
    l.hole = 0.34 * l.radius;
    return l;
}

double seedMapAngle(int copy, int count)
{
    return count > 0 ? 2 * Pi * copy / count : 0;
}

QPointF seedMapToggle(const SeedMapLayout &l, int copy)
{
    return polar(l, seedMapAngle(copy, l.count), 0.72 * l.radius);
}

int seedMapHit(const SeedMapLayout &l, QPointF p)
{
    if (l.count < 1 || !(l.radius > 0))
        return -1;
    for (int k = 0; k < l.count; ++k) {
        const QPointF d = p - seedMapToggle(l, k);
        if (std::hypot(d.x(), d.y()) <= 10)
            return l.count + k;
    }
    const QPointF d = p - l.centre;
    const double r = std::hypot(d.x(), d.y());
    if (r < l.hole || r > l.radius)
        return -1;
    double angle = std::atan2(-d.y(), d.x());
    if (angle < 0)
        angle += 2 * Pi;
    return std::min(l.count - 1, int(std::floor(angle / (2 * Pi / l.count))));
}

QStringList seedMapLabels(const VaneSet &set)
{
    QStringList out;
    for (int k = 0; k < set.count; ++k) {
        const QString label = vaneLabel(set, k);
        out << (label.startsWith('+') || label.startsWith('-') ? label : "Vane " + QString::number(k + 1));
    }
    return out;
}

bool SeedMapModel::activate(int item, QString *refusal)
{
    if (item < 0 || item >= 2 * count || state.keep.size() != count || state.open.size() != count)
        return false;
    if (item < count) {
        // Sector k lies between the windows at copies k and k+1.
        state.keep[item] = !state.keep[item];
        if (!state.keep[item]) {
            state.open[item] = false;
            state.open[(item + 1) % count] = false;
        }
        return true;
    }
    const int k = item - count;
    if (!state.keep[(k + count - 1) % count] || !state.keep[k]) {
        if (refusal)
            *refusal = "Keep both adjacent sectors first";
        return false;
    }
    state.open[k] = !state.open[k];
    return true;
}

bool SeedMapModel::key(int key, QString *refusal)
{
    const int items = 2 * count;
    if (items == 0)
        return false;
    switch (key) {
    case Qt::Key_Right:
    case Qt::Key_Down:
        focus = focus < 0 ? 0 : (focus + 1) % items;
        return false;
    case Qt::Key_Left:
    case Qt::Key_Up:
        focus = focus < 0 ? items - 1 : (focus + items - 1) % items;
        return false;
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return activate(focus, refusal);
    case Qt::Key_Escape:
        focus = -1;
        hover = -1;
        return false;
    default:
        return false;
    }
}

SeedMap::SeedMap(QWidget *parent) : QWidget(parent)
{
    setObjectName("designSeedMap");
    setAccessibleName("Starting shape seed map");
    setMinimumSize(240, 240);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
}

QSize SeedMap::sizeHint() const
{
    return {280, 260};
}

void SeedMap::setSeed(const VaneSet &set, const SeedState &state)
{
    model.count = set.count;
    model.state = state;
    if (model.focus >= 2 * model.count)
        model.focus = -1;
    model.hover = -1;
    labels = seedMapLabels(set);
    setAccessibleDescription(summary().valid ? summary().name : summary().why);
    setToolTip(summary().valid ? QString() : summary().why);
    update();
}

SeedState SeedMap::seed() const
{
    return model.state;
}

SeedSummary SeedMap::summary() const
{
    return summarizeSeed(model.state, model.count);
}

void SeedMap::changed(bool edit, const QString &refusal, QPoint at)
{
    if (!refusal.isEmpty())
        QToolTip::showText(mapToGlobal(at), refusal, this);
    if (edit) {
        const auto s = summary();
        setAccessibleDescription(s.valid ? s.name : s.why);
        setToolTip(s.valid ? QString() : s.why);
        if (edited)
            edited(model.state);
    }
    update();
}

void SeedMap::mousePressEvent(QMouseEvent *event)
{
    // Right-click and clicks outside an item are no-ops.
    if (event->button() != Qt::LeftButton)
        return;
    const int item = seedMapHit(seedMapLayout(size(), model.count), event->position());
    if (item < 0)
        return;
    model.focus = item;
    QString refusal;
    const bool edit = model.activate(item, &refusal);
    changed(edit, refusal, event->position().toPoint());
}

void SeedMap::mouseMoveEvent(QMouseEvent *event)
{
    const int item = seedMapHit(seedMapLayout(size(), model.count), event->position());
    if (item != model.hover) {
        model.hover = item;
        update();
    }
}

void SeedMap::leaveEvent(QEvent *)
{
    model.hover = -1;
    update();
}

void SeedMap::keyPressEvent(QKeyEvent *event)
{
    const int k = event->key();
    const bool handled = k == Qt::Key_Left || k == Qt::Key_Right || k == Qt::Key_Up || k == Qt::Key_Down || k == Qt::Key_Space
                         || k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Escape;
    if (!handled || model.count < 1) {
        QWidget::keyPressEvent(event);
        return;
    }
    QString refusal;
    const bool edit = model.key(k, &refusal);
    const auto l = seedMapLayout(size(), model.count);
    const QPointF at = model.focus >= model.count ? seedMapToggle(l, model.focus - model.count) : l.centre;
    changed(edit, refusal, at.toPoint());
}

void SeedMap::paintEvent(QPaintEvent *)
{
    const auto &tokens = Theme::tokens(Theme::current());
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), tokens.panel);
    const auto l = seedMapLayout(size(), model.count);
    const int n = model.count;
    const auto s = summary();
    QColor hover = tokens.accent;
    hover.setAlphaF(0.20);
    const QRectF outer(l.centre - QPointF(l.radius, l.radius), QSizeF(2 * l.radius, 2 * l.radius));
    const QRectF inner(l.centre - QPointF(l.hole, l.hole), QSizeF(2 * l.hole, 2 * l.hole));
    auto sector = [&](int k) {
        const double a0 = seedMapAngle(k, n) * 180 / Pi, span = 360.0 / n;
        QPainterPath path;
        path.arcMoveTo(outer, a0);
        path.arcTo(outer, a0, span);
        path.arcTo(inner, a0 + span, -span);
        path.closeSubpath();
        return path;
    };
    for (int k = 0; k < n && k < model.state.keep.size(); ++k) {
        const auto path = sector(k);
        p.fillPath(path, model.state.keep[k] ? fluidColor() : tokens.raised);
        if (model.hover == k)
            p.fillPath(path, hover);
        p.setPen(QPen(tokens.border, 1));
        p.drawPath(path);
    }
    p.setPen(QPen(vaneColor(), 2));
    for (int k = 0; k < n; ++k)
        p.drawLine(polar(l, seedMapAngle(k, n), l.hole), polar(l, seedMapAngle(k, n), l.radius));
    for (int k = 0; k < n && k < model.state.open.size(); ++k) {
        const QPointF c = seedMapToggle(l, k);
        const double a = seedMapAngle(k, n);
        const QPointF radial(std::cos(a), -std::sin(a)), across(std::sin(a), std::cos(a));
        const bool before = model.state.keep.value((k + n - 1) % n), after = model.state.keep.value(k);
        const bool both = before && after;
        if (model.hover == n + k) {
            p.setPen(Qt::NoPen);
            p.setBrush(hover);
            p.drawEllipse(c, 10, 10);
        }
        if (both && model.state.open[k]) {
            // Open: teal disc with a connection stroke across the vane.
            p.setPen(QPen(tokens.edgeConstraint, 2));
            p.drawLine(c - across * 10, c + across * 10);
            p.setBrush(tokens.edgeConstraint);
            p.setPen(QPen(tokens.border, 1));
            p.drawEllipse(c, 6, 6);
        } else if (before || after) {
            // Capped: a kept neighbour ends on this vane plane. Amber disc with a cap bar along the vane.
            p.setBrush(tokens.warning);
            p.setPen(QPen(tokens.border, 1));
            p.drawEllipse(c, 6, 6);
            p.setPen(QPen(tokens.text, 2));
            p.drawLine(c - radial * 7, c + radial * 7);
        } else {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(tokens.mutedText, 1));
            p.drawEllipse(c, 6, 6);
        }
    }
    p.setBrush(Qt::NoBrush);
    if (hasFocus() && model.focus >= 0 && model.focus < 2 * n) {
        p.setPen(QPen(tokens.accent, 2));
        if (model.focus < n)
            p.drawPath(sector(model.focus));
        else
            p.drawEllipse(seedMapToggle(l, model.focus - n), 9, 9);
    }
    p.setPen(tokens.text);
    for (int k = 0; k < n && k < labels.size(); ++k) {
        const QPointF at = polar(l, seedMapAngle(k, n), l.radius + 12);
        p.drawText(QRectF(at - QPointF(30, 8), QSizeF(60, 16)), Qt::AlignCenter, labels[k]);
    }
    // Legend: the glyphs, not colour alone, carry the meaning.
    QFont small = font();
    small.setPointSizeF(font().pointSizeF() * 0.85);
    p.setFont(small);
    const QStringList legend{"Kept sector", "Open window", "Cap"};
    const QColor swatch[] = {fluidColor(), tokens.edgeConstraint, tokens.warning};
    for (int i = 0; i < legend.size(); ++i) {
        const QRectF box(6, 6 + 13 * i, 8, 8);
        p.fillRect(box, swatch[i]);
        p.setPen(tokens.text);
        p.drawText(QPointF(18, 14 + 13 * i), legend[i]);
    }
    p.setFont(font());
    const QRectF footer(6, height() - 24, width() - 12, 24);
    if (s.valid) {
        p.setPen(tokens.text);
        p.drawText(footer, Qt::AlignLeft | Qt::AlignVCenter,
                   QString("Kept %1 of %2 sectors; %3 %4 crossed").arg(s.kept).arg(n).arg(s.crossings).arg(s.crossings == 1 ? "window" : "windows"));
    } else {
        p.setPen(tokens.error);
        // The full reason is the accessible description; the footer elides it.
        const QString why = s.why.isEmpty() ? QString("Invalid starting shape") : s.why;
        p.drawText(footer, Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(why, Qt::ElideRight, int(footer.width())));
    }
}
}

// Guided tutorials: tag placement (see placement.h).
#include "tutorial/placement.h"

#include <QStringList>

namespace Tutorial {

namespace {
QRect onSide(const QRect &t, const QSize &s, const QString &side, int gap, QPoint *anchor)
{
    const int cx = t.center().x() - s.width() / 2, cy = t.center().y() - s.height() / 2;
    if (side == "right") { *anchor = {t.right(), t.center().y()}; return {QPoint(t.right() + gap, cy), s}; }
    if (side == "left") { *anchor = {t.left(), t.center().y()}; return {QPoint(t.left() - gap - s.width(), cy), s}; }
    if (side == "below") { *anchor = {t.center().x(), t.bottom()}; return {QPoint(cx, t.bottom() + gap), s}; }
    *anchor = {t.center().x(), t.top()};
    return {QPoint(cx, t.top() - gap - s.height()), s};
}

// Slides a candidate along its side to stay in the window: a tag beside a
// tall target may move up or down, one above or below may move sideways.
QRect clampAlong(QRect r, const QRect &bounds, const QString &side)
{
    if (side == "right" || side == "left") {
        if (r.top() < bounds.top()) r.moveTop(bounds.top());
        if (r.bottom() > bounds.bottom()) r.moveBottom(bounds.bottom());
    } else {
        if (r.left() < bounds.left()) r.moveLeft(bounds.left());
        if (r.right() > bounds.right()) r.moveRight(bounds.right());
    }
    return r;
}
} // namespace

QList<TagPlacement> placeTags(const QRect &bounds, const QList<QRect> &avoid,
                              const QList<TagRequest> &requests, int gap, const QList<QRect> &prefer)
{
    QList<TagPlacement> out;
    QList<QRect> placed;
    for (const auto &req : requests) {
        TagPlacement p;
        p.marker = req.target.topLeft();
        QStringList sides = {"right", "below", "left", "above"};
        if (req.placement != "auto" && sides.contains(req.placement)) {
            sides.removeAll(req.placement);
            sides.prepend(req.placement);
        }
        for (int pass = prefer.isEmpty() ? 1 : 0; pass < 2 && p.collapsed; ++pass) {
            for (const auto &side : sides) {
                QPoint anchor;
                const QRect r = clampAlong(onSide(req.target, req.size, side, gap, &anchor), bounds, side);
                if (!bounds.contains(r)) continue;
                bool clear = true;
                for (const auto &a : avoid) clear &= !r.intersects(a);
                for (const auto &q : placed) clear &= !r.adjusted(-4, -4, 4, 4).intersects(q);
                if (pass == 0)
                    for (const auto &c : prefer) clear &= !r.intersects(c);
                if (!clear) continue;
                p.collapsed = false;
                p.rect = r;
                p.anchor = anchor;
                placed << r;
                break;
            }
        }
        // A large target such as the viewport or a dock may hold its own tag,
        // inset in its top-right corner, with no leader line.
        const QSize s = req.size;
        if (p.collapsed && req.target.width() >= 2 * s.width() && req.target.height() >= 2 * s.height()) {
            const QRect r(req.target.topRight() + QPoint(-gap - s.width(), gap), s);
            bool clear = bounds.contains(r);
            for (const auto &a : avoid) clear &= a == req.target || a.contains(req.target) || !r.intersects(a);
            for (const auto &q : placed) clear &= !r.adjusted(-4, -4, 4, 4).intersects(q);
            if (clear) {
                p.collapsed = false;
                p.rect = r;
                p.anchor = r.center();
                placed << r;
            }
        }
        out << p;
    }
    return out;
}

} // namespace Tutorial

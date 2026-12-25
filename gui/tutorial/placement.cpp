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
        auto overlaps = [](const QRect &r, const QList<QRect> &others) {
            for (const auto &o : others)
                if (r.intersects(o)) return true;
            return false;
        };
        const QSize s = req.size;
        const QRect &t = req.target;
        // Pass 0 leaves every `prefer` rectangle uncovered; pass 1 may cover one.
        // FIX-436: each pass first keeps clear of all of `avoid`, then may cover
        // what surrounds the target, such as a highlighted dock around a field.
        QList<QRect> inner = avoid;
        for (const auto &a : req.around) inner.removeAll(a);
        const int rounds = req.around.isEmpty() ? 1 : 2;
        for (int round = prefer.isEmpty() ? rounds : 0; round < 2 * rounds && p.collapsed; ++round) {
            const int pass = round / rounds;
            const QList<QRect> &blocked = round % rounds ? inner : avoid;
            auto free = [&](const QRect &r) {
                return bounds.contains(r) && !overlaps(r.adjusted(-4, -4, 4, 4), placed) && (pass || !overlaps(r, prefer));
            };
            auto place = [&](const QRect &r, const QPoint &anchor) {
                p.collapsed = false;
                p.rect = r;
                p.anchor = anchor;
                placed << r;
            };
            auto trySides = [&](int slide) {
                for (const auto &side : sides) {
                    QPoint anchor;
                    const QRect at = onSide(t, s, side, gap, &anchor);
                    const bool vertical = side == "right" || side == "left";
                    if (slide > (vertical ? s.height() : s.width())) continue;
                    for (const int by : {slide, -slide}) {
                        const QRect r = clampAlong(at.translated(vertical ? 0 : by, vertical ? by : 0), bounds, side);
                        if (!free(r) || overlaps(r, blocked)) continue;
                        place(r, anchor);
                        return;
                    }
                }
            };
            trySides(0);
            // In a row of controls the neighbour's tag can hold the clear side:
            // slide along the sides, at most the tag's own length.
            if (pass == 0)
                for (int slide = 8; p.collapsed && slide <= qMax(s.width(), s.height()); slide += 8) trySides(slide);
            // A large target such as the viewport or a dock may hold its own tag,
            // inset in its top-right corner, with no leader line. Pass 0 moves it
            // down, then left, off the target's own controls.
            if (!p.collapsed || t.width() < 2 * s.width() || t.height() < 2 * s.height()) continue;
            const QPoint corner = t.topRight() + QPoint(-gap - s.width(), gap);
            auto inset = [&](const QPoint &at) {
                const QRect r(at, s);
                if (!free(r)) return false;
                for (const auto &a : blocked)
                    if (a != t && !a.contains(t) && r.intersects(a)) return false;
                place(r, r.center());
                return true;
            };
            if (pass) { inset(corner); continue; }
            for (int x = corner.x(); p.collapsed && x >= t.left() + gap; x -= 16)
                for (int y = corner.y(); y + s.height() + gap <= t.bottom() && !inset({x, y}); y += 16) {}
        }
        out << p;
    }
    return out;
}

} // namespace Tutorial

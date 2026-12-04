// Guided tutorials, overlay coach: card placement and settle geometry (see
// coachplace.h). Mirrors place() in overlay-coach-mockup.html.
#include "tutorial/coachplace.h"

#include <QStringList>
#include <QtGlobal>

namespace Tutorial {

namespace {
// Exclusive right and bottom edges, as the mockup computes them (x + w).
int xEnd(const QRect &r) { return r.left() + r.width(); }
int yEnd(const QRect &r) { return r.top() + r.height(); }

int clampInto(int v, int lo, int hi) { return hi < lo ? lo : qBound(lo, v, hi); }

QRect candidate(const CardRequest &q, const QString &side)
{
    const QRect &t = q.target, &b = q.bounds;
    const int cw = q.card.width(), ch = q.card.height();
    const int cy = clampInto(t.top() + t.height() / 2 - ch / 2, b.top(), yEnd(b) - ch);
    const int cx = clampInto(t.left() + t.width() / 2 - cw / 2, b.left(), xEnd(b) - cw);
    if (side == "right") return QRect(xEnd(t) + q.gap, cy, cw, ch);
    if (side == "left") return QRect(t.left() - q.gap - cw, cy, cw, ch);
    if (side == "below") return QRect(cx, yEnd(t) + q.gap, cw, ch);
    return QRect(cx, t.top() - q.gap - ch, cw, ch);   // above
}

bool fits(const CardRequest &q, const QRect &r)
{
    const QRect grown = q.target.adjusted(-q.pad, -q.pad, q.pad, q.pad);
    return q.bounds.contains(r) && !r.intersects(grown);
}
} // namespace

CardPlacement placeCard(const CardRequest &q)
{
    CardPlacement out;
    const QRect &b = q.bounds;
    const int cw = q.card.width(), ch = q.card.height();
    if (q.target.isNull()) {
        out.rect = QRect(b.left() + (b.width() - cw) / 2, b.top() + (b.height() - ch) / 2, cw, ch);
        out.side = "centre";
        return out;
    }
    if (q.placement == "inside-tr") {
        const QRect r(xEnd(q.target) - cw - 12, q.target.top() + 12, cw, ch);
        if (b.contains(r) && q.target.contains(r)) {
            out.rect = r;
            out.side = "inside-tr";
            return out;
        }
    }
    QStringList sides = {"right", "below", "left", "above"};
    if (sides.contains(q.placement)) {
        sides.removeAll(q.placement);
        sides.prepend(q.placement);
    }
    for (const auto &side : sides) {
        const QRect r = candidate(q, side);
        if (!fits(q, r)) continue;
        out.rect = r;
        out.side = side;
        return out;
    }
    // Nothing fits: the lower right corner, and the ring stays visible.
    out.rect = QRect(clampInto(xEnd(b) - cw - 12, b.left(), xEnd(b)), clampInto(yEnd(b) - ch - 12, b.top(), yEnd(b)), cw, ch);
    out.side = "corner";
    out.overlaps = true;
    return out;
}

bool keepPlacement(const QRect &prevTarget, const QSize &prevCard, const QRect &target, const QSize &card, int hysteresis)
{
    if (prevTarget.isNull() != target.isNull()) return false;
    return qAbs(prevTarget.left() - target.left()) < hysteresis && qAbs(prevTarget.top() - target.top()) < hysteresis
           && qAbs(prevCard.height() - card.height()) < hysteresis;
}

void SettleTracker::reset(qint64 nowMs)
{
    start_ = nowMs;
    last_ = QRect();
    seen_ = false;
    settled_ = false;
}

bool SettleTracker::feed(const QRect &r, qint64 nowMs)
{
    if (settled_) return true;
    if (seen_ && r == last_) settled_ = true;
    last_ = r;
    seen_ = true;
    if (nowMs - start_ >= LimitMs) settled_ = true;
    return settled_;
}

QPoint edgeMarker(const QRect &bounds, const QRect &target, QString *side)
{
    const QPoint c = target.center();
    // How far the target lies outside each edge (0 when it does not).
    const int left = qMax(0, bounds.left() - target.right()), right = qMax(0, target.left() - bounds.right());
    const int above = qMax(0, bounds.top() - target.bottom()), below = qMax(0, target.top() - bounds.bottom());
    QPoint p(qBound(bounds.left(), c.x(), bounds.right()), qBound(bounds.top(), c.y(), bounds.bottom()));
    QString s;
    const int horizontal = qMax(left, right), vertical = qMax(above, below);
    if (horizontal == 0 && vertical == 0) {
        if (side) side->clear();
        return c;
    }
    if (horizontal >= vertical) {
        s = left > 0 ? "left" : "right";
        p.setX(left > 0 ? bounds.left() : bounds.right());
    } else {
        s = above > 0 ? "above" : "below";
        p.setY(above > 0 ? bounds.top() : bounds.bottom());
    }
    if (side) *side = s;
    return p;
}

} // namespace Tutorial

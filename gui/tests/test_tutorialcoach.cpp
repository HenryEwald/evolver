// Guided tutorials, overlay coach (overlay-coach-plan.md, D-251): card
// placement, hysteresis, the settle check and edge markers.
#include "unit.h"
#include "tutorial/coachplace.h"

using namespace Tutorial;

UNIT_SUITE(tutorialCoachPlace)
{
    const QRect bounds = QRect(0, 0, 1280, 760).adjusted(12, 12, -12, -12);
    const QSize card(360, 220);
    auto request = [&](const QRect &target, const QString &placement = "auto") {
        CardRequest q;
        q.bounds = bounds;
        q.target = target;
        q.card = card;
        q.placement = placement;
        return q;
    };
    auto clear = [&](const CardPlacement &p, const QRect &t) {
        return bounds.contains(p.rect) && !p.rect.intersects(t.adjusted(-6, -6, 6, 6));
    };

    // Each side, in the order right, below, left, above.
    const QRect button(300, 300, 80, 30);
    auto p = placeCard(request(button));
    u.check(p.side == "right" && p.rect.left() == button.left() + button.width() + 18 && clear(p, button) && !p.overlaps,
            "auto puts the card to the right of its target, 18 px away");
    u.check(p.rect.center().y() == button.center().y() || qAbs(p.rect.center().y() - button.center().y()) <= 1,
            "a side card is centred on its target");
    const QRect nearRight(1000, 300, 80, 30);
    p = placeCard(request(nearRight));
    u.check(p.side == "below" && p.rect.top() == nearRight.top() + nearRight.height() + 18 && clear(p, nearRight),
            "no room on the right: below");
    const QRect bottomRight(1000, 600, 80, 30);
    p = placeCard(request(bottomRight));
    u.check(p.side == "left" && p.rect.right() < bottomRight.left() - 6 && clear(p, bottomRight), "no room right or below: left");
    // A full-width strip along the bottom leaves only above.
    const QRect strip(12, 660, 1256, 60);
    p = placeCard(request(strip));
    u.check(p.side == "above" && p.rect.bottom() < strip.top() - 6 && clear(p, strip), "a bottom strip: above");
    // An authored side is tried first.
    p = placeCard(request(button, "below"));
    u.check(p.side == "below" && clear(p, button), "an authored side wins when it fits");
    p = placeCard(request(nearRight, "right"));
    u.check(p.side == "below", "an authored side that does not fit falls back to the auto order");

    // Clamping: a target near the top edge gets a right card pushed down into the bounds.
    const QRect top(300, 14, 80, 20);
    p = placeCard(request(top));
    u.check(p.side == "right" && p.rect.top() == bounds.top() && bounds.contains(p.rect), "a side card is clamped into the bounds");
    const QRect leftEdge(14, 300, 20, 30);
    p = placeCard(request(leftEdge, "below"));
    u.check(p.side == "below" && p.rect.left() == bounds.left(), "a below card is clamped horizontally");

    // Corner fallback: a target covering nearly the whole window.
    const QRect huge(20, 20, 1240, 720);
    p = placeCard(request(huge));
    u.check(p.overlaps && p.side == "corner" && bounds.contains(p.rect)
                && p.rect.right() == bounds.left() + bounds.width() - 12 - 1
                && p.rect.bottom() == bounds.top() + bounds.height() - 12 - 1,
            "no side fits: the lower right corner, overlaps reported");

    // Centring when there is no target.
    p = placeCard(request(QRect()));
    u.check(p.side == "centre" && qAbs(p.rect.center().x() - bounds.center().x()) <= 1
                && qAbs(p.rect.center().y() - bounds.center().y()) <= 1 && !p.overlaps,
            "a step with no target centres the card");

    // inside-tr: inside the target's top right corner, 12 px in.
    const QRect viewport(200, 100, 900, 600);
    p = placeCard(request(viewport, "inside-tr"));
    u.check(p.side == "inside-tr" && p.rect.right() == viewport.left() + viewport.width() - 12 - 1
                && p.rect.top() == viewport.top() + 12 && viewport.contains(p.rect),
            "inside-tr sits 12 px inside the target's top right corner");
    p = placeCard(request(button, "inside-tr"));
    u.check(p.side != "inside-tr" && clear(p, button), "inside-tr on a target smaller than the card uses the auto order");

    // Hysteresis.
    u.check(keepPlacement(button, card, button.translated(3, -2), card), "a target that moved 3 px keeps the placement");
    u.check(!keepPlacement(button, card, button.translated(4, 0), card), "a target that moved 4 px is placed again");
    u.check(!keepPlacement(button, card, button.translated(0, 40), card), "a target that moved 40 px is placed again");
    u.check(keepPlacement(button, card, button, QSize(360, 223)), "a card 3 px taller keeps the placement");
    u.check(!keepPlacement(button, card, button, QSize(360, 260)), "a card 40 px taller is placed again");
    u.check(!keepPlacement(QRect(), card, button, card), "a target that appeared is placed");

    // Settle check.
    SettleTracker s;
    s.reset(1000);
    u.check(!s.feed(QRect(10, 10, 50, 20), 1016), "the first frame does not settle");
    u.check(!s.feed(QRect(30, 10, 50, 20), 1032), "a moved rectangle does not settle");
    u.check(s.feed(QRect(30, 10, 50, 20), 1048) && s.settled() && s.last() == QRect(30, 10, 50, 20),
            "two equal frames settle");
    s.reset(2000);
    int frame = 0;
    bool early = false;
    for (qint64 t = 2016; t < 2300; t += 16) early |= s.feed(QRect(frame++, 0, 50, 20), t);
    u.check(!early, "a rectangle that keeps moving does not settle before 300 ms");
    u.check(s.feed(QRect(frame, 0, 50, 20), 2300), "it settles at 300 ms");
    s.reset(3000);
    u.check(!s.settled(), "reset clears the settled state");

    // Edge markers.
    const QRect view(0, 0, 1000, 700);
    QString side;
    QPoint m = edgeMarker(view, QRect(-200, 300, 50, 20), &side);
    u.check(side == "left" && m.x() == view.left() && m.y() == QRect(-200, 300, 50, 20).center().y(), "a target off the left edge: marker on the left edge");
    m = edgeMarker(view, QRect(1200, 300, 50, 20), &side);
    u.check(side == "right" && m.x() == view.right() && m.y() == QRect(1200, 300, 50, 20).center().y(), "off the right edge");
    m = edgeMarker(view, QRect(400, -100, 50, 20), &side);
    u.check(side == "above" && m.y() == view.top() && m.x() == QRect(400, -100, 50, 20).center().x(), "off the top edge");
    m = edgeMarker(view, QRect(400, 900, 50, 20), &side);
    u.check(side == "below" && m.y() == view.bottom() && m.x() == QRect(400, 900, 50, 20).center().x(), "off the bottom edge");
    m = edgeMarker(view, QRect(1100, 1300, 50, 20), &side);
    u.check(side == "below" && m.x() == view.right() && m.y() == view.bottom(),
            "off a corner: the farther axis decides and the point is clamped");
    m = edgeMarker(view, QRect(400, 300, 50, 20), &side);
    u.check(side.isEmpty() && m == QRect(400, 300, 50, 20).center(), "a visible target has no edge side");
}

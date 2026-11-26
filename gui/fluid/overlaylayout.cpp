// gui/fluid/overlaylayout.cpp
#include "overlaylayout.h"
#include <QVector>

namespace Fluid {
namespace {
int endX(const QRect &r) { return r.x() + r.width(); }
bool spans(const QRect &r, int left, int right) { return !r.isEmpty() && r.x() < right && endX(r) > left; }
int centred(int width, int laneLeft, int laneRight, int centre)
{
    return qBound(laneLeft, centre - width / 2, qMax(laneLeft, laneRight - width));
}
}

OverlayPlacement placeOverlays(const OverlayRequest &r)
{
    OverlayPlacement p;
    const int W = r.centre.width(), H = r.centre.height();
    const int M = OverlayMargin, G = OverlayGap;
    const int floor = qMax(0, H - r.historyReserve - M);

    // Left lane: Section tray at the bottom, the sketch status chip above it.
    int leftTop = floor, leftEnd = 0;
    if (!r.section.isEmpty()) {
        p.section = QRect(M, qMax(0, floor - r.section.height()), r.section.width(), r.section.height());
        leftTop = p.section.y() - G;
        leftEnd = endX(p.section);
    }
    if (!r.status.isEmpty()) {
        const int base = r.section.isEmpty() ? floor : leftTop;
        p.status = QRect(M, qMax(0, base - r.status.height()), r.status.width(), r.status.height());
        leftTop = p.status.y() - G;
        leftEnd = qMax(leftEnd, endX(p.status));
    }

    // Centre lane: HUD at the bottom, hint above it.
    int laneLeft = leftEnd > 0 ? leftEnd + G : M;
    const int laneRight = W - M;
    int base = floor;
    if (!r.hud.isEmpty() && r.hud.width() > laneRight - laneLeft && leftEnd > 0) {
        p.hudLifted = true;
        laneLeft = M;
        base = leftTop;
    }
    const int lane = qMax(0, laneRight - laneLeft);
    int rowTop = base;
    if (!r.hud.isEmpty()) {
        p.hudCompact = r.hud.width() > lane;
        const int w = qMin(r.hud.width(), lane);
        p.hud = QRect(centred(w, laneLeft, laneRight, W / 2), qMax(0, base - r.hud.height()), w, r.hud.height());
        rowTop = p.hud.y() - G;
    }
    if (!r.hint.isEmpty()) {
        const int w = qMin(r.hint.width(), lane);
        p.hint = QRect(centred(w, laneLeft, laneRight, W / 2), qMax(0, rowTop - r.hint.height()), w, r.hint.height());
        rowTop=p.hint.y()-G;
    }

    if(!r.field.isEmpty()) {
        const int w=qMin(r.field.width(),lane);
        p.field=QRect(centred(w,laneLeft,laneRight,W/2),qMax(0,rowTop-r.field.height()),w,r.field.height());
    }
    const QRect bottomRow[] = {p.hud, p.hint, p.section, p.status, p.field};
    auto limitFor = [&](int left, int right) {
        int limit = floor;
        for (const QRect &below : bottomRow)
            if (spans(below, left, right))
                limit = qMin(limit, below.y() - G);
        return limit;
    };

    if (!r.palette.isEmpty()) {
        const int x = qMax(0, W - M - r.palette.width());
        const int y = M + r.cubeReserve;
        p.palette = QRect(x, y, r.palette.width(), qBound(0, limitFor(x, x + r.palette.width()) - y, r.palette.height()));
    }
    if (!r.browser.isEmpty()) {
        const int x = BrowserInset, y = BrowserInset;
        int w = r.browser.width();
        if (!p.palette.isEmpty())
            w = qMin(w, qMax(0, p.palette.x() - G - x));
        p.browserRoom = qMax(0, limitFor(x, x + w) - y);
        p.browser = QRect(x, y, w, qMin(p.browserRoom, r.browser.height()));
        // QA-024: in a short viewport the full HUD can leave the Browser less
        // than its header; the compact HUD then frees the Browser column.
        if (p.browserRoom < r.browserMinimumHeight && spans(p.hud, x, x + w))
            p.hudCompact = true;
    }

    int bottom = floor;
    for (const QRect &rect : bottomRow)
        if (!rect.isEmpty())
            bottom = qMin(bottom, rect.y());
    // QA-024: the start card shows whole or not at all.
    const bool cardFits = !r.startCard.isEmpty() && bottom - G >= r.startCardMinimumHeight;

    // QA-009: the start card shows only for an empty design; narrow the
    // Browser rather than squeeze the card's buttons below their labels.
    if (cardFits && !p.browser.isEmpty() && r.startCardMinimum > 0) {
        const int need = qMin(r.startCardMinimum, r.startCard.width());
        const int right = p.palette.isEmpty() ? W : p.palette.x() - G;
        const int room = right - (endX(p.browser) + G);
        if (room < need)
            p.browser.setWidth(qMax(qMin(p.browser.width(), BrowserMinimum), p.browser.width() - (need - room)));
    }

    p.fitInsets = QMargins(p.browser.isEmpty() ? 0 : endX(p.browser) + G, 0,
                           p.palette.isEmpty() ? 0 : W - p.palette.x() + G, qMax(0, H - bottom + G));
    if(cardFits) {
        const QRect clear=QRect(QPoint(),r.centre).marginsRemoved(p.fitInsets);
        const auto size=r.startCard.boundedTo(clear.size());
        p.startCard=QRect(QPoint(clear.x()+(clear.width()-size.width())/2,
                                clear.y()+(clear.height()-size.height())/2),size);
    }
    return p;
}

bool overlaysCollide(const OverlayPlacement &p)
{
    const QVector<QRect> rects = {p.browser, p.hud, p.section, p.palette, p.hint, p.status, p.field, p.startCard};
    for (int i = 0; i < rects.size(); ++i)
        for (int j = i + 1; j < rects.size(); ++j)
            if (!rects[i].isEmpty() && !rects[j].isEmpty() && rects[i].intersects(rects[j]))
                return true;
    return false;
}
}

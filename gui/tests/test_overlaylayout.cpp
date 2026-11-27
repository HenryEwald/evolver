// gui/tests/test_overlaylayout.cpp
#include "unit.h"
#include "fluid/overlaylayout.h"

UNIT_SUITE(overlayPlacement)
{
    using namespace Fluid;
    // viewportCentre sizes measured at 1000x768, 1280x800 and 1600x960 with the
    // Properties dock open (Task 16 records the real values in VF3.txt).
    const QSize centres[] = {QSize(624, 560), QSize(904, 606), QSize(1184, 760)};
    for (const QSize &centre : centres) {
        const QString at = QString("%1x%2").arg(centre.width()).arg(centre.height());
        OverlayRequest r;
        r.centre = centre;
        r.historyReserve = 66;
        r.cubeReserve = 120;
        r.browser = QSize(260, 640);
        r.hud = QSize(580, 44);
        r.section = QSize(430, 140);
        auto p = placeOverlays(r);
        u.check(!overlaysCollide(p), at + " browser, HUD and Section do not collide");
        u.check(p.hud.bottom() < centre.height() - r.historyReserve, at + " HUD stays above the history strip");
        u.check(p.section.x() == OverlayMargin, at + " Section keeps the left lane");
        u.check(!p.hud.isEmpty(), at + " HUD stays visible");

        r.section = QSize();
        r.palette = QSize(340, 720);
        r.hint = QSize(700, 36);
        r.status = QSize(230, 36);
        p = placeOverlays(r);
        u.check(!overlaysCollide(p), at + " sketch overlays do not collide");
        u.check(p.hint.bottom() < p.hud.top(), at + " hint sits above the HUD");
        u.check(p.palette.y() == OverlayMargin + r.cubeReserve, at + " palette starts below the view cube");
        u.check(p.fitInsets.left() > 0 && p.fitInsets.right() > 0 && p.fitInsets.bottom() > 0, at + " Fit avoids covered edges");
    }
    OverlayRequest fields;fields.centre={904,606};fields.historyReserve=66;fields.browser={260,640};fields.hud={580,44};fields.field={300,126};
    const auto field=placeOverlays(fields);
    u.check(!overlaysCollide(field)&&field.field.bottom()<field.hud.top(),"field overlay shares collision-free HUD lane");
    OverlayRequest wide;
    wide.centre = QSize(1600, 800);
    wide.historyReserve = 66;
    wide.hud = QSize(580, 44);
    wide.section = QSize(430, 140);
    const auto w = placeOverlays(wide);
    u.check(!w.hudLifted && w.hud.x() >= w.section.x() + w.section.width(), "wide view keeps the HUD beside Section");
    OverlayRequest narrow = wide;
    narrow.centre = QSize(904, 606);
    const auto n = placeOverlays(narrow);
    u.check(n.hudLifted && n.hud.bottom() < n.section.top(), "narrow view lifts the HUD above Section");
    OverlayRequest tiny = narrow;
    tiny.centre = QSize(420, 500);
    u.check(placeOverlays(tiny).hudCompact, "too narrow for the HUD selects the compact HUD");
    u.check(placeOverlays(OverlayRequest{}).browser.isEmpty(), "empty request places nothing");
    // QA-009: 1024x640 at QT_SCALE_FACTOR 1.5 leaves a small centre; the start
    // card keeps room for its button labels and the Browser narrows instead.
    OverlayRequest start;
    start.centre = QSize(392, 330);
    start.historyReserve = 52;
    start.browser = QSize(260, 640);
    start.hud = QSize(31, 36);
    start.startCard = QSize(360, 240);
    start.startCardMinimum = 190;
    const auto s = placeOverlays(start);
    u.check(s.startCard.width() >= 190, QString("start card keeps its minimum width (%1)").arg(s.startCard.width()));
    u.check(!overlaysCollide(s), "start card and narrowed Browser do not collide");
    u.check(s.browser.width() >= BrowserMinimum && s.browser.width() < 260, QString("Browser narrows to make room (%1)").arg(s.browser.width()));
    start.centre = QSize(1184, 760);
    const auto roomy = placeOverlays(start);
    u.check(roomy.browser.width() == 260 && roomy.startCard.width() == 360, "a wide view leaves the Browser and the card at full size");
    // QA-024: Design with the Console dock at 911x512 leaves a 575x150 centre.
    // The card hides rather than squeeze below its minimum height, and the
    // full HUD, which would leave the Browser less than its header, goes compact.
    OverlayRequest shortView;
    shortView.centre = QSize(575, 150);
    shortView.historyReserve = 52;
    shortView.browser = QSize(227, 120);
    shortView.browserMinimumHeight = 55;
    shortView.hud = QSize(439, 39);
    shortView.startCard = QSize(360, 264);
    shortView.startCardMinimum = 190;
    shortView.startCardMinimumHeight = 264;
    const auto cramped = placeOverlays(shortView);
    u.check(cramped.startCard.isEmpty(), "a centre shorter than the start card hides it");
    u.check(cramped.hudCompact, QString("a HUD that leaves the Browser %1 px goes compact").arg(cramped.browserRoom));
    shortView.hud = QSize(31, 36);
    const auto compact = placeOverlays(shortView);
    u.check(!compact.hudCompact && compact.browserRoom >= 55 && compact.browser.height() == qMin(120, compact.browserRoom) && !overlaysCollide(compact),
            QString("the compact HUD frees the Browser column (%1 px)").arg(compact.browserRoom));
    shortView.centre = QSize(575, 600);
    const auto tall = placeOverlays(shortView);
    u.check(tall.startCard.height() == 264 && tall.browser.width() >= BrowserMinimum, "a tall centre shows the whole start card");
}

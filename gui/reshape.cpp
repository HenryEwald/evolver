// D-316: see reshape.h.
#include "reshape.h"
#include "entrance.h"
#include "motion.h"
#include "viewport.h"
#include <QDockWidget>
#include <QMainWindow>
#include <QMenuBar>
#include <QPainter>
#include <QStackedWidget>
#include <QStatusBar>
#include <algorithm>

namespace Reshape {
namespace {
// A floating card that only one page has rises by the one travel distance.
constexpr double FloatRise = Motion::SlideDistance;

// Tabified docks wait outside the window, still "visible".
bool shown(const QWidget *w)
{
    return w && w->isVisible() && !w->isWindow() && !w->size().isEmpty() &&
           w->window()->rect().intersects(QRect(w->mapTo(w->window(), QPoint()), w->size()));
}

QPixmap pictureOf(QWidget *w)
{
    QPixmap drawn = w->grab();
    const QRegion mask = w->mask();
    if (mask.isEmpty()) return drawn;
    QPixmap cut(drawn.size());
    cut.setDevicePixelRatio(drawn.devicePixelRatio());
    cut.fill(Qt::transparent);
    QPainter p(&cut);
    p.setClipRegion(mask);
    p.drawPixmap(0, 0, drawn);
    return cut;
}

QString keyOf(const QWidget *w)
{
    return w->objectName().isEmpty() ? QString::number(quintptr(w), 16) : w->objectName();
}

void drawFrom(QPainter &p, const Shot &shot, const Part &part, QPointF at)
{
    if (!part.picture.isNull()) { p.drawPixmap(at, part.picture); return; }
    const double dpr = shot.whole.devicePixelRatio();
    p.drawPixmap(QRectF(at, part.area.size()), shot.whole, QRectF(part.area.topLeft() * dpr, part.area.size() * dpr));
}

// Where the part's picture goes while the part covers `now`.
QPointF hold(const Part &part, const QRectF &now, bool alone)
{
    switch (part.edge) {
    case Edge::Left: return alone ? QPointF(now.right() - part.area.width(), now.top()) : now.topLeft();
    case Edge::Top: return alone ? QPointF(now.left(), now.bottom() - part.area.height()) : now.topLeft();
    case Edge::View: return now.center() - QPointF(part.area.width() / 2, part.area.height() / 2);
    default: return now.topLeft();
    }
}

const Part *find(const Shot &shot, const QString &key)
{
    for (const auto &part : shot.parts) if (part.key == key) return &part;
    return nullptr;
}

// An exact cross-dissolve: what both pictures share keeps its full strength.
void drawFloat(QPainter &p, const Part *from, const Part *to, double m, double mix)
{
    const QRectF now = between(from, to, m);
    if (!from || !to) {
        const auto &only = from ? *from : *to;
        const double there = from ? 1 - m : m;
        p.setOpacity(from ? 1 - Motion::easeOutCubic(Entrance::span(mix, 0, .6)) : Motion::easeOutCubic(Entrance::span(mix, .3, 1)));
        p.drawPixmap(only.area.topLeft() + QPointF(0, FloatRise * (1 - there)), only.picture);
        p.setOpacity(1);
        return;
    }
    const double dpr = to->picture.devicePixelRatio();
    const QSizeF size = from->area.size().expandedTo(to->area.size());
    QPixmap layer((size * dpr).toSize());
    layer.setDevicePixelRatio(dpr);
    layer.fill(Qt::transparent);
    {
        QPainter blend(&layer);
        blend.setOpacity(1 - mix);
        blend.drawPixmap(0, 0, from->picture);
        blend.setCompositionMode(QPainter::CompositionMode_Plus);
        blend.setOpacity(mix);
        blend.drawPixmap(0, 0, to->picture);
    }
    p.drawPixmap(now.topLeft(), layer);
}
} // namespace

Shot take(QMainWindow *window, const QRect &region, bool blended)
{
    Shot shot;
    shot.whole = window->grab(region);
    if (blended) return shot;
    const auto within = [&](const QWidget *w) { return QRectF(QRect(w->mapTo(window, QPoint()) - region.topLeft(), w->size())); };
    const auto centre = window->findChild<QStackedWidget *>("centreStack");
    QWidget *page = centre ? centre->currentWidget() : nullptr;
    if (!shown(page)) return shot;
    const QRectF middle = within(centre);
    Part sides[] = {{"left", Edge::Left, {}, {}}, {"right", Edge::Right, {}, {}}, {"bottom", Edge::Bottom, {}, {}}, {"top", Edge::Top, {}, {}}};
    auto &left = sides[0], &right = sides[1], &bottom = sides[2], &top = sides[3];
    QVector<Part> floats;
    const auto sort = [&](QWidget *w) {
        if (!shown(w) || w == window->centralWidget() || w == window->menuWidget() || w == centre || qobject_cast<QStatusBar *>(w) ||
            w->objectName() == "motionCrossfade" || w->objectName() == "curtainSheet") return;
        const QRectF r = within(w);
        if (r.bottom() <= middle.top() + 1) top.area |= r;
        else if (r.top() >= middle.bottom() - 1) bottom.area |= r;
        else if (r.right() <= middle.left() + 1) left.area |= r;
        else if (r.left() >= middle.right() - 1) right.area |= r;
        else floats.append({keyOf(w), Edge::Float, r, pictureOf(w)});
    };
    for (auto w : window->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) sort(w);
    if (centre->parentWidget() != window)
        for (auto w : centre->parentWidget()->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) sort(w);

    QPainter p(&shot.whole);
    QVector<Part> inside;   // the cards over the view
    for (auto gl : window->findChildren<QOpenGLWidget *>()) {
        if (!shown(gl) || !gl->isValid()) continue;
        const QRectF area = within(gl);
        const auto view = dynamic_cast<Viewport *>(gl);
        const bool middleView = view && gl->parentWidget() == page;
        if (middleView) {
            QRectF at;
            const auto cube = view->cubePicture(&at);
            shot.parts.append({"stage", Edge::View, area, QPixmap::fromImage(cube.isNull() ? view->grabFramebuffer() : view->sceneWithoutCube())});
            if (!cube.isNull()) inside.append({"cube", Edge::Float, at.translated(area.topLeft()), cube});
        }
        // Last, so the view keeps its complete picture: a window grab leaves
        // out what is painted over the scene, and that would stay on screen.
        p.drawImage(area, gl->grabFramebuffer());
        const auto over = [&](QWidget *w) {
            if (!shown(w)) return;
            const auto picture = pictureOf(w);
            p.drawPixmap(within(w).topLeft(), picture);
            if (middleView) inside.append({keyOf(w), Edge::Float, within(w), picture});
        };
        for (auto w : gl->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) over(w);
        if (middleView)
            for (auto w : page->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) if (w != gl) over(w);
    }
    for (const auto &f : floats) p.drawPixmap(f.area.topLeft(), f.picture);
    p.end();

    if (shot.parts.isEmpty()) {
        // The Editor: its panels are splitter panes inside the page.
        const auto pane = [&](const char *name, const char *key, Edge edge) {
            if (auto w = page->findChild<QWidget *>(name); shown(w)) shot.parts.append(Part{key, edge, within(w), QPixmap()});
        };
        pane("ideEditors", "stage", Edge::Text);
        pane("ideMinimap", "minimap", Edge::Right);
        pane("ideSplitHost", "split", Edge::Right);
        pane("ideBottom", "bottom", Edge::Bottom);
        pane("ideSide", "left", Edge::Left);
        pane("ideRight", "right", Edge::Right);
    }
    // A panel reaches up to the view, so its splitter travels with it.
    if (!left.area.isNull()) left.area.setRight(qMax(left.area.right(), middle.left()));
    if (!right.area.isNull()) right.area.setLeft(qMin(right.area.left(), middle.right()));
    if (!bottom.area.isNull()) bottom.area.setTop(qMin(bottom.area.top(), middle.bottom()));
    if (!top.area.isNull()) top.area.setBottom(qMax(top.area.bottom(), middle.top()));
    for (const auto &side : sides)
        if (!side.area.isNull() && !find(shot, side.key)) shot.parts.append(side);
    shot.parts += inside;
    shot.parts += floats;
    return shot;
}

void paint(QPainter &p, const Shot &before, const Shot &after, double t, bool movement)
{
    if (t <= 0 || after.whole.isNull()) { p.drawPixmap(0, 0, before.whole); return; }
    if (t >= 1) { p.drawPixmap(0, 0, after.whole); return; }
    const bool parts = movement && !before.parts.isEmpty() && !after.parts.isEmpty();
    const double m = Motion::easeInOutCubic(t);
    const double mix = parts ? Motion::easeInOutCubic(Entrance::span(t, 0, .85)) : movement ? Motion::easeOutCubic(t) : t;
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawPixmap(0, 0, before.whole);
    p.setOpacity(mix);
    p.drawPixmap(0, 0, after.whole);
    p.setOpacity(1);
    if (!parts) return;
    // The view first, then the panels beside it, then the ribbon over both.
    QVector<QPair<const Part *, const Part *>> order;
    for (const auto &part : before.parts) order.append(qMakePair(&part, find(after, part.key)));
    for (const auto &part : after.parts) if (!find(before, part.key)) order.append(qMakePair(static_cast<const Part *>(nullptr), &part));
    const auto depth = [](const QPair<const Part *, const Part *> &pair) {
        switch ((pair.second ? pair.second : pair.first)->edge) {
        case Edge::View: case Edge::Text: return 0;
        case Edge::Float: return 1;
        case Edge::Left: case Edge::Right: return 2;
        case Edge::Bottom: return 3;
        default: return 4;
        }
    };
    std::stable_sort(order.begin(), order.end(), [&](const auto &a, const auto &b) { return depth(a) < depth(b); });
    for (const auto &[from, to] : order) {
        if ((to ? to : from)->edge == Edge::Float) { drawFloat(p, from, to, m, mix); continue; }
        const QRectF now = between(from, to, m);
        if (now.width() < .5 || now.height() < .5) continue;
        p.save();
        p.setClipRect(now);
        if (to) drawFrom(p, after, *to, hold(*to, now, !from));
        if (from) {
            if (to) p.setOpacity(1 - mix);
            drawFrom(p, before, *from, hold(*from, now, !to));
        }
        p.restore();
    }
}
} // namespace Reshape

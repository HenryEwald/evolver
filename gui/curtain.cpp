// D-313: see curtain.h.
#include "curtain.h"
#include "motion.h"
#include "theme.h"
#include <QCoreApplication>
#include <QDockWidget>
#include <QEvent>
#include <QLinearGradient>
#include <QMainWindow>
#include <QOpenGLWidget>
#include <QPainter>
#include <QTabBar>
#include <QTimer>

namespace {
// A picture over the window. Input goes to the real widgets below it.
class Sheet : public QWidget {
public:
    Sheet(QWidget *parent, std::function<void(QPainter &)> draw) : QWidget(parent), draw(std::move(draw))
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
        setObjectName("curtainSheet");
    }
protected:
    void paintEvent(QPaintEvent *) override { QPainter p(this); draw(p); }
private:
    std::function<void(QPainter &)> draw;
};

QList<QPointer<Curtain>> &open()
{
    static QList<QPointer<Curtain>> list;
    return list;
}
}

Curtain *Curtain::over(const QWidget *window)
{
    for (const auto &c : open()) if (c && c->window == window) return c;
    return nullptr;
}

QRect Curtain::inWindow(const QWidget *w) const { return QRect(w->mapTo(window, QPoint(0, 0)), w->size()); }

Curtain::Curtain(QMainWindow *w, QWidget *view, Style s) : QObject(w), window(w), stage(view), style(s), timer(new QTimer(this))
{
    reduced = Motion::mode() != Motion::Mode::Full;
    for (auto dock : window->findChildren<QDockWidget *>(QString(), Qt::FindDirectChildrenOnly))
        if (!dock->isFloating() && !dock->visibleRegion().isEmpty()) shownBefore.insert(dock);
    for (auto bar : window->findChildren<QTabBar *>(QString(), Qt::FindDirectChildrenOnly))
        if (!bar->visibleRegion().isEmpty()) shownBefore.insert(bar);
    // The picture includes a curtain that is still moving, so a second change
    // continues from what is on screen.
    before = window->grab();
    if (auto gl = qobject_cast<QOpenGLWidget *>(stage.data()); gl && style == Style::Panel && gl->isValid()) {
        // grab() leaves out what the view paints over its scene (the cube).
        QPainter p(&before);
        p.translate(inWindow(gl).topLeft());
        p.drawImage(QRectF(gl->rect()), gl->grabFramebuffer());
        for (auto child : gl->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
            if (child->isVisible()) child->render(&p, child->pos(), QRegion(), QWidget::DrawChildren);
    }
    if (auto previous = over(window)) previous->lift();
    open().append(this);
    window->installEventFilter(this);
    // A dock that is shown or raised would come in front of the picture.
    for (auto child : window->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) child->installEventFilter(this);
    timer->setTimerType(Qt::PreciseTimer);
    timer->setInterval(8);
    connect(timer, &QTimer::timeout, this, [this] { tick(); });
    time.start();
}

Curtain::~Curtain()
{
    open().removeAll(this);
    delete frame.data();
    delete shade.data();
}

void Curtain::riseWhen(std::function<bool()> when, std::function<void()> then)
{
    ready = std::move(when);
    risen = std::move(then);
    waiting = true;
    frame = new Sheet(window, [this](QPainter &p) { p.drawPixmap(0, 0, before); });
    frame->setAttribute(Qt::WA_OpaquePaintEvent);
    frame->setGeometry(window->rect());
    frame->show();
    frame->raise();
    timer->start();
}

void Curtain::keepOnTop()
{
    if (frame) frame->raise();
    if (shade) shade->raise();
}

bool Curtain::onTop() const
{
    QWidget *last = nullptr;
    for (auto child : window->children())
        if (auto w = qobject_cast<QWidget *>(child); w && !w->isWindow() && w->isVisible()) last = w;
    return !frame || last == (shade ? shade : frame);
}

void Curtain::release()
{
    if (!risen) return;
    const auto then = std::move(risen);
    risen = nullptr;
    then();
}

void Curtain::rise()
{
    waiting = false;
    delete frame.data();
    if (!stage || !stage->isVisible()) { lift(); return; }
    // Lay the window out once, then take its picture. No frame is presented
    // between these lines, so the real window never shows through.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
    after = window->grab();
    stageArea = inWindow(stage);
    QVector<QWidget *> bars;
    for (auto bar : window->findChildren<QTabBar *>(QString(), Qt::FindDirectChildrenOnly))
        if (!bar->visibleRegion().isEmpty() && !shownBefore.contains(bar)) bars.append(bar);
    for (auto dock : window->findChildren<QDockWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (dock->isFloating() || dock->visibleRegion().isEmpty() || shownBefore.contains(dock)) continue;
        Piece piece;
        piece.area = inWindow(dock);
        for (auto bar : bars) {
            const QRect r = inWindow(bar);
            if (r.left() >= piece.area.left() - 4 && r.right() <= piece.area.right() + 4) piece.area |= r;
        }
        // Up to the view itself, so the splitter travels with its panel.
        const double start = style == Style::Opening ? 1 : 0;
        if (piece.area.right() < stageArea.left()) {
            piece.area.setRight(stageArea.left() - 1);
            piece.travel = QPoint(-piece.area.width(), 0);
            piece.from = 0;
        } else if (piece.area.left() > stageArea.right()) {
            piece.area.setLeft(stageArea.right() + 1);
            piece.travel = QPoint(piece.area.width(), 0);
            piece.from = .05 * start;
        } else {
            if (piece.area.top() > stageArea.bottom()) piece.area.setTop(qMin(piece.area.top(), stageArea.bottom() + 1));
            piece.travel = QPoint(0, piece.area.height());
            piece.from = .10 * start;
        }
        piece.to = style == Style::Opening ? piece.from + .45 : 1;
        pieces.append(piece);
    }
    clock.start(Motion::duration(style == Style::Opening ? Motion::Entrance : Motion::Emphasis, !reduced));
    if (!clock.running()) { lift(); return; }
    frame = new Sheet(window, [this](QPainter &p) { paintFrame(p); });
    frame->setAttribute(Qt::WA_OpaquePaintEvent);
    frame->setGeometry(window->rect());
    frame->setMask(QRegion(window->rect()) - stageArea);
    frame->show();
    frame->raise();
    if (style == Style::Opening) {
        shade = new Sheet(window, [this](QPainter &p) { paintShade(p); });
        shade->setGeometry(stageArea);
        shade->show();
        shade->raise();
    }
    release();
    timer->start();
}

void Curtain::tick()
{
    if (waiting) {
        readyTicks = ready && ready() ? readyTicks + 1 : 0;
        if (readyTicks >= 2 || time.elapsed() >= LongestWait) rise();
        return;
    }
    if (!clock.advance(time.nsecsElapsed() / 1e6)) { lift(); return; }
    if (frame) frame->update();
    if (shade) {
        if (style == Style::Opening && !reduced && clock.progress() >= .27) delete shade.data();
        else shade->update();
    }
}

void Curtain::lift()
{
    timer->stop();
    clock.stop();
    waiting = false;
    delete frame.data();
    delete shade.data();
    open().removeAll(this);
    window->removeEventFilter(this);
    release();
    deleteLater();
}

namespace {
double shadeAt(double p, bool reduced) { return reduced ? p : Motion::easeInOutCubic(Entrance::span(p, 0, .26)); }
}

void Curtain::paintShade(QPainter &p)
{
    p.setOpacity(1 - shadeAt(clock.progress(), reduced));
    p.drawPixmap(QPointF(-stageArea.topLeft()), before);
}

void Curtain::paintFrame(QPainter &p)
{
    const double at = clock.progress();
    const double mix = style == Style::Opening || reduced ? shadeAt(at, reduced) : Motion::easeInOutCubic(at);
    p.drawPixmap(0, 0, before);
    QRegion rest(window->rect());
    for (const auto &piece : pieces) rest -= piece.area;
    p.save();
    p.setClipRegion(rest);
    p.setOpacity(mix);
    p.drawPixmap(0, 0, after);
    p.restore();
    const auto &t = Theme::tokens(Theme::current());
    for (const auto &piece : pieces) {
        p.save();
        p.setClipRect(piece.area);
        if (reduced || style == Style::Panel) {
            // The view beside it glides; the panel itself only fades in.
            p.setOpacity(reduced ? mix : Motion::easeOutCubic(Entrance::span(at, 0, .34)));
            p.drawPixmap(0, 0, after);
        } else {
            // The view's own background reaches under a panel that is still on
            // its way, so no edge shows where it will stop.
            QLinearGradient ground(0, stageArea.top(), 0, stageArea.bottom() + 1);
            ground.setColorAt(0, t.viewportTop);
            ground.setColorAt(1, t.viewportBottom);
            p.setOpacity(mix);
            p.fillRect(piece.area, ground);
            p.setOpacity(1);
            const double e = Motion::easeInOutCubic(Entrance::span(at, piece.from, piece.to));
            const double dpr = after.devicePixelRatio();
            p.drawPixmap(QRectF(piece.area).translated(QPointF(piece.travel) * (1 - e)), after,
                         QRectF(QPointF(piece.area.topLeft()) * dpr, QSizeF(piece.area.size()) * dpr));
        }
        p.restore();
    }
}

bool Curtain::eventFilter(QObject *object, QEvent *event)
{
    if (object == window && (event->type() == QEvent::Resize || event->type() == QEvent::Hide ||
                             event->type() == QEvent::WindowStateChange)) lift();
    else if (object == window && event->type() == QEvent::ChildAdded) {
        auto child = static_cast<QChildEvent *>(event)->child();
        if (child->isWidgetType() && child != frame && child != shade) child->installEventFilter(this);
    } else if (object != window && object != frame && object != shade && object->parent() == window &&
               (event->type() == QEvent::ZOrderChange || event->type() == QEvent::Show)) keepOnTop();
    return false;
}

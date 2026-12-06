// gui/motionwidgets.cpp
// D-252 phase 2: selection indicators and crossfades (motionwidgets.h).
#include "motionwidgets.h"
#include <QPaintEvent>
#include "theme.h"
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QTimer>
#include <QVariantAnimation>
#include <QWindow>

void Motion::repolish(QWidget *widget)
{
    if (!widget) return;
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

namespace {
bool onScreen(QWidget *w)
{
    if (!w || !w->isVisible()) return false;
    auto window = w->window();
    return window && !(window->windowState() & Qt::WindowMinimized);
}
}

SelectionIndicator::SelectionIndicator(QWidget *parent, Shape s, const char *name)
    : QWidget(parent), shape(s)
{
    setObjectName(name);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::NoFocus);
    hide();
    tint = Theme::tokens(Theme::current()).accent;
}

QRect SelectionIndicator::markRect(const QRect &r) const
{
    switch (shape) {
    case Shape::Pill: return r;
    case Shape::Edge: return QRect(r.left(), r.top(), 3, r.height());
    case Shape::TopLine: return QRect(r.left(), r.top(), r.width(), 2);
    case Shape::Underline: return QRect(r.left(), r.bottom() - 1, r.width(), 2);
    }
    return r;
}

QRect SelectionIndicator::restingRect(QWidget *t) const
{
    if (!t || !parentWidget()) return {};
    return markRect(QRect(t->mapTo(parentWidget(), QPoint(0, 0)), t->size()));
}

bool SelectionIndicator::moving() const { return isVisible() && transit; }

void SelectionIndicator::setTransit(QWidget *w, bool on)
{
    if (!w || w->property("motionTransit").toBool() == on) return;
    w->setProperty("motionTransit", on);
    Motion::repolish(w);
}

bool SelectionIndicator::travel(QWidget *from, QWidget *target)
{
    if (!target || !onScreen(target)) {
        arrive();
        return false;
    }
    return travelTo(from && onScreen(from) ? restingRect(from) : QRect(), restingRect(target), target);
}

bool SelectionIndicator::travelTo(const QRect &from, const QRect &target, QWidget *carrier)
{
    if (!carrier || !parentWidget() || !onScreen(parentWidget()) || Motion::mode() == Motion::Mode::Off) {
        arrive();
        return false;
    }
    const bool midFlight = moving();
    if (!midFlight && (from.isNull() || from == target)) {
        arrive();
        return false;
    }
    if (transit && transit != carrier) setTransit(transit, false);
    transit = carrier;
    end = target;
    if (!midFlight) at = from;
    setTransit(carrier, true);
    setGeometry(parentWidget()->rect());
    if (shape == Shape::Pill) lower(); else raise();
    show();
    QPointer<SelectionIndicator> self(this);
    const int move = Motion::duration(Motion::Standard, true);
    if (move > 0) {
        alpha = 1;
        Motion::animate(this, "rect", at, QRectF(end), move, Motion::inOut(),
            [self](const QVariant &v) { if (self) { self->at = v.toRectF(); self->update(); } },
            [self] { if (self) self->arrive(); });
    } else {
        // Reduced: no travel; the mark appears at the target with a short fade.
        at = end;
        Motion::animate(this, "alpha", 0.0, 1.0, Motion::duration(Motion::Standard), Motion::out(),
            [self](const QVariant &v) { if (self) { self->alpha = v.toDouble(); self->update(); } },
            [self] { if (self) self->arrive(); });
    }
    return true;
}

void SelectionIndicator::arrive()
{
    const bool was = isVisible();
    if (transit) setTransit(transit, false);
    transit = nullptr;
    hide();
    if (was) ++completed;
}

void SelectionIndicator::paintEvent(QPaintEvent *)
{
    if (!transit) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, shape == Shape::Pill);
    QColor c = tint;
    c.setAlphaF(c.alphaF() * alpha);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    if (shape == Shape::Pill) p.drawRoundedRect(at, radius, radius);
    else p.fillRect(at, c);
}

namespace {
struct Fade { QPointer<QWidget> area; QPointer<QLabel> overlay; };
QList<Fade> &fades()
{
    static QList<Fade> list;
    return list;
}
}

namespace {
// The grabbed picture, painted at the fade's opacity. A painter opacity
// costs one blended blit per frame; a QGraphicsOpacityEffect would first
// render the whole label offscreen every frame.
class CrossfadeOverlay : public QLabel {
public:
    using QLabel::QLabel;
    double opacity = 1;
    // Starts the fade. It runs once, after the first frame that shows the
    // overlay over the new content: that frame carries the new page's first
    // paint, which can block for 100 ms. A fade clocked from before it lost
    // half its frames to that stall and appeared to jump.
    std::function<void()> begin;
    void startFade()
    {
        if (!begin) return;
        const auto run = std::move(begin);
        begin = nullptr;
        run();
    }
protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPainter p(this);
        p.setOpacity(opacity);
        p.drawPixmap(event->rect(), pixmap(), QRectF(QPointF(event->rect().topLeft()) * pixmap().devicePixelRatio(),
                                                     QSizeF(event->rect().size()) * pixmap().devicePixelRatio()));
        if (begin) QMetaObject::invokeMethod(this, [this] { startFade(); }, Qt::QueuedConnection);
    }
};
} // namespace

QWidget *Motion::crossfadeOverlay(QWidget *area)
{
    for (int i = fades().size() - 1; i >= 0; --i)
        if (fades()[i].area == area && fades()[i].overlay) return fades()[i].overlay;
    return nullptr;
}

QWidget *Motion::crossfade(QWidget *area, const std::function<void()> &swap, Token token, bool exit,
                           QPoint slideBy, QRect region)
{
    const int ms = exit ? exitDuration(token) : duration(token);
    if (ms <= 0 || !onScreen(area)) {
        if (swap) swap();
        return nullptr;
    }
    if (region.isNull()) region = area->rect();
    QWidget *host = area->window();
    // A second change mid-fade replaces the first overlay; the new grab shows
    // the content the first swap produced, so nothing flickers back.
    for (auto &f : fades())
        if (f.area == area && f.overlay) { f.overlay->deleteLater(); f.overlay = nullptr; }
    fades().erase(std::remove_if(fades().begin(), fades().end(), [](const Fade &f) { return !f.overlay || !f.area; }), fades().end());
    const QPixmap picture = area->grab(region);
    auto overlay = new CrossfadeOverlay(host);
    overlay->setObjectName("motionCrossfade");
    overlay->setAttribute(Qt::WA_TransparentForMouseEvents);
    overlay->setFocusPolicy(Qt::NoFocus);
    overlay->setPixmap(picture);
    const QPoint origin = area->mapTo(host, region.topLeft());
    overlay->setGeometry(QRect(origin, region.size()));
    overlay->show();
    overlay->raise();
    fades().append({area, overlay});
    if (swap) swap();
    overlay->raise();
    QPointer<CrossfadeOverlay> label(overlay);
    const QPoint travel = mode() == Mode::Full ? slideBy : QPoint();
    overlay->begin = [label, origin, travel, ms] {
        if (!label) return;
        label->setProperty("crossfadeStarted", true);
        animate(label, "crossfade", 0.0, 1.0, ms, out(),
            [label, origin, travel](const QVariant &v) {
                if (!label) return;
                const double t = v.toDouble();
                label->opacity = 1 - t;
                if (!travel.isNull()) label->move(origin + QPoint(int(travel.x() * t), int(travel.y() * t)));
                label->update();
            },
            [label] { if (label) { label->hide(); label->deleteLater(); } });
    };
    overlay->update();
    // A window that never paints (covered or off screen) still ends the fade.
    QTimer::singleShot(500, overlay, [label] { if (label) label->startFade(); });
    return overlay;
}

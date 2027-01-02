// gui/motionwidgets.cpp
// D-252 phase 2: selection indicators and crossfades (motionwidgets.h).
#include "motionwidgets.h"
#include <QPaintEvent>
#include "theme.h"
#include "reshape.h"
#include <QCoreApplication>
#include <QEvent>
#include <QLinearGradient>
#include <QMainWindow>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QTimer>
#include <QVariantAnimation>
#include <QWindow>
#include <utility>

void Motion::repolish(QWidget *widget)
{
    if (!widget) return;
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

namespace {
bool followPage(QWidget *window, std::function<void(double)> advance);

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
        // The page owns the clock. Only a painted blend can advance the
        // highlight, even if the event loop skips frames during a switch.
        if (shape == Shape::Pill && followPage(window(), [self, first = at](double t) {
            if (!self || !self->transit) return;
            const QRectF last(self->end);
            const double f = Motion::easeInOutCubic(t);
            self->at = QRectF(first.topLeft() + (last.topLeft() - first.topLeft()) * f,
                              first.size() + (last.size() - first.size()) * f);
            if (t >= 1) self->arrive();
            else self->update();
        })) {
            if (auto previous = Motion::running(this, "rect")) previous->stop();
        } else {
            Motion::animate(this, "rect", at, QRectF(end), move, Motion::inOut(),
                [self](const QVariant &v) { if (self) { self->at = v.toRectF(); self->update(); } },
                [self] { if (self) self->arrive(); });
        }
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
// The grabbed picture, painted at the fade's opacity. A painter opacity
// costs one blended blit per frame; a QGraphicsOpacityEffect would first
// render the whole label offscreen every frame.
class CrossfadeOverlay : public QLabel {
public:
    using QLabel::QLabel;
    double progress = 0, opacity = 1;
    enum class Look { Fade, Turn, Unroll };
    Look look = Look::Fade;
    QPixmap incoming;
    Reshape::Shot before, after;
    std::function<void()> settle;
    int rounds = 0;
    std::function<void(double)> advancePill;
    // Start after the first paint, which can block for 100 ms. For workspace
    // switches the opaque overlay defers that page paint to the grab below.
    std::function<void()> begin;
    void startFade()
    {
        if (!begin) return;
        // Forms and tables lay themselves out in zero timers; the picture
        // waits for three rounds of them, covered by the old one.
        if (look != Look::Fade && ++rounds < 4) {
            QTimer::singleShot(0, this, [this] { startFade(); });
            return;
        }
        const auto run = std::move(begin);
        begin = nullptr;
        if (look == Look::Turn) {
            if (settle) std::exchange(settle, {})();
            hide();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
            after = Reshape::take(static_cast<QMainWindow *>(parentWidget()), geometry());
            show();
            raise();
        } else if (advancePill || look == Look::Unroll) {
            // Capture the destination once. An opaque blend avoids repainting
            // every editor, dock and viewport underneath on each timer tick.
            hide();
            incoming = parentWidget()->grab(geometry());
            setAttribute(Qt::WA_OpaquePaintEvent, !incoming.isNull());
            show();
            raise();
        }
        run();
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        if (look == Look::Turn) {
            Reshape::paint(p, before, after, progress, Motion::mode() == Motion::Mode::Full);
        } else if (look == Look::Unroll && Motion::mode() == Motion::Mode::Full) {
            QPixmap rest = pixmap();
            {
                // The front is soft and starts above the area, so the first
                // frame is the old picture and the last one is empty.
                constexpr double Soft = .35;
                const double front = progress * (1 + Soft) - Soft;
                QLinearGradient keep(0, height() * front, 0, height() * (front + Soft));
                keep.setColorAt(0, Qt::transparent);
                keep.setColorAt(1, Qt::black);
                QPainter cut(&rest);
                cut.setCompositionMode(QPainter::CompositionMode_DestinationIn);
                cut.fillRect(rect(), keep);
            }
            p.drawPixmap(0, 0, incoming);
            p.drawPixmap(0, 0, rest);
        } else {
        if (!incoming.isNull()) p.drawPixmap(0, 0, incoming);
        p.setOpacity(opacity);
        p.drawPixmap(0, 0, pixmap());
        }
        if (advancePill && progress > 0 && progress < 1) {
            if (Motion::verificationLocked()) setProperty("pagePainted", progress);
            advancePill(progress);
        }
        if (begin && !rounds) QMetaObject::invokeMethod(this, [this] { startFade(); }, Qt::QueuedConnection);
    }
};

struct Fade { QPointer<QWidget> area; QPointer<CrossfadeOverlay> overlay; };
QList<Fade> &fades()
{
    static QList<Fade> list;
    return list;
}

bool followPage(QWidget *window, std::function<void(double)> advance)
{
    auto fade = dynamic_cast<CrossfadeOverlay *>(Motion::crossfadeOverlay(window));
    if (!fade || !fade->begin) return false;
    fade->advancePill = std::move(advance);
    fade->setAttribute(Qt::WA_OpaquePaintEvent);
    return true;
}
} // namespace

QWidget *Motion::crossfadeOverlay(QWidget *area)
{
    for (int i = fades().size() - 1; i >= 0; --i)
        if (fades()[i].area == area && fades()[i].overlay) return fades()[i].overlay;
    return nullptr;
}

namespace {
using Look = CrossfadeOverlay::Look;
QWidget *cover(QWidget *area, const std::function<void()> &swap, int ms, QPoint slideBy, QRect region,
               Look look, const std::function<void()> &settle)
{
    using namespace Motion;
    // Part of a page that is itself about to change: its new picture has it.
    if (ms <= 0 || !onScreen(area) || (area != area->window() && reshapePending(area->window()))) {
        if (swap) swap();
        if (settle) settle();
        return nullptr;
    }
    if (region.isNull()) region = area->rect();
    QWidget *host = area->window();
    // Capture the visible blend before retiring the previous overlay.
    Reshape::Shot shot;
    if (look == Look::Turn) shot = Reshape::take(static_cast<QMainWindow *>(area), region, Motion::crossfadeOverlay(area));
    const QPixmap picture = look == Look::Turn ? shot.whole : area->grab(region);
    std::function<void(double)> interrupted;
    for (auto &f : fades())
        if (f.area == area && f.overlay) {
            f.overlay->begin = nullptr;
            interrupted = std::exchange(f.overlay->advancePill, {});
            f.overlay->hide();
            f.overlay->deleteLater();
            f.overlay = nullptr;
        }
    fades().erase(std::remove_if(fades().begin(), fades().end(), [](const Fade &f) { return !f.overlay || !f.area; }), fades().end());
    auto overlay = new CrossfadeOverlay(host);
    overlay->setObjectName("motionCrossfade");
    overlay->setAttribute(Qt::WA_TransparentForMouseEvents);
    overlay->setFocusPolicy(Qt::NoFocus);
    overlay->setPixmap(picture);
    overlay->look = look;
    overlay->before = shot;
    overlay->settle = settle;
    if (look == Look::Turn) overlay->setAttribute(Qt::WA_OpaquePaintEvent);
    const QPoint origin = area->mapTo(host, region.topLeft());
    overlay->setGeometry(QRect(origin, region.size()));
    overlay->show();
    overlay->raise();
    fades().append({area, overlay});
    QPointer<CrossfadeOverlay> label(overlay);
    const QPoint travel = mode() == Mode::Full ? slideBy : QPoint();
    overlay->begin = [label, origin, travel, ms] {
        if (!label) return;
        label->setProperty("crossfadeStarted", true);
        animate(label, "crossfade", 0.0, 1.0, ms, label->advancePill || label->look != Look::Fade ? QEasingCurve(QEasingCurve::Linear) : out(),
            [label, origin, travel](const QVariant &v) {
                if (!label) return;
                const double t = v.toDouble();
                label->progress = t;
                label->opacity = 1 - (label->advancePill ? easeOutCubic(t) : t);
                if (!travel.isNull()) label->move(origin + QPoint(int(travel.x() * t), int(travel.y() * t)));
                label->update();
            },
            [label] {
                if (!label) return;
                label->hide();
                if (label->advancePill) std::exchange(label->advancePill, {})(1);
                label->deleteLater();
            });
    };
    // Mode entry can refresh the workspace bar inside swap().
    if (swap) swap();
    // A theme change can replace the page overlay without a new pill target.
    if (interrupted && !overlay->advancePill) interrupted(1);
    overlay->raise();
    overlay->update();
    // A window that never paints (covered or off screen) still ends the fade.
    QTimer::singleShot(500, overlay, [label] { if (label) label->startFade(); });
    return overlay;
}
} // namespace

QWidget *Motion::crossfade(QWidget *area, const std::function<void()> &swap, Token token, bool exit,
                           QPoint slideBy, QRect region)
{
    return cover(area, swap, exit ? exitDuration(token) : duration(token), slideBy, region, Look::Fade, {});
}

QWidget *Motion::reshape(QWidget *inside, const std::function<void()> &swap, const std::function<void()> &settle)
{
    auto window = qobject_cast<QMainWindow *>(inside->window());
    if (!window) {
        if (swap) swap();
        if (settle) settle();
        return nullptr;
    }
    if (reshapePending(window)) {
        auto overlay = static_cast<CrossfadeOverlay *>(crossfadeOverlay(window));
        if (swap) swap();
        if (settle) overlay->settle = [first = overlay->settle, settle] { if (first) first(); settle(); };
        return overlay;
    }
    const int header = window->menuWidget() ? window->menuWidget()->geometry().bottom() + 1 : 0;
    return cover(window, swap, duration(Emphasis), QPoint(),
                 QRect(0, header, window->width(), qMax(0, window->height() - header)), Look::Turn, settle);
}

bool Motion::reshapePending(QWidget *window)
{
    auto overlay = dynamic_cast<CrossfadeOverlay *>(crossfadeOverlay(window));
    return overlay && overlay->look == Look::Turn && overlay->begin;
}

QWidget *Motion::unroll(QWidget *area, const std::function<void()> &swap, QRect region)
{
    return cover(area, swap, duration(Emphasis), QPoint(), region, Look::Unroll, {});
}

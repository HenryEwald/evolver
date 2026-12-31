// gui/motionstyle.cpp
// D-252 phase 4 (motionstyle.h).
#include "motionstyle.h"
#include "feedback.h"
#include "motion.h"
#include "motionwidgets.h"
#include "theme.h"
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QEvent>
#include <QLabel>
#include <QMenuBar>
#include <QLineEdit>
#include <QAbstractSpinBox>
#include <QPixmap>
#include <QStyleOptionMenuItem>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSplitter>
#include <QSlider>
#include <QSplitterHandle>
#include <QStyleFactory>
#include <QTabBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVariantAnimation>
#include <QWheelEvent>

namespace {
const char *const HoverKey = "motionHover";
const char *const PressKey = "motionPress";

double level(const QWidget *w, const char *key) { return w->property(key).toDouble(); }

void fade(QWidget *w, const char *key, double to)
{
    QPointer<QWidget> self(w);
    Motion::animate(w, key, level(w, key), to, Motion::duration(Motion::Fast), Motion::out(),
        [self, key](const QVariant &v) { if (self) { self->setProperty(key, v.toDouble()); self->update(); } });
}

bool scrolls(QWidget *w)
{
    return qobject_cast<QAbstractItemView *>(w) || qobject_cast<QPlainTextEdit *>(w);
}

// Pointer feedback: controls a click acts on show a pointing hand while
// enabled. A widget that chose its own cursor keeps it; text fields keep the
// I-beam and splitter handles their resize arrows from Qt.
const char *const CursorKey = "motionCursor";

bool clickable(const QWidget *w)
{
    if (qobject_cast<const QAbstractButton *>(w) || qobject_cast<const QTabBar *>(w) || qobject_cast<const QSlider *>(w))
        return true;
    auto combo = qobject_cast<const QComboBox *>(w);
    return combo && !combo->isEditable();
}

void pointTo(QWidget *w)
{
    // A shape set later by the widget's owner wins over this one.
    const auto shape = w->cursor().shape();
    if (!w->property(CursorKey).toBool() || (w->testAttribute(Qt::WA_SetCursor) && shape != Qt::PointingHandCursor && shape != Qt::ArrowCursor))
        return;
    w->setCursor(w->isEnabled() ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

// The previous enabled look of a control the engine locked or unlocked.
struct Look {
    bool enabled = true;    // the look still shown
    double level = 1;       // its opacity over the real one
    bool fading = false;    // false while it is held
    QPixmap old;            // that look, once fading
    QPointer<QTimer> timer; // ends the hold
};
// Set once a run has shown the changed look, so the way back fades too.
const char *const LookKey = "motionLookShown";
const char *const LookChannel = "enabledLook";
static_assert(MotionStyle::EnableHold == BusyLine::ShowDelay);

QHash<const QWidget *, Look> &looks()
{
    static QHash<const QWidget *, Look> map;
    return map;
}

std::function<bool()> &engineProbe()
{
    static std::function<bool()> probe;
    return probe;
}

bool showsEnabled(const QWidget *w)
{
    return clickable(w) || qobject_cast<const QComboBox *>(w) || qobject_cast<const QLineEdit *>(w)
        || qobject_cast<const QAbstractSpinBox *>(w) || qobject_cast<const QLabel *>(w);
}

// Paints as if the control were enabled or not. Only the attribute bit that
// style options and palettes read is changed: no event is sent and input stays
// blocked, because it is put back before control returns to the event loop.
class PaintAs {
public:
    PaintAs(QWidget *w, bool enabled) : widget(w), was(w->testAttribute(Qt::WA_Disabled)) { w->setAttribute(Qt::WA_Disabled, !enabled); }
    ~PaintAs() { widget->setAttribute(Qt::WA_Disabled, was); }
private:
    QWidget *widget;
    bool was;
};

bool capturing = false;

QPixmap captureLook(QWidget *w, bool enabled)
{
    const double ratio = w->devicePixelRatioF();
    QPixmap image((QSizeF(w->size()) * ratio).toSize());
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    if (image.isNull()) return image;
    const PaintAs as(w, enabled);
    capturing = true;
    w->render(&image, QPoint(), QRegion(), QWidget::RenderFlags());
    capturing = false;
    return image;
}

// Fields marked invalid inside a parent, drawn as a 3 px ring around each.
QPointer<MotionStyle> &instance()
{
    static QPointer<MotionStyle> style;
    return style;
}

QList<QPointer<QWidget>> &invalidFields()
{
    static QList<QPointer<QWidget>> list;
    return list;
}
} // namespace

MotionStyle::MotionStyle() : QProxyStyle(QStyleFactory::create("Fusion"))
{
    // Theme::apply keeps a style whose object name is "fusion".
    setObjectName("fusion");
    instance() = this;
}

bool MotionStyle::fills(const QWidget *w)
{
    if (!w) return false;
    if (w->property("workspaceButton").toBool() || w->property("railRow").toBool() || w->property("stripButton").toBool())
        return true;
    return qobject_cast<const QToolButton *>(w) && w->parentWidget() && w->parentWidget()->objectName() == "evolveDrawerHeader";
}

double MotionStyle::hoverLevel(const QWidget *w) { return w ? level(w, HoverKey) : 0; }

void MotionStyle::polish(QWidget *w)
{
    QProxyStyle::polish(w);
    if (!w) return;
    if (fills(w) || qobject_cast<QDialog *>(w) || qobject_cast<QSplitterHandle *>(w) || qobject_cast<QSplitter *>(w))
        w->installEventFilter(this);
    if (clickable(w) && (w->property(CursorKey).toBool() || !w->testAttribute(Qt::WA_SetCursor))) {
        w->setProperty(CursorKey, true);
        pointTo(w);
        w->installEventFilter(this);
    }
    if (showsEnabled(w)) w->installEventFilter(this);
    if (scrolls(w)) {
        auto area = static_cast<QAbstractScrollArea *>(w);
        area->viewport()->installEventFilter(this);
        area->setProperty("motionScrollArea", true);
        if (auto view = qobject_cast<QAbstractItemView *>(w); view && Motion::mode() != Motion::Mode::Off
            && !Motion::verificationLocked()) {
            view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
            view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        }
    }
}

void MotionStyle::unpolish(QWidget *w)
{
    if (w) w->removeEventFilter(this);
    QProxyStyle::unpolish(w);
}

void MotionStyle::modeChanged()
{
    const bool perPixel = Motion::mode() != Motion::Mode::Off && !Motion::verificationLocked();
    for (auto w : QApplication::allWidgets())
        if (auto view = qobject_cast<QAbstractItemView *>(w)) {
            view->setVerticalScrollMode(perPixel ? QAbstractItemView::ScrollPerPixel : QAbstractItemView::ScrollPerItem);
            view->setHorizontalScrollMode(perPixel ? QAbstractItemView::ScrollPerPixel : QAbstractItemView::ScrollPerItem);
        }
}

QSize MotionStyle::sizeFromContents(ContentsType type, const QStyleOption *option,
                                    const QSize &size, const QWidget *widget) const
{
    QSize result = QProxyStyle::sizeFromContents(type, option, size, widget);
    // Give Qt the full row height before it computes hit targets and repaint clips.
    if (type == CT_MenuBarItem) {
        if (auto bar = qobject_cast<const QMenuBar *>(widget)) {
            for (auto corner : {Qt::TopLeftCorner, Qt::TopRightCorner})
                if (auto controls = bar->cornerWidget(corner))
                    result.setHeight(qMax(result.height(), controls->sizeHint().height()));
        }
    }
    return result;
}

void MotionStyle::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                              const QWidget *widget) const
{
    if (element == CE_MenuBarItem && widget) {
        if (auto menu = qstyleoption_cast<const QStyleOptionMenuItem *>(option)) {
            // Keep Alt shortcuts on the actions.
            QStyleOptionMenuItem item(*menu);
            item.text.remove('&');
            return QProxyStyle::drawControl(element, &item, painter, widget);
        }
    }
    QProxyStyle::drawControl(element, option, painter, widget);
}

int MotionStyle::styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *returnData) const
{
    // QoL 4: hover intent. The first tooltip waits 500 ms; moving to a
    // neighbour within 1 s shows its tooltip at once.
    if (hint == SH_ToolTip_WakeUpDelay) return TooltipWake;
    if (hint == SH_ToolTip_FallAsleepDelay) return TooltipAsleep;
    return QProxyStyle::styleHint(hint, option, widget, returnData);
}

void MotionStyle::paintFill(QWidget *w)
{
    const double hover = w->isEnabled() ? level(w, HoverKey) : 0;
    const double press = w->isEnabled() ? level(w, PressKey) : 0;
    if (hover <= 0 && press <= 0) return;
    const auto &t = Theme::tokens(Theme::current());
    QPainter p(w);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    const double radius = w->property("railRow").toBool() ? 3 : 4;
    if (hover > 0) {
        QColor c = t.raised;
        c.setAlphaF(hover);
        p.setBrush(c);
        p.drawRoundedRect(QRectF(w->rect()), radius, radius);
    }
    if (press > 0) {
        QColor c = t.border;
        c.setAlphaF(0.45 * press);
        p.setBrush(c);
        p.drawRoundedRect(QRectF(w->rect()), radius, radius);
    }
}

void MotionStyle::setEngineProbe(std::function<bool()> running) { engineProbe() = std::move(running); }
bool MotionStyle::holdsLook(const QWidget *w) { return looks().contains(w); }

void MotionStyle::enabledChanged(QWidget *w)
{
    const bool now = w->isEnabled();
    auto it = looks().find(w);
    if (it != looks().end()) {
        if (!it->fading) {
            // The run ended within the hold: nothing was shown.
            if (now == it->enabled) { delete it->timer; looks().erase(it); }
            return;
        }
        if (w->property(LookKey).toBool()) {
            // The run ended during the fade: turn round from the mix on screen.
            w->setProperty(LookKey, QVariant());
            fadeLook(w, !now, 1 - it->level);
            return;
        }
        // A new run during the way back: finish that, then hold as usual.
        Motion::finish(w, LookChannel);
    }
    // Verification routes keep the overlays off and see every change at once.
    if (!showsEnabled(w) || !w->isVisible() || !Feedback::overlaysEnabled()) {
        w->setProperty(LookKey, QVariant());
        return;
    }
    if (w->property(LookKey).toBool()) {
        w->setProperty(LookKey, QVariant());
        fadeLook(w, !now, 1);
        return;
    }
    if (!engineProbe() || !engineProbe()()) return;
    Look look;
    look.enabled = !now;
    look.timer = new QTimer(w);
    look.timer->setSingleShot(true);
    // The map is keyed by address, so an entry must not outlive its widget.
    if (!w->property("motionLookTracked").toBool()) {
        w->setProperty("motionLookTracked", true);
        connect(w, &QObject::destroyed, this, [w] { looks().remove(w); });
    }
    connect(look.timer, &QTimer::timeout, w, [this, w, timer = look.timer.data()] {
        const auto held = looks().constFind(w);
        if (held == looks().constEnd()) return;
        const bool from = held->enabled;
        looks().remove(w);
        timer->deleteLater();
        w->setProperty(LookKey, true);
        fadeLook(w, from, 1);
        pointTo(w);
    });
    look.timer->start(EnableHold);
    looks().insert(w, look);
}

void MotionStyle::fadeLook(QWidget *w, bool from, double start)
{
    if (const auto held = looks().constFind(w); held != looks().constEnd()) delete held->timer;
    // The two looks swap places, so a running fade ends instead of retargeting.
    Motion::finish(w, LookChannel);
    Look look;
    look.enabled = from;
    look.level = start;
    look.fading = true;
    look.old = captureLook(w, from);
    looks().insert(w, look);
    Motion::animate(w, LookChannel, start, 0.0, Motion::duration(Motion::Fast), Motion::out(),
        [w](const QVariant &v) {
            if (auto at = looks().find(w); at != looks().end()) at->level = v.toDouble();
            w->update();
        },
        [w] { looks().remove(w); w->update(); });
}

bool MotionStyle::paintLook(QWidget *w, QEvent *event)
{
    const auto it = looks().constFind(w);
    if (capturing || it == looks().constEnd()) return false;
    const Look look = *it;
    {
        const PaintAs as(w, look.fading ? w->isEnabled() : look.enabled);
        if (fills(w)) paintFill(w);
        static_cast<QObject *>(w)->event(event);
    }
    if (look.fading && !look.old.isNull()) {
        QPainter p(w);
        p.setOpacity(look.level);
        p.drawPixmap(0, 0, look.old);
    }
    return true;
}

void MotionStyle::setInvalid(QWidget *field, const QString &message)
{
    if (!field) return;
    const bool on = !message.isEmpty(), was = field->property("invalid").toBool();
    if (!on && !was) return;
    // The field's own description comes back when the problem clears.
    if (!was) field->setProperty("motionDescription", field->accessibleDescription());
    field->setProperty("invalid", on);
    if (on != was) Motion::repolish(field);
    field->setAccessibleDescription(on ? message : field->property("motionDescription").toString());
    invalidFields().removeAll(nullptr);
    if (on && !invalidFields().contains(field)) invalidFields().append(field);
    if (!on) invalidFields().removeAll(field);
    if (auto parent = field->parentWidget()) {
        if (instance()) parent->installEventFilter(instance());
        parent->update();
    }
}

bool MotionStyle::wheel(QAbstractScrollArea *area, QWheelEvent *e)
{
    // QoL 7: a mouse wheel notch becomes a short eased step; touchpads
    // already scroll by pixels and keep Qt's own handling.
    if (Motion::mode() != Motion::Mode::Full || Motion::verificationLocked()) return false;
    if (!e->pixelDelta().isNull() || e->modifiers() != Qt::NoModifier || e->angleDelta().y() == 0) return false;
    auto bar = area->verticalScrollBar();
    if (!bar || bar->maximum() <= bar->minimum()) return false;
    int step = bar->singleStep() * QApplication::wheelScrollLines();
    if (auto view = qobject_cast<QAbstractItemView *>(area); view && view->verticalScrollMode() == QAbstractItemView::ScrollPerItem)
        return false;
    if (qobject_cast<QPlainTextEdit *>(area)) step = area->fontMetrics().lineSpacing() * QApplication::wheelScrollLines();
    // Continue from where a running step was going, so notches accumulate.
    int from = bar->value(), goal = bar->property("motionWheelGoal").toInt();
    if (!Motion::running(bar, "wheel")) goal = from;
    goal = qBound(bar->minimum(), goal - e->angleDelta().y() * step / 120, bar->maximum());
    bar->setProperty("motionWheelGoal", goal);
    QPointer<QScrollBar> b(bar);
    Motion::animate(bar, "wheel", from, goal, Motion::duration(Motion::Fast, true), Motion::out(),
        [b](const QVariant &v) { if (b) b->setValue(v.toInt()); });
    e->accept();
    return true;
}

bool MotionStyle::eventFilter(QObject *object, QEvent *event)
{
    auto w = qobject_cast<QWidget *>(object);
    if (!w) return QProxyStyle::eventFilter(object, event);
    switch (event->type()) {
    case QEvent::EnabledChange:
        enabledChanged(w);
        // The pointer shape waits with the look.
        if (const auto it = looks().constFind(w); it == looks().constEnd() || it->fading) pointTo(w);
        break;
    case QEvent::Paint:
        if (paintLook(w, event)) return true;
        if (fills(w)) paintFill(w);
        // A parent paints the ring of its invalid children around them.
        for (const auto &f : invalidFields())
            if (f && f->parentWidget() == w && f->isVisible()) {
                QPainter p(w);
                p.setRenderHint(QPainter::Antialiasing);
                QColor c = Theme::tokens(Theme::current()).error;
                c.setAlphaF(0.45);
                p.setPen(QPen(c, 3));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(QRectF(f->geometry()).adjusted(-2.5, -2.5, 2.5, 2.5), 5, 5);
            }
        break;
    case QEvent::Enter:
        if (fills(w)) fade(w, HoverKey, 1);
        break;
    case QEvent::Leave:
        if (fills(w)) { fade(w, HoverKey, 0); fade(w, PressKey, 0); }
        break;
    case QEvent::MouseButtonPress:
        if (fills(w)) fade(w, PressKey, 1);
        break;
    case QEvent::MouseButtonRelease:
        if (fills(w)) fade(w, PressKey, 0);
        break;
    case QEvent::MouseButtonDblClick:
        // QoL 5: a double-clicked splitter handle restores the first sizes.
        if (auto handle = qobject_cast<QSplitterHandle *>(w)) {
            auto splitter = handle->splitter();
            const auto saved = splitter ? splitter->property("motionDefaultSizes").value<QList<int>>() : QList<int>();
            if (splitter && saved.size() == splitter->count()) {
                splitter->setSizes(saved);
                return true;
            }
        }
        break;
    case QEvent::Show:
        if (auto splitter = qobject_cast<QSplitter *>(w); splitter && !splitter->property("motionDefaultSizes").isValid())
            QTimer::singleShot(0, splitter, [s = QPointer<QSplitter>(splitter)] {
                if (s && !s->property("motionDefaultSizes").isValid()) s->setProperty("motionDefaultSizes", QVariant::fromValue(s->sizes()));
            });
        if (auto dialog = qobject_cast<QDialog *>(w); dialog && dialog->isWindow() && !event->spontaneous()) {
            // S13: remember the invoker, and fade the window in (Fast).
            auto invoker = QApplication::focusWidget();
            if (invoker && !dialog->isAncestorOf(invoker)) dialog->setProperty("motionInvoker", QVariant::fromValue(QPointer<QWidget>(invoker)));
            const int ms = Motion::duration(Motion::Fast);
            if (ms > 0) {
                QPointer<QDialog> d(dialog);
                Motion::animate(dialog, "windowFade", 0.0, 1.0, ms, Motion::out(),
                    [d](const QVariant &v) { if (d) d->setWindowOpacity(v.toDouble()); });
            }
        }
        break;
    case QEvent::Hide:
        if (auto dialog = qobject_cast<QDialog *>(w); dialog && dialog->isWindow() && !Motion::verificationLocked()) {
            auto invoker = dialog->property("motionInvoker").value<QPointer<QWidget>>();
            dialog->setProperty("motionInvoker", QVariant());
            if (invoker)
                QTimer::singleShot(0, invoker, [invoker] {
                    if (invoker && invoker->isVisible() && invoker->isEnabled() && invoker->window()->isActiveWindow())
                        invoker->setFocus(Qt::OtherFocusReason);
                });
        }
        break;
    case QEvent::Wheel:
        if (w->parentWidget() && w->parentWidget()->property("motionScrollArea").toBool())
            if (auto area = qobject_cast<QAbstractScrollArea *>(w->parentWidget()))
                if (wheel(area, static_cast<QWheelEvent *>(event))) return true;
        break;
    default:
        break;
    }
    return QProxyStyle::eventFilter(object, event);
}

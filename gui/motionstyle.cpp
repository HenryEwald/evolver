// gui/motionstyle.cpp
// D-252 phase 4 (motionstyle.h).
#include "motionstyle.h"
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
        pointTo(w);
        break;
    case QEvent::Paint:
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

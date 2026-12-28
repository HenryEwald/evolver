#include "help/helpfilter.h"
#include "help/controlhelp.h"
#include "help/helpcard.h"
#include "theme.h"

#include <QAbstractButton>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <QToolTip>

namespace Help {

namespace {
// Controls that support the help gesture and name tooltip. Large areas (the
// viewport, lists, the console, the Editor text) keep their own hover
// behaviour and get help from F1 or the context menu only.
bool isControl(const QWidget *w)
{
    return qobject_cast<const QAbstractButton *>(w) || qobject_cast<const QLineEdit *>(w)
        || qobject_cast<const QAbstractSpinBox *>(w) || qobject_cast<const QComboBox *>(w)
        || qobject_cast<const QAbstractSlider *>(w);
}
// The line edit inside a spin box or an editable combo box answers for it.
QWidget *owner(QWidget *w)
{
    if (qobject_cast<QLineEdit *>(w) && w->parentWidget()
        && (qobject_cast<QAbstractSpinBox *>(w->parentWidget()) || qobject_cast<QComboBox *>(w->parentWidget())))
        return w->parentWidget();
    return w;
}

class HoldIndicator : public QWidget
{
public:
    explicit HoldIndicator(QWidget *parent) : QWidget(parent)
    {
        setObjectName("controlHelpHoldIndicator");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFixedSize(28, 28);
    }

    qreal progress = 0;

protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &colors = Theme::tokens(Theme::current());
        const QRectF circle = QRectF(rect()).adjusted(3, 3, -3, -3);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(colors.raised);
        p.setPen(QPen(colors.border, 3));
        p.drawEllipse(circle);
        p.setPen(QPen(colors.accent, 3, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(circle, 90 * 16, -qRound(progress * 360 * 16));
    }
};
}

HelpFilter::HelpFilter(QWidget *window) : QObject(window), window_(window), card_(new HelpCard(window))
{
    setObjectName("controlHelpFilter");
    hold_.setInterval(16);
    connect(&hold_, &QTimer::timeout, this, [this] {
        QWidget *target = holdTarget_;
        if (!target || !target->isVisible() || QApplication::activePopupWidget()) {
            stopHold();
            return;
        }
        const auto elapsed = heldFor_.elapsed();
        if (elapsed >= HoldDuration) {
            stopHold();
            if (const Entry *e = entryFor(target, false)) open(*e, target, true);
        } else if (auto ring = static_cast<HoldIndicator *>(indicator_.data())) {
            ring->progress = qreal(elapsed) / HoldDuration;
            ring->update();
        }
    });
}

void HelpFilter::stopHold()
{
    hold_.stop();
    holdTarget_.clear();
    deferredMenu_.clear();
    if (indicator_) indicator_->hide();
}

HelpCard *HelpFilter::card() const { return card_; }

const Entry *HelpFilter::resolve(const QString &name) const
{
    if (name.isEmpty()) return nullptr;
    const QString ws = workspace ? workspace() : QString();
    const Entry *first = nullptr;
    for (const Entry &e : catalog()) {
        if (e.object != name) continue;
        if (e.workspace == ws) return &e;
        if (!first) first = &e;
    }
    return first;
}

const Entry *HelpFilter::entryForAction(QAction *action) const
{
    if (!action) return nullptr;
    QString name = action->objectName();
    if (const Entry *e = resolve(name)) return e;
    if (name.startsWith("action_"))   // registry menu items (actionshell.cpp)
        if (const Entry *e = resolve(name.mid(7))) return e;
    for (const char *key : {"navigationId", "contextId"})
        if (const Entry *e = resolve(action->property(key).toString())) return e;
    return nullptr;
}

const Entry *HelpFilter::entryFor(QWidget *widget, bool parents, QWidget **matched) const
{
    for (QWidget *w = widget ? owner(widget) : nullptr; w; w = parents ? w->parentWidget() : nullptr) {
        if (card_ && (w == card_ || card_->isAncestorOf(w))) return nullptr;
        const Entry *e = resolve(w->objectName());
        if (!e) e = resolve(w->property(HelpObjectProperty).toString());
        if (!e)
            if (auto button = qobject_cast<QToolButton *>(w)) e = entryForAction(button->defaultAction());
        if (e) {
            if (matched) *matched = w;
            return e;
        }
        if (w->isWindow()) break;
    }
    return nullptr;
}

void HelpFilter::open(const Entry &entry, QWidget *control, bool takeFocus)
{
    QWidget *top = control ? control->window() : window_;
    if (!card_) card_ = new HelpCard(top);
    else if (card_->parentWidget() != top) {
        card_->dismiss();
        card_->hide();
        card_->setParent(top);
    }
    card_->onAskAgent = onAskAgent;
    card_->onReportBroken = onReportBroken;
    // Learn could not be used behind a modal dialog.
    card_->onLearn = QApplication::activeModalWidget() ? nullptr : onLearn;
    card_->openUrl = openUrl;
    stopHold();
    QToolTip::hideText();
    card_->showFor(entry, control, takeFocus);
}

bool HelpFilter::showHelp(QWidget *widget, bool takeFocus)
{
    QWidget *matched = nullptr;
    const Entry *e = entryFor(widget, true, &matched);
    if (!e) return false;
    open(*e, matched, takeFocus);
    return true;
}

QAction *HelpFilter::addHelpItem(QMenu *menu, QWidget *widget)
{
    if (!menu || !entryFor(widget, true)) return nullptr;
    menu->addSeparator();
    auto a = menu->addAction("Help on this control");
    a->setObjectName("helpOnControlAction");
    QPointer<QWidget> target(widget);
    // After the menu has closed, so the card takes focus.
    connect(a, &QAction::triggered, this, [this, target] {
        QTimer::singleShot(0, this, [this, target] { if (target) showHelp(target, true); });
    });
    return a;
}

bool HelpFilter::contextMenu(QWidget *widget, QContextMenuEvent *event)
{
    if (!isControl(widget) || widget->contextMenuPolicy() != Qt::DefaultContextMenu) return false;
    if (qobject_cast<QLineEdit *>(widget) && qobject_cast<QAbstractSpinBox *>(widget->parentWidget()))
        return false;   // the spin box's own menu (step up and down)
    const bool more = extends && extends(widget);
    if (!more && !entryFor(widget, false)) return false;
    QMenu *menu = nullptr;
    if (auto edit = qobject_cast<QLineEdit *>(widget)) menu = edit->createStandardContextMenu();
    else menu = new QMenu(widget);
    menu->setObjectName("controlHelpContextMenu");
    menu->setAttribute(Qt::WA_DeleteOnClose);
    if (more) addItems(menu, widget);
    addHelpItem(menu, widget);
    menu->popup(event->globalPos());
    return true;
}

bool HelpFilter::eventFilter(QObject *object, QEvent *event)
{
    if (!object->isWidgetType()) return false;
    auto w = static_cast<QWidget *>(object);
    switch (event->type()) {
    case QEvent::ToolTip: {
        if (card_ && card_->isShowing() && card_->control() == owner(w)) return true;
        QWidget *target = owner(w);
        if (!isControl(target) || !target->isEnabled()) return false;
        const Entry *e = entryFor(target, false);
        if (!e) return false;
        if (!hold_.isActive())
            QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(), e->title, target);
        return true;
    }
    case QEvent::Leave:
    case QEvent::UngrabMouse:
        if (holdTarget_ && holdTarget_ == owner(w)) stopHold();
        break;
    case QEvent::WindowDeactivate:
        if (holdTarget_ && holdTarget_->window() == w) stopHold();
        break;
    case QEvent::Hide:
        if (holdTarget_ && holdTarget_ == w) stopHold();
        if (card_ && card_->isShowing() && card_->control() == w) card_->dismiss();
        break;
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick: {
        if (card_ && card_->isShowing() && w != card_ && !card_->isAncestorOf(w)) card_->dismiss();
        const auto mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::RightButton) {
            stopHold();
            break;
        }
        // A press can propagate from a catalogued widget to its parents.
        if (hold_.isActive()) break;
        suppressMouseMenu_ = false;
        QWidget *target = owner(w);
        if (!isControl(target) || !entryFor(target, false) || QApplication::activePopupWidget()) break;
        holdTarget_ = target;
        suppressMouseMenu_ = true;
        QWidget *top = target->window();
        if (!indicator_) indicator_ = new HoldIndicator(top);
        else if (indicator_->parentWidget() != top) indicator_->setParent(top);
        auto ring = static_cast<HoldIndicator *>(indicator_.data());
        QPoint pos = top->mapFromGlobal(mouse->globalPosition().toPoint()) + QPoint(15, 16);
        pos.setX(qBound(0, pos.x(), qMax(0, top->width() - ring->width())));
        pos.setY(qBound(0, pos.y(), qMax(0, top->height() - ring->height())));
        ring->move(pos);
        ring->progress = 0;
        ring->show();
        ring->raise();
        QToolTip::hideText();
        heldFor_.start();
        hold_.start();
        break;
    }
    case QEvent::MouseMove:
        if (holdTarget_ && !holdTarget_->rect().contains(holdTarget_->mapFromGlobal(
                static_cast<QMouseEvent *>(event)->globalPosition().toPoint())))
            stopHold();
        break;
    case QEvent::MouseButtonRelease: {
        const auto mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::RightButton) break;
        // Qt can send a mouse context-menu event just after the release.
        QTimer::singleShot(0, this, [this] { if (!hold_.isActive()) suppressMouseMenu_ = false; });
        if (!holdTarget_) break;
        const QPoint pos = mouse->globalPosition().toPoint();
        const bool shortClick = holdTarget_->rect().contains(holdTarget_->mapFromGlobal(pos));
        const QPointer<QWidget> menu = deferredMenu_;
        stopHold();
        suppressMouseMenu_ = !shortClick;
        if (shortClick && menu) {
            QContextMenuEvent click(QContextMenuEvent::Mouse, menu->mapFromGlobal(pos), pos);
            QApplication::sendEvent(menu, &click);
        }
        break;
    }
    case QEvent::ContextMenu: {
        auto click = static_cast<QContextMenuEvent *>(event);
        if (click->reason() == QContextMenuEvent::Mouse && suppressMouseMenu_) {
            if (hold_.isActive()) deferredMenu_ = w;
            return true;
        }
        return contextMenu(w, click);
    }
    case QEvent::KeyPress: {
        auto key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape && card_ && card_->isShowing()) {
            // Swallowed only when the card holds focus; otherwise a dialog
            // still sees its Escape.
            const bool inside = card_->isAncestorOf(card_->window()->focusWidget());
            card_->dismiss();
            return inside;
        }
        if (key->key() != Qt::Key_F1 || key->modifiers() != Qt::NoModifier) return false;
        if (auto menu = qobject_cast<QMenu *>(w)) {
            const Entry *e = entryForAction(menu->activeAction());
            if (!e) return false;
            while (QWidget *popup = QApplication::activePopupWidget()) popup->close();
            open(*e, nullptr, true);
            return true;
        }
        // Once per key press, at the widget that has focus in its window
        // (not its parents as the event propagates). The Editor's text keeps
        // F1 for the manual page at the caret.
        QWidget *focus = w->window()->focusWidget();
        if (w != (focus ? focus : w) || w->inherits("QsciScintillaBase")) return false;
        return showHelp(w, true);
    }
    default:
        break;
    }
    return false;
}

} // namespace Help

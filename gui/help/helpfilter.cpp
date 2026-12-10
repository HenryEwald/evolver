#include "help/helpfilter.h"
#include "help/controlhelp.h"
#include "help/helpcard.h"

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
#include <QToolButton>
#include <QToolTip>

namespace Help {

namespace {
// Controls the hover card and the short tooltip serve. Large areas (the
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
}

HelpFilter::HelpFilter(QWidget *window) : QObject(window), window_(window), card_(new HelpCard(window))
{
    setObjectName("controlHelpFilter");
    hover_.setSingleShot(true);
    hover_.setInterval(HoverDelay);
    leave_.setSingleShot(true);
    leave_.setInterval(LeaveGrace);
    connect(&hover_, &QTimer::timeout, this, [this] {
        QWidget *w = pending_;
        pending_ = nullptr;
        // Not while a button is held (a drag) or a menu is open.
        if (!w || !w->isVisible() || QApplication::mouseButtons() != Qt::NoButton
            || QApplication::activePopupWidget())
            return;
        if (const Entry *e = entryFor(w, false)) open(*e, w, false);
    });
    connect(&leave_, &QTimer::timeout, this, [this] {
        if (!card_ || !card_->isShowing() || card_->underMouse()) return;
        if (card_->control() && card_->control()->underMouse()) return;
        card_->dismiss();
    });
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
    card_->openUrl = openUrl;
    hover_.stop();
    leave_.stop();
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
    if (!entryFor(widget, false)) return false;
    QMenu *menu = nullptr;
    if (auto edit = qobject_cast<QLineEdit *>(widget)) menu = edit->createStandardContextMenu();
    else menu = new QMenu(widget);
    menu->setObjectName("controlHelpContextMenu");
    menu->setAttribute(Qt::WA_DeleteOnClose);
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
        if (!isControl(w) || !w->isEnabled()) return false;
        const Entry *e = entryFor(w, false);
        if (!e || e->shortText.isEmpty()) return false;
        const QString text = e->shortcut.isEmpty() ? e->shortText : e->shortText + " (" + e->shortcut + ")";
        QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(), text, w);
        return true;
    }
    case QEvent::Enter:
        if (card_ && (w == card_ || card_->isAncestorOf(w))) { leave_.stop(); return false; }
        if (card_ && card_->isShowing() && card_->control() == owner(w)) { leave_.stop(); return false; }
        if (isControl(w) && entryFor(w, false)) { pending_ = w; hover_.start(); }
        return false;
    case QEvent::Leave:
        if (w == pending_) { hover_.stop(); pending_ = nullptr; }
        if (card_ && card_->isShowing() && (w == card_ || card_->control() == owner(w))) leave_.start();
        return false;
    case QEvent::Hide:
        if (card_ && card_->isShowing() && card_->control() == w) card_->dismiss();
        return false;
    case QEvent::MouseButtonPress:
        if (w == pending_) { hover_.stop(); pending_ = nullptr; }
        if (card_ && card_->isShowing() && w != card_ && !card_->isAncestorOf(w)) card_->dismiss();
        return false;
    case QEvent::ContextMenu:
        return contextMenu(w, static_cast<QContextMenuEvent *>(event));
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
        return false;
    }
}

} // namespace Help

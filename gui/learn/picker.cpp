// D-297 Task 41: pick a control on screen (see picker.h).
#include "learn/picker.h"

#include "help/controlhelp.h"
#include "help/controllocator.h"
#include "help/helpfilter.h"
#include "ide/feeditor.h"
#include "learn/stepchoices.h"
#include "theme.h"
#include "tutorial/coach.h"
#include "tutorial/lesson.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDockWidget>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QStyle>
#include <QTabBar>
#include <QToolButton>
#include <QWheelEvent>
#include <Qsci/qsciscintillabase.h>

namespace Learn {

namespace {

constexpr int Pad = 3;

class Outline : public QWidget
{
public:
    explicit Outline(QWidget *window) : QWidget(window)
    {
        setObjectName("learnPickOutline");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &colors = Theme::tokens(Theme::current());
        const int line = Tutorial::Coach::highContrast() ? 3 : 2;
        QPainter p(this);
        p.setPen(QPen(colors.window, line + 2));
        p.drawRect(rect().adjusted(2, 2, -3, -3));
        p.setPen(QPen(colors.accent, line));
        p.drawRect(rect().adjusted(2, 2, -3, -3));
    }
};

// A line edit inside a spin box or a list is part of it.
QWidget *whole(QWidget *w)
{
    auto parent = w ? w->parentWidget() : nullptr;
    return qobject_cast<QLineEdit *>(w) && (qobject_cast<QAbstractSpinBox *>(parent) || qobject_cast<QComboBox *>(parent)) ? parent : w;
}

bool isControl(QWidget *w)
{
    return qobject_cast<QAbstractButton *>(w) || qobject_cast<QLineEdit *>(w) || qobject_cast<QAbstractSpinBox *>(w) || qobject_cast<QComboBox *>(w)
        || (qobject_cast<QAbstractSlider *>(w) && !qobject_cast<QScrollBar *>(w)) || qobject_cast<QAbstractItemView *>(w);
}

bool usableEntry(const Help::Entry *e) { return e && !e->object.startsWith("maker"); }

QMenu *buttonMenu(QWidget *w)
{
    if (auto tool = qobject_cast<QToolButton *>(w)) return tool->menu();
    if (auto push = qobject_cast<QPushButton *>(w)) return push->menu();
    return nullptr;
}

// The menu that shows `menu` as one of its items.
QMenu *parentMenu(QMenu *menu)
{
    for (auto o : menu->menuAction()->associatedObjects())
        if (auto parent = qobject_cast<QMenu *>(o); parent && parent->isVisible()) return parent;
    return nullptr;
}

// The open menu at a screen position; the one in front first.
QMenu *menuAt(const QPoint &global)
{
    for (auto m = qobject_cast<QMenu *>(QApplication::activePopupWidget()); m; m = parentMenu(m))
        if (m->isVisible() && m->rect().contains(m->mapFromGlobal(global))) return m;
    return nullptr;
}

QWidget *widgetAt(QWidget *receiver, const QPoint &global)
{
    QWidget *top = QApplication::activePopupWidget() ? menuAt(global) : receiver ? receiver->window() : nullptr;
    if (!top) return nullptr;
    const QPoint pos = top->mapFromGlobal(global);
    if (!top->rect().contains(pos)) return nullptr;
    auto child = top->childAt(pos);
    return child ? child : top;
}

QRect onScreen(QWidget *w)
{
    const QRect r = Help::exposedRect(w);
    return r.isEmpty() ? QRect() : QRect(w->window()->mapToGlobal(r.topLeft()), r.size());
}

} // namespace

Picker::Picker(const Host &host, QObject *parent) : QObject(parent), host_(host)
{
    setObjectName("learnPicker");
    tail_.setSingleShot(true);
    connect(&tail_, &QTimer::timeout, this, [this] { if (!active_) qApp->removeEventFilter(this); });
}

Picker::~Picker()
{
    if (active_) QApplication::restoreOverrideCursor();
    delete outline_.data();
    delete label_.data();
}

void Picker::start(std::function<void(Picked)> done)
{
    cancel();
    tail_.stop();
    if (starting) starting();
    done_ = std::move(done);
    active_ = true;
    passing_ = pressed_ = rightDown_ = tailRelease_ = false;
    chain_.clear();
    level_ = wheel_ = 0;
    unnamed_ = leftOut_ = false;
    hit_ = opener_ = receiver_ = nullptr;
    qApp->installEventFilter(this);   // the last one installed sees each event first
    QApplication::setOverrideCursor(Qt::CrossCursor);
}

void Picker::cancel()
{
    if (active_) finish({});
}

Picked Picker::current() const { return active_ ? chain_.value(level_).what : Picked(); }
QString Picker::labelText() const
{
    auto label = qobject_cast<QLabel *>(label_.data());
    return label && label->isVisible() ? label->text() : QString();
}

void Picker::finish(const Picked &what)
{
    active_ = false;
    tail_.start(QApplication::doubleClickInterval());
    if (outline_) outline_->hide();
    if (label_) label_->hide();
    for (int i = 0; i < 10; ++i) {
        auto menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu || !menu->close()) break;
    }
    QApplication::restoreOverrideCursor();
    const auto done = std::exchange(done_, {});
    if (done) done(what);
}

// ---- Events ------------------------------------------------------------------

bool Picker::tail(QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonDblClick:
        tailRelease_ = true;
        break;
    case QEvent::MouseButtonRelease:
        if (!tailRelease_) return false;
        tailRelease_ = false;
        break;
    case QEvent::ContextMenu:   // follows the release of a right click
        break;
    default:
        return false;
    }
    event->accept();
    return true;
}

bool Picker::eventFilter(QObject *object, QEvent *event)
{
    if (forwarding_ || !object->isWidgetType()) return false;
    if (host_.reportBar && static_cast<QWidget *>(object)->window() == host_.reportBar) return false;
    if (!active_) return tail(event);
    auto w = static_cast<QWidget *>(object);
    switch (event->type()) {
    case QEvent::MouseMove: {
        if (passing_) return false;
        if (!pressed_) hover(w, static_cast<QMouseEvent *>(event)->globalPosition().toPoint());
        // An open menu follows the pointer, so that its submenus open.
        if (qobject_cast<QMenu *>(w) || qobject_cast<QMenuBar *>(w)) return false;
        break;
    }
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick: {
        auto mouse = static_cast<QMouseEvent *>(event);
        if (passing_) return false;
        if (mouse->button() == Qt::RightButton) rightDown_ = true;
        if (mouse->button() != Qt::LeftButton) break;
        const QPoint global = mouse->globalPosition().toPoint();
        hover(w, global);
        ctrlPress_ = mouse->modifiers() & Qt::ControlModifier;
        if (passes(w, global, ctrlPress_)) {
            passing_ = true;
            return false;
        }
        pressed_ = true;
        break;
    }
    case QEvent::MouseButtonRelease: {
        auto mouse = static_cast<QMouseEvent *>(event);
        if (passing_) {
            if (mouse->button() == Qt::LeftButton) {
                passing_ = false;
                refreshSoon();
            }
            return false;
        }
        event->accept();
        if (mouse->button() == Qt::RightButton && rightDown_) finish({});
        else if (mouse->button() == Qt::LeftButton && pressed_) {
            pressed_ = false;
            if (auto menu = menuToOpen(at_, ctrlPress_)) {
                opener_ = whole(hit_);
                menu->popup(opener_->mapToGlobal(QPoint(0, opener_->height())));
            } else if (!chain_.isEmpty()) finish(chain_[level_].what);
        }
        return true;
    }
    case QEvent::Wheel: {
        auto wheel = static_cast<QWheelEvent *>(event);
        event->accept();   // or each parent would get it as well
        if (host_.reportBar || (wheel->modifiers() & Qt::ControlModifier)) {
            scroll(wheel);
            return true;
        }
        hover(w, wheel->globalPosition().toPoint());
        wheel_ += wheel->angleDelta().y();
        const int notches = wheel_ / 120;
        wheel_ %= 120;
        if (notches) step(notches);
        return true;
    }
    case QEvent::ShortcutOverride:
    case QEvent::KeyPress: {
        auto key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_F4 && key->modifiers() & Qt::AltModifier) return false;
        event->accept();   // an accepted override keeps the key from the app's shortcuts
        if (event->type() == QEvent::ShortcutOverride) return true;
        if (key->key() == Qt::Key_Escape) finish({});
        else if (key->key() == Qt::Key_Up) step(1);
        else if (key->key() == Qt::Key_Down) step(-1);
        return true;
    }
    case QEvent::KeyRelease:
    case QEvent::ContextMenu:
    case QEvent::ToolTip:
    case QEvent::WhatsThis:
    case QEvent::QueryWhatsThis:
        break;
    default:
        return false;
    }
    event->accept();
    return true;
}

// Whether a press goes on to the app: what opens a menu or closes one, and
// with Ctrl the tabs and scroll bars.
bool Picker::passes(QWidget *receiver, const QPoint &global, bool ctrl) const
{
    if (qobject_cast<QMenu *>(receiver) && QApplication::activePopupWidget()) {
        auto menu = menuAt(global);
        if (!menu) return true;   // outside: the menu closes
        auto action = menu->actionAt(menu->mapFromGlobal(global));
        return action && action->menu() && action->isEnabled();
    }
    if (auto bar = qobject_cast<QMenuBar *>(hit_.data())) {
        auto action = bar->actionAt(bar->mapFromGlobal(global));
        return action && action->menu();
    }
    if (ctrl || host_.reportBar)
        for (QWidget *p = hit_; p; p = p->isWindow() ? nullptr : p->parentWidget())
            if (qobject_cast<QTabBar *>(p) || qobject_cast<QScrollBar *>(p) || p->objectName() == "workspaceBar") return true;
    return false;
}

QMenu *Picker::menuToOpen(const QPoint &global, bool ctrl) const
{
    QWidget *w = whole(hit_);
    auto menu = leftOut_ || !w || !w->isEnabled() ? nullptr : buttonMenu(w);
    if (!menu || ctrl) return menu;
    auto tool = qobject_cast<QToolButton *>(w);
    if (!tool || tool->popupMode() == QToolButton::InstantPopup) return menu;
    const int arrow = tool->style()->pixelMetric(QStyle::PM_MenuButtonIndicator, nullptr, tool);
    return tool->popupMode() == QToolButton::MenuButtonPopup && tool->mapFromGlobal(global).x() >= tool->width() - arrow ? menu : nullptr;
}

// Ctrl is ours: without it the wheel scrolls instead of zooming the text.
void Picker::scroll(QWheelEvent *wheel)
{
    QWidget *to = whole(widgetAt(receiver_ ? receiver_.data() : host_.window, wheel->globalPosition().toPoint()));
    // Over a value the page scrolls; the value stays.
    while (to && !to->isWindow()
           && (qobject_cast<QAbstractSpinBox *>(to) || qobject_cast<QComboBox *>(to)
               || (qobject_cast<QAbstractSlider *>(to) && !qobject_cast<QScrollBar *>(to))))
        to = to->parentWidget();
    if (!to) return;
    QWheelEvent plain(to->mapFromGlobal(wheel->globalPosition()), wheel->globalPosition(), wheel->pixelDelta(), wheel->angleDelta(),
                      wheel->buttons(), wheel->modifiers() & ~Qt::ControlModifier, wheel->phase(), wheel->inverted(), wheel->source());
    forwarding_ = true;
    QApplication::sendEvent(to, &plain);
    forwarding_ = false;
    refreshSoon();
}

void Picker::refreshSoon()
{
    QTimer::singleShot(30, this, [this] {
        if (active_ && !pressed_ && !passing_ && receiver_) hover(receiver_, at_, true);
    });
}

void Picker::step(int by)
{
    if (chain_.isEmpty()) return;
    level_ = qBound(0, level_ + by, int(chain_.size()) - 1);
    show();
}

// ---- What is under the pointer -----------------------------------------------

void Picker::hover(QWidget *receiver, const QPoint &global, bool again)
{
    if (!again && global == at_ && hit_ && receiver == receiver_ && hit_->isVisible()) return;
    at_ = global;
    receiver_ = receiver;
    hit_ = widgetAt(receiver, global);
    const auto before = chain_;
    chain_.clear();
    unnamed_ = false;
    leftOut_ = hit_ && leaveOut && (hit_ == leaveOut || leaveOut->isAncestorOf(hit_));
    if (hit_ && !leftOut_) collect(hit_, global);
    // The level stays while the pointer moves within the same control.
    bool same = before.size() == chain_.size();
    for (int i = 0; same && i < chain_.size(); ++i) same = before[i].what.target == chain_[i].what.target;
    if (!same) level_ = wheel_ = 0;
    show();
}

void Picker::add(const QString &target, const QString &name, QWidget *window, const QRect &global)
{
    if (target.isEmpty() || global.isEmpty()) return;
    for (const auto &s : std::as_const(chain_)) if (s.what.target == target) return;
    chain_ << Spot{{target, name}, window, global};
}

void Picker::collect(QWidget *hit, const QPoint &global)
{
    if (auto menu = qobject_cast<QMenu *>(hit)) return collectMenu(menu, menu->actionAt(menu->mapFromGlobal(global)));
    if (host_.reportBar) {
        // Navigation clicks pass through, so do not promise a selection.
        if (passes(hit, global, false)) return;
        for (QWidget *w = whole(hit); w; w = w->isWindow() ? nullptr : w->parentWidget()) {
            if (auto entry = host_.help->entryFor(w, false))
                add(entry->id, entry->title, w->window(), onScreen(w));
            else if (chain_.isEmpty() && isControl(w)) unnamed_ = true;
        }
        return;
    }
    addOwnPlace(hit, global);
    for (QWidget *w = whole(hit); w; w = w->parentWidget()) {
        if (const QString target = targetOf(w); !target.isEmpty()) add(target, controlLabel(target), w->window(), onScreen(w));
        else {
            QWidget *row = nullptr;
            // A row counts at the widget under the pointer or at the row itself.
            const QString key = w == whole(hit) || !w->property("inspectorRowKey").isNull() ? rowOf(w, &row) : QString();
            if (!key.isEmpty()) add("evolve.inspector:" + key, key + " (Inspector)", row->window(), onScreen(row));
            else if (w->objectName().startsWith("designParameter_") && w->objectName() != "designParameterRuntime") {
                const QString name = w->objectName().mid(16);
                add("design.parameter:" + name, name + " (design parameter)", w->window(), onScreen(w));
            }
        }
        if (chain_.isEmpty() && isControl(w)) unnamed_ = true;
        if (auto menu = qobject_cast<QMenu *>(w)) return collectMenu(menu, nullptr);   // a widget in a menu
        if (w->isWindow()) break;
    }
}

// The item, the menus that lead to it, then the button the menu belongs to.
void Picker::collectMenu(QMenu *menu, QAction *action)
{
    for (int depth = 0; menu && depth < 10; ++depth) {
        if (action && !action->isSeparator()) {
            const QRect r = menu->actionGeometry(action);
            if (host_.reportBar) {
                if (auto entry = host_.help->entryForAction(action))
                    add(entry->id, entry->title, menu, QRect(menu->mapToGlobal(r.topLeft()), r.size()));
                else unnamed_ = true;
                return;
            }
            const QString target = targetOf(action);
            if (!target.isEmpty()) add(target, controlLabel(target), menu, QRect(menu->mapToGlobal(r.topLeft()), r.size()));
            else if (depth == 0) unnamed_ = true;
        }
        action = menu->menuAction();
        menu = parentMenu(menu);
    }
    if (host_.reportBar) return;
    for (QWidget *w = opener_; w; w = w->isWindow() ? nullptr : w->parentWidget())
        if (const QString target = targetOf(w); !target.isEmpty()) add(target, controlLabel(target), w->window(), onScreen(w));
}

// The line of the Editor or the Design shape, inside the area that shows it.
bool Picker::addOwnPlace(QWidget *hit, const QPoint &global)
{
    if (auto editor = host_.editor ? host_.editor() : nullptr; editor && hit == editor->viewport()) {
        const QPoint pos = hit->mapFromGlobal(global);
        const long at = editor->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMPOINT, (unsigned long)pos.x(), (long)pos.y());
        const long line = editor->SendScintilla(QsciScintillaBase::SCI_LINEFROMPOSITION, (unsigned long)at);
        const long start = editor->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE, (unsigned long)line);
        const int top = int(editor->SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION, 0UL, start));
        const int height = int(editor->SendScintilla(QsciScintillaBase::SCI_TEXTHEIGHT, (unsigned long)line))
            * int(editor->SendScintilla(QsciScintillaBase::SCI_WRAPCOUNT, (unsigned long)line));
        const QRect box(0, top, hit->width(), height);
        if (!box.contains(pos)) return false;   // below the last line
        const QRect shown = box.intersected(hit->rect());
        add("editor.line:" + QString::number(line + 1), QString("Line %1 (Editor)").arg(line + 1), hit->window(),
            QRect(hit->mapToGlobal(shown.topLeft()), shown.size()));
        return true;
    }
    QString name;
    QRect rect;
    if (hit->objectName() != "modelViewport" || !host_.shapeAt || !host_.shapeAt(global, &name, &rect)) return false;
    add("feature:" + name, name + " (Design shape)", hit->window(), rect);
    return true;
}

// A name counts only when a tutorial would find this control by it, not
// another one that has the same name.
QString Picker::targetOf(QWidget *w) const
{
    const QString workspace = host_.help->workspace ? host_.help->workspace() : QString();
    const auto here = [&](const Tutorial::TargetInfo &t) { return t.workspace.isEmpty() || !t.workspace.compare(workspace, Qt::CaseInsensitive); };
    const auto found = [&](QWidget *c) { return c == w; };
    if (!w->objectName().isEmpty())
        for (const auto &t : Tutorial::targets()) {
            if (t.objectName != w->objectName() || !here(t)) continue;
            QWidget *fallback = nullptr;
            auto *c = Tutorial::Coach::namedTarget(host_.window, t.objectName, false, &fallback);
            if (found(c ? c : fallback)) return t.id;
        }
    if (auto tool = qobject_cast<QToolButton *>(w); tool && tool->defaultAction())
        if (const QString target = targetOf(tool->defaultAction()); !target.isEmpty()) return target;
    const auto *e = host_.help->entryFor(w, false);
    if (!usableEntry(e) || !found(Help::locate(host_.window, QString(), e->id).widget)) return {};
    const auto *named = Tutorial::findTarget(e->id);
    return named ? named->id : "control:" + e->id;
}

QString Picker::targetOf(QAction *action) const
{
    if (!action->objectName().isEmpty())
        for (const auto &t : Tutorial::targets()) if (t.objectName == action->objectName()) return t.id;
    const auto *e = host_.help->entryForAction(action);
    if (!usableEntry(e)) return {};
    return Tutorial::findTarget(e->id) ? e->id : "control:" + e->id;
}

// The Inspector row of a value or of its caption, by the first key that leads
// back to it: two bodies have the same captions.
QString Picker::rowOf(QWidget *hit, QWidget **row) const
{
    auto dock = host_.window->findChild<QDockWidget *>("inspector");
    if (!dock || !dock->isAncestorOf(hit) || !hit->parentWidget()) return {};
    auto form = qobject_cast<QFormLayout *>(hit->parentWidget()->layout());
    if (!form) return {};
    QWidget *field = hit;
    auto title = qobject_cast<QLabel *>(form->labelForField(hit));
    if (!title)
        for (int i = 0; i < form->rowCount(); ++i) {
            auto label = form->itemAt(i, QFormLayout::LabelRole), value = form->itemAt(i, QFormLayout::FieldRole);
            if (label && label->widget() == hit && value && value->widget()) {
                field = value->widget();
                title = qobject_cast<QLabel *>(hit);
            }
        }
    QStringList keys;
    if (title && title->text().endsWith(':')) keys << title->text().chopped(1);
    if (field->objectName().startsWith("parameter_")) keys.prepend(field->objectName().mid(10));
    else if (!field->objectName().isEmpty()) keys << field->objectName();
    const auto all = dock->findChildren<QWidget *>();
    for (const auto &key : std::as_const(keys))
        for (auto c : all) {
            if (!c->isVisible() || !Tutorial::Coach::inspectorTarget(c, key)) continue;
            if (c != field) break;   // another row answers to this key
            *row = field;
            return key;
        }
    return {};
}

// ---- The outline and its label -----------------------------------------------

void Picker::show()
{
    const Spot spot = chain_.value(level_);
    if (spot.window && !spot.rect.isEmpty()) {
        if (!outline_) outline_ = new Outline(spot.window);
        else if (outline_->parentWidget() != spot.window) outline_->setParent(spot.window);
        const QRect r(spot.window->mapFromGlobal(spot.rect.topLeft()), spot.rect.size());
        outline_->setGeometry(r.adjusted(-Pad, -Pad, Pad, Pad).intersected(spot.window->rect()));
        outline_->show();
        outline_->raise();
    } else if (outline_) outline_->hide();

    QString text = spot.what.name;
    if (leftOut_) text = "The tutorial maker is not part of a tutorial";
    else if (unnamed_ && level_ == 0) text = "This control has no name yet" + (text.isEmpty() ? QString() : "\nClick to choose " + text + " around it");
    if (text.isEmpty()) {
        if (label_) label_->hide();
        return;
    }
    auto label = static_cast<QLabel *>(label_.data());
    if (!label) {
        // A window of its own: a menu is too small to hold it.
        label = new QLabel(host_.window, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus);
        label->setObjectName("learnPickLabel");
        label->setAttribute(Qt::WA_ShowWithoutActivating);
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
        label->setTextFormat(Qt::PlainText);
        label_ = label;
    }
    const auto &colors = Theme::tokens(Theme::current());
    const QString style = QString("QLabel#learnPickLabel { background: %1; color: %2; border: 1px solid %3; padding: 4px 8px; }")
                              .arg(colors.raised.name(), colors.text.name(), colors.accent.name());
    if (label->styleSheet() != style) label->setStyleSheet(style);
    label->setText(text);
    label->adjustSize();
    auto screen = QGuiApplication::screenAt(at_);
    const QRect area = screen ? screen->availableGeometry() : host_.reportBar ? host_.window->frameGeometry()
                                                                                 : host_.window->screen()->availableGeometry();
    QPoint pos = at_ + QPoint(16, 20);
    if (pos.x() + label->width() > area.right()) pos.setX(at_.x() - 16 - label->width());
    if (pos.y() + label->height() > area.bottom()) pos.setY(at_.y() - 12 - label->height());
    label->move(qMax(area.left(), pos.x()), qMax(area.top(), pos.y()));
    label->show();
}

} // namespace Learn

#include "assist/agentoverlay.h"
#include "help/controlhelp.h"
#include "ide/feeditor.h"
#include "theme.h"
#include "tutorial/coach.h"
#include <QAbstractButton>
#include <QAction>
#include <QDockWidget>
#include <QHash>
#include <QSet>
#include <QMenu>
#include <QStackedWidget>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <Qsci/qsciscintillabase.h>

namespace Assist {

namespace {

constexpr int RefreshMs = 200;

QString capitalised(const QString &s)
{
    return s.isEmpty() ? s : s.left(1).toUpper() + s.mid(1);
}

// Whether the control shows on screen: visible, in its window, with some of
// it not covered (a control in a hidden dock tab is visible but unexposed).
bool exposedIn(QWidget *c)
{
    return c && c->isVisible() && !c->visibleRegion().isEmpty();
}

QRect windowRect(QWidget *c)
{
    const QRect visible = c->visibleRegion().boundingRect();
    if (visible.isEmpty()) return QRect();
    const QRect r(c->mapTo(c->window(), visible.topLeft()), visible.size());
    return r.intersected(c->window()->rect());
}

bool matchesAction(QAction *a, const QString &object)
{
    if (!a) return false;
    const QString name = a->objectName();
    if (name == object || name == "action_" + object) return true;
    for (const char *key : {"navigationId", "contextId"})
        if (a->property(key).toString() == object) return true;
    return false;
}

} // namespace

AgentOverlay::AgentOverlay(const Host &host) : QObject(host.window), host_(host)
{
    refreshTimer_.setInterval(RefreshMs);
    connect(&refreshTimer_, &QTimer::timeout, this, [this] { refresh(); });
    clearTimer_.setSingleShot(true);
    connect(&clearTimer_, &QTimer::timeout, this, [this] { clear(); });
}

AgentOverlay::~AgentOverlay()
{
    for (const auto &layer : layers_) delete layer.data();
}

QString AgentOverlay::title(const QString &id) const
{
    if (const auto *e = Help::find(id)) return e->title;
    return id.section(':', 1);
}

QWidget *AgentOverlay::findControl(const QString &object, bool *exposed) const
{
    // As the help filter resolves a widget, in reverse: the object name,
    // then a tool button's action, then any widget showing the action. An
    // exposed match wins over one in a covered dock tab or hidden panel.
    QWidget *fallback = nullptr;
    auto consider = [&](QWidget *c) {
        if (exposedIn(c)) return true;
        if (!fallback) fallback = c;
        return false;
    };
    QWidget *w = host_.window;
    if (!w) return nullptr;
    *exposed = true;
    if (auto *c=Tutorial::Coach::namedTarget(w,object,false,&fallback)) return c;
    // FIX-068: a generated-id field names its catalog object in a property.
    for (auto *c : w->findChildren<QWidget *>())
        if (c->property(Help::HelpObjectProperty).toString() == object && consider(c)) return c;
    for (auto *b : w->findChildren<QToolButton *>())
        if (matchesAction(b->defaultAction(), object) && consider(b)) return b;
    for (auto *a : w->findChildren<QAction *>()) {
        if (!matchesAction(a, object)) continue;
        for (auto *o : a->associatedObjects()) {
            QWidget *c = nullptr;
            if (auto *bar = qobject_cast<QToolBar *>(o)) c = bar->widgetForAction(a);
            else if (auto *ow = qobject_cast<QWidget *>(o); ow && !qobject_cast<QMenu *>(ow)) c = ow;
            if (c && consider(c)) return c;
        }
    }
    *exposed = false;
    return fallback;
}

QString AgentOverlay::whereOf(QWidget *widget, const QString &workspace) const
{
    // Outermost first: the workspace, then each dock and tab the control is in.
    QStringList parts;
    for (QWidget *w = widget; w && w != host_.window; w = w->parentWidget()) {
        if (auto *dock = qobject_cast<QDockWidget *>(w)) {
            if (!dock->windowTitle().isEmpty()) parts.prepend(dock->windowTitle());
        } else if (auto *stack = qobject_cast<QStackedWidget *>(w->parentWidget())) {
            if (auto *tabs = qobject_cast<QTabWidget *>(stack->parentWidget())) {
                const int i = tabs->indexOf(w);
                if (i >= 0 && !tabs->tabText(i).isEmpty()) parts.prepend(QString(tabs->tabText(i)).remove('&'));
            }
        }
        if (w->isWindow() && w != host_.window && !w->windowTitle().isEmpty() && !qobject_cast<QDockWidget *>(w))
            parts.prepend(w->windowTitle());
    }
    if (workspace != "global" && !workspace.isEmpty()) parts.prepend(capitalised(workspace));
    return parts.join(" > ");
}

AgentOverlay::Resolved AgentOverlay::resolveInspector(const QString &key) const
{
    // As a lesson's evolve.inspector:KEY: a row by its caption ("Total
    // energy"), a published parameter's field ("aa") or a row object name.
    Resolved r;
    auto *dock = host_.window->findChild<QDockWidget *>("inspector");
    QWidget *root = dock ? static_cast<QWidget *>(dock) : host_.window;
    QWidget *fallback = nullptr;
    for (auto *c : root->findChildren<QWidget *>()) {
        if (!Tutorial::Coach::inspectorTarget(c,key)) continue;
        if (exposedIn(c)) {
            r.widget = c;
            break;
        }
        if (!fallback) fallback = c;
    }
    if (!r.widget) r.widget = fallback;
    r.where = r.widget ? whereOf(r.widget, "evolve") : QString("Evolve > Inspector");
    if (r.widget && exposedIn(r.widget)) r.rect = windowRect(r.widget);
    r.visible = !r.rect.isEmpty();
    return r;
}

AgentOverlay::Resolved AgentOverlay::resolveEditorRange(const QString &range) const
{
    Resolved r;
    r.where = "Editor";
    bool okFrom = false, okTo = true;
    const long from = range.section('-', 0, 0).toLong(&okFrom);
    long to = from;
    if (range.contains('-')) to = range.section('-', 1).toLong(&okTo);
    auto *editor = host_.editor ? host_.editor() : nullptr;
    if (!editor || !okFrom || !okTo || from < 1 || to < from) return r;
    auto *vp = editor->viewport();
    r.widget = vp;
    if (!exposedIn(vp)) return r;
    const long lines = editor->SendScintilla(QsciScintillaBase::SCI_GETLINECOUNT);
    if (from > lines) return r;
    // Recomputed on every refresh, so the box follows scrolling, wrapping
    // and zoom as a lesson's editor.line target does.
    auto lineTop = [&](long line) {
        const long pos = editor->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE, (unsigned long)line);
        return int(editor->SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION, 0UL, pos));
    };
    const long last = qMin(to, lines) - 1;
    const int top = lineTop(from - 1);
    const int bottom = lineTop(last) + int(editor->SendScintilla(QsciScintillaBase::SCI_TEXTHEIGHT, (unsigned long)last));
    const QRect box = QRect(0, top, vp->width(), bottom - top).intersected(vp->visibleRegion().boundingRect());
    if (box.isEmpty()) return r;
    r.rect = QRect(vp->mapTo(vp->window(), box.topLeft()), box.size());
    r.visible = true;
    return r;
}

AgentOverlay::Resolved AgentOverlay::resolve(const QString &id) const
{
    Resolved r;
    if (!host_.window) return r;
    if (id.startsWith(QLatin1String("evolve.inspector:"))) return resolveInspector(id.mid(17));
    if (id.startsWith(QLatin1String("editor.range:"))) return resolveEditorRange(id.mid(13));
    if (id.startsWith(QLatin1String("design.feature:"))) {
        r.where = "Design > Design view";
        const QRect f = host_.featureRect ? host_.featureRect(id.mid(15).trimmed()) : QRect();
        if (f.isValid() && host_.window->rect().intersects(f)) {
            r.widget = host_.window;
            r.rect = f.intersected(host_.window->rect());
            r.visible = true;
        }
        return r;
    }
    const auto *e = Help::find(id);
    if (!e) return r;
    bool exposed = false;
    QWidget *c = findControl(e->object, &exposed);
    r.widget = c;
    r.where = c ? whereOf(c, e->workspace) : capitalised(e->workspace == "global" ? QString() : e->workspace);
    if (c && exposed) r.rect = windowRect(c);
    r.visible = !r.rect.isEmpty();
    return r;
}

QList<QPair<const Help::Entry *, AgentOverlay::Resolved>> AgentOverlay::exposedEntries(const QString &workspace) const
{
    // Index the exposed widgets once, by object name and by the names
    // matchesAction accepts for the action a widget shows, then look each
    // entry's object up in the same order as findControl.
    QList<QPair<const Help::Entry *, Resolved>> out;
    QWidget *w = host_.window;
    if (!w) return out;
    QHash<QString, QWidget *> byName, byAction;
    auto addAction = [&](QAction *a, QWidget *c) {
        QStringList keys{a->objectName()};
        if (keys[0].startsWith(QLatin1String("action_"))) keys << keys[0].mid(7);
        for (const char *key : {"navigationId", "contextId"}) keys << a->property(key).toString();
        for (const auto &k : keys)
            if (!k.isEmpty() && !byAction.contains(k)) byAction.insert(k, c);
    };
    for (auto *c : w->findChildren<QWidget *>()) {
        if (!exposedIn(c)) continue;
        if (!c->objectName().isEmpty() && !byName.contains(c->objectName())) byName.insert(c->objectName(), c);
        // FIX-068: the first exposed field of a generated-id family stands for it.
        const QString help = c->property(Help::HelpObjectProperty).toString();
        if (!help.isEmpty() && !byName.contains(help)) byName.insert(help, c);
        if (auto *b = qobject_cast<QToolButton *>(c); b && b->defaultAction()) addAction(b->defaultAction(), b);
    }
    for (auto *a : w->findChildren<QAction *>())
        for (auto *o : a->associatedObjects()) {
            QWidget *c = nullptr;
            if (auto *bar = qobject_cast<QToolBar *>(o)) c = bar->widgetForAction(a);
            else if (auto *ow = qobject_cast<QWidget *>(o); ow && !qobject_cast<QMenu *>(ow)) c = ow;
            if (c && exposedIn(c)) addAction(a, c);
        }
    QSet<QWidget *> seen;
    for (const auto &e : Help::catalog()) {
        if (e.workspace != workspace && e.workspace != "global") continue;
        QWidget *c = byName.value(e.object);
        if (!c) c = byAction.value(e.object);
        if (!c || seen.contains(c)) continue;
        seen.insert(c);
        Resolved r;
        r.widget = c;
        r.rect = windowRect(c);
        r.where = whereOf(c, e.workspace);
        r.visible = !r.rect.isEmpty();
        if (r.visible) out.append({&e, r});
    }
    return out;
}

void AgentOverlay::highlight(const QStringList &ids, const QMap<QString, int> &numbers)
{
    QList<Item> kept;
    for (const auto &item : items_)
        if (item.callout) kept << item;
    for (const auto &id : ids) {
        Item item;
        item.id = id;
        item.number = numbers.value(id);
        if (item.number > 0) item.title = title(id);
        kept << item;
    }
    items_ = kept;
    changed();
}

void AgentOverlay::callout(const QString &id, const QString &title, const QString &text, const QString &placement)
{
    for (int i = items_.size() - 1; i >= 0; --i)
        if (items_[i].callout && items_[i].id == id) items_.removeAt(i);
    // The marker number: the target's highlight number, else the next free one.
    int number = 0, highest = 0;
    for (const auto &other : items_) {
        if (!other.callout && other.id == id && other.number > 0) number = other.number;
        highest = qMax(highest, other.number);
    }
    Item item;
    item.id = id;
    item.number = number > 0 ? number : highest + 1;
    item.callout = true;
    item.title = title.isEmpty() ? this->title(id) : title;
    item.text = text;
    item.placement = placement.isEmpty() ? QString("auto") : placement;
    items_ << item;
    changed();
}

void AgentOverlay::clear(int afterMs)
{
    if (afterMs > 0) {
        clearTimer_.start(afterMs);
        return;
    }
    clearTimer_.stop();
    refreshTimer_.stop();
    items_.clear();
    for (const auto &layer : layers_)
        if (layer) {
            layer->setScene({}, {}, Tutorial::Coach::ScrimPolicy::None);
            layer->hide();
        }
}

void AgentOverlay::changed()
{
    clearTimer_.stop();
    refresh();
    if (items_.isEmpty()) refreshTimer_.stop();
    else if (!refreshTimer_.isActive()) refreshTimer_.start();
}

Tutorial::Coach *AgentOverlay::layer(QWidget *window) const
{
    return layers_.value(window).data();
}

Tutorial::Coach *AgentOverlay::layerFor(QWidget *window)
{
    auto layer = layers_.value(window);
    if (!layer) {
        layer = new Tutorial::Coach(window);
        layer->setObjectName("agentOverlay");
        layers_.insert(window, layer);
    }
    // The agent accent, re-read each time so a theme switch follows.
    const QColor accent = Theme::tokens(Theme::current()).agentAccent;
    if (layer->palette().color(QPalette::Highlight) != accent) {
        QPalette p = layer->palette();
        p.setColor(QPalette::Highlight, accent);
        p.setColor(QPalette::HighlightedText, Theme::readableOn(accent));
        layer->setPalette(p);
    }
    return layer;
}

void AgentOverlay::refresh()
{
    using Coach = Tutorial::Coach;
    struct Scene { QList<Coach::Ring> rings; QList<Coach::Note> notes; };
    QMap<QWidget *, Scene> scenes;
    int highlights = 0;
    for (const auto &item : items_)
        if (!item.callout) ++highlights;
    for (const auto &item : items_) {
        const Resolved r = resolve(item.id);
        if (!r.visible || !r.widget) continue;
        Scene &s = scenes[r.widget->window()];
        if (item.callout) {
            s.notes << Coach::Note{r.rect, item.number, item.title, item.text, item.placement};
            s.rings << Coach::Ring{r.rect, 0, false};
            continue;
        }
        s.rings << Coach::Ring{r.rect, item.number, highlights == 1};
        if (item.number > 0) s.notes << Coach::Note{r.rect, item.number, item.title, QString(), "auto"};
    }
    for (auto it = layers_.begin(); it != layers_.end(); ++it)
        if (it.value() && !scenes.contains(it.key())) it.value()->hide();
    for (auto it = scenes.begin(); it != scenes.end(); ++it) {
        auto *layer = layerFor(it.key());
        layer->setTagContext(true,{},Coach::controlRects(it.key()));
        layer->setScene(it->rings, it->notes, Coach::ScrimPolicy::None);
        layer->show();
        layer->raise();   // above a lesson's coach in the same window
    }
}

} // namespace Assist

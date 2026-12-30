#include "assist/agentoverlay.h"
#include "help/controlhelp.h"
#include "help/controllocator.h"
#include "ide/feeditor.h"
#include "theme.h"
#include "tutorial/coach.h"
#include <QAction>
#include <QDockWidget>
#include <QHash>
#include <QSet>
#include <QMenu>
#include <QToolBar>
#include <QToolButton>
#include <Qsci/qsciscintillabase.h>

namespace Assist {

namespace {

constexpr int RefreshMs = 200;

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
        if (Help::exposed(c)) {
            r.widget = c;
            break;
        }
        if (!fallback) fallback = c;
    }
    if (!r.widget) r.widget = fallback;
    r.where = r.widget ? Help::whereOf(host_.window, r.widget, "evolve") : QString("Evolve > Inspector");
    if (r.widget && Help::exposed(r.widget)) r.rect = Help::exposedRect(r.widget);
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
    if (!Help::exposed(vp)) return r;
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
    const Help::Located found = Help::locate(host_.window, QString(), id);
    r.widget = found.widget;
    r.rect = found.rect;
    r.where = found.where;
    r.visible = found.visible;
    return r;
}

QList<QPair<const Help::Entry *, AgentOverlay::Resolved>> AgentOverlay::exposedEntries(const QString &workspace) const
{
    // Index the exposed widgets once, by object name and by the names
    // Help::findControl accepts for the action a widget shows, then look each
    // entry's object up in the same order as Help::findControl.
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
        if (!Help::exposed(c)) continue;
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
            if (c && Help::exposed(c)) addAction(a, c);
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
        r.rect = Help::exposedRect(c);
        r.where = Help::whereOf(host_.window, c, e.workspace);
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

#pragma once
// D-258 Task 7: when the control help appears. An application event filter
// installed by Shell:
//   - hover on a catalogued control shows its name. A disabled control keeps
//     its tooltip with the engine's reason.
//   - holding the right mouse button opens the help card with keyboard focus.
//   - F1 opens the card for the focused control (or the highlighted menu
//     item). The Editor's text keeps its own F1 (manual at the caret).
//   - "Help on this control" in a control's context menu, and in the menus
//     Shell builds itself (addHelpItem).
// A widget resolves to an entry by its object name first, then by its
// "helpObject" property (FIX-068), then by the id of its QAction (ribbon
// buttons, menu items), then, for F1 and the context
// menu only, by its parents. When two workspaces describe the same object
// name, the current workspace's entry wins.
#include <QObject>
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <functional>

class QAction;
class QContextMenuEvent;
class QMenu;
class QWidget;

namespace Help {

struct Entry;
class HelpCard;

class HelpFilter : public QObject
{
public:
    static constexpr int HoldDuration = 800;

    // `window` is the top-level window the card belongs to.
    explicit HelpFilter(QWidget *window);

    // The current workspace ("evolve", "design", "editor"), for entries that
    // share an object name.
    std::function<QString()> workspace;
    // Copied to the card each time it opens (see HelpCard).
    std::function<void(const QString &id)> onAskAgent, onReportBroken, onLearn;
    std::function<bool(const QString &url)> openUrl;
    // D-275 Task 24: more items for a control's context menu (Show in
    // Settings, Reset to default). `extends` says whether `addItems` adds any.
    std::function<bool(QWidget *)> extends;
    std::function<void(QMenu *, QWidget *)> addItems;

    // The card, a child of the window that holds the control it explains
    // (the main window or a dialog). Null only after that dialog closed.
    HelpCard *card() const;
    // The entry for this widget, or null. `parents` also tries its ancestors.
    const Entry *entryFor(QWidget *widget, bool parents, QWidget **matched = nullptr) const;
    const Entry *entryForAction(QAction *action) const;
    // Opens the card for a widget (F1, the context menu, verification).
    bool showHelp(QWidget *widget, bool takeFocus);
    // Adds "Help on this control" for `widget` to a menu Shell builds; nothing
    // when the widget has no entry.
    QAction *addHelpItem(QMenu *menu, QWidget *widget);
protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    const Entry *resolve(const QString &name) const;
    bool contextMenu(QWidget *widget, QContextMenuEvent *event);
    void open(const Entry &entry, QWidget *control, bool takeFocus);
    void stopHold();

    QWidget *window_;
    QPointer<HelpCard> card_;
    QPointer<QWidget> holdTarget_, indicator_, deferredMenu_;
    QElapsedTimer heldFor_;
    QTimer hold_;
    bool suppressMouseMenu_ = false;
};

} // namespace Help

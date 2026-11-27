#pragma once
// D-244: Evolve's panel rail and bottom drawer strip.
//
// The rail is a fixed list of labelled selectors for the existing right-hand
// docks: Inspector, Evolution, Mesh and Selection first, then a list that
// scrolls on its own (Model, Display, Advanced Analysis, Files, Checkpoints).
// The strip on the window's bottom edge keeps Console and History selectors
// and the two collapse controls. Both drive the existing QDockWidget
// instances and their actions, so Window toggles, floating panels, saved
// layouts and Reset layout keep working; only one docked panel and one
// docked drawer pane are open at a time, which removes Qt's dock tab bars.
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>

class Shell;
class QDockWidget;
class QAbstractButton;
class QPushButton;
class QScrollArea;
class QTabBar;
class QToolBar;
class QToolButton;
class QWidget;

class WorkspaceChrome : public QObject {
public:
    explicit WorkspaceChrome(Shell &shell);
    // The central widget: the shell's page stack with the rail at its right.
    // Called once, before the window is shown, so no GL widget is reparented
    // after it is exposed.
    QWidget *wrap(QWidget *pages);
    // Dock object names in selector order.
    static QStringList primaryPanels();
    static QStringList secondaryPanels();
    static QStringList drawerPanes();
    // Connects the docks that exist now; safe to call again.
    void bind();
    // One open docked panel per dock area and one open docked drawer pane.
    // preferCurrentTab keeps each tab group's current tab (a restored or
    // migrated layout); otherwise the most recently opened pane is kept.
    void normalize(bool preferCurrentTab);
    // After restoreState: normalize, clamp floating panels to a screen and
    // apply saved selector choices.
    void restored(const QJsonObject &saved=QJsonObject());
    // Hides the rail and strip before leaving Evolve (QA-007 ordering).
    void prepare(bool evolve);
    // Shows the rail and strip in Evolve only and refreshes their states.
    void sync();
    void openPanel(QDockWidget *dock);
    void openDrawer(QDockWidget *dock);
    void setPanelCollapsed(bool collapsed);
    void setDrawerCollapsed(bool collapsed);
    bool panelCollapsed() const;
    bool drawerCollapsed() const;
    QDockWidget *activePanel() const;
    QDockWidget *activeDrawer() const;
    QAbstractButton *selector(const QString &dockName) const { return rows.value(dockName); }
    QWidget *rail() const { return railFrame; }
    // The strip's selectors and collapse controls are actions, so they also
    // stand in the Window menu (Window > Drawer) with the same state.
    void addToMenu(class QMenu *window);
    QToolBar *strip() const { return drawerBar; }
    // Saved with a workspace document: the remembered selector choices.
    QJsonObject state() const;
protected:
    bool eventFilter(QObject *object,QEvent *event) override;
private:
    QDockWidget *dock(const QString &name) const;
    bool evolve() const;
    bool onTop(QDockWidget *dock) const;
    QTabBar *tabBarOf(QDockWidget *dock,int *index=nullptr) const;
    void exclusive(const QStringList &names,QDockWidget *keep,bool preferCurrentTab);
    void clearArea(const QStringList &names,QDockWidget *keep);
    QPushButton *makeRow(const QString &name,const QString &title,const QString &icon,QWidget *parent);
    QToolButton *makeStripButton(class QAction *action,const QString &objectName,const QString &text,const QString &icon);
    void opened(QDockWidget *dock);
    void park(QDockWidget *dock);
    bool isParked(QDockWidget *dock) const;
    void schedule();
    void refresh();
    void fitRail();
    // On a short window or screen (Responsive::shortWindow, the threshold of
    // Design's compact ribbon) the rail's rows and margins tighten, so Evolve
    // with the Console still fits a 1366x768 screen at 150% (911x512 px).
    void setCompactRail(bool on);
    bool compactRail=false;
    QList<QAbstractButton *> siblings(QAbstractButton *button) const;

    Shell &shell;
    QWidget *railFrame=nullptr;
    QScrollArea *secondary=nullptr;
    QToolBar *drawerBar=nullptr;
    QToolButton *panelToggle=nullptr, *drawerToggle=nullptr;
    QList<class QAction *> stripActions;
    QHash<QString,QAbstractButton *> rows;
    QHash<QDockWidget *,quint64> openedAt;
    QList<QPointer<QDockWidget>> bound;
    QList<QPointer<QTabBar>> watchedTabs;
    QList<QPointer<QDockWidget>> collapsedPanels;
    // Docks this class hid to keep one pane open: the counterpart of a
    // background tab. raise() on one opens it, as raise() on a tab did.
    QList<QPointer<QDockWidget>> parked;
    QString lastPanel="inspector", lastDrawer="console";
    quint64 sequence=0;
    bool pending=false, normalizing=false, preparing=false, raising=false;
};

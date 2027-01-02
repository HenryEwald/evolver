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
#include <functional>

class Shell;
class QDockWidget;
class QAbstractButton;
class QPushButton;
class QScrollArea;
class QTabBar;
class QToolBar;
class QToolButton;
class QWidget;
class SelectionIndicator;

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
    // D-252 QoL 6: opens the remembered panel and drawer pane at startup.
    void restoreRemembered();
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
    // D-252 QoL 5: sizes a double-clicked separator restores.
    static constexpr int DefaultPanelWidth=360, DefaultDrawerHeight=180;
    QDockWidget *activePanel() const;
    QDockWidget *activeDrawer() const;
    QAbstractButton *selector(const QString &dockName) const { return rows.value(dockName); }
    QWidget *rail() const { return railFrame; }
    // Critique F6 (2026-12-11): the rail is off by default; each panel's
    // title is its switch. Window > Panel rail brings the rail back.
    bool railEnabled() const { return railVisible; }
    void setRailEnabled(bool on);
    // The strip's selectors and collapse controls are actions, so they also
    // stand in the Window menu (Window > Drawer) with the same state.
    void addToMenu(class QMenu *window);
    QToolBar *strip() const { return drawerBar; }
    // Saved with a workspace document: the remembered selector choices.
    QJsonObject state() const;
    // D-252 S3/S4: the rail's travelling accent edge and the drawer's line.
    // D-310: with no model loaded the model tree, panel and drawer have nothing
    // to show, so they shrink to slim tabs at the edges; the arrangement comes
    // back with the model. enableStart is called once the default layout is
    // recorded; updateStart follows the engine.
    void enableStart() { startEnabled=true; updateStart(); }
    void updateStart();
    bool startMode() const { return starting; }
    SelectionIndicator *railEdge() const { return edge; }
    SelectionIndicator *drawerLine() const { return line; }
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
    void positionDrawerHeader();
    void setTreeCollapsed(bool collapsed);
    void fitRail();
    // On a short window or screen (Responsive::shortWindow, the threshold of
    // Design's compact ribbon) the rail's rows and margins tighten, so Evolve
    // with the Console still fits a 1366x768 screen at 150% (911x512 px).
    void setCompactRail(bool on);
    bool compactRail=false;
    QList<QAbstractButton *> siblings(QAbstractButton *button) const;

    // D-313: runs open() and brings the dock in at its remembered size.
    void growDock(QDockWidget *dock,Qt::Orientation orientation,int size,const std::function<void()> &open);
    void resetDock(QDockWidget *dock,Qt::Orientation orientation,int size);
    void sizeArea(Qt::Orientation orientation,int from,int size,int ms);
    // Runs swap with the outgoing pane crossfading over the incoming one.
    void swapPane(QDockWidget *outgoing,const std::function<void()> &swap);
    SelectionIndicator *edge=nullptr, *line=nullptr;
    int panelWidth=0, drawerHeight=0;
    // D-252: the rows the rail edge and drawer line last marked.
    QPointer<QAbstractButton> railShown, drawerShown;

    void enterStart();
    void leaveStart();
    void showEdgeTabs();
    QList<QDockWidget *> panelAreaDocks() const;
    bool startEnabled=false, starting=false;
    // What was open before the tabs took over and the user has not changed.
    bool keptTree=false;
    QPointer<QDockWidget> keptPanel, keptDrawer;
    int keptTreeWidth=0, keptPanelWidth=0, keptDrawerHeight=0;
    QWidget *treeEdge=nullptr, *panelEdge=nullptr;
    QToolButton *treeTab=nullptr, *panelTab=nullptr;

    Shell &shell;
    QWidget *railFrame=nullptr;
    bool railVisible=false;
    QAction *railAction=nullptr;
    void addPanelSwitch(QDockWidget *dock);
    QScrollArea *secondary=nullptr;
    QToolBar *drawerBar=nullptr, *drawerHost=nullptr;
    class DockTitle *drawerTitle=nullptr;
    QToolButton *drawerToggle=nullptr, *treeToggle=nullptr;
    QAction *panelAction=nullptr, *treeAction=nullptr;
    int treeWidth=230;
    bool treeCollapsed=false;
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

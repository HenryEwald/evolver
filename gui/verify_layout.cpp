// Phase 22: DPI and layout. Run by the usability route in child processes
// with QT_SCALE_FACTOR set; checks that visible controls are not clipped and
// that the console stays usable, and saves a screenshot per scale.
#include "verify_workspacecommon.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QAbstractButton>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QMenuBar>
#include <QPushButton>
#include <QScreen>
#include <QTabBar>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QWindow>
#include <QComboBox>
#include <QtTest/QTest>

int verifyLayout(Shell &shell,Engine &active,const QString &,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok;
    };
    QElapsedTimer t; t.start();
    while(!(active.ready && !active.busy()) && t.elapsed()<30000) QTest::qWait(20);
    check(active.ready,"real engine ready");
    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real Qt window exposed off desktop");
    const double ratio=shell.devicePixelRatioF();
    log<<"scale "<<qgetenv("QT_SCALE_FACTOR")<<" devicePixelRatio "<<ratio<<" window "<<shell.width()<<"x"<<shell.height()<<'\n';
    QTest::qWait(500);
    const auto docks=shell.findChildren<QDockWidget *>();
    QMap<QDockWidget *,Qt::DockWidgetArea> areas;
    QMap<QDockWidget *,QList<QDockWidget *>> originalTabs;
    QMap<QDockWidget *,bool> hidden;
    for(auto dock : docks) {
        areas.insert(dock,shell.dockWidgetArea(dock));
        originalTabs.insert(dock,shell.tabifiedDockWidgets(dock));
        hidden.insert(dock,dock->isHidden());
    }
    auto mode=WorkspaceEvidence::selector(shell);
    if(mode) mode->setCurrentIndex(1);
    shell.consoleDock->setFloating(true);
    shell.consoleDock->hide();
    shell.inspectorDock->setFloating(true);
    shell.modelDock->hide();
    auto toolbar=shell.findChild<QToolBar *>("workflow");
    if(toolbar) toolbar->hide();
    shell.resetLayout(); QTest::qWait(200);
    bool restored=true;
    for(auto dock : docks) {
        const auto actual=shell.tabifiedDockWidgets(dock);
        bool sameTabs=actual.size()==originalTabs.value(dock).size();
        for(auto tab : actual) sameTabs &= originalTabs.value(dock).contains(tab);
        const bool same=!dock->isFloating() && shell.dockWidgetArea(dock)==areas.value(dock) &&
                        dock->isHidden()==hidden.value(dock) && sameTabs;
        if(!same) log<<"dock "<<dock->objectName()<<" area "<<shell.dockWidgetArea(dock)
            <<" expected "<<areas.value(dock)<<" hidden "<<dock->isHidden()
            <<" expected "<<hidden.value(dock)<<" tabs match "<<sameTabs<<'\n';
        restored &= same;
    }
    check(restored,"reset restores every dock's original area, tabs and visibility");
    check(!mode || mode->currentIndex()==0,"reset returns to Explore / Evolve");
    check(toolbar && toolbar->isVisible(),"reset restores the workflow toolbar");
    check(shell.input->isVisible() && !shell.input->visibleRegion().isEmpty(),
          "reset exposes the command terminal instead of the History tab");
    shell.resetLayout(); QTest::qWait(100);
    check(shell.input->isVisible(),"repeated reset keeps the terminal visible");
    // Visible text buttons in the main window, toolbars and docked panels:
    // a button narrower than its text needs is clipped.
    int buttons=0,clipped=0;
    QStringList names;
    for(auto *b : shell.findChildren<QAbstractButton *>()) {
        if(!b->isVisibleTo(&shell) || b->text().isEmpty() || !b->window()->isVisible() || b->window()!=&shell) continue;
        if(!b->visibleRegion().isEmpty()==false) continue; // scrolled out of view
        // VP5 icons retain QAction::text for menus/accessibility. That text is
        // not painted by an IconOnly tool button; check actual text controls.
        if(auto tool=qobject_cast<QToolButton *>(b);tool && tool->toolButtonStyle()==Qt::ToolButtonIconOnly)continue;
        ++buttons;
        const auto need=b->fontMetrics().horizontalAdvance(QString(b->text()).remove('&'));
        if(b->width()<need) { ++clipped; names<<b->objectName()+" \""+b->text()+"\" "+QString::number(b->width())+"<"+QString::number(need); }
    }
    log<<"visible text buttons "<<buttons<<" clipped "<<clipped<<'\n';
    for(const auto &n : names) log<<"  clipped "<<n<<'\n';
    check(buttons>0 && clipped==0,"no visible button text is clipped");
    // Tabbed dock titles are shown whole (scroll buttons, no eliding).
    int tabs=0,elided=0;
    for(auto *bar : shell.findChildren<QTabBar *>(Qt::FindDirectChildrenOnly)) {
        if(!bar->isVisible()) continue;
        for(int i=0;i<bar->count();++i) {
            ++tabs;
            if(bar->elideMode()!=Qt::ElideNone || bar->tabRect(i).width()<bar->fontMetrics().horizontalAdvance(bar->tabText(i))) {
                ++elided; log<<"  elided tab \""<<bar->tabText(i)<<"\"\n";
            }
        }
    }
    log<<"dock tabs "<<tabs<<" elided "<<elided<<'\n';
    check(elided==0,"no dock tab title is elided");
    // The console input keeps a full line of text.
    check(shell.input->isVisible() && shell.input->height()>=shell.input->fontMetrics().height(),"console input shows a full text line");
    // The menu bar fits its menus.
    int menuWidth=0; for(auto *a : shell.menuBar()->actions()) menuWidth+=shell.menuBar()->actionGeometry(a).width();
    check(menuWidth<=shell.menuBar()->width(),"menu bar fits every menu");
    check(shell.viewport->isVisible() && shell.viewport->width()>100 && shell.viewport->height()>100,"viewport keeps a usable size");
    check(shell.grab().save(out.filePath("layout.png")),"layout screenshot saved");
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

// VP5 / D-142: production chrome, real desktop OpenGL, and independent DPI children.
// D-238 Task 34 (ide-port-chrome): the Author HUD check became the Editor's.
#include "shell.h"
#include "commandhistory.h"
#include "engine.h"
#include "viewport.h"
#include "viewporthud.h"
#include "docktitle.h"
#include "theme.h"
#include "verify_ideport.h"
#include <QApplication>
#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QMenuBar>
#include <QMenu>
#include <QToolBar>
#include <QToolButton>
#include <QProgressBar>
#include <QDockWidget>
#include <QTabBar>
#include <QProcess>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

int verifyIdePortChrome(Shell &shell,Engine &engine,const QString &,const QString &directory)
{
    QDir().mkpath(directory);const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&checks);bool passed=true;int count=0;
    auto check=[&](bool ok,const QString &name){++count;log<<(ok?"PASS ":"FAIL ")<<name<<Qt::endl;passed &= ok;};
    auto wait=[&](auto condition,int limit=120000){QElapsedTimer t;t.start();while(!condition()&&t.elapsed()<limit)QTest::qWait(5);return condition();};
    auto ready=[&]{return wait([&]{return engine.ready&&!engine.busy()&&engine.inputContext().isEmpty();});};
    check(ready()&&wait([&]{return shell.viewport->hasSnapshot();}),"cube snapshot at READY_MAIN");
    check(shell.windowHandle()&&shell.windowHandle()->isExposed()&&shell.viewport->isValid(),"real exposed desktop OpenGL window");
    log<<"renderer "<<shell.viewport->renderer<<" GL "<<shell.viewport->version<<Qt::endl;
    const auto renderer=shell.viewport->renderer.toLower();
    check(QGuiApplication::platformName()=="windows"&&!renderer.isEmpty()&&!renderer.contains("software")&&
        !renderer.contains("llvmpipe")&&!renderer.contains("gdi generic"),"native hardware graphics; no software renderer");
    auto hud=shell.viewport->hud;
    check(hud&&wait([&]{return hud->isVisible();}),"bottom viewport HUD visible with model");
    auto reachable=[&](QAction *wanted){
        std::function<bool(QMenu *)> visit=[&](QMenu *menu){for(auto a:menu->actions()){if(a==wanted)return true;if(a->menu()&&visit(a->menu()))return true;}return false;};
        for(auto a:shell.menuBar()->actions())if(a->menu()&&visit(a->menu()))return true;
        return false;
    };
    QList<QToolButton *> buttons;
    for(auto bar:shell.findChildren<QToolBar *>()) {
        buttons.append(bar->findChildren<QToolButton *>());
        for(auto a:bar->actions())if(!a->isSeparator()&&qobject_cast<QToolButton *>(bar->widgetForAction(a)))
            check(!a->icon().isNull(),"toolbar icon: "+a->text());
    }
    if(hud)buttons.append(hud->findChildren<QToolButton *>());
    for(auto b:buttons) {
        check(!b->toolTip().isEmpty()&&!b->accessibleName().isEmpty(),"tooltip and accessible name: "+b->objectName());
        if(auto a=b->defaultAction())check(!a->shortcut().isEmpty()||reachable(a),"keyboard or menu path: "+a->text());
        else check(b->objectName()=="qt_toolbar_ext_button", "toolbar overflow control is not a command: "+b->objectName());
    }
    for(auto dock:shell.findChildren<QDockWidget *>()) {
        check(dynamic_cast<DockTitle *>(dock->titleBarWidget())&&!dock->toolTip().isEmpty()&&!dock->windowIcon().isNull(),"icon caption and full title: "+dock->objectName());
        for(auto b:dock->titleBarWidget()->findChildren<QToolButton *>())check(!b->toolTip().isEmpty()&&!b->accessibleName().isEmpty(),"dock button named: "+b->accessibleName());
    }
    for(auto tabs:shell.findChildren<QTabBar *>(Qt::FindDirectChildrenOnly))
        for(int i=0;i<tabs->count();++i)check(!tabs->tabIcon(i).isNull()&&!tabs->tabToolTip(i).isEmpty(),
            "dock tab icon and title tooltip: "+tabs->tabText(i));
    for(int i:{1,2}) {
        auto action=shell.findChild<QAction *>("themeScheme"+QString::number(i));
        check(action!=nullptr,"theme preference exists "+QString::number(i));if(!action)continue;
        action->trigger();QTest::qWait(100);
        const auto palette=qApp->palette();const auto scheme=i==1?Theme::Scheme::Dark:Theme::Scheme::Light;
        const auto &tokens=Theme::tokens(scheme);
        check(Theme::current()==scheme&&palette.color(QPalette::Base)==tokens.panel&&palette.color(QPalette::Text)==tokens.text,"live applied palette "+QString::number(i));
        const double text=Theme::contrast(palette.color(QPalette::Text),palette.color(QPalette::Base));
        const double muted=Theme::contrast(palette.color(QPalette::PlaceholderText),palette.color(QPalette::Base));
        log<<"contrast scheme "<<i<<" text "<<text<<" muted "<<muted<<Qt::endl;
        check(text>=4.5&&muted>=4.5,"applied text and muted contrast >= 4.5 "+QString::number(i));
        check(shell.grab().save(out.filePath(i==1?"dark.png":"light.png")),"theme capture saved "+QString::number(i));
    }
    if(auto action=shell.findChild<QAction *>("themeScheme0"))action->trigger();
    if(auto collapse=shell.viewport->findChild<QAction *>("viewport.collapse")) {
        collapse->trigger();QTest::qWait(50);
        int visible=0;for(auto b:hud->findChildren<QToolButton *>())if(b->isVisible())++visible;
        check(visible==1,"collapse leaves one HUD button");collapse->trigger();QTest::qWait(50);
        check(hud->width()>100&&std::abs(hud->geometry().center().x()-shell.viewport->width()/2)<=2,"expanded HUD re-centred");
    } else check(false,"collapse action exists");
    auto history=shell.historyRecords.size();
    for(const auto &id:QStringList{"viewport.xray","viewport.grid","viewport.edges","viewport.vertices","viewport.tint","viewport.shrink"}) {
        auto a=shell.viewport->findChild<QAction *>(id);check(a&&reachable(a),"display option in View: "+id);
        if(a){a->trigger();a->trigger();}
    }
    check(shell.historyRecords.size()==history,"local HUD presentation leaves History unchanged");
    IdePort::enter(shell);
    check(wait([&]{return hud&&!hud->isVisible();},5000),"the Editor hides the HUD");
    IdePort::leave(shell);
    check(wait([&]{return hud&&hud->isVisible();},5000),"Explore restores HUD");
    shell.resetLayout();
    for(int i=0;i<4;++i)check(shell.dispatch("refine","chrome fixture")&&ready(),"refine fixture "+QString::number(i));
    auto busy=shell.findChild<QProgressBar *>("busyIndicator");
    check(busy&&busy->minimum()==0&&busy->maximum()==0&&!busy->isVisible(),"indeterminate busy indicator initially hidden");
    check(shell.dispatch("go 200","chrome execution"),"go 200 submitted through dispatcher");
    // dispatch owns a pending execution synchronously. Do not rely on the
    // 100 ms workflow timer catching a command_started/finished interval.
    check(busy&&busy->isVisible()&&!engine.ready,"busy indicator visible during go 200");
    check(ready()&&busy&&!busy->isVisible(),"busy indicator hidden after execution");
    for(const auto &scale:QStringList{"1","1.5","2"}) {
        QProcess child;auto environment=QProcessEnvironment::systemEnvironment();environment.insert("QT_SCALE_FACTOR",scale);
        child.setProcessEnvironment(environment);child.setWorkingDirectory(engine.workingDirectory());
        const auto dir=out.filePath("layout-"+scale);
        child.start(QCoreApplication::applicationFilePath(),{"-qwindowgeometry","1400x900+-4000+-4000","--engine",engine.executablePath(),"--model","fe/cube.fe","--directory",".","--verify-layout",dir});
        const bool done=child.waitForStarted(10000)&&child.waitForFinished(120000);
        if(!done){child.kill();child.waitForFinished(5000);}
        QFile f(QDir(dir).filePath("checks.txt"));const auto text=f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
        check(done&&child.exitCode()==0&&text.contains("RESULT PASS")&&text.contains("elided 0"),"layout at scale "+scale+" passes with zero elided tabs");
    }
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<Qt::endl;return passed?0:1;
}

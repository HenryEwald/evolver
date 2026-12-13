// D-275 Task 1: baseline captures of every settings surface, light and dark.
// Later tasks extend this route with the Settings window checks.
#include "shell.h"
#include "engine.h"
#include "verifycapture.h"
#include "theme.h"
#include "appearancedialog.h"
#include "consentdialog.h"
#include "automationpreferences.h"
#include "ide/editorworkspace.h"
#include <QApplication>
#include <QDialog>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QTextStream>
#include <QTimer>
#include <QWindow>
#include <QtTest/QTest>

namespace {
// Menus are never exec'd or popped up: Qt clamps a popup onto the visible
// desktop. Grab the menu offscreen and paint it onto the window grab instead.
bool captureWithMenus(Shell &shell,const QList<QMenu *> &menus,const QDir &out,const QString &stem)
{
    QPixmap window=shell.grab();
    QPainter painter(&window);
    QPoint at=shell.menuBar()?shell.menuBar()->geometry().bottomLeft()+QPoint(40,0):QPoint(40,30);
    for(auto *menu:menus) {
        if(!menu) return false;
        emit menu->aboutToShow();
        menu->ensurePolished();
        menu->adjustSize();
        const QPixmap image=menu->grab();
        painter.drawPixmap(at,image);
        at+=QPoint(image.width()/window.devicePixelRatio()-4,20);
    }
    painter.end();
    return window.save(out.filePath(stem+".png"));
}

// Grab the next modal dialog shown inside `open`, then close it.
bool captureModal(const QDir &out,const QString &stem,const std::function<void()> &open)
{
    bool saved=false;
    QTimer::singleShot(400,[&] {
        if(auto *dialog=qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
            saved=Verify::captureWindow(dialog,out,stem);
            dialog->reject();
        }
    });
    open();
    return saved;
}
}

int verifySettings(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if(!file.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&file);
    bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<'\n';
        log.flush();
        passed&=ok;
    };
    auto wait=[&](auto predicate,int limit=5000) {
        QElapsedTimer clock;
        clock.start();
        while(!predicate() && clock.elapsed()<limit) QTest::qWait(20);
        return predicate();
    };
    check(wait([&] { return engine.ready && !engine.busy(); },60000),"engine ready");
    log<<"haveState "<<engine.haveState<<" model_present "<<engine.stateValues.value("model_present").toBool()<<'\n';
    check(QGuiApplication::platformName()=="windows" && shell.isVisible() && shell.windowHandle()->isExposed()
          && shell.frameGeometry().right()<0 && shell.frameGeometry().bottom()<0,"real window exposed off desktop");

    auto apply=[&](std::optional<Theme::Scheme> scheme) {
        Theme::setOverride(scheme);
        Theme::apply(*qApp);
        if(shell.browser) shell.renderDesign();
        if(shell.editorWorkspace) shell.editorWorkspace->applyTheme(Theme::current());
    };
    auto editMenu=shell.findChild<QMenu *>("editMenu");
    auto preferences=shell.findChild<QMenu *>("preferencesMenu");
    check(editMenu && preferences,"Edit and Preferences menus found");

    for(const auto &[scheme,suffix]:{std::pair{Theme::Scheme::Light,QString("light")},std::pair{Theme::Scheme::Dark,QString("dark")}}) {
        apply(scheme);
        shell.selectWorkspace(Shell::Workspace::Evolve);
        QTest::qWait(300);
        check(captureWithMenus(shell,{editMenu,preferences},out,"preferences-menu-"+suffix),"capture Preferences menu "+suffix);
        check(captureModal(out,"appearance-dialog-"+suffix,[&] { editAppearance(&shell,shell.settingsStore); }),"capture Appearance dialog "+suffix);
        AutomationPreferences prefs;
        check(captureModal(out,"automation-dialog-"+suffix,[&] { editAutomationPreferences(&shell,&prefs); }),"capture Automation dialog "+suffix);
        if(shell.displayDock) { shell.displayDock->show(); shell.displayDock->raise(); }
        QTest::qWait(300);
        check(shell.displayDock && Verify::captureWindow(&shell,out,"display-panel-"+suffix),"capture Display panel "+suffix);
        if(shell.evolutionDock) { shell.evolutionDock->show(); shell.evolutionDock->raise(); }
        QTest::qWait(300);
        check(shell.evolutionDock && Verify::captureWindow(&shell,out,"evolution-panel-"+suffix),"capture Evolution panel "+suffix);
        shell.showStartupOptions();
        QTest::qWait(400);
        auto startup=shell.findChild<QDialog *>("startupOptionsDialog");
        check(startup && Verify::captureWindow(startup,out,"startup-options-"+suffix),"capture Startup options "+suffix);
        if(startup) startup->hide();
        shell.selectWorkspace(Shell::Workspace::Editor);
        QTest::qWait(400);
        bool menuSaved=false;
        if(shell.editorWorkspace) {
            shell.editorWorkspace->showMenu=[&](const QPoint &,QMenu *menu) {
                QPixmap window=shell.grab();
                QPainter painter(&window);
                menu->ensurePolished();
                menu->adjustSize();
                painter.drawPixmap(QPoint(60,120),menu->grab());
                painter.end();
                menuSaved=window.save(out.filePath("editor-settings-menu-"+suffix+".png"));
            };
            shell.editorWorkspace->activate("Settings");
            shell.editorWorkspace->showMenu=nullptr;
        }
        check(menuSaved,"capture Editor Settings menu "+suffix);
        shell.selectWorkspace(Shell::Workspace::Evolve);
    }
    apply(std::nullopt);
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

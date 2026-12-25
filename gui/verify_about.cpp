#include "about.h"
#include "commandhistory.h"
#include "engine.h"
#include "shell.h"
#include "verifycapture.h"
#include "viewport.h"
#include "verifyclipboard.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QPointer>
#include <QPushButton>
#include <QSysInfo>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

int verifyAbout(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(directory);
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<Qt::endl;
        passed&=ok;
    };

    const auto renderer=shell.viewport->renderer.toLower();
    check(QGuiApplication::platformName()=="windows" && shell.windowHandle()->isExposed() &&
          shell.frameGeometry().right()<0 && shell.viewport->isValid() && !renderer.isEmpty() &&
          !renderer.contains("software") && !renderer.contains("gdi generic") &&
          !renderer.contains("llvmpipe") && !renderer.contains("swiftshader"),
          "off-desktop native window with hardware OpenGL");
    const bool modelLoaded=QTest::qWaitFor([&] {
        return engine.ready && engine.stateValues.value("model_present").toBool();
    },10000);
    check(modelLoaded && !engine.version().isEmpty() && !shell.loadedModelPath.isEmpty() &&
          engine.stdoutBytes.contains("Surface Evolver Version "+engine.version().toUtf8()+","),
          "connected engine version matches its own startup banner with a model loaded");
    auto action=shell.findChild<QAction *>("aboutSurfaceEvolverAction");
    auto help=action ? qobject_cast<QMenu *>(action->parent()) : nullptr;
    check(help && help->title().remove('&')=="Help" && action->isEnabled() &&
          action->text()=="About Surface Evolver","Help contains the enabled About action");
    if(!help || !action->isEnabled()) return 1;

    const auto historySize=shell.historyRecords.size();
    const auto revision=engine.stateRevision;
    action->trigger();
    QPointer<QDialog> dialog=shell.findChild<QDialog *>("aboutSurfaceEvolver");
    check(dialog && dialog->isVisible() && dialog->isModal() &&
          dialog->windowTitle()=="About Surface Evolver","menu action opens the modal About dialog");
    if(!dialog) return 1;
    dialog->move(shell.frameGeometry().topLeft()+QPoint(100,100));
    check(QTest::qWaitFor([&] { return dialog->windowHandle()->isExposed(); },3000),
          "About is a real exposed dialog");
    auto icon=dialog->findChild<QLabel *>("aboutEvolverIcon");
    check(icon && !icon->pixmap().isNull() && !dialog->windowIcon().isNull() &&
          dialog->windowIcon().cacheKey()==QApplication::windowIcon().cacheKey(),
          "dialog uses the existing Evolver icon");
    bool credit=false;
    for(const auto label:dialog->findChildren<QLabel *>())
        credit|=label->text()=="Created by Kenneth A. Brakke";
    check(credit,"credits Kenneth A. Brakke");
    auto desktop=dialog->findChild<QLabel *>("aboutDesktopBuild");
    auto engineLabel=dialog->findChild<QLabel *>("aboutEngineVersion");
    check(desktop && engineLabel && desktop->text()==QApplication::applicationVersion() &&
          !desktop->text().isEmpty() && engineLabel->text()==engine.version(),
          "desktop build and connected engine version have separate fields");
    check(Verify::captureWindow(dialog,out,"about"),"captured the About dialog");

    auto copy=dialog->findChild<QPushButton *>("aboutCopySystemInfo");
    check(copy && copy->isEnabled(),"Copy system info is enabled");
    if(copy && desktop && engineLabel) {
        auto clipboard=QApplication::clipboard();
        auto previous=new QMimeData;
        if(const auto current=clipboard->mimeData())
            for(const auto &format:current->formats()) previous->setData(format,current->data(format));
        const auto copied=Verify::copiedText([&] { QTest::mouseClick(copy,Qt::LeftButton); });
        clipboard->setMimeData(previous);
        check(copy->text()=="Copied","Copy system info confirms on the button");
        check(QTest::qWaitFor([&] { return copy->text()=="Copy system info"; },3000),
              "the button returns to its label");

        const QStringList expected{
            "Desktop build: "+desktop->text(),
            "Engine version: "+engineLabel->text(),
            "Windows version: "+QSysInfo::prettyProductName()+" ("+QSysInfo::kernelVersion()+")",
            "Qt version: "+QString::fromLatin1(qVersion()),
            "Renderer: "+shell.viewport->renderer.simplified()
        };
        check(copied.split('\n')==expected,"clipboard has exactly the five system fields");
        check(!copied.contains(shell.loadedModelPath,Qt::CaseInsensitive) &&
              !copied.contains(engine.workingDirectory(),Qt::CaseInsensitive) &&
              !copied.contains(engine.executablePath(),Qt::CaseInsensitive) &&
              !copied.contains(QDir::homePath(),Qt::CaseInsensitive) &&
              !copied.contains("cube.fe",Qt::CaseInsensitive),
              "clipboard excludes model and user paths while cube is loaded");
        if(copied.split('\n')==expected) log<<copied<<Qt::endl;
    }

    auto buttons=dialog->findChild<QDialogButtonBox *>();
    if(buttons) QTest::mouseClick(buttons->button(QDialogButtonBox::Close),Qt::LeftButton);
    check(QTest::qWaitFor([&] { return dialog.isNull(); },3000),"Close dismisses the dialog");
    check(shell.historyRecords.size()==historySize && engine.stateRevision==revision,
          "About and Copy system info leave model state and History alone");
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<Qt::endl;
    return passed?0:1;
}

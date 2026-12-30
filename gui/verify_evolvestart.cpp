#include "shell.h"
#include "commandhistory.h"
#include "engine.h"
#include "install.h"
#include "learn/learnwindow.h"
#include "tutorial/player.h"
#include "verifycapture.h"
#include "viewport.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QPushButton>
#include <QTextStream>
#include <QTimer>
#include <QWindow>
#include <QtTest/QTest>

int verifyEvolveStart(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<'\n';
        log.flush();
        passed&=ok;
    };
    auto wait=[&](auto ready) {
        QElapsedTimer clock;
        clock.start();
        while(!ready() && !engine.failed && clock.elapsed()<10000) QTest::qWait(20);
        return ready();
    };
    auto panel=shell.findChild<QWidget *>("evolveStartPanel");
    auto cube=shell.findChild<QPushButton *>("evolveStartCube");
    auto open=shell.findChild<QPushButton *>("evolveStartOpen");
    auto lesson=shell.findChild<QPushButton *>("evolveStartTutorial");
    check(panel && cube && open && lesson,"Evolve start controls exist");
    if(!passed) return 1;
    check(wait([&] { return panel->isVisible() && engine.inputContext()=="file_name"; }) &&
          shell.historyRecords.isEmpty(),"real empty Evolve session shows the panel and sends no command");
    const auto renderer=shell.viewport->renderer.toLower();
    check(shell.windowHandle()->isExposed() && shell.frameGeometry().right()<0 &&
          shell.viewport->isValid() && !renderer.isEmpty() && !renderer.contains("software") &&
          !renderer.contains("llvmpipe") && !renderer.contains("gdi generic"),
          "off-desktop real window with hardware OpenGL: "+shell.viewport->renderer);
    shell.selectWorkspace(Shell::Workspace::Editor);
    check(!panel->isVisible(),"panel stays out of Editor");
    shell.selectWorkspace(Shell::Workspace::Design);
    check(!panel->isVisible(),"panel stays out of Design");
    shell.selectWorkspace(Shell::Workspace::Evolve);
    check(panel->isVisible(),"returning to empty Evolve restores the panel");
    check(Verify::captureWindow(&shell,out,"evolve-start"),"captured the empty Evolve window");
    {
        // The card in the other palette, then the original scheme again.
        QAction *original=nullptr;
        for(int scheme : {0,1,2})
            if(auto a=shell.findChild<QAction *>("themeScheme"+QString::number(scheme)); a && a->isChecked()) original=a;
        auto light=shell.findChild<QAction *>("themeScheme2");
        if(light) light->trigger();
        QTest::qWait(200);
        check(light && panel->isVisible() && Verify::captureWindow(&shell,out,"evolve-start-light"),
              "captured the empty Evolve window in the light palette");
        if(original) original->trigger();
        QTest::qWait(200);
    }

    {
        // A low view: the folded card still shows every button.
        const auto size=shell.size();
        shell.resize(size.width(),size.height()-panel->height()+300);
        QTest::qWait(200);
        auto card=shell.findChild<QWidget *>("evolveStartCard");
        auto browse=shell.findChild<QPushButton *>("evolveStartBrowse");
        log<<"window "<<shell.height()<<" px, view "<<panel->height()<<" px, card "<<(card?card->height():0)<<" px\n";
        check(card && browse && panel->rect().contains(card->geometry()) &&
              card->rect().contains(QRect(browse->mapTo(card,QPoint()),browse->size())),"the folded card fits a low view");
        check(cube->geometry().bottom()+4<open->y() && open->geometry().bottom()+4<lesson->y() &&
              browse && lesson->geometry().bottom()+4<browse->y(),"its buttons stay apart");
        Verify::captureWindow(&shell,out,"evolve-start-low");
        shell.resize(size);
        QTest::qWait(200);
        check(cube->height()==56,"the full card is back");
    }

    bool pickerShown=false;
    QTimer picker;
    QObject::connect(&picker,&QTimer::timeout,&shell,[&] {
        if(auto dialog=qobject_cast<QFileDialog *>(QApplication::activeModalWidget())) {
            pickerShown=true;
            dialog->reject();
        }
    });
    picker.start(100);
    QTest::mouseClick(open,Qt::LeftButton);
    picker.stop();
    check(pickerShown && panel->isVisible() && shell.historyRecords.isEmpty(),
          "Open a model uses the real picker and cancelling leaves Evolve empty");
    QTest::mouseClick(lesson,Qt::LeftButton);
    check(shell.tutorial->session().lesson().id=="evolve-first-run" &&
          shell.tutorial->session().state()==Tutorial::Session::State::Intro && shell.historyRecords.isEmpty(),
          "Start the tutorial opens the first-run lesson introduction before loading practice");
    shell.tutorial->close();
    auto browse=shell.findChild<QPushButton *>("evolveStartBrowse");
    if(browse) QTest::mouseClick(browse,Qt::LeftButton);
    check(browse && shell.learnWindow && shell.learnWindow->isVisible() && shell.learnWindow->currentPage()=="home" &&
          shell.historyRecords.isEmpty(),"Browse tutorials opens Learn at Home");
    if(shell.learnWindow) shell.learnWindow->hide();

    const auto packaged=Install::samplesDirectory();
    const QDir samples(packaged.isEmpty()?QDir(engine.workingDirectory()).filePath("fe"):packaged);
    const auto cubePath=samples.filePath("cube.fe");
    cube->setFocus();
    QTest::keyClick(cube,Qt::Key_Space);
    check(wait([&] { return engine.ready && engine.stateValues.value("model_present").toBool() &&
                           shell.loadedModelPath==cubePath && !shell.viewport->snapshot().facets.isEmpty(); }),
          "Try the cube loads the sample and renders its surface: "+cubePath);
    // Count the load rows only: Model History's private anchor dump is a hidden
    // SavedState row (D-269) and the "autodisplay on" restore is a Display row (FIX-172).
    QList<CommandHistory::Record> history;
    for(const auto &row : shell.historyRecords) if(row.kind!=CommandHistory::Kind::SavedState && row.kind!=CommandHistory::Kind::Display) history<<row;
    check(history.size()==1 && history.first().command==cubePath &&
          history.first().origin=="Try the cube (startup prompt)","the startup load goes through History once");
    for(const auto &row : shell.historyRecords)
        log<<"history row kind "<<int(row.kind)<<" origin "<<row.origin<<" command "<<row.command<<'\n';
    check(!panel->isVisible() && shell.viewport->parentWidget()==shell.viewportCentre && shell.viewport->isValid(),
          "loaded Evolve shows the original viewport and hides the panel");
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

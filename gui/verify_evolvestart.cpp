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
#include <QDockWidget>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QToolBar>
#include <QToolButton>
#include <QSpinBox>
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
    QTest::qWait(300);
    // D-310: nothing that needs a model takes room before there is one.
    const auto seen=[&](const char *name) {
        auto w=shell.findChild<QWidget *>(name);
        return w && w->isVisible();
    };
    const auto bar=shell.findChild<QToolBar *>("workflow");
    const auto button=[&](const char *name) {
        auto action=shell.findChild<QAction *>(name);
        return bar && action?bar->widgetForAction(action):nullptr;
    };
    const auto shown=[&](const char *name) { auto w=button(name); return w && w->isVisible(); };
    const auto stopButton=shell.findChild<QToolButton *>("stopButton");
    const auto dockShown=[&](const char *name) {
        auto d=shell.findChild<QDockWidget *>(name);
        return d && d->isVisible();
    };
    const auto readouts=[&] { return shell.energyLabel->isVisible() || shell.countsLabel->isVisible(); };
    check(!shown("runAction") && !shown("stepAction") && !shown("refineAction") && !seen("stopButton") &&
          !shown("forceTerminateAction") && !seen("runCount") && !seen("runCountLabel"),
          "run controls are hidden without a model");
    check(shown("openModelAction") && shell.findChild<QAction *>("stepAction")->shortcut()==QKeySequence("F10") &&
          !shell.findChild<QAction *>("stepAction")->isEnabled(),"Open stays, and the hidden actions are held");
    check(!button("actionAccelerationField"),"Acceleration is not on the main toolbar");
    check(!readouts(),"energy and count readouts are hidden without a model");
    check(!dockShown("model") && !dockShown("inspector") && !dockShown("console"),"the empty panels are collapsed");
    check(seen("edgeTab_model") && seen("edgeTab_panel"),"slim tabs stand for Model and the Inspector");
    {
        QStringList said;
        for(auto l : shell.findChildren<QLabel *>()) if(l->isVisible()) said<<l->text();
        const auto all=said.join('|');
        check(all.contains("Ready. No model loaded") && !all.contains("file_name") && !all.contains("Engine ready"),
              "the status reads Ready. No model loaded");
    }
    {
        QStringList menus;
        for(auto a : shell.menuBar()->actions()) if(a->menu() && a->isVisible()) menus<<a->text().remove('&');
        auto evolution=shell.findChild<QMenu *>("evolutionMenu"),fluid=shell.findChild<QMenu *>("fluidDesignMenu");
        check(!menus.contains("Evolve") && !menus.contains("Design") && menus.contains("Model") &&
              evolution && fluid && evolution->actions().size()>5 && fluid->actions().size()>5,
              "Evolve and Design are tabs only, with their commands under Model ("+menus.join(", ")+")");
    }
    check(open->y()+open->height()<=lesson->y()+lesson->height() && open->height()>=lesson->height() && open->width()>=lesson->width(),
          "Open a model leads the choices");
    check(seen("evolveStartArt") && seen("evolveStartCatenoid") && seen("evolveStartDrop") && seen("evolveStartColumn"),
          "the cube to sphere drawing and three example models show");
    if(auto tab=shell.findChild<QToolButton *>("edgeTab_model")) {
        QTest::mouseClick(tab,Qt::LeftButton);
        QTest::qWait(200);
        check(dockShown("model") && !seen("edgeTab_model"),"the Model tab opens its panel");
        auto hide=shell.findChild<QToolButton *>("modelTreeCollapse");
        if(hide) QTest::mouseClick(hide,Qt::LeftButton);
        QTest::qWait(200);
        check(!dockShown("model") && seen("edgeTab_model"),"and it folds back to the tab");
    }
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
        const auto place=[&](QWidget *w) { return QRect(w->mapTo(card,QPoint()),w->size()); };
        check(card && browse && !place(open).intersects(place(lesson)) && !place(cube).intersects(place(browse)) &&
              place(lesson).bottom()<place(cube).top() && place(open).bottom()<place(browse).top(),"its buttons stay apart");
        Verify::captureWindow(&shell,out,"evolve-start-low");
        shell.resize(size);
        QTest::qWait(200);
        check(seen("evolveStartArt") && seen("evolveStartColumn"),"the full card is back");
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
          "Getting Started opens the first-run lesson introduction before loading practice");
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
    check(wait([&] { return shown("runAction") && dockShown("inspector"); }) && shown("stepAction") && shown("refineAction") &&
          seen("runCount") && readouts() && !seen("stopButton") && !shown("forceTerminateAction"),
          "a model brings the run controls and readouts, without Stop");
    check(dockShown("model") && dockShown("inspector") && dockShown("console") && !seen("edgeTab_model") && !seen("edgeTab_panel"),
          "the panels are back where they were");
    QTest::qWait(300);
    Verify::captureWindow(&shell,out,"evolve-loaded");
    {
        const int left=button("stepAction")?button("stepAction")->x():0;
        check(shell.runCount->x()<button("runAction")->x() && button("runAction")->x()<left &&
              left<button("refineAction")->x(),"Iterations, Run, Step and Refine stand in one group");
    }
    {
        auto trace=shell.findChild<QWidget *>("inspectorEnergyTrace");
        const auto at=[&] { return trace?trace->property("plottedIterations").toInt():-1; };
        const auto press=[&](const char *name) {
            const int rows=shell.historyRecords.size();
            if(auto b=button(name)) QTest::mouseClick(b,Qt::LeftButton);
            wait([&] { return shell.historyRecords.size()>rows && engine.ready && !engine.busy(); });
            QTest::qWait(150);
        };
        shell.runCount->setValue(10);
        press("runAction");
        const int first=at();
        press("runAction");
        press("stepAction");
        check(first==10 && at()==21,QString("the energy plot counts each iteration once (%1, then %2)").arg(first).arg(at()));
        Verify::captureWindow(&shell,out,"evolve-plotted");
    }
    shell.input->setText("g 100000000");
    QTest::keyClick(shell.input,Qt::Key_Return);
    check(wait([&] { return seen("stopButton"); }) && !shown("forceTerminateAction"),"Stop shows during a long run");
    const auto dockStop=shell.findChild<QToolButton *>("solver_stopAction");
    check(dockStop && !dockStop->isHidden(),"and in the Evolution panel");
    QTest::qWait(300);
    Verify::captureWindow(&shell,out,"evolve-running");
    if(stopButton) QTest::mouseClick(stopButton,Qt::LeftButton);
    check(wait([&] { return engine.ready; }) && wait([&] { return !seen("stopButton") && !shown("forceTerminateAction"); }),
          "and leaves when the run ends");
    check(dockStop && dockStop->isHidden(),"and leaves the Evolution panel");
    QTest::qWait(300);
    Verify::captureWindow(&shell,out,"evolve-stopped");
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

#include "actions.h"
#include "commandhistory.h"
#include "console/transcriptview.h"
#include "energytrace.h"
#include "numberdisplay.h"
#include "engine.h"
#include "shell.h"
#include "verify_workspacecommon.h"
#include "verifycapture.h"
#include "workspacechrome.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QProcess>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollBar>
#include <QSpinBox>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QWindow>
#include <QPlainTextEdit>

int verifyVisualOverhaul(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(directory);
    QFile evidence(out.filePath("checks.txt"));
    if(!evidence.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&evidence);
    bool passed=true;
    const auto check=[&](bool ok,const QString &name) {
        log<<(ok?"PASS ":"FAIL ")<<name<<'\n';
        log.flush();
        passed&=ok;
    };
    const auto wait=[&](auto ready,int limit=10000) {
        QElapsedTimer elapsed;
        elapsed.start();
        while(!ready() && !engine.failed && elapsed.elapsed()<limit) QTest::qWait(20);
        return ready() && !engine.failed;
    };
    const auto idle=[&] {
        return engine.ready && !engine.busy() && engine.haveState && engine.inputContext().isEmpty();
    };
    const auto button=[&](const char *name) { return shell.findChild<QToolButton *>(name); };
    const auto click=[](QAbstractButton *target) {
        if(!target || !target->isVisible() || !target->isEnabled()) return false;
        QTest::mouseClick(target,Qt::LeftButton);
        QTest::qWait(80);
        return true;
    };
    const auto capture=[&](const QString &name) {
        check(Verify::captureWindow(&shell,out,name),"native capture "+name);
    };
    const auto fullyVisible=[&](QWidget *widget) {
        return widget && widget->isVisible() && widget->visibleRegion().boundingRect()==widget->rect() &&
            shell.rect().contains(QRect(widget->mapTo(&shell,QPoint()),widget->size()));
    };
    const auto iconPaints=[&](QToolButton *target) {
        if(!target || target->icon().isNull()) return false;
        const auto pixmap=target->icon().pixmap(target->iconSize(),shell.devicePixelRatioF(),
            target->isEnabled()?QIcon::Normal:QIcon::Disabled,target->isChecked()?QIcon::On:QIcon::Off);
        const auto pixels=pixmap.toImage();
        for(int y=0;y<pixels.height();++y)
            for(int x=0;x<pixels.width();++x)
                if(qAlpha(pixels.pixel(x,y))>0) return true;
        return false;
    };
    auto *workflow=shell.findChild<QToolBar *>("workflow");
    auto *runAction=shell.findChild<QAction *>("runAction");
    auto *run=workflow && runAction?qobject_cast<QToolButton *>(workflow->widgetForAction(runAction)):nullptr;
    const auto chrome=shell.workspaceChrome;
    const auto exact=[&](const char *name) {
        auto label=shell.findChild<QLabel *>(name);
        return label?label->property("exactText").toString():QString();
    };
    const auto energy=[&] { return engine.stateValues.value("total_energy").toString(); };
    const auto samples=[&] { return shell.energyTrace->property("sampleCount").toInt(); };
    const auto currentSample=[&] {
        return shell.energyTrace->property("sampleGeneration").toULongLong()==engine.stateGeneration &&
            shell.energyTrace->property("sampleRevision").toULongLong()==engine.stateRevision &&
            exact("energyTraceLatest")==energy() && exact("stateEnergy")==energy();
    };
    const auto type=[&](const QString &command) {
        shell.input->setFocus();
        shell.input->setText(command);
        QTest::keyClick(shell.input,Qt::Key_Return);
    };

    check(wait(idle,30000) && engine.haveGeometry &&
          QFileInfo(shell.loadedModelPath).fileName()=="cube.fe","cube.fe ready in the real engine");
    check(QGuiApplication::platformName()=="windows" && shell.windowHandle()->isExposed() &&
          shell.viewport->isValid() && shell.viewport->frames>0,"exposed Windows window and OpenGL viewport");
    log<<"Qt "<<qVersion()<<" DPR "<<shell.devicePixelRatioF()<<" renderer "<<shell.viewport->renderer<<'\n';
    check(qApp->font().family()=="Segoe UI","Windows interface uses Segoe UI");
    check(samples()>0 && currentSample() && exact("energyTraceBaseline")==energy(),
          "initial trace and Inspector carry the exact published baseline "+energy());
    const auto originalEnergy=energy();
    const auto rev=engine.stateRevision;
    const int beforeReads=samples();
    const int initialCommands=shell.historyRecords.size();
    check(engine.queryState() && wait(idle),"existing read-only query returns state");
    QTest::qWait(180);
    shell.energyTrace->observe(engine);
    if(rev>0) {
        QScopedValueRollback<quint64> older(engine.stateRevision,rev-1);
        shell.energyTrace->observe(engine);
    }
    check(samples()==beforeReads && currentSample() && shell.historyRecords.size()==initialCommands,
          "duplicate and older revisions add no trace point or history entry");

    QStringList menuNames;
    // Edit is installed by Design when it is first opened.
    check(WorkspaceEvidence::userSwitch(shell,1) && WorkspaceEvidence::userSwitch(shell,2) &&
          WorkspaceEvidence::userSwitch(shell,0) &&
          shell.historyRecords.size()==initialCommands,"Editor and Design initialize menus without dispatching");
    const auto menus=shell.menuBar()->actions();
    for(auto action:menus) if(action->menu()) menuNames<<action->text().remove('&');
    // Critique F8 (2026-12-11): Windows order, Preferences under Edit.
    check(menuNames==QStringList{"File","Edit","View","Model","Mesh","Analysis",
                                 "Scripts","History","Window","Help"},
          "menu bar follows the Windows order ("+menuNames.join(", ")+")");
    auto searchAction=shell.findChild<QAction *>("actionSearchAction");
    auto stop=shell.findChild<QAction *>("stopAction");
    auto force=shell.findChild<QAction *>("forceTerminateAction");
    check(searchAction && searchAction->shortcut()==QKeySequence("Ctrl+Shift+A") &&
          stop && force && stop!=force && stop->shortcut()==QKeySequence("Shift+F5"),
          "search and safe Stop retain shortcuts and Force terminate remains distinct");
    const QSize desktop=QSize(1600,960).boundedTo(shell.screen()->availableGeometry().size());
    shell.resize(desktop);
    QTest::qWait(180);
    const auto layout=shell.saveState();
    for(int theme:{1,2}) {
        auto scheme=shell.findChild<QAction *>("themeScheme"+QString::number(theme));
        if(scheme) scheme->trigger();
        const QString suffix=theme==1?"-dark":"-light";
        for(int mode:{0,1,2}) {
            const int before=shell.historyRecords.size();
            const auto state=engine.stateRevision;
            const bool switched=WorkspaceEvidence::userSwitch(shell,mode);
            const auto first=WorkspaceEvidence::barButton(shell,0);
            const auto last=WorkspaceEvidence::barButton(shell,2);
            auto agent=button("agentChip"), search=button("ribbonSearch");
            const auto centreY=[&](QWidget *w) { return w->mapTo(&shell,w->rect().center()).y(); };
            const auto left=[&](QWidget *w) { return w->mapTo(&shell,QPoint()).x(); };
            const auto file=shell.menuBar()->actionGeometry(menus.first());
            check(switched && initialCommands==before && before==shell.historyRecords.size() &&
                  state==engine.stateRevision,"workspace selection sends zero commands "+WorkspaceEvidence::names()[mode]);
            check(fullyVisible(first) && fullyVisible(last) && fullyVisible(agent) && fullyVisible(search) &&
                  std::abs(centreY(first)-centreY(search))<=5 && left(last)+last->width()<=left(shell.menuBar())+file.left() &&
                  left(agent)<left(search),"workspace, menus, Agent and Search share one ordered row"+suffix);
            check(iconPaints(agent) && iconPaints(search),"Agent and Search paint native glyphs"+suffix);
            if(mode==0) {
                auto bar=shell.menuBar();
                auto analysis=menus.value(menuNames.indexOf("Analysis"));
                const auto menuRect=bar->actionGeometry(analysis);
                check(std::abs(bar->mapTo(&shell,menuRect.center()).y()-centreY(search))<=2 &&
                      menuRect.height()>=bar->fontMetrics().height()+4 &&
                      bar->rect().contains(menuRect),"menu hit area centred with room for text"+suffix);
                if(analysis && analysis->menu()) {
                    QTest::mouseClick(bar,Qt::LeftButton,{},menuRect.center());
                    QTest::qWait(100);
                    check(bar->activeAction()==analysis && analysis->menu()->isVisible() &&
                          bar->grab().save(out.filePath("menu-active"+suffix+".png")),
                          "Analysis opens from its centre and paints the active label"+suffix);
                    analysis->menu()->close();
                    bar->setActiveAction(nullptr);
                }
                chrome->openPanel(shell.inspectorDock);
                chrome->openDrawer(shell.consoleDock);
                QTest::qWait(120);
                auto value=shell.findChild<QLabel *>("stateEnergy");
                auto form=qobject_cast<QFormLayout *>(value->parentWidget()->layout());
                auto caption=form?form->labelForField(value):nullptr;
                check(caption && std::abs(centreY(value)-centreY(caption))<=2 &&
                      value->alignment().testFlag(Qt::AlignRight) && value->text()==NumberDisplay::format(energy()) &&
                      value->property("exactText").toString()==energy(),
                      "Inspector shows the energy at display precision, exact in the tooltip"+suffix);
                check(iconPaints(run) && iconPaints(button("modelTreeCollapse")) &&
                      iconPaints(qobject_cast<QToolButton *>(chrome->selector("console"))),
                      "Run, Model collapse and selected Console paint icons"+suffix);
                auto *safeStop=shell.findChild<QToolButton *>("stopButton");
                auto *forceStop=force?qobject_cast<QToolButton *>(workflow->widgetForAction(force)):nullptr;
                check(safeStop && forceStop && !safeStop->isVisible() && !forceStop->isVisible(),
                      "Stop and Force terminate stay out of the toolbar without a run"+suffix);
                capture("evolve-before-run"+suffix);
            } else capture(WorkspaceEvidence::names()[mode].toLower()+suffix);
        }
    }
    WorkspaceEvidence::userSwitch(shell,0);
    auto *scroll=shell.transcript->verticalScrollBar();
    scroll->setValue(scroll->maximum());
    const int before=shell.historyRecords.size();
    check(click(run) && wait(idle) && shell.historyRecords.size()==before+1 &&
          shell.historyRecords.last().origin=="Run" && shell.historyRecords.last().outcome=="ok",
          "Run produces exactly one successful dispatcher record");
    const auto afterRun=energy();
    check(currentSample() && afterRun!=originalEnergy && exact("energyTraceBaseline")==originalEnergy,
          "completed Run adds exact energy "+afterRun+" to the same model trace");
    // The user's change request (2026-12-11): the Run is a folded card in the
    // transcript, its header carrying the published values.
    auto *view=dynamic_cast<Console::TranscriptView *>(shell.transcript);
    const auto card=view?view->lastCard():Console::TranscriptView::Card();
    const auto originalOutput=shell.transcript->toPlainText();
    QTest::qWait(60);
    const auto areas=card.isValid()?view->toggleAreas(card.head):QList<QRect>();
    check(card.isValid() && card.finished && view->folded(card.head) && shell.transcript->isVisible() &&
          view->summary(card.head).contains(NumberDisplay::format(afterRun)) &&
          view->exactSummary(card.head).contains(afterRun) && originalOutput.contains("area:") && !areas.isEmpty(),
          QString("Run card shows published energy and retains the real output (folded %1, scroll %2/%3, summary %4)")
              .arg(card.isValid() && view->folded(card.head)).arg(scroll->value()).arg(scroll->maximum())
              .arg(card.isValid()?view->summary(card.head):QString()));
    auto toggle=[&] {
        const auto spots=view->toggleAreas(card.head);
        if(spots.isEmpty()) return false;
        QTest::mouseClick(view->viewport(),Qt::LeftButton,{},spots.first().center());
        QTest::qWait(60);
        return true;
    };
    check(card.isValid() && toggle() && !view->folded(card.head) && card.last.isVisible() &&
          shell.transcript->toPlainText()==originalOutput && toggle() && view->folded(card.head) &&
          !card.last.isVisible(),"the card's chevron reveals and folds the original output");
    shell.transcript->verticalScrollBar()->setValue(shell.transcript->verticalScrollBar()->maximum());
    QTest::qWait(100);
    // A fold must shrink the scroll range, or the end shows hidden lines' space.
    check(view->viewport()->rect().contains(view->cursorRect(QTextCursor(card.head)).center()),
          "the folded Run card stays in view at the transcript's end");
    for(int theme:{1,2}) {
        if(auto scheme=shell.findChild<QAction *>("themeScheme"+QString::number(theme))) scheme->trigger();
        const QString suffix=theme==1?"-dark":"-light";
        QTest::qWait(120);
        capture("evolve-after-run"+suffix);
        check(click(chrome->selector("history")) && shell.historyDock->isVisible() &&
              shell.historyDock->titleBarWidget()->isAncestorOf(chrome->selector("history")),
              "History opens with the selectors in its title"+suffix);
        capture("history"+suffix);
        check(click(shell.inspectorDock->findChild<QToolButton *>("panelCollapse")) &&
              click(button("modelTreeCollapse")) && click(button("drawerCollapse")) &&
              chrome->panelCollapsed() && chrome->drawerCollapsed() && shell.modelTree->isHidden(),
              "local controls collapse the panel, Model tree and drawer"+suffix);
        capture("collapsed"+suffix);
        check(click(button("modelTreeCollapse")) && click(chrome->selector("inspector")) &&
              click(chrome->selector("console")) && shell.input->isVisible() && shell.modelTree->isVisible(),
              "local controls restore the Model tree, Inspector and Console"+suffix);
    }

    shell.resize(820,540);
    QTest::qWait(250);
    auto overflow=shell.menuBar()->findChild<QToolButton *>("qt_menubar_ext_button");
    auto search=button("ribbonSearch");
    check(fullyVisible(search) && search->toolButtonStyle()==Qt::ToolButtonIconOnly &&
          fullyVisible(button("agentChip")) && fullyVisible(WorkspaceEvidence::barButton(shell,2)) &&
          overflow && overflow->isVisible(),"narrow header keeps tabs, Agent, compact Search and menu overflow");
    if(overflow && overflow->isVisible()) {
        bool reachable=false;
        QString seen="no popup";
        // QMenuBar's extension opens a modal popup from the mouse event.
        QTimer::singleShot(100,overflow,[&] {
            auto popup=qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if(!popup) return;
            QStringList names;
            for(auto a:popup->actions()) names<<a->text().remove('&');
            seen=names.join(", ");
            reachable=!popup->actions().isEmpty() && menus.contains(popup->actions().last());
            popup->close();
        });
        QTest::mouseClick(overflow,Qt::LeftButton);
        QTest::qWait(150);
        check(reachable,"overflow exposes original menus in a native popup ("+seen+")");
    }
    capture("narrow");
    shell.resize(desktop);
    check(shell.restoreState(layout),"named Qt dock and toolbar layout restores");
    chrome->restored();
    chrome->openDrawer(shell.consoleDock);
    shell.activateWindow();
    QTest::keyClick(&shell,Qt::Key_L,Qt::ControlModifier);
    QTest::qWait(120);
    if(auto f=QApplication::focusWidget()) log<<"focus after Ctrl+L: "<<f->metaObject()->className()<<' '<<f->objectName()<<", input visible "<<shell.input->isVisible()<<'\n';
    else log<<"focus after Ctrl+L: none, active "<<shell.isActiveWindow()<<", input visible "<<shell.input->isVisible()<<'\n';
    check(shell.input->isVisible() && shell.input->hasFocus(),"Ctrl+L focuses command input after restoring layout");
    if(auto form=shell.openActionForm("evolve.scale")) {
        QTest::qWait(150);
        auto field=form->findChild<QLineEdit *>("field_value");
        check(field && field->alignment().testFlag(Qt::AlignRight),"numeric action form right-aligns a literal");
        form->close();
    } else check(false,"numeric action form opens");

    type("autodisplay off");
    check(wait(idle),"autodisplay off completes");
    QTest::qWait(150);
    const auto captureRevision=engine.geometrySnapshot;
    const int beforeRefine=samples();
    const auto facets=[&] { return engine.stateValues.value("counts").toObject().value("facets").toString().toInt(); };
    const int facetsBefore=facets();
    const int historyBefore=shell.historyRecords.size();
    type("r");
    const bool refined=wait([&] { return idle() && shell.historyRecords.size()>historyBefore; });
    QTest::qWait(150);
    check(refined && samples()>beforeRefine && currentSample() &&
          engine.geometrySnapshot==captureRevision &&
          shell.energyTrace->property("latestStartsSegment").toBool(),
          QString("refine with autodisplay off samples the boundary and starts a new segment "
                  "(facets %7->%8 rev %9 samples %1->%2 current %3 geometry %4->%5 segment %6)")
              .arg(beforeRefine).arg(samples()).arg(currentSample())
              .arg(captureRevision).arg(engine.geometrySnapshot)
              .arg(shell.energyTrace->property("latestStartsSegment").toBool())
              .arg(facetsBefore).arg(facets()).arg(engine.stateRevision));
    const auto generation=engine.stateGeneration;
    check(shell.openModel(QFileInfo("fe/cube.fe").absoluteFilePath()) &&
          wait([&] { return idle() && engine.stateGeneration>generation; }) &&
          currentSample() && exact("energyTraceBaseline")==originalEnergy,
          "reload starts a fresh generation with the original energy");
    type("this_visual_overhaul_command_does_not_exist");
    check(wait(idle) && shell.historyRecords.last().outcome=="error" &&
          exact("energyTraceLatest")==energy(),"failed execution keeps the published energy authoritative");
    type("g 100000");
    check(wait([&] { return engine.busy() && stop && stop->isEnabled(); }),"long run enables safe Stop");
    if(stop) stop->trigger();
    // A changed state adds a History undo-anchor dump row (SavedState) after the
    // command row, so the outcome is read from the last row that is not one (FIX-161).
    const auto lastCommand=[&] {
        for(auto i=shell.historyRecords.size();i>0;--i)
            if(shell.historyRecords.at(i-1).kind!=CommandHistory::Kind::SavedState) return shell.historyRecords.at(i-1);
        return CommandHistory::Record{};
    };
    const bool cancelIdle=wait(idle);
    check(cancelIdle && lastCommand().outcome=="cancelled" && exact("energyTraceLatest")==energy(),
          QString("cancelled run keeps an authoritative energy sample (outcome %1, trace %2, energy %3)")
              .arg(lastCommand().outcome,exact("energyTraceLatest"),energy()));

    QProcess cli;
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert("EVOLVERPATH",engine.searchPath());
    cli.setProcessEnvironment(env);
    cli.start(QFileInfo(engine.executablePath()).dir().filePath("evolver.exe"),{"-p1","-x","fe/cube.fe"});
    const bool started=cli.waitForStarted(5000);
    if(started) {
        cli.write("g 10\nprintf \"VISUAL_ENERGY %.17g\\n\",total_energy\nq\nq\n");
        cli.closeWriteChannel();
    }
    const bool finished=started && cli.waitForFinished(15000);
    if(started && !finished) { cli.kill(); cli.waitForFinished(5000); }
    check(finished && cli.exitCode()==0 && cli.readAllStandardOutput().contains("VISUAL_ENERGY "+afterRun.toUtf8()),
          "fresh CLI replay matches the Run energy at 17 digits");
    return passed?0:1;
}

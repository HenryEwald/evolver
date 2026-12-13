#include "shell.h"
#include "engine.h"
#include "modelhistory.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QWindow>
#include <QtTest/QTest>
#include <algorithm>
#include <cmath>

int verifyModelHistory(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    QFile file(QDir(directory).filePath("checks.txt"));
    if(!file.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&file);
    bool passed=true;
    auto check=[&](bool condition,const QString &name) {
        log<<(condition?"PASS ":"FAIL ")<<name<<Qt::endl;
        passed&=condition;
        return condition;
    };
    auto wait=[&] {
        QElapsedTimer timer;
        timer.start();
        do {
            QTest::qWait(30);
            if(engine.ready && !engine.busy() && !shell.modelHistory->locked() &&
               !shell.modelHistory->settling()) return true;
        } while(!engine.failed && timer.elapsed()<10000);
        return false;
    };
    auto state=[&] {
        const auto v=engine.stateValues;
        const auto value=v["total_energy"].toString()+" / "+v["counts"].toObject()["facets"].toString()+
            " / "+v["bodies"].toArray().at(0).toObject()["volume"].toString();
        log<<"energy / facets / volume = "<<value<<Qt::endl;
        return value;
    };
    shell.selectWorkspace(Shell::Workspace::Evolve);
    auto bar=shell.findChild<QToolBar *>("workflow");
    auto menu=shell.findChild<QMenu *>("modelHistoryMenu");
    auto undo=shell.findChild<QAction *>("modelUndo");
    auto redo=shell.findChild<QAction *>("modelRedo");
    auto all=shell.findChild<QAction *>("modelUndoAll");
    auto button=bar && undo?bar->widgetForAction(undo):nullptr;
    if(!check(wait() && shell.windowHandle()->isExposed() && shell.frameGeometry().right()<0 &&
              shell.viewport->isValid() && menu && button && button->isVisible() && redo && all &&
              !undo->isEnabled(),"real window, toolbar and empty history · "+shell.viewport->renderer)) return 1;
    const auto original=state();
    const auto model=shell.loadedModelPath;
    const int first=shell.historyList->count();
    auto click=[&](const char *name) {
        auto action=shell.findChild<QAction *>(name);
        auto widget=action?bar->widgetForAction(action):nullptr;
        if(!widget || !widget->isEnabled()) return false;
        QTest::mouseClick(widget,Qt::LeftButton);
        return wait();
    };
    if(!check(click("stepAction") && undo->isEnabled(),"Step enables Undo")) return 1;
    const auto step=state();
    if(!check(click("refineAction"),"Refine")) return 1;
    const auto refined=state();
    if(!check(click("runAction"),"Run")) return 1;
    bar->grab().save(QDir(directory).filePath("toolbar.png"));
    const auto run=state();
    auto &view=*shell.viewport;
    view.orbit(73,-41);
    view.pan(17,12);
    view.zoomBy(1.35);
    if(!check(view.commitCamera() && wait(),"commit oblique, panned and zoomed view")) return 1;
    const Camera held=view.camera;
    auto keptView=[&] {
        return shell.updatesEnabled() && view.snapshot().valid && !view.previewing &&
               !held.differsFrom(view.camera,1e-12);
    };
    check(step!=original && step!=refined && run!=refined,"distinct model states");
    auto choose=[&](int i) {
        menu->popup(bar->mapToGlobal(QPoint(10,bar->height())));
        QTest::qWait(60);
        auto a=menu->findChild<QAction *>("modelState"+QString::number(i));
        if(!a || !a->isEnabled()) { menu->hide(); return false; }
        menu->grab().save(QDir(directory).filePath("menu.png"));
        QTest::mouseClick(menu,Qt::LeftButton,Qt::NoModifier,menu->actionGeometry(a).center());
        return wait();
    };
    auto answer=[&](QMessageBox::StandardButton response) {
        QTimer::singleShot(50,&shell,[response] {
            if(auto box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                box->button(response)->click();
        });
    };
    answer(QMessageBox::Cancel);
    check(click("modelUndo") && state()==run,"cancel preserves live state");
    int boundaries=0;
    bool steady=true;
    auto observe=[&] {
        if(shell.modelHistory->holdingFrame()) {
            ++boundaries;
            const bool frame=view.snapshot().valid && !held.differsFrom(view.camera,1e-12);
            if(!frame || shell.updatesEnabled())
                log<<"Replay boundary "<<boundaries<<" valid "<<view.snapshot().valid
                   <<" camera held "<<!held.differsFrom(view.camera,1e-12)
                   <<" updates enabled "<<shell.updatesEnabled()<<Qt::endl;
            steady&=frame && !shell.updatesEnabled();
        }
    };
    auto geometryChanged=engine.geometryChanged;
    auto stateChanged=engine.stateChanged;
    engine.geometryChanged=[&] { geometryChanged(); observe(); };
    engine.stateChanged=[&] { stateChanged(); observe(); };
    answer(QMessageBox::Ok);
    const bool undone=click("modelUndo");
    engine.geometryChanged=geometryChanged;
    engine.stateChanged=stateChanged;
    check(boundaries>1 && steady,QString("Undo retains the frame through %1 replay events").arg(boundaries));
    check(keptView(),"Undo resumes painting with the original camera");
    if(!check(undone && state()==refined && redo->isEnabled(),"Undo returns to refined mesh")) {
        for(auto &r:shell.historyRecords) log<<r.origin<<" "<<r.command<<" "<<r.outcome<<Qt::endl;
        return 1;
    }
    check(click("modelUndo") && state()==step,"second Undo returns to Step");
    check(choose(3) && state()==run,"menu jumps forward to Run");
    all->trigger();
    check(wait() && state()==original && !undo->isEnabled(),"Undo all restores original");
    redo->trigger();
    check(wait() && state()==step,"Redo after Undo all");
    check(keptView(),"Redo keeps the current view");
    check(choose(3) && state()==run,"restore latest");
    auto list=shell.historyList;
    auto drawer=shell.findChild<QToolButton *>("drawerSelector_history");
    if(!drawer) return 1;
    drawer->click();
    list->scrollToItem(list->item(first));
    list->customContextMenuRequested(list->visualItemRect(list->item(first)).center());
    auto restore=list->findChild<QAction *>("historyRestoreState");
    if(!check(restore && restore->isEnabled(),"original row has Restore this state")) return 1;
    restore->trigger();
    list->findChild<QMenu *>("historyContextMenu")->hide();
    check(wait() && state()==step,"row restores state after its command");
    check(click("stepAction") && !redo->isEnabled() && !choose(3),"new edit retires forward branch");
    const auto branch=state();
    check(keptView() && !held.differsFrom(view.published,1e-12),"next Step publishes the restored engine camera");
    // D-269: a command History cannot replay becomes a saved state. Loading the
    // engine's dump of its result reproduces it to about 1e-15 relative.
    auto near=[&](const QString &a,const QString &b) {
        const auto l=a.split(" / "),r=b.split(" / ");
        if(l.size()!=3 || r.size()!=3 || l.at(1)!=r.at(1)) return false;
        for(int i:{0,2}) {
            const double p=l.at(i).toDouble(),q=r.at(i).toDouble();
            if(std::abs(p-q)>1e-9*std::max(std::abs(p),std::abs(q))+1e-12) return false;
        }
        return true;
    };
    const int source=shell.historyRecords.size();
    check(shell.dispatch("print 123","Console") && wait(),"report adds no state");
    check(shell.dispatch("hist_note := \"saved\"","Console") && wait(),"unlisted command");
    const auto printed=shell.modelHistory->statePath(3);
    int saves=0;
    for(int i=source;i<shell.historyRecords.size();++i)
        saves+=shell.historyRecords.at(i).origin=="History state" && shell.historyRecords.at(i).outcome=="ok" &&
               shell.historyRecords.at(i).hidden;
    check(!printed.isEmpty() && QFileInfo(printed).isFile() && saves==1,
          "unlisted command saved as a hidden dump through History state");
    check(click("modelUndo") && state()==branch && redo->isEnabled(),"Undo crosses saved state");
    redo->trigger();
    check(wait() && near(state(),branch) && QFileInfo(shell.loadedModelPath)==QFileInfo(printed),
          "Redo loads saved state, command not repeated");
    check(shell.dispatch("hist_proc := { g 2; 'r'; g 2 }","Console") && wait() &&
          shell.dispatch("hist_proc","Console") && wait(),"procedure defined and run");
    const auto procedure=state();
    check(shell.dispatch("g 3","Console") && wait(),"step after procedure");
    const auto after=state();
    check(procedure!=branch && after!=procedure,"procedure changes the model");
    check(click("modelUndo") && near(state(),procedure),"Undo to procedure result");
    check(keptView(),"saved state keeps the current view");
    check(click("modelUndo") && near(state(),branch),"Undo to procedure definition");
    redo->trigger();
    check(wait() && near(state(),procedure),"Redo procedure result");
    redo->trigger();
    check(wait() && near(state(),after),"Redo replays step after saved state");
    all->trigger();
    check(wait() && state()==original,"Undo all past saved states");
    check(choose(6) && near(state(),after),"menu jumps over two saved states");
    const auto copy=QDir(directory).absoluteFilePath("history-source.fe");
    QFile::remove(copy);
    if(!check(QFile::copy(model,copy) && shell.openModel(copy) && wait() &&
              !undo->isEnabled() && !redo->isEnabled() && !QFileInfo::exists(printed),
              "fresh load clears timeline and saved states")) return 1;
    check(shell.dispatch("g 1","Console") && wait() && state()==step &&
          shell.dispatch("r","Console") && wait() && state()==refined,"typed go and refine");
    answer(QMessageBox::Ok);
    if(!check(click("modelUndo") && state()==step && redo->isEnabled(),"typed Step reconstructed")) return 1;
    QFile changed(copy);
    if(!changed.open(QIODevice::Append) || changed.write("\n// external change\n")<0) return 1;
    changed.close();
    const auto revision=engine.stateRevision;
    all->trigger();
    check(wait() && engine.stateRevision==revision && state()==step,"changed source refused before reload");
    return passed?0:1;
}

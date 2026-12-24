#include <QScopedValueRollback>
#include "commandhistory.h"
#include "shell.h"
#include "engine.h"
#include "modelhistory.h"
#include "startup.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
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
    auto wait=[&](bool allowPending=false) {
        QElapsedTimer timer;
        timer.start();
        do {
            QTest::qWait(30);
            if(shell.engine->ready && !shell.engine->busy() && !shell.modelHistory->locked() &&
               (allowPending || !shell.modelHistory->settling())) return true;
        } while(!shell.engine->failed && timer.elapsed()<10000);
        return false;
    };
    auto state=[&] {
        const auto v=shell.engine->stateValues;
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
    // FIX-073: the route's own store, with neighbors the sweep must leave
    // alone (a live window, an unmarked legacy folder) and one it must collect
    // (a crashed window's expired session). Nothing touches the user's temp.
    const QDir store(shell.modelHistory->storeRoot());
    if(!check(QDir::cleanPath(store.absolutePath()).startsWith(QDir::cleanPath(QDir(directory).absolutePath())+"/"),
              "History store is inside the route folder · "+QDir::toNativeSeparators(store.absolutePath())))
        return 1;
    const auto old=QDateTime::currentDateTime().addDays(-3);
    auto aged=[&](const QString &path,const QByteArray &bytes) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size() &&
               f.setFileTime(old,QFileDevice::FileModificationTime);
    };
    QString why;
    auto neighbor=HistoryStore::open(store.path(),&why);
    const auto liveState=QDir(neighbor.folder).filePath("state-1-1.dmp");
    const auto legacy=store.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces));
    const auto deadId=QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto dead=store.filePath(deadId);
    QDir().mkpath(legacy);
    QDir().mkpath(dead);
    check(neighbor.valid() && aged(liveState,"live") &&
          aged(QDir(neighbor.folder).filePath("history-session.json"),
               QJsonDocument(QJsonObject{{"kind","evolver-history-session"},{"version",1},{"session",neighbor.id}}).toJson()) &&
          aged(QDir(legacy).filePath("state-1-1.dmp"),"legacy") &&
          aged(QDir(dead).filePath("state-1-1.dmp"),"dead") &&
          aged(QDir(dead).filePath("history-session.json"),
               QJsonDocument(QJsonObject{{"kind","evolver-history-session"},{"version",1},{"session",deadId}}).toJson()) &&
          aged(store.filePath(deadId+".lock"),"2147483000\nevolver-gui\n\n"),"sweep fixtures in the route store");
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
    // Navigation is local: the engine never receives the camera, and a Step's
    // publish does not replace the viewer's camera.
    check(keptView(),"next Step keeps the restored viewport camera");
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
    const auto own=shell.modelHistory->sessionFolder();
    check(QFileInfo(printed).absolutePath()==own && QFileInfo::exists(QDir(own).filePath("history-session.json")) &&
          QFileInfo::exists(own+".lock"),"saved state lives in a marked, locked session folder");
    check(QFileInfo::exists(liveState) && QFileInfo::exists(QDir(legacy).filePath("state-1-1.dmp")) &&
          !QFileInfo::exists(dead),"first saved state collects only the crashed session");
    check(click("modelUndo") && state()==branch && redo->isEnabled(),"Undo crosses saved state");
    answer(QMessageBox::Ok);
    redo->trigger();
    check(wait() && near(state(),branch) && QFileInfo(shell.loadedModelPath)==QFileInfo(printed),
          "Redo loads saved state, command not repeated");
    check(shell.dispatch("hist_proc := { g 2; 'r'; g 2 }","Console") && wait() &&
          shell.dispatch("hist_proc","Console") && wait(),"procedure defined and run");
    const auto procedure=state();
    check(shell.dispatch("g 3","Console") && wait(),"step after procedure");
    const auto after=state();
    check(procedure!=branch && after!=procedure,"procedure changes the model");
    answer(QMessageBox::Ok);
    check(click("modelUndo") && near(state(),procedure),"Undo to procedure result");
    check(keptView(),"saved state keeps the current view");
    answer(QMessageBox::Ok);
    check(click("modelUndo") && near(state(),branch),"Undo to procedure definition");
    redo->trigger();
    check(wait() && near(state(),procedure),"Redo procedure result");
    redo->trigger();
    check(wait() && near(state(),after),"Redo replays step after saved state");
    all->trigger();
    check(wait() && state()==original,"Undo all past saved states");
    check(choose(6) && near(state(),after),"menu jumps over two saved states");
    if(!choose(4)) return 1;
    redo->trigger();
    if(!check(wait() && near(state(),procedure),"Redo before restart")) return 1;
    const auto backing=shell.loadedModelPath;
    const auto expected=modelStateSignature(engine);
    auto digest=[&](const QString &phase) {
        QFile f(backing);
        const auto hash=f.open(QIODevice::ReadOnly)?
            QCryptographicHash::hash(f.readAll(),QCryptographicHash::Sha256).toHex():QByteArray();
        log<<phase<<" source="<<model<<" input="<<backing<<" exists="<<f.exists()<<" sha256="<<hash<<Qt::endl;
        return hash;
    };
    const auto hash=digest("before");
    check(!shell.recentModels.contains(backing) &&
          shell.workspaceDocument()["model"].toObject()["origin_model"].toString()==model &&
          !shell.saveWorkspace(QDir(directory).filePath("private.workspace")),
          "temporary state stays out of Recents and durable workspace loads");
    if(!QFile::rename(backing,backing+".held")) return 1;
    shell.relaunchRequested(engine.options,backing);
    check(shell.engine==&engine && near(state(),procedure),"missing input refused before detach");
    if(!QFile::rename(backing+".held",backing)) return 1;
    StartupDialog startup(&shell);
    startup.load(engine.options);
    if(!check(startup.restart() && shell.engine!=&engine,"Startup options replaces engine")) return 1;
    if(!check(!hash.isEmpty() && digest("launch")==hash,"restart retains saved input")) return 1;
    if(!check(wait() && digest("ready")==hash && near(state(),procedure) &&
              modelStateSignature(*shell.engine)==expected &&
              shell.checkpointOriginModel()==model,"restart reproduces saved state and source")) return 1;
    auto failed=shell.replaceEngine(shell.engine->options,backing,
                                    QDir(directory).absoluteFilePath("missing-engine.exe"),directory);
    if(!check(failed && failed->failed && digest("failed")==hash,"failed launch keeps input")) return 1;
    shell.restartRequested();
    if(!check(wait() && shell.loadedModelPath==backing && modelStateSignature(*shell.engine)==expected,
              "retry uses current saved state instead of startup source")) return 1;
    const auto snapshot=QDir(directory).absoluteFilePath("explicit.dmp");
    if(!check(QFile::copy(backing,snapshot) && shell.openModel(snapshot) && wait(),
              "open explicit snapshot")) return 1;
    shell.restartRequested();
    if(!check(wait() && shell.loadedModelPath==snapshot && shell.checkpointOriginModel()==snapshot &&
              modelStateSignature(*shell.engine)==expected && !QFileInfo::exists(backing),
              "restart explicit snapshot releases private input")) return 1;
    const auto copy=QDir(directory).absoluteFilePath("history-source.fe");
    QFile::remove(copy);
    if(!check(QFile::copy(model,copy) && shell.openModel(copy) && wait() &&
              !undo->isEnabled() && !redo->isEnabled() && !QFileInfo::exists(printed) && !QFileInfo::exists(backing),
              "fresh load clears timeline and saved states")) return 1;
    check(shell.dispatch("g 1","Console") && wait() && state()==step &&
          shell.dispatch("r","Console") && wait() && state()==refined,"typed go and refine");
    answer(QMessageBox::Ok);
    // After replacing the engine the toolbar can be relaid out. Exercise
    // the same Undo action directly, as for Redo above.
    const int prior=shell.historyRecords.size();
    undo->trigger();
    if(!check(wait() && state()==step && redo->isEnabled(),"typed Step reconstructed")) {
        log<<"Undo enabled "<<undo->isEnabled()<<" redo "<<redo->isEnabled()<<Qt::endl;
        for(int i=prior;i<shell.historyRecords.size();++i) {
            const auto &record=shell.historyRecords.at(i);
            log<<record.origin<<" "<<record.command<<" "<<record.outcome<<Qt::endl;
        }
        return 1;
    }
    // FIX-169, FIX-180: under load the automatic display command could start
    // while the Restore question was open, and the accepted restore was dropped.
    auto displays=[&] {
        int n=0;
        for(const auto &row:shell.historyRecords) n+=row.kind==CommandHistory::Kind::Display;
        return n;
    };
    // The state arrives before the engine is ready. Skip the request made for
    // that one state, as when the two messages are read separately.
    shell.displayRequested=false;
    int shown=displays();
    const auto published=shell.engine->stateChanged;
    bool skipped=false;
    shell.engine->stateChanged=[&] {
        const bool first=!skipped;
        skipped=true;
        if(first) shell.displayRequested=true;
        published();
        if(first) QTimer::singleShot(0,&shell,[&shell] { shell.displayRequested=false; });
    };
    const bool sentRefine=shell.dispatch("r","Console") && wait();
    shell.engine->stateChanged=published;
    check(sentRefine && wait() && state()==refined && displays()==shown+1,
          "display command follows the first ready boundary");
    if(!check(shell.openModel(copy) && wait() && shell.dispatch("g 1","Console") && wait() &&
              shell.dispatch("r","Console") && wait() && state()==refined,"fresh typed go and refine")) return 1;
    bool overlapped=false;
    shown=displays();
    QTimer::singleShot(50,&shell,[&] {
        auto box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if(!box) return;
        shell.displayRequested=false;
        shell.requestDisplay();
        overlapped=!shell.engine->ready || shell.engine->busy();
        box->button(QMessageBox::Ok)->click();
    });
    undo->trigger();
    const bool settled=wait();
    log<<"settled "<<settled<<" overlapped "<<overlapped<<" display commands "<<displays()-shown<<Qt::endl;
    if(!check(settled && overlapped && displays()==shown+1 && state()==step && redo->isEnabled(),
              "accepted Undo waits for the display command")) return 1;
    QFile changed(copy);
    if(!changed.open(QIODevice::Append) || changed.write("\n// external change\n")<0) return 1;
    changed.close();
    const auto revision=shell.engine->stateRevision;
    all->trigger();
    check(wait() && shell.engine->stateRevision==revision && state()==step,"changed source refused before reload");
    shell.restartRequested();
    check(wait() && shell.loadedModelPath==copy && shell.modelLoadBytes.endsWith("// external change\n") &&
          state()==original && QFileInfo::exists(snapshot),"ordinary restart reads current source and keeps snapshot");
    shell.relaunchRequested(shell.engine->options,{});
    QElapsedTimer timeout;
    timeout.start();
    while(shell.engine->inputContext()!="file_name" && timeout.elapsed()<5000) QTest::qWait(30);
    check(shell.loadedModelPath.isEmpty() && shell.engine->inputContext()=="file_name" &&
          shell.openModel(copy) && wait() && state()==original,"empty launch accepts filename prompt");
    QFile cube(model),hook(QDir(directory).filePath("callback.fe"));
    if(!check(cube.open(QIODevice::ReadOnly) && hook.open(QIODevice::WriteOnly),"callback fixture")) return 1;
    hook.write("procedure review_hook();\nparameter probe_value = 1 on_assign_call review_hook\n");
    hook.write(cube.readAll());
    // Compute the marker so echoing the procedure during reload cannot count as a call.
    hook.write("\nprocedure review_hook() { print 43219874 + probe_value; }\n");
    hook.close();
    if(!check(shell.openModel(hook.fileName()) && wait(),"load callback model")) return 1;
    QString output;
    QScopedValueRollback<decltype(shell.agentPrinted)> tap(shell.agentPrinted,
        [&](const QString &text) { output+=text; });
    auto limit=[&] { return shell.engine->stateValues["solver"].toObject()["scale_limit"].toString().toDouble(); };
    if(!check(shell.dispatch("print 123; scale_limit := 0.123","Console") && wait() &&
              limit()==0.123 && !shell.modelHistory->statePath(1).isEmpty(),"compound print saved")) return 1;
    if(!check(shell.dispatch("probe_value := 2","Console") && wait() &&
              output.count("43219876")==1 && !shell.modelHistory->statePath(2).isEmpty(),
              "assignment invokes callback once and saves result")) return 1;
    const auto assigned=modelStateSignature(*shell.engine);
    answer(QMessageBox::Ok);
    undo->trigger();
    if(!check(wait() && limit()==0.123 && redo->isEnabled(),"Undo retains compound limit")) return 1;
    answer(QMessageBox::Cancel);
    undo->trigger();
    check(wait() && limit()==0.123,"dump consent does not authorize source reload");
    answer(QMessageBox::Ok);
    undo->trigger();
    check(wait() && limit()==1,"confirmed source reload restores original limit");
    redo->trigger();
    check(wait() && limit()==0.123,"Redo restores compound limit");
    answer(QMessageBox::Ok);
    redo->trigger();
    check(wait() && limit()==0.123 && modelStateSignature(*shell.engine)==assigned,"Redo restores parameter and limit");
    log<<"Callback count "<<output.count("43219876")<<" loaded "<<shell.loadedModelPath
       <<" expected "<<shell.modelHistory->statePath(2)<<Qt::endl;
    check(output.count("43219876")==1,"Redo does not repeat callback");
    check(!redo->isEnabled() && QFileInfo(shell.loadedModelPath)==QFileInfo(shell.modelHistory->statePath(2)),
          "Redo reaches saved assignment");
    if(modelStateSignature(*shell.engine)!=assigned)
        log<<QJsonDocument(assigned).toJson()<<QJsonDocument(modelStateSignature(*shell.engine)).toJson()<<output<<Qt::endl;
    answer(QMessageBox::Ok);
    undo->trigger();
    if(check(wait() && redo->isEnabled(),"return to first dump")) {
        const auto revision=shell.engine->stateRevision;
        check(QFile::remove(shell.modelHistory->statePath(2)),"remove route-owned dump");
        redo->trigger();
        check(wait() && shell.engine->stateRevision==revision,"missing dump refused before load");
    }
    if(!check(shell.openModel(QFileInfo("gui/fluid/templates/01-sessile-drop.fe").absoluteFilePath()) &&
              wait(),"load sessile drop")) return 1;
    output.clear();
    check(shell.dispatch("fluid_report()","Console") && wait() &&
          output.contains("wetted_area_Water_Plate_1 1.054168547"),"original wall quantity");
    const auto before=modelStateSignature(*shell.engine);
    check(shell.dispatch("print 123; wetted_area_Water_Plate_1.modulus := 2; recalc; fluid_report()","Console") &&
          wait() && before==modelStateSignature(*shell.engine) && !shell.modelHistory->statePath(2).isEmpty() &&
          output.contains("wetted_area_Water_Plate_1 2.108337094"),
          "compound quantity edit saved despite equal comparison");
    QFile branchScript(QDir(directory).absoluteFilePath("branch.cmd"));
    check(shell.exportHistoryScript(branchScript.fileName()) && branchScript.open(QIODevice::ReadOnly|QIODevice::Text),
          "export branch after private restore");
    const auto branchText=branchScript.readAll();
    check(branchText.contains("temporary History model") &&
          branchText.contains("after unsupported dependency") &&
          !branchText.contains("\nprint 123; wetted_area"),"branch never executes against the preceding surface");
    QFile transcript(QDir(directory).absoluteFilePath("history-log.txt"));
    if(!check(shell.dispatch("logfile \""+transcript.fileName()+"\"","Console") && wait(true) &&
              shell.modelHistory->settling(),"active log defers dump")) return 1;
    check(shell.dispatch("list bodies; scale_limit := 0.25","Console") && wait(true) &&
          limit()==0.25 && shell.modelHistory->settling(),"compound list folded into deferred state");
    check(shell.dispatch("logfile off","Console") && wait() && !shell.modelHistory->statePath(3).isEmpty() &&
          transcript.open(QIODevice::ReadOnly) && !transcript.readAll().contains("dump "),
          "saved after logging ends without private dump in transcript");
    // FIX-102: exhaust the snapshot budget after and within the parameter list.
    QFile seed("fe/cube.fe");
    if(!check(seed.open(QIODevice::ReadOnly),"read cube for History budget fixtures")) return 1;
    const QByteArray sourceBytes=seed.readAll();
    for(int count:{34,200}) {
        QByteArray data;
        for(int i=0;i<count;++i)
            data+="parameter ndp"+QByteArray::number(i)+" = "+QByteArray::number(i)+".125\n";
        for(int i=0;i<6;++i)
            data+="quantity ndq"+QByteArray::number(i)+" info_only method facet_area\n";
        data+=sourceBytes;
        QFile fixture(QDir(directory).absoluteFilePath(QString("budget-%1.fe").arg(count)));
        if(!check(fixture.open(QIODevice::WriteOnly) && fixture.write(data)==data.size(),
                  "write snapshot budget fixture")) return 1;
        fixture.close();
        if(!check(shell.openModel(fixture.fileName()) && wait(),"open budget fixture")) return 1;
        const auto v=shell.engine->stateValues;
        const int listed=v["parameters"].toArray().size();
        const int total=v["counts"].toObject()["parameters"].toString().toInt();
        const bool complete=count==34;
        log<<"parameters "<<listed<<"/"<<total<<" truncated "<<v["detail_truncated"].toBool()<<Qt::endl;
        if(!check(v["detail_truncated"].toBool() && total>=count &&
                  v["parameters_listed"].toString().toInt()==listed &&
                  (complete ? listed==total : listed<total),"verify actual truncation boundary")) return 1;
        const auto initial=state();
        if(!check(click("stepAction") && undo->isEnabled() && state()!=initial,
                  "Step changes the budget fixture")) return 1;
        const auto stepped=state();
        const auto revision=shell.engine->stateRevision;
        const auto generation=shell.engine->stateGeneration;
        answer(QMessageBox::Ok);
        undo->trigger();
        if(complete)
            check(wait() && state()==initial && redo->isEnabled(),"Undo accepts unrelated metadata truncation");
        else
            check(wait() && state()==stepped && shell.engine->stateRevision==revision &&
                  shell.engine->stateGeneration==generation && !redo->isEnabled() &&
                  shell.statusBar()->currentMessage().contains("omitted model details"),
                  "incomplete parameters refuse Undo before reload");
    }
    return passed?0:1;
}

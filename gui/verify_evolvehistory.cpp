#include "shell.h"
#include "commandhistory.h"
#include "engine.h"
#include "modelhistory.h"
#include "feedback.h"
#include "verifycapture.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QWindow>
#include <QtTest/QTest>
#include <algorithm>

int verifyEvolveHistory(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);
    const QDir out(directory);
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
    shell.selectWorkspace(Shell::Workspace::Evolve);
    Feedback::setOverlaysEnabled(true);
    const auto history=shell.findChild<QToolButton *>("drawerSelector_history");
    const auto console=shell.findChild<QToolButton *>("drawerSelector_console");
    const auto step=shell.findChild<QAction *>("stepAction");
    const auto workflow=shell.findChild<QToolBar *>("workflow");
    const auto stepButton=workflow && step?workflow->widgetForAction(step):nullptr;
    const auto pill=shell.runPillWidget();
    const auto stop=pill?pill->findChild<QPushButton *>("tutorialPillAction"):nullptr;
    const auto pillText=pill?pill->findChild<QLabel *>("tutorialPillText"):nullptr;
    const auto list=shell.historyList;
    check(history && console && stepButton && stop && pillText && list,
          "Evolve History, Console, Step and live Stop controls exist");
    if(!passed) return 1;
    const auto renderer=shell.viewport->renderer.toLower();
    check(wait([&] { return engine.ready && !shell.viewport->snapshot().facets.isEmpty(); }) &&
          shell.windowHandle()->isExposed() && shell.frameGeometry().right()<0 &&
          shell.viewport->isValid() && !renderer.isEmpty() && !renderer.contains("software") &&
          !renderer.contains("llvmpipe") && !renderer.contains("gdi generic"),
          "real engine with cube and an exposed off-desktop hardware window: "+shell.viewport->renderer);
    if(!passed) return 1;

    auto type=[&](const QString &command) {
        QTest::mouseClick(console,Qt::LeftButton);
        shell.input->setFocus();
        shell.input->setText(command);
        QTest::keyClick(shell.input,Qt::Key_Return);
    };
    // D-269: hidden bookkeeping rows (camera commits, History saved states)
    // are not counted, so row numbers follow what the reader sees.
    auto shown=[&](int row)->QListWidgetItem * {
        for(int i=0;i<list->count();++i) if(!list->item(i)->isHidden() && row--==0) return list->item(i);
        return nullptr;
    };
    auto shownCount=[&] { int n=0; for(int i=0;i<list->count();++i) n+=!list->item(i)->isHidden(); return n; };
    auto rowText=[&](int row) { return shown(row)?shown(row)->text():QString(); };
    auto completed=[&](int row,const QString &command,const QString &outcome,const QString &label) {
        auto item=shown(row);
        if(!item || item->data(Qt::UserRole).toString()!=command) return -1.0;
        const int i=item->data(Shell::historyRecordRole).toInt();
        if(shell.historyRecords.value(i).outcome!=outcome) return -1.0;
        const auto match=QRegularExpression("  "+label+" · (\\d+\\.\\d{3}) s  \\[")
            .match(item->text());
        return match.hasMatch()?match.captured(1).toDouble():-1.0;
    };

    const int success=shownCount();
    QTest::mouseClick(stepButton,Qt::LeftButton);
    check(wait([&] { return engine.ready && completed(success,"go 1","ok","Succeeded")>=0; }),
          "the Step command succeeds and its row displays the final elapsed time");
    const auto successText=rowText(success);

    const QString badCommand="print history_check_unknown_name";
    const int error=shownCount();
    type(badCommand);
    check(wait([&] { return engine.ready && completed(error,badCommand,"error","Failed")>=0; }),
          "a real recoverable console error is timed and marked Failed on its own row");
    const auto errorText=rowText(error);

    const QString longCommand="g 1000000";
    const int cancel=shownCount();
    type(longCommand);
    QTest::mouseClick(history,Qt::LeftButton);
    check(list->isVisible() && wait([&] {
        return pill->isVisible() && !pillText->text().endsWith("0:00");
    }) && rowText(cancel).contains("Running"),"History shows Running while the live indicator reaches one second");
    if(!pill->isVisible()) return 1;
    QTest::mouseClick(stop,Qt::LeftButton);
    check(wait([&] { return engine.ready && completed(cancel,longCommand,"cancelled","Cancelled")>=1.0; }) &&
          rowText(cancel+1).contains("[Stop]") && !pill->isVisible(),
          "live Stop cancels the timed command and leaves the separate Stop request row");
    const auto stopped=shell.historyRecords.value(shell.lastAppliedRow);
    check(stopped.stopRequested && stopped.outcome=="cancelled" && stopped.command==longCommand &&
          stopped.boundary=="READY_MAIN","Stop is attached to the execution it cancelled");
    const auto cancelText=rowText(cancel);

    if(auto item=shown(success)) {
        list->scrollToItem(item);
        const auto pos=list->visualItemRect(item).center();
        QTest::mouseClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,pos);
        QTest::mouseDClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,pos);
    }
    check(wait([&] {
        return engine.ready && rowText(cancel+2).contains("[History]  go 1") &&
               completed(cancel+2,"go 1","ok","Succeeded")>=0;
    }),"double-clicking History replays only the original command and adds a completed row");
    check(rowText(success)==successText && rowText(error)==errorText && rowText(cancel)==cancelText,
          "all three earlier rows retain their exact duration and outcome after replay");

    const int graphics=shownCount();
    type("s");
    check(wait([&] { return engine.inputContext()=="graphics"; }),"the graphics command opens a real engine prompt");
    QTest::qWait(120);
    type("q");
    check(wait([&] {
        const auto elapsed=completed(graphics,"s","ok","Succeeded");
        return engine.ready && elapsed>=0.120 && completed(graphics+1,"q","ok","Succeeded")==elapsed;
    }),"the graphics command and its reply share the execution outcome and elapsed time");

    QFile exported(out.filePath("history.cmd"));
    const bool saved=shell.exportHistoryScript(exported.fileName()) && exported.open(QIODevice::ReadOnly|QIODevice::Text);
    const auto body=saved?QString::fromUtf8(exported.readAll()).split('\n'):QStringList();
    check(body.count("go 1")==2 && body.contains("// [not replayed: the engine reported an error] "+badCommand) &&
          !body.contains(longCommand) && body.contains("// [not replayed: unfinished or cancelled] "+longCommand) && body.contains("s") && body.contains("q") &&
          std::none_of(body.cbegin(),body.cend(),[](const QString &line) {
              return line.contains(" · ") || line.contains("cancel request");
          }),"script export keeps exact command lines and the existing error comment");
    QTest::mouseClick(history,Qt::LeftButton);
    log<<successText<<'\n'<<errorText<<'\n'<<cancelText<<'\n';
    check(list->isVisible() && Verify::captureWindow(&shell,out,"evolve-history"),"captured the completed History rows");
    {
        // The rows in the other palette, then the original scheme again.
        QAction *original=nullptr;
        for(int scheme : {0,1,2})
            if(auto a=shell.findChild<QAction *>("themeScheme"+QString::number(scheme)); a && a->isChecked()) original=a;
        auto light=shell.findChild<QAction *>("themeScheme2");
        if(light) light->trigger();
        QTest::qWait(200);
        check(light && Verify::captureWindow(&shell,out,"evolve-history-light"),"captured History in the light palette");
        if(original) original->trigger();
        QTest::qWait(200);
    }

    // Exercise another dispatch from the ready notification itself, as a
    // workflow queue can do. The prior row must already have its own result.
    const int first=shownCount();
    const auto status=engine.status;
    // Include the ready-triggered Step and any private saved-state commands.
    // State queries also consume request IDs without starting an execution.
    const auto previousObserver=engine.controlSent;
    engine.controlSent=[&](const QJsonObject &frame) {
        if(previousObserver) previousObserver(frame);
        log<<"request "<<frame.value("request_id").toString()<<' '
           <<frame.value("message_type").toString()<<' '
           <<frame.value("payload").toObject().value("text").toString()<<'\n';
    };
    quint64 acceptedRequest=0,startedExecution=0,finishedExecution=0;
    bool finishedOk=false;
    const auto finished=engine.commandFinished;
    engine.commandFinished=[&](const QString &outcome,const QString &boundary) {
        const auto request=engine.requestId(),execution=engine.executionId();
        if(acceptedRequest && request==acceptedRequest) {
            finishedExecution=execution;
            finishedOk=engine.ready && boundary=="READY_MAIN" && outcome=="ok";
        }
        if(finished) finished(outcome,boundary);
        log<<"command_finished request "<<request<<" execution "<<execution<<' '<<boundary<<' '<<outcome;
        for(int i=first;i<shell.historyRecords.size();++i) {
            const auto &record=shell.historyRecords.at(i);
            if(record.request==request)
                log<<" row "<<i<<" execution "<<record.execution<<" boundary "<<record.boundary<<" outcome "<<record.outcome;
        }
        log<<'\n';
    };
    bool queued=true;
    engine.status=[&](const QString &message) {
        status(message);
        if(queued && engine.ready && message.contains("completed: error")) {
            queued=false;
            step->trigger();
        }
    };
    type(badCommand);
    const bool both=wait([&] {
        return !queued && engine.ready && !engine.busy() && !shell.modelHistory->settling() &&
               completed(first+1,"go 1","ok","Succeeded")>=0;
    });
    engine.status=status;
    check(both && completed(first,badCommand,"error","Failed")>=0,
          "dispatch from the ready notification leaves the failed and successful rows with their own results");

    auto traceRow=[&](const QString &phase,int index) {
        const auto r=shell.historyRecords.value(index);
        log<<phase<<" row "<<index<<" command "<<r.command<<" request "<<r.request
           <<" execution "<<r.execution<<" boundary "<<r.boundary<<" outcome "<<r.outcome
           <<" engine "<<engine.requestId()<<'/'<<engine.executionId()<<Qt::endl;
    };
    const auto started=engine.executionStarted;
    engine.executionStarted=[&] {
        if(acceptedRequest && engine.requestId()==acceptedRequest) startedExecution=engine.executionId();
        if(started) started();
        traceRow("started",shell.lastAppliedRow);
    };
    bool acceptedBeforeStatus=false;
    int acceptedId=-1;
    engine.status=[&](const QString &message) {
        if(message.startsWith("RUNNING:") && shell.lastAppliedRow>=0) {
            const auto &r=shell.historyRecords.at(shell.lastAppliedRow);
            acceptedId=shell.lastAppliedRow;
            acceptedRequest=engine.requestId();
            traceRow("RUNNING",acceptedId);
            acceptedBeforeStatus=r.command=="print 123" && r.request==engine.requestId() && r.outcome=="sent";
        }
        status(message);
    };
    const bool sent=shell.dispatch("print 123","Console");
    const int id=shell.lastAppliedRow;
    engine.status=[&](const QString &message) {
        traceRow(message,id);
        status(message);
    };
    list->clear();
    shell.rebuildHistory();
    // A saved state or the next user command can advance the global IDs.
    // Match both engine callbacks to the request accepted at RUNNING.
    auto idle=[&] { return engine.ready && !engine.busy() && !shell.modelHistory->settling(); };
    const bool ready=sent && wait([&] { return finishedExecution && idle(); });
    const bool matched=ready && finishedOk && startedExecution && startedExecution==finishedExecution;
    log<<"accepted request "<<acceptedRequest<<" started "<<startedExecution
       <<" finished "<<finishedExecution<<" ok "<<finishedOk<<Qt::endl;
    // Exercise a subsequent execution before inspecting the rebuilt list.
    const bool later=ready && shell.dispatch("print 456","Console");
    const int laterId=shell.lastAppliedRow;
    const auto laterRequest=engine.requestId();
    const bool laterReady=later && wait(idle);
    // Rebuilding restores earlier rows cleared from the drawer. Resolve
    // the visible position again from the new command's journal index.
    int position=0;
    while(auto *item=shown(position)) {
        if(item->data(Shell::historyRecordRole)==QVariant(laterId)) break;
        ++position;
    }
    const auto laterRow=shell.historyRecords.value(laterId);
    log<<"later row "<<laterId<<" visible index "<<position<<" before rebuild "<<first<<Qt::endl;
    check(laterReady && laterId>id && laterRequest>acceptedRequest && laterRow.request==laterRequest &&
          laterRow.execution>finishedExecution && laterRow.boundary=="READY_MAIN" &&
          completed(position,"print 456","ok","Succeeded")>=0,
          "another command completes before inspecting the rebuilt row");
    engine.status=status;
    engine.executionStarted=started;
    engine.controlSent=previousObserver;
    engine.commandFinished=finished;
    traceRow("rebuilt",id);
    QListWidgetItem *generated=nullptr;
    for(int i=0;i<list->count();++i)
        if(list->item(i)->data(Shell::historyRecordRole)==QVariant(id)) generated=list->item(i);
    const bool listed=generated!=nullptr;
    log<<"sent "<<sent<<" accepted "<<acceptedBeforeStatus<<" ready "<<ready<<" listed "<<listed<<'\n';
    check(sent && acceptedBeforeStatus && acceptedId==id && matched && listed &&
          shell.historyRecords.at(id).request==acceptedRequest &&
          shell.historyRecords.at(id).execution==finishedExecution &&
          shell.historyRecords.at(id).boundary=="READY_MAIN" &&
          shell.historyRecords.at(id).outcome=="ok" && list->count()>0,
          "accepted before synchronous status, completion survives clearing and rebuilding History");
    if(!sent || id<0 || id>=shell.historyRecords.size()) return 1;
    const auto beforeRepeat=shell.historyRecords.size();
    auto &row=shell.historyRecords[id];
    row.dependency=CommandHistory::Dependency::Program;
    row.dependencyPath=out.filePath("missing-program.cmd");
    row.source="print 123;";
    if(generated) list->itemDoubleClicked(generated);
    check(generated && shell.historyRecords.size()==beforeRepeat,"Run again refuses a missing generated program");
    QFile changed(out.filePath("missing-program.cmd"));
    const bool wrote=changed.open(QIODevice::WriteOnly|QIODevice::NewOnly) && changed.write("print 456;")==10;
    changed.close();
    if(generated && wrote) list->itemDoubleClicked(generated);
    check(generated && wrote && shell.historyRecords.size()==beforeRepeat,
          "Run again refuses a changed program even at equal size");
    const int interrupted=shownCount();
    type("s");
    const bool waiting=wait([&] { return engine.inputContext()=="graphics"; });
    if(waiting) engine.terminateOwnedProcess("History verification interrupted the engine");
    check(waiting && engine.failed && completed(interrupted,"s","interrupted","Interrupted")>=0,
          "losing the engine at a prompt times the pending row and marks it Interrupted");
    return passed?0:1;
}

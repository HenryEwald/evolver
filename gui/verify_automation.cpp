#include "automation.h"
#include "commandhistory.h"
#include "appsettings.h"
#include "agentdock.h"
#include "assist/chatqueue.h"
#include "shell.h"
#include "engine.h"
#include "mcp/discovery.h"
#include "mcp/toolregistry.h"
#include "mcp/sessions.h"
#include "mcp/mcpserver.h"
#include "mcp/jobs.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QListWidget>
#include <QToolButton>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QLabel>
#include <QLocalSocket>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QRegularExpression>
#include <QTextStream>
#include <QTimer>
#include <QtTest/QTest>

int verifyAutomation(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory); QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    log<<"window DPR "<<shell.devicePixelRatioF()<<" viewport DPR "<<shell.viewport->devicePixelRatioF()<<'\n';
    auto check=[&](bool ok,const QString &what) { log<<(ok?"PASS ":"FAIL ")<<what<<'\n'; log.flush(); passed&=ok; };
    auto wait=[&](auto predicate) { QElapsedTimer clock; clock.start(); while(!predicate() && clock.elapsed()<15000) QTest::qWait(20); return predicate(); };
    auto receive=[&](QLocalSocket &socket) { wait([&] { return socket.canReadLine() || socket.state()==QLocalSocket::UnconnectedState; }); return QJsonDocument::fromJson(socket.readLine()).object(); };
    auto send=[](QLocalSocket &socket,const QJsonObject &message) { socket.write(QJsonDocument(message).toJson(QJsonDocument::Compact)+'\n'); socket.flush(); };
    check(QGuiApplication::platformName()=="windows" && shell.viewport->isValid() && shell.viewport->frames>0,"native window with actual OpenGL viewport");
    log<<"GL renderer "<<shell.viewport->renderer<<'\n';
    check(!shell.viewport->renderer.toLower().contains("software") && !shell.viewport->renderer.toLower().contains("llvmpipe"),"hardware rendering");
    check(!shell.automation,"attach disabled by default");
    const auto discovery=directory+"/agents"; shell.setProperty("automationDiscoveryDirectory",discovery);
    const auto project=QDir(directory).absoluteFilePath("project"); QDir().mkpath(project);
    auto *preferences=shell.findChild<QAction *>("automation.preferences");
    check(preferences!=nullptr,"registry Preferences action exists");
    if(!preferences) return 1;
    bool preferencesDriven=false;
    QTimer controls; controls.setInterval(20);
    QObject::connect(&controls,&QTimer::timeout,&shell,[&] {
        auto *dialog=shell.findChild<QDialog *>("automationPreferences"); if(!dialog || !dialog->isVisible()) return;
        dialog->findChild<QCheckBox *>("automationAllowAttach")->setChecked(true);
        dialog->findChild<QCheckBox *>("automationAskSolve")->setChecked(true);
        dialog->findChild<QPlainTextEdit *>("automationProjectFolders")->setPlainText(project);
        auto *level=dialog->findChild<QComboBox *>("automationAssistConsent");
        if(level) level->setCurrentIndex(level->findData("edit"));
        preferencesDriven=true; controls.stop(); dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    }); controls.start(); preferences->trigger(); controls.stop();
    check(preferencesDriven && shell.automation && shell.automation->listening(),"production preferences enable listener");
    if(!shell.automation) { log<<shell.property("automationError").toString()<<'\n'; return 1; }
    auto settings=appSettings(); const auto persisted=readAutomationPreferences(settings);
    check(settings.format()==QSettings::IniFormat && settings.fileName().startsWith(QDir(directory).absolutePath()),"verification settings are files inside this route output");
    check(persisted.allowAttach && persisted.askSolve && persisted.projectFolders==QStringList{project},"automation settings persist in isolated store");
    // D-258 Task 15: a fresh settings object stands in for a restart.
    auto storedConsent=[] { auto fresh=appSettings(); return readAutomationPreferences(fresh).assistConsent; };
    check(persisted.assistConsent=="edit" && storedConsent()=="edit" && shell.property("assistConsent")=="edit","Agent may level from Preferences persists across a restart");
    const auto records=Mcp::discoverAgents(discovery); check(records.size()==1,"enabled GUI publishes private discovery");
    if(records.size()!=1) return 1;
    const auto record=records[0];
    int dialogCount=0; QString choice="agentConsentDeny"; bool labels=true,levelShown=true;
    QTimer consent; consent.setInterval(20);
    QObject::connect(&consent,&QTimer::timeout,&shell,[&] {
        auto *dialog=shell.findChild<QDialog *>("agentConsent"); if(!dialog || !dialog->isVisible()) return;
        ++dialogCount;
        labels&=dialog->findChild<QLabel *>("agentConsentClient")->text()=="route-client" &&
            dialog->findChild<QLabel *>("agentConsentPid")->text()==QString::number(QCoreApplication::applicationPid()) &&
            dialog->findChild<QLabel *>("agentConsentProject")->text()==project && dialog->x()<0;
        auto *level=dialog->findChild<QComboBox *>("agentConsentLevel");
        levelShown&=level && level->currentData()=="edit" && level->count()==3;
        if(level && choice=="agentConsentSession") level->setCurrentIndex(level->findData("explain"));
        dialog->findChild<QPushButton *>(choice)->click();
    }); consent.start();
    auto attach=[&](QLocalSocket &socket) {
        socket.connectToServer(record.pipe); if(!wait([&] { return socket.state()==QLocalSocket::ConnectedState; })) return false;
        send(socket,{{"evolver_attach",1},{"token",record.token},{"client","route-client"}});
        return receive(socket).value("accepted").toBool();
    };
    auto close=[&](QLocalSocket &socket) { socket.abort(); wait([&] { return shell.automation->client().isEmpty(); }); QTest::qWait(30); };
    { QLocalSocket socket; check(!attach(socket) && dialogCount==1 && shell.automation->client().isEmpty(),"Deny refuses authenticated relay"); close(socket); }
    choice="agentConsentOnce";
    { QLocalSocket socket; check(attach(socket) && dialogCount==2,"Allow once accepts only this connection"); close(socket); }
    choice="agentConsentSession";
    { QLocalSocket socket; check(attach(socket) && dialogCount==3,"reconnect after Allow once asks again; Allow for session accepted"); close(socket); }
    QLocalSocket socket; check(attach(socket) && dialogCount==3 && labels,"session consent reuses named grant and dialog shows OS PID/project off desktop");
    consent.stop();
    check(levelShown && storedConsent()=="explain" && shell.property("assistConsent")=="explain","consent dialog shows Agent may and stores the level chosen with Allow");
    int id=1;
    auto rpc=[&](const QString &method,const QJsonObject &params,QString *error=nullptr) {
        const int request=id++; send(socket,{{"jsonrpc","2.0"},{"id",request},{"method",method},{"params",params}});
        QElapsedTimer clock; clock.start();
        while(clock.elapsed()<15000) {
            const auto message=receive(socket);
            if(message.value("id")==request) {
                if(error) *error=message.value("error").toObject().value("message").toString();
                return message.value("result").toObject();
            }
            if(message.isEmpty()) break;
        }
        return QJsonObject{};
    };
    auto tool=[&](const QString &name,const QJsonObject &args) { return rpc("tools/call",{{"name",name},{"arguments",args}}); };
    check(rpc("initialize",{{"protocolVersion","2025-11-25"},{"capabilities",QJsonObject{}},{"clientInfo",QJsonObject{{"name","untrusted-initialize-name"},{"version","1"}}}}).contains("serverInfo"),"attached production MCP initializes");
    const auto listed=Mcp::callResultData(tool("session_list",{})).value("sessions").toArray();
    check(listed.size()==1 && listed[0].toObject().value("session")=="gui" && listed[0].toObject().value("kind")=="attached","shared catalog registers GUI workspace");
    auto *workspace=shell.automation->sessions().find("gui"); QString why;
    // The isolated runtime and installed kits discover different sample roots.
    // Exercise the explicit project grant rather than depending on that layout.
    const auto cube=QDir(project).filePath("cube.fe");
    check(QFile::copy(QDir::current().absoluteFilePath("fe/cube.fe"),cube),"copy unchanged sample into the explicitly allowed project");
    check(workspace && wait([&] { return !workspace->busy(); }) && workspace->loadModel(cube,&why),"initial attached load uses shared workspace");
    if(!why.isEmpty())log<<"initial load diagnostic "<<why<<'\n';
    check(workspace && wait([&] { return !workspace->busy() && engine.ready && engine.geometryGeneration==engine.stateGeneration && engine.geometrySnapshot>0; }),"initial model display resumes after owned stdout drain");
    const QJsonObject args{{"session","gui"},{"command","print 40"}};
    const QJsonObject action{{"session","gui"},{"id","evolve.recalc"},{"params",QJsonObject{}}};
    const auto count=shell.historyRecords.size();
    // D-226 keeps advanced actions outside the attached catalog at every level.
    auto actionUnavailable=[&] {
        QString error;
        rpc("tools/call",{{"name","action_run"},{"arguments",action}},&error);
        return error=="Unknown tool" && shell.historyRecords.size()==count;
    };
    check(actionUnavailable(),"Explain rejects unavailable action_run without dispatch");
    check(Mcp::callResultData(tool("engine_command",args))["error"].toString().contains("Only explain") &&
          shell.historyRecords.size()==count,"Explain blocks console before solve approval or dispatch");
    QJsonObject change{{"session","gui"},{"what","Consent probe"},{"ops",QJsonArray{
        QJsonObject{{"op","set_parameter"},{"name","consent_probe"},{"value","2.00"}}}}};
    const auto initial=shell.design.serialize();
    const int undoIndex=shell.designUndo.index();
    check(tool("design_edit",change)["isError"].toBool() && shell.design.serialize()==initial &&
          shell.designUndo.index()==undoIndex,"Explain refuses Design without an undo entry");
    check(setAssistConsent(shell,"ask",&why),"switch to Ask");
    auto *server=shell.automation->server();
    auto checkCommand=[&](const QString &name,QJsonObject request,const QString &command) {
        const auto start=shell.historyRecords.size();
        check(Mcp::callResultData(tool(name,request))["error"].toString().contains("Ask before each change") &&
              shell.historyRecords.size()==start,name+" refused without plan");
        const QJsonObject step{{"tool",name},{"text",command},{"args",request}};
        const auto proposal=Mcp::callResultData(tool("ui_plan_propose",{{"title",command},{"wait_s",0},{"steps",QJsonArray{step}}}));
        const auto id=proposal["plan_id"].toString();
        check(shell.chat && !id.isEmpty() && shell.chat->plans.decide(id,"approved"),name+" exact plan approved");
        request["plan_id"]=id;
        const auto question=Mcp::callResultData(tool(name,request));
        const auto ticket=question["question_id"].toString();
        check(question["needs_confirmation"].toBool() && !ticket.isEmpty() && shell.historyRecords.size()==start &&
              server && server->answerQuestion(ticket,{{"action","accept"},{"content",QJsonObject{{"approve",true}}}}),
              name+" waits for separate solve approval without spending plan");
        const auto result=tool(name,request);
        check(!result.isEmpty() && !result["isError"].toBool() && shell.historyRecords.size()==start+1 &&
              shell.historyRecords.last().command==command,name+" dispatches exact command once");
        const auto replay=tool(name,request);
        check(replay["isError"].toBool() && Mcp::callResultData(replay)["error"].toString().contains("no approved step") &&
              shell.historyRecords.size()==start+1,name+" refuses replay without dispatch");
    };
    check(actionUnavailable(),"Ask rejects unavailable action_run without dispatch");
    checkCommand("engine_command",args,"print 40");
    check(tool("design_edit",change)["isError"].toBool() && shell.design.serialize()==initial &&
          shell.designUndo.index()==undoIndex,"Ask refuses Design without plan or undo entry");
    auto proposed=Mcp::callResultData(tool("ui_plan_propose",{{"title","Set parameter"},{"wait_s",0},
        {"steps",QJsonArray{QJsonObject{{"tool","design_edit"},{"text","Set consent probe"},{"args",change}}}}}));
    const auto plan=proposed["plan_id"].toString();
    check(shell.chat && !plan.isEmpty() && shell.chat->plans.decide(plan,"approved"),"approve one attached Design operation");
    change["plan_id"]=plan;
    auto different=change;
    auto op=change["ops"].toArray().first().toObject();
    op["value"]="2"; different["ops"]=QJsonArray{op};
    check(tool("design_edit",different)["isError"].toBool() && shell.design.serialize()==initial,
          "Ask preserves numeric strings and rejects changed arguments");
    const auto accepted=tool("design_edit",change);
    check(!accepted.isEmpty() && !accepted["isError"].toBool() && shell.designUndo.index()==undoIndex+1 &&
          tool("design_edit",change)["isError"].toBool() && shell.designUndo.index()==undoIndex+1,
          "Ask permits exactly one invocation");
    if(shell.designUndo.index()>undoIndex) shell.designUndo.undo();
    check(shell.design.serialize()==initial,"Undo restores pre-approval document");
    check(setAssistConsent(shell,"edit",&why),"enable Edit for independent solve checks");
    auto result=tool("engine_command",args); const auto pending=Mcp::callResultData(result);
    const auto ticket=pending.value("question_id").toString();
    check(pending.value("needs_confirmation").toBool() && !ticket.isEmpty(),"ask-each-solve guards console with fallback question");
    check(server && server->answerQuestion(ticket,{{"action","accept"},{"content",QJsonObject{{"approve",true}}}}),"trusted GUI can approve exact pending request");
    result=tool("engine_command",args);
    check(!result.isEmpty() && !result.value("isError").toBool() && Mcp::callResultData(result).value("stdout_tail").toString().contains("40"),"approved request dispatches real engine command");
    bool history=false; for(const auto &row:shell.historyRecords) if(row.command=="print 40" && row.origin=="Agent (route-client)") history=true;
    check(history,"command History uses consented name rather than initialize metadata");
    result=tool("engine_command",args);
    check(Mcp::callResultData(result).value("needs_confirmation").toBool(),"approval consumed once");
    const auto oldTicket=Mcp::callResultData(result).value("question_id").toString();
    const auto before=shell.design; const int undo=shell.designUndo.index();
    const auto edit=tool("design_edit",{{"session","gui"},{"what","Agent route parameter"},{"ops",QJsonArray{QJsonObject{{"op","set_parameter"},{"name","route_parameter"},{"value","2"}}}}});
    check(!edit.value("isError").toBool() && shell.designUndo.index()==undo+1 && !shell.design.sameDocument(before),"asynchronous agent Design edit commits one normal Undo entry");
    check(server->answerQuestion(oldTicket,{{"action","accept"},{"content",QJsonObject{{"approve",true}}}}) &&
          Mcp::callResultData(tool("engine_command",args)).value("needs_confirmation").toBool(),"approval does not authorize a changed Design document");
    shell.designUndo.undo(); check(shell.design.sameDocument(before),"normal Design Undo restores agent edit");
    check(tool("session_close",{{"session","gui"}}).value("isError").toBool() && !engine.hasExited(),"agent cannot close user-owned GUI session");
    auto question=Mcp::callResultData(tool("ui_ask",{{"question","Choose a route result"},{"options",QJsonArray{"keep","discard"}}}));
    check(question.value("needs_confirmation").toBool() && server->pendingQuestions().size()>=1,"ui_ask remains available for future Agent dock");
    const auto questionId=question.value("question_id").toString();
    check(server->answerQuestion(questionId,{{"action","accept"},{"content",QJsonObject{{"answer","keep"}}}}) &&
          Mcp::callResultData(tool("ui_ask",{{"question_id",questionId}})).value("content").toObject().value("answer")=="keep","trusted fallback answer can be retrieved");
    check(setAssistConsent(shell,"explain",&why),"restore Explain");
    if(shell.property("verifyAgentDock").toBool()) {
        auto chip=shell.findChild<QToolButton *>("agentChip"); auto dock=shell.findChild<QDockWidget *>("agentDock");
        check(chip && dock,"production chip and dock exist");
        if(!chip || !dock) return 1;
        chip->click(); check(wait([&] { return dock->isVisible() && chip->toolTip().contains("route-client") &&
            chip->accessibleName().contains("route-client"); }),"chip opens dock and exposes the consented client");
        check(dock->findChild<QLabel *>("agentProject")->text().contains(project),"project line matches active project");
        check(dock->findChildren<QLabel *>(QRegularExpression("agentBudget.*")).size()==3,"three budget usage tiles");
        auto consentButton=[&](const char *name) { return dock->findChild<QToolButton *>(name); };
        check(wait([&] { return consentButton("agentConsentExplain") && consentButton("agentConsentExplain")->isChecked() && !consentButton("agentConsentEdit")->isChecked(); }),"dock Agent may control shows the stored level");
        if(auto ask=consentButton("agentConsentAsk")) ask->click();
        check(storedConsent()=="ask" && shell.property("assistConsent")=="ask" && consentButton("agentConsentAsk")->isChecked(),"dock Agent may control writes the same preference");
        auto pendingQuestion=Mcp::callResultData(tool("ui_ask",{{"question","Agent dock question"},{"options",QJsonArray{"keep","discard"}}}));
        const auto dockQuestion=pendingQuestion.value("question_id").toString();
        check(wait([&] { return dock->findChild<QWidget *>(dockQuestion)!=nullptr; }),"pending question creates production input");
        auto card=dock->findChild<QWidget *>(dockQuestion);
        auto answer=card?card->findChild<QComboBox *>("agentAnswer_answer"):nullptr;
        if(answer) answer->setCurrentText("discard");
        auto accept=card?card->findChild<QPushButton *>("agentQuestionAccept"):nullptr; if(accept) accept->click();
        const auto answered=Mcp::callResultData(tool("ui_ask",{{"question_id",pendingQuestion.value("question_id")}}));
        check(answered.value("content").toObject().value("answer")=="discard","dock Accept sends validated selected answer");
        auto pause=dock->findChild<QPushButton *>("agentPause"); pause->click();
        const int pausedId=id++;
        send(socket,{{"jsonrpc","2.0"},{"id",pausedId},{"method","tools/call"},{"params",QJsonObject{{"name","session_list"},{"arguments",QJsonObject{}}}}});
        QTest::qWait(300); check(!socket.canReadLine() && chip->toolTip().contains("paused") &&
            chip->accessibleName().contains("paused"),"Pause holds incoming call without blocking GUI");
        pause->click(); const auto resumed=receive(socket);
        check(resumed.value("id")==pausedId && resumed.value("result").toObject().contains("structuredContent"),"Resume releases queued call");
        check(wait([&] { return dock->findChild<QListWidget *>("agentCalls")->count()>0; }),"completed calls populate bounded log");
        auto &jobs=shell.automation->jobs();
        const auto job=jobs.start("agent-dock-stop","gui",[workspace](Mcp::JobHandle &h) {
            h.setCancelHandler([workspace] { workspace->cancel(); });
            workspace->submit("g 100000","Agent route",[&h](Mcp::CommandOutcome outcome) { h.finish({{"outcome",outcome.outcome}}); });
        });
        auto stop=dock->findChild<QPushButton *>("agentStop");
        check(wait([&] { return engine.busy() && stop->isEnabled(); }),"production dock observes active real-engine job");
        stop->click();
        check(wait([&] { return Mcp::jobTerminal(jobs.status(job)->state) && !workspace->busy(); }) && jobs.status(job)->state=="cancelled" && !engine.hasExited(),"Stop job cancels real worker at command boundary and preserves engine");
        dock->grab().save(directory+"/agent-dock.png");
        dock->findChild<QPushButton *>("agentRevoke")->click();
    } else {
        // An agent's load or quit asks the user about an unsaved surface.
        auto settle=[&](const QString &command) {
            const int row=shell.historyRecords.size();
            return shell.dispatch(command,"Automation route") &&
                wait([&] { return shell.historyRecords.value(row).outcome!="sent" && engine.ready && !engine.busy() && !workspace->busy(); }) &&
                shell.historyRecords.value(row).outcome=="ok";
        };
        const auto confirm=shell.confirmDiscard;
        check(settle("g 1"),"a user command leaves an unsaved surface");
        const auto kept=engine.stateGeneration;
        int asked=0; bool answered=false; Mcp::CommandOutcome refused;
        shell.confirmDiscard=[&](const QString &) { ++asked; return false; };
        workspace->submit("q",{},[&](Mcp::CommandOutcome r) { answered=true; refused=r; });
        check(asked==1 && answered && !refused.ok && refused.error.contains("kept the current model") &&
              engine.stateGeneration==kept && !workspace->busy(),"agent quit asks the user, and Cancel answers the agent and keeps the model");
        shell.confirmDiscard=[&](const QString &) { ++asked; shell.automation->revoke(); return true; };
        const int sent=shell.historyRecords.size();
        QPointer<Mcp::Workspace> closing(workspace);
        workspace->submit("q",{},[](Mcp::CommandOutcome) {});
        check(asked==2 && !closing && shell.historyRecords.size()==sent && engine.stateGeneration==kept,
              "access revoked while the question is open sends nothing");
        shell.confirmDiscard=confirm;
        QTest::qWait(100);
        const int row=shell.historyRecords.size();
        check(shell.dispatch("g 200","Automation route") && wait([&] { return shell.historyRecords.value(row).outcome!="sent"; }) &&
              shell.historyRecords.value(row).outcome=="ok","the user's next command is not cancelled by the closed session");
    }
    check(Mcp::discoverAgents(discovery).isEmpty() && !shell.automation->listening() && !engine.hasExited(),"revoke removes listener/token and keeps user engine");
    QTimer::singleShot(20,&shell,[&] {
        auto *dialog=shell.findChild<QDialog *>("automationPreferences"); if(!dialog) return;
        dialog->findChild<QCheckBox *>("automationAllowAttach")->setChecked(false);
        dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
    }); preferences->trigger();
    check(!shell.automation && !readAutomationPreferences(settings).allowAttach && !engine.hasExited(),"production preferences disable attachment and preserve user engine");
    return passed?0:1;
}

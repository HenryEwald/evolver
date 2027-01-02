#include "shell.h"
#include "commandhistory.h"
#include "engine.h"
#include "automation.h"
#include "automationpreferences.h"
#include <QComboBox>
#include "connectdialog.h"
#include "fluid/commanddialog.h"
#include "fluid/templates.h"
#include "mcp/discovery.h"
#include "mcp/toolregistry.h"
#include "mcp/jobs.h"
#include "mcp/sessions.h"
#include "mcp/headlessworkspace.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QImage>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSettings>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTextStream>
#include <QTimer>
#include <QtTest/QTest>
namespace {
class ScriptClient {
public:
    QProcess process;QFile script;QMap<int,QJsonObject> replies;int next=1;
    ScriptClient(const QString &file):script(file){script.open(QIODevice::WriteOnly);}
    ~ScriptClient(){process.closeWriteChannel();QElapsedTimer clock;clock.start();while(process.state()!=QProcess::NotRunning&&clock.elapsed()<3000)QTest::qWait(20);if(process.state()!=QProcess::NotRunning){process.kill();process.waitForFinished(1000);}}
    void start(const QStringList &args,const QProcessEnvironment &env){process.setProcessEnvironment(env);process.start(evolverMcpExecutable(),args);}
    int send(const QString &method,const QJsonObject &params){const int id=next++;const auto line=QJsonDocument(QJsonObject{{"jsonrpc","2.0"},{"id",id},{"method",method},{"params",params}}).toJson(QJsonDocument::Compact)+'\n';script.write(line);script.flush();process.write(line);return id;}
    void drain(){while(process.canReadLine()){const auto message=QJsonDocument::fromJson(process.readLine()).object();if(message["id"].isDouble())replies[message["id"].toInt()]=message;}}
    bool has(int id){drain();return replies.contains(id);}
    QJsonObject receive(int id,int timeout=90000){QElapsedTimer clock;clock.start();while(!has(id)&&clock.elapsed()<timeout&&process.state()!=QProcess::NotRunning)QTest::qWait(20);drain();return replies.take(id);}
    QJsonObject rpc(const QString &method,const QJsonObject &params){return receive(send(method,params)).value("result").toObject();}
    QJsonObject tool(const QString &name,const QJsonObject &args){return rpc("tools/call",{{"name",name},{"arguments",args}});}
    bool initialize(){return rpc("initialize",{{"protocolVersion","2025-11-25"},{"capabilities",QJsonObject{}},{"clientInfo",QJsonObject{{"name","scripted-initialize"},{"version","1"}}}}).contains("serverInfo");}
};
QByteArray bytes(const QString &file){QFile f(file);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();}
QString hash(const QByteArray &data){return QString::fromLatin1(QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex());}
}
int verifyAgentAttach(Shell &shell,Engine &engine,const QString &directory)
{
    QDir().mkpath(directory);QFile file(directory+"/checks.txt");if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;QTextStream log(&file);bool pass=true;
    auto check=[&](bool ok,const QString &text){log<<(ok?"PASS ":"FAIL ")<<text<<'\n';log.flush();pass&=ok;};
    auto wait=[&](auto predicate,int timeout=15000){QElapsedTimer clock;clock.start();while(!predicate()&&clock.elapsed()<timeout)QTest::qWait(20);return predicate();};
    check(QGuiApplication::platformName()=="windows"&&shell.viewport->isValid()&&!shell.viewport->renderer.toLower().contains("software"),"native hardware OpenGL");log<<"renderer "<<shell.viewport->renderer<<" DPR "<<shell.devicePixelRatioF()<<'\n';
    check(wait([&]{return engine.ready&&!engine.busy();}),"real user engine ready");
    const auto project=QDir(directory).absoluteFilePath("project"),local=QDir(directory).absoluteFilePath("local");QDir().mkpath(project);QDir().mkpath(local);
    // The repository root holds research/veal-2026. It was taken as the engine's
    // folder ../.., which is right for build-*/bin/ but points outside the
    // repository for bin/evolver-engine.exe (the runner default); Preferences
    // then refused the missing folder in a modal warning and the route hung.
    const auto source=[&]{for(const QString &start:{QFileInfo(engine.executablePath()).absolutePath(),QDir::currentPath()}){QDir d(start);do{if(QFileInfo(d.filePath("research/veal-2026")).isDir())return d.absolutePath();}while(d.cdUp());}return QDir::currentPath();}();
    const auto research=QDir(source).filePath("research/veal-2026");
    shell.setProperty("automationDiscoveryDirectory",local+"/SurfaceEvolver/agents");
    QString preferencesRefusal;QTimer preferences;preferences.setInterval(20);QObject::connect(&preferences,&QTimer::timeout,&shell,[&]{if(auto box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget())){preferencesRefusal=box->text();box->reject();if(auto dialog=shell.findChild<QDialog *>("automationPreferences"))dialog->reject();preferences.stop();return;}if(auto dialog=shell.findChild<QDialog *>("automationPreferences")){dialog->findChild<QCheckBox *>("automationAllowAttach")->setChecked(true);dialog->findChild<QPlainTextEdit *>("automationProjectFolders")->setPlainText(project+"\n"+research);dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();}});preferences.start();shell.showAutomationPreferences();preferences.stop();
    check(shell.automation&&shell.automation->listening(),"production Preferences enable isolated private listener"+(preferencesRefusal.isEmpty()?QString():": refused: "+preferencesRefusal));if(!shell.automation)return 1;
    auto env=QProcessEnvironment::systemEnvironment();env.insert("LOCALAPPDATA",local);
    QString choice="agentConsentDeny";QProcess *consenting=nullptr;bool labelled=true;int dialogs=0;QTimer consent;consent.setInterval(20);
    QObject::connect(&consent,&QTimer::timeout,&shell,[&]{auto dialog=shell.findChild<QDialog *>("agentConsent");if(!dialog||!dialog->isVisible())return;++dialogs;labelled&=consenting&&dialog->findChild<QLabel *>("agentConsentPid")->text()==QString::number(consenting->processId())&&dialog->findChild<QLabel *>("agentConsentClient")->text().startsWith("attach-route")&&dialog->x()<0;if(auto *level=dialog->findChild<QComboBox *>("agentConsentLevel")) level->setCurrentIndex(level->findData("edit"));
        dialog->findChild<QPushButton *>(choice)->click();});consent.start();
    ScriptClient denied(directory+"/denied.jsonl");consenting=&denied.process;const auto history=shell.historyRecords.size();const auto document=shell.design.serialize();
    denied.start({"--mode","attach","--attach",QString::number(QCoreApplication::applicationPid()),"--client","attach-route-denied"},env);denied.send("tools/call",{{"name","engine_command"},{"arguments",QJsonObject{{"session","gui"},{"command","print 999"}}}});
    check(wait([&]{return denied.process.state()==QProcess::NotRunning;})&&denied.process.exitCode()!=0&&shell.historyRecords.size()==history&&shell.design.serialize()==document,"Deny refuses scripted relay before any model command");
    const auto cube=project+"/cube.fe";
    check(QFile::copy(source+"/fe/cube.fe",cube) && shell.openModel(cube) &&
          wait([&]{return engine.ready&&!engine.busy();}),"desktop opens cube before the relay attaches");
    shell.selectWorkspace(Shell::Workspace::Evolve);
    const auto cubeCounts=engine.stateValues.value("counts").toObject();
    const auto cubeEnergy=engine.stateValues.value("total_energy").toString();
    log<<"loaded cube: revision "<<engine.stateRevision<<", energy "<<cubeEnergy<<", mesh "
       <<cubeCounts["vertices"].toString()<<'/'<<cubeCounts["edges"].toString()<<'/'<<cubeCounts["facets"].toString()<<'\n';
    check(cubeEnergy=="6" && cubeCounts["vertices"]=="14" && cubeCounts["edges"]=="36" &&
          cubeCounts["facets"]=="24" && shell.viewport->grabFramebuffer().save(directory+"/cube.png"),
          "the cube publishes its starting mesh and renders in the viewport");
    const auto beforeCount=shell.historyRecords.size();
    const auto beforeRevision=engine.stateRevision;
    bool countReadsBack=shell.runCount && shell.runCount->isVisible() && shell.runCount->isEnabled();
    if(countReadsBack) {
        for(int count:{3,10}) {
            shell.runCount->selectAll();
            QTest::keyClicks(shell.runCount,QString::number(count));
            QTest::keyClick(shell.runCount,Qt::Key_Return);
            countReadsBack &= shell.runCount->value()==count;
        }
    }
    check(countReadsBack && shell.historyRecords.size()==beforeCount && engine.stateRevision==beforeRevision,
          "Iterations reads back 3 and 10 without dispatching a command");
    auto *run=shell.findChild<QAction *>("runAction");
    if(run) run->trigger();
    check(run && wait([&]{return engine.ready&&!engine.busy();}),"desktop Run completes before the relay attaches");
    const auto evolvedEnergy=engine.stateValues.value("total_energy").toString();
    log<<"after Run: revision "<<engine.stateRevision<<", energy "<<evolvedEnergy<<'\n';
    check(engine.stateRevision>beforeRevision && engine.stateValues.value("counts").toObject()==cubeCounts &&
          evolvedEnergy.toDouble()>0 && evolvedEnergy.toDouble()<cubeEnergy.toDouble(),
          "ten iterations decrease positive energy and preserve cube mesh counts");
    choice="agentConsentSession";ScriptClient attached(directory+"/attached.jsonl");consenting=&attached.process;attached.start({"--mode","attach","--attach",QString::number(QCoreApplication::applicationPid()),"--client","attach-route"},env);
    check(attached.initialize()&&labelled&&dialogs==2,"actual stdio relay accepts named OS-PID consent and initializes");consent.stop();consenting=nullptr;
    if(!shell.automation->server())return 1;
    auto recent=[](ScriptClient &client,const QString &id,int last) {
        return client.tool("history_get",{{"session",id},{"last",last}})
                     .value("structuredContent").toObject().value("history");
    };
    auto matches=[](const QJsonValue &value,const QString &command,const QString &origin) {
        const auto row=value.toObject();
        return row["command"].toString()==command && row["origin"].toString()==origin &&
               row["outcome"]=="ok" && row["ok"].toBool();
    };
    const auto desktop=recent(attached,"gui",2).toArray();
    check(desktop.size()==2 && desktop[0].toObject()["command"].toString().startsWith("load ") &&
          desktop[0].toObject()["origin"]=="Open" && desktop[0].toObject()["outcome"]=="ok" &&
          matches(desktop[1],"go 10","Run"),"relay sees desktop Load and Run in order, with origin and outcome");
    check(desktop.size()==2 && recent(attached,"gui",1)==QJsonArray{desktop[1]} &&
          recent(attached,"gui",0)==QJsonArray{},"attached history honors last=1 and last=0");
    auto result=attached.tool("engine_command",{{"session","gui"},{"command","print 41"}});
    check(Mcp::callResultData(result)["capture"].toObject()["attribution"]=="best_effort","attached pipe attribution is explicit");
    check(!result["isError"].toBool()&&wait([&]{return !shell.historyRecords.isEmpty()&&shell.historyRecords.last().origin=="Agent (attach-route)" && shell.historyRecords.last().kind==CommandHistory::Kind::Agent && shell.historyRecords.last().boundary=="READY_MAIN";}),"stdio command uses shared History Agent origin");
    const auto afterAgent=recent(attached,"gui",2).toArray();
    check(desktop.size()==2 && afterAgent.size()==2 && afterAgent[0]==desktop[1] &&
          matches(afterAgent[1],"print 41","Agent (attach-route)"),"attached command occupies one history row");
    shell.viewport->navigationActions[0]->trigger();QTest::qWait(600);
    check(wait([&]{return engine.ready&&!engine.busy()&&!shell.viewport->navigation.animating();}),"production Front view settles before capture");
    const auto numericalCache=engine.stateValues;const auto numericalRevision=engine.stateRevision;
    const auto numericalHistory=shell.historyRecords.size();
    const auto numerical=attached.tool("state_get",{{"session","gui"},{"precision","full"}});
    check(!numerical["isError"].toBool()&&Mcp::callResultData(numerical)["detail_profile"]==QJsonValue("numerical"),"attached stdio state_get uses the explicit numerical query profile");
    check(engine.stateValues==numericalCache&&engine.stateRevision==numericalRevision&&shell.historyRecords.size()==numericalHistory,"numerical reply preserves ordinary GUI state cache, revision and History");
    check(!engine.stateValues.contains("detail_profile")&&engine.stateValues.contains("display")&&engine.stateValues.contains("symbols"),"ordinary GUI display and source metadata remain available after numerical read");
    const auto numericalEvents=engine.recordNumber;bool repeatedReads=true;
    for(int i=0;i<25;++i){const auto reply=attached.tool("state_get",{{"session","gui"},{"precision","full"}});repeatedReads&=!reply["isError"].toBool()&&Mcp::callResultData(reply)["detail_profile"]==QJsonValue("numerical");}
    check(repeatedReads&&engine.recordNumber==numericalEvents,"repeated numerical reads do not accumulate in ordinary GUI event retention");
    const auto captureHistory=shell.historyRecords.size();const auto captureDesign=shell.design.serialize();
    const auto captureRevision=engine.stateRevision;const auto captureGeneration=engine.stateGeneration;
    QJsonObject captureArgs{{"session","gui"},{"path",project+"/front.png"},{"saved_view","MCP front"},{"return_image",true}};
    result=attached.tool("viewport_capture",captureArgs);const auto captureMeta=Mcp::callResultData(result)["view"].toObject();
    QImage captured(project+"/front.png");const auto captureSidecar=QJsonDocument::fromJson(bytes(project+"/front.png.json")).object();
    bool imageBlock=false;for(auto v:result["content"].toArray())if(v.toObject()["type"]==QJsonValue("image"))imageBlock=true;
    check(!result["isError"].toBool()&&!captured.isNull()&&captured.width()<=1024&&captured.height()<=1024&&imageBlock,"actual attached MCP returns bounded native PNG and requested image block");
    check(captureSidecar["display_only"].toBool()&&captureMeta==captureSidecar&&captureSidecar["png_sha256"]==QJsonValue(hash(bytes(project+"/front.png"))),"capture sidecar matches response and PNG hash with display-only provenance");
    bool named=false;for(const auto &v:shell.viewport->presentation.views)if(v.name=="MCP front")named=true;
    check(named&&captureSidecar["matrix"].toArray().size()==shell.viewport->camera.view.size(),"capture saves actual named viewport matrix");
    const auto preserved=bytes(project+"/front.png");result=attached.tool("viewport_capture",captureArgs);
    check(result["isError"].toBool()&&Mcp::callResultData(result)["needs_confirmation"].toBool()&&bytes(project+"/front.png")==preserved,"capture refuses unapproved overwrite and preserves PNG");
    auto refused=captureArgs;refused["path"]=QDir(project).filePath("../outside.png");result=attached.tool("viewport_capture",refused);
    check(result["isError"].toBool()&&!QFile::exists(QDir(project).filePath("../outside.png")),"attached capture enforces output roots");
    check(engine.stateRevision==captureRevision&&engine.stateGeneration==captureGeneration&&shell.design.serialize()==captureDesign&&shell.historyRecords.size()==captureHistory,"display capture does not issue model commands or change engine/design state");
    shell.viewport->navigationActions[6]->trigger();QTest::qWait(600);
    check(wait([&]{return engine.ready&&!engine.busy()&&!shell.viewport->navigation.animating();}),"production Isometric view settles before capture");
    captureArgs["path"]=project+"/isometric.png";captureArgs["saved_view"]="MCP isometric";captureArgs["return_image"]=false;
    result=attached.tool("viewport_capture",captureArgs);
    check(!result["isError"].toBool()&&!QImage(project+"/isometric.png").isNull()&&result["content"].toArray().size()==3,"Isometric capture links files without an unsolicited image block");
    shell.startUntitledDesign();const auto before=shell.design.serialize();const int undo=shell.designUndo.index();
    result=attached.tool("design_edit",{{"session","gui"},{"what","Attach verification parameter"},{"ops",QJsonArray{QJsonObject{{"op","set_parameter"},{"name","attach_probe"},{"value","7"},{"runtime",false}}}}});
    check(!result["isError"].toBool()&&shell.designUndo.index()==undo+1,"stdio design edit creates one Undo entry");shell.designUndo.undo();check(shell.design.serialize()==before,"Undo restores exact Design bytes");
    auto dock=shell.findChild<QDockWidget *>("agentDock");if(dock){dock->show();dock->raise();}auto pause=dock?dock->findChild<QPushButton *>("agentPause"):nullptr;if(pause)pause->click();const int queued=attached.send("tools/call",{{"name","session_list"},{"arguments",QJsonObject{}}});QTest::qWait(300);check(pause&&!attached.has(queued),"production Pause queues an actual stdio tool call");if(pause)pause->click();check(attached.receive(queued)["result"].toObject().contains("structuredContent"),"Resume releases the queued stdio call");
    if(pause && dock) {
        pause->click();
        const auto historySize=shell.historyRecords.size();
        const int calls=shell.automation?shell.automation->log().activeCalls:0;
        const int delayed=attached.send("tools/call",{{"name","engine_command"},
            {"arguments",QJsonObject{{"session","gui"},{"command","print 9876"}}}});
        auto *cancel=dock->findChild<QPushButton *>("agentStop");
        // Stop may already be enabled; wait until the relayed call is held here.
        const bool ready=wait([&]{return shell.automation && shell.automation->log().activeCalls>calls && cancel && cancel->isEnabled();});
        if(ready) cancel->click();
        const auto stopped=attached.receive(delayed,3000);
        pause->click();
        QTest::qWait(100);
        log<<"queued stop ready "<<ready<<" reply "<<QJsonDocument(stopped).toJson(QJsonDocument::Compact).left(400).constData()
           <<" history "<<historySize<<"->"<<shell.historyRecords.size()<<'\n';
        check(ready && stopped["result"].toObject()["isError"].toBool() && shell.historyRecords.size()==historySize,
              "Stop cancels a queued change before Resume without dispatch");
    }
    shell.runDesignAction("design.create_0");check(shell.commandDialog!=nullptr,"production command dialog opens");
    if(shell.commandDialog){
        const auto revision=engine.stateRevision;
        QElapsedTimer quick;quick.start();const auto snapshot=attached.tool("state_get",{{"session","gui"},{"fields",QJsonArray{"energy","counts"}}});const auto recentRead=attached.tool("history_get",{{"session","gui"},{"last",1}});const auto detail=attached.tool("state_get",{{"session","gui"}});const auto detailData=Mcp::callResultData(detail);
        const auto cancel=attached.tool("engine_cancel",{{"session","gui"}});
        log<<"dialog state, history, detail and cancel elapsed ms "<<quick.elapsed()<<'\n';
        for(const auto &reply:{snapshot,recentRead,detail})
            if(reply["isError"].toBool()) log<<"dialog read error "<<QJsonDocument(Mcp::callResultData(reply)).toJson(QJsonDocument::Compact).left(300).constData()<<'\n';
        check(!cancel.isEmpty() && !cancel["isError"].toBool() && revision==engine.stateRevision,
              "cancel remains available without advancing the engine");
        check(quick.elapsed()<2000&&!snapshot["isError"].toBool()&&!recentRead["isError"].toBool()&&(!detail["isError"].toBool()||(detailData["error"]=="busy"&&detailData["reason"].toString().contains("dialog"))),"engine reads answer or return busy within 2 s while a Design command dialog is open");}
    if(shell.commandDialog){QElapsedTimer busy;busy.start();const auto refusal=attached.tool("engine_command",{{"session","gui"},{"command","print 42"}});check(busy.elapsed()>=29000&&refusal["isError"].toBool()&&Mcp::callResultData(refusal)["error"].toString().contains("busy"),"stdio call waits for command dialog then returns busy");shell.commandDialog->reject();QTest::qWait(100);
        const auto read=attached.tool("state_get",{{"session","gui"}});
        check(!read.isEmpty() && !read["isError"].toBool(),"state reads resume after dialog close");
    }
    ScriptClient headless(directory+"/headless.jsonl");headless.start({"--mode","headless","--engine",engine.executablePath(),"--project",project,"--root",research},env);check(headless.initialize(),"independent headless MCP process initializes");const auto opened=headless.tool("session_open",{{"model",cube}});const auto headlessId=Mcp::callResultData(opened)["session"].toString();check(!headlessId.isEmpty(),"budget-counted headless session opens");
    check(recent(headless,headlessId,5)==QJsonArray{},"headless open starts with empty MCP history");
    const auto printed=headless.tool("engine_command",{{"session",headlessId},{"command","print 42"}});
    const auto headlessRows=recent(headless,headlessId,5).toArray();
    const auto pipeEvidence=[](const QJsonObject &reply) {
        const auto c=Mcp::callResultData(reply)["capture"].toObject();
        return c["completed"].toBool() && c["attribution"]=="best_effort" &&
            c["execution"].toString().toULongLong()>0;
    };
    check(pipeEvidence(printed),"headless command reports best-effort pipe evidence");
    const auto headlessRow=headlessRows.isEmpty()?QJsonObject{}:headlessRows[0].toObject();
    check(printed.contains("structuredContent") && !printed["isError"].toBool() && headlessRows.size()==1 &&
          headlessRow["command"]=="print 42" && headlessRow["outcome"]=="ok" && headlessRow["ok"].toBool() &&
          headlessRow["origin"].toString().startsWith("Agent (") &&
          recent(headless,headlessId,0)==QJsonArray{},"headless keeps its command history and last limit");
    // D-267: saturate the session prefix through each real Workspace.
    auto lateEvidence=[&](ScriptClient &client,const QString &session) {
        auto command=[&](const QString &text) {
            const auto reply=client.tool("engine_command",{{"session",session},{"command",text}});
            const auto result=Mcp::callResultData(reply);
            log<<session<<" "<<text.left(20)<<" "<<result["outcome"].toString()<<" "
               <<result["error"].toString()<<" "<<QJsonDocument(result["capture"].toObject()).toJson(QJsonDocument::Compact).constData()<<'\n';
            return reply;
        };
        const auto flood=command("for (inx := 1; inx <= 2200; inx += 1) errprintf \"" +
                                 QString(1024,'x')+"\\n\"");
        const auto data=Mcp::callResultData(flood);
        const auto capture=data["capture"].toObject();
        const auto tail=data["stderr_tail"].toString();
        check(pipeEvidence(flood) && data["ok"].toBool() &&
              capture["stderr_bytes"].toString().toULongLong()>2*1024*1024 &&
              capture["stderr_truncated"].toBool() && !tail.isEmpty() &&
              tail.size()<=65536 && tail.count('\n')<40,
              session+" clips a multi-MiB command and reports the loss");
        QString previous=QString(128,'x');
        for(const QString &marker:{QString("late-first"),QString("late-second")}) {
            const auto reply=command("errprintf \""+marker+"\\n\"");
            const auto result=Mcp::callResultData(reply);
            const auto text=result["stderr_tail"].toString();
            check(pipeEvidence(reply) && result["ok"].toBool() && text.contains(marker) &&
                  !text.contains(previous) && !result["capture"].toObject()["stderr_truncated"].toBool(),
                  session+" retains "+marker+" without previous stderr");
            previous=marker;
        }
    };
    lateEvidence(headless,headlessId);
    lateEvidence(attached,"gui");
    check(engine.stderrDropped>0 && !engine.stderrBytes.contains("late-second"),
          "attached markers arrive beyond the retained raw prefix");
    QStringList cases;for(const auto &t:Fluid::templateLibrary())cases<<"template:"+QFileInfo(t.resource).completeBaseName();for(const auto &name:QDir(research+"/designs").entryList({"*.fe"},QDir::Files))cases<<"design:"+name;
    check(Fluid::templateLibrary().size()==17,"equivalence covers all 17 templates");QJsonArray comparisons;int matched=0;
    // Review R1 step 5: the comparison must cover exactly these designs and
    // the 17 templates, once each; a missing design is named, not skipped.
    static const QStringList expectedDesigns={"capsule-R4.5-asymmetric-horizontal-vanes.fe","capsule-R4.5-full-vanes.fe",
        "capsule-R4.5-simple-vanes.fe","capsule-R4.5.fe","sphere-R0.1.fe","sphere-R4.5.fe","sphere-R9.fe"};
    auto caseGaps=[&](const QStringList &observed) {
        QStringList gaps;
        for(const auto &d:expectedDesigns) if(observed.count("design:"+d)!=1) gaps<<"design:"+d+(observed.contains("design:"+d)?" repeated":" missing");
        for(const auto &c:observed) if(c.startsWith("design:")&&!expectedDesigns.contains(c.mid(7))) gaps<<c+" unexpected";
        if(observed.filter(QRegularExpression("^template:")).size()!=17) gaps<<QString("%1 templates").arg(observed.filter(QRegularExpression("^template:")).size());
        return gaps;
    };
    check(caseGaps(cases).isEmpty(),"equivalence cases are exactly the 7 research designs and 17 templates "+caseGaps(cases).join(", "));
    {
        QStringList withoutOne=cases; withoutOne.removeAll("design:sphere-R9.fe");
        check(caseGaps(withoutOne)==QStringList{"design:sphere-R9.fe missing"},"a missing research design is named: "+caseGaps(withoutOne).join(", "));
    }
    for(const auto &name:cases){const bool isTemplate=name.startsWith("template:");const auto stem=name.section(':',1);const auto folder=project+"/paired/"+QFileInfo(stem).completeBaseName();QDir().mkpath(folder);
        result=attached.tool(isTemplate?"design_new":"design_open",isTemplate?QJsonObject{{"session","gui"},{"template",stem}}:QJsonObject{{"session","gui"},{"path",research+"/designs/"+stem}});
        auto passed=[&](const char *step){if(result["isError"].toBool())log<<name<<' '<<step<<" error "<<QJsonDocument(Mcp::callResultData(result)).toJson(QJsonDocument::Compact).left(300).constData()<<'\n';return !result["isError"].toBool();};
        const auto input=folder+"/input.fe";bool ok=passed("open");result=attached.tool("design_save",{{"session","gui"},{"path",input}});ok&=passed("attached save");
        result=headless.tool("design_open",{{"session",headlessId},{"path",input}});ok&=passed("headless open");
        result=attached.tool("design_generate",{{"session","gui"},{"path",folder+"/attached.fe"}});ok&=passed("attached generate");result=headless.tool("design_generate",{{"session",headlessId},{"path",folder+"/headless.fe"}});ok&=passed("headless generate");
        const auto a=bytes(folder+"/attached.fe"),b=bytes(folder+"/headless.fe");const bool equal=ok&&!a.isEmpty()&&a==b;matched+=equal;check(equal,"exact generated bytes "+name);int offset=0;while(offset<a.size()&&offset<b.size()&&a[offset]==b[offset])++offset;
        comparisons.append(QJsonObject{{"case",name},{"equal",equal},{"same_input_header",a.split('\n').value(0)==b.split('\n').value(0)},{"attached_sha256",hash(a)},{"headless_sha256",hash(b)},{"first_difference",offset},{"tool_ok",ok}});
    }
    {QFile evidence(directory+"/equivalence.json");if(evidence.open(QIODevice::WriteOnly))evidence.write(QJsonDocument(comparisons).toJson());}log<<"exact matched "<<matched<<'/'<<cases.size()<<'\n';log.flush();
    {
        // Review R1 step 5: read the written evidence back; every expected
        // case appears once with equal hashes.
        QFile written(directory+"/equivalence.json");QStringList ids;int equalRows=0;
        if(written.open(QIODevice::ReadOnly))for(const auto &v:QJsonDocument::fromJson(written.readAll()).array()){const auto o=v.toObject();ids<<o["case"].toString();
            equalRows+=o["equal"].toBool()&&o["attached_sha256"].toString()==o["headless_sha256"].toString()&&!o["attached_sha256"].toString().isEmpty();}
        check(caseGaps(ids).isEmpty()&&ids.size()==24&&equalRows==24,QString("equivalence.json holds each of the 24 cases once with equal hashes (%1 rows, %2 equal) %3").arg(ids.size()).arg(equalRows).arg(caseGaps(ids).join(", ")));
    }
    headless.tool("session_close",{{"session",headlessId}});
    {
        // N5 (FIX-090): solve, verify with replay_cli, then solve again. The cache hit must
        // carry the later pass and CLI identity while its frozen solve result stays unchanged.
        result=attached.tool("design_edit",{{"session","gui"},{"what","Short replay verification schedule"},{"ops",QJsonArray{QJsonObject{{"op","set_study"},{"refinements",0},{"iterations",5}}}}});
        result=attached.tool("design_apply",{{"session","gui"}});check(!result["isError"].toBool(),"FIX-090 short schedule applies");
        auto finished=[&](const QJsonObject &reply,int timeout)->QJsonObject {
            const auto data=Mcp::callResultData(reply);const auto id=data["id"].toString();
            if(id.isEmpty()||!shell.automation->jobs().status(id))return data;
            wait([&]{const auto s=shell.automation->jobs().status(id);return s&&Mcp::jobTerminal(s->state);},timeout);
            const auto s=shell.automation->jobs().status(id);if(!s)return {};auto r=s->result;r["job_state"]=s->state;return r;
        };
        const auto first=finished(attached.tool("design_solve",{{"session","gui"},{"schedule","fluid_solve"}}),180000);
        const auto runId=first["run_id"].toString();log<<"FIX-090 first solve "<<QJsonDocument(first).toJson(QJsonDocument::Compact).left(600)<<'\n';
        check(!runId.isEmpty()&&first["cached"]==QJsonValue(false)&&first["replay"]=="not_run","FIX-090 first solve records a run with replay not_run");
        const auto replay=finished(attached.tool("replay_cli",{{"run",runId}}),180000);log<<"FIX-090 replay "<<QJsonDocument(replay).toJson(QJsonDocument::Compact)<<'\n';
        check(replay["replay"]=="pass","FIX-090 replay_cli passes on the recorded run");
        const auto again=finished(attached.tool("design_solve",{{"session","gui"},{"schedule","fluid_solve"}}),180000);log<<"FIX-090 cached solve "<<QJsonDocument(again).toJson(QJsonDocument::Compact).left(600)<<'\n';
        check(again["cached"]==QJsonValue(true)&&again["run_id"]==QJsonValue(runId)&&again["replay"]=="pass"&&!again["replay_cli_sha256"].toString().isEmpty()&&!again.contains("replay_conflict"),"FIX-090 cache hit returns the latest replay verdict and CLI identity");
        check(again["engine_energy"]==first["engine_energy"]&&again["converged"]==first["converged"],"FIX-090 cache hit keeps the frozen solve energy and convergence");
    }
    // Use a real private solve, with a deliberately long schedule so Stop is exercised.
    result=attached.tool("design_edit",{{"session","gui"},{"what","Long cancellation verification schedule"},{"ops",QJsonArray{QJsonObject{{"op","set_study"},{"refinements",1},{"iterations",1000000},{"tolerance","1e-30"}}}}});
    result=attached.tool("design_apply",{{"session","gui"}});check(!result["isError"].toBool(),"attached design Apply validates and loads through shared dispatcher");
    result=attached.tool("design_solve",{{"session","gui"},{"schedule","fluid_solve"}});const auto job=Mcp::callResultData(result)["id"].toString();
    auto stop=dock?dock->findChild<QPushButton *>("agentStop"):nullptr;qint64 workerPid=0;
    const bool running=wait([&]{
        for(const auto &entry:shell.automation->sessions().listJson()) {
            auto worker=dynamic_cast<Mcp::HeadlessWorkspace *>(shell.automation->sessions().find(entry.toObject()["session"].toString()));
            if(worker&&worker->appliedStudy&&worker->busy()&&Mcp::agentProcessAlive(worker->processId()))workerPid=worker->processId();
        }
        const auto status=shell.automation->jobs().status(job);return workerPid>0&&status&&!Mcp::jobTerminal(status->state)&&stop&&stop->isEnabled();
    });check(!job.isEmpty()&&running,"stdio design_solve executes in a live private worker before Agent Stop");log<<"solve worker PID "<<workerPid<<'\n';
    if(stop&&running)stop->click();
    check(wait([&]{const auto status=shell.automation->jobs().status(job);return status&&Mcp::jobTerminal(status->state);})&&shell.automation->jobs().status(job)->state=="cancelled","Agent Stop cancels the actual stdio solve");
    check(workerPid>0&&wait([&]{return !Mcp::agentProcessAlive(workerPid);}),"Stop removes the owned solve worker process");
    shell.grab().save(directory+"/window.png");if(dock)dock->grab().save(directory+"/agent.png");
    const auto oldSession=shell.engineSession;
    shell.restartRequested(); // The original Engine reference expires here.
    const bool ended=wait([&]{return attached.process.state()==QProcess::NotRunning;});
    const auto message=attached.process.readAllStandardError();
    check(ended && attached.process.exitStatus()==QProcess::NormalExit && attached.process.exitCode()==2 &&
          message.contains("engine was replaced") && message.contains("Attach again"),
          "restart ends relay with cause and recovery on stderr");
    const bool ready=wait([&]{return shell.engineSession!=oldSession && shell.engine &&
        shell.engine->ready && shell.automation && shell.automation->listening();});
    check(ready,"replacement engine and Automation listener ready");
    if(!ready)return 1;
    ScriptClient fresh(directory+"/reattached.jsonl");
    consenting=&fresh.process;
    consent.start();
    // Session consent is keyed by name. A new name would also prompt if
    // the old engine's grant had incorrectly survived replacement.
    fresh.start({"--mode","attach","--attach",QString::number(QCoreApplication::applicationPid()),"--client","attach-route"},env);
    const bool initialized=fresh.initialize();
    consent.stop();
    consenting=nullptr;
    check(initialized && labelled && dialogs==3,"same named client needs fresh consent after restart");
    const auto afterRestart=fresh.tool("engine_command",{{"session","gui"},{"command","print 73"}});
    check(pipeEvidence(afterRestart) && Mcp::callResultData(afterRestart)["ok"].toBool() &&
          Mcp::callResultData(afterRestart)["stdout_tail"].toString().contains("73"),
          "fresh relay completes a command on the replacement engine");
    shell.automation->revoke();
    check(wait([&]{return fresh.process.state()==QProcess::NotRunning;})&&!shell.engine->hasExited()&&Mcp::discoverAgents(local+"/SurfaceEvolver/agents").isEmpty(),"Revoke disconnects actual relay and preserves user engine");
    log<<"RESULT "<<(pass?"PASS":"FAIL")<<'\n';return pass?0:1;
}

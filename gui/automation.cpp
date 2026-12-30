#include "automation.h"
#include "appsettings.h"
#include "automationhost.h"
#include "assist/assisthostimpl.h"
#include "assist/chatpanel.h"
#include "assist/chatqueue.h"
#include "assist/fixledger.h"
#include "assist/sessionsummary.h"
#include "mcp/assisthost.h"
#include "agentdock.h"
#include "consentdialog.h"
#include "crashguard.h"
#include "shellworkspace.h"
#include "shell.h"
#include "engine.h"
#include "install.h"
#include "ide/editorworkspace.h"
#include "mcp/hosttools.h"
#include "mcp/jobs.h"
#include "mcp/sessions.h"
#include "mcp/tools_issues.h"
#include "mcp/schema.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSettings>
#include <QTimer>
#include <QDirIterator>
#include <QUuid>

struct AutomationRuntime::State {
    Shell &shell; AutomationPreferences preferences;
    std::unique_ptr<Mcp::AssistHost> assist;   // D-258 Task 12; outlives the tool handlers
    Mcp::Policy policy;
    Mcp::ToolRegistry tools; Mcp::ResourceRegistry resources; Mcp::PromptRegistry prompts;
    Mcp::EnginePool pool; Mcp::SessionManager sessions; Mcp::JobManager jobs;
    AutomationHost host;
    std::unique_ptr<ShellWorkspace> workspace;
    QPointer<Mcp::McpServer> server;
    QSet<QString> remembered,approved;
    QMap<QString,QString> tickets;
    AgentLog log;
    int queued=0;
    QTimer meter;
    std::unique_ptr<QDirIterator> disk;
    qint64 diskBytes=0;
    State(Shell &s,const AutomationPreferences &p):shell(s),preferences(p),
        pool(s.engine?s.engine->executablePath():QString(),p.projectFolders.value(0),policy),
        sessions(pool,policy,p.projectFolders.value(0)),host(tools,resources,prompts) {
        policy.budget=p.budget; policy.sandbox=true;
        for(int i=0;i<p.projectFolders.size();++i) policy.addRoot(p.projectFolders[i],i==0);
        const auto sourceDoc=Install::sourceDocumentationDirectory();
        const QDir repo(sourceDoc.isEmpty()?QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../../.."):
                        QFileInfo(sourceDoc).absolutePath());
        const QDir root(Install::root().isEmpty()?repo.path():Install::root());
        for(const auto &path:{root.filePath("fe"),root.filePath("doc"),root.filePath("gui/fluid/templates")})
            if(QFileInfo(path).isDir()) policy.addRoot(path,false);
        jobs.hourBudget=p.budget.jobHours;
        sessions.setProperty("mcpInteractiveHost",true);
        const QDir profile(s.property("testProfile").toString());
        if (s.property("testProfile").isValid()) {
            sessions.setProperty("testProfile", profile.absolutePath());
            sessions.setProperty("fixLedgerPath", p.fixLedger);
            sessions.setProperty("masterFixLedgerPath",defaultFixLedgerPath());
        }
        const auto cli=QDir(QFileInfo(s.engine?s.engine->executablePath():QString()).absolutePath()).filePath("evolver.exe");
        // D-258 Task 12: the attached GUI also serves the assist toolset.
        assist=Assist::makeAssistHost(s);
        tools.setEnabledToolsets({"core","design","jobs","research","physics","assist"});
        Mcp::registerHostTools(tools,resources,sessions,pool,jobs,cli,root.filePath("doc"),assist.get());
        Mcp::registerPrompts(prompts);
    }
    QString identity(const QString &tool,const QJsonObject &args) const {
        auto *w=sessions.find(args.value("session").toString("gui"));
        QString id=sessions.project;
        if(tool=="ui_act" && shell.editorWorkspace && args.value("target").toString().startsWith("editor.")) {
            auto *editor=shell.editorWorkspace;
            id+="/"+editor->pathAt(editor->currentIndex())+"/"+QString::number(quintptr(editor->currentEditor()));
        }
        if(w) {
            id+="/"+QString::number(quintptr(w))+"/"+QString::number(w->generation());
            if(const auto d=w->design()) id+="/"+d->id;
        }
        return id;
    }
    QString key(const QString &tool,const QJsonObject &args) const {
        auto *w=sessions.find(args.value("session").toString("gui"));
        QJsonObject value{{"tool",tool},{"args",args},{"target",identity(tool,args)}};
        if(shell.chat) value["policy"]=QString::number(shell.chat->plans.gate.generation());
        if(w) { value["generation"]=QString::number(w->generation()); value["revision"]=QString::number(w->revision());
            if(const auto d=w->design()) value["design"]=d->sha256Hex(); }
        return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(value).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex());
    }
};
AutomationRuntime::AutomationRuntime(Shell &s,const AutomationPreferences &p):QObject(&s),state(new State(s,p)) {}
AutomationRuntime::~AutomationRuntime() { revoke(); }
bool AutomationRuntime::listening() const { return state->host.listening(); }
QString AutomationRuntime::client() const { return state->host.client(); }
Mcp::SessionManager &AutomationRuntime::sessions() { return state->sessions; }
Mcp::JobManager &AutomationRuntime::jobs() { return state->jobs; }
Mcp::McpServer *AutomationRuntime::server() const { return state->server; }
void AutomationRuntime::revoke()
{
    auto &s=*state;
    if(s.shell.chat) {
        s.shell.chat->plans.endChat();
        if(s.shell.chat->sessionEnded) s.shell.chat->sessionEnded();
        s.shell.chat->plans.gate.identity={};
        s.shell.chat->plans.gate.prepare={};
    }
    s.log.client.clear(); s.log.paused=false; s.log.activeCalls=0; s.log.questions={};
    s.workspace.reset(); s.server=nullptr; s.host.stop();
    s.jobs.cancelAll();
    for(const auto &entry:s.sessions.listJson()) s.sessions.close(entry.toObject().value("session").toString());
    s.remembered.clear(); s.approved.clear(); s.tickets.clear();
}
bool AutomationRuntime::start(QString *error)
{
    auto &s=*state;
    if(!s.preferences.validate(error)) return false;
    s.host.clientChanged=[this](const QString &name) {
        state->log.client=name; state->log.paused=false;
        if(!name.isEmpty()) return;
        state->log.activeCalls=0; state->log.questions={};
        auto &s=*state;
        if(s.shell.chat) {
            s.shell.chat->plans.endChat();
            if(s.shell.chat->sessionEnded) s.shell.chat->sessionEnded();
        }
        s.workspace.reset(); s.server=nullptr;
        s.shell.setProperty("testLedgerPath",QVariant());
        s.shell.setProperty("testLedgerSession",QVariant());
        s.jobs.cancelAll(); s.approved.clear(); s.tickets.clear();
        for(const auto &entry:s.sessions.listJson()) s.sessions.close(entry.toObject().value("session").toString());
    };
    s.host.serverCreated=[this](Mcp::McpServer &server) {
        auto &s=*state; s.server=&server; s.queued=0;
        const bool testing=s.sessions.property("testProfile").isValid();
        s.workspace.reset(new ShellWorkspace(s.shell,s.sessions,server,s.host.client()));
        if(testing) {
            const QDir profile(s.sessions.property("testProfile").toString());
            const auto id=QUuid::createUuid().toString(QUuid::Id128);
            const QString ledger=profile.filePath("ledger/"+id+".md");
            s.sessions.setProperty("fixLedgerPath",ledger);
            s.shell.setProperty("testLedgerPath",ledger);
            s.shell.setProperty("testLedgerSession",Mcp::issueSession(s.sessions));
            if(s.shell.chat) s.shell.chat->ledgerMark=Assist::markLedger(FixLedger(ledger));
            server.setProperty("instructionsSuffix", QString(
                "\nTest mode: run one workflow card per session. Record defects with issue_record and reproduction steps, "
                "never fix them, then call session_summary. Read evolver://guide/testing.") +
                (s.shell.property("testUnattended").toBool()
                    ? "\nUnattended test input: use input real with the GUI's own widgets and Qt file dialogs."
                    : ""));
        }
        // D-258 Task 13: a hint for clients that listen; chat_wait stays the source of truth.
        if(auto *chat=s.assist->chat()) chat->notifyAgent=[target=QPointer<Mcp::McpServer>(&server)](const Assist::ChatMessage &m,int unread) {
            if(target) target->notify("notifications/evolver/chat",{{"id",m.id},{"unread",unread}});
        };
        if(s.shell.chat) {
            auto &book=s.shell.chat->plans;
            book.endChat();
            book.gate.setTestMode(testing);
            book.gate.prepare=[this](Assist::PlanStep &step,QString *why) {
                const auto *spec=state->tools.find(step.tool);
                auto &args=step.args;
                if(!spec || !Mcp::protectedCall(step.tool,args) || args.contains("plan_id")) {
                    *why="Propose a changing tool with its complete arguments, without plan_id";
                    return false;
                }
                if(!Mcp::validateArgs(spec->inputSchema,args,why)) return false;
                const auto properties=spec->inputSchema.value("properties").toObject();
                if(properties.contains("overwrite") && !args.contains("overwrite")) args["overwrite"]=false;
                if(step.tool=="engine_command" && !args.contains("timeout_s")) args["timeout_s"]=20;
                if(step.tool=="ui_act") {
                    if(!args.contains("input")) args["input"]="synthetic";
                    if(args.value("action")!="dismiss" && args.value("target").toString().trimmed().isEmpty() &&
                       args.value("object_path").toString().isEmpty()) { *why="A control target is required"; return false; }
                }
                for(const auto field:{"path","to_file","model","project"})
                    if(args.value(field).isString())
                        args[field]=state->policy.resolve(args.value(field).toString(),state->sessions.project);
                return true;
            };
            book.gate.identity=[this](const QString &tool,const QJsonObject &args) {
                return state->identity(tool,args);
            };
        }
        const auto previous=server.beforeTool;
        server.beforeTool=[this,previous](const QString &tool,const QJsonObject &args,Mcp::ToolContext ctx,std::function<void(QString)> next) {
            auto &s=*state;
            if(Mcp::protectedCall(tool,args) && !ctx.admission->current && s.shell.chat) {
                auto &gate=s.shell.chat->plans.gate;
                const auto epoch=gate.generation();
                const auto key=s.key(tool,args);
                const auto target=s.identity(tool,args);
                const auto level=assistConsent(s.shell);
                ctx.admission->current=[self=QPointer<AutomationRuntime>(this),server=s.server,epoch,key,target,level,tool,args] {
                    if(!self || !server) return false;
                    auto &s=*self->state;
                    return s.server==server && s.shell.chat && s.shell.chat->plans.gate.generation()==epoch &&
                        assistConsent(s.shell)==level && s.identity(tool,args)==target && s.key(tool,args)==key;
                };
            }
            if(!s.log.paused || tool=="job_cancel" || tool=="engine_cancel") { previous(tool,args,ctx,next); return; }
            if(s.queued>=32) { next("Paused call queue is full"); return; }
            ++s.queued;
            auto *timer=new QTimer(s.server); timer->setInterval(20);
            connect(timer,&QTimer::timeout,this,[this,timer,previous,tool,args,ctx,next] {
                const bool stale=ctx.admission->current && !ctx.admission->current();
                if(state->log.paused && !ctx.cancelled() && !stale) return;
                timer->stop(); timer->deleteLater(); --state->queued;
                if(ctx.cancelled() || stale) next("Cancelled"); else previous(tool,args,ctx,next);
            }); timer->start();
        };
        connect(&server,&Mcp::McpServer::callStarted,this,[this] { ++state->log.activeCalls; });
        connect(&server,&Mcp::McpServer::callObserved,this,[this](const QString &tool,const QJsonObject &args,const QString &outcome,qint64 ms) {
            state->log.activeCalls=qMax(0,state->log.activeCalls-1); state->log.append(tool,args,outcome,ms);
            auto &shell=state->shell;
            if (auto *guard=static_cast<McpCrashGuard *>(shell.findChild<QObject *>("mcpCrashGuard",Qt::FindDirectChildrenOnly))) {
                guard->observe(tool,args,outcome);
                if (tool=="ui_snapshot" && shell.property("verifyCrashCapture").toBool()) {
                    shell.setProperty("verifyCrashCapture",false);
                    QTimer::singleShot(200,guard,&McpCrashGuard::verifyCrash);
                }
                if (tool=="ui_snapshot" && shell.property("verifyHangCapture").toBool()) {
                    shell.setProperty("verifyHangCapture",false);
                    QTimer::singleShot(0,guard,&McpCrashGuard::verifyHang);
                }
            }
            if(tool=="session_close" && outcome=="done") Assist::postAutomaticSummary(state->shell,"session_close");   // D-258 Task 16
        });
        connect(&server,&Mcp::McpServer::questionAnswered,this,[this](const QString &id,const QJsonObject &answer) {
            auto &s=*state; const auto key=s.tickets.take(id);
            if(!key.isEmpty() && answer.value("action")=="accept" && answer.value("content").toObject().value("approve").toBool()) s.approved.insert(key);
        });
        server.authorizeTool=[this](const QString &tool,const QJsonObject &args,Mcp::ToolContext ctx,Mcp::ToolReply reply,std::function<void()> run) {
            auto &s=*state;
            auto refuse=[reply](const QString &why) { reply({{{"error",why}},why,{},true}); };
            if(tool=="session_close" && args.value("session")=="gui") { refuse("The GUI session belongs to the user; disconnect the relay instead"); return; }
            if(s.sessions.property("testProfile").isValid()) {
                if(ctx.admission->current && !ctx.admission->current()) { refuse("Test target changed"); return; }
                run(); return;
            }
            if(Mcp::protectedCall(tool,args)) {
                const auto admission=ctx.admission;
                if(!admission->current || !admission->current()) { refuse("Attachment, policy or target changed"); return; }
                if(admission->reserved) { run(); return; } // same call, explicitly confirmed overwrite
                const auto id=args.value("plan_id").toString();
                const auto decision=s.shell.chat->plans.gate.check(tool,args,id,false);
                if(!decision.allowed) { refuse(decision.reason); return; }
                run=[this,invoke=run,admission,ctx,tool,args,id,refuse] {
                    if(ctx.cancelled() || !admission->current() || state->log.paused || admission->reserved) {
                        refuse("Cancelled, paused or workspace changed"); return;
                    }
                    const auto decision=state->shell.chat->plans.gate.check(tool,args,id);
                    if(!decision.allowed) { refuse(decision.reason); return; }
                    admission->reserved=true;
                    // A new pause after admission must also stop delayed commits.
                    admission->current=[self=QPointer<AutomationRuntime>(this),valid=admission->current] {
                        return self && !self->state->log.paused && valid();
                    };
                    invoke();
                };
            }
            const bool solve=s.preferences.askSolve && QStringList{"design_solve","sweep_run","case_queue_run","critical_fill_find","limit_search_find","limit_family_find","existence_find","regime_map_run","cold_branch_start","mesh_cleanup","mesh_loop","mesh_target_check","stability_check","point_classify","saddle_escape_start","engine_command","action_run","design_apply","replay_cli","oracle_solve","session_open"}.contains(tool);
            bool overwrite=false;
            if(s.preferences.askOverwrite && args.value("overwrite").toBool()) {
                for(const auto &field:{"path","file","to_file","output","destination"}) if(args.value(field).isString()) {
                    const auto path=s.policy.resolve(args.value(field).toString(),s.sessions.project); QString why;
                    if(s.policy.canWrite(path,&why) && QFileInfo::exists(path)) overwrite=true;
                }
            }
            if(!solve && !overwrite) { run(); return; }
            const auto key=s.key(tool,args);
            if(s.approved.remove(key)) { run(); return; }
            if(s.tickets.size()>=32 || s.approved.size()>=32) { refuse("Pending approval limit reached; disconnect to clear requests"); return; }
            QString message="Approve "+tool+" for "+s.host.client()+"?\nProject: "+s.sessions.project;
            message+="\nArguments: "+QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact));
            if(message.size()>4096) { refuse("Approval request exceeds the question limit"); return; }
            QPointer<AutomationRuntime> self(this);
            ctx.ask(message,Mcp::objectSchema({{"approve",Mcp::prop("boolean","Approve this exact request")}}, {"approve"}),{},
                [self,tool,args,key,ctx,reply,run,refuse](QJsonObject answer) {
                    if(!self || ctx.cancelled()) { refuse("Cancelled"); return; }
                    auto &s=*self->state;
                    if(answer.value("needs_confirmation").toBool()) {
                        s.tickets.insert(answer.value("question_id").toString(),key);
                        reply({answer,"User approval required",{},true}); return;
                    }
                    if(answer.value("action")!="accept" || !answer.value("content").toObject().value("approve").toBool()) { refuse("Request not approved"); return; }
                    auto proceed=[self,tool,args,key,run,refuse](QString why) {
                        if(!self) return;
                        if(!why.isEmpty()) refuse(why);
                        else if(self->state->key(tool,args)!=key) refuse("Workspace changed while awaiting approval; retry");
                        else run();
                    };
                    if(args.value("session")=="gui" && s.workspace) s.workspace->awaitAvailable(ctx,proceed);
                    else proceed({});
                });
        };
    };
    s.log.project=s.sessions.project; s.log.engineLimit=s.policy.budget.engines;
    s.log.hourLimit=s.policy.budget.jobHours; s.log.diskLimit=s.policy.budget.diskGb;
    s.meter.setInterval(200);
    connect(&s.meter,&QTimer::timeout,this,[this] {
        auto &s=*state; s.log.engines=s.pool.inUse(); s.log.hours=s.jobs.runtimeSeconds()/3600;
        s.log.jobActive=!s.jobs.current().isEmpty();
        s.log.questions=s.server?s.server->pendingQuestions():QJsonArray{};
        if(!s.disk) { s.disk.reset(new QDirIterator(s.sessions.project,QDir::Files|QDir::Hidden|QDir::NoSymLinks,QDirIterator::Subdirectories)); s.diskBytes=0; }
        for(int i=0;i<64 && s.disk->hasNext();++i) { s.disk->next(); s.diskBytes+=s.disk->fileInfo().size(); }
        if(!s.disk->hasNext()) { s.log.diskGb=s.diskBytes/(1024.0*1024*1024); s.disk.reset(); }
    }); s.meter.start();
    return s.host.start(s.preferences.allowAttach,s.sessions.project,[this](const QString &name) {
        auto &s=*state; if(s.remembered.contains(name)) return true;
        if(s.sessions.property("testProfile").isValid()) return true;
        std::optional<bool> external;
        if(s.shell.engine) {
            const auto value=s.shell.engine->stateValues.value("capabilities").toObject().value("external_processes");
            if(value.isBool()) external=value.toBool();
        }
        // D-258 Task 15: the dialog also sets the "Agent may" level.
        auto level=assistConsent(s.shell); const auto before=level;
        const auto choice=askAgentConsent(&s.shell,name,s.host.relayPid(),s.sessions.project,external,&level);
        if(choice==AgentConsent::Session) s.remembered.insert(name);
        // D-258 Task 16: the session summary lists entries recorded from here on.
        if(choice!=AgentConsent::Deny && s.shell.chat) s.shell.chat->ledgerMark=Assist::markLedger(FixLedger(Mcp::issueLedgerPath(s.sessions)));
        QString why; if(level!=before && !setAssistConsent(s.shell,level,&why)) s.shell.setProperty("automationError",why);
        return choice!=AgentConsent::Deny;
    },error,s.shell.property("automationDiscoveryDirectory").toString());
}
const AgentLog &AutomationRuntime::log() const { return state->log; }
void AutomationRuntime::setPaused(bool paused) { state->log.paused=paused; }
bool AutomationRuntime::stopJob()
{
    if(state->shell.chat) state->shell.chat->plans.endChat();
    state->approved.clear();
    state->tickets.clear();
    const auto id=state->jobs.current();
    return !id.isEmpty() && state->jobs.cancel(id);
}
bool AutomationRuntime::answer(const QString &id,const QJsonObject &answer)
{ return state->server && state->server->answerQuestion(id,answer); }
void Shell::configureAutomation()
{
    automation.reset();
    const QString profile=property("testProfile").toString();
    auto settings=appSettings();
    auto preferences=readAutomationPreferences(settings);
    if(!profile.isEmpty()) {
        QSettings isolated(QDir(profile).filePath("settings.ini"),QSettings::IniFormat);
        preferences=readAutomationPreferences(isolated);
        // Fix these at launch even if earlier test cases changed preferences.
        preferences.allowAttach=true;
        preferences.projectFolders={QDir(profile).filePath("workspace")};
        preferences.fixLedger=QDir(profile).filePath("ledger/fix-ledger.md");
        preferences.assistConsent="edit";
        preferences.askSolve=preferences.askOverwrite=false;
        preferences.budget={64,1000000,1000000,1000000};
        QString why;
        if(!writeAutomationPreferences(isolated,preferences,&why) ||
           !writeAutomationPreferences(settings,preferences,&why)) {
            setProperty("automationError",why);
            return;
        }
        setProperty("assistConsent",preferences.assistConsent);
        if(chat) chat->plans.gate.setTestMode(true);
    }
    if(!preferences.allowAttach || !engine) return;
    automation.reset(new AutomationRuntime(*this,preferences)); QString why;
    if(!automation->start(&why)) { setProperty("automationError",why); automation.reset(); }
    else setProperty("automationError",QString());
}
void Shell::showAutomationPreferences()
{
    if(property("testProfile").isValid()) return;
    auto settings=appSettings(); auto preferences=readAutomationPreferences(settings);
    if(!editAutomationPreferences(this,&preferences)) return;
    QString why;
    if(writeAutomationPreferences(settings,preferences,&why)) { setProperty("assistConsent",preferences.assistConsent); configureAutomation(); }
    else setProperty("automationError",why);
}

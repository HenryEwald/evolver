#include "automation.h"
#include "automationhost.h"
#include "consentdialog.h"
#include "shellworkspace.h"
#include "shell.h"
#include "engine.h"
#include "install.h"
#include "mcp/hosttools.h"
#include "mcp/jobs.h"
#include "mcp/sessions.h"
#include "mcp/schema.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSettings>
#include <QTimer>

struct AutomationRuntime::State {
    Shell &shell; AutomationPreferences preferences;
    Mcp::Policy policy;
    Mcp::ToolRegistry tools; Mcp::ResourceRegistry resources; Mcp::PromptRegistry prompts;
    Mcp::EnginePool pool; Mcp::SessionManager sessions; Mcp::JobManager jobs;
    AutomationHost host;
    std::unique_ptr<ShellWorkspace> workspace;
    QPointer<Mcp::McpServer> server;
    QSet<QString> remembered,approved;
    QMap<QString,QString> tickets;
    State(Shell &s,const AutomationPreferences &p):shell(s),preferences(p),
        pool(s.engine?s.engine->executablePath():QString(),p.projectFolders.value(0),policy),
        sessions(pool,policy,p.projectFolders.value(0)),host(tools,resources,prompts) {
        policy.budget=p.budget; policy.sandbox=true;
        for(int i=0;i<p.projectFolders.size();++i) policy.addRoot(p.projectFolders[i],i==0);
        const QDir repo(QDir(QCoreApplication::applicationDirPath()).absoluteFilePath("../../.."));
        const QDir root(Install::root().isEmpty()?repo.path():Install::root());
        for(const auto &path:{root.filePath("fe"),root.filePath("doc"),root.filePath("gui/fluid/templates")})
            if(QFileInfo(path).isDir()) policy.addRoot(path,false);
        jobs.hourBudget=p.budget.jobHours;
        sessions.setProperty("mcpInteractiveHost",true);
        const auto cli=QDir(QFileInfo(s.engine?s.engine->executablePath():QString()).absolutePath()).filePath("evolver.exe");
        Mcp::registerHostTools(tools,resources,sessions,pool,jobs,cli);
    }
    QString key(const QString &tool,const QJsonObject &args) const {
        auto *w=sessions.find(args.value("session").toString());
        QJsonObject value{{"tool",tool},{"args",args}};
        if(w) { value["generation"]=double(w->generation()); value["revision"]=double(w->revision());
            if(const auto d=w->design()) value["design"]=d->sha256Hex(); }
        return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(value).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex());
    }
};
AutomationRuntime::AutomationRuntime(Shell &s,const AutomationPreferences &p):QObject(&s),state(new State(s,p)) {}
AutomationRuntime::~AutomationRuntime() { revoke(); }
bool AutomationRuntime::listening() const { return state->host.listening(); }
QString AutomationRuntime::client() const { return state->host.client(); }
Mcp::SessionManager &AutomationRuntime::sessions() { return state->sessions; }
Mcp::McpServer *AutomationRuntime::server() const { return state->server; }
void AutomationRuntime::revoke()
{
    auto &s=*state;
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
        if(!name.isEmpty()) return;
        auto &s=*state; s.workspace.reset(); s.server=nullptr;
        s.jobs.cancelAll(); s.approved.clear(); s.tickets.clear();
        for(const auto &entry:s.sessions.listJson()) s.sessions.close(entry.toObject().value("session").toString());
    };
    s.host.serverCreated=[this](Mcp::McpServer &server) {
        auto &s=*state; s.server=&server;
        s.workspace.reset(new ShellWorkspace(s.shell,s.sessions,server,s.host.client()));
        connect(&server,&Mcp::McpServer::questionAnswered,this,[this](const QString &id,const QJsonObject &answer) {
            auto &s=*state; const auto key=s.tickets.take(id);
            if(!key.isEmpty() && answer.value("action")=="accept" && answer.value("content").toObject().value("approve").toBool()) s.approved.insert(key);
        });
        server.authorizeTool=[this](const QString &tool,const QJsonObject &args,Mcp::ToolContext ctx,Mcp::ToolReply reply,std::function<void()> run) {
            auto &s=*state;
            auto refuse=[reply](const QString &why) { reply({{{"error",why}},why,{},true}); };
            if(tool=="session_close" && args.value("session")=="gui") { refuse("The GUI session belongs to the user; disconnect the relay instead"); return; }
            const bool solve=s.preferences.askSolve && QStringList{"design_solve","sweep_run","critical_fill_find","engine_command","action_run","design_apply","replay_cli","oracle_solve","session_open"}.contains(tool);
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
    return s.host.start(s.preferences.allowAttach,s.sessions.project,[this](const QString &name) {
        auto &s=*state; if(s.remembered.contains(name)) return true;
        std::optional<bool> external;
        if(s.shell.engine) {
            const auto value=s.shell.engine->stateValues.value("capabilities").toObject().value("external_processes");
            if(value.isBool()) external=value.toBool();
        }
        const auto choice=askAgentConsent(&s.shell,name,s.host.relayPid(),s.sessions.project,external);
        if(choice==AgentConsent::Session) s.remembered.insert(name);
        return choice!=AgentConsent::Deny;
    },error,s.shell.property("automationDiscoveryDirectory").toString());
}
void Shell::configureAutomation()
{
    automation.reset();
    QSettings settings(QSettings::defaultFormat(),QSettings::UserScope,"SurfaceEvolver","evolver-gui"); const auto preferences=readAutomationPreferences(settings);
    if(!preferences.allowAttach || !engine) return;
    automation.reset(new AutomationRuntime(*this,preferences)); QString why;
    if(!automation->start(&why)) { setProperty("automationError",why); automation.reset(); }
    else setProperty("automationError",QString());
}
void Shell::showAutomationPreferences()
{
    QSettings settings(QSettings::defaultFormat(),QSettings::UserScope,"SurfaceEvolver","evolver-gui"); auto preferences=readAutomationPreferences(settings);
    if(!editAutomationPreferences(this,&preferences)) return;
    QString why;
    if(writeAutomationPreferences(settings,preferences,&why)) configureAutomation();
    else setProperty("automationError",why);
}

#include "sessions.h"
#include "schema.h"
#include "../fluid/datafiledoc.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
namespace Mcp {
std::optional<Fluid::FluidDesign> readDesignDocument(const QString &path,const QByteArray &bytes,QString *error)
{
    if(path.endsWith(".fe",Qt::CaseInsensitive)) {
        const auto parsed=Fluid::readDesignFile(bytes);
        if(!parsed.design || !parsed.problems.isEmpty()) { if(error) *error="Invalid embedded design: "+parsed.problems.join("; "); return {}; }
        auto design=*parsed.design; design.userText=parsed.userText; return design;
    }
    const auto json=QJsonDocument::fromJson(bytes);
    QString why; std::optional<Fluid::FluidDesign> design;
    if(json.isObject()) design=Fluid::FluidDesign::fromJson(json.object(),&why);
    if(!design && error) *error=why.isEmpty()?"Invalid design document":why;
    return design;
}
SessionManager::SessionManager(EnginePool &engines,Policy &p,QString directory,QObject *parent):QObject(parent),policy(p),project(std::move(directory)),pool(engines) {}
Workspace *SessionManager::find(const QString &id) const { return workspaces.value(id).data(); }
QString SessionManager::addWorkspace(Workspace *w,const QString &name)
{ const QString id=name.isEmpty()?"h"+QString::number(next++):name; if(workspaces.contains(id)) return {}; workspaces.insert(id,w); return id; }
bool SessionManager::close(const QString &id,std::function<void()> done)
{
    auto *w=find(id); if(!w) return false;
    workspaces.remove(id);
    histories.remove(id);
    if(auto *headless=dynamic_cast<HeadlessWorkspace*>(w)) pool.release(headless,std::move(done));
    else if(done) done();
    return true;
}
QJsonArray SessionManager::listJson() const
{
    QJsonArray a;
    for(auto it=workspaces.begin();it!=workspaces.end();++it) if(it.value()) a.append(QJsonObject{{"session",it.key()},{"kind",it.value()->kind()},{"busy",it.value()->busy()}});
    return a;
}
void SessionManager::record(const QString &id,const QJsonObject &entry)
{
    const auto *workspace=find(id);
    if(!workspace || workspace->commandHistory(0)) return;
    auto &rows=histories[id]; rows.append(entry); while(rows.size()>200) rows.removeFirst();
}
QJsonArray SessionManager::history(const QString &id,int last) const
{
    if(const auto *workspace=find(id))
        if(const auto own=workspace->commandHistory(last)) return *own;
    const auto rows=histories.value(id); QJsonArray result;
    for(qsizetype i=qMax<qsizetype>(0,rows.size()-last);i<rows.size();++i) result.append(rows[i]);
    return result;
}
static ToolResult failure(const QString &why) { return {{{"error",why}},why,{},true}; }
static QJsonObject budgetJson(const Budget &b) { return {{"engines",b.engines},{"job_hours",b.jobHours},{"disk_gb",b.diskGb},{"sweep_points",b.sweepPoints}}; }
void SessionManager::open(const QJsonObject &args,ToolContext ctx,ToolReply reply)
{
    QString error,model; std::optional<Fluid::FluidDesign> design;
    if(args.contains("model")) {
        model=policy.resolve(args.value("model").toString(),project);
        if(!policy.canRead(model,&error) || !QFileInfo(model).isFile()) { reply(failure(error.isEmpty()?"Model file not found":error)); return; }
    }
    if(args.contains("design")) {
        const QString path=policy.resolve(args.value("design").toString(),project);
        if(!policy.canRead(path,&error)) { reply(failure(error)); return; }
        QFile file(path);
        if(!file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024) { reply(failure("Cannot read design or design exceeds 16 MiB")); return; }
        design=readDesignDocument(path,file.readAll(),&error);
        if(!design) { reply(failure(error.isEmpty()?"Invalid design document":error)); return; }
    }
    auto *w=pool.acquire(&error,nullptr,true);
    if(w || !pool.settling()) { if(w) start(w,model,design,ctx,reply); else reply(failure(error)); return; }
    // FIX-407: an engine that is closing, after a job for example, still holds
    // its slot. It ends within the pool's 5 s deadline, so wait for it.
    auto *slot=new QTimer(this); slot->setInterval(20); QElapsedTimer waited; waited.start();
    connect(slot,&QTimer::timeout,this,[this,slot,waited,model,design,ctx,reply] {
        QString why; HeadlessWorkspace *w=nullptr;
        if(ctx.cancelled && ctx.cancelled()) why="Cancelled";
        else if(!(w=pool.acquire(&why,nullptr,true)) && pool.settling() && waited.elapsed()<10000) return;
        slot->stop(); slot->deleteLater();
        if(w) start(w,model,design,ctx,reply); else reply(failure(why));
    });
    slot->start();
}
void SessionManager::start(HeadlessWorkspace *w,const QString &model,const std::optional<Fluid::FluidDesign> &design,ToolContext ctx,ToolReply reply)
{
    QString error;
    const QString id=addWorkspace(w);
    if(!model.isEmpty() && !w->loadModel(model,&error)) { close(id); reply(failure(error)); return; }
    auto *timer=new QTimer(this); timer->setInterval(20); QElapsedTimer elapsed; elapsed.start();
    QPointer<HeadlessWorkspace> workspace(w);
    connect(timer,&QTimer::timeout,this,[this,timer,workspace,id,design,elapsed,ctx,reply] {
        QString why;
        if(ctx.cancelled()) why="Cancelled";
        else if(!workspace) why="Session closed";
        else if(!workspace->error().isEmpty()) why=workspace->error();
        else if(elapsed.elapsed()>10000) why="Engine startup timed out";
        else if(workspace->busy()) return;
        if(why.isEmpty() && design) workspace->replaceDesign(*design,"Open design",&why);
        timer->stop(); timer->deleteLater();
        if(!why.isEmpty()) { close(id); reply(failure(why)); return; }
        reply({{{"session",id},{"kind",workspace->kind()},{"capabilities",workspace->capabilities()},{"budget",budgetJson(policy.budget)}},"Opened "+id,{},false});
    });
    timer->start();
}
void registerSessionTools(ToolRegistry &tools,SessionManager &sessions)
{
    ToolSpec s; s.toolset="core"; s.outputSchema={{"type","object"}};
    s.name="session_open"; s.title="Open session"; s.description="Open a headless engine session inside the project budget.";
    s.outputSchema=objectSchema({{"session",prop("string",{})},{"kind",prop("string",{})},{"capabilities",prop("object",{})},{"budget",prop("object",{})}}, {"session","kind","capabilities","budget"});
    s.inputSchema=objectSchema({{"mode",enumProp({"headless"},"Session mode")},{"model",prop("string","Datafile path")},{"design",prop("string","Design file path")}},{});
    s.handler=[&sessions](const QJsonObject &args,ToolContext ctx,ToolReply reply) { sessions.open(args,ctx,reply); }; tools.add(s);
    s.name="session_close"; s.title="Close session"; s.description="Close an owned session and stop its engine."; s.destructive=true;
    s.outputSchema=objectSchema({{"closed",prop("boolean",{})}}, {"closed"});
    s.inputSchema=objectSchema({{"session",prop("string","Session id")}}, {"session"});
    s.handler=[&sessions](const QJsonObject &args,ToolContext,ToolReply reply) {
        // FIX-407: the reply comes when the engine has ended, so its slot is free.
        if(!sessions.close(args.value("session").toString(),[reply] { reply({{{"closed",true}},"Session closed",{},false}); }))
            reply({{{"closed",false}},"Unknown session",{},true});
    }; tools.add(s);
    s.name="session_list"; s.title="List sessions"; s.description="List the current workspaces."; s.readOnly=true; s.destructive=false; s.idempotent=true;
    s.outputSchema=objectSchema({{"sessions",prop("array",{})}}, {"sessions"});
    s.inputSchema=objectSchema({},{});
    s.handler=[&sessions](const QJsonObject &,ToolContext,ToolReply reply) { reply({{{"sessions",sessions.listJson()}},"Current sessions",{},false}); }; tools.add(s);
}
}

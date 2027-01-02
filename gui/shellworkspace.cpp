#include "shellworkspace.h"
#include "commandhistory.h"
#include "shell.h"
#include "engine.h"
#include "mcp/sessions.h"
#include "actions.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QBuffer>
#include <cmath>

ShellWorkspace::ShellWorkspace(Shell &s,Mcp::SessionManager &manager,Mcp::McpServer &host,const QString &name)
    :Workspace(nullptr),shell(&s),sessions(&manager),server(&host),client(name)
{
    registered=manager.addWorkspace(this,"gui")=="gui";
    if(!registered) return;
    manager.clientName=name;
    QFile executable(s.engine?s.engine->executablePath():QString());
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if(executable.open(QIODevice::ReadOnly) && hash.addData(&executable)) buildHash=QString::fromLatin1(hash.result().toHex());
    s.agentCommandFinished=[this](const QString &outcome) {
        if(running && completedRevision<0) {
            completedRevision=revision(); shell->agentDraining=true;
            shell->engine->afterCommandDrain(this,[this,outcome,token=commandActive] {
                if(token!=commandActive || !running) return;
                if(!shell || !shell->engine || shell->engine->failed || shell->engine->hasExited())
                    finished("error");
                else finished(outcome);
            });
        }
    };
    s.agentStateChanged=[this] {
        QPointer<ShellWorkspace> guard(this);
        emit boundaryPublished(revision());
        // E2: only the reply to this workspace's own read completes it; the
        // window's selection reads and late replies are someone else's.
        if(guard && querying && !numericalQuery && shell && queryRequest &&
           shell->engine->stateRequest==queryRequest) {
            if(shell->engine->elementPageRequest==queryRequest) finishQuery(shell->engine->elementPage,{});
            else finishQuery({},"Element page unavailable");
        }
    };
    // Shell forwards the replies of whichever engine is attached (E1); a
    // callback installed on one Engine did not survive a restart.
    s.agentNumericalState=[this](QJsonObject state,QString error) {
        if(querying && numericalQuery) finishQuery(state,error);
    };
    s.agentEngineReplaced=[this] {
        QPointer<ShellWorkspace> guard(this);
        if(running) { completedRevision=revision(); finished("error"); }
        if(guard) finishQuery({},"Engine replaced");
    };
    host.beforeTool=[this](const QString &tool,const QJsonObject &a,Mcp::ToolContext ctx,std::function<void(QString)> next) {
        if(a.value("session").toString()!="gui" || tool=="engine_cancel") { next({}); return; }
        // Reads never wait for a dialog to close: history is the session's
        // own record, and state_get answers from the published snapshot or
        // returns busy with the dialog named.
        if(tool=="history_get" || (tool=="state_get" && !openDialog().isEmpty())) { next({}); return; }
        awaitAvailable(ctx,std::move(next));
    };
    watch.setInterval(20);
    connect(&watch,&QTimer::timeout,this,[this] {
        if(!shell || !shell->engine || shell->engine->failed || shell->engine->hasExited()) {
            QPointer<ShellWorkspace> guard(this);
            finished("error"); if(guard) finishQuery({},"Engine unavailable"); return;
        }
        if(cancelPending && commandActive && *commandActive) shell->engine->cancel();
        if(querying && (!shell->engine->lastProtocolError.isEmpty() || queryClock.elapsed()>10000))
            finishQuery({},shell->engine->lastProtocolError.isEmpty()?
                QString(numericalQuery?"Numerical state query":"Element query")+" timed out after 10 s":shell->engine->lastProtocolError);
    });
    watch.start();
}
ShellWorkspace::~ShellWorkspace()
{
    // Disconnect/revoke must never stop a command the user owns.
    cancel();
    if(shell && commandActive && *commandActive && shell->engine) {
        // Revoke can precede command_started. Shell retires this exact token
        // at completion, before another command can become the cancellation target.
        auto *timer=new QTimer(shell.data()); timer->setInterval(20);
        QPointer<Engine> engine(shell->engine); const auto active=commandActive;
        connect(timer,&QTimer::timeout,timer,[timer,engine,active] {
            if(!*active || !engine || engine->failed || engine->hasExited()) { timer->stop(); timer->deleteLater(); return; }
            engine->cancel();
        }); timer->start();
    }
    if(server && registered) server->beforeTool=nullptr;
    if(shell && registered) {
        shell->agentNumericalState=nullptr; shell->agentEngineReplaced=nullptr;
        shell->agentPrinted=nullptr; shell->agentCommandFinished=nullptr; shell->agentStateChanged=nullptr;
        shell->agentQueryInFlight=false;
        shell->agentDraining=false;
        QTimer::singleShot(0,shell.data(),[s=shell] { if(s) s->requestDisplay(); });
    }
    if(sessions && sessions->find("gui")==this) sessions->close("gui");
}
bool ShellWorkspace::busy() const { return engineBusy() || !openDialog().isEmpty(); }
bool ShellWorkspace::engineBusy() const
{
    return !registered || !shell || !shell->engine || shell->engine->failed || shell->engine->hasExited() ||
        running || querying || shell->engine->busy() ||
        (!shell->engine->ready && shell->engine->inputContext()!="file_name") ||
        (!shell->engine->inputContext().isEmpty() && shell->engine->inputContext()!="file_name") ||
        shell->engine->bindingPagePending() || shell->engine->readPending() || shell->elementQueryInFlight || !shell->elementQueue.isEmpty();
}
QString ShellWorkspace::busyReason() const
{
    if(engineBusy()) return {};
    const auto dialog=openDialog();
    return dialog.isEmpty() ? QString() : "the "+dialog+" dialog is open; state_get fields energy, area, counts and revision still answer";
}
QString ShellWorkspace::openDialog() const
{
    if(shell && shell->commandDialog) return "Design command";
    auto *dialog=QApplication::activeModalWidget();
    if(!dialog) return {};
    const QString title=dialog->windowTitle().trimmed();
    return title.isEmpty() ? QString::fromLatin1(dialog->metaObject()->className()) : title;
}
qint64 ShellWorkspace::revision() const { return shell && shell->engine?static_cast<qint64>(shell->engine->stateRevision):-1; }
qint64 ShellWorkspace::generation() const { return shell && shell->engine?static_cast<qint64>(shell->engine->stateGeneration):-1; }
QString ShellWorkspace::engineBuild() const { return buildHash; }
Mcp::ViewCapture ShellWorkspace::captureView(const QString &name,bool overwrite)
{
    Mcp::ViewCapture result;
    if(busy()) { result.error="busy"; return result; }
    auto *v=shell->viewport;
    if(!v || !v->isValid() || !v->context() || v->navigation.animating() || v->navigation.isDragging() ||
       (v->previewing && (v->committed.isEmpty() || v->camera.differsFrom(v->committed,0)))) {
        result.error="A settled viewport with a usable OpenGL context is required"; return result;
    }
    for(const auto &saved:v->presentation.views) if(saved.name==name && !overwrite) {
        result.error="Saved view already exists; overwrite approval is required"; return result;
    }
    QJsonArray matrix;
    for(double x:v->camera.view) { if(!std::isfinite(x)) { result.error="Nonfinite camera"; return result; } matrix.append(x); }
    v->finishArrival();
    auto image=v->grabFramebuffer();
    if(image.isNull()) { result.error="Viewport framebuffer unavailable"; return result; }
    if(image.width()>1024 || image.height()>1024) image=image.scaled(1024,1024,Qt::KeepAspectRatio,Qt::SmoothTransformation);
    QBuffer buffer(&result.png);buffer.open(QIODevice::WriteOnly);
    if(!image.save(&buffer,"PNG")) { result.png.clear();result.error="PNG encoding failed";return result; }
    result.metadata={{"saved_view",name},{"dimension",v->camera.dimension},{"matrix",matrix},
        {"workspace",shell->designMode?"design":"simulation"},{"design_sha256",shell->design.sha256Hex()},
        {"width",image.width()},{"height",image.height()},{"display_only",true},
        {"revision",QString::number(revision())},{"generation",QString::number(generation())}};
    return result;
}
void ShellWorkspace::rememberCapturedView(const QJsonObject &metadata)
{
    if(!shell || !shell->viewport)return;
    auto *v=shell->viewport;NamedView saved;saved.name=metadata.value("saved_view").toString();
    saved.dimension=metadata.value("dimension").toInt();for(auto x:metadata.value("matrix").toArray())saved.view.append(x.toDouble());
    auto presentation=v->presentation;bool replaced=false;
    for(auto &view:presentation.views)if(view.name==saved.name){view=saved;replaced=true;}
    if(!replaced)presentation.views.append(saved);
    v->setPresentation(presentation);
}
// A design applied with the window's Apply is the session's applied design
// too, under the same guard as the window's own Solve and Results.
QString ShellWorkspace::adoptHostApply()
{
    if(!shell || !shell->engine || !shell->generatedStudy || !shell->generatedStudy->errors.isEmpty()) return {};
    const auto hash=shell->design.sha256Hex();
    if(shell->generatedDesignHash!=hash || shell->loadedDesignHash!=hash ||
       shell->loadedDesignGeneration!=shell->engine->stateGeneration || shell->loadedModelPath.isEmpty()) return {};
    if(appliedGeneration!=generation() || !appliedDesign || !appliedDesign->sameDocument(shell->design)) {
        appliedStudy=std::make_shared<Fluid::GeneratedStudy>(*shell->generatedStudy);
        appliedDesign=shell->design;
        appliedGeneration=generation();
    }
    return shell->loadedModelPath;
}
QString ShellWorkspace::error() const
{
    if(!shell || !shell->engine || shell->engine->failed || shell->engine->hasExited()) return "Engine unavailable";
    return failedGeneration==generation()?loadError:QString();
}
std::optional<QJsonArray> ShellWorkspace::commandHistory(int last) const
{
    QJsonArray result;
    if(!shell || last<=0) return result;
    const auto &records=shell->historyRecords;
    for(qsizetype i=records.size(); i>0 && result.size()<last;) {
        const auto &record=records[--i];
        if(!record.attached()) continue;
        QJsonObject row{{"command",record.command.left(4096)},{"truncated",record.command.size()>4096},
            {"origin",record.origin},{"outcome",record.outcome},{"ok",record.outcome=="ok"},
            {"revision",record.revision},{"time",record.time}};
        if(record.outcome!="ok")
            row["error"]="Command "+record.outcome+(record.error.isEmpty()?QString():": "+record.error.left(500));
        result.prepend(row);
    }
    return result;
}
void ShellWorkspace::awaitAvailable(Mcp::ToolContext ctx,std::function<void(QString)> next)
{
    auto *timer=new QTimer(this); timer->setInterval(20); QElapsedTimer clock; clock.start();
    auto check=[this,timer,clock,ctx,next] {
        QString why;
        if(ctx.cancelled()) why="Cancelled";
        else if(!shell || !shell->engine || shell->engine->failed || shell->engine->hasExited()) why="Engine unavailable";
        else if(busy()) { if(clock.elapsed()<30000) return; why="busy"; }
        timer->stop(); timer->deleteLater(); next(why);
    };
    connect(timer,&QTimer::timeout,this,check); timer->start(); check();
}
void ShellWorkspace::submit(const QString &command,const QString &,std::function<void(Mcp::CommandOutcome)> done)
{
    if(busy() || (!loading && !shell->engine->ready)) { Mcp::CommandOutcome r; r.error="busy or no model"; done(r); return; }
    running=true; cancelPending=false; completedRevision=-1; commandDone=std::move(done);
    capture=std::make_shared<CommandCapture>(); shell->engine->capture=capture;
    commandActive=std::make_shared<bool>(true); shell->agentCommandActive=commandActive;
    const auto origin="Agent ("+client+")";
    const auto target=shell->currentPrompt();
    // A load or quit can ask the user to save first. Revocation or a tool
    // deadline can delete this workspace while that dialog is open.
    QPointer<ShellWorkspace> guard(this);
    const auto token=commandActive;
    if(loading && target.context=="file_name"?shell->dispatchAnswer(command,origin,target):
       shell->dispatch(command,origin)) return;
    *token=false;   // nothing was sent, so there is nothing left to cancel
    if(guard && token==commandActive)
        finished("error","Command not sent: the window refused it or the user kept the current model");
}
void ShellWorkspace::finished(const QString &outcome,const QString &why)
{
    if(!running) return;
    Mcp::CommandOutcome r; r.ok=outcome=="ok"; r.outcome=outcome; r.revision=completedRevision<0?revision():completedRevision; r.error=why;
    if(commandActive) *commandActive=false;
    if(shell) shell->agentDraining=false;
    if(loading && !r.ok) { loadError="Model load failed: "+(why.isEmpty()?outcome:why); failedGeneration=generation(); }
    loading=false;
    r.collect(*capture); capture.reset();
    running=false; cancelPending=false; auto done=std::move(commandDone); commandDone=nullptr;
    if(shell) QTimer::singleShot(0,shell.data(),[s=shell] { if(s) s->requestDisplay(); });
    if(done) done(r);
}
void ShellWorkspace::queryState(std::function<void(QJsonObject,QString)> done)
{
    // Already published exact decimals; no side-effecting refresh command.
    // An open dialog does not change them, so they stay readable.
    if(engineBusy()) done({},"busy"); else done(shell->engine->stateValues,{});
}
void ShellWorkspace::queryElements(const QJsonObject &request,std::function<void(QJsonObject,QString)> done)
{
    if(busy()) {
        QPointer<ShellWorkspace> self(this);
        awaitAvailable({},[self,request,done](QString why) {
            if(!why.isEmpty()) done({},why);
            else if(self) self->queryElements(request,done);
        }); return;
    }
    if(!shell->engine->ready) { done({},"No model"); return; }
    querying=true; numericalQuery=false; shell->agentQueryInFlight=true; queryDone=std::move(done); queryClock.start();
    shell->engine->lastProtocolError.clear();
    if(!shell->engine->queryElements(request)) finishQuery({},"Engine refused element query");
    else queryRequest=shell->engine->requestId();
}
void ShellWorkspace::queryNumericalDetails(std::function<void(QJsonObject,QString)> done)
{
    if(busy() || !shell->engine->ready) { done({},"busy or no model"); return; }
    querying=true;numericalQuery=true;shell->agentQueryInFlight=true;queryDone=std::move(done);queryClock.start();
    shell->engine->lastProtocolError.clear();
    if(!shell->engine->queryNumericalState()) finishQuery({},"Engine refused numerical state query");
    else queryRequest=shell->engine->requestId();
}
void ShellWorkspace::finishQuery(QJsonObject page,const QString &why)
{
    if(!querying) return;
    // A read abandoned before its reply retires its request (E2) and, T1
    // step 3, frees the Engine's read slot for the next read.
    if(!why.isEmpty() && shell && shell->engine) shell->engine->retireRead(queryRequest);
    queryRequest=0;
    querying=false; numericalQuery=false; if(shell) shell->agentQueryInFlight=false;
    if(shell) QTimer::singleShot(0,shell.data(),[s=shell] { if(s) s->pumpElementQueries(); });
    auto done=std::move(queryDone); queryDone=nullptr; if(done) done(page,why);
}
void ShellWorkspace::cancel() { if(commandActive && *commandActive && shell && shell->engine) { cancelPending=true; shell->engine->cancel(); } }
QJsonObject ShellWorkspace::capabilities() const { return shell && shell->engine?shell->engine->stateValues.value("capabilities").toObject():QJsonObject{}; }
bool ShellWorkspace::loadModel(const QString &file,QString *error)
{
    error->clear();
    if(busy()) { *error="busy"; return false; }
    if(!sessions || !sessions->policy.canRead(file,error) || !QFileInfo(file).isFile()) { if(error->isEmpty()) *error="Model file not found"; return false; }
    QString why; const auto command=shell->engine->inputContext()=="file_name"?file:
        Actions::preview(*Actions::find("startup.load"),{{"path",file}},&why);
    if(command.isEmpty()) { *error=why; return false; }
    loadError.clear(); failedGeneration=-1; loading=true;
    QPointer<ShellWorkspace> guard(this);
    submit(command,{},[](Mcp::CommandOutcome) {});
    if(!guard) { *error="Session closed"; return false; }
    if(!running) *error=loadError.isEmpty()?QString("Model load failed"):loadError;
    if(running) shell->noteModelLoaded(file,shell->lastAppliedRow);
    return running;
}
std::optional<Fluid::FluidDesign> ShellWorkspace::design() const { return shell?std::optional<Fluid::FluidDesign>(shell->design):std::nullopt; }
QString ShellWorkspace::designPath() const { return shell?shell->designPath:QString(); }
bool ShellWorkspace::replaceDesign(const Fluid::FluidDesign &after,const QString &what,QString *error)
{
    error->clear(); if(busy()) { *error="busy"; return false; }
    shell->applyDesignEdit(after,what); return true;
}

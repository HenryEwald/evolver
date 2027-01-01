#include "headlessworkspace.h"
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QUuid>
#include <QCryptographicHash>
namespace Mcp {
std::function<void()> HeadlessWorkspace::duringLaunch;
HeadlessWorkspace::HeadlessWorkspace(QObject *parent):Workspace(parent)
{
    sessionId=QUuid::createUuid().toString(QUuid::Id128);
    timer.setInterval(20); connect(&timer,&QTimer::timeout,this,[this] { tick(); });
    engine.output=[this](const QString &text) { if(transcript.isOpen()) { transcript.write(text.toUtf8()); transcript.flush(); } };
    engine.commandFinished=[this](const QString &outcome,const QString &) {
        if(operation=="command" || operation=="load") {
            const auto revision=engine.stateRevision;
            // stdout is a separate pipe; let queued drains run before replying.
            engine.afterCommandDrain(this,[this,outcome,revision,token=capture] {
                if(token!=capture) return;
                if(engine.failed || engine.hasExited() || engine.stateRevision!=revision)
                    finishCommand("error","Engine exited or changed during output drain");
                else finishCommand(outcome);
            });
        }
    };
    engine.stateChanged=[this] {
        emit boundaryPublished(revision());
        // E2: only the reply to this workspace's own request completes it.
        if(queryDone && operation!="numerical" && engine.stateRequest==queryRequest) {
            const bool elements=operation=="elements";
            const bool own=engine.elementPageRequest==queryRequest;
            const auto value=elements?(own?engine.elementPage:QJsonObject()):engine.stateValues;
            const QString error=elements && !own?"Element page unavailable":QString();
            auto done=std::move(queryDone); queryDone=nullptr; operation.clear(); done(value,error);
        }
    };
    engine.numericalStateReceived=[this](QJsonObject state,QString error) {
        if(operation!="numerical" || !queryDone) return;
        auto done=std::move(queryDone);queryDone=nullptr;operation.clear();done(state,error);
    };
    timer.start();
}
HeadlessWorkspace::HeadlessWorkspace(const QString &path,const QString &work,Policy &p,QObject *parent,int threads):HeadlessWorkspace(parent)
{
    policy=&p; directory=QFileInfo(work).absoluteFilePath();
    QFile executable(path); QCryptographicHash hash(QCryptographicHash::Sha256);
    if(executable.open(QIODevice::ReadOnly) && hash.addData(&executable)) buildHash=QString::fromLatin1(hash.result().toHex());
    const QString file=QDir(directory).filePath("runs/mcp-"+sessionId+"/transcript.txt");
    if(!p.canWrite(file,&failure) || !QDir().mkpath(QFileInfo(file).absolutePath())) { if(failure.isEmpty()) failure="Cannot create transcript directory"; return; }
    transcript.setFileName(file);
    if(!transcript.open(QIODevice::WriteOnly|QIODevice::NewOnly)) { failure=transcript.errorString(); return; }
    QStringList extra;
    if(p.sandbox) extra<<"--sandbox";
    if(p.dataOnly) extra<<"--data-only";
    if(!extra.isEmpty()) engine.setExtraArguments(extra);
    engine.options={engineThreadOption(threads)}; launched=true;
    // FIX-474: starting a process can dispatch timers (a file that is not a
    // program). A tick in there made the pool refuse the launch now and then
    // and report it as a worker failure at other times.
    launching=true; engine.launch(path,{},directory);
    if(duringLaunch) duringLaunch();
    launching=false;
}
HeadlessWorkspace::~HeadlessWorkspace()
{
    timer.stop(); engine.output=nullptr; engine.printed=nullptr; engine.commandFinished=nullptr; engine.stateChanged=nullptr;
    engine.numericalStateReceived=nullptr;
    engine.cancel(); engine.terminateOwnedProcess("MCP workspace destroyed");
}
bool HeadlessWorkspace::ready() const { return launched && failure.isEmpty() && engine.haveState && (engine.ready || engine.inputContext()=="file_name"); }
bool HeadlessWorkspace::busy() const { return closing || !operation.isEmpty() || !pendingLoad.isEmpty() || (!ready() && failure.isEmpty()); }
QJsonObject HeadlessWorkspace::capabilities() const { return engine.stateValues.value("capabilities").toObject(); }
void HeadlessWorkspace::submit(const QString &command,const QString &origin,std::function<void(CommandOutcome)> done)
{
    if(busy() || !engine.ready) { CommandOutcome r; r.error=failure.isEmpty()?"busy or no model":failure; done(r); return; }
    operation="command"; cancelPending=false; commandDone=std::move(done);
    capture=std::make_shared<CommandCapture>(); engine.capture=capture; elapsed.start();
    if(transcript.isOpen()) transcript.write(("\n# "+origin+": "+command+"\n").toUtf8());
    if(!engine.submit(command)) finishCommand("error","Engine refused command");
}
void HeadlessWorkspace::finishCommand(const QString &outcome,const QString &error)
{
    if(operation!="command" && operation!="load") return;
    CommandOutcome r; r.ok=outcome=="ok" && error.isEmpty(); r.outcome=outcome; r.error=error;
    r.collect(*capture); capture.reset(); engine.capture.reset(); r.revision=static_cast<qint64>(engine.stateRevision);
    if(operation=="load" && !r.ok) {
        // Name the engine's own reason (its first ERROR line, else its diagnostic) rather than the bare outcome.
        QString why;
        for(const QString &line:r.stderrText.split('\n')) if(line.contains("ERROR")) { why=line.trimmed(); break; }
        if(why.isEmpty()) why=r.error;
        failure=!error.isEmpty()?error:"Model load failed: "+(why.isEmpty()?outcome:why);
    }
    operation.clear(); cancelPending=false; auto done=std::move(commandDone); commandDone=nullptr;
    if(done) done(r);
}
void HeadlessWorkspace::queryState(std::function<void(QJsonObject,QString)> done)
{
    if(busy()) { done({},"busy"); return; }
    if(engine.inputContext()=="file_name") { done(engine.stateValues,{}); return; }
    engine.releaseEventRecords();
    operation="state"; queryDone=std::move(done); elapsed.start(); engine.lastProtocolError.clear();
    if(!engine.queryState()) { auto cb=std::move(queryDone); queryDone=nullptr; operation.clear(); cb({},"Engine refused state query"); }
    else queryRequest=engine.requestId();
}
void HeadlessWorkspace::queryElements(const QJsonObject &request,std::function<void(QJsonObject,QString)> done)
{
    if(busy()) { done({},"busy"); return; }
    engine.releaseEventRecords();
    operation="elements"; queryDone=std::move(done); elapsed.start(); engine.lastProtocolError.clear(); engine.elementPage={};
    if(!engine.queryElements(request)) { auto cb=std::move(queryDone); queryDone=nullptr; operation.clear(); cb({},"Engine refused element query"); }
    else queryRequest=engine.requestId();
}
void HeadlessWorkspace::queryNumericalDetails(std::function<void(QJsonObject,QString)> done)
{
    if(busy()) { done({},"busy"); return; }
    engine.releaseEventRecords();operation="numerical";queryDone=std::move(done);elapsed.start();engine.lastProtocolError.clear();
    if(!engine.queryNumericalState()) { auto cb=std::move(queryDone);queryDone=nullptr;operation.clear();cb({},"Engine refused numerical state query"); }
    else queryRequest=engine.requestId();
}
void HeadlessWorkspace::cancel() { cancelPending=true; engine.cancel(); }
bool HeadlessWorkspace::loadModel(const QString &file,QString *error)
{
    error->clear(); const QString path=QDir::cleanPath(QFileInfo(file).absoluteFilePath());
    if(!policy || !policy->canRead(path,error) || !QFileInfo(path).isFile()) { if(error->isEmpty()) *error="Model file not found"; return false; }
    if(!operation.isEmpty() || !pendingLoad.isEmpty() || closing) { *error="busy"; return false; }
    if(!failure.isEmpty()) { *error=failure; return false; }
    pendingLoad=path; return true;
}
bool HeadlessWorkspace::replaceDesign(const Fluid::FluidDesign &after,const QString &what,QString *error)
{
    error->clear(); if(busy()) { *error="busy"; return false; }
    document=after;
    if(transcript.isOpen()) transcript.write(("\n# Design: "+what+"\n").toUtf8());
    return true;
}
bool HeadlessWorkspace::gone() const
{ return !launched || engine.hasExited() || (engine.failed && engine.childProcessId()==0); }
void HeadlessWorkspace::shutdown(std::function<void()> done)
{
    closing=true; closeDone=std::move(done); pendingLoad.clear();
    finishCommand("cancelled","Session closed");
    if(queryDone) { auto cb=std::move(queryDone); queryDone=nullptr; operation.clear(); cb({},"Session closed"); }
    if(gone()) { auto cb=std::move(closeDone); closeDone=nullptr; if(cb) cb(); return; }
    closingClock.start(); engine.cancel(); engine.stop();
}
void HeadlessWorkspace::tick()
{
    if(launching) return;
    if(closing) {
        if(gone()) { timer.stop(); auto cb=std::move(closeDone); closeDone=nullptr; if(cb) cb(); }
        else if(closingClock.elapsed()>5000) engine.terminateOwnedProcess("MCP shutdown deadline");
        return;
    }
    if(engine.failed || (launched && engine.hasExited())) {
        failure="Engine exited or failed"; pendingLoad.clear(); finishCommand("error",failure);
        if(queryDone) { auto done=std::move(queryDone); queryDone=nullptr; operation.clear(); done({},failure); }
        return;
    }
    if(cancelPending && operation=="command") engine.cancel();
    if(!pendingLoad.isEmpty() && ready() && policy && policy->dataOnly && capabilities().value("datafile_commands")!=QJsonValue(false)) {
        // An older engine would run the file's commands: refuse before loading.
        failure="This engine cannot load a file without running its commands"; pendingLoad.clear();
    }
    if(!pendingLoad.isEmpty() && ready()) {
        const QString file=pendingLoad; pendingLoad.clear(); operation="load";
        capture=std::make_shared<CommandCapture>(); engine.capture=capture;
        QString quoted=file; quoted.replace("\\","\\\\").replace("\"","\\\"");
        const QString command=engine.inputContext()=="file_name"?file:"load \""+quoted+"\"";
        if(!engine.submit(command)) finishCommand("error","Engine refused model load");
    }
    if(queryDone && (!engine.lastProtocolError.isEmpty() || elapsed.elapsed()>10000)) {
        // T1 step 3: any abandoned read frees the Engine's read slot, and the
        // timeout names the read it ended.
        engine.retireRead(queryRequest);
        const QString what=operation=="numerical"?"Numerical state query":operation=="elements"?"Element query":"State query";
        auto done=std::move(queryDone); queryDone=nullptr; operation.clear();
        done({},engine.lastProtocolError.isEmpty()?what+" timed out after 10 s":engine.lastProtocolError);
    }
}
}

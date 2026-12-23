#include "jobs.h"
#include "schema.h"
#include "../jobstate.h"
#include <QPointer>
#include <algorithm>
#include <cmath>
#include <exception>
namespace Mcp {
void JobManager::cancelAll() { for(const auto &id:records.keys()) cancel(id); }
QString JobManager::current() const
{
    QString id; int newest=0;
    for(const auto &h:records) if(!jobTerminal(h->record.state)) {
        const int number=h->record.id.mid(1).toInt();
        if(number>newest) { newest=number; id=h->record.id; }
    }
    return id;
}
bool jobTerminal(const QString &s) { return s=="done" || s=="failed" || s=="cancelled" || s=="partial"; }
QJsonObject jobSchema()
{
    const QJsonObject date{{"type",QJsonArray{"string","null"}}};
    return objectSchema({{"id",prop("string",{})},{"kind",prop("string",{})},{"session",prop("string",{})},{"state",enumProp({"queued","running","done","failed","cancelled","partial"},{})},
        {"progress",prop("number",{})},{"total",prop("number",{})},{"message",prop("string",{})},{"ready",prop("boolean",{})},{"started",date},{"finished",date},{"result",prop("object",{})},
        {"needs_confirmation",prop("boolean",{})},{"confirmation_kind",prop("string",{})}}, {"id","kind","session","state","progress","total","message","ready","started","finished"});
}
QJsonObject jobJson(const JobRecord &r,bool result)
{
    QJsonObject o{{"id",r.id},{"kind",r.kind},{"session",r.session},{"state",r.state},{"progress",r.progress},{"total",r.total},{"message",r.message},
        {"ready",jobTerminal(r.state)},{"started",r.started.isValid()?QJsonValue(r.started.toString(Qt::ISODateWithMs)):QJsonValue(QJsonValue::Null)},
        {"finished",r.finished.isValid()?QJsonValue(r.finished.toString(Qt::ISODateWithMs)):QJsonValue(QJsonValue::Null)}};
    if(result) o["result"]=r.result;
    if(r.result.value("needs_confirmation").toBool()) { o["needs_confirmation"]=true; o["confirmation_kind"]=r.result.value("kind").toString("over_budget"); }
    return o;
}
QString durationText(double seconds)
{
    const qint64 s=qRound64(std::max(0.,seconds));
    if(s<60) return QString("%1 s").arg(s);
    if(s<3600) return QString("%1 min %2 s").arg(s/60).arg(s%60);
    return QString("%1 h %2 min").arg(s/3600).arg(s%3600/60);
}
QString jobTiming(const JobRecord &r)
{
    QStringList lines;
    const bool ended=jobTerminal(r.state);
    if(!ended && !r.stage.isEmpty()) lines<<"Stage: "+r.stage;
    lines<<"Elapsed: "+durationText(r.elapsed);
    if(r.state=="running") lines<<"Last progress: "+durationText(r.idle)+" ago";
    if(!ended && r.remaining) lines<<"Estimated time left: about "+durationText(*r.remaining);
    return lines.join('\n');
}
JobRecord JobHandle::snapshot() const
{
    auto r=record; r.elapsed=elapsedSeconds();
    if(jobTerminal(r.state)) return r;
    r.idle=std::max(0.,r.elapsed-progressAt);
    if(unitsDone>0 && unitsLeft>0 && !cancelRequested) {
        const double unit=unitsAt/unitsDone;
        // An overdue unit no longer shortens the estimate for the others.
        const double left=std::max(unit*(unitsLeft-1),unit*unitsLeft-(r.elapsed-unitsAt));
        if(left>0) r.remaining=left;
    }
    return r;
}
void JobHandle::pollOutput()
{
    if(outputs.isEmpty() || record.state!="running") return;
    qint64 bytes=0; for(const auto &read:outputs) bytes+=read();
    if(bytes!=outputBytes) { outputBytes=bytes; progressAt=elapsedSeconds(); }
}
void JobHandle::setStage(const QString &stage)
{ if(!jobTerminal(record.state) && record.stage!=stage) { record.stage=stage; progressAt=elapsedSeconds(); } }
void JobHandle::holdProgress(double p,double total,const QString &message)
{ outer.clear(); setProgress(p,total,message); outer=message; outerDone=p; outerTotal=total; }
void JobHandle::setSchedule(int finished,int left)
{
    if(finished!=unitsDone) { unitsDone=finished; unitsAt=elapsedSeconds(); }
    unitsLeft=left;
}
void JobHandle::setProgress(double p,double total,const QString &message,double idle)
{
    if(jobTerminal(record.state) || !std::isfinite(p) || !std::isfinite(total) || p<0 || total<0 || (total>0 && p>total)) return;
    const bool nested=!outer.isEmpty() && total==0;
    const auto text=nested?outer+"\n"+message:message;
    if(idle>0) progressAt=std::max(progressAt,elapsedSeconds()-idle);
    else if(record.message!=text || record.progress!=(nested?outerDone:p)) progressAt=elapsedSeconds();
    record.progress=nested?outerDone:p; record.total=nested?outerTotal:total;
    if(!cancelRequested) record.message=text; // keep the cancellation notice
}
void JobHandle::setCancelHandler(std::function<void()> handler)
{ cancelHook=std::move(handler); const auto hook=cancelHook; if(cancelRequested && hook) hook(); }
void JobHandle::complete(const QString &state,const QJsonObject &result)
{
    if(jobTerminal(record.state)) return;
    record.state=state; record.finished=QDateTime::currentDateTimeUtc();
    if(clock.isValid()) elapsedMs=clock.elapsed();
    for(auto it=result.begin();it!=result.end();++it) record.result[it.key()]=it.value();
    if(cancelRequested || state=="cancelled") record.message=state=="partial"?"Cancelled; finished parts are kept":"Cancelled";
    cancelHook={}; const auto value=snapshot(); auto ready=std::move(waiters); waiters.clear();
    for(auto &done:ready) done(value);
}
// E4: the terminal rule every runner shares (jobstate.h).
void JobHandle::finish(const QJsonObject &result)
{ complete(Jobs::terminalWord(Jobs::classify(cancelRequested,false,result.value("partial").toBool())),result); }
void JobHandle::fail(const QString &error,const QJsonObject &details)
{ auto result=details; result["error"]=error; complete(Jobs::terminalWord(Jobs::classify(cancelRequested,true,false)),result); }
JobManager::JobManager(QObject *parent):QObject(parent)
{
    budgetTimer.setInterval(20);
    connect(&budgetTimer,&QTimer::timeout,this,[this] {
        if(runtimeSeconds()<hourBudget*3600) return;
        const auto values=records.values();
        for(const auto &h:values) if(!jobTerminal(h->record.state) && !h->cancelRequested) {
            h->record.result["needs_confirmation"]=true; h->record.result["kind"]="over_budget"; cancel(h->record.id);
        }
    }); budgetTimer.start();
    outputTimer.setInterval(1000);
    connect(&outputTimer,&QTimer::timeout,this,[this] { const auto values=records.values(); for(const auto &h:values) h->pollOutput(); });
    outputTimer.start();
}
JobManager::~JobManager()
{ const auto values=records.values(); for(const auto &h:values) if(!jobTerminal(h->record.state)) { h->cancelRequested=true; h->waiters.clear(); const auto hook=h->cancelHook; if(hook) hook(); } }
double JobManager::runtimeSeconds() const
{
    double seconds=previousSeconds;
    for(const auto &h:records) seconds+=h->engineSeconds?h->engineSeconds():h->elapsedSeconds();
    return seconds;
}
// Hold shutdown time for each engine of a running sweep, and for one engine
// between cases or during a pending restart.
// This is dispatch headroom only. Durable receipts always charge actual time.
double JobManager::sweepBalance() const
{
    double balance=hourBudget*3600-runtimeSeconds();
    for(const auto &h:records)
        if(h->record.kind=="sweep_run" && h->record.state=="running") balance-=0.5*std::max(1,h->shutdownEngines?h->shutdownEngines():1);
    return balance;
}
QString JobManager::start(const QString &kind,const QString &session,std::function<void(JobHandle &)> body)
{
    auto h=std::make_shared<JobHandle>(); h->record.id="j"+QString::number(next++); h->record.kind=kind; h->record.session=session; h->record.state="queued";
    records.insert(h->record.id,h);
    QTimer::singleShot(0,this,[this,h,body] {
        if(jobTerminal(h->record.state)) return;
        if(!std::isfinite(hourBudget) || hourBudget<=0 || runtimeSeconds()>=hourBudget*3600) { h->record.result={{"needs_confirmation",true},{"kind","over_budget"}}; h->fail("Project job-hour budget exhausted"); return; }
        h->record.state="running"; h->record.started=QDateTime::currentDateTimeUtc();
        h->clock.start();
        try { body(*h); } catch(const std::exception &e) { h->fail(QString::fromUtf8(e.what())); } catch(...) { h->fail("Unhandled job exception"); }
    });
    return h->record.id;
}
std::optional<JobRecord> JobManager::status(const QString &id) const
{ const auto h=records.value(id); return h?std::optional<JobRecord>(h->snapshot()):std::nullopt; }
void JobManager::wait(const QString &id,int timeoutMs,std::function<void(JobRecord)> done)
{
    const auto h=records.value(id);
    if(!h) { JobRecord r; r.id=id; r.state="failed"; r.result={{"error","Unknown job"}}; done(r); return; }
    if(jobTerminal(h->record.state) || timeoutMs<=0) { done(h->snapshot()); return; }
    auto finished=std::make_shared<bool>(false);
    QPointer<QTimer> timer=new QTimer(this); timer->setSingleShot(true); const int token=nextWaiter++;
    std::weak_ptr<JobHandle> weak=h;
    auto once=[finished,done,weak,timer,token](JobRecord r) {
        if(*finished) return;
        *finished=true;
        if(const auto owner=weak.lock()) owner->waiters.remove(token);
        if(timer) { timer->stop(); timer->deleteLater(); } done(r);
    };
    h->waiters.insert(token,once);
    connect(timer.data(),&QTimer::timeout,this,[h,once] { once(h->snapshot()); }); timer->start(std::clamp(timeoutMs,0,20000));
}
bool JobManager::cancel(const QString &id)
{
    const auto h=records.value(id); if(!h) return false;
    if(jobTerminal(h->record.state)) return h->record.state=="cancelled";
    if(h->cancelRequested) return true;
    h->cancelRequested=true; h->record.message="Cancellation requested";
    if(h->record.state=="queued") h->complete("cancelled",{});
    else { const auto hook=h->cancelHook; if(hook) hook(); }
    return true;
}
// Only the job tools report timing. A tool that starts a job answers before the
// job runs, so the listed schemas of those tools stay short.
static QJsonObject timedSchema()
{
    auto schema=jobSchema(); auto fields=schema.value("properties").toObject();
    fields["stage"]=prop("string",{}); fields["elapsed_s"]=prop("number",{});
    fields["last_progress_s"]=prop("number","Seconds since the job last advanced");
    fields["remaining_s"]=prop("number","Estimate, only for a schedule of known length");
    schema["properties"]=fields; return schema;
}
static QJsonObject timedJson(const JobRecord &r,bool result)
{
    auto o=jobJson(r,result); o["elapsed_s"]=r.elapsed;
    if(jobTerminal(r.state)) return o;
    if(!r.stage.isEmpty()) o["stage"]=r.stage;
    o["last_progress_s"]=r.idle;
    if(r.remaining) o["remaining_s"]=*r.remaining;
    return o;
}
void registerJobTools(ToolRegistry &tools,JobManager &jobs)
{
    for(const auto &name:QStringList{"job_status","job_wait","job_result","job_cancel"}) {
        ToolSpec s; s.name=name; s.title=name; s.toolset="jobs"; s.readOnly=name!="job_cancel"; s.idempotent=true;
        s.description=name=="job_wait"?"Wait up to twenty seconds for a job to finish.":name=="job_cancel"?"Request cancellation and cleanup of a job.":name=="job_result"?"Read a job's result when ready.":"Read job state and engine boundary progress.";
        QJsonObject input{{"id",prop("string","Job id")}};
        if(name=="job_wait") input["timeout_s"]=prop("number","At most twenty seconds");
        s.inputSchema=objectSchema(input,{"id"}); s.outputSchema=name=="job_cancel"?objectSchema({{"id",prop("string",{})},{"requested",prop("boolean",{})}}, {"id","requested"}):timedSchema();
        s.handler=[&jobs,name](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
            const auto id=a.value("id").toString(); const auto record=jobs.status(id);
            if(!record) { reply({{{"error","Unknown job"}},"Unknown job",{},true}); return; }
            if(name=="job_cancel") { const bool requested=jobs.cancel(id); reply({{{"id",id},{"requested",requested}},requested?"Cancellation requested":"Job already finished",{},false}); return; }
            auto deliver=[reply,name](JobRecord r) { reply({timedJson(r,name!="job_status"),"Job "+r.id+": "+r.state,name=="job_status"?QJsonArray():r.result.value("artifacts").toArray(),false}); };
            if(name=="job_wait") {
                const double seconds=a.value("timeout_s").toDouble(20);
                if(!std::isfinite(seconds) || seconds<0 || seconds>20) { reply({{{"error","timeout_s must be between 0 and 20"}},"Invalid wait timeout",{},true}); return; }
                QPointer<QTimer> watch=new QTimer(&jobs); watch->setInterval(20);
                auto previous=std::make_shared<QJsonObject>();
                QObject::connect(watch.data(),&QTimer::timeout,&jobs,[&jobs,id,ctx,watch,previous] {
                    if(ctx.cancelled()) { if(watch) { watch->stop(); watch->deleteLater(); } return; }
                    const auto r=jobs.status(id); if(!r) return;
                    const QJsonObject progress{{"p",r->progress},{"total",r->total},{"stage",r->stage},{"message",r->message}};
                    if(progress!=*previous) { *previous=progress; ctx.progress(r->progress,r->total,r->message); }
                }); watch->start();
                jobs.wait(id,int(seconds*1000),[watch,deliver](JobRecord r) { if(watch) { watch->stop(); watch->deleteLater(); } deliver(r); });
            } else deliver(*record);
        }; tools.add(s);
    }
}
}

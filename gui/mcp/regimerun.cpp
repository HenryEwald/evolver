#include "regimerun.h"
#include "schema.h"
#include "tools_study.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <QUrl>
#include <cmath>
namespace Mcp {
using namespace Fluid;
namespace {
ToolResult failure(const QString &why) { return {{{"error",why}},why,{},true}; }
double number(const QString &text,QString *why) { bool ok=false; const double x=text.toDouble(&ok); if(!ok || !std::isfinite(x)) *why="Not a number: "+text; return x; }
QJsonObject link(const QString &path) { return {{"type","resource_link"},{"uri",QUrl::fromLocalFile(path).toString()},{"name",QFileInfo(path).fileName()},{"mimeType","text/csv"}}; }
bool writeTable(SessionManager &s,const QString &folder,const QString &name,const QByteArray &bytes,QJsonObject sidecar,bool complete,bool overwrite,QString *why) {
    sidecar["complete"]=complete;
    return writeStudyFiles(s,{{folder+"/"+name,bytes},{folder+"/"+name+".json",QJsonDocument(sidecar).toJson()}},overwrite,why);
}
std::optional<QByteArray> readFile(SessionManager &s,const QString &path,QString *why) {
    QFile f(path); if(!s.policy.canRead(path,why)) return {}; if(!f.open(QIODevice::ReadOnly)) { *why="Cannot read "+path; return {}; } return f.readAll();
}
struct Driver:std::enable_shared_from_this<Driver> {
    QPointer<JobManager> manager; JobHandle &job; QVector<RegimeJob> jobs; int engines=1,next=0,running=0,retries=0; RegimeStep step; std::function<void(RegimeOutcome)> done; std::function<void(const RegimeOutcome &)> partial; RegimeOutcome outcome; QVector<std::function<void()>> cancels; bool finished=false;
    explicit Driver(JobHandle &h):job(h) {}
    void pump() {
        if(!manager || finished) return;
        if(job.cancelled() && next<jobs.size()) { outcome.complete=false; next=jobs.size(); }
        while(next<jobs.size() && running<engines) {
            const auto item=jobs[next++]; ++running; auto self=shared_from_this(); auto once=std::make_shared<bool>(false); const int total=jobs.size();
            const auto label=item.geometry+" "+item.family+" theta "+QString::number(item.theta);
            cancels.append(step(item,[self,label,total](double v,int accepted) { self->job.setProgress(self->outcome.finished,total,label+" V* "+QString::number(v,'g',17)+" points "+QString::number(accepted)); },[self,item,once,label,total](QJsonObject result,QString why) {
                if(*once || !self->manager) return;
                *once=true;
                // The interactive host refuses a third concurrent generation; requeue such a job (Task 44).
                if(why.contains("Design generation busy")&&result.value("rows").toArray().isEmpty()&&self->retries<1000) { ++self->retries; --self->running; self->jobs.append(item); QTimer::singleShot(2000,self->manager.data(),[self] { self->pump(); }); return; }
                const int points=self->outcome.points.size(),boundaries=self->outcome.boundaries.size(); addExistenceResult(item,result,&self->outcome);
                self->job.setProgress(self->outcome.finished+1,total,label+" done points "+QString::number(self->outcome.points.size()-points)+" boundaries "+QString::number(self->outcome.boundaries.size()-boundaries));
                if(!why.isEmpty()) { self->outcome.complete=false; self->outcome.failures.append(QJsonObject{{"geometry",item.geometry},{"family",item.family},{"theta",item.theta},{"error",why}}); }
                ++self->outcome.finished; --self->running;
                if(self->partial) self->partial(self->outcome);
                QTimer::singleShot(0,self->manager.data(),[self] { self->pump(); });
            }));
        }
        if(!running && next>=jobs.size()) { finished=true; done(outcome); }
    }
};
}
QVector<RegimeJob> regimeJobs(const RegimeSettings &s,QString *why)
{
    const auto angles=parseNumberList(s.angles,why); if(!angles) return {};
    for(double theta:*angles) if(!(theta>0 && theta<90)) { *why="Regime angles are wetting only, strictly between 0 and 90 degrees"; return {}; }
    QStringList geometries{QString()}; if(!s.geometryParameter.isEmpty()) { const auto values=parseNumberList(s.geometryValues,why); if(!values) return {}; geometries.clear(); for(double v:*values) geometries.append(QString::number(v,'g',17)); }
    QVector<RegimeJob> out;
    for(const auto &geometry:geometries) for(const auto &family:s.families) {
        if(!s.seedVolumes.contains(family)) { *why="No seed volumes for family "+family; return {}; }
        const auto seeds=parseNumberList(s.seedVolumes.value(family),why); if(!seeds) return {};
        bool split=false; for(const auto &rule:s.derived) split|=rule=="split:"+family;
        for(double theta:*angles) out.append({geometry,family,theta,*seeds,split});
    }
    return out;
}
double regimeEstimate(const RegimeSettings &s,int jobs,QString *why)
{
    const double from=number(s.vFrom,why),to=number(s.vTo,why),step=number(s.vStep,why),minimum=number(s.vMinStep,why);
    if(!why->isEmpty()) return NAN;
    if(!(to>from) || !(step>0) || !(minimum>0) || minimum>step) { *why="Invalid regime volume range or steps"; return NAN; }
    return jobs*((to-from)/step+4*std::log2(step/minimum));
}
void addExistenceResult(const RegimeJob &job,const QJsonObject &result,RegimeOutcome *out)
{
    QMap<QString,QJsonObject> rows; for(const auto &v:result.value("rows").toArray()) { const auto row=v.toObject(); rows[row.value("dump").toString()]=row; }
    QSet<QString> seen;
    if(result.value("state")==QJsonValue("no_seed")) { RegimeBoundary b; b.geometry=job.geometry; b.family=job.family; b.theta=job.theta; b.cause="no_seed"; out->boundaries.append(b); }
    for(const auto &branch:result.value("branches").toArray()) {
        const auto o=branch.toObject();
        for(const auto &v:o.value("points").toArray()) {
            const auto point=v.toObject(); const auto dump=point.value("dump").toString(); if(seen.contains(dump)) continue; seen.insert(dump);
            const auto row=rows.value(dump); RegimePoint p; p.geometry=job.geometry; p.family=job.family; p.theta=job.theta; p.dump=dump;
            p.v=point.value("v").toString().toDouble(); p.cls=point.value("class").toString(); p.energy=point.value("energy").toString().toDouble(); p.negative=point.value("negative").toInt();
            p.signature=row.value("signature").toString(); p.runId=row.value("run_id").toString(); p.freeArea=row.value("free_area").toString().toDouble(); p.wettedArea=row.value("wetted_area").toString().toDouble();
            p.pressure=row.value("pressure").toString().toDouble(); p.lambdaMin=row.value("lambda_min").toString().toDouble(); p.neutral=row.value("neutral").toInt();
            for(const auto &e:row.value("events").toArray()) p.events.append(e.toString());
            out->points.append(p);
        }
        for(const auto &v:o.value("boundaries").toArray()) {
            const auto x=v.toObject(); RegimeBoundary b; b.geometry=job.geometry; b.family=job.family; b.theta=job.theta; b.cause=x.value("cause").toString();
            b.from=x.value("from").toString(); b.to=x.value("to").toString(); b.terminal=x.value("terminal").toBool(); b.vOk=x.value("v_ok").toString().toDouble(); b.vFail=x.value("v_fail").toString().toDouble();
            out->boundaries.append(b);
        }
    }
}
void driveRegimeMap(JobManager &manager,JobHandle &job,QVector<RegimeJob> jobs,int engines,RegimeStep step,std::function<void(RegimeOutcome)> done,std::function<void(const RegimeOutcome &)> partial)
{
    auto d=std::make_shared<Driver>(job); d->manager=&manager; d->jobs=std::move(jobs); d->engines=std::max(1,engines); d->step=std::move(step); d->done=std::move(done); d->partial=std::move(partial);
    std::weak_ptr<Driver> weak=d; job.setCancelHandler([weak] { if(const auto d=weak.lock()) for(const auto &cancel:d->cancels) if(cancel) cancel(); });
    d->pump();
}
bool writeRegimeExistence(SessionManager &s,const QString &folder,const FluidDesign &design,const RegimeSettings &settings,const RegimeOutcome &outcome,QString *why)
{
    return writeTable(s,folder,"points.csv",regimePointsCsv(outcome.points),regimeSidecar("points",design,settings),outcome.complete,false,why)
        && writeTable(s,folder,"boundaries.csv",regimeBoundariesCsv(outcome.boundaries),regimeSidecar("boundaries",design,settings),outcome.complete,false,why);
}
QJsonObject regimeSummary(const QVector<RegimePoint> &points,const QVector<RegimeBoundary> &boundaries,const QString &folder,const QStringList &tables)
{
    QMap<QString,QPair<double,double>> ranges;
    for(const auto &p:points) {
        const auto key=p.geometry+"|"+p.family+"|"+QString::number(p.theta);
        if(!ranges.contains(key)) ranges[key]={p.v,p.v}; else { auto &range=ranges[key]; range.first=std::min(range.first,p.v); range.second=std::max(range.second,p.v); }
    }
    QJsonArray compact; for(auto i=ranges.cbegin();i!=ranges.cend();++i) { const auto parts=i.key().split('|'); compact.append(QJsonObject{{"geometry",parts[0]},{"family",parts[1]},{"theta",parts[2].toDouble()},{"v_min",i.value().first},{"v_max",i.value().second}}); }
    QJsonArray links; for(const auto &name:tables) links.append(link(folder+"/"+name));
    return {{"points",points.size()},{"boundaries",boundaries.size()},{"ranges",compact},{"artifacts",links},{"folder",folder}};
}
bool regimeEnergyStage(SessionManager &s,const QString &folder,const FluidDesign &design,const RegimeSettings &settings,QJsonObject *summary,QString *why)
{
    for(const auto &name:{"points.csv.json","boundaries.csv.json"}) {
        const auto bytes=readFile(s,folder+"/"+name,why); if(!bytes) return false;
        const auto sidecar=QJsonDocument::fromJson(*bytes).object();
        if(sidecar.value("complete")!=QJsonValue(true)) { *why="Existence output is partial"; return false; }
        if(sidecar.value("design_sha256").toString()!=design.sha256Hex()) { *why="Existence output belongs to a different design"; return false; }
    }
    const auto pointBytes=readFile(s,folder+"/points.csv",why); if(!pointBytes) return false;
    const auto boundaryBytes=readFile(s,folder+"/boundaries.csv",why); if(!boundaryBytes) return false;
    auto points=regimePointsFromCsv(*pointBytes); auto boundaries=regimeBoundariesFromCsv(*boundaryBytes);
    QVector<RegimePoint> derivedPoints; QVector<RegimeBoundary> derivedBoundaries;
    for(auto i=settings.derived.cbegin();i!=settings.derived.cend();++i) {
        const auto family=i.value().mid(6); derivedPoints+=splitBranch(points,family,i.key()); derivedBoundaries+=splitBoundaries(points,boundaries,family,i.key());
    }
    QString numeric; const double tie=number(settings.tie,&numeric); if(!numeric.isEmpty()) { *why=numeric; return false; }
    const auto grid=parseNumberList(settings.vFrom+":"+settings.vStep+":"+settings.vTo,why); if(!grid) return false;
    const auto winners=regimeWinners(points+derivedPoints,*grid,tie);
    if(!writeTable(s,folder,"winners.csv",regimeWinnersCsv(winners),regimeSidecar("winners",design,settings),true,true,why)
        || !writeTable(s,folder,"derived-points.csv",regimePointsCsv(derivedPoints),regimeSidecar("derived-points",design,settings),true,true,why)
        || !writeTable(s,folder,"derived-boundaries.csv",regimeBoundariesCsv(derivedBoundaries),regimeSidecar("derived-boundaries",design,settings),true,true,why)) return false;
    *summary=regimeSummary(points+derivedPoints,boundaries+derivedBoundaries,folder,{"winners.csv","derived-points.csv","derived-boundaries.csv"}); (*summary)["winners"]=winners.size();
    return true;
}
QJsonObject regimeMapSchema()
{
    return objectSchema({{"design",prop("object","Full design document")},{"settings",prop("object","Regime settings, default the design's regime block")},{"engines",prop("integer","Concurrent engines, default the budget's")},
        {"output",prop("string","Project-relative output folder, default runs/regime-<time>")},{"existence",prop("string","Finished existence folder, for the energy stage")}},{"design"});
}
static RegimeStart refused(const QString &why) { return {RegimeStart::Refused,failure(why),{}}; }

RegimeStart startRegimeMap(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs,const QJsonObject &a,ToolContext ctx)
{
    QString why; if(!validateArgs(regimeMapSchema(),a,&why)) { return refused(why); }
    const auto design=FluidDesign::fromJson(a.value("design").toObject(),&why); if(!design) { return refused(why); }
    auto settings=design->regime; if(a.contains("settings")) { const auto parsed=RegimeSettings::fromJson(a.value("settings").toObject(),&why); if(!parsed) { return refused(why); } settings=*parsed; }
    const auto resolve=[&](const QString &path) { return QDir::fromNativeSeparators(sessions.policy.resolve(path,sessions.project)); };
    if(settings.stage=="energy") {
        if(!a.contains("existence")) { return refused("The energy stage needs a finished existence folder"); }
        QJsonObject summary; if(!regimeEnergyStage(sessions,resolve(a.value("existence").toString()),*design,settings,&summary,&why)) { return refused(why); }
        return {RegimeStart::Completed,{summary,"Regime winners written",{},false},{}};
    }
    const auto items=regimeJobs(settings,&why); if(!why.isEmpty()) { return refused(why); }
    if(items.isEmpty()) { return refused("No regime jobs: name at least one family"); }
    for(const auto &family:settings.families) { const auto *f=design->feature(family); if(!f || f->kind!=FeatureKind::FluidShape) { return refused("Family must be a FluidShape id: "+family); } }
    const double estimate=regimeEstimate(settings,items.size(),&why); if(!why.isEmpty()) { return refused(why); }
    if(estimate>sessions.policy.budget.sweepPoints) { return {RegimeStart::NeedsConfirmation,{{{"needs_confirmation",true},{"kind","over_budget"},{"estimate",estimate}},"Regime map exceeds the sweep-point budget",{},true},{}}; }
    if(jobs.runtimeSeconds()>=sessions.policy.budget.jobHours*3600) { return {RegimeStart::NeedsConfirmation,{{{"needs_confirmation",true},{"kind","over_budget"}},"Project job-hour budget exhausted",{},true},{}}; }
    const int engines=std::min(a.value("engines").toInt(sessions.policy.budget.engines),sessions.policy.budget.engines);
    if(engines<1) { return refused("At least one engine required"); }
    const auto folder=resolve(a.value("output").toString("runs/regime-"+QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss")));
    if(!sessions.policy.canWrite(folder+"/points.csv",&why)) { return refused(why); }
    if(QFileInfo::exists(folder+"/points.csv")) { return {RegimeStart::NeedsConfirmation,{{{"needs_confirmation",true},{"kind","overwrite"}},"Existing regime output requires confirmation",{},true},{}}; }
    QString numeric; const double from=number(settings.vFrom,&numeric),to=number(settings.vTo,&numeric),step=number(settings.vStep,&numeric),minimum=number(settings.vMinStep,&numeric);
    QStringList disabled; for(auto i=settings.events.cbegin();i!=settings.events.cend();++i) if(!i.value()) disabled.append(i.key());
    const FluidDesign source=*design;
    const auto id=jobs.start("regime_map",{},[&tools,&sessions,&pool,&jobs,items,engines,settings,source,folder,from,to,step,minimum,disabled,ctx](JobHandle &h) {
        h.engineSeconds=[&h] { return h.elapsedSeconds(); };
        // Each existence job holds a source worker and a point worker (and the interactive
        // host generates at most two designs at once), so engines/2 jobs run together.
        driveRegimeMap(jobs,h,items,std::max(1,engines/2),[&tools,&sessions,&pool,&jobs,&h,settings,source,from,to,step,minimum,disabled,ctx](const RegimeJob &item,RegimeProgress progress,std::function<void(QJsonObject,QString)> done)->std::function<void()> {
            QJsonObject spec{{"family",item.family},{"theta",item.theta}}; if(!settings.geometryParameter.isEmpty()) spec["geometry"]=QJsonObject{{settings.geometryParameter,item.geometry}};
            QString why; const auto prepared=existenceDesign(source,spec,&why); if(!prepared) { done({},why); return {}; }
            ExistenceJob job; job.design=*prepared; job.spec=spec; job.family=item.family; job.split=item.split; job.normalized=!source.reportScales.isDefault(); job.disabledEvents=disabled;
            job.plan.seeds=item.seeds; job.plan.directions={1,-1}; job.plan.settings.vMin=from; job.plan.settings.vMax=to; job.plan.settings.step=step; job.plan.settings.minStep=minimum; job.plan.maximum=sessions.policy.budget.sweepPoints;
            job.plan.progress=progress;
            return runExistenceJob(tools,sessions,pool,jobs,h,job,ctx,done);
        },[&sessions,&h,settings,source,folder](RegimeOutcome outcome) {
            QString why; if(!writeRegimeExistence(sessions,folder,source,settings,outcome,&why)) { h.fail(why,failure(why).structured); return; }
            QFile::remove(folder+"/live-points.csv");   // D-243: points.csv replaces the live copy
            auto summary=regimeSummary(outcome.points,outcome.boundaries,folder,{"points.csv","boundaries.csv"}); summary["complete"]=outcome.complete; summary["failures"]=outcome.failures;
            if(h.cancelled()) h.fail("Cancelled",summary); else h.finish(summary);
        },[&sessions,folder](const RegimeOutcome &outcome) {
            // D-243: the points so far, for the map's live point-type view. Not a result table:
            // no sidecar, and points.csv (written when the run ends) is the only record.
            QString why; writeStudyFile(sessions,folder+"/live-points.csv",regimePointsCsv(outcome.points),true,&why);
        });
    });
    return {RegimeStart::Queued,{jobJson(*jobs.status(id),true),"Regime map queued",{},false},id};
}

void runRegimeMap(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs,const QJsonObject &a,ToolContext ctx,std::function<void(ToolResult)> reply)
{
    reply(startRegimeMap(tools,sessions,pool,jobs,a,ctx).result);
}
}

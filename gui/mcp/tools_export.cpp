#include "tools_export.h"
#include "tools_study.h"
#include "tools_core.h"
#include "sessions.h"
#include "runstore.h"
#include "jobs.h"
#include "schema.h"
#include "../actions.h"
#include <QCryptographicHash>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>
#include <cmath>
namespace Mcp {
namespace {
ToolResult failure(const QString &why) { return {{{"error",why},{"needs_confirmation",why=="overwrite" || why=="over_budget"},{"kind",why}},why,{},true}; }
QByteArray cell(QJsonValue v) {
    QString text=v.isString()?v.toString():v.isArray()?QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact)):v.isObject()?QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact)):v.isBool()?(v.toBool()?"true":"false"):v.isDouble()?QString::number(v.toDouble(),'g',17):QString();
    text.replace('"',"\"\""); return ('"'+text+'"').toUtf8();
}
QJsonObject link(const QString &path,const QString &mime) { return {{"type","resource_link"},{"uri",QUrl::fromLocalFile(path).toString()},{"name",QFileInfo(path).fileName()},{"mimeType",mime}}; }
QString unit(const QString &c) { return c=="coordinates" || c=="length"?"model_length":c=="area"?"model_length^2":c=="volume" || c=="target_volume" || c=="volconst"?"model_length^3":c=="pressure"?"engine_pressure":c=="density"?"engine_density":c=="boundary_parameters"?"engine_parameter":"1"; }
}
ToolResult writeExportTable(SessionManager &s,const QString &name,const QString &tableName,const QJsonObject &data,QJsonObject provenance,bool overwrite)
{
    if(!QRegularExpression("^[A-Za-z0-9][A-Za-z0-9_.-]{0,100}$").match(name).hasMatch() || !QStringList{"bodies","walls","moments","vertices","facets"}.contains(tableName)) return failure("Invalid export name or table");
    const QString path=QDir(s.project).filePath("data/tables/"+name+"-"+tableName+".csv"); QString why;
    for(const auto &file:{path,path+".json"}) { if(!s.policy.canWrite(file,&why)) return failure(why); if(QFileInfo::exists(file) && !overwrite) return failure("overwrite"); }
    const auto columns=data.value("columns").toArray(),rows=data.value("rows").toArray(); const auto units=data.value("units").toObject();
    QByteArray bytes;
    for(int i=0;i<columns.size();++i) { if(i) bytes+=','; const auto c=columns[i].toString(); bytes+=cell(c+" ["+units.value(c).toString("unspecified")+"]"); } bytes+="\r\n";
    for(const auto &v:rows) { const auto row=v.toArray(); if(row.size()!=columns.size()) return failure("Malformed export row"); for(int i=0;i<row.size();++i) { if(i) bytes+=','; bytes+=cell(row[i]); } bytes+="\r\n"; }
    provenance["columns"]=columns; provenance["units"]=units; provenance["rows"]=rows.size(); provenance["time"]=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    provenance["csv_sha256"]=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
    if(!writeStudyFiles(s,{{path,bytes},{path+".json",QJsonDocument(provenance).toJson()}},overwrite,&why)) return failure(why);
    return {{{"table",tableName},{"rows",rows.size()},{"file",path},{"sidecar",path+".json"}},"Table exported",{link(path,"text/csv"),link(path+".json","application/json")},false};
}
namespace {
struct ExportExecution:std::enable_shared_from_this<ExportExecution> {
    ToolRegistry &tools; SessionManager &s; EnginePool &pool; JobManager &jobs; JobHandle &h;
    QPointer<SessionManager> owner; QPointer<JobManager> manager; QPointer<Workspace> w;
    QJsonObject args,full,state,meta; QJsonArray files,links,warnings,rows; QStringList tables; QString sid,ownedId,workId;
    RunStore store; ToolContext ctx; int index=0,offset=0,scanned=0; qint64 generation=-1,revision=-1; bool replay=false;
    ExportExecution(ToolRegistry &t,SessionManager &sessions,EnginePool &p,JobManager &j,JobHandle &job):tools(t),s(sessions),pool(p),jobs(j),h(job),owner(&s),manager(&j),store(s.project) {}
    bool live() const { return owner && manager; }
    void finish(ToolResult r={}) {
        if(!live()) return;
        if(r.isError) {
            // FIX-241: tables written before the failure stay, so name them.
            if(!files.isEmpty()) { r.structured["files"]=files; r.structured["warnings"]=warnings; r.structured["artifacts"]=links; }
            // Keep the confirmation request a budget stop put on the job.
            if(h.budgetCancelled()) { r.structured.remove("needs_confirmation"); r.structured.remove("kind"); }
        }
        auto self=shared_from_this(); auto publish=[self,r] {
            if(!self->live()) return;
            if(!self->workId.isEmpty()) { auto status=self->store.readJson(self->workId,"status.json"); if(status) { (*status)["elapsed_s"]=self->h.elapsedSeconds(); (*status)["status"]=self->h.cancelled()?"cancelled":r.isError?"failed":"ok"; if(!self->store.writeArtifact(self->workId,"status.json",QJsonDocument(*status).toJson(),true)) { self->h.fail(self->store.error(),{{"files",self->files},{"warnings",self->warnings},{"artifacts",self->links}}); return; } } }
            if(r.isError) self->h.fail(r.summary,r.structured);
            else self->h.finish({{"files",self->files},{"warnings",self->warnings},{"artifacts",self->links}});
        };
        if(!ownedId.isEmpty() && w) { QObject::connect(w.data(),&QObject::destroyed,owner.data(),publish); s.close(ownedId); ownedId.clear(); }
        else publish();
    }
    void start() {
        if(!live()) return;
        QString folder; workId=store.create("export_data",&folder); if(workId.isEmpty()) { finish(failure(store.error())); return; }
        if(args.contains("run")) {
            const auto id=args.value("run").toString(); auto status=store.readJson(id,"status.json");
            if(!status || status->value("status")!="ok") { finish(failure("Run is unavailable or unsuccessful")); return; }
            for(const auto &name:{"model.fe","run.cmd","results.json","transcript.txt"}) if(store.artifactHash(id,name)!=status->value(QString(name)+"_sha256").toString()) { finish(failure("Run evidence hash mismatch")); return; }
            auto result=store.readJson(id,"results.json"); if(!result) { finish(failure(store.error())); return; } full=*result; state=full.value("engine_state").toObject();
            meta={{"run",id},{"engine_build",status->value("engine_build")},{"design_sha256",status->value("design_sha256")}};
            replay=tables.contains("vertices") || tables.contains("facets");
            if(!replay) { next(); return; }
            QString why;
            for(const auto &name:{"model.fe","run.cmd"}) if(!store.copyArtifact(workId,name,store.artifactPath(id,name)) || store.artifactHash(workId,name)!=status->value(QString(name)+"_sha256").toString()) { finish(failure("Cannot freeze intact run source")); return; }
            auto *raw=pool.acquire(&why); if(!raw) { finish(failure(why.startsWith("budget:")?"over_budget":why)); return; }
            w=raw; sid=s.addWorkspace(raw); ownedId=sid;
            if(raw->engineBuild()!=meta.value("engine_build")) { finish(failure("Replay engine build differs from recorded run")); return; }
            if(!raw->loadModel(store.artifactPath(workId,"model.fe"),&why)) { finish(failure(why)); return; }
            auto self=shared_from_this(); awaitStudyReady(s,raw,ctx,[self](QString why) {
                if(!self->live()) return;
                if(!why.isEmpty()) { self->finish(failure(why)); return; }
                runWorkspaceCommand(self->s,self->sid,"read "+Actions::quoteString(self->store.artifactPath(self->workId,"run.cmd")),self->ctx,[self](const ToolResult &r) {
                    if(!self->live()) return;
                    if(r.isError || !self->w) { self->finish(r.isError?r:failure("Worker closed")); return; }
                    self->w->queryNumericalState([self](QJsonObject state,QString why) {
                        if(!self->live()) return;
                        bool a=false,b=false; const double expected=self->full.value("engine_energy").toString().toDouble(&a),actual=state.value("total_energy").toString().toDouble(&b);
                        if(!why.isEmpty() || !a || !b || !std::isfinite(actual) || std::abs(actual-expected)>1e-12*std::max(std::abs(expected),1e-30)) { self->finish(failure("Replay energy mismatch or unavailable")); return; }
                        self->generation=self->w->generation(); self->revision=self->w->revision(); self->next();
                    });
                },self->s.policy.budget.jobHours*3600);
            }); return;
        }
        sid=args.value("session").toString(); w=s.find(sid); if(!w || w->busy()) { finish(failure("Unknown or busy session")); return; }
        generation=w->generation(); revision=w->revision(); meta={{"session",sid},{"engine_build",w->engineBuild()},{"model_generation",QString::number(generation)},{"state_revision",QString::number(revision)}};
        auto self=shared_from_this(); w->queryNumericalState([self](QJsonObject state,QString why) {
            if(!self->live()) return;
            if(!why.isEmpty() || !self->stable()) { self->finish(failure(why.isEmpty()?"Session changed during state read":why)); return; }
            self->state=state;
            if(!self->tables.contains("walls")) { self->next(); return; }
            const auto *tool=self->tools.find("results_get"); if(!tool) { self->finish(failure("Enable design toolset for wall results")); return; }
            tool->handler({{"session",self->sid},{"precision","full"}},self->ctx,[self](const ToolResult &r) {
                if(!self->live()) return;
                if(r.isError || !self->w || self->w->generation()!=self->generation) { self->finish(r.isError?r:failure("Source changed during report")); return; }
                self->full=r.structured;
                self->w->queryNumericalState([self](QJsonObject state,QString why) { if(!self->live()) return; if(!why.isEmpty() || !self->w || self->w->generation()!=self->generation) { self->finish(failure("Source changed or unavailable after report")); return; } self->state=state; self->revision=self->w->revision(); self->meta["state_revision"]=QString::number(self->revision); self->next(); });
            });
        });
    }
    bool stable() const { return w && !w->busy() && w->generation()==generation && w->revision()==revision; }
    void next() {
        if(!live()) return;
        if(h.cancelled()) { finish(failure("Cancelled")); return; }
        if(!sid.isEmpty() && !stable()) { finish(failure("Session changed during export")); return; }
        if(index>=tables.size()) { finish(); return; }
        const auto name=tables[index];
        if(name=="vertices" || name=="facets") { offset=0; scanned=0; rows={}; page(); return; }
        QJsonObject data;
        if(full.value(name).isObject()) {
            if(full.value("tables_in_file").toBool()) { finish(failure("This source keeps oversized physical tables in its linked full report CSV")); return; }
            data=full.value(name).toObject();
        }
        else if(name=="bodies") {
            if(state.value("detail_truncated").toBool()) { finish(failure("Published body table is truncated")); return; }
            QJsonArray bodyRows; for(const auto &v:state.value("bodies").toArray()) { const auto b=v.toObject(); bodyRows.append(QJsonArray{b.value("id"),b.value("ordinal"),b.value("volume"),b.value("target_volume"),b.value("pressure")}); }
            data={{"columns",QJsonArray{"id","ordinal","volume","target_volume","pressure"}},{"units",QJsonObject{{"id","1"},{"ordinal","1"},{"volume","model_length^3"},{"target_volume","model_length^3"},{"pressure","engine_pressure"}}},{"rows",bodyRows}};
        } else if(name=="moments") {
            if(state.value("detail_truncated").toBool()) { finish(failure("Published moments are truncated")); return; }
            QJsonArray moments; for(const auto &v:state.value("quantities").toArray()) { const auto q=v.toObject(); if(q.value("name").toString().startsWith("moment_")) moments.append(QJsonArray{q.value("name"),q.value("value")}); }
            data={{"columns",QJsonArray{"quantity","value"}},{"units",QJsonObject{{"quantity","1"},{"value","engine_quantity"}}},{"rows",moments}};
        } else { finish(failure("Requested table is unavailable in this source")); return; }
        save(data);
    }
    void page() {
        if(!live()) return;
        if(h.cancelled() || !stable()) { finish(failure("Cancelled or session changed during export")); return; }
        auto self=shared_from_this(); w->queryElements({{"type",tables[index]=="vertices"?"vertex":"facet"},{"offset",QString::number(offset)},{"limit",QString::number(qMin(200,200000-scanned))}},[self](QJsonObject page,QString why) {
            if(!self->live()) return;
            if(self->h.cancelled()) { self->finish(failure("Cancelled")); return; } // FIX-240: stopped while this page was outstanding
            if(!why.isEmpty() || !self->stable()) { self->finish(failure(why.isEmpty()?"Session changed during element page":why)); return; }
            const auto batch=page.value("elements").toArray(); if(batch.size()>200) { self->finish(failure("Oversized element page")); return; }
            self->scanned+=batch.size();
            if(self->scanned>200000) { self->finish(failure("Element row bound exceeded")); return; }
            for(const auto &v:batch) if(self->matches(v.toObject())) self->rows.append(v);
            const bool more=page.value("more").toBool(); bool ok=false; const auto next=page.value("next_offset").toString().toInt(&ok);
            if(more && (!ok || next<=self->offset)) { self->finish(failure("Element page failed to advance")); return; }
            if(more && self->scanned<200000) { self->offset=next; QTimer::singleShot(0,self->owner.data(),[self] { self->page(); }); return; }
            if(more) self->warnings.append("Element scan stopped at 200000 rows");
            QSet<QString> names; for(const auto &v:self->rows) for(const auto &c:v.toObject().keys()) names.insert(c);
            auto columns=names.values(); columns.sort(); if(columns.isEmpty()) columns={"id"}; QJsonObject units; for(const auto &c:columns) units[c]=unit(c);
            QJsonArray dataRows; for(const auto &v:self->rows) { QJsonArray row; for(const auto &c:columns) row.append(v.toObject().value(c)); dataRows.append(row); }
            self->save({{"columns",QJsonArray::fromStringList(columns)},{"units",units},{"rows",dataRows}});
        });
    }
    bool matches(const QJsonObject &row) const { const auto where=args.value("where").toObject(); for(auto it=where.begin();it!=where.end();++it) if(row.value(it.key())!=it.value()) return false; return true; }
    void save(QJsonObject data) {
        if(args.contains("where")) { QJsonArray filtered; const auto columns=data.value("columns").toArray(); for(const auto &v:data.value("rows").toArray()) { const auto row=v.toArray(); QJsonObject item; for(int i=0;i<columns.size();++i) item[columns[i].toString()]=row[i]; if(matches(item)) filtered.append(row); } data["rows"]=filtered; }
        auto provenance=meta; provenance["warnings"]=warnings; const auto r=writeExportTable(s,args.value("name").toString(),tables[index],data,provenance,args.value("overwrite").toBool());
        if(r.isError) { finish(r); return; }
        files.append(r.structured); for(const auto &v:r.extraContent) links.append(v); ++index; h.setProgress(index,tables.size(),"Tables exported"); auto self=shared_from_this(); QTimer::singleShot(0,owner.data(),[self] { self->next(); });
    }
};
}
void registerExportTools(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs)
{
    ToolSpec t; t.name="export_data"; t.title=t.name; t.toolset="jobs";
    t.description="Export full-precision CSV tables with unit headers and provenance sidecars; long exports return a job.";
    t.inputSchema=objectSchema({{"session",prop("string",{})},{"run",prop("string",{})},{"tables",prop("array",{})},{"where",prop("object",{})},{"name",prop("string",{})},{"overwrite",prop("boolean",{})}}, {"tables","name"});
    t.outputSchema={{"type","object"}};
    t.handler=[&tools,&sessions,&pool,&jobs](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        if(a.contains("session")==a.contains("run") || a.value("tables").toArray().isEmpty() || !QRegularExpression("^[A-Za-z0-9][A-Za-z0-9_.-]{0,100}$").match(a.value("name").toString()).hasMatch()) { reply(failure("Choose one source, tables and a safe file stem")); return; }
        QStringList tables; QString why;
        for(const auto &v:a.value("tables").toArray()) {
            if(!v.isString() || !QStringList{"bodies","walls","moments","vertices","facets"}.contains(v.toString()) || tables.contains(v.toString())) { reply(failure("Unknown or duplicate table")); return; }
            tables.append(v.toString());
            const auto path=QDir(sessions.project).filePath("data/tables/"+a.value("name").toString()+"-"+v.toString()+".csv");
            for(const auto &file:{path,path+".json"}) { if(!sessions.policy.canWrite(file,&why)) { reply(failure(why)); return; } if(QFileInfo::exists(file) && !a.value("overwrite").toBool()) { reply(failure("overwrite")); return; } }
        }
        const auto id=jobs.start("export_data",a.value("session").toString(),[&tools,&sessions,&pool,&jobs,a,tables,ctx](JobHandle &h) {
            auto run=std::make_shared<ExportExecution>(tools,sessions,pool,jobs,h); run->args=a; run->tables=tables; run->store.diskGb=sessions.policy.budget.diskGb; run->ctx=ctx; std::weak_ptr<ExportExecution> weak=run;
            run->ctx.jobUsage=true;
            run->ctx.cancelled=[weak] { const auto r=weak.lock(); return !r || r->h.cancelled(); }; h.setCancelHandler([weak] { if(const auto r=weak.lock()) if(r->w && !r->ownedId.isEmpty()) r->w->cancel(); }); run->start();
        });
        jobs.wait(id,15000,[reply](JobRecord r) {
            if(jobTerminal(r.state)) {
                // FIX-242: a job that ends inside the first wait names its id and state too.
                auto result=r.result; result["id"]=r.id; result["state"]=r.state;
                if(r.state=="done") { reply({result,"Export done",result.value("artifacts").toArray(),false}); return; }
                if(!result.contains("error")) result["error"]=r.message;
                const int kept=result.value("files").toArray().size();
                QString text="Export "+r.state+": "+result.value("error").toString();
                if(kept) text+=QString("\n%1 table%2 already written; see files").arg(kept).arg(kept==1?"":"s");
                reply({result,text,result.value("artifacts").toArray(),true});
            } else reply({jobJson(r,true),"Export running; use job_wait",{},false});
        });
    }; tools.add(t);
}
}

#include "tools_research.h"
#include "tools_study.h"
#include "sessions.h"
#include "runstore.h"
#include "schema.h"
#include "../research/project.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QUuid>
#include <QUrl>
namespace Mcp {
namespace {
ToolResult failure(const QString &why) { return {{{"error",why}},why,{},true}; }
ToolResult confirm(const QString &kind) { return {{{"needs_confirmation",true},{"kind",kind}},"User confirmation required: "+kind,{},true}; }
QJsonObject link(const QString &path,const QString &mime="application/json") { return {{"type","resource_link"},{"uri",QUrl::fromLocalFile(path).toString()},{"name",QFileInfo(path).fileName()},{"mimeType",mime}}; }
bool inside(SessionManager &s,const QString &root,const QString &path,bool write,QString *why) {
    Policy local; local.addRoot(root,write);
    return (write?local.canWrite(path,why):local.canRead(path,why)) && (write?s.policy.canWrite(path,why):s.policy.canRead(path,why));
}
std::optional<QJsonObject> read(SessionManager &s,const QString &root,const QString &path,QString *why) {
    if(!inside(s,root,path,false,why)) return {};
    QFile file(path); if(!file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024) { *why="Cannot read bounded JSON file"; return {}; }
    QJsonParseError error; const auto doc=QJsonDocument::fromJson(file.readAll(),&error);
    if(error.error!=QJsonParseError::NoError || !doc.isObject()) { *why="Invalid JSON object: "+error.errorString(); return {}; } return doc.object();
}
QJsonObject targetJson(const Research::Target &t) { auto result=t.original; result["id"]=t.id; result["status"]=t.status; return result; }
QJsonObject runJson(const RunStore &store,const RunRecord &r)
{
    QJsonObject row{{"run_id",r.id},{"time",r.time},{"target",r.target},{"kind",r.kind},{"design_sha256",r.designSha256},{"params",r.paramsJson},{"engine_build",r.engineBuild},{"schedule",r.schedule},{"coefficient",r.coefficient},{"energy",r.energy},{"status",r.status},{"replay",r.replay},{"converged",r.converged}};
    const auto evidence=store.replayEvidence(r); for(auto e=evidence.begin();e!=evidence.end();++e) row[e.key()]=e.value();
    return row;
}
QString json(const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Indented)); }
QString cell(QString text) { return text.replace('|',"\\|").replace('\n',' '); }
}
void registerResearchTools(ToolRegistry &tools,ResourceRegistry &resources,SessionManager &sessions,std::function<bool(const QString &)> approveRoot)
{
    const auto project=prop("string","Explicit project path; defaults to fixed startup project"),id=prop("string","Target or record ID"),overwrite=prop("boolean","Explicit approval to update an existing file");
    const QMap<QString,QJsonObject> inputs{
        {"project_open",objectSchema({{"path",prop("string","Existing project directory")}}, {"path"})},
        {"project_create",objectSchema({{"path",prop("string","New project directory")},{"title",prop("string","Project title")}}, {"path","title"})},
        {"target_list",objectSchema({{"project",project},{"status",prop("string","Status filter")},{"tool",prop("string","Producer filter")}}, {})},
        {"target_get",objectSchema({{"project",project},{"id",id}}, {"id"})},
        {"target_evaluate",objectSchema({{"project",project},{"id",id},{"overwrite",overwrite}}, {"id"})},
        {"assumption_add",objectSchema({{"project",project},{"id",id},{"text",prop("string","Assumption text")},{"affects",prop("array","Affected target IDs")},{"overwrite",overwrite}}, {"text"})},
        {"discrepancy_add",objectSchema({{"project",project},{"id",id},{"title",prop("string","Discrepancy title")},{"finding",prop("string","Observed mismatch")},{"plan",prop("string","Resolution plan")},{"evidence",prop("array","Evidence references")},{"overwrite",overwrite}}, {"title","finding"})},
        {"discrepancy_update",objectSchema({{"project",project},{"id",id},{"status",enumProp({"open","resolved","closed"},"Recorded discrepancy status")},{"evidence",prop("array","Appended evidence references")},{"overwrite",overwrite}}, {"id","status","evidence"})},
        {"ledger_query",objectSchema({{"project",project},{"target",id},{"kind",prop("string","Run kind")},{"last",prop("integer","Maximum rows,1..200")}}, {})},
        {"figure_register",objectSchema({{"project",project},{"target",id},{"files",prop("array","Existing project figure files")},{"overwrite",overwrite}}, {"target","files"})},
        {"report_build",objectSchema({{"project",project},{"format",enumProp({"md","html"},"Report format")},{"overwrite",overwrite}}, {"format"})}
    };
    const QMap<QString,QString> descriptions{
        {"project_open","Validate a research project without changing the startup project or allowed roots."},
        {"project_create","Create a new research project inside an authorized writable root."},
        {"target_list","List research targets with status and producer filters."}, {"target_get","Read a target's published references, gate and recorded status."},
        {"target_evaluate","Evaluate result-file evidence against every required gate and persist computed status. Human review and trace approvals remain user owned."},
        {"assumption_add","Append a named assumption and its affected targets."}, {"discrepancy_add","Append a discrepancy with evidence and a resolution plan."},
        {"discrepancy_update","Append discrepancy evidence and update its recorded resolution status."}, {"ledger_query","Read bounded run-ledger rows with full engine decimals and provenance."},
        {"figure_register","Register existing project figure files without approving an overlay."}, {"report_build","Build a report from target result files, gates, assumptions, discrepancies and run provenance."}
    };
    for(auto input=inputs.begin();input!=inputs.end();++input) {
        ToolSpec t; t.name=input.key(); t.title=t.name; t.toolset="research"; t.description=descriptions[t.name]; t.inputSchema=input.value(); t.outputSchema={{"type","object"}};
        const auto name=t.name; const auto schema=t.inputSchema; t.readOnly=name=="target_list" || name=="target_get" || name=="ledger_query"; t.destructive=!t.readOnly && name!="project_open";
        t.handler=[&sessions,name,schema,approveRoot](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
            QString why; if(!validateArgs(schema,a,&why)) { reply(failure(why)); return; } if(ctx.cancelled()) { reply(failure("Cancelled")); return; }
            const auto directory=sessions.policy.resolve(a.value(name.startsWith("project_")?"path":"project").toString(sessions.project),sessions.project);
            const auto manifest=QDir(directory).filePath("research.json");
            if(name=="project_open" || name=="project_create") {
                if(!sessions.policy.canWrite(directory,&why)) {
                    if(!approveRoot || !approveRoot(directory)) { reply(confirm("project_root")); return; }
                    sessions.policy.addRoot(directory,true);
                    if(!sessions.policy.canWrite(directory,&why)) { reply(failure(why)); return; }
                }
            }
            if(name=="project_create") {
                if(!inside(sessions,directory,manifest,true,&why)) { reply(failure(why)); return; }
                if(QFileInfo::exists(manifest)) { reply(failure("Project exists; use project_open")); return; }
                const auto ledger=QDir(directory).filePath("runs/ledger.csv");
                if(!inside(sessions,directory,ledger,true,&why) || QFileInfo::exists(ledger)) { reply(failure("Cannot create project over an existing/unauthorized ledger")); return; }
                if(a["title"].toString().trimmed().isEmpty()) { reply(failure("Project title required")); return; }
                Research::Project p; p.directory=directory; p.id=QFileInfo(directory).fileName(); p.title=a["title"].toString();
                p.budget={{"engines",sessions.policy.budget.engines},{"job_hours",sessions.policy.budget.jobHours},{"disk_gb",sessions.policy.budget.diskGb},{"sweep_points",sessions.policy.budget.sweepPoints}};
                for(const auto &folder:QStringList{"designs","runs","data/inputs","data/results","data/tables","matlab","figures","reports","source"}) {
                    const auto path=QDir(directory).filePath(folder); if(!inside(sessions,directory,path,true,&why) || !QDir().mkpath(path)) { reply(failure("Cannot create project folder: "+why)); return; }
                }
                p.original={{"kind","evolver-research-project"},{"format_version",1},{"id",p.id},{"title",p.title},{"source",p.source},{"budget",p.budget},{"assumptions",p.assumptions},{"discrepancies",p.discrepancies},{"targets",QJsonArray{}}};
                const auto bytes=QJsonDocument(p.original).toJson();
                if(!writeStudyFile(sessions,manifest,bytes,false,&why,directory)) { reply(why=="over_budget"?confirm(why):failure(why)); return; }
                if(!inside(sessions,directory,ledger,true,&why) || !writeStudyFile(sessions,ledger,"run_id,time,target,kind,design_sha256,params,engine_build,schedule,coefficient,energy,converged,status,replay\r\n",false,&why,directory)) { reply(failure(why)); return; }
                reply({{{"project",directory},{"id",p.id}},"Research project created",QJsonArray{link(manifest)},false}); return;
            }
            if(!inside(sessions,directory,manifest,false,&why)) { reply(failure(why)); return; }
            auto p=Research::loadProject(directory,&why); if(!p) { reply(failure(why)); return; }
            if(name=="project_open") { reply({{{"project",directory},{"id",p->id},{"title",p->title},{"target_count",p->targets.size()}},"Research project opened",QJsonArray{link(manifest)},false}); return; }
            if(name=="target_list") {
                QJsonArray rows; int count=0; for(const auto &target:p->targets) if((!a.contains("status") || a["status"]==target.status) && (!a.contains("tool") || a["tool"]==target.tool)) { ++count; if(rows.size()<200) rows.append(QJsonObject{{"id",target.id},{"chapter",target.chapter},{"tool",target.tool},{"status",target.status},{"what",target.what.left(256)}}); }
                if(QJsonDocument(rows).toJson(QJsonDocument::Compact).size()>65536) rows={};
                reply({{{"project",directory},{"targets",rows},{"count",count},{"more",count>rows.size()}},"Research targets",QJsonArray{link(manifest)},false}); return;
            }
            if(name=="ledger_query") {
                const int last=a["last"].toInt(10); const auto ledger=QDir(directory).filePath("runs/ledger.csv");
                if(last<1 || last>200 || !inside(sessions,directory,ledger,false,&why)) { reply(failure("Invalid ledger range/path: "+why)); return; }
                RunStore store(directory); QJsonArray rows; for(const auto &r:store.query(a["target"].toString(),a["kind"].toString(),last)) rows.append(runJson(store,r));
                if(!store.error().isEmpty()) { reply(failure(store.error())); return; }
                const int count=rows.size(); const bool large=QJsonDocument(rows).toJson(QJsonDocument::Compact).size()>65536; if(large) rows={};
                reply({{{"runs",rows},{"count",count},{"rows_in_file",large},{"units",QJsonObject{{"energy","engine_energy"}}}},"Run ledger",QJsonArray{link(ledger,"text/csv")},false}); return;
            }
            Research::Target *target=nullptr; for(auto &v:p->targets) if(v.id==a.value(name=="figure_register"?"target":"id").toString()) target=&v;
            if(name=="target_get") {
                if(!target) { reply(failure("Unknown target")); return; } const auto object=targetJson(*target);
                reply({QJsonDocument(object).toJson(QJsonDocument::Compact).size()>65536?QJsonObject{{"id",target->id},{"in_file",true}}:object,"Research target",QJsonArray{link(manifest)},false}); return;
            }
            if(name=="report_build") {
                QMap<QString,QJsonObject> results; QMap<QString,Research::Evaluation> evaluations;
                for(const auto &v:p->targets) {
                    if(v.result.isEmpty()) { evaluations[v.id]={"not_started","result path absent"}; continue; }
                    const auto path=QDir(directory).filePath(v.result);
                    if(!inside(sessions,directory,path,false,&why)) { reply(failure(why)); return; }
                    if(!QFileInfo::exists(path)) { evaluations[v.id]={"not_started","result file absent"}; continue; }
                    const auto result=read(sessions,directory,path,&why); if(!result) { reply(failure(why)); return; }
                    results[v.id]=*result; evaluations[v.id]=Research::evaluateTarget(v,*result);
                }
                QString text="# "+p->title+"\n\n| Target | Status | Gate |\n| --- | --- | --- |\n";
                for(const auto &v:p->targets) text+="| "+cell(v.id)+" | "+cell(evaluations[v.id].status)+" | "+cell(v.gate.kind)+" |\n";
                for(const auto &v:p->targets) {
                    text+="\n## "+v.id+"\n\n"+v.what+"\n\nPublished:\n```json\n"+json(v.published)+"```\nGate:\n```json\n"+json(v.original["gate"].toObject())+"```\nReplicated evidence:\n";
                    if(results.contains(v.id)) text+="```json\n"+json(results[v.id])+"```\nEvaluation: "+evaluations[v.id].status+" ("+evaluations[v.id].detail+")\n";
                    else text+="NOT RUN: "+evaluations[v.id].detail+".\n";
                }
                text+="\n## Assumptions\n```json\n"+QString::fromUtf8(QJsonDocument(p->assumptions).toJson())+"```\n\n## Discrepancies\n```json\n"+QString::fromUtf8(QJsonDocument(p->discrepancies).toJson())+"```\n\n## Run provenance (latest 200; full ledger linked)\n";
                const auto ledger=QDir(directory).filePath("runs/ledger.csv"); if(!inside(sessions,directory,ledger,false,&why)) { reply(failure(why)); return; }
                RunStore store(directory); QJsonArray runs; for(const auto &r:store.query({},{},200)) runs.append(runJson(store,r)); if(!store.error().isEmpty()) { reply(failure(store.error())); return; }
                text+="```json\n"+QString::fromUtf8(QJsonDocument(runs).toJson())+"```\n";
                QMap<QString,QByteArray> outputs{{QDir(directory).filePath("reports/replication.md"),text.toUtf8()}};
                if(a["format"]=="html") outputs[QDir(directory).filePath("reports/replication.html")]=("<!doctype html><meta charset=\"utf-8\"><title>"+p->title.toHtmlEscaped()+"</title><pre>"+text.toHtmlEscaped()+"</pre>").toUtf8();
                for(auto out=outputs.begin();out!=outputs.end();++out) { if(!inside(sessions,directory,out.key(),true,&why)) { reply(failure(why)); return; } if(QFileInfo::exists(out.key()) && !a["overwrite"].toBool()) { reply(confirm("overwrite")); return; } }
                QList<StudyWrite> group; for(auto out=outputs.begin();out!=outputs.end();++out) group.append({out.key(),out.value()});
                if(!writeStudyFiles(sessions,group,a["overwrite"].toBool(),&why,directory)) { reply(why=="over_budget"?confirm(why):failure(why)); return; }
                QJsonArray files{link(ledger,"text/csv")}; for(auto out=outputs.begin();out!=outputs.end();++out) { files.append(link(out.key(),out.key().endsWith(".html")?"text/html":"text/markdown")); }
                reply({{{"target_count",p->targets.size()},{"files",files}},"Replication report built",files,false}); return;
            }
            if(!inside(sessions,directory,manifest,true,&why)) { reply(failure(why)); return; }
            if(!a["overwrite"].toBool()) { reply(confirm("overwrite")); return; }
            QJsonObject result{{"project",directory}};
            if(name=="target_evaluate") {
                if(!target) { reply(failure("Unknown target")); return; }
                const auto path=QDir(directory).filePath(target->result); if(target->result.isEmpty()) { reply(failure("Target result path absent")); return; }
                const auto evidence=read(sessions,directory,path,&why); if(!evidence) { reply(failure(why)); return; }
                const auto evaluation=Research::evaluateTarget(*target,*evidence); target->status=evaluation.status; result["id"]=target->id; result["status"]=evaluation.status; result["detail"]=evaluation.detail;
            } else if(name=="figure_register") {
                if(!target || a["files"].toArray().isEmpty()) { reply(failure("Target and figure files required")); return; }
                QJsonArray files=target->original["figure_files"].toArray();
                for(const auto &v:a["files"].toArray()) { const auto path=QDir(directory).filePath(v.toString()); if(!v.isString() || v.toString().isEmpty() || !inside(sessions,directory,path,false,&why) || !QFileInfo(path).isFile()) { reply(failure("Invalid figure file: "+why)); return; } if(!files.contains(v)) files.append(v); }
                target->original["figure_files"]=files; result["id"]=target->id; result["file_count"]=files.size();
            } else if(name=="assumption_add" || name=="discrepancy_add") {
                auto &rows=name=="assumption_add"?p->assumptions:p->discrepancies; const auto recordId=a.value("id").toString(QUuid::createUuid().toString(QUuid::Id128));
                for(const auto &v:rows) if(v.toObject()["id"]==recordId) { reply(failure("Duplicate record ID")); return; }
                if(recordId.isEmpty()) { reply(failure("Record ID required")); return; }
                QJsonObject entry{{"id",recordId}}; for(const auto &key:name=="assumption_add"?QStringList{"text","affects"}:QStringList{"title","finding","plan","evidence"}) if(a.contains(key)) entry[key]=a[key];
                if(name=="discrepancy_add") entry["status"]="open";
                rows.append(entry); result["id"]=recordId;
            } else if(name=="discrepancy_update") {
                bool found=false; for(int i=0;i<p->discrepancies.size();++i) { auto entry=p->discrepancies[i].toObject(); if(entry["id"]!=a["id"]) continue; found=true; auto evidence=entry["evidence"].toArray(); for(const auto &v:a["evidence"].toArray()) evidence.append(v); entry["evidence"]=evidence; entry["status"]=a["status"]; p->discrepancies[i]=entry; }
                if(!found) { reply(failure("Unknown discrepancy")); return; } result["id"]=a["id"];
            }
            QFile current(manifest);
            if(!inside(sessions,directory,manifest,true,&why) || !current.open(QIODevice::ReadOnly) || current.size()>16*1024*1024 || current.readAll()!=p->originalBytes) { reply(failure("Manifest changed; reload before updating")); return; } current.close();
            if(!writeStudyFile(sessions,manifest,Research::projectBytes(*p),true,&why,directory)) { reply(why=="over_budget"?confirm(why):failure(why)); return; }
            reply({result,"Research record updated",QJsonArray{link(manifest)},false});
        }; tools.add(t);
    }
    resources.add({"evolver://project/{path}","project","Research project file","Percent-encoded relative startup-project path","application/octet-stream",[&sessions](const QString &uri)->std::optional<QByteArray> {
        const auto relative=QUrl::fromPercentEncoding(uri.mid(QString("evolver://project/").size()).toUtf8()); const auto path=QDir(sessions.project).filePath(relative); QString why;
        if(relative.isEmpty() || QDir::isAbsolutePath(relative) || !inside(sessions,sessions.project,path,false,&why)) return {};
        QFile file(path); if(!file.open(QIODevice::ReadOnly) || file.size()>16*1024*1024) return {}; return file.readAll();
    },true});
}
}

#include "unit.h"
#include "mcp/tools_research.h"
#include "mcp/sessions.h"
#include "research/project.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTemporaryDir>
namespace {
QByteArray readFile(const QString &path) { QFile f(path); if(!f.open(QIODevice::ReadOnly)) return {}; return f.readAll(); }
bool writeFile(const QString &path,QByteArray bytes) { QDir().mkpath(QFileInfo(path).absolutePath()); QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size(); }
}
UNIT_SUITE(mcpResearch)
{
    using namespace Mcp; QTemporaryDir tmp,outside; Policy policy; policy.addRoot(tmp.path(),true); policy.addRoot(outside.path(),false);
    EnginePool pool(policy,[]()->HeadlessWorkspace * { return nullptr; }); SessionManager sessions(pool,policy,tmp.path()); ToolRegistry tools; ResourceRegistry resources; registerResearchTools(tools,resources,sessions);
    u.check(tools.find("project_open") && !tools.find("project_open")->readOnly,"root consent operation is not advertised as read-only");
    const auto fixture=QDir(QFileInfo(QString::fromUtf8(__FILE__)).absolutePath()).filePath("../../research/veal-2026/research.json");
    const auto manifest=QDir(tmp.path()).filePath("research.json"); u.check(writeFile(manifest,readFile(fixture)),"temporary Veal manifest");
    u.check(writeFile(QDir(tmp.path()).filePath("runs/ledger.csv"),"run_id,time,target,kind,design_sha256,params,engine_build,schedule,coefficient,energy,converged,status,replay\n"),"empty compatible ledger");
    auto call=[&](QString name,QJsonObject args=QJsonObject{}) { ToolResult result; const auto *tool=tools.find(name); u.check(bool(tool),"research tool registered"); if(tool) tool->handler(args,{},[&](ToolResult r) { result=r; }); return result; };
    auto r=call("project_open",{{"path",tmp.path()}}); u.check(!r.isError && r.structured["target_count"]==27,"open Veal project");
    r=call("project_open",{{"path",outside.path()}}); u.check(r.isError && r.structured["needs_confirmation"].toBool(),"read-only root cannot become writable through project_open");
    r=call("target_list",{{"tool","matlab"}}); u.check(!r.isError && !r.structured["targets"].toArray().isEmpty(),"producer filter");
    r=call("target_get",{{"id","RA.5"}}); u.check(!r.isError && r.structured["published"].toObject()["value"]==0.019,"published reference retained");
    const auto before=readFile(manifest); r=call("assumption_add",{{"id","A-test"},{"text","Test assumption"}}); u.check(r.isError && r.structured["needs_confirmation"].toBool() && readFile(manifest)==before,"manifest overwrite requires explicit approval");
    r=call("assumption_add",{{"id","A-test"},{"text","Test assumption"},{"overwrite",true}}); u.check(!r.isError,"append assumption");
    r=call("assumption_add",{{"id","A-test"},{"text","duplicate"},{"overwrite",true}}); u.check(r.isError,"duplicate assumption refused");
    r=call("discrepancy_add",{{"id","D-test"},{"title","Mismatch"},{"finding","Test evidence"},{"overwrite",true}}); u.check(!r.isError,"append discrepancy");
    r=call("discrepancy_update",{{"id","D-test"},{"status","resolved"},{"evidence",QJsonArray{"run evidence"}},{"overwrite",true}}); u.check(!r.isError,"append resolution evidence");
    const auto resultPath=QDir(tmp.path()).filePath("data/results/RA.5.result.json");
    writeFile(resultPath,QJsonDocument(QJsonObject{{"target","RA.5"},{"metrics",QJsonObject{{"tension",QJsonObject{{"value","0.019"},{"unit","N"}}}}}}).toJson());
    r=call("target_evaluate",{{"id","RA.5"},{"overwrite",true}}); u.check(!r.isError && r.structured["status"]=="matched","evaluate measured result against published reference");
    QString why; const auto p=Research::loadProject(tmp.path(),&why); bool persisted=false; if(p) for(const auto &t:p->targets) if(t.id=="RA.5") persisted=t.status=="matched"; u.check(persisted,"computed status persisted");
    writeFile(QDir(tmp.path()).filePath("figures/test.svg"),"<svg/>"); r=call("figure_register",{{"target","RA.5"},{"files",QJsonArray{"figures/test.svg"}},{"overwrite",true}}); u.check(!r.isError,"register figure file");
    r=call("figure_register",{{"target","RA.5"},{"files",QJsonArray{QDir(outside.path()).filePath("foreign.svg")}},{"overwrite",true}}); u.check(r.isError,"figure path cannot leave project even through another read root");
    r=call("report_build",{{"format","html"}}); const auto report=QDir(tmp.path()).filePath("reports/replication.md");
    u.check(!r.isError && readFile(report).contains("0.019") && readFile(report).contains("NOT RUN") && readFile(report).contains("Assumptions") && readFile(report).contains("Run provenance"),"report contains actual files,references,gates,missing runs and provenance");
    const auto oldReport=readFile(report); r=call("report_build",{{"format","md"}}); u.check(r.isError && r.structured["needs_confirmation"].toBool() && readFile(report)==oldReport,"report overwrite refusal preserves existing bytes");
    writeFile(resultPath,QJsonDocument(QJsonObject{{"target","RA.5"},{"metrics",QJsonObject{{"tension",QJsonObject{{"value","1"},{"unit","N"}}}}}}).toJson());
    r=call("report_build",{{"format","md"},{"overwrite",true}}); u.check(!r.isError && readFile(report).contains("| RA.5 | discrepancy |"),"report recomputes status from changed result evidence");
    r=call("ledger_query"); u.check(!r.isError && r.structured["count"]==0,"empty ledger query");
    auto resource=resources.read("evolver://project/research.json",&why); u.check(bool(resource),"project file resource");
    resource=resources.read("evolver://project/..%2Fescape.json",&why); u.check(!resource,"resource traversal refused");
    r=call("project_create",{{"path","new"},{"title","New project"}}); u.check(!r.isError && QFileInfo::exists(QDir(tmp.path()).filePath("new/runs/ledger.csv")),"new project scaffold");
    r=call("target_list"); u.check(!r.isError && r.structured["count"]==27,"project_create did not change hidden project selection");
    r=call("target_list",{{"project","new"}}); u.check(!r.isError && r.structured["count"]==0,"explicit independent project selector");
    writeFile(QDir(tmp.path()).filePath("occupied/runs/ledger.csv"),"existing evidence"); r=call("project_create",{{"path","occupied"},{"title","Cannot replace"}}); u.check(r.isError && !QFileInfo::exists(QDir(tmp.path()).filePath("occupied/research.json")),"existing ledger refused before any manifest write");
    policy.budget.diskGb=0; const auto oldManifest=readFile(manifest); r=call("assumption_add",{{"text","budget refusal"},{"overwrite",true}}); u.check(r.isError && r.structured["needs_confirmation"].toBool() && readFile(manifest)==oldManifest,"disk budget checked before manifest replacement");
    ToolRegistry approved; ResourceRegistry approvedResources; bool asked=false; writeFile(QDir(outside.path()).filePath("research.json"),readFile(fixture));
    registerResearchTools(approved,approvedResources,sessions,[&](const QString &path) { asked=path==QDir(outside.path()).absolutePath(); return asked; });
    approved.find("project_open")->handler({{"path",outside.path()}},{},[&](ToolResult value) { r=value; });
    u.check(asked && !r.isError && policy.canWrite(QDir(outside.path()).filePath("research.json"),&why),"only host consent callback can add writable root");
    writeFile(QDir(outside.path()).filePath("large.bin"),QByteArray(2*1024*1024,'x')); policy.budget.diskGb=1.0/1024;
    const auto secondaryManifest=readFile(QDir(outside.path()).filePath("research.json"));
    r=call("assumption_add",{{"project",outside.path()},{"text","secondary quota"},{"overwrite",true}});
    u.check(r.isError && r.structured["needs_confirmation"].toBool() && readFile(QDir(outside.path()).filePath("research.json"))==secondaryManifest,"secondary project uses its own disk usage in budget check");
}

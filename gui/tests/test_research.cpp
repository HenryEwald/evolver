#include "unit.h"
#include "research/project.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTemporaryDir>
namespace {
QByteArray read(const QString &path) { QFile f(path); if(!f.open(QIODevice::ReadOnly)) return {}; return f.readAll(); }
bool write(const QString &path,const QByteArray &bytes) { QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size(); }
}
UNIT_SUITE(research)
{
    using namespace Research; QTemporaryDir temp; QString why;
    const auto manifest=QDir(QFileInfo(QString::fromUtf8(__FILE__)).absolutePath()).filePath("../../research/veal-2026/research.json");
    const auto original=read(manifest); const auto path=QDir(temp.path()).filePath("research.json");
    u.check(!original.isEmpty() && write(path,original),"copy committed Veal manifest fixture");
    auto project=loadProject(temp.path(),&why); u.check(project && project->targets.size()==27,"load all27 Veal targets"); if(!project) return;
    u.check(saveProject(*project,&why) && read(path)==original,"unchanged manifest roundtrip preserves every byte");
    const QByteArray ordered="{\n \"kind\":\"evolver-research-project\",\"format_version\":1,\"id\":\"test\",\"z_future\":{\"z\":2,\"a\":1},\"targets\":[{\"id\":\"T\",\"future\":42,\"gate\":{\"kind\":\"abs\",\"tolerance\":0.5,\"fixed_at\":null}}],\"title\":\"old\"}\n";
    write(path,ordered); project=loadProject(temp.path(),&why); u.check(bool(project),"load unknown fields fixture");
    u.check(project && saveProject(*project,&why) && read(path)==ordered,"absent optional defaults do not change bytes"); if(!project) return;
    project->title="new"; project->targets[0].what="edited";
    u.check(saveProject(*project,&why),"edit project and target"); auto bytes=read(path); const auto object=QJsonDocument::fromJson(bytes).object();
    u.check(object["z_future"].toObject()["z"]==2 && object["targets"].toArray()[0].toObject()["future"]==42,"unknown nested fields survive edits");
    u.check(bytes.indexOf("\"z_future\"")<bytes.indexOf("\"targets\"") && bytes.indexOf("\"targets\"")<bytes.indexOf("\"title\"") && bytes.indexOf("\"future\"")<bytes.indexOf("\"gate\""),"loaded key order survives edits");
    u.check(!saveProject(*project,&why) && why.contains("changed on disk"),"stale project cannot overwrite a concurrent save");
    project=loadProject(temp.path(),&why); QFile::remove(path); u.check(project && !saveProject(*project,&why),"removed manifest cannot be silently reported saved");
    Target t; t.id="T"; t.gate.kind="abs"; t.gate.tolerance=0.5; t.published={{"value",10},{"unit","m"}};
    auto result=[](double value) { return QJsonObject{{"target","T"},{"metrics",QJsonObject{{"height",QJsonObject{{"value",value},{"reference",10},{"unit","m"},{"reference_unit","m"}}}}}}; };
    u.check(evaluateTarget(t,result(10.4)).status=="matched" && evaluateTarget(t,result(10.6)).status=="discrepancy","absolute gate matches and detects mismatch");
    auto failed=result(10); failed["status"]="failed"; u.check(evaluateTarget(t,failed).status=="needs_review","failed result metrics cannot establish a match");
    t.gate.kind="rel"; t.gate.tolerance=0.01;
    u.check(evaluateTarget(t,result(10.05)).status=="matched" && evaluateTarget(t,result(10.2)).status=="discrepancy","relative gate uses reference magnitude");
    t.published["value"]=0; u.check(evaluateTarget(t,result(1)).status=="discrepancy" && evaluateTarget(t,result(0)).status=="matched","relative zero reference requires zero error"); t.published["value"]=10;
    auto wrongUnits=result(10); auto wrongMetrics=wrongUnits["metrics"].toObject(); auto height=wrongMetrics["height"].toObject(); height["unit"]="cm"; wrongMetrics["height"]=height; wrongUnits["metrics"]=wrongMetrics;
    u.check(evaluateTarget(t,wrongUnits).status=="needs_review","unconverted units cannot pass a numerical comparison");
    t.gate.tolerance.reset(); u.check(evaluateTarget(t,result(10)).detail=="tolerance not fixed yet","null tolerance never establishes a pass");
    t.gate.kind="review"; t.review="approved"; u.check(evaluateTarget(t,result(10)).status=="needs_review","review gate remains human-owned");
    t.gate.kind="overlay_approved"; u.check(evaluateTarget(t,{}).status=="needs_review","unapproved trace requires review"); t.trace["approved_by"]="Henry"; u.check(evaluateTarget(t,{}).status=="matched","approved overlay gate");
    t.gate.kind="interval_overlap"; t.published={{"low",0.69},{"high",0.7}};
    u.check(evaluateTarget(t,{{"interval",QJsonArray{0.695,0.71}}}).status=="matched" && evaluateTarget(t,{{"interval",QJsonArray{0.71,0.72}}}).status=="discrepancy","interval overlap gate");
    u.check(evaluateTarget(t,{{"interval",QJsonArray{0.8,0.7}}}).status=="needs_review","inverted intervals cannot pass");
    t.gate.kind="topology_class"; t.published={{"class","severed"}};
    u.check(evaluateTarget(t,{{"topology_class","severed"}}).status=="matched" && evaluateTarget(t,{{"topology_class","connected"}}).status=="discrepancy","topology class gate");
    t.gate.original["additional"]=QJsonArray{QJsonObject{{"kind","review"}}}; u.check(evaluateTarget(t,{{"topology_class","severed"}}).status=="needs_review","every additional gate remains required"); t.gate.original={};
    t.gate.kind="abs"; t.published={}; t.gate.original["tolerance"]=QJsonObject{{"mape_points",0.5},{"length_in",0.01}};
    auto metrics=QJsonObject{{"mape_points",QJsonObject{{"value",2.3},{"reference",2},{"unit","point"},{"reference_unit","point"}}},{"length_in",QJsonObject{{"value",1.005},{"reference",1},{"unit","in"},{"reference_unit","in"}}}};
    u.check(evaluateTarget(t,{{"metrics",metrics}}).status=="matched","per-metric tolerance map"); metrics.remove("length_in"); u.check(evaluateTarget(t,{{"metrics",metrics}}).status=="needs_review","missing required metric cannot pass");
    t.gate.original={}; t.gate.tolerance=0.5; t.published={{"value",10},{"unit","m"}}; t.variants={"published","hydrostatic"};
    u.check(evaluateTarget(t,result(10)).status=="needs_review","required coefficient variants cannot be omitted");
    u.check(evaluateTarget(t,{{"variants",QJsonObject{{"published",result(10)},{"hydrostatic",result(11)}}}}).status=="discrepancy","both coefficient variants evaluated");
    write(path,"{\"kind\":\"evolver-research-project\",\"format_version\":2,\"id\":\"x\",\"targets\":[]}"); u.check(!loadProject(temp.path(),&why),"unsupported version refused");
}

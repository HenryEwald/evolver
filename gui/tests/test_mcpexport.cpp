#include "unit.h"
#include "mcp/tools_export.h"
#include "mcp/sessions.h"
#include "mcp/schema.h"
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
UNIT_SUITE(mcpExport)
{
    using namespace Mcp; QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(),true);
    EnginePool pool(policy,[]()->HeadlessWorkspace* { return nullptr; }); SessionManager sessions(pool,policy,tmp.path());
    QJsonObject data{{"columns",QJsonArray{"name","volume","pressure"}},{"units",QJsonObject{{"name","1"},{"volume","m^3"},{"pressure","Pa"}}},{"rows",QJsonArray{QJsonArray{"A, \"B\"\nC","1.2345678901234567",QJsonValue(QJsonValue::Null)}}}};
    const QJsonObject source{{"run","20261020-123456-1"},{"engine_build","sha256-build"}};
    const auto r=writeExportTable(sessions,"test","bodies",data,source,false);
    u.check(!r.isError && r.structured.value("rows").toInt()==1 && r.extraContent.size()==2,"files and row count only");
    const auto path=r.structured.value("file").toString(); QFile csv(path); csv.open(QIODevice::ReadOnly); const auto bytes=csv.readAll(); csv.close();
    u.check(bytes.startsWith("\"name [1]\",\"volume [m^3]\",\"pressure [Pa]\"\r\n"),"headers contain column units");
    u.check(bytes.contains("\"A, \"\"B\"\"\nC\",\"1.2345678901234567\",\"\""),"RFC quoting, full precision and null cell");
    QFile json(path+".json"); json.open(QIODevice::ReadOnly); const auto meta=QJsonDocument::fromJson(json.readAll()).object(); json.close();
    u.check(meta.value("columns")==data.value("columns") && meta.value("units")==data.value("units") && meta.value("run")==source.value("run") && meta.value("engine_build")==source.value("engine_build") && !meta.value("time").toString().isEmpty() && meta.value("csv_sha256").toString().size()==64,"sidecar shape and provenance");
    const auto refused=writeExportTable(sessions,"test","bodies",data,source,false);
    u.check(refused.isError && refused.structured.value("needs_confirmation").toBool() && refused.structured.value("kind")==QJsonValue("overwrite"),"overwrite requires explicit approval");
    csv.open(QIODevice::ReadOnly); u.check(csv.readAll()==bytes,"refusal preserves existing bytes"); csv.close();
    u.check(!writeExportTable(sessions,"test","bodies",data,source,true).isError,"explicit replacement supported");
    u.check(writeExportTable(sessions,"../escape","bodies",data,source,false).isError,"name traversal refused");
    u.check(writeExportTable(sessions,"safe","unknown",data,source,false).isError,"unknown table refused");
    auto broken=data; broken["rows"]=QJsonArray{QJsonArray{"short"}};
    u.check(writeExportTable(sessions,"broken","bodies",broken,source,false).isError,"malformed row refused before write");
    policy.budget.diskGb=0; const auto quota=writeExportTable(sessions,"quota","bodies",data,source,false);
    u.check(quota.isError && quota.structured.value("needs_confirmation").toBool() && !QFileInfo::exists(QDir(tmp.path()).filePath("data/tables/quota-bodies.csv")),"disk budget enforced before output");
}

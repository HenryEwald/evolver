#include "unit.h"
#include "mcp/casequeue.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
using namespace Mcp;
// SE-FIT B4: approval, input checks and the reserve, without an engine.
UNIT_SUITE(mcpCaseQueue)
{
    QTemporaryDir tmp; const auto project=tmp.filePath("project"); QDir().mkpath(project+"/lib");
    auto put=[&](const QString &name,const QByteArray &bytes) { QFile f(project+"/"+name); return f.open(QIODevice::WriteOnly|QIODevice::Truncate) && f.write(bytes)==bytes.size(); };
    auto sha=[](const QByteArray &b) { return QString::fromLatin1(QCryptographicHash::hash(b,QCryptographicHash::Sha256).toHex()); };
    Policy policy; policy.addRoot(project,true);
    u.check(put("engine","engine one") && put("lib/inner.inc","PARAMETER inner = 2\n") && put("lib/loads.inc","PARAMETER load = 1\n#include \"lib/inner.inc\"\n")
        && put("a.fe","// #include \"skip.inc\"\n/* read \"x\" */\n#include \"lib/loads.inc\"\nvertices\nread\nset facet color red\n"),"fixture files");
    const auto source=readQueueSource(policy,project,"a.fe");
    u.check(source.error.isEmpty() && source.includes.size()==2,"nested includes are found; comments are not: "+source.error);
    u.check(source.model.contains("PARAMETER inner = 2") && !source.model.contains("#include \"lib"),"the frozen model holds the included text");
    u.check(source.includes[0].toObject().value("path")=="lib/loads.inc" && source.includes[1].toObject().value("path")=="lib/inner.inc","include paths are relative and in order");
    for(const auto &text:{"vertices\nread\nread \"other.cmd\"\n","vertices\nread\nread name\n","parameter_file \"p\"\n","vertices\nread\nsystem \"x\"\n","vertices\nread\ng | name\n","vertices\nread\ncolorfile := \"x\"\n","vertices\nread\nload_library \"x\"\n","#include \"none.inc\"\n","#include \"lib/*.inc\"\n","#include \"../../out.inc\"\n","/* open","\"open"}) {
        put("bad.fe",text); u.check(!readQueueSource(policy,project,"bad.fe").error.isEmpty(),QString("refused datafile: ")+text);
    }
    put("loop.fe","#include \"loop.fe\"\n"); u.check(readQueueSource(policy,project,"loop.fe").error.contains("nested too deeply"),"an include loop ends");
    for(const auto &text:{"g 10; r","if total_energy > 3 then g","print \"dump load > x\"","load := 2; g","if a > 1 || b > 2 then g","set facet color red; D"}) u.check(queueCommandRefusal(text).isEmpty(),QString("allowed commands: ")+text);
    for(const auto &text:{"dump \"x\"","read \"x\"","list vertices > \"x\"","g >> \"x\"","g | \"x\"","LOAD \"x\"","exec sprintf(\"x\")","g | name","g >> name","logfile \"x\"","keylogfile name","PostScript \"x\"","ooglfile \"x\"","binary_off_file \"x\"","geompipe \"x\"","geomview \"x\"","parallel_exec \"x\"","task_exec 1,\"x\"","load_library \"x\"","colorfile := \"x\"","d\nname","P 3","g; F"}) u.check(!queueCommandRefusal(text).isEmpty(),QString("refused commands: ")+text);

    EnginePool pool(project+"/engine",project,policy); SessionManager sessions(pool,policy,project); JobManager jobs;
    const QJsonArray cases{QJsonObject{{"file","a.fe"},{"commands","g 1"}},QJsonObject{{"after","1"},{"commands","g 2"}},QJsonObject{{"file","a.fe"},{"after","2"},{"time_s",30}}};
    u.check(createCaseQueue(sessions,pool,{{"cases",QJsonArray{QJsonObject{{"after","1"}}}}}).isError,"a case cannot follow itself or a later case");
    u.check(createCaseQueue(sessions,pool,{{"cases",QJsonArray{QJsonObject{{"commands","g"}}}}}).isError,"a case needs a file or a predecessor");
    const auto made=createCaseQueue(sessions,pool,{{"cases",cases},{"time_s",60}}); const auto id=made.structured.value("queue_id").toString();
    u.check(!made.isError && !id.isEmpty(),"queue saved: "+made.summary);
    QString why; auto check=[&](double left) { return checkCaseQueue(policy,pool,project,id,left,&why); };
    auto state=[](const QJsonObject &c,int i) { return c.value("rows").toArray()[i].toObject().value("state").toString(); };
    auto now=check(150);
    u.check(now.value("ready")==3 && now.value("reserved_s")==150 && now.value("can_resume").toBool(),"the exact reserve is enough");
    now=check(149); u.check(!now.value("can_resume").toBool() && now.value("refusal").toString().startsWith("over_budget"),"less than the reserve is refused");
    u.check(!check(-std::numeric_limits<double>::infinity()).value("can_resume").toBool() && check(1e9).value("remaining_s")==1e9,"unknown earlier time is refused");
    u.check(RunStore(project).recordedSeconds()==0,"a saved queue needs no recovery and has no charge");
    put("lib/inner.inc","PARAMETER inner = 3\n"); now=check(1e4);
    u.check(state(now,0)=="changed" && state(now,1)=="blocked" && state(now,2)=="changed" && now.value("held")==3,"a nested include holds its case and the dependents");
    put("lib/inner.inc","PARAMETER inner = 2\n"); u.check(check(1e4).value("ready")==3,"restored bytes are accepted again");
    // A file added in the datafile's folder can shadow one found on EVOLVERPATH.
    const auto path=qgetenv("EVOLVERPATH"); QDir().mkpath(project+"/shared"); qputenv("EVOLVERPATH",QFile::encodeName(project+"/shared"));
    put("shared/late.inc","PARAMETER late = 1\n"); put("b.fe","#include \"late.inc\"\nvertices\n");
    const auto second=createCaseQueue(sessions,pool,{{"cases",QJsonArray{QJsonObject{{"file","b.fe"}}}}}).structured.value("queue_id").toString();
    put("late.inc","PARAMETER late = 1\n"); now=checkCaseQueue(policy,pool,project,second,1e4,&why);
    u.check(state(now,0)=="changed" && now.value("rows").toArray()[0].toObject().value("input_check")=="Includes resolve differently","a shadowing include is held");
    path.isNull()?qunsetenv("EVOLVERPATH"):qputenv("EVOLVERPATH",path);
    put("engine","engine two"); now=check(1e4);
    u.check(state(now,0)=="changed" && now.value("rows").toArray()[0].toObject().value("input_check")=="Changed engine","a new engine holds the case");
    put("engine","engine one");
    Policy other; other.addRoot(project+"/runs",true); u.check(state(checkCaseQueue(other,pool,project,id,1e4,&why),0)=="changed","lost read permission holds the case");
    QFile manifest(RunStore(project).artifactPath(id,"queue.json")); manifest.open(QIODevice::ReadOnly); auto bytes=manifest.readAll(); manifest.close();
    u.check(made.structured.value("queue_sha256")==sha(bytes),"the approval names the manifest bytes");
    manifest.open(QIODevice::WriteOnly); manifest.write(bytes.replace("g 1","g 9")); manifest.close();
    check(1e4); u.check(why.contains("manifest changed"),"an edited manifest is refused");
}

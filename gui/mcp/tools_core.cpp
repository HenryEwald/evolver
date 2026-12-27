#include "tools_core.h"
#include "interaction.h"
#include "sessions.h"
#include "schema.h"
#include "tools_study.h"
#include "elementunits.h"
#include "../actions.h"
#include <QCoreApplication>
#include <QTimer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>
#include <cmath>
#include <algorithm>
namespace Mcp {
static ToolResult failure(const QString &error) { return {{{"error",error}},error,{},true}; }
QJsonObject commandCaptureSchema()
{
    return objectSchema({{"attribution",prop("string","best_effort or unavailable")},
        {"completed",prop("boolean","Matching command_finished received")},
        {"execution",prop("string","Engine execution ID, zero if unknown")},
        {"stdout_bytes",prop("string","Observed bytes")},{"stderr_bytes",prop("string","Observed bytes")},
        {"stdout_truncated",prop("boolean","Tail clipped")},{"stderr_truncated",prop("boolean","Tail clipped")}},
        {"attribution","completed"});
}
static bool clipped(const QString &text)
{ return text.count('\n')+(text.endsWith('\n')?0:1)>40; }
static QString tail(const QString &text)
{ auto lines=text.split('\n'); if(!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast(); return lines.mid(qMax<qsizetype>(0,lines.size()-40)).join('\n'); }
// A delayed stderr line may belong to a previous command.
static QString failureSummary(const CommandOutcome &outcome)
{
    QString why=outcome.error.trimmed();
    return "Command "+(outcome.outcome.isEmpty()?QString("failed"):outcome.outcome)+(why.isEmpty()?QString():": "+why.left(500));
}
static QJsonObject link(const QString &file,const QString &mime)
{ return {{"type","resource_link"},{"uri",QUrl::fromLocalFile(file).toString()},{"name",QFileInfo(file).fileName()},{"mimeType",mime}}; }
void runWorkspaceCommand(SessionManager &sessions,const QString &id,const QString &command,ToolContext ctx,ToolReply reply,double timeout,const QString &usageTool)
{
    auto *workspace=sessions.find(id);
    if(!workspace) { reply(failure("Unknown session")); return; }
    if(workspace->busy()) { reply(failure("busy")); return; }
    if(!std::isfinite(timeout) || timeout<=0) { reply(failure("timeout_s must be positive")); return; }
    if(timeout>sessions.policy.budget.jobHours*3600) { reply({{{"needs_confirmation",true},{"kind","over_budget"}},"Timeout exceeds project budget",{},true}); return; }
    const double requestedTimeout=timeout;
    if(!ctx.jobUsage && !ctx.undo && !usageTool.isEmpty() && sessions.remainingSeconds) {
        const double remaining=sessions.remainingSeconds();
        if(!(remaining>0)) { reply({{{"needs_confirmation",true},{"kind","over_budget"}},"Project job-hour budget exhausted",{},true}); return; }
        timeout=std::min(timeout,remaining);
    }
    struct Pending { bool done=false,cancelled=false,timedOut=false; QElapsedTimer clock,cancelClock; };
    auto pending=std::make_shared<Pending>(); pending->clock.start();
    const QString origin="Agent ("+sessions.clientName+")";
    QPointer<QTimer> watch=new QTimer(&sessions); watch->setInterval(20);
    QPointer<SessionManager> owner(&sessions); QPointer<Workspace> w(workspace);
    auto complete=[owner,w,watch,pending,id,command,origin,reply,usageTool,timeout,requestedTimeout,ctx](CommandOutcome outcome) {
        if(pending->done) return;
        pending->done=true; if(watch) { watch->stop(); watch->deleteLater(); }
        if(!owner) return;
        if(pending->cancelled && outcome.ok) {
            outcome.ok=false; outcome.outcome="cancelled"; outcome.error="Cancelled while awaiting result";
        }
        if(pending->timedOut) { outcome.ok=false; outcome.outcome="timeout"; outcome.error="Command timed out"; }
        QJsonObject row{{"command",command.left(4096)},{"truncated",command.size()>4096},{"origin",origin},{"outcome",outcome.outcome},{"ok",outcome.ok},
            {"revision",QString::number(outcome.revision)},{"time",QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}};
        if(!outcome.ok) row["error"]=failureSummary(outcome);
        owner->record(id,row);
        QString why; const QString file=w?w->transcriptPath():QString(); QJsonArray content;
        if(!file.isEmpty() && owner->policy.canRead(file,&why)) content.append(link(file,"text/plain"));
        QJsonObject result{{"ok",outcome.ok},{"outcome",outcome.outcome},{"stdout_tail",tail(outcome.stdoutText)},{"stderr_tail",tail(outcome.stderrText)},
            {"transcript",content.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(QUrl::fromLocalFile(file).toString())},{"revision",QString::number(outcome.revision)}};
        auto info=outcome.captureInfo;
        if(info.isEmpty()) info={{"attribution","unavailable"},{"completed",false}};
        if(clipped(outcome.stdoutText)) info["stdout_truncated"]=true;
        if(clipped(outcome.stderrText)) info["stderr_truncated"]=true;
        result["capture"]=info;
        if(!outcome.error.isEmpty()) result["error"]=outcome.error;
        if(pending->timedOut && timeout<requestedTimeout) { result["needs_confirmation"]=true; result["kind"]="over_budget"; }
        if(!ctx.jobUsage && !usageTool.isEmpty() && owner->charge) {
            owner->usageRecorded=true; owner->charge(usageTool,id,pending->clock.nsecsElapsed()/1e9);
            if(!owner->usageRecorded) result["usage_recorded"]=false;
        }
        // Clients that read only the text item still see what the command printed.
        QString printed=tail(outcome.stdoutText).remove(QChar('\r')).trimmed();
        if(printed.size()>2000) printed="..."+printed.right(2000);
        const QString summary=outcome.ok?(printed.isEmpty()?QString("Command completed"):"Command completed:\n"+printed):failureSummary(outcome);
        reply({result,summary,content,!outcome.ok});
    };
    QObject::connect(watch.data(),&QTimer::timeout,&sessions,[owner,w,pending,ctx,id,timeout,complete] {
        if(pending->done) return;
        if(!w) { CommandOutcome r; r.error="Session closed"; complete(r); return; }
        if(!pending->cancelled && (ctx.cancelled() || pending->clock.elapsed()>=timeout*1000)) {
            pending->cancelled=true; pending->timedOut=!ctx.cancelled(); pending->cancelClock.start(); w->cancel();
        }
        if(pending->cancelled) w->cancel();
        if(pending->cancelled && pending->cancelClock.elapsed()>5000) {
            if(owner) owner->close(id);
            if(!pending->done) { CommandOutcome r; r.error="Cancellation deadline exceeded"; complete(r); }
        }
    });
    watch->start(); workspace->submit(command,origin,complete);
}
static QJsonObject numbersTable(const QJsonArray &source,const QStringList &columns,const QSet<QString> &numeric,const QMap<QString,QString> &units,bool full)
{
    QVector<QJsonArray> rows;
    for(const auto &v:source) { const auto o=v.toObject(); QJsonArray row;
        for(const auto &c:columns) row.append(numeric.contains(c) && o.value(c).isString()?compactNumber(o.value(c).toString(),full):o.value(c));
        rows.append(row);
    }
    return table(columns,units,rows);
}
static QJsonObject compactPage(QJsonObject page)
{
    QJsonArray elements; const QSet<QString> real{"length","density","area","volume","pressure","target_volume","volconst"};
    for(const auto &v:page.value("elements").toArray()) {
        auto e=v.toObject();
        for(const auto &key:real) if(e.value(key).isString()) e[key]=compactNumber(e.value(key).toString(),false);
        for(const auto &key:{"coordinates","boundary_parameters"}) if(e.value(key).isArray()) {
            QJsonArray a; for(const auto &n:e.value(key).toArray()) a.append(compactNumber(n.toString(),false)); e[key]=a;
        }
        elements.append(e);
    }
    page["elements"]=elements; return page;
}
static QString csvCell(const QJsonValue &value)
{
    QString text;
    if(value.isString()) text=value.toString();
    else if(value.isObject()) text=QString::fromUtf8(QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
    else if(value.isArray()) text=QString::fromUtf8(QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact));
    else if(value.isBool()) text=value.toBool()?"true":"false";
    text.replace('"',"\"\""); return '"'+text+'"';
}
static ToolResult exportPage(SessionManager &sessions,const QJsonObject &page,const QString &path,const QString &session,qint64 revision)
{
    QSet<QString> names; const auto elements=page.value("elements").toArray();
    for(const auto &v:elements) for(const auto &key:v.toObject().keys()) names.insert(key);
    QStringList columns=names.values(); columns.sort(); QJsonObject units; const auto measure=modelMeasure(page);
    for(const auto &c:columns) units[c]=columnUnit(c,measure);
    QStringList headings; for(const auto &c:columns) headings.append(csvCell(c+" ["+units.value(c).toString()+"]"));
    QByteArray csv=(headings.join(',')+'\n').toUtf8();
    for(const auto &v:elements) { QStringList cells; for(const auto &c:columns) cells.append(csvCell(v.toObject().value(c))); csv+=(cells.join(',')+'\n').toUtf8(); }
    const QByteArray json=QJsonDocument(QJsonObject{{"session",session},{"revision",QString::number(revision)},{"units",units},{"page",page}}).toJson(QJsonDocument::Indented);
    // FIX-232: the pair counts against the project disk budget as a whole.
    QString why;
    if(!writeStudyFiles(sessions,{{path,csv},{path+".json",json}},false,&why)) {
        if(why=="overwrite") return {{{"needs_confirmation",true},{"kind",why}},"Existing export requires confirmation",{},true};
        if(why=="over_budget") return {{{"needs_confirmation",true},{"kind",why}},"Export exceeds project disk budget",{},true};
        return failure(why);
    }
    return {{{"file",QUrl::fromLocalFile(path).toString()},{"sidecar",QUrl::fromLocalFile(path+".json").toString()},{"rows",elements.size()},{"units",units}},
        QString::number(elements.size())+" element rows exported",QJsonArray{link(path,"text/csv"),link(path+".json","application/json")},false};
}
// FIX-226: the engine answers as many IDs of a list as fit in one frame, always
// a prefix in order. Ask for the rest until every ID is answered, at one model
// state, and otherwise refuse: a short list is never returned as complete.
static void queryIds(QPointer<Workspace> w,const QString &type,const QJsonArray &ids,QJsonObject pageSoFar,QJsonArray elements,qint64 revision,qint64 generation,ToolContext ctx,std::function<void(QJsonObject,QString)> done)
{
    if(!w) { done({},"Session closed"); return; }
    QJsonArray rest; for(int i=elements.size();i<ids.size();++i) rest.append(ids[i]);
    const bool first=elements.isEmpty();
    w->queryElements({{"type",type},{"ids",rest}},[=](QJsonObject page,QString error) mutable {
        if(!error.isEmpty()) { done({},error); return; }
        if(!w) { done({},"Session closed"); return; }
        if(first) { revision=w->revision(); generation=w->generation(); } // the query may have waited for a running command
        else if(w->revision()!=revision || w->generation()!=generation) { done({},"Model changed while the ID list was read"); return; }
        const auto batch=page.value("elements").toArray();
        if(batch.size()>rest.size()) { done({},"Engine answered more IDs than requested"); return; }
        for(int i=0;i<batch.size();++i) {
            if(batch[i].toObject().value("id")!=rest[i]) { done({},"Engine answered another ID than requested"); return; }
            elements.append(batch[i]);
        }
        if(first) pageSoFar=page;
        if(elements.size()<ids.size()) {
            if(batch.isEmpty()) { done({},QString("Element %1 does not fit in one engine reply").arg(ids[elements.size()].toString())); return; }
            QTimer::singleShot(0,QCoreApplication::instance(),[=]() mutable {
                if(ctx.cancelled && ctx.cancelled()) { done({},"Cancelled"); return; }
                if(!w || w->revision()!=revision || w->generation()!=generation) { done({},"Model changed while the ID list was read"); return; }
                queryIds(w,type,ids,pageSoFar,elements,revision,generation,ctx,done);
            }); return;
        }
        pageSoFar["elements"]=elements; pageSoFar["listed"]=QString::number(elements.size());
        pageSoFar["next_offset"]="0"; pageSoFar["more"]=false; done(pageSoFar,{});
    });
}
void registerCoreTools(ToolRegistry &tools,SessionManager &sessions)
{
    registerInteractionTools(tools);
    const auto session=prop("string","Session id"); ToolSpec s; s.toolset="core"; s.outputSchema={{"type","object"}};
    s.name="engine_command"; s.title="Run command"; s.description="Run console text in the named engine session. Hessian commands fail on gap energy (CONVEX constraints); see evolver://guide/research for the workaround."; s.destructive=true;
    const QJsonObject nullableString{{"type",QJsonArray{"string","null"}}};
    s.outputSchema=objectSchema({{"ok",prop("boolean",{})},{"outcome",prop("string",{})},{"stdout_tail",prop("string",{})},{"stderr_tail",prop("string",{})},{"capture",commandCaptureSchema()},
        {"transcript",nullableString},{"revision",prop("string",{})},{"error",prop("string",{})},{"usage_recorded",prop("boolean",{})}}, {"ok","outcome","stdout_tail","stderr_tail","transcript","revision"});
    s.inputSchema=objectSchema({{"session",session},{"command",prop("string","Evolver console source")},{"timeout_s",prop("number","Timeout in seconds")}}, {"session","command"});
    s.handler=[&sessions](const QJsonObject &a,ToolContext c,ToolReply r) { runWorkspaceCommand(sessions,a.value("session").toString(),a.value("command").toString(),c,r,a.value("timeout_s").toDouble(20),"engine_command"); }; tools.add(s);
    s.name="engine_cancel"; s.title="Cancel command"; s.description="Request cancellation of the session's running command."; s.idempotent=true; s.destructive=false;
    s.outputSchema=objectSchema({{"requested",prop("boolean",{})}}, {"requested"});
    s.inputSchema=objectSchema({{"session",session}}, {"session"});
    s.handler=[&sessions](const QJsonObject &a,ToolContext,ToolReply r) { auto *w=sessions.find(a.value("session").toString()); if(!w) { r(failure("Unknown session")); return; } w->cancel(); r({{{"requested",true}},"Cancellation requested",{},false}); }; tools.add(s);
    s.readOnly=true; s.idempotent=true;
    s.name="state_get"; s.title="Read state"; s.description="Read authoritative engine values and tables with column units.";
    const QJsonObject real{{"type",QJsonArray{"number","string","null"}}};
    s.outputSchema=objectSchema({{"energy",real},{"area",real},{"bodies",prop("object",{})},{"quantities",prop("object",{})},{"variables",prop("object",{})},
        {"counts",prop("object",{})},{"solve",prop("object",{})},{"revision",nullableString},{"units",prop("object",{})},{"detail_truncated",prop("boolean",{})},
        {"values_stale",prop("boolean",{})},{"volumes_current",prop("boolean",{})},{"detail_profile",enumProp({"numerical"},{})}}, {"units"});
    s.inputSchema=objectSchema({{"session",session},{"fields",prop("array","Fields to include")},{"precision",enumProp({"compact","full"},"Number precision")}}, {"session"});
    s.handler=[&sessions](const QJsonObject &a,ToolContext,ToolReply r) {
        auto *w=sessions.find(a.value("session").toString()); if(!w) { r(failure("Unknown session")); return; }
        const QStringList allowed{"energy","area","bodies","quantities","variables","counts","revision","solve"}; QStringList fields=allowed;
        if(a.contains("fields")) { fields.clear(); for(const auto &f:a.value("fields").toArray()) { if(!f.isString() || !allowed.contains(f.toString())) { r(failure("Unknown state field")); return; } fields.append(f.toString()); } }
        const bool full=a.value("precision")==QJsonValue("full"); QPointer<Workspace> guard(w);
        auto receive=[r,fields,full,guard](QJsonObject v,QString error) {
            if(error.startsWith("busy: ")) { r({{{"error","busy"},{"reason",error.mid(6)}},error,{},true}); return; }
            if(!error.isEmpty()) { r(failure(error)); return; }
            const auto measure=modelMeasure(v);
            QJsonObject o{{"detail_truncated",v.value("detail_truncated")},{"values_stale",v.value("values_stale")},{"volumes_current",v.value("volumes_current")},
                {"units",QJsonObject{{"energy","engine_energy"},{"area",lengthPower(measure.surface)}}}};
            if(v.contains("detail_profile")) o["detail_profile"]=v.value("detail_profile");
            for(const auto &f:fields) {
                if(f=="energy" || f=="area") o[f]=v.value("total_"+f).isString()?compactNumber(v.value("total_"+f).toString(),full):QJsonValue(QJsonValue::Null);
                else if(f=="revision") o[f]=guard && guard->revision()>=0?QJsonValue(QString::number(guard->revision())):QJsonValue(QJsonValue::Null);
                else if(f=="counts") o[f]=v.value("counts");
                else if(f=="solve") { // absent when no solve ran on this model
                    const auto so=v.value("second_order").toObject();
                    if(so.contains("solve_status")) o[f]=QJsonObject{{"status",so.value("solve_status").toString().toInt()},{"text",Actions::solveResult(v)},
                        {"steps",so.value("solve_steps").toString().toInt()},{"decrement",compactNumber(so.value("solve_decrement").toString(),full)}};
                }
                else if(f=="bodies") o[f]=numbersTable(v.value(f).toArray(),{"id","ordinal","volume","target_volume","pressure"},{"volume","target_volume","pressure"},{{"id","1"},{"ordinal","1"},{"volume",bodyUnit(measure)},{"target_volume",bodyUnit(measure)},{"pressure","engine_pressure"}},full);
                else if(f=="quantities") o[f]=numbersTable(v.value(f).toArray(),{"name","kind","value","target","modulus","pressure","tolerance"},{"value","target","modulus","pressure","tolerance"},{{"value","engine_quantity"},{"target","engine_quantity"},{"modulus","engine"},{"pressure","engine_quantity_pressure"},{"tolerance","engine_quantity"}},full);
                else if(f=="variables") { QJsonObject vars; for(const auto &item:v.value("parameters").toArray()) { const auto p=item.toObject(); vars[p.value("name").toString()]=p.value("type")==QJsonValue("string")?p.value("text"):compactNumber(p.value("value").toString(),full); } o[f]=vars; }
            }
            r({o,"Published engine state",{},false});
        };
        if(fields.contains("bodies") || fields.contains("quantities") || fields.contains("variables")) w->queryNumericalState(receive);
        else w->queryState(receive);
    }; tools.add(s);
    s.name="elements_query"; s.title="Query elements"; s.description="Read one bounded element page or export it with full precision."; s.readOnly=false; s.idempotent=false;
    s.outputSchema={{"type","object"},{"oneOf",QJsonArray{QJsonObject{{"required",QJsonArray{"elements"}},{"properties",QJsonObject{{"elements",prop("array",{})}}}},
        objectSchema({{"file",prop("string",{})},{"sidecar",prop("string",{})},{"rows",prop("integer",{})},{"units",prop("object",{})}}, {"file","sidecar","rows","units"})}}};
    s.inputSchema=objectSchema({{"session",session},{"type",enumProp({"vertex","edge","facet","body","facetedge"},"Element type")},{"offset",prop("integer","Page offset")},{"limit",prop("integer","At most 200")},{"ids",prop("array","At most 64 packed decimal IDs. Every ID is answered in order, or the call fails")},{"to_file",prop("string","New CSV path in the project")}}, {"session","type"});
    s.handler=[&sessions](const QJsonObject &a,ToolContext ctx,ToolReply r) {
        auto *w=sessions.find(a.value("session").toString()); if(!w) { r(failure("Unknown session")); return; }
        const int offset=a.value("offset").toInt(0),limit=a.value("limit").toInt(200);
        if(offset<0 || (a.contains("offset") && a.value("offset").toDouble()!=offset) || limit<1 || limit>200 || (a.contains("limit") && a.value("limit").toDouble()!=limit)) { r(failure("Invalid page bounds")); return; }
        QJsonObject request{{"type",a.value("type")}};
        if(a.contains("ids")) {
            const auto ids=a.value("ids").toArray(); const QRegularExpression decimal("^(0|[1-9][0-9]*)$");
            if(ids.isEmpty() || ids.size()>64 || a.contains("offset") || a.contains("limit")) { r(failure("Invalid ID request")); return; }
            for(const auto &id:ids) { bool ok; id.toString().toULongLong(&ok); if(!id.isString() || !ok || !decimal.match(id.toString()).hasMatch()) { r(failure("IDs must be packed decimal strings")); return; } }
            request["ids"]=ids;
        } else { request["offset"]=QString::number(offset); request["limit"]=QString::number(limit); }
        QString path,why;
        if(a.contains("to_file")) {
            path=sessions.policy.resolve(a.value("to_file").toString(),sessions.project);
            if(!sessions.policy.canWrite(path,&why) || !sessions.policy.canWrite(path+".json",&why)) { r(failure(why)); return; }
            if(QFileInfo::exists(path) || QFileInfo::exists(path+".json")) { r({{{"needs_confirmation",true},{"kind","overwrite"}},"Existing export requires confirmation",{},true}); return; }
        }
        const QString id=a.value("session").toString(); QPointer<Workspace> guard(w); QPointer<SessionManager> owner(&sessions);
        auto receive=[r,path,id,guard,owner,ctx](QJsonObject page,QString error) {
            if(ctx.cancelled()) { r(failure("Cancelled")); return; }
            if(!error.isEmpty()) { r(failure(error)); return; }
            if(!path.isEmpty()) {
                if(!guard || (ctx.admission->current && !ctx.admission->current())) {
                    r(failure("Export cancelled or workspace changed")); return;
                }
                QString why;
                if(!owner || !owner->policy.canWrite(path,&why) || !owner->policy.canWrite(path+".json",&why)) { r(failure(why.isEmpty()?"Session closed":why)); return; }
                r(exportPage(*owner,page,path,id,guard?guard->revision():-1));
            }
            else r({compactPage(page),QString::number(page.value("elements").toArray().size())+" elements",{},false});
        };
        if(request.contains("ids")) queryIds(w,request.value("type").toString(),request.value("ids").toArray(),{},{},-1,-1,ctx,receive);
        else w->queryElements(request,receive);
    }; tools.add(s);
    s.name="history_get"; s.title="Read history"; s.description="Read recent commands, their origins and engine outcomes."; s.readOnly=true; s.idempotent=true;
    s.outputSchema=objectSchema({{"history",prop("array",{})}}, {"history"});
    s.inputSchema=objectSchema({{"session",session},{"last",prop("integer","Up to 200 entries")}}, {"session"});
    s.handler=[&sessions](const QJsonObject &a,ToolContext,ToolReply r) { const auto id=a.value("session").toString(); const int n=a.value("last").toInt(40); if(!sessions.find(id) || n<0 || n>200 || (a.contains("last") && a.value("last").toDouble()!=n)) { r(failure("Unknown session or invalid history bound")); return; } r({{{"history",sessions.history(id,n)}},"Recent session commands",{},false}); }; tools.add(s);
}
}

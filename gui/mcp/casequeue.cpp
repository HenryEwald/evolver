#include "casequeue.h"
#include "schema.h"
#include "tools_core.h"
#include "tools_study.h"
#include "../actions.h"
#include "../jobstate.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QUrl>
#include <cmath>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace Mcp {
namespace {
#ifdef Q_OS_WIN
constexpr auto pathCase=Qt::CaseInsensitive;
#else
constexpr auto pathCase=Qt::CaseSensitive;
#endif
const QStringList evidence{"model.fe","run.cmd","transcript.txt","results.json","final.dmp"};
QString digest(const QByteArray &bytes) { return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()); }
ToolResult refused(const QString &why)
{
    QJsonObject o{{"error",why}};
    if(why.startsWith("over_budget")) { o["needs_confirmation"]=true; o["kind"]="over_budget"; }
    return {o,why,{},true};
}
// The file a path really leads to; empty when there is none. Qt's canonical
// path does not follow Windows directory junctions.
QString finalPath(const QString &path)
{
#ifdef Q_OS_WIN
    const auto native=QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath()).toStdWString();
    const HANDLE file=CreateFileW(native.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
    if(file==INVALID_HANDLE_VALUE) return {};
    std::wstring buffer(32768,L'\0');
    const DWORD size=GetFinalPathNameByHandleW(file,buffer.data(),DWORD(buffer.size()),FILE_NAME_NORMALIZED);
    CloseHandle(file);
    if(!size || size>=buffer.size()) return {};
    auto result=QString::fromWCharArray(buffer.data(),int(size));
    if(result.startsWith("\\\\?\\UNC\\")) result="\\\\"+result.mid(8);
    else if(result.startsWith("\\\\?\\")) result=result.mid(4);
    return QDir::cleanPath(QDir::fromNativeSeparators(result));
#else
    return QFileInfo(path).canonicalFilePath();
#endif
}
// Files inside the project are stored relative to it, others by final path.
QString storedPath(const QString &project,const QString &file)
{
    const auto root=finalPath(project);
    return file.startsWith(root+"/",pathCase)?file.mid(root.size()+1):file;
}
QString expectedPath(const QString &project,const QString &stored)
{ return QDir::cleanPath(QDir(finalPath(project)).absoluteFilePath(stored)); }
// The policy knows the project by the path the host was given.
bool readable(const Policy &policy,const QString &project,const QString &file,QString *why)
{ return policy.canRead(QDir(project).absoluteFilePath(storedPath(project,file)),why); }
std::optional<QByteArray> readAll(const QString &path,QString *why)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) { *why=file.errorString(); return {}; }
    if(file.size()>32*1024*1024) { *why="File exceeds 32 MiB"; return {}; }
    const auto bytes=file.readAll();
    if(file.error()!=QFile::NoError) { *why=file.errorString(); return {}; }
    return bytes;
}
// Replaces comments with a space and strings with "" and reports includes.
// The callback returns the text to put in place of an include.
QString scan(const QString &text,const std::function<QString(const QString &)> &include,QString *code,QString *error)
{
    static const QRegularExpression directive("\\G#include[^\"\\r\\n]*\"([^\"\\r\\n]*)\"");
    QString out;
    for(qsizetype i=0;i<text.size();) {
        const auto two=QStringView(text).mid(i,2);
        qsizetype end=i+1;
        if(two==u"/*") {
            end=text.indexOf("*/",i+2);
            if(end<0) { *error="Unclosed comment"; return {}; }
            end+=2; *code+=' ';
        } else if(two==u"//") {
            end=text.indexOf('\n',i); if(end<0) end=text.size();
            *code+=' ';
        } else if(text[i]=='"') {
            while(end<text.size() && text[end]!='"') end+=text[end]=='\\'?2:1;
            if(end>=text.size()) { *error="Unclosed string"; return {}; }
            ++end; *code+="\"\"";
        } else if(const auto match=directive.match(text,i);match.hasMatch()) {
            out+="\n"+include(match.captured(1))+"\n";
            if(!error->isEmpty()) return {};
            i=match.capturedEnd(); continue;
        } else *code+=text[i];
        out+=QStringView(text).mid(i,end-i); i=end;
    }
    return out;
}
QString fileUse(const QString &code)
{
    static const QRegularExpression other("\\b(?:load|addload|replace_load|permload|system|exec|parallel_exec|task_exec|load_library|geompipe|geomview|chdir|parameter_file|phasefile|wulff|colormap)\\b(?!\\s*:?=)"
                                          "|\\bcolorfile\\b|(?<!\\|)\\|(?!\\|)", // colorfile := reads its file; one | starts a program
                                          QRegularExpression::CaseInsensitiveOption);
    const auto match=other.match(code);
    return match.hasMatch()?match.captured(0).toLower():QString();
}
QString resolveInclude(const QString &name,const QString &folder)
{
    // Same order as the engine started in the source's folder: that folder,
    // EVOLVERPATH, then both again with .fe added.
    QStringList folders{folder}; folders+=qEnvironmentVariable("EVOLVERPATH").split(QDir::listSeparator(),Qt::SkipEmptyParts);
    for(const auto &suffix:{QString(),QString(".fe")}) for(const auto &dir:folders) {
        const QFileInfo file(QDir(dir).absoluteFilePath(name+suffix));
        if(file.isFile()) return finalPath(file.filePath());
    }
    return {};
}
QString caseFile(const QString &key) { return "case-"+key+".json"; }
struct Queue { QJsonObject manifest; QJsonArray cases; };
std::optional<Queue> readQueue(const RunStore &store,const QString &id,QString *error)
{
    const auto status=store.readJson(id,"status.json"),manifest=store.readJson(id,"queue.json");
    if(!status || !manifest || status->value("run_kind")!="case_queue") { *error="No saved case queue: "+id; return {}; }
    if(status->value("queue_sha256").toString().isEmpty() || status->value("queue_sha256")!=store.artifactHash(id,"queue.json")
        || manifest->value("queue_id")!=id) { *error="The queue manifest changed after approval"; return {}; }
    if(manifest->value("format_version")!=1) { *error="Unsupported queue version"; return {}; }
    return Queue{*manifest,manifest->value("cases").toArray()};
}
int attempts(const RunStore &store,const QString &queue,const QString &key)
{
    int n=0;
    while(QFileInfo::exists(store.artifactPath(queue,QString("attempt-%1-%2.json").arg(key).arg(n+1)))) ++n;
    return n;
}
// The accepted record of a finished run, rebuilt from its verified files.
std::optional<QJsonObject> receipt(const RunStore &store,const QString &queue,const QString &key,const QString &run,int attempt)
{
    const auto status=store.readJson(run,"status.json"),results=store.readJson(run,"results.json");
    if(!status || !results || status->value("status")!="ok" || status->value("run_kind")!="queue_case") return {};
    const auto source=results->value("provenance").toObject();
    if(source.value("queue_id")!=queue || source.value("case")!=key) return {};
    QJsonObject hashes;
    for(const auto &name:evidence) {
        const auto hash=store.artifactHash(run,name);
        const auto recorded=name=="final.dmp"?status->value("artifacts_sha256").toObject().value(name):status->value(name+"_sha256");
        if(hash.isEmpty() || recorded!=hash) return {};
        hashes[name]=hash;
    }
    return QJsonObject{{"format_version",1},{"queue_id",queue},{"case",key},{"state","completed"},{"run_id",run},{"attempt",attempt},
        {"energy",results->value("engine_energy")},{"engine_build",status->value("engine_build")},{"elapsed_s",status->value("elapsed_s")},{"artifacts_sha256",hashes}};
}
// The saved result, or one whose run finished before its receipt was written.
std::optional<QJsonObject> accepted(const RunStore &store,const QString &queue,const QString &key,bool *saved=nullptr)
{
    const bool exists=QFileInfo::exists(store.artifactPath(queue,caseFile(key)));
    if(saved) *saved=exists;
    if(exists) { const auto record=store.readJson(queue,caseFile(key)); return record?record:QJsonObject{{"state","unreadable"}}; }
    const int n=attempts(store,queue,key);
    if(!n) return {};
    const auto reservation=store.readJson(queue,QString("attempt-%1-%2.json").arg(key).arg(n));
    return reservation?receipt(store,queue,key,reservation->value("run_id").toString(),n):std::nullopt;
}
QJsonObject fileCheck(const Policy &policy,const QString &project,const QString &name,const QString &stored,const QString &approved)
{
    const auto path=expectedPath(project,stored); QString why,current,state="verified",detail="Verified";
    if(!QFileInfo(path).isFile()) { state="missing"; detail="Moved or missing"; }
    else if(finalPath(path).compare(path,pathCase)) { state="moved"; detail="Path now leads to another file"; }
    else if(!readable(policy,project,path,&why)) { state="denied"; detail=why; }
    else if(const auto bytes=readAll(path,&why);!bytes) { state="denied"; detail=why; }
    else { current=digest(*bytes); if(current!=approved) { state="changed"; detail="Changed"; } }
    return {{"name",name},{"path",stored},{"state",state},{"detail",detail},{"approved",approved},{"current",current}};
}
// One case against its approval. Earlier rows supply the predecessor states.
QJsonObject checkCase(const RunStore &store,const Policy &policy,const QString &project,const QString &queue,const QJsonObject &spec,
                      const QString &approvedBuild,const QString &build,const QMap<QString,QString> &states)
{
    const auto key=spec.value("case").toString(),after=spec.value("after").toString();
    QJsonObject row{{"case",key},{"source",spec.value("source")},{"label",spec.value("label")},{"start",spec.value("start")},{"after",after},
        {"time_s",spec.value("time_s")},{"attempts",attempts(store,queue,key)}};
    // The last attempt keeps its own outcome: a stopped attempt stays cancelled
    // after the queue is opened again, although its case can still resume.
    if(const int n=row.value("attempts").toInt()) {
        const auto reservation=store.readJson(queue,QString("attempt-%1-%2.json").arg(key).arg(n));
        const auto status=reservation?store.readJson(reservation->value("run_id").toString(),"status.json"):std::nullopt;
        row["last_attempt"]=status?status->value("status").toString():QString("unknown");
    }
    auto finish=[&](const QString &state,const QString &check,const QString &action) { row["state"]=state; row["input_check"]=check; row["action"]=action; return row; };
    if(const auto record=accepted(store,queue,key)) {
        row["run_id"]=record->value("run_id"); row["energy"]=record->value("energy");
        if(record->value("state")=="failed") { row["reason"]=record->value("reason"); return finish("failed","Failed: "+record->value("reason").toString(),"Hold"); }
        const auto hashes=record->value("artifacts_sha256").toObject();
        for(const auto &name:evidence) if(hashes.value(name).toString().isEmpty() || store.artifactHash(record->value("run_id").toString(),name)!=hashes.value(name).toString())
            return finish("result_changed","Saved result changed: "+name,"Hold");
        return finish("completed","Verified","Keep result");
    }
    QJsonArray checks; QString problem;
    auto add=[&](const QJsonObject &check,const QString &what) { checks.append(check); if(problem.isEmpty() && check.value("state")!="verified") problem=what; };
    if(spec.value("start")=="cold") {
        const auto file=fileCheck(policy,project,"Source file",spec.value("file").toString(),spec.value("source_sha256").toString());
        add(file,file.value("state")=="changed"?"Changed source":"Source: "+file.value("detail").toString());
        for(const auto &v:spec.value("includes").toArray()) {
            const auto include=v.toObject(); const auto path=include.value("path").toString();
            const auto check=fileCheck(policy,project,"Include "+QFileInfo(path).fileName(),path,include.value("sha256").toString());
            add(check,check.value("state")=="changed"?"Changed include":"Include: "+check.value("detail").toString());
        }
        if(problem.isEmpty()) {
            // A new file earlier in the search order can replace an include
            // although every approved file is unchanged.
            const auto now=readQueueSource(policy,project,spec.value("file").toString());
            if(!now.error.isEmpty() || digest(now.model)!=spec.value("model_sha256").toString() || now.includes!=spec.value("includes").toArray()) {
                problem="Includes resolve differently";
                checks.append(QJsonObject{{"name","Include search"},{"state","changed"},{"detail",now.error.isEmpty()?problem:now.error}});
            }
        }
    }
    const auto commands=digest(spec.value("commands").toString().toUtf8());
    add({{"name","Command hash"},{"state",commands==spec.value("commands_sha256").toString()?"verified":"changed"},{"detail",commands==spec.value("commands_sha256").toString()?"Verified":"Changed"},
        {"approved",spec.value("commands_sha256")},{"current",commands}},"Changed commands");
    const bool sameBuild=!build.isEmpty() && build==approvedBuild;
    add({{"name","Engine build"},{"state",sameBuild?"verified":"changed"},{"detail",sameBuild?"Verified":build.isEmpty()?"Unavailable":"Changed"},{"approved",approvedBuild},{"current",build}},"Changed engine");
    row["checks"]=checks;
    if(!problem.isEmpty()) return finish("changed",problem,"Hold");
    if(!after.isEmpty() && !QStringList{"completed","ready"}.contains(states.value(after))) return finish("blocked","Blocked predecessor","Hold");
    return finish("ready","Verified","Resume");
}
}
QueueSource readQueueSource(const Policy &policy,const QString &project,const QString &file)
{
    QueueSource result; QString code;
    auto fail=[&](const QString &why) { result.error=why; result.model.clear(); return result; };
    const auto top=finalPath(expectedPath(project,file)); QString why;
    if(top.isEmpty() || !QFileInfo(top).isFile()) return fail("Datafile not found: "+file);
    if(!readable(policy,project,top,&why)) return fail(why+": "+file);
    const auto folder=QFileInfo(top).absolutePath(); int depth=0;
    std::function<QString(const QString &)> open=[&](const QString &path)->QString {
        const auto bytes=readAll(path,&why);
        if(!bytes) { result.error=why+": "+path; return {}; }
        if(path==top && depth==0) result.sourceHash=digest(*bytes);
        else result.includes.append(QJsonObject{{"path",storedPath(project,path)},{"sha256",digest(*bytes)}});
        QString problem;
        // Latin-1 keeps every byte as it is.
        const auto text=scan(QString::fromLatin1(*bytes),[&](const QString &name)->QString {
            auto stop=[&](const QString &reason) { problem=reason; return QString(); };
            if(name.contains('*') || name.contains('?')) return stop("Include with a wildcard: "+name);
            if(++depth>20) return stop("Includes nested too deeply");
            const auto found=resolveInclude(name,folder);
            if(found.isEmpty()) return stop("Include not found: "+name);
            if(!readable(policy,project,found,&why)) return stop(why+": "+name);
            const auto inner=open(found); --depth;
            if(!result.error.isEmpty()) return stop(result.error);
            return inner;
        },&code,&problem);
        if(!problem.isEmpty() && result.error.isEmpty()) result.error=problem+" ("+QFileInfo(path).fileName()+")";
        return text;
    };
    const auto text=open(top);
    if(!result.error.isEmpty()) return fail(result.error);
    static const QRegularExpression readAny("\\bread\\b",QRegularExpression::CaseInsensitiveOption),readFile("\\bread\\s*\"",QRegularExpression::CaseInsensitiveOption);
    const auto use=code.contains(readFile) || code.count(readAny)>1?QString("read"):fileUse(code);
    if(!use.isEmpty()) return fail("The datafile uses "+use+", which reaches files outside the approval. Use #include instead.");
    result.model=text.toLatin1();
    return result;
}
QString queueCommandRefusal(const QString &commands)
{
    QString code,problem;
    scan(commands,[&problem](const QString &) { problem="The commands contain #include"; return QString(); },&code,&problem);
    if(!problem.isEmpty()) return problem;
    static const QRegularExpression files("\\b(read|dump|logfile|keylogfile|postscript|ooglfile|binary_off_file)\\b(?!\\s*:?=)|>\\s*\"|>>",QRegularExpression::CaseInsensitiveOption);
    // The one-letter commands that ask for a file name.
    static const QRegularExpression asks("\\b[dFP]\\b(?!\\s*:)");
    auto use=files.match(code).captured(0).trimmed();
    if(use.isEmpty()) use=asks.match(code).captured(0);
    if(use.isEmpty()) use=fileUse(code);
    return use.isEmpty()?QString():"The commands use "+use+". A queue case may not reach other files; its final state is saved for you.";
}
double queueBalance(const JobManager &jobs) { return jobs.hourBudget*3600-jobs.runtimeSeconds(); }
QJsonObject checkCaseQueue(const Policy &policy,const EnginePool &pool,const QString &project,const QString &id,double remaining,QString *error)
{
    error->clear(); const RunStore store(project);
    const auto queue=readQueue(store,id,error); if(!queue) return {};
    const auto build=pool.build(),approved=queue->manifest.value("engine_build").toString();
    QMap<QString,QString> states; QJsonArray rows; int completed=0,ready=0,failed=0; double reserved=0;
    for(const auto &v:queue->cases) {
        const auto spec=v.toObject(),row=checkCase(store,policy,project,id,spec,approved,build,states); const auto state=row.value("state").toString();
        states[spec.value("case").toString()]=state; rows.append(row);
        completed+=state=="completed"; failed+=state=="failed";
        if(state=="ready") { ++ready; reserved+=spec.value("time_s").toDouble(); }
    }
    QString refusal;
    if(!ready) refusal=completed==rows.size()?"Every case is completed":"No case can run";
    else if(!std::isfinite(remaining)) {
        const RunStore usage(project); usage.recordedSeconds();
        refusal=(usage.error().isEmpty()?"Earlier run time is unknown":usage.error())+". Recover that run, then restart this project's host (D-228).";
    } else if(remaining<reserved) refusal=QString("over_budget: %1 min remain, %2 min are reserved for %3 cases").arg(std::max(0.,remaining)/60,0,'f',1).arg(reserved/60,0,'f',1).arg(ready);
    return {{"queue_id",id},{"title",queue->manifest.value("title")},{"approved_at",queue->manifest.value("approved_at")},{"on_failure",queue->manifest.value("on_failure")},
        {"retry_once",queue->manifest.value("retry_once")},{"rows",rows},{"completed",completed},{"ready",ready},{"failed",failed},{"held",rows.size()-completed-ready},
        {"remaining_s",std::isfinite(remaining)?QJsonValue(std::max(0.,remaining)):QJsonValue(QJsonValue::Null)},{"reserved_s",reserved},{"can_resume",refusal.isEmpty()},{"refusal",refusal}};
}
ToolResult createCaseQueue(SessionManager &sessions,const EnginePool &pool,const QJsonObject &args)
{
    const auto list=args.value("cases").toArray(); const auto build=pool.build();
    if(list.isEmpty()) return refused("Give at least one case");
    if(list.size()>sessions.policy.budget.sweepPoints) return refused("over_budget: more cases than the project allows");
    if(build.isEmpty()) return refused("Cannot verify engine executable");
    const auto common=args.value("time_s").toDouble(300); QJsonArray cases; QMap<QString,QString> sources;
    for(int i=0;i<list.size();++i) {
        const auto in=list[i].toObject(); const auto key=QString::number(i+1),after=in.value("after").toString(),file=in.value("file").toString(),commands=in.value("commands").toString();
        auto bad=[&](const QString &why) { return refused("Case "+key+": "+why); };
        const double seconds=in.value("time_s").toDouble(common);
        if(!std::isfinite(seconds) || seconds<=0) return bad("time_s must be positive");
        if(!after.isEmpty() && !sources.contains(after)) return bad("after must name an earlier case number");
        if(file.isEmpty() && after.isEmpty()) return bad("give a file, or after to continue from an earlier case");
        if(const auto why=queueCommandRefusal(commands);!why.isEmpty()) return bad(why);
        QJsonObject spec{{"case",key},{"label",in.value("label").toString()},{"start",file.isEmpty()?"warm":"cold"},{"after",after},{"commands",commands},
            {"commands_sha256",digest(commands.toUtf8())},{"time_s",seconds}};
        if(file.isEmpty()) spec["source"]=sources.value(after);
        else {
            const auto source=readQueueSource(sessions.policy,sessions.project,file);
            if(!source.error.isEmpty()) return bad(source.error);
            const auto path=finalPath(expectedPath(sessions.project,file));
            spec["source"]=QFileInfo(path).fileName(); spec["file"]=storedPath(sessions.project,path); spec["source_sha256"]=source.sourceHash;
            spec["includes"]=source.includes; spec["model_sha256"]=digest(source.model);
        }
        sources[key]=spec.value("source").toString(); cases.append(spec);
    }
    RunStore store(sessions.project); store.diskGb=sessions.policy.budget.diskGb; QString folder;
    const auto id=store.create("case_queue",&folder); if(id.isEmpty()) return refused(store.error());
    const QJsonObject manifest{{"format_version",1},{"queue_id",id},{"title",args.value("title").toString("Case queue")},{"approved_at",QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
        {"approved_by",sessions.clientName},{"engine_build",build},{"on_failure",args.value("on_failure").toString("stop")},{"retry_once",args.value("retry_once").toBool()},{"cases",cases}};
    auto status=store.readJson(id,"status.json");
    if(!status || !store.writeArtifact(id,"queue.json",QJsonDocument(manifest).toJson())) return refused(store.error());
    // The queue is a saved record, not a running job: a lost host leaves only
    // the active case to recover.
    (*status)["status"]="saved"; (*status)["elapsed_s"]=0; (*status)["queue_sha256"]=store.artifactHash(id,"queue.json");
    if(!store.writeArtifact(id,"status.json",QJsonDocument(*status).toJson(),true)) return refused(store.error());
    return {{{"queue_id",id},{"cases",cases.size()},{"queue_sha256",status->value("queue_sha256")},{"manifest",QUrl::fromLocalFile(store.artifactPath(id,"queue.json")).toString()}},
        QString("Saved %1 approved cases as %2").arg(cases.size()).arg(id),{},false};
}
namespace {
class QueueExecution:public std::enable_shared_from_this<QueueExecution> {
public:
    SessionManager &sessions; EnginePool &pool; JobManager &jobs; JobHandle &job; RunStore store; ToolContext context;
    QPointer<SessionManager> owner; QPointer<JobManager> manager; QPointer<HeadlessWorkspace> worker;
    QString queue,workerId,build,key,commands; QJsonArray cases; bool skip=false,retryOnce=false;
    std::unique_ptr<QLockFile> lock; QMap<QString,QString> states,planned;
    QueueExecution(SessionManager &s,EnginePool &p,JobManager &j,JobHandle &h):sessions(s),pool(p),jobs(j),job(h),store(s.project),owner(&s),manager(&j) {}
    bool live() const { return owner && manager; }
    bool cancelled() const { return !live() || job.cancelled(); }
    void next() {
        if(!live()) return;
        if(cancelled()) { stop(job.budgetCancelled()?"over_budget":""); return; }
        for(;index<cases.size();++index) {
            spec=cases[index].toObject(); key=spec.value("case").toString();
            job.setProgress(index,cases.size(),"Case "+key+": checking inputs");
            const auto row=checkCase(store,sessions.policy,sessions.project,queue,spec,build,pool.build(),states);
            states[key]=row.value("state").toString();
            if(states[key]=="ready") { attempt=0; spent=0; job.setSchedule(ran,casesLeft()); launch(); return; }
            if(states[key]=="completed") {
                bool saved=false; const auto record=accepted(store,queue,key,&saved);
                if(!saved && !store.writeArtifact(queue,caseFile(key),QJsonDocument(*record).toJson())) { stop(store.error()); return; }
            }
        }
        stop();
    }
private:
    QJsonObject spec; int index=0,attempt=0,number=0,ran=0; double began=0,spent=0; quint64 ticket=0; bool closing=false;
    RunRecord record; std::shared_ptr<QTemporaryDir> temp; QTimer *deadline=nullptr;
    double left() const { return spec.value("time_s").toDouble()-spent-(job.elapsedSeconds()-began); }
    bool current(quint64 t) const { return live() && t==ticket && !closing; }
    // Cases still to run, without the dependents of a case that failed.
    int casesLeft() const {
        int left=0; auto now=planned; for(auto it=states.begin();it!=states.end();++it) now[it.key()]=it.value();
        for(int i=index;i<cases.size();++i) {
            const auto c=cases[i].toObject(); const auto name=c.value("case").toString(),after=c.value("after").toString();
            if(now.value(name)!="ready") continue;
            if(after.isEmpty() || QStringList{"completed","ready"}.contains(now.value(after))) ++left; else now[name]="blocked";
        }
        return left;
    }
    void launch() {
        if(queueBalance(jobs)<spec.value("time_s").toDouble()-spent) { stop("over_budget: the project time left is less than the case limit"); return; }
        ++attempt; ++ticket; closing=false; began=job.elapsedSeconds(); QString folder;
        record={}; record.kind="queue_case"; record.id=store.create(record.kind,&folder); record.target=queue; record.engineBuild=build;
        record.time=QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs); record.replay="not_run"; record.paramsJson="{}";
        if(record.id.isEmpty()) { stop(store.error()); return; }
        number=attempts(store,queue,key)+1; commands=spec.value("commands").toString()+"\nprintf \"EVOLVER_REPLAY_ENERGY %21.17g\\n\", total_energy\n";
        record.schedule=spec.value("commands").toString(); QByteArray model; QString why,from;
        const auto after=spec.value("after").toString();
        if(spec.value("start")=="cold") {
            const auto source=readQueueSource(sessions.policy,sessions.project,spec.value("file").toString()); model=source.model; why=source.error;
            if(why.isEmpty() && digest(model)!=spec.value("model_sha256").toString()) why="Inputs changed before launch";
        } else if(const auto previous=accepted(store,queue,after)) {
            from=previous->value("run_id").toString(); const auto bytes=readAll(store.artifactPath(from,"final.dmp"),&why);
            if(bytes) model=*bytes;
            if(why.isEmpty() && digest(model)!=previous->value("artifacts_sha256").toObject().value("final.dmp").toString()) why="Predecessor state changed before launch";
        } else why="Predecessor result unavailable";
        record.designSha256=digest(model);
        const QJsonObject reservation{{"format_version",1},{"queue_id",queue},{"case",key},{"attempt",number},{"run_id",record.id},{"engine_build",build},
            {"datafile_sha256",record.designSha256},{"commands_sha256",digest(commands.toUtf8())},{"predecessor",from}};
        if(!store.writeArtifact(record.id,"model.fe",model) || !store.writeArtifact(record.id,"run.cmd",commands.toUtf8())
            || !store.writeArtifact(queue,QString("attempt-%1-%2.json").arg(key).arg(number),QJsonDocument(reservation).toJson())) { fail(store.error(),true); return; }
        if(!why.isEmpty()) { fail(why,true); return; }
        auto status=store.readJson(record.id,"status.json");
        if(status) { (*status)["status"]="running"; (*status)["target"]=queue; }
        if(!status || !store.writeArtifact(record.id,"status.json",QJsonDocument(*status).toJson(),true)) { fail(store.error(),true); return; }
        worker=pool.acquire(&why,&build);
        if(!worker) { fail(why,true); return; }
        workerId=sessions.addWorkspace(worker); stage("loading");
        auto self=shared_from_this(); const auto t=ticket;
        deadline=new QTimer(owner.data()); deadline->setSingleShot(true);
        QObject::connect(deadline,&QTimer::timeout,deadline,[self,t] { if(self->current(t)) self->fail("Case time limit reached"); });
        deadline->start(int(std::min(left()*1000,2e9)));
        if(!worker->loadModel(store.artifactPath(record.id,"model.fe"),&why)) { fail(why); return; }
        awaitStudyReady(sessions,worker,context,[self,t](QString why) {
            if(!self->current(t)) return;
            if(!why.isEmpty()) { self->fail(why); return; }
            self->stage("solving");
            self->command("read "+Actions::quoteString(self->store.artifactPath(self->record.id,"run.cmd")),[self,t] {
                self->stage("reading results");
                self->worker->queryNumericalState([self,t](QJsonObject state,QString why) {
                    if(!self->current(t)) return;
                    bool ok=false; const double energy=state.value("total_energy").toString().toDouble(&ok);
                    if(why.isEmpty() && (!ok || !std::isfinite(energy))) why="Engine energy unavailable or non-finite";
                    if(!why.isEmpty()) { self->fail(why); return; }
                    self->save(state);
                });
            });
        });
    }
    void stage(const QString &name) { job.setProgress(index,cases.size(),QString("Case %1, attempt %2: %3").arg(key).arg(number).arg(name)); }
    void command(const QString &text,std::function<void()> done) {
        auto self=shared_from_this(); const auto t=ticket;
        runWorkspaceCommand(sessions,workerId,text+"\n",context,[self,t,done](const ToolResult &r) {
            if(!self->current(t)) return;
            if(r.isError || !self->worker) self->fail(r.summary); else done();
        },std::max(0.1,left()));
    }
    void save(const QJsonObject &state) {
        stage("saving"); temp=std::make_shared<QTemporaryDir>(store.artifactPath(record.id,"final.dmp")+"-XXXXXX");
        const auto path=temp->filePath("final.dmp"); QString why;
        if(!temp->isValid() || !sessions.policy.canWrite(path,&why)) { fail(why.isEmpty()?temp->errorString():why,true); return; }
        command("dump "+Actions::quoteString(path),[self=shared_from_this(),state,path] {
            if(QFileInfo(path).size()<=0) self->fail("The final state was not saved"); else self->finish({},false,state,path);
        });
    }
    // halt: the fault is not this case's own, so nothing else may start.
    void fail(const QString &why,bool halt=false) { finish(why.isEmpty()?"Case failed":why,halt,{},{}); }
    void finish(const QString &problem,bool halt,const QJsonObject &state,const QString &dump) {
        if(closing) return;
        closing=true; ++ticket;
        if(deadline) { deadline->stop(); deadline->deleteLater(); deadline=nullptr; }
        const bool lost=!halt && (!worker || worker->error()=="Engine exited or failed");
        const auto transcript=worker?worker->transcriptPath():QString();
        auto self=shared_from_this(); auto publish=[self,problem,halt,state,dump,lost,transcript] { self->publish(problem,halt,state,dump,lost,transcript); };
        if(!worker) { publish(); return; }
        QObject::connect(worker.data(),&QObject::destroyed,owner.data(),[publish] { publish(); });
        sessions.close(workerId);
    }
    void publish(QString problem,bool halt,const QJsonObject &state,const QString &dump,bool lost,const QString &transcript) {
        if(!live()) return;
        const bool stopped=cancelled();
        if(stopped) problem=job.budgetCancelled()?"over_budget":"Stopped";
        const double elapsed=job.elapsedSeconds()-began; spent+=elapsed;
        ToolResult out; out.isError=!problem.isEmpty(); out.summary=problem;
        out.structured={{"provenance",QJsonObject{{"queue_id",queue},{"case",key},{"attempt",number},{"engine_build",build},{"datafile_sha256",record.designSha256},{"commands_sha256",digest(commands.toUtf8())}}}};
        if(out.isError) out.structured["error"]=problem;
        if(stopped) out.structured["cancelled"]=true;
        if(!out.isError) out.extraContent={QJsonObject{{"type","resource_link"},{"uri",QUrl::fromLocalFile(dump).toString()},{"name","final.dmp"},{"mimeType","text/plain"}}};
        const auto saved=recordStudyRun(sessions,store,record,{},transcript,state,out,elapsed); temp.reset();
        if(saved.structured.value("run_id")!=record.id) { stop(saved.summary); return; }
        if(stopped || halt) { stop(stopped && !job.budgetCancelled()?QString():problem); return; }
        auto self=shared_from_this();
        if(problem.isEmpty()) {
            const auto accept=receipt(store,queue,key,record.id,number);
            if(!accept) { stop("Case "+key+" evidence changed during publication"); return; }
            if(!store.writeArtifact(queue,caseFile(key),QJsonDocument(*accept).toJson())) { stop(store.error()); return; }
            states[key]="completed"; ++ran;
        } else {
            if(lost && retryOnce && attempt==1 && spent<spec.value("time_s").toDouble()) {
                stage("restarting after a lost worker");
                QTimer::singleShot(1000,owner.data(),[self] { if(self->cancelled()) self->stop(); else self->launch(); });
                return;
            }
            const QJsonObject failure{{"format_version",1},{"queue_id",queue},{"case",key},{"state","failed"},{"run_id",record.id},{"attempt",number},{"reason",problem},
                {"transcript_sha256",store.artifactHash(record.id,"transcript.txt")}};
            if(!store.writeArtifact(queue,caseFile(key),QJsonDocument(failure).toJson())) { stop(store.error()); return; }
            states[key]="failed"; ++ran; // a replaced attempt is not another case
            if(!skip) { stop("Case "+key+" failed: "+problem); return; }
        }
        ++index; QTimer::singleShot(0,owner.data(),[self] { self->next(); });
    }
    void stop(const QString &error={}) {
        if(!live()) return;
        lock->unlock(); QString why; auto result=checkCaseQueue(sessions.policy,pool,sessions.project,queue,queueBalance(jobs),&why);
        result["ran"]=ran; if(!error.isEmpty()) result["error"]=error;
        if(error.startsWith("over_budget")) { result["needs_confirmation"]=true; result["kind"]="over_budget"; }
        const int completed=result.value("completed").toInt();
        result["partial"]=completed!=cases.size() && !(job.cancelled() && !ran);
        auto status=store.readJson(queue,"status.json");
        if(status && completed==cases.size()) { (*status)["status"]="ok"; if(!store.writeArtifact(queue,"status.json",QJsonDocument(*status).toJson(),true)) status.reset(); }
        if(!status || !why.isEmpty()) { job.fail(why.isEmpty()?store.error():why); return; }
        result.remove("rows"); job.finish(result);
    }
};
QJsonObject brief(QJsonObject check)
{
    // Only a held case needs its file-by-file comparison in the reply.
    QJsonArray rows;
    for(const auto &v:check.value("rows").toArray()) { auto row=v.toObject(); if(row.value("state")!="changed") row.remove("checks"); rows.append(row); }
    check["rows"]=rows; return check;
}
}
ToolResult runCaseQueue(SessionManager &sessions,EnginePool &pool,JobManager &jobs,const QString &id,const QueueRequest &request,ToolContext ctx)
{
    QString why; const auto check=checkCaseQueue(sessions.policy,pool,sessions.project,id,queueBalance(jobs),&why);
    if(!why.isEmpty()) return refused(why);
    if(!check.value("can_resume").toBool()) return refused(check.value("refusal").toString());
    RunStore store(sessions.project);
    auto lock=std::make_shared<std::unique_ptr<QLockFile>>(new QLockFile(QFileInfo(store.artifactPath(id,"queue.json")).absolutePath()+"/queue.lock"));
    (*lock)->setStaleLockTime(0);
    if(!(*lock)->tryLock(0)) return refused("This queue is already running");
    const auto job=jobs.start("case_queue_run",{},[&sessions,&pool,&jobs,id,request,ctx,lock,rows=check.value("rows").toArray()](JobHandle &h) {
        auto run=std::make_shared<QueueExecution>(sessions,pool,jobs,h); run->lock=std::move(*lock); run->store.diskGb=sessions.policy.budget.diskGb; QString why;
        const auto queue=readQueue(run->store,id,&why); if(!queue) { h.fail(why); return; }
        for(const auto &v:rows) run->planned[v.toObject().value("case").toString()]=v.toObject().value("state").toString();
        run->queue=id; run->cases=queue->cases; run->build=queue->manifest.value("engine_build").toString();
        run->skip=(request.onFailure.isEmpty()?queue->manifest.value("on_failure").toString():request.onFailure)=="skip";
        run->retryOnce=request.retryOnce.value_or(queue->manifest.value("retry_once").toBool());
        run->context=ctx; run->context.jobUsage=true; std::weak_ptr<QueueExecution> weak=run;
        run->context.cancelled=[weak] { const auto r=weak.lock(); return !r || r->cancelled(); };
        h.watchOutput([weak]()->qint64 { const auto r=weak.lock(); return r && r->worker?QFileInfo(r->worker->transcriptPath()).size():0; });
        h.setCancelHandler([weak] { if(const auto r=weak.lock()) if(r->worker) r->worker->cancel(); });
        run->next();
    });
    return {jobJson(*jobs.status(job),true),QString("%1 cases queued").arg(check.value("ready").toInt()),{},false};
}
void registerCaseQueueTools(ToolRegistry &tools,SessionManager &sessions,EnginePool &pool,JobManager &jobs)
{
    ToolSpec t; t.toolset="jobs"; const auto id=prop("string","Saved queue id");
    t.name="case_queue_create"; t.title="Approve case queue";
    t.description="Save an ordered queue of datafiles and commands with the hashes of every input and the engine. Starts nothing.";
    t.inputSchema=objectSchema({{"title",prop("string",{})},{"cases",prop("array","Each {file, commands, label, after, time_s}. after names an earlier case number; without file the case continues from its final state")},
        {"time_s",prop("number","Time limit per case, default 300")},{"on_failure",enumProp({"stop","skip"},"Default stop")},{"retry_once",prop("boolean","Replace a lost worker once")}},{"cases"});
    t.outputSchema=objectSchema({{"queue_id",prop("string",{})},{"cases",prop("integer",{})},{"queue_sha256",prop("string",{})},{"manifest",prop("string",{})}},{"queue_id","cases","queue_sha256","manifest"});
    t.handler=[&sessions,&pool](const QJsonObject &a,ToolContext,ToolReply reply) { reply(createCaseQueue(sessions,pool,a)); }; tools.add(t);
    t.name="case_queue_check"; t.title="Check case queue"; t.readOnly=true; t.idempotent=true;
    t.description="Compare a saved queue with its approval: paths, permissions, includes, commands, engine, results and remaining time. Starts nothing.";
    t.inputSchema=objectSchema({{"queue",id}},{"queue"}); t.outputSchema={{"type","object"}};
    t.handler=[&sessions,&pool,&jobs](const QJsonObject &a,ToolContext,ToolReply reply) {
        QString why; const auto check=checkCaseQueue(sessions.policy,pool,sessions.project,a.value("queue").toString(),queueBalance(jobs),&why);
        if(!why.isEmpty()) { reply(refused(why)); return; }
        reply({brief(check),QString("%1 completed, %2 ready, %3 held").arg(check.value("completed").toInt()).arg(check.value("ready").toInt()).arg(check.value("held").toInt()),{},false});
    }; tools.add(t);
    t.name="case_queue_run"; t.title="Resume case queue"; t.readOnly=false; t.idempotent=false; t.destructive=true;
    t.description="Start or resume a saved queue. Runs only cases whose inputs match the approval, keeps completed results and holds changed cases with their dependents.";
    t.inputSchema=objectSchema({{"queue",id},{"on_failure",enumProp({"stop","skip"},"Replace the saved policy for this run")},{"retry_once",prop("boolean",{})}},{"queue"}); t.outputSchema=jobSchema();
    t.handler=[&sessions,&pool,&jobs](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        QueueRequest request{a.value("on_failure").toString(),{}};
        if(a.contains("retry_once")) request.retryOnce=a.value("retry_once").toBool();
        reply(runCaseQueue(sessions,pool,jobs,a.value("queue").toString(),request,ctx));
    }; tools.add(t);
}
}

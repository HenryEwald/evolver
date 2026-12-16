#include "runstore.h"
#include "version.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonArray>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStringDecoder>
#include <cmath>
#include <limits>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <csignal>
#endif
namespace Mcp {
namespace {
// D-228: used only on the host event-loop thread, independently of store lifetimes.
struct LiveRun { QString path,kind; QElapsedTimer timer; Policy paths; };
QVector<LiveRun> liveRuns;
void registerLive(const QString &path,const QString &kind,const Policy &paths)
{
    static bool connected=false;
    if(!connected && QCoreApplication::instance()) {
        QObject::connect(QCoreApplication::instance(),&QCoreApplication::aboutToQuit,[] { RunStore::markLiveRunsInterrupted(); });
        connected=true;
    }
    for(const auto &entry:liveRuns) if(entry.path==path && entry.kind==kind) return;
    LiveRun entry{path,kind,{},paths}; entry.timer.start(); liveRuns.append(entry);
}
const QByteArray header="run_id,time,target,kind,design_sha256,params,engine_build,schedule,coefficient,energy,converged,status,replay";
QString digest(const QByteArray &bytes) { return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()); }
bool safeName(const QString &name) { return QRegularExpression("^[A-Za-z0-9][A-Za-z0-9_.-]{0,127}$").match(name).hasMatch(); }
QByteArray rowBytes(const QStringList &fields)
{ QStringList cells; for(auto text:fields) { text.replace('"',"\"\""); cells.append('"'+text+'"'); } return (cells.join(',')+"\r\n").toUtf8(); }
std::optional<QVector<QStringList>> rows(const QByteArray &bytes)
{
    QStringDecoder decoder(QStringDecoder::Utf8,QStringConverter::Flag::Stateless); QString text=decoder(bytes);
    if(decoder.hasError()) return {};
    if(text.startsWith(QChar(0xfeff))) text.remove(0,1);
    QVector<QStringList> result; QStringList row; QString field; bool quoted=false,closed=false;
    for(qsizetype i=0;i<text.size();++i) { const auto c=text[i];
        if(quoted) { if(c=='"') { if(i+1<text.size() && text[i+1]=='"') { field+='"'; ++i; } else { quoted=false; closed=true; } } else field+=c; continue; }
        if(c==',') { row.append(field); field.clear(); closed=false; }
        else if(c=='\n' || c=='\r') {
            if(c=='\r') { if(i+1>=text.size() || text[i+1]!='\n') return {}; ++i; }
            row.append(field); result.append(row); field.clear(); row.clear(); closed=false;
        } else if(c=='"') { if(!field.isEmpty() || closed) return {}; quoted=true; }
        else { if(closed) return {}; field+=c; }
    }
    if(quoted) return {};
    if(closed || !field.isEmpty() || !row.isEmpty()) { row.append(field); result.append(row); }
    return result;
}
}
RunStore::RunStore(QString directory):project(QFileInfo(directory).canonicalFilePath())
{
    if(project.isEmpty()) { diagnostic="Project directory does not exist"; return; }
    const auto root=QDir(project).filePath("runs");
#ifdef Q_OS_WIN
    constexpr auto sensitivity=Qt::CaseInsensitive;
#else
    constexpr auto sensitivity=Qt::CaseSensitive;
#endif
    if(QFileInfo(root).exists() && QFileInfo(root).canonicalFilePath().compare(root,sensitivity)!=0) { diagnostic="Runs directory must not redirect outside its project location"; return; }
    paths.addRoot(root,true);
}
bool processAlive(qint64 pid)
{
    if(pid<=0) return true;
#ifdef Q_OS_WIN
    if(pid>0xffffffffLL) return true;
    HANDLE handle=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(pid));
    if(!handle) return GetLastError()!=ERROR_INVALID_PARAMETER;
    DWORD code=0; const bool alive=!GetExitCodeProcess(handle,&code) || code==STILL_ACTIVE;
    CloseHandle(handle); return alive;
#else
    return kill(pid,0)==0 || errno==EPERM;
#endif
}
std::optional<QJsonObject> RunStore::recoverInterrupted(const QString &id,const RunRecovery &request,QString *error)
{
    auto refuse=[&](const QString &why)->std::optional<QJsonObject> { diagnostic=why; if(error) *error=why; return {}; };
    const auto original=read(artifactPath(id,"status.json"));
    const auto document=original?QJsonDocument::fromJson(*original):QJsonDocument(); auto status=document.object();
    const bool unfinished=QStringList{"queued","running"}.contains(status.value("status").toString());
    if(!original || !document.isObject() || status.value("kind")!="evolver-mcp-run" || status.value("id")!=id || (!unfinished && status.value("replay")!="running")) return refuse("Run is not interrupted");
    // A replay of a finished run names its own owner; the solve owner is not kept in terminal metadata.
    const QString ownerKey=!unfinished && status.contains("replay_owner")?"replay_owner":"owner";
    const bool recordedOwner=status.contains(ownerKey);
    if(recordedOwner) {
        const auto pid=status.value(ownerKey).toObject().value("pid").toInteger(-1);
        if(pid<=0 || !request.alive || request.alive(pid)) return refuse("Owning host "+QString::number(pid)+" is still running");
    } else if(!request.legacyOwnerExited) return refuse("Run has no recorded owner; verify that no host owns it and pass --legacy-owner-exited");
    const auto start=QDateTime::fromString(status.value("time").toString(),Qt::ISODateWithMs).toUTC();
    const auto now=request.now.toUTC(),end=request.endedBefore.isValid()?request.endedBefore.toUTC():now;
    if(!start.isValid() || !now.isValid() || end<start || end>now.addSecs(1)) return refuse("Invalid recovery interval");
    if(request.reason.trimmed().isEmpty() || request.reason.size()>1000) return refuse("Recovery reason is required and must be at most 1000 characters");
    Policy projectPaths; projectPaths.addRoot(project,false);
    auto projectFile=[&](const QString &path)->QString {
        const auto resolved=projectPaths.resolve(path,project);
        if(!projectPaths.canRead(resolved,&diagnostic) || !QFileInfo(resolved).isFile()) { diagnostic="Recovery file must exist inside the project: "+path; return {}; }
        return QFileInfo(resolved).canonicalFilePath();
    };
    QJsonArray activity,evidence; QSet<QString> seen;
    auto addActivity=[&](const QString &path)->bool {
        const auto resolved=projectFile(path); if(resolved.isEmpty()) return false;
        if(seen.contains(resolved)) return true;
        seen.insert(resolved); const auto modified=QFileInfo(resolved).lastModified().toUTC();
        const auto relative=QDir(project).relativeFilePath(resolved);
        if(!modified.isValid() || end<modified) { diagnostic="ended-before precedes recorded activity "+relative+" "+modified.toString(Qt::ISODateWithMs); return false; }
        activity.append(QJsonObject{{"path",relative},{"modified_at",modified.toString(Qt::ISODateWithMs)}}); return true;
    };
    QDirIterator entries(QFileInfo(artifactPath(id,"status.json")).absolutePath(),QDir::Files|QDir::Hidden,QDirIterator::Subdirectories);
    while(entries.hasNext()) if(!addActivity(entries.next())) return refuse(diagnostic);
    for(const auto &path:request.activity) if(!addActivity(path)) return refuse(diagnostic);
    for(const auto &path:request.evidence) {
        const auto resolved=projectFile(path); if(resolved.isEmpty()) return refuse(diagnostic);
        QFile file(resolved); QCryptographicHash hash(QCryptographicHash::Sha256);
        if(!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) return refuse("Cannot read recovery evidence: "+path);
        evidence.append(QJsonObject{{"path",QDir(project).relativeFilePath(resolved)},{"sha256",QString::fromLatin1(hash.result().toHex())}});
    }
    const auto backup=artifactPath(id,"status.original.json");
    if(backup.isEmpty()) return refuse(diagnostic);
    if(QFileInfo::exists(backup)) return refuse("Recovery already attempted for "+id);
    if(!write(backup,*original,false)) return refuse(diagnostic);
    const double charged=unfinished?start.msecsTo(end)/1000.0:0;
    if(unfinished) { status["status"]="interrupted"; status["elapsed_s"]=charged; }
    if(status.value("replay")=="running") { status["replay"]="interrupted"; status.remove("replay_work"); status.remove("replay_owner"); }
    status["recovery"]=QJsonObject{{"recovered_at",now.toString(Qt::ISODateWithMs)},{"reason",request.reason},
        {"end_basis",request.endedBefore.isValid()?"ended_before":"recovery_time"},{"ended_before",end.toString(Qt::ISODateWithMs)},
        {"charged_s",charged},{"owner_check",recordedOwner?"recorded_owner_exited":"legacy_owner_attested"},
        {"activity",activity},{"evidence",evidence},{"original_status_sha256",digest(*original)}};
    if(!writeArtifact(id,"status.json",QJsonDocument(status).toJson(),true)) return refuse(diagnostic);
    RunRecord row; bool found=false;
    const auto records=readLedger(); if(!diagnostic.isEmpty()) return refuse(diagnostic);
    for(auto it=records.crbegin();it!=records.crend();++it) if(it->id==id) { row=*it; found=true; break; }
    if(!found) {
        row.id=id; row.time=status.value("time").toString(); row.target=status.value("target").toString(); row.kind=status.value("run_kind").toString();
        row.designSha256=status.value("design_sha256").toString(); row.engineBuild=status.value("engine_build").toString(); row.schedule=status.value("schedule").toString();
    }
    // A replay-only recovery keeps the finished solve's result; replay_cli compares against this row's energy.
    if(unfinished) { row.energy.clear(); row.converged=false; row.status="interrupted"; }
    row.replay=status.value("replay").toString();
    QString why; if(!append(row,&why)) return refuse(why);
    diagnostic.clear(); if(error) error->clear(); return status;
}
QString RunStore::artifactPath(const QString &id,const QString &name) const
{
    if(!safeName(id) || !safeName(name)) { diagnostic="Invalid run id or artifact name"; return {}; }
    const auto path=QDir(project).filePath("runs/"+id+"/"+name); QString why;
    if(!paths.canRead(path,&why)) { diagnostic=why; return {}; } return path;
}
std::optional<QByteArray> RunStore::read(const QString &path) const
{
    QString why; if(path.isEmpty() || !paths.canRead(path,&why)) { diagnostic=why.isEmpty()?"Invalid artifact path":why; return {}; }
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) { diagnostic=file.errorString(); return {}; }
    if(file.size()>32*1024*1024) { diagnostic="Run metadata file exceeds 32 MiB"; return {}; }
    return file.readAll();
}
bool RunStore::room(const QString &path,qint64 bytes) const
{
    if(path.isEmpty() || !paths.canWrite(path,&diagnostic)) return false;
    qint64 used=0; QDirIterator entries(project,QDir::Files|QDir::Hidden|QDir::NoSymLinks,QDirIterator::Subdirectories);
    while(entries.hasNext()) { entries.next(); used+=entries.fileInfo().size(); }
    if(double(used)+bytes-(QFileInfo::exists(path)?QFileInfo(path).size():0)>diskGb*1024*1024*1024) { diagnostic="over_budget"; return false; }
    return true;
}
bool RunStore::write(const QString &path,const QByteArray &bytes,bool overwrite)
{
    diagnostic.clear();
    if(QFileInfo::exists(path) && !overwrite) { diagnostic="overwrite"; return false; }
    if(!room(path,bytes.size())) return false;
    if(!QDir().mkpath(QFileInfo(path).absolutePath())) { diagnostic="Cannot create artifact directory"; return false; }
    if(overwrite) { QSaveFile file(path); if(file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size() && file.commit()) return true; diagnostic=file.errorString(); }
    else { QFile file(path); if(file.open(QIODevice::WriteOnly|QIODevice::NewOnly)) { if(file.write(bytes)==bytes.size() && file.flush()) return true; diagnostic=file.errorString(); file.close(); file.remove(); } else diagnostic=file.errorString(); }
    return false;
}
bool RunStore::writeArtifact(const QString &id,const QString &name,const QByteArray &bytes,bool overwrite)
{ const auto path=artifactPath(id,name); return !path.isEmpty() && write(path,bytes,overwrite); }
bool RunStore::appendArtifact(const QString &id,const QString &name,const QByteArray &bytes,qint64 reserveBytes)
{
    diagnostic.clear(); const auto path=artifactPath(id,name);
    if(path.isEmpty() || reserveBytes<0 || !room(path,QFileInfo(path).size()+bytes.size()+reserveBytes)) return false;
    QFile file(path);
    if(file.open(QIODevice::WriteOnly|QIODevice::Append) && file.write(bytes)==bytes.size() && file.flush()) return true;
    diagnostic=file.errorString(); return false;
}
std::optional<QJsonObject> RunStore::readJson(const QString &id,const QString &name) const
{
    const auto bytes=read(artifactPath(id,name)); if(!bytes) return {};
    QJsonParseError error; const auto doc=QJsonDocument::fromJson(*bytes,&error);
    if(error.error!=QJsonParseError::NoError || !doc.isObject()) { diagnostic="Invalid run JSON: "+error.errorString(); return {}; }
    return doc.object();
}
QString RunStore::artifactHash(const QString &id,const QString &name) const
{
    const auto path=artifactPath(id,name); if(path.isEmpty()) return {};
    QFile file(path); QCryptographicHash hash(QCryptographicHash::Sha256);
    if(!file.open(QIODevice::ReadOnly) || !hash.addData(&file)) { diagnostic=file.errorString(); return {}; }
    return QString::fromLatin1(hash.result().toHex());
}
bool RunStore::copyArtifact(const QString &id,const QString &name,const QString &source)
{
    const auto path=artifactPath(id,name); if(path.isEmpty() || !paths.canRead(source,&diagnostic)) return false;
    if(QFileInfo::exists(path)) { diagnostic="overwrite"; return false; }
    if(!room(path,QFileInfo(source).size())) return false;
    QFile input(source),output(path);
    if(!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly|QIODevice::NewOnly)) { diagnostic=!input.isOpen()?input.errorString():output.errorString(); return false; }
    while(!input.atEnd()) { const auto bytes=input.read(65536); if((bytes.isEmpty() && input.error()!=QFile::NoError) || output.write(bytes)!=bytes.size()) { diagnostic="Artifact copy failed"; output.close(); output.remove(); return false; } }
    if(!output.flush()) { diagnostic=output.errorString(); output.close(); output.remove(); return false; } return true;
}
QString RunStore::create(const QString &kind,QString *folder)
{
    folder->clear(); diagnostic.clear(); const auto stamp=QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss");
    const auto root=QDir(project).filePath("runs");
    if(!paths.canWrite(root,&diagnostic) || !QDir().mkpath(root)) { if(diagnostic.isEmpty()) diagnostic="Cannot create runs directory"; return {}; }
    for(int n=1;n<=100000;++n) {
        const QString id=stamp+"-"+QString::number(n),path=QDir(root).filePath(id);
        if(!paths.canWrite(path,&diagnostic)) return {};
        if(QDir().mkdir(path)) {
            const QJsonObject status{{"kind","evolver-mcp-run"},{"format_version",1},{"id",id},{"run_kind",kind},{"time",QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},{"status","queued"},{"owner",QJsonObject{{"pid",QCoreApplication::applicationPid()},{"host",QFileInfo(QCoreApplication::applicationFilePath()).fileName()}}}};
            if(!writeArtifact(id,"status.json",QJsonDocument(status).toJson())) return {};
            registerLive(artifactPath(id,"status.json"),"run",paths);
            *folder=path; return id;
        }
        if(!QFileInfo(path).isDir()) { diagnostic="Cannot create run directory: "+path; return {}; }
    }
    diagnostic="Run id allocation exhausted"; return {};
}
void RunStore::markReplayLive(const QString &id)
{ const auto path=artifactPath(id,"status.json"); if(!path.isEmpty()) registerLive(path,"replay",paths); }
void RunStore::markLiveRunsInterrupted()
{
    for(const auto &entry:liveRuns) {
        QString why;
        if(!entry.paths.canRead(entry.path,&why) || !entry.paths.canWrite(entry.path,&why)) continue;
        QFile input(entry.path); if(!input.open(QIODevice::ReadOnly) || input.size()>32*1024*1024) continue;
        QJsonParseError error; const auto doc=QJsonDocument::fromJson(input.readAll(),&error); input.close();
        if(error.error!=QJsonParseError::NoError || !doc.isObject()) continue;
        auto status=doc.object();
        if(entry.kind=="run") {
            if(!QStringList{"queued","running"}.contains(status.value("status").toString())) continue;
            double seconds=QString::number(entry.timer.elapsed()/1000.0,'f',3).toDouble();
            const auto elapsed=status.value("elapsed_s");
            if(elapsed.isDouble()) seconds=std::max(seconds,elapsed.toDouble());
            status["status"]="interrupted"; status["elapsed_s"]=seconds;
            status["interruption"]=QJsonObject{{"at",QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},{"basis","host_shutdown"},{"host_pid",QCoreApplication::applicationPid()}};
        } else {
            if(status.value("replay")!="running") continue;
            status.remove("replay_work"); status.remove("replay_owner");
            status["replay"]="interrupted";
        }
        const auto bytes=QJsonDocument(status).toJson(); QSaveFile output(entry.path);
        if(output.open(QIODevice::WriteOnly) && output.write(bytes)==bytes.size()) output.commit();
    }
    liveRuns.clear();
}
QString RunStore::cacheKey(const QByteArray &datafile,const QJsonObject &params,const QString &build,const QString &schedule)
{ return digest(QJsonDocument(QJsonObject{{"datafile_sha256",digest(datafile)},{"params",params},{"engine_build",build},{"schedule",schedule},{"catalog_version",catalogVersion()}}).toJson(QJsonDocument::Compact)); }
QVector<RunRecord> RunStore::readLedger() const
{
    diagnostic.clear(); const auto path=QDir(project).filePath("runs/ledger.csv");
    if(!paths.canRead(path,&diagnostic)) return {};
    if(!QFileInfo::exists(path)) return {};
    const auto bytes=read(path); if(!bytes) return {};
    const auto parsed=rows(*bytes); QVector<RunRecord> result;
    if(!parsed || parsed->isEmpty() || parsed->first()!=QString::fromLatin1(header).split(',')) { diagnostic="Invalid run ledger header or RFC 4180 data"; return {}; }
    for(int i=1;i<parsed->size();++i) {
        const auto &f=(*parsed)[i];
        if(f.size()!=13 || !safeName(f.value(0)) || !QStringList{"true","false","1","0"}.contains(f.value(10))) { diagnostic="Invalid run ledger row "+QString::number(i+1); return {}; }
        RunRecord r; r.id=f[0]; r.time=f[1]; r.target=f[2]; r.kind=f[3]; r.designSha256=f[4]; r.paramsJson=f[5]; r.engineBuild=f[6]; r.schedule=f[7]; r.coefficient=f[8]; r.energy=f[9]; r.converged=f[10]=="true" || f[10]=="1"; r.status=f[11]; r.replay=f[12]; result.append(r);
    }
    return result;
}
QVector<RunRecord> RunStore::query(const QString &target,const QString &kind,int last) const
{
    const auto source=readLedger(); QVector<RunRecord> result; QSet<QString> seen;
    if(last<=0) return result;
    for(auto it=source.crbegin();it!=source.crend() && result.size()<last;++it) {
        if(seen.contains(it->id)) continue;
        seen.insert(it->id);
        if((target.isEmpty() || target==it->target) && (kind.isEmpty() || kind==it->kind)) result.append(*it);
    }
    return result;
}
bool RunStore::append(const RunRecord &r,QString *error)
{
    diagnostic.clear(); const auto path=QDir(project).filePath("runs/ledger.csv");
    if(!safeName(r.id) || !paths.canWrite(path,&diagnostic)) { if(diagnostic.isEmpty()) diagnostic="Invalid run id"; *error=diagnostic; return false; }
    if(!QDir().mkpath(QFileInfo(path).absolutePath())) { diagnostic="Cannot create ledger directory"; *error=diagnostic; return false; }
    QLockFile lock(path+".lock");
    if(!lock.tryLock(0)) { diagnostic="Run ledger lock unavailable ("+QString::number(int(lock.error()))+")"; *error=diagnostic; return false; }
    readLedger(); if(!diagnostic.isEmpty()) { *error=diagnostic; return false; }
    QByteArray bytes=header+"\r\n";
    if(QFileInfo::exists(path)) { const auto old=read(path); if(!old) { *error=diagnostic; return false; } bytes=*old; if(!bytes.endsWith('\n')) bytes+="\r\n"; }
    bytes+=rowBytes({r.id,r.time,r.target,r.kind,r.designSha256,r.paramsJson,r.engineBuild,r.schedule,r.coefficient,r.energy,r.converged?"true":"false",r.status,r.replay});
    const bool ok=write(path,bytes,true); *error=diagnostic; return ok;
}
std::optional<RunRecord> RunStore::findCached(const QString &key) const
{
    const auto records=query({},{},std::numeric_limits<int>::max()); if(!diagnostic.isEmpty()) return {};
    for(const auto &r:records) {
        if(r.status!="ok") continue;
        const auto status=readJson(r.id,"status.json"); if(!status || status->value("id")!=r.id || status->value("status")!="ok" || status->value("cache_key")!=key) continue;
        const auto model=read(artifactPath(r.id,"model.fe")); QJsonParseError error; const auto params=QJsonDocument::fromJson(r.paramsJson.toUtf8(),&error);
        if(!model || !params.isObject() || error.error!=QJsonParseError::NoError || cacheKey(*model,params.object(),r.engineBuild,r.schedule)!=key) continue;
        bool intact=true;
        for(const auto &name:{"model.fe","run.cmd","transcript.txt","results.json"}) { const auto hash=artifactHash(r.id,name); if(hash.isEmpty() || hash!=status->value(QString(name)+"_sha256").toString()) { intact=false; break; } }
        const auto extras=status->value("artifacts_sha256").toObject();
        for(auto it=extras.begin();intact && it!=extras.end();++it) { const auto hash=artifactHash(r.id,it.key()); if(hash.isEmpty() || hash!=it.value().toString()) intact=false; }
        if(intact && readJson(r.id,"results.json")) { diagnostic.clear(); return r; }
    }
    diagnostic.clear(); return {};
}
QJsonObject RunStore::replayEvidence(const RunRecord &r) const
{
    // The solve result stays frozen; only the verification status moves on (D-215).
    // status.json is written before the ledger row, so a mismatch means an
    // incomplete write or a foreign edit: report it instead of choosing a side.
    const auto saved=diagnostic; QJsonObject evidence{{"replay_ledger",r.replay}};
    // A ledger row without a run folder (rows written by research scripts) keeps its own verdict.
    const auto path=artifactPath(r.id,"status.json"); diagnostic=saved;
    if(path.isEmpty() || !QFileInfo::exists(path)) { evidence["replay"]=r.replay; evidence["replay_source"]="ledger"; return evidence; }
    const auto status=readJson(r.id,"status.json"); diagnostic=saved;
    if(!status || status->value("kind")!="evolver-mcp-run" || status->value("id")!=r.id || !status->value("replay").isString()) {
        evidence["replay"]="unknown"; evidence["replay_conflict"]=QJsonObject{{"reason","status_unreadable"},{"ledger",r.replay}}; return evidence;
    }
    const auto current=status->value("replay").toString(); evidence["replay_status"]=current;
    if(status->value("replay_cli_sha256").isString()) evidence["replay_cli_sha256"]=status->value("replay_cli_sha256");
    if(current=="running" || current=="interrupted" || current==r.replay) { evidence["replay"]=current; return evidence; }
    evidence["replay"]="conflict";
    evidence["replay_conflict"]=QJsonObject{{"reason",r.replay=="not_run" || r.replay=="running"?"ledger_incomplete":"status_ledger_differ"},{"status",current},{"ledger",r.replay}};
    return evidence;
}
double RunStore::usageSeconds() const
{
    const auto path=QDir(project).filePath("runs/usage.csv");
    if(!paths.canRead(path,&diagnostic)) return std::numeric_limits<double>::infinity();
    if(!QFileInfo::exists(path)) return 0;
    const auto bytes=read(path); const auto parsed=bytes?rows(*bytes):std::nullopt;
    auto invalid=[&] { diagnostic="Invalid usage ledger"; return std::numeric_limits<double>::infinity(); };
    if(!parsed || parsed->isEmpty() || parsed->first()!=QStringList{"time","tool","session","elapsed_s"}) return invalid();
    double seconds=0;
    for(int i=1;i<parsed->size();++i) {
        const auto &row=(*parsed)[i]; bool ok=false; const double value=row.value(3).toDouble(&ok);
        if(row.size()!=4 || !QDateTime::fromString(row.value(0),Qt::ISODateWithMs).isValid() || row.value(1).isEmpty() || row.value(2).isEmpty() || !ok || !std::isfinite(value) || value<0) return invalid();
        seconds+=value; if(!std::isfinite(seconds)) return invalid();
    }
    return seconds;
}
bool RunStore::appendUsage(const QString &tool,const QString &session,double seconds,QString *error)
{
    diagnostic.clear(); const auto path=QDir(project).filePath("runs/usage.csv");
    auto refuse=[&](const QString &why) { diagnostic=why; if(error) *error=why; return false; };
    if(tool.isEmpty() || session.isEmpty() || !std::isfinite(seconds) || seconds<0) return refuse("Invalid usage row");
    if(!paths.canWrite(path,&diagnostic)) return refuse(diagnostic);
    if(!QDir().mkpath(QFileInfo(path).absolutePath())) return refuse("Cannot create ledger directory");
    QLockFile lock(path+".lock"); if(!lock.tryLock(0)) return refuse("Usage ledger lock unavailable");
    if(!std::isfinite(usageSeconds())) return refuse(diagnostic);
    QByteArray bytes="time,tool,session,elapsed_s\r\n";
    if(QFileInfo::exists(path)) { const auto old=read(path); if(!old) return refuse(diagnostic); bytes=*old; if(!bytes.endsWith('\n')) bytes+="\r\n"; }
    bytes+=rowBytes({QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs),tool,session,QString::number(seconds,'g',17)});
    const bool ok=write(path,bytes,true); if(error) *error=diagnostic; return ok;
}
double RunStore::recordedSeconds() const
{
    diagnostic.clear(); double seconds=0; const auto root=QDir(project).filePath("runs");
    if(!paths.canRead(root,&diagnostic)) return std::numeric_limits<double>::infinity();
    const auto names=QDir(root).entryList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks);
    for(const auto &id:names) {
        const auto path=artifactPath(id,"status.json"); if(path.isEmpty() || !QFileInfo::exists(path)) continue;
        const auto status=readJson(id,"status.json"); if(!status) return std::numeric_limits<double>::infinity();
        if(status->value("kind")!="evolver-mcp-run") continue;
        const auto value=status->value("elapsed_s"); const double elapsed=value.toDouble(-1);
        if(!value.isDouble() || !std::isfinite(elapsed) || elapsed<0 || status->value("replay")=="running" || QStringList{"queued","running"}.contains(status->value("status").toString())) { diagnostic="Interrupted run has unknown elapsed time: "+id; return std::numeric_limits<double>::infinity(); }
        seconds+=elapsed;
    }
    return seconds+usageSeconds();
}
}

// Phase 20 - checkpoints and recovery.
//
// This is deliberately not an Undo (D-010, GUI_PLAN.md section 6). Nothing
// here inverts a command, reconstructs a solver's internal history or reverses
// anything that happened outside the surface. What it provides is narrower and
// actually true:
//
//   * a *checkpoint* is a labelled pair of files - the engine's own `dump` of
//     the live surface, plus a manifest describing what that dump was taken
//     from - written only when the engine is at a ready main boundary with a
//     model and a published snapshot, and only after the dump it just wrote
//     has been read back and identified as a real engine dump;
//   * a *restore* loads that dump through the ordinary engine model route and
//     then compares the restored state with what the manifest recorded,
//     reporting the actual relative difference against the fidelity measured
//     in phase 19 (`planning/gui/validation/19-dump-reload/audit.txt`);
//   * an *autosave* is the same thing, bounded: at most one per interval, at
//     most `autosaveKeep` kept, the oldest deleted when a new one is written;
//   * each live window locks its own recovery record. An unclean shutdown
//     leaves the record available for an explicit choice on a later start.
//
// A manifest whose dump is missing, the wrong size, the wrong hash, or not an
// engine dump at all is rejected and named; it is never partially applied.
#include "theme.h"
#include "commandhistory.h"
#include "shell.h"
#include "saveprompt.h"
#include "refreshprobe.h"
#include "workspacechrome.h"
#include "responsive.h"
#include "actions.h"
#include "engine.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "testwritepolicy.h"
#include "atomicwrite.h"
#include "filehash.h"
#include <QAction>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QTimer>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTabWidget>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>
#include <chrono>
#include <cmath>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <sys/stat.h>
#endif

namespace {

const char *checkpointKind="evolver-gui-checkpoint";
const char *recoveryKind="evolver-gui-recovery";
const int checkpointVersion=1;

// Changes when a file is written again.
QString fileStamp(const QString &path)
{
    const QFileInfo info(path);
    return info.exists()?QString::number(info.size())+"@"+
        QString::number(info.lastModified().toMSecsSinceEpoch()):QStringLiteral("absent");
}

QString slugOf(const QString &label)
{
    QString slug;
    for(const auto ch : label) {
        if(ch.isLetterOrNumber()) slug.append(ch.toLower());
        else if(!slug.endsWith(QLatin1Char('-'))) slug.append(QLatin1Char('-'));
    }
    while(slug.endsWith(QLatin1Char('-'))) slug.chop(1);
    while(slug.startsWith(QLatin1Char('-'))) slug.remove(0,1);
    if(slug.isEmpty()) slug="checkpoint";
    return slug.left(40);
}

QMap<QString,QString> countsOf(const QJsonObject &counts)
{
    QMap<QString,QString> values;
    for(auto it=counts.begin();it!=counts.end();++it)
        values.insert(it.key(),it.value().isString()?it.value().toString():
                                QString::number(it.value().toDouble(),'g',17));
    return values;
}

// One published capability value as plain text, for a refusal that has to name
// what it actually found.
QString plain(const QJsonValue &value)
{
    if(value.isString()) return value.toString();
    if(value.isBool()) return value.toBool()?QStringLiteral("true"):QStringLiteral("false");
    if(value.isDouble()) return QString::number(value.toDouble(),'g',17);
    return QStringLiteral("(absent)");
}

}

// ---------------------------------------------------------------------------
// Where checkpoints live, and what a restore does not put back.
// ---------------------------------------------------------------------------

QString Shell::checkpointDirectory() const
{
    const auto root=checkpointRoot.isEmpty()?
        QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
            .filePath("checkpoints"):checkpointRoot;
    QDir().mkpath(root);
    return QDir(root).absolutePath();
}

QStringList Shell::notRestoredNotes()
{
    // Every line here is a property of the engine's own code, not a caution
    // added for tone. Each one names where it comes from.
    return {
        "Files this session wrote - dumps, exports, screenshots, log files - and "
        "anything a shell or `system` command did are NOT reversed. A restore "
        "loads a surface; it deletes and rewrites nothing outside the checkpoint.",
        "The random stream is NOT restored. `random` draws from `kb_drand()`, "
        "whose Mersenne-Twister state is a static in `src/utility.c` that no "
        "dump writes and that loading a datafile does not reset - "
        "`src/lexinit.c` re-seeds only `srand`/`srand48`. After a restore the "
        "stream carries on from wherever it had reached, so a run that used "
        "`random` does not repeat. Assign `random_seed` yourself if you need a "
        "repeatable stream (`src/evalmore.c` calls `kb_initr` for it).",
        "The optimizer's accumulated state is not carried over. "
        "`reset_conj_grad()` (`src/command.c`) frees the conjugate-gradient "
        "direction on every reload, and no Hessian factorization is written to "
        "a dump. Toggles such as `conj_grad` itself are in the dump; the "
        "history behind them is not.",
        "Unsaved editor text is untouched. It is this window's document "
        "(D-057): a checkpoint never copies it in and a restore never writes "
        "over it.",
        "Numbers the engine recomputes, such as energies and body volumes, can "
        "differ in the last digits. Coordinates, parameters, topology, counts "
        "and saved settings are written so that they come back identical."};
}

// The datafile this line of work actually started from. A restore loads a
// dump, so the engine's current file afterwards is that dump; the original
// source is carried along the manifest chain instead of being lost.
QString Shell::checkpointOriginModel() const
{
    return checkpointOrigin.isEmpty()?loadedModelPath:checkpointOrigin;
}

// ---------------------------------------------------------------------------
// Reading and listing.
// ---------------------------------------------------------------------------

Shell::Checkpoint Shell::readCheckpoint(const QString &manifestPath,const QString &knownSha256)
{
    Checkpoint checkpoint;
    checkpoint.manifestPath=QFileInfo(manifestPath).absoluteFilePath();
    QFile file(checkpoint.manifestPath);
    if(!file.open(QIODevice::ReadOnly)) {
        checkpoint.problem="the manifest cannot be read"; return checkpoint;
    }
    QJsonParseError error{};
    const auto manifestBytes=file.readAll();
    checkpoint.manifestSha256=QString::fromLatin1(
        QCryptographicHash::hash(manifestBytes,QCryptographicHash::Sha256).toHex());
    const auto document=QJsonDocument::fromJson(manifestBytes,&error);
    if(error.error!=QJsonParseError::NoError || !document.isObject()) {
        checkpoint.problem="the manifest is not valid JSON ("+error.errorString()+")";
        return checkpoint;
    }
    checkpoint.document=document.object();
    if(checkpoint.document.value("kind").toString()!=QString::fromLatin1(checkpointKind)) {
        checkpoint.problem="the file is not a checkpoint manifest"; return checkpoint;
    }
    if(checkpoint.document.value("checkpoint_version").toInt()!=checkpointVersion) {
        checkpoint.problem="checkpoint version "+
            QString::number(checkpoint.document.value("checkpoint_version").toInt())+
            " is not one this build reads";
        return checkpoint;
    }
    checkpoint.label=checkpoint.document.value("label").toString();
    checkpoint.createdUtc=checkpoint.document.value("created_utc").toString();
    checkpoint.automatic=checkpoint.document.value("automatic").toBool();
    checkpoint.modelPath=checkpoint.document.value("model_path").toString();
    checkpoint.originModel=checkpoint.document.value("origin_model").toString();
    checkpoint.energy=checkpoint.document.value("total_energy").toString();
    checkpoint.counts=countsOf(checkpoint.document.value("counts").toObject());
    checkpoint.generation=checkpoint.document.value("state_generation").toString().toULongLong();
    checkpoint.revision=checkpoint.document.value("state_revision").toString().toULongLong();
    const auto dump=checkpoint.document.value("dump").toObject();
    const auto name=dump.value("file").toString();
    if(name.isEmpty()) {
        checkpoint.problem="the manifest names no dump file"; return checkpoint;
    }
    checkpoint.dumpPath=QDir(QFileInfo(checkpoint.manifestPath).absolutePath())
        .absoluteFilePath(name);
    checkpoint.dumpBytes=dump.value("bytes").toString().toLongLong();
    checkpoint.dumpSha256=dump.value("sha256").toString();
    if(checkpoint.label.isEmpty() || checkpoint.createdUtc.isEmpty() ||
       checkpoint.dumpSha256.isEmpty() || checkpoint.dumpBytes<=0) {
        checkpoint.problem="the manifest is incomplete: it is missing the label, "
                           "the time, or the dump's size and hash";
        return checkpoint;
    }
    const QFileInfo info(checkpoint.dumpPath);
    if(!info.isFile()) {
        checkpoint.problem="the checkpoint's dump "+info.fileName()+" is missing";
        return checkpoint;
    }
    if(info.size()!=checkpoint.dumpBytes) {
        checkpoint.problem="the dump is "+QString::number(info.size())+
            " bytes and the manifest recorded "+QString::number(checkpoint.dumpBytes)+
            ": it is truncated or was replaced";
        return checkpoint;
    }
    const auto hash=knownSha256.isEmpty()?fileSha256(checkpoint.dumpPath):knownSha256;
    if(hash.isEmpty()) {
        checkpoint.problem="the dump could not be read to check its hash";
        return checkpoint;
    }
    if(hash!=checkpoint.dumpSha256) {
        checkpoint.problem="the dump's SHA-256 does not match the manifest: the "
                           "checkpoint is corrupt";
        return checkpoint;
    }
    // The last check is the one a copied hash cannot satisfy: the bytes have
    // to be an engine dump (`src/dump.c` writes its own first line).
    if(fileKind(checkpoint.dumpPath)!=FileKind::Snapshot) {
        checkpoint.problem="the checkpoint's data file is "+
            fileKindName(fileKind(checkpoint.dumpPath))+", not an engine dump";
        return checkpoint;
    }
    checkpoint.valid=true;
    return checkpoint;
}

QList<Shell::Checkpoint> Shell::listCheckpoints() const
{
    QList<Checkpoint> found;
    QDir directory(checkpointDirectory());
    const auto names=directory.entryList(QStringList{"*.evc"},QDir::Files|QDir::Hidden|QDir::System,QDir::Name);
    // E3: each listing used to read and hash every dump again. A pair whose
    // manifest and dump have the same size and modification time as at the
    // last read is reused for presentation. Removal and restore still read
    // the files themselves (removePair, beginRestore).
    QHash<QString,CachedCheckpoint> kept;
    for(const auto &name : names) {
        const auto path=directory.absoluteFilePath(name);
        const auto manifestStamp=fileStamp(path);
        const auto cached=checkpointCache.constFind(path);
        if(cached!=checkpointCache.cend() && cached->manifestStamp==manifestStamp &&
           cached->dumpStamp==fileStamp(cached->entry.dumpPath)) {
            found.append(cached->entry); kept.insert(path,*cached); continue;
        }
        ++checkpointReads;
        auto entry=readCheckpoint(path);
        kept.insert(path,{manifestStamp,entry.dumpPath.isEmpty()?QString():fileStamp(entry.dumpPath),entry});
        found.append(entry);
    }
    checkpointCache=kept;
    std::sort(found.begin(),found.end(),[](const Checkpoint &a,const Checkpoint &b) {
        if(a.createdUtc!=b.createdUtc) return a.createdUtc<b.createdUtc;
        return a.manifestPath<b.manifestPath;
    });
    return found;
}

namespace {
struct PhysicalFile {
    QString id;
    bool single=false;
};

PhysicalFile physicalFile(const QString &path)
{
#ifdef Q_OS_WIN
    auto native=QDir::toNativeSeparators(path);
    HANDLE h=CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()),0,
        FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
    if(h==INVALID_HANDLE_VALUE) return {};
    BY_HANDLE_FILE_INFORMATION info{};
    bool ok=GetFileInformationByHandle(h,&info);
    CloseHandle(h);
    if(!ok) return {};
    return {QString("%1/%2/%3").arg(info.dwVolumeSerialNumber)
        .arg(info.nFileIndexHigh).arg(info.nFileIndexLow),info.nNumberOfLinks==1};
#else
    struct stat info{};
    if(stat(QFile::encodeName(path).constData(),&info)) return {};
    return {QString("%1/%2").arg(info.st_dev).arg(info.st_ino),info.st_nlink==1};
#endif
}

enum class Ownership { Pair, InvalidManifest, Uncertain };

Ownership classifyPair(bool local,bool valid,bool paired,bool exclusive)
{
    if(!local) return Ownership::Uncertain;
    if(!valid) return Ownership::InvalidManifest;
    return paired && exclusive?Ownership::Pair:Ownership::Uncertain;
}

Ownership ownership(const QString &root,const Shell::Checkpoint &entry)
{
    const QFileInfo m(entry.manifestPath),d(entry.dumpPath),dir(root);
    const bool local=dir.isDir() && !dir.isSymLink() && !dir.isJunction() &&
        dir.canonicalFilePath()==dir.absoluteFilePath() &&
        m.absolutePath()==dir.absoluteFilePath() && m.suffix()=="evc" &&
        m.isFile() && !m.isSymLink() && physicalFile(m.filePath()).single;
    const auto name=entry.document.value("dump").toObject().value("file").toString();
    bool paired=name==m.completeBaseName()+".dmp" && !d.isSymLink() &&
        d.absolutePath()==dir.absoluteFilePath();
    if(!local || !entry.valid || !paired)
        return classifyPair(local,entry.valid,paired,false);
    const auto id=physicalFile(entry.dumpPath);
    bool exclusive=id.single;
    // Include references in damaged or newer-version manifests too.
    for(const auto &other:QDir(root).entryInfoList({"*.evc"},
            QDir::Files|QDir::Hidden|QDir::System)) {
        if(other.absoluteFilePath()==m.absoluteFilePath()) continue;
        QFile file(other.absoluteFilePath());
        if(!file.open(QIODevice::ReadOnly)) { exclusive=false; break; }
        const auto ref=QJsonDocument::fromJson(file.readAll()).object()
            .value("dump").toObject().value("file").toString();
        if(ref.isEmpty()) continue;
        const auto target=QDir(root).absoluteFilePath(ref);
        if(target.compare(d.absoluteFilePath(),Qt::CaseInsensitive)==0 ||
           physicalFile(target).id==id.id) { exclusive=false; break; }
    }
    return classifyPair(local,entry.valid,paired,exclusive);
}

bool removePair(const QString &root,const QString &path,QString *problem,
                const Shell::Checkpoint *rotating=nullptr)
{
    auto refuse=[&](QString why) {
        if(problem) *problem=path+" - "+why;
        return false;
    };
    QString why;
    if(TestWritePolicy::writeRefused(root,&why)) return refuse(why);
    QLockFile lock(QDir(root).filePath(".cleanup.lock"));
    if(!lock.tryLock()) return refuse("checkpoint store busy or read-only, retry later");
    auto entry=Shell::readCheckpoint(path);
    auto kind=ownership(root,entry);
    if(kind==Ownership::Uncertain || (rotating &&
       (kind!=Ownership::Pair || !entry.automatic || entry.document!=rotating->document)))
        return refuse("ownership uncertain or checkpoint changed, inspect the files");
    QFile manifest(entry.manifestPath);
    if(!manifest.remove()) return refuse(manifest.errorString());
    if(kind==Ownership::Pair) {
        QFile dump(entry.dumpPath);
        if(!dump.remove()) return refuse("manifest removed, could not remove "+
            entry.dumpPath+" ("+dump.errorString()+")");
    }
    return true;
}
}

bool Shell::deleteCheckpoint(const QString &manifestPath,QString *problem)
{
    const bool ok=removePair(checkpointDirectory(),manifestPath,problem);
    renderCheckpoints();
    return ok;
}

// ---------------------------------------------------------------------------
// Creating a checkpoint.
// ---------------------------------------------------------------------------

bool Shell::beginCheckpoint(const QString &label,bool automatic,QString *problem)
{
    auto refuse=[&](const QString &why) {
        if(problem) *problem=why;
        checkpointNote="Checkpoint refused: "+why;
        if(!automatic) transcript->appendPlainText("[Checkpoint refused: "+why+"]");
        renderCheckpoints();
        return false;
    };
    if(checkpointPending) return refuse("a checkpoint is still being written");
    if(restorePending) return refuse("a restore is still finishing");
    if(!engine || engine->failed || engine->finished)
        return refuse("there is no live engine to dump");
    if(!engine->inputContext().isEmpty())
        return refuse("the engine is waiting for an answer to its own prompt");
    if(!engine->ready || engine->busy())
        return refuse("the engine is running a command; a checkpoint is only "
                      "taken at a ready main boundary");
    if(!engine->haveState)
        return refuse("the engine has published no state snapshot yet");
    if(!engine->stateValues.value("model_present").toBool())
        return refuse("no model is loaded, so there is no validated state to checkpoint");
    if(!promptPlan.isEmpty())
        return refuse("an export is still answering the engine's prompts");

    if(!recoveryScanned) scanForRecovery();
    if(automatic && !recoveryLock) return refuse("cannot lock this session's recovery record");
    const auto directory=checkpointDirectory();
    if(QString policy; TestWritePolicy::writeRefused(directory,&policy)) return refuse(policy);
    const auto stamp=QDateTime::currentDateTimeUtc();
    const auto used=label.trimmed().isEmpty()?
        (automatic?QString("Autosave "):QString("Checkpoint "))+
            stamp.toString("yyyy-MM-dd HH:mm:ss")+" UTC":
        label.trimmed();
    const auto base=(automatic?QString("auto-"):QString("cp-"))+
        stamp.toString("yyyyMMdd-HHmmsszzz")+"-"+slugOf(used)+"-"+
        QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto dumpPath=QDir(directory).absoluteFilePath(base+".dmp");
    const auto manifestPath=QDir(directory).absoluteFilePath(base+".evc");
    if(QFileInfo::exists(dumpPath) || QFileInfo::exists(manifestPath))
        return refuse("a checkpoint with that generated name already exists");

    QString why;
    const auto command=Actions::preview(*Actions::find("file.dump"),
                                        {{"path",dumpPath}},&why);
    if(command.isEmpty()) return refuse(why);

    // The manifest is written only after the dump comes back and validates, so
    // an interrupted create leaves a `.dmp` with no `.evc` beside it - which is
    // not a checkpoint at all, rather than a checkpoint that lies.
    CheckpointRequest pending;
    pending.engineId=checkpointEngineId;
    pending.generation=engine->stateGeneration;
    pending.label=used;
    pending.automatic=automatic;
    pending.createdUtc=stamp.toString(Qt::ISODateWithMs);
    pending.dumpPath=dumpPath;
    pending.manifestPath=manifestPath;
    pending.started=QDateTime::currentMSecsSinceEpoch();
    pending.deadline=pending.started+engineIdleLimit;
    Receipt receipt;
    if(!dispatch(command,automatic?QString("Autosave"):QString("Checkpoint"),&receipt) ||
       receipt.row<0)
        return refuse("the engine would not take the dump command");
    pending.row=receipt.row;
    pending.session=receipt.session;
    pendingCheckpoint=pending;
    checkpointPending=true;
    checkpointNote="Writing \""+used+"\": the engine is dumping the live surface.";
    renderCheckpoints();
    return true;
}

// FIX-080: an error belongs to the dump only when the engine reported it for
// the dump's own execution. Counted as it arrives, so the bounded diagnostic
// list (engine.cpp evicts at 512) and a later warning cannot hide it.
void Shell::observeCheckpointDiagnostic(const QString &severity,const QString &text,quint64 execution)
{
    if(!checkpointPending || severity!="error" || pendingCheckpoint.row<0 ||
       pendingCheckpoint.row>=historyRecords.size()) return;
    const auto own=historyRecords.at(pendingCheckpoint.row).execution;
    if(!own || own!=execution) return;
    pendingCheckpoint.execution=own;
    if(!pendingCheckpoint.errors++) pendingCheckpoint.firstError=text.trimmed();
}

void Shell::pumpCheckpoint()
{
    if(!checkpointPending) return;
    const auto dumpPath=pendingCheckpoint.dumpPath;
    const auto manifestPath=pendingCheckpoint.manifestPath;
    const auto label=pendingCheckpoint.label;
    const bool automatic=pendingCheckpoint.automatic;
    const auto done=pendingCheckpoint.done;
    const std::function<void(const QString &)> abandon=[&](const QString &why) {
        checkpointPending=false; pendingCheckpoint=CheckpointRequest();
        if(automatic) { ++autosave.failures; autosave.last=QDateTime::currentDateTimeUtc(); }
        // An incomplete pair does not establish ownership for cleanup: a
        // partial dump is named, never deleted.
        checkpointNote="Checkpoint \""+label+"\" was not written: "+why;
        if(QFileInfo(dumpPath).isFile() && !QFileInfo::exists(manifestPath))
            checkpointNote+=" The incomplete dump "+QDir::toNativeSeparators(dumpPath)+
                " has no manifest, so it is not a checkpoint; it was left in place.";
        transcript->appendPlainText("["+checkpointNote+"]");
        renderCheckpoints();
        if(done) done(false,why);
    };
    if(pendingCheckpoint.reading.valid()) { publishCheckpoint(abandon); return; }
    if(pendingCheckpoint.session!=engineSession) {
        abandon("the engine was replaced before the dump finished"); return;
    }
    if(!engine || engine->failed || engine->finished) {
        abandon("the engine stopped before the dump finished"); return;
    }
    const auto now=QDateTime::currentMSecsSinceEpoch();
    if(pendingCheckpoint.row<0 || pendingCheckpoint.row>=historyRecords.size()) {
        abandon("the dump command has no history record"); return;
    }
    // Publication follows the dump's own terminal record, never a guess from
    // the engine being idle again.
    const auto row=historyRecords.at(pendingCheckpoint.row);
    if(row.outcome.isEmpty() || row.outcome=="sent" ||
       !engine->ready || engine->busy() || !engine->inputContext().isEmpty()) {
        // A dump of a large surface may take any time, and a finished one is
        // never late; only an idle engine that never answers is given up.
        if(engine->busy()) pendingCheckpoint.deadline=now+engineIdleLimit;
        else if(now>pendingCheckpoint.deadline) abandon("the engine did not finish the dump in time");
        return;
    }
    if(row.outcome!="ok") {
        abandon("the dump command ended "+row.outcome+
                (row.error.isEmpty()?QString():": "+row.error)); return;
    }
    if(pendingCheckpoint.errors>0) {
        abandon("the engine reported an error while dumping: "+pendingCheckpoint.firstError); return;
    }

    if(!engine->haveState || pendingCheckpoint.engineId!=checkpointEngineId ||
       pendingCheckpoint.generation!=engine->stateGeneration) {
        abandon("the engine or model changed during the dump"); return;
    }
    if(!QFileInfo(dumpPath).isFile()) {
        abandon("the engine wrote no file at "+QDir::toNativeSeparators(dumpPath)); return;
    }
    if(fileKind(dumpPath)!=FileKind::Snapshot) {
        abandon("what the engine wrote is "+fileKindName(fileKind(dumpPath))+
                ", not an engine dump"); return;
    }
    pendingCheckpoint.cost=now-pendingCheckpoint.started;
    pendingCheckpoint.revision=engine->stateRevision;
    QStringList files{dumpPath};

    QJsonObject document;
    document.insert("kind",QString::fromLatin1(checkpointKind));
    document.insert("checkpoint_version",checkpointVersion);
    document.insert("label",label);
    document.insert("automatic",automatic);
    document.insert("created_utc",pendingCheckpoint.createdUtc);
    document.insert("session",sessionId);
    document.insert("engine_id",checkpointEngineId);
    QJsonObject dump;
    dump.insert("file",QFileInfo(dumpPath).fileName());
    dump.insert("written_by","the engine's own `dump` command");
    document.insert("dump",dump);
    // What the surface was worth at the instant of the dump, exactly as the
    // engine published it. A restore compares against these.
    document.insert("total_energy",engine->stateValues.value("total_energy").toString());
    document.insert("counts",engine->stateValues.value("counts"));
    document.insert("state_generation",QString::number(engine->stateGeneration));
    document.insert("state_revision",QString::number(engine->stateRevision));
    document.insert("model_path",loadedModelPath);
    document.insert("origin_model",checkpointOriginModel());
    // Dependencies: the datafile this line of work started from, carried
    // across restores, and the authored documents it was written beside. An
    // authored document is recorded, never absorbed: a checkpoint holds the
    // live simulation, and the editor's text stays the client's (D-057).
    QJsonArray dependencies;
    auto dependency=[&](const QString &path,const QString &role) {
        if(path.isEmpty()) return;
        QJsonObject entry;
        entry.insert("path",path);
        entry.insert("role",role);
        entry.insert("present",QFileInfo(path).isFile());
        dependencies.append(entry);
        files.append(path);
    };
    dependency(checkpointOriginModel(),"origin datafile");
    if(loadedModelPath!=checkpointOriginModel())
        dependency(loadedModelPath,"file the engine currently has loaded");
    // D-238: the Editor's documents are the authored ones.
    if(editorWorkspace)
        for(int i=0;i<editorWorkspace->documentCount();++i) {
            const auto path=editorWorkspace->pathAt(i);
            if(path.isEmpty()) continue;
            dependency(path,editorWorkspace->editorAt(i)->isModified()?
                QString("authored document, modified in the editor and NOT in "
                        "this checkpoint"):QString("authored document"));
        }
    document.insert("dependencies",dependencies);
    QJsonObject engineBlock;
    engineBlock.insert("options",QJsonArray::fromStringList(engine->options));
    const auto capabilities=engine->stateValues.value("capabilities").toObject();
    for(const auto &key : {"real_kind","max_coordinates","element_id_bits",
                           "thread_count","metis_partitioning"})
        if(capabilities.contains(key)) engineBlock.insert(key,capabilities.value(key));
    document.insert("engine",engineBlock);
    document.insert("fidelity",
        "Structure, counts, saved settings, coordinates and parameters restore "
        "identically; numbers the engine recomputes from them can differ in the "
        "last digits. Measured by scripts/dump-check.py.");
    document.insert("not_restored",QJsonArray::fromStringList(notRestoredNotes()));

    pendingCheckpoint.document=document;
    pendingCheckpoint.files=files;
    pendingCheckpoint.reading=std::async(std::launch::async,[files] {
        QList<CheckpointRequest::FileRead> read;
        for(const auto &path : files) {
            CheckpointRequest::FileRead one;
            one.stamp=fileStamp(path);
            one.sha256=fileSha256(path,&one.bytes);
            read.append(one);
        }
        return read;
    }).share();
    // A small dump is ready at once, and needs no second visit.
    pendingCheckpoint.reading.wait_for(std::chrono::milliseconds(20));
    publishCheckpoint(abandon);
}

// The dump is complete and the engine is free. Once its hash is known, the
// manifest makes it a checkpoint, whatever the engine has done since.
void Shell::publishCheckpoint(const std::function<void(const QString &)> &abandon)
{
    if(pendingCheckpoint.reading.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
    const auto request=pendingCheckpoint;
    const auto &manifestPath=request.manifestPath;
    const auto read=request.reading.get();
    const auto &dumpRead=read.first();
    if(dumpRead.sha256.isEmpty() || dumpRead.bytes<=0) {
        abandon("the dump could not be read back to hash it"); return;
    }
    if(fileStamp(request.dumpPath)!=dumpRead.stamp) {
        abandon("the dump changed while it was being checked"); return;
    }
    auto document=request.document;
    auto dump=document.value("dump").toObject();
    dump.insert("bytes",QString::number(dumpRead.bytes));
    dump.insert("sha256",dumpRead.sha256);
    document.insert("dump",dump);
    auto dependencies=document.value("dependencies").toArray();
    for(int i=0;i<dependencies.size();++i) {
        auto entry=dependencies.at(i).toObject();
        entry.insert("sha256",read.at(i+1).sha256);
        entry.insert("bytes",QString::number(read.at(i+1).bytes));
        dependencies.replace(i,entry);
    }
    document.insert("dependencies",dependencies);

    QString problem;
    if(!AtomicWrite::replace(manifestPath,QJsonDocument(document).toJson(),&problem)) {
        abandon(problem); return;
    }
    // Read it straight back through the path a restore uses. A checkpoint
    // this window cannot validate is not offered as one. The hash is the one
    // just calculated from the file.
    const auto written=readCheckpoint(manifestPath,dumpRead.sha256);
    if(!written.valid) {
        abandon("the manifest it just wrote does not validate: "+written.problem);
        return;
    }
    checkpointPending=false; pendingCheckpoint=CheckpointRequest();
    checkpointCache.insert(manifestPath,{fileStamp(manifestPath),dumpRead.stamp,written});
    lastCheckpointManifest=manifestPath;
    if(request.automatic && autosave.engineId==request.engineId && autosave.generation==request.generation)
        autosave={request.engineId,request.generation,request.revision,
                  QDateTime::currentDateTimeUtc(),request.cost,0};
    checkpointNote="Checkpoint \""+request.label+"\" written and validated: energy "+
        written.energy+", "+QDir::toNativeSeparators(written.dumpPath)+".";
    transcript->appendPlainText("["+checkpointNote+
        " It restores the surface, not the session: the Checkpoints panel lists "
        "what it does not put back.]");
    if(request.automatic && recoveryLock) rotateAutosaves();
    writeRecoveryRecord(false);
    renderCheckpoints();
    if(request.done) request.done(true,manifestPath);
}

// ---------------------------------------------------------------------------
// Restoring.
// ---------------------------------------------------------------------------

// FIX-080: a differing REAL width, ambient dimension or element-ID width
// would make the recorded numbers incomparable. Empty when compatible.
QString Shell::capabilityProblem(const QJsonObject &recorded,const QJsonObject &capabilities)
{
    for(const auto &key : {"real_kind","max_coordinates","element_id_bits"}) {
        const auto want=recorded.value(key),have=capabilities.value(key);
        if(want.isUndefined() || have.isUndefined()) continue;
        if(want!=have)
            return QString("this engine's ")+key+" is "+plain(have)+
                " and the checkpoint was taken with "+plain(want)+
                "; the recorded numbers would not be comparable";
    }
    return {};
}

// FIX-080: the pair read now must be the pair validated at begin.
QString Shell::checkpointPinProblem(const RestoreRequest &pin,const Checkpoint &now)
{
    if(!now.valid) return "the checkpoint no longer validates: "+now.problem;
    if(now.manifestSha256!=pin.manifestSha256)
        return "the checkpoint's manifest was replaced after it was validated";
    if(now.dumpPath!=pin.dumpPath || now.dumpSha256!=pin.dumpSha256 ||
       now.dumpBytes!=pin.dumpBytes)
        return "the checkpoint's dump was replaced after it was validated";
    return {};
}

bool Shell::beginRestore(const QString &manifestPath,QString *problem)
{
    auto refuse=[&](const QString &why) {
        if(problem) *problem=why;
        restoreReport=RestoreReport();
        restoreReport.manifestPath=manifestPath;
        restoreReport.note="Restore refused: "+why;
        transcript->appendPlainText("[Restore refused: "+why+"]");
        renderCheckpoints();
        return false;
    };
    if(checkpointPending) return refuse("a checkpoint is still being written");
    if(restorePending) return refuse("a restore is already running");
    const auto checkpoint=readCheckpoint(manifestPath);
    if(!checkpoint.valid) return refuse(checkpoint.problem);
    if(!engine) return refuse("there is no engine");
    // The numbers in a checkpoint belong to the build that produced them.
    const auto recorded=checkpoint.document.value("engine").toObject();
    if(const auto why=capabilityProblem(recorded,
           engine->stateValues.value("capabilities").toObject()); !why.isEmpty())
        return refuse(why);
    if(!SavePrompt::surface(*this)) return refuse("Restore cancelled. The current surface was kept.");
    restoreReport=RestoreReport();
    restoreReport.attempted=true;
    restoreReport.label=checkpoint.label;
    restoreReport.manifestPath=checkpoint.manifestPath;
    restoreReport.energyBefore=checkpoint.energy;
    RestoreRequest pending;
    pending.manifestPath=checkpoint.manifestPath;
    pending.dumpPath=checkpoint.dumpPath;
    pending.manifestSha256=checkpoint.manifestSha256;
    pending.dumpSha256=checkpoint.dumpSha256;
    pending.dumpBytes=checkpoint.dumpBytes;
    pending.label=checkpoint.label;
    pending.energy=checkpoint.energy;
    pending.originModel=checkpoint.originModel;
    pending.counts=checkpoint.counts;
    pending.recordedEngine=recorded;
    pending.generationBefore=engine->stateGeneration;
    pending.stage=(engine->failed||engine->finished)?
        RestoreRequest::Stage::AwaitEngine:RestoreRequest::Stage::Load;
    pending.deadline=QDateTime::currentMSecsSinceEpoch()+engineIdleLimit;
    pendingRestore=pending;
    restorePending=true;
    transcript->appendPlainText("[Restoring checkpoint \""+checkpoint.label+
        "\" by loading its dump through the engine's ordinary load route. This "
        "replaces the live surface; it reverses nothing outside it.]");
    renderCheckpoints();
    pumpRestore();
    return true;
}

void Shell::pumpRestore()
{
    if(!restorePending) return;
    using Stage=RestoreRequest::Stage;
    auto finish=[&](const QString &note) {
        const auto done=pendingRestore.done;
        restorePending=false; pendingRestore=RestoreRequest();
        restoreReport.note=note;
        transcript->appendPlainText("["+note+"]");
        renderCheckpoints();
        if(done) done(restoreReport.loaded && restoreReport.withinFidelity,note);
    };
    // Called where the restore still has to wait. As for a dump, only an idle
    // engine that never answers is given up.
    auto keepWaiting=[&] {
        const auto now=QDateTime::currentMSecsSinceEpoch();
        if(engine && !engine->failed && !engine->finished && engine->busy())
            pendingRestore.deadline=now+engineIdleLimit;
        else if(now>pendingRestore.deadline)
            finish("Restore gave up: the engine did not reach a usable boundary in time.");
    };
    if(!engine || engine->failed || engine->finished) {
        // A crash-recovery restore waits for the fresh engine rather than
        // failing; an ordinary one has nothing left to load into.
        if(pendingRestore.stage==Stage::AwaitEngine) { keepWaiting(); return; }
        finish("Restore stopped: the engine is gone."); return;
    }
    if(pendingRestore.stage==Stage::AwaitEngine) {
        if(!engine->ready && engine->inputContext()!="file_name") { keepWaiting(); return; }
        pendingRestore.stage=Stage::Load;
        pendingRestore.generationBefore=engine->stateGeneration;
        pumpRestore(); return;
    }
    if(pendingRestore.stage==Stage::Load) {
        if(engine->busy()) { keepWaiting(); return; }
        const auto context=engine->inputContext();
        if(!engine->ready && context!="file_name") { keepWaiting(); return; }
        if(!context.isEmpty() && context!="file_name") { keepWaiting(); return; }
        // FIX-080: revalidate immediately before the load, against the pair
        // validated at begin and against the engine that will take it.
        if(const auto why=checkpointPinProblem(pendingRestore,
               readCheckpoint(pendingRestore.manifestPath)); !why.isEmpty()) {
            finish("Restore stopped before loading: "+why+"."); return;
        }
        if(engine->haveState)
            if(const auto why=capabilityProblem(pendingRestore.recordedEngine,
                   engine->stateValues.value("capabilities").toObject()); !why.isEmpty()) {
                finish("Restore stopped before loading: "+why+"."); return;
            }
        if(!openModel(pendingRestore.dumpPath)) {
            finish("Restore stopped: the engine would not take the load command.");
            return;
        }
        pendingRestore.loadRow=lastAppliedRow;
        pendingRestore.loadSession=engineSession;
        // The origin datafile travels with the checkpoint, so a chain of
        // restores still names the source this work began from.
        checkpointOrigin=pendingRestore.originModel;
        pendingRestore.stage=Stage::Settle;
        renderCheckpoints();
        return;
    }
    // Stage::Settle: the intended load's own record must settle ok in the
    // session that took it, and the engine must publish a fresh generation.
    if(pendingRestore.loadSession!=engineSession) {
        finish("Restore failed: the engine was replaced before the checkpoint's load settled.");
        return;
    }
    if(pendingRestore.loadRow<0 || pendingRestore.loadRow>=historyRecords.size()) {
        finish("Restore failed: the checkpoint's load has no history record."); return;
    }
    const auto load=historyRecords.at(pendingRestore.loadRow);
    if(load.outcome.isEmpty() || load.outcome=="sent") { keepWaiting(); return; }
    if(engine->busy() || !engine->ready || !engine->inputContext().isEmpty()) { keepWaiting(); return; }
    if(load.outcome!="ok") {
        restoreReport.loaded=false;
        finish("Restore failed: the checkpoint's load ended "+load.outcome+
               (load.error.isEmpty()?QString():": "+load.error)+".");
        return;
    }
    if(!engine->haveState) { keepWaiting(); return; }
    if(engine->stateGeneration==pendingRestore.generationBefore) { keepWaiting(); return; }
    if(!engine->stateValues.value("model_present").toBool()) {
        restoreReport.loaded=false;
        finish("Restore failed: the engine loaded no model from the checkpoint's dump.");
        return;
    }
    restoreReport.loaded=true;
    restoreReport.energyAfter=engine->stateValues.value("total_energy").toString();
    if(const auto why=capabilityProblem(pendingRestore.recordedEngine,
           engine->stateValues.value("capabilities").toObject()); !why.isEmpty()) {
        finish("Restored \""+pendingRestore.label+"\", but its numbers cannot be "
               "compared: "+why+".");
        return;
    }
    // The comparison uses the values validated at begin. A pair changed while
    // the load ran is named, and the result is not trusted for recovery.
    const auto changed=checkpointPinProblem(pendingRestore,
        readCheckpoint(pendingRestore.manifestPath));
    const auto after=countsOf(engine->stateValues.value("counts").toObject());
    restoreReport.countsMatch=true;
    QStringList differing;
    for(auto it=pendingRestore.counts.begin();it!=pendingRestore.counts.end();++it)
        if(after.value(it.key())!=it.value()) {
            restoreReport.countsMatch=false;
            differing<<it.key()+" "+it.value()+" -> "+after.value(it.key(),"absent");
        }
    const double was=restoreReport.energyBefore.toDouble();
    const double now=restoreReport.energyAfter.toDouble();
    const double relative=was!=0?std::fabs(was-now)/std::fabs(was):std::fabs(now);
    restoreReport.relative=QString::number(relative,'g',3);
    restoreReport.withinFidelity=restoreReport.countsMatch && relative<=checkpointFidelity;
    const auto label=pendingRestore.label;
    QString note;
    if(restoreReport.withinFidelity)
        note="Restored \""+label+"\". Counts identical; energy "+
            restoreReport.energyBefore+" -> "+restoreReport.energyAfter+
            ", relative difference "+restoreReport.relative+
            ", within the documented dump/reload fidelity of "+
            QString::number(checkpointFidelity,'g',3)+".";
    else if(!restoreReport.countsMatch)
        note="Restored \""+label+"\", but NOT within the documented "
             "fidelity: element counts differ ("+differing.join("; ")+").";
    else
        note="Restored \""+label+"\", but NOT within the documented "
             "fidelity: energy "+restoreReport.energyBefore+" -> "+
             restoreReport.energyAfter+", relative difference "+
             restoreReport.relative+" exceeds "+
             QString::number(checkpointFidelity,'g',3)+".";
    if(!changed.isEmpty())
        note+=" Compared with the values validated before the load: "+changed+
              ", so this restore does not resolve recovery.";
    const bool recovering=pendingRestore.recovering;
    finish(note);
    if(recovering && restoreReport.withinFidelity && changed.isEmpty()) resolveRecovery();
}

// ---------------------------------------------------------------------------
// Bounded autosave.
// ---------------------------------------------------------------------------

// A save that holds the engine for a second or more is spaced so that saving
// takes at most about a twentieth of the time. Failures double the wait.
qint64 Shell::autosaveWait(int intervalSeconds,qint64 cost,int failures)
{
    const qint64 hour=3600000,interval=qint64(qMax(1,intervalSeconds))*1000;
    qint64 wait=interval;
    if(cost>=1000) wait=qMax(wait,qMin(hour,20*cost));
    if(failures>0) wait=qMax(wait,qMin(hour,wait<<qMin(failures,6)));
    return wait;
}

// Negative means there is no deadline. Zero also schedules the initial
// boundary, even when the first published revision is zero.
qint64 Shell::autosaveDelay() const
{
    if(checkpointPending || restorePending || !engine || engine->failed ||
       engine->finished || !engine->ready || engine->busy() ||
       !engine->inputContext().isEmpty() || !engine->haveState ||
       !engine->stateValues.value("model_present").toBool() ||
       !promptPlan.isEmpty() || !pendingWorkspace.isEmpty()) return -1;
    // attachEngine queues the one-time "autodisplay on" after the first
    // state callback. It advances revision without any user edit. Establish
    // the initial mark at its completed boundary, never in the gap before it.
    if(autoDisplay && !displayRequested && !agentDraining) return -1;
    if(autosave.engineId!=checkpointEngineId ||
       autosave.generation!=engine->stateGeneration || !autosave.last.isValid()) return 0;
    if(!autosaveEnabled || engine->stateRevision<=autosave.revision) return -1;
    return qMax<qint64>(0,autosaveWait(autosaveIntervalSeconds,autosave.cost,autosave.failures)-
                        autosave.last.msecsTo(QDateTime::currentDateTimeUtc()));
}

void Shell::pumpAutosave()
{
    if(exitAsking || autosaveDelay()!=0) return;
    const auto now=QDateTime::currentDateTimeUtc();
    if(autosave.engineId!=checkpointEngineId ||
       autosave.generation!=engine->stateGeneration || !autosave.last.isValid()) {
        autosave={checkpointEngineId,engine->stateGeneration,engine->stateRevision,now,0,0};
        writeRecoveryRecord(false);
        return;
    }
    autosave.last=now; // throttle failed attempts without acknowledging the revision
    QString problem;
    if(!beginCheckpoint(QString(),true,&problem)) ++autosave.failures;
}

// ---------------------------------------------------------------------------
// Crash restart and the recovery record.
// ---------------------------------------------------------------------------

namespace {
QString ownerPath(const QString &root,const QString &session)
{
    if(QUuid(session).isNull() || QUuid(session).toString(QUuid::WithoutBraces)!=session)
        return {};
    return QDir(root).filePath("recovery-"+session+".json");
}

QSharedPointer<QLockFile> claim(const QString &path)
{
    auto lock=QSharedPointer<QLockFile>::create(path+".lock");
    lock->setStaleLockTime(0); // a live process can keep a window open indefinitely
    return lock->tryLock()?lock:QSharedPointer<QLockFile>();
}

QJsonObject readRecord(const QString &path)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) return {};
    auto record=QJsonDocument::fromJson(file.readAll()).object();
    if(record.value("kind")!=QString::fromLatin1(recoveryKind) ||
       record.value("recovery_version").toInt()!=1 ||
       record.value("clean_exit")!=false) return {};
    return record;
}

bool matches(const Shell::Checkpoint &entry,const QJsonObject &record)
{
    return entry.valid && !record.value("engine_id").toString().isEmpty() &&
        !record.value("state_generation").toString().isEmpty() &&
        !entry.originModel.isEmpty() &&
        !record.value("session").toString().isEmpty() &&
        entry.document.value("session")==record.value("session") &&
        entry.document.value("engine_id")==record.value("engine_id") &&
        entry.document.value("state_generation")==record.value("state_generation") &&
        !entry.modelPath.isEmpty() && entry.modelPath==record.value("model_path").toString() &&
        entry.originModel==record.value("origin_model").toString();
}

void selectRecovery(QJsonObject &record,const QList<Shell::Checkpoint> &entries)
{
    QString newest,description=record.value("origin_model").toString();
    const Shell::Checkpoint *candidate=nullptr;
    bool ambiguous=false;
    for(const auto &entry:entries) if(matches(entry,record)) {
        ambiguous=candidate && candidate->createdUtc==entry.createdUtc;
        candidate=&entry;
    }
    if(candidate && !ambiguous &&
       ownership(QFileInfo(candidate->manifestPath).absolutePath(),*candidate)==Ownership::Pair) {
        newest=candidate->manifestPath;
        description=candidate->originModel+" - "+candidate->label+" ("+candidate->createdUtc+")";
    }
    record.insert("newest_valid_checkpoint",newest);
    record.insert("description",description);
}
}

void Shell::rotateAutosaves()
{
    const auto root=checkpointDirectory();
    QList<Checkpoint> mine,abandoned;
    const auto entries=listCheckpoints();
    for(const auto &entry:entries) {
        if(!entry.automatic || !entry.valid ||
           !QFileInfo(entry.manifestPath).fileName().startsWith("auto-") ||
           ownership(root,entry)!=Ownership::Pair) continue;
        const auto owner=entry.document.value("session").toString();
        if(owner==sessionId) mine.append(entry);
        else {
            auto path=ownerPath(root,owner);
            if(!path.isEmpty() && claim(path)) abandoned.append(entry);
        }
    }
    auto trim=[&](QList<Checkpoint> &items,int keep) {
        while(items.size()>keep) {
            auto entry=items.takeFirst();
            const auto owner=entry.document.value("session").toString();
            QSharedPointer<QLockFile> lock;
            if(owner!=sessionId) {
                lock=claim(ownerPath(root,owner));
                if(!lock) continue;
            }
            QString problem;
            if(!removePair(root,entry.manifestPath,&problem,&entry)) {
                checkpointNote+=" Rotation failed: "+problem;
                transcript->appendPlainText("[Rotation failed: "+problem+"]");
            }
        }
    };
    trim(mine,qMax(1,autosaveKeep));
    trim(abandoned,qMax(10,autosaveKeep));
}

QJsonObject Shell::currentRecovery() const
{
    QJsonObject record;
    record.insert("kind",QString::fromLatin1(recoveryKind));
    record.insert("recovery_version",checkpointVersion);
    record.insert("session",sessionId);
    record.insert("engine_id",checkpointEngineId);
    record.insert("updated_utc",QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    record.insert("clean_exit",false);
    record.insert("model_path",loadedModelPath);
    record.insert("origin_model",checkpointOriginModel());
    if(engine) {
        record.insert("engine_options",QJsonArray::fromStringList(engine->options));
        record.insert("state_generation",QString::number(engine->stateGeneration));
    }
    selectRecovery(record,listCheckpoints());
    return record;
}

void Shell::writeRecoveryRecord(bool clean)
{
    if(!recoveryLock) return;
    if(crashNoted && recoveryPending && recoverySource.isEmpty()) return;
    const auto path=ownerPath(checkpointDirectory(),sessionId);
    QString problem;
    if(TestWritePolicy::writeRefused(path,&problem)) return;
    if(clean) {
        if(QFileInfo::exists(path) && !QFile::remove(path))
            transcript->appendPlainText("[Could not clear recovery record "+path+"]");
        return;
    }
    const auto record=currentRecovery();
    if(!AtomicWrite::replace(path,QJsonDocument(record).toJson(),&problem)) {
        transcript->appendPlainText("[Recovery save failed: "+problem+"]");
        return;
    }
    if(!recoveryPending) recoveryRecord=record;
}

void Shell::resolveRecovery()
{
    if(!recoverySource.isEmpty()) {
        if(!recoveryClaim || readRecord(recoverySource).value("session")!=recoveryRecord.value("session") ||
           !QFile::remove(recoverySource)) {
            transcript->appendPlainText("[Could not clear recovery record "+recoverySource+"]");
            return;
        }
    }
    recoveryClaim.clear();
    recoverySource.clear();
    recoveryPending=false;
    recoveryNote.clear();
    recoveryScanned=false;
    scanForRecovery();
}

void Shell::scanForRecovery()
{
    if(recoveryScanned || !engine) return;
    recoveryScanned=true;
    if(sessionId.isEmpty())
        sessionId=QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto root=checkpointDirectory();
    const auto own=ownerPath(root,sessionId);
    if(TestWritePolicy::writeRefused(own,nullptr)) return;
    if(!recoveryLock) recoveryLock=claim(own);
    if(!recoveryLock) {
        transcript->appendPlainText("[Cannot lock recovery record "+own+"]");
        return;
    }
    int inactive=0;
    for(const auto &info:QDir(root).entryInfoList({"recovery-*.json","recovery.json"},
                                                  QDir::Files,QDir::Time)) {
        auto path=info.absoluteFilePath();
        if(path==own || info.isSymLink()) continue;
        auto lock=claim(path);
        if(!lock) continue;
        auto previous=readRecord(path);
        if(previous.isEmpty()) continue;
        if(info.fileName()=="recovery.json") previous.remove("engine_id");
        else if(path!=ownerPath(root,previous.value("session").toString())) continue;
        else if(++inactive>qMax(10,autosaveKeep)) {
            // Only retire our own format, never legacy or live markers.
            if(!QUuid(previous.value("engine_id").toString()).isNull() &&
               physicalFile(path).single && !QFile::remove(path))
                transcript->appendPlainText("[Could not retire recovery record "+path+"]");
            continue;
        }
        if(recoveryPending) continue;
        selectRecovery(previous,listCheckpoints());
        recoveryClaim=lock;
        recoverySource=path;
        recoveryPending=true;
        recoveryRecord=previous;
        recoveryNote="A previous session (last seen "+previous.value("updated_utc").toString()+
            ") did not close normally. "+previous.value("description").toString()+
            (previous.value("newest_valid_checkpoint").toString().isEmpty()?
                QString(" Choose a checkpoint manually."):QString())+
            " Nothing has been restored: choose below.";
        transcript->appendPlainText("["+recoveryNote+"]");
    }
    writeRecoveryRecord(false);
    renderCheckpoints();
    // Startup finishes arranging the default docks on the next event turn.
    if(recoveryPending) QTimer::singleShot(0,this,[this] {
        if(recoveryPending && workspaceChrome && !designMode && !editorMode)
            workspaceChrome->openPanel(checkpointDock);
    });
}

// ---------------------------------------------------------------------------
// The panel.
// ---------------------------------------------------------------------------

void Shell::buildCheckpointsPanel()
{
    auto page=new QWidget;
    auto layout=new QVBoxLayout(page);
    layout->setContentsMargins(8,8,8,8);

    auto status=new QLabel;
    checkpointControls.status=status;
    status->setObjectName("checkpointStatus");
    status->setWordWrap(true);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(status);
    auto exactPaths=new QLabel;checkpointControls.exactPaths=exactPaths;
    exactPaths->setObjectName("checkpointExactPaths");layout->addWidget(exactPaths);

    // Recovery comes first because it is the only group that is ever about
    // something that already went wrong. It stays hidden otherwise.
    auto recovery=new QGroupBox("Recover a session that did not finish");
    checkpointControls.recovery=recovery;
    recovery->setObjectName("checkpointRecovery");
    auto recoveryLayout=new QVBoxLayout(recovery);
    auto recoveryText=new QLabel;
    checkpointControls.recoveryText=recoveryText;
    recoveryText->setObjectName("checkpointRecoveryText");
    recoveryText->setWordWrap(true);
    recoveryLayout->addWidget(recoveryText);
    auto restoreNewest=new QPushButton("Restore the newest valid checkpoint"); Theme::setRole(restoreNewest,"command","rotate-ccw");
    checkpointControls.restoreNewest=restoreNewest;
    restoreNewest->setObjectName("checkpointRecoverRestore");
    restoreNewest->setToolTip("Loads that checkpoint's dump through the engine's "
                              "ordinary load route, then reports the difference.");
    connect(restoreNewest,&QPushButton::clicked,this,[this] {
        const auto newest=recoveryRecord.value("newest_valid_checkpoint").toString();
        auto verified=recoveryRecord;
        selectRecovery(verified,listCheckpoints());
        if(newest.isEmpty() || verified.value("newest_valid_checkpoint")!=newest) {
            transcript->appendPlainText("[That session left no valid checkpoint]");
            return;
        }
        if(engine && (engine->failed || engine->finished) && restartRequested)
            restartRequested();
        QString problem;
        if(beginRestore(newest,&problem) && restorePending) pendingRestore.recovering=true;
    });
    recoveryLayout->addWidget(restoreNewest);
    auto reloadModel=new QPushButton("Reload the recorded model only"); Theme::setRole(reloadModel,"command","refresh-cw");
    reloadModel->setObjectName("checkpointRecoverModel");
    reloadModel->setToolTip("Starts again from the datafile that session began "
                            "from. Nothing it evolved is restored.");
    connect(reloadModel,&QPushButton::clicked,this,[this] {
        const auto model=recoveryRecord.value("origin_model").toString().isEmpty()?
            recoveryRecord.value("model_path").toString():
            recoveryRecord.value("origin_model").toString();
        if(model.isEmpty() || !QFileInfo(model).isFile()) {
            transcript->appendPlainText("[That session recorded no model file that "
                "is still there]");
            return;
        }
        if(engine && (engine->failed || engine->finished) && restartRequested)
            restartRequested();
        checkpointOrigin.clear();
        if(openModel(model)) resolveRecovery();
    });
    recoveryLayout->addWidget(reloadModel);
    auto dismiss=new QPushButton("Continue without recovering"); Theme::setRole(dismiss,"command","arrow-right");
    dismiss->setObjectName("checkpointRecoverDismiss");
    connect(dismiss,&QPushButton::clicked,this,[this] {
        resolveRecovery();
    });
    recoveryLayout->addWidget(dismiss);
    recovery->setVisible(false);
    layout->addWidget(recovery);

    auto create=new QGroupBox("Checkpoint the live surface");
    auto createForm=new QFormLayout(create);
    auto label=new QLineEdit;
    label->setObjectName("checkpointLabel");
    label->setPlaceholderText("A name for this state, e.g. \"after the first refine\"");
    createForm->addRow("Label",label);
    auto createButton=new QPushButton("Create checkpoint"); Theme::setRole(createButton,"primary","save");
    checkpointControls.createButton=createButton;
    createButton->setObjectName("checkpointCreate");
    createButton->setToolTip("Runs the engine's own `dump`, then records what that "
                             "dump was taken from. Only at a ready boundary with a "
                             "model.");
    connect(createButton,&QPushButton::clicked,this,[this,label] {
        QString problem;
        if(beginCheckpoint(label->text(),false,&problem)) label->clear();
    });
    createForm->addRow(QString(),createButton);
    layout->addWidget(create);

    auto saved=new QGroupBox("Saved checkpoints");
    auto savedLayout=new QVBoxLayout(saved);
    auto list=new QListWidget;
    checkpointControls.list=list;
    list->setObjectName("checkpointList");
    list->setAlternatingRowColors(true);
    savedLayout->addWidget(list);
    auto restoreButton=new QPushButton("Restore selected"); Theme::setRole(restoreButton,"caution","rotate-ccw");
    checkpointControls.restoreButton=restoreButton;
    restoreButton->setObjectName("checkpointRestore");
    restoreButton->setToolTip("Replaces the live surface with the checkpoint's "
                              "dump. This is not an Undo and reverses nothing "
                              "outside the surface.");
    connect(restoreButton,&QPushButton::clicked,this,[this,list] {
        auto item=list->currentItem();
        if(!item) { transcript->appendPlainText("[Select a checkpoint first]"); return; }
        QString problem;
        beginRestore(item->data(Qt::UserRole).toString(),&problem);
    });
    savedLayout->addWidget(restoreButton);
    auto deleteButton=new QPushButton("Delete selected"); Theme::setRole(deleteButton,"caution","trash-2");
    deleteButton->setObjectName("checkpointDelete");
    // Deleting a checkpoint destroys a file the user asked to keep, so it is
    // confirmed at the point of use rather than silently done.
    connect(deleteButton,&QPushButton::clicked,this,[this,list] {
        auto item=list->currentItem();
        if(!item) { transcript->appendPlainText("[Select a checkpoint first]"); return; }
        const auto manifest=item->data(Qt::UserRole).toString();
        if(QMessageBox::question(this,"Delete checkpoint",
               "Delete "+QFileInfo(manifest).fileName()+" permanently? A verified pair "
               "includes its dump. For a rejected entry only the manifest is removed.")
               !=QMessageBox::Yes) return;
        QString problem;
        if(!deleteCheckpoint(manifest,&problem))
            QMessageBox::warning(this,"Checkpoint deletion failed",problem);
    });
    savedLayout->addWidget(deleteButton);
    layout->addWidget(saved);

    auto autosave=new QGroupBox("Autosave (bounded)");
    auto autosaveForm=new QFormLayout(autosave);
    auto enabled=new QCheckBox("Autosave a checkpoint while the model changes");
    enabled->setObjectName("checkpointAutosaveEnabled");
    enabled->setChecked(autosaveEnabled);
    connect(enabled,&QCheckBox::toggled,this,[this](bool on) {
        autosaveEnabled=on;
        if(on) {
            // Changes made while disabled do not start an idle save.
            this->autosave.last=QDateTime();
            pumpAutosave();
        }
        scheduleWorkflowWake();
        renderCheckpoints();
    });
    autosaveForm->addRow(QString(),enabled);
    auto interval=new QSpinBox;
    interval->setObjectName("checkpointAutosaveInterval");
    interval->setRange(1,86400);
    interval->setSuffix(" s");
    interval->setValue(autosaveIntervalSeconds);
    interval->setToolTip("At most one autosave per this many seconds, and only "
                         "when the engine's state revision has moved. The wait is "
                         "longer when a save holds the engine for a second or more.");
    connect(interval,&QSpinBox::valueChanged,this,[this](int value) {
        autosaveIntervalSeconds=value; scheduleWorkflowWake(); renderCheckpoints();
    });
    autosaveForm->addRow("At most one per",interval);
    auto keep=new QSpinBox;
    keep->setObjectName("checkpointAutosaveKeep");
    keep->setRange(1,100);
    keep->setValue(autosaveKeep);
    keep->setToolTip("Older autosaves are deleted when a new one is written. "
                     "Checkpoints you labelled yourself are never rotated out.");
    connect(keep,&QSpinBox::valueChanged,this,[this](int value) {
        autosaveKeep=value; renderCheckpoints();
    });
    autosaveForm->addRow("Keep at most",keep);
    layout->addWidget(autosave);

    auto limits=new QGroupBox("What a restore does not put back");
    auto limitsLayout=new QVBoxLayout(limits);
    auto limitsText=new QLabel;
    limitsText->setObjectName("checkpointLimits");
    limitsText->setWordWrap(true);
    limitsText->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QStringList escaped;
    for(const auto &note : notRestoredNotes()) escaped<<note.toHtmlEscaped();
    limitsText->setText("<ul><li>"+escaped.join("</li><li>")+"</li></ul>");
    limitsLayout->addWidget(limitsText);
    layout->addWidget(limits);
    layout->addStretch(1);

    auto scroll=new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(page);
    Responsive::makeVerticalScroll(scroll);Responsive::tame(page,scroll->viewport());

    checkpointDock=new QDockWidget("Checkpoints",this);
    checkpointDock->setObjectName("checkpoints");
    checkpointDock->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea,checkpointDock);
    if(filesDock) { tabifyDockWidget(filesDock,checkpointDock); filesDock->raise(); }

    QMenu *fileMenu=menuBar()->actions().isEmpty()?nullptr:
        menuBar()->actions().first()->menu();
    if(fileMenu) {
        auto before=fileMenu->actions().isEmpty()?nullptr:fileMenu->actions().last();
        auto separator=new QAction(this); separator->setSeparator(true);
        fileMenu->insertAction(before,separator);
        auto createAction=new QAction("Create &checkpoint",this);
        createAction->setObjectName("createCheckpointAction");
        connect(createAction,&QAction::triggered,createButton,&QPushButton::click);
        fileMenu->insertAction(before,createAction);
        auto restoreAction=new QAction("&Restore checkpoint...",this);
        restoreAction->setObjectName("restoreCheckpointAction");
        connect(restoreAction,&QAction::triggered,this,[this] {
            if(checkpointDock && workspaceChrome) workspaceChrome->openPanel(checkpointDock);
        });
        fileMenu->insertAction(before,restoreAction);
    }
    for(auto action : menuBar()->actions())
        if(action->menu() && action->text()=="&Window")
            action->menu()->addAction(checkpointDock->toggleViewAction());
    renderCheckpoints();
}

void Shell::renderCheckpoints()
{
    if(!checkpointDock) return;
    REFRESH_PROBE("Shell::renderCheckpoints");
    auto status=checkpointControls.status.data();
    auto list=checkpointControls.list.data();
    auto recovery=checkpointControls.recovery.data();
    auto recoveryText=checkpointControls.recoveryText.data();
    if(!status || !list || !recovery || !recoveryText) return;

    QStringList lines;
    lines<<"A checkpoint is the engine's own <b>dump</b> of the live surface plus "
           "a manifest of what it was taken from. It is not an Undo: it replaces "
           "the surface and reverses nothing else.";
    if(checkpointPending) lines<<"<i>Writing a checkpoint...</i>";
    if(restorePending) lines<<"<i>Restoring; waiting for the engine's next boundary...</i>";
    if(!checkpointNote.isEmpty()) lines<<"<i>"+checkpointNote.toHtmlEscaped()+"</i>";
    if(restoreReport.attempted && !restoreReport.note.isEmpty())
        lines<<(restoreReport.withinFidelity?"<i>":"<b>")+
               restoreReport.note.toHtmlEscaped()+
               (restoreReport.withinFidelity?"</i>":"</b>");
    status->setText(lines.join("<br>"));
    QStringList paths;paths<<"Store: "+QDir::toNativeSeparators(checkpointDirectory());
    if(!checkpointOrigin.isEmpty())paths<<"Origin datafile: "+QDir::toNativeSeparators(checkpointOrigin);
    if(auto exactPaths=checkpointControls.exactPaths.data())Responsive::exactText(exactPaths,paths.join('\n'));

    recovery->setVisible(recoveryPending);
    if(auto button=checkpointControls.restoreNewest.data())
        button->setEnabled(!recoveryRecord.value("newest_valid_checkpoint").toString().isEmpty());
    if(recoveryPending) recoveryText->setText(recoveryNote.toHtmlEscaped());

    {
    auto restoreButton=checkpointControls.restoreButton.data();
    auto createButton=checkpointControls.createButton.data();
    const bool live=engine && !engine->failed && !engine->finished;
    const bool ready=live && engine->ready && !engine->busy() &&
        engine->inputContext().isEmpty();
    const bool model=ready && engine->haveState &&
        engine->stateValues.value("model_present").toBool();
    if(createButton) {
        createButton->setEnabled(model && !checkpointPending && !restorePending);
        const QString tip=model?
            QString("Runs the engine's own `dump` and records what it was taken from"):
            QString("A checkpoint needs a loaded model at a ready engine boundary");
        if(createButton->toolTip()!=tip) createButton->setToolTip(tip);   // D-260
    }
    if(restoreButton)
        restoreButton->setEnabled(ready && !checkpointPending && !restorePending &&
                                  list->count()>0);
    }

    // Rebuilding the list reads and hashes every dump in the store, so it
    // happens only when the store changed. D-260: while the panel is exposed
    // the workflow wakes every 500 ms to notice an external change.
    QString key;
    {
        QDir directory(checkpointDirectory());
        for(const auto &info : directory.entryInfoList(QStringList{"*.evc"},
                                                       QDir::Files,QDir::Name))
            key+=info.fileName()+":"+QString::number(info.size())+":"+
                 QString::number(info.lastModified().toMSecsSinceEpoch())+";";
    }
    if(key==checkpointListKey) return;
    checkpointListKey=key;
    const auto selected=list->currentItem()?
        list->currentItem()->data(Qt::UserRole).toString():QString();
    list->clear();
    const auto all=listCheckpoints();
    for(int i=all.size()-1;i>=0;--i) {
        const auto &entry=all.at(i);
        QString text=entry.createdUtc+"  "+(entry.automatic?"[auto] ":"")+
            (entry.label.isEmpty()?QFileInfo(entry.manifestPath).fileName():entry.label);
        if(entry.valid) text+="  - energy "+entry.energy;
        else text+="  - REJECTED: "+entry.problem;
        auto item=new QListWidgetItem(text);
        item->setData(Qt::UserRole,entry.manifestPath);
        item->setToolTip(entry.valid?
            QDir::toNativeSeparators(entry.dumpPath)+"\nSHA-256 "+entry.dumpSha256+
                "\norigin "+QDir::toNativeSeparators(entry.originModel):
            entry.problem);
        // A rejected checkpoint stays visible and says why. Hiding it would
        // make a corrupt file look like one that was never taken.
        if(!entry.valid) item->setForeground(Qt::red);
        list->addItem(item);
        if(entry.manifestPath==selected) list->setCurrentItem(item);
    }

}

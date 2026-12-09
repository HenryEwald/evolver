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
//   * a *recovery record* marks a live session and is marked clean when the
//     window closes, so a session that crashed is recognisable on the next
//     start and the user is offered explicit choices rather than an automatic
//     restore of something they may not want.
//
// A manifest whose dump is missing, the wrong size, the wrong hash, or not an
// engine dump at all is rejected and named; it is never partially applied.
#include "theme.h"
#include "shell.h"
#include "refreshprobe.h"
#include "workspacechrome.h"
#include "responsive.h"
#include "actions.h"
#include "engine.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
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
#include <cmath>

namespace {

const char *checkpointKind="evolver-gui-checkpoint";
const char *recoveryKind="evolver-gui-recovery";
const int checkpointVersion=1;
// A dump of a large surface is still a text datafile; this is a sanity bound
// for hashing it, not a policy limit on model size.
const qint64 hashLimit=512LL*1024*1024;

QString sha256Of(const QString &path,qint64 *bytes)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) return QString();
    if(file.size()>hashLimit) return QString();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if(!hash.addData(&file)) return QString();
    if(bytes) *bytes=file.size();
    return QString::fromLatin1(hash.result().toHex());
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
        "Coordinates come back to about 1e-15 relative, not bit for bit, "
        "because `src/dump.c` writes a coordinate as `%17.15g` - 15 significant "
        "digits where a double needs 17. Topology, counts and saved settings do "
        "come back identical."};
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

Shell::Checkpoint Shell::readCheckpoint(const QString &manifestPath)
{
    Checkpoint checkpoint;
    checkpoint.manifestPath=QFileInfo(manifestPath).absoluteFilePath();
    QFile file(checkpoint.manifestPath);
    if(!file.open(QIODevice::ReadOnly)) {
        checkpoint.problem="the manifest cannot be read"; return checkpoint;
    }
    QJsonParseError error{};
    const auto document=QJsonDocument::fromJson(file.readAll(),&error);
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
    qint64 bytes=0;
    const auto hash=sha256Of(checkpoint.dumpPath,&bytes);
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
    const auto names=directory.entryList(QStringList{"*.evc"},QDir::Files,QDir::Name);
    for(const auto &name : names)
        found.append(readCheckpoint(directory.absoluteFilePath(name)));
    std::sort(found.begin(),found.end(),[](const Checkpoint &a,const Checkpoint &b) {
        return a.createdUtc<b.createdUtc;
    });
    return found;
}

bool Shell::deleteCheckpoint(const QString &manifestPath,QString *problem)
{
    const auto checkpoint=readCheckpoint(manifestPath);
    // A manifest that cannot be validated is still removable: Delete exists to
    // clear one out. The dump beside it goes only when the manifest named one.
    bool ok=true;
    if(!checkpoint.dumpPath.isEmpty() && QFileInfo(checkpoint.dumpPath).isFile())
        ok=QFile::remove(checkpoint.dumpPath) && ok;
    if(QFileInfo(manifestPath).isFile())
        ok=QFile::remove(QFileInfo(manifestPath).absoluteFilePath()) && ok;
    if(!ok && problem) *problem="the checkpoint's files could not all be removed";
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

    const auto directory=checkpointDirectory();
    const auto stamp=QDateTime::currentDateTimeUtc();
    const auto used=label.trimmed().isEmpty()?
        (automatic?QString("Autosave "):QString("Checkpoint "))+
            stamp.toString("yyyy-MM-dd HH:mm:ss")+" UTC":
        label.trimmed();
    const auto base=(automatic?QString("auto-"):QString("cp-"))+
        stamp.toString("yyyyMMdd-HHmmsszzz")+"-"+slugOf(used);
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
    QJsonObject pending;
    pending.insert("label",used);
    pending.insert("automatic",automatic);
    pending.insert("created_utc",stamp.toString(Qt::ISODate));
    pending.insert("dump_path",dumpPath);
    pending.insert("manifest_path",manifestPath);
    pending.insert("diagnostics_before",engine->diagnostics.size());
    pending.insert("deadline",QString::number(
        QDateTime::currentMSecsSinceEpoch()+180000));
    if(!dispatch(command,automatic?QString("Autosave"):QString("Checkpoint")))
        return refuse("the engine would not take the dump command");
    pendingCheckpoint=pending;
    checkpointPending=true;
    checkpointNote="Writing \""+used+"\": the engine is dumping the live surface.";
    renderCheckpoints();
    return true;
}

void Shell::pumpCheckpoint()
{
    if(!checkpointPending) return;
    const auto dumpPath=pendingCheckpoint.value("dump_path").toString();
    const auto manifestPath=pendingCheckpoint.value("manifest_path").toString();
    const auto label=pendingCheckpoint.value("label").toString();
    const bool automatic=pendingCheckpoint.value("automatic").toBool();
    auto abandon=[&](const QString &why) {
        checkpointPending=false; pendingCheckpoint=QJsonObject();
        // Nothing half-written is left behind that a later scan could read as
        // a checkpoint: the dump goes with the failed attempt.
        if(QFileInfo(dumpPath).isFile()) QFile::remove(dumpPath);
        checkpointNote="Checkpoint \""+label+"\" was not written: "+why;
        transcript->appendPlainText("["+checkpointNote+"]");
        renderCheckpoints();
    };
    if(!engine || engine->failed || engine->finished) {
        abandon("the engine stopped before the dump finished"); return;
    }
    if(QDateTime::currentMSecsSinceEpoch()>
       pendingCheckpoint.value("deadline").toString().toLongLong()) {
        abandon("the engine did not finish the dump in time"); return;
    }
    if(!engine->ready || engine->busy() || !engine->inputContext().isEmpty()) return;

    if(!QFileInfo(dumpPath).isFile()) {
        abandon("the engine wrote no file at "+QDir::toNativeSeparators(dumpPath)); return;
    }
    if(fileKind(dumpPath)!=FileKind::Snapshot) {
        abandon("what the engine wrote is "+fileKindName(fileKind(dumpPath))+
                ", not an engine dump"); return;
    }
    if(engine->diagnostics.size()>pendingCheckpoint.value("diagnostics_before").toInt() &&
       engine->diagnostics.last().severity=="error") {
        abandon("the engine reported an error while dumping: "+
                engine->diagnostics.last().text); return;
    }
    qint64 bytes=0;
    const auto hash=sha256Of(dumpPath,&bytes);
    if(hash.isEmpty() || bytes<=0) {
        abandon("the dump could not be read back to hash it"); return;
    }

    QJsonObject document;
    document.insert("kind",QString::fromLatin1(checkpointKind));
    document.insert("checkpoint_version",checkpointVersion);
    document.insert("label",label);
    document.insert("automatic",automatic);
    document.insert("created_utc",pendingCheckpoint.value("created_utc"));
    document.insert("session",sessionId);
    QJsonObject dump;
    dump.insert("file",QFileInfo(dumpPath).fileName());
    dump.insert("bytes",QString::number(bytes));
    dump.insert("sha256",hash);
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
        qint64 size=0;
        const auto digest=sha256Of(path,&size);
        entry.insert("present",QFileInfo(path).isFile());
        entry.insert("sha256",digest);
        entry.insert("bytes",QString::number(size));
        dependencies.append(entry);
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
        "Structure, counts and saved settings restore identically; coordinates "
        "and every number derived from them restore to about 1e-15 relative, "
        "because src/dump.c writes a coordinate as %17.15g. Measured in "
        "planning/gui/validation/19-dump-reload/audit.txt.");
    document.insert("not_restored",QJsonArray::fromStringList(notRestoredNotes()));

    QFile file(manifestPath);
    if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate)) {
        abandon("the manifest could not be written"); return;
    }
    const auto bytesOut=QJsonDocument(document).toJson(QJsonDocument::Indented);
    if(file.write(bytesOut)!=bytesOut.size()) {
        file.close(); QFile::remove(manifestPath);
        abandon("the manifest could not be written in full"); return;
    }
    file.close();
    // Read it straight back through exactly the path a restore uses. A
    // checkpoint this window cannot validate is not offered as one.
    const auto written=readCheckpoint(manifestPath);
    if(!written.valid) {
        QFile::remove(manifestPath);
        abandon("the manifest it just wrote does not validate: "+written.problem);
        return;
    }
    checkpointPending=false; pendingCheckpoint=QJsonObject();
    lastCheckpointManifest=manifestPath;
    if(automatic) {
        autosaveLast=QDateTime::currentDateTimeUtc();
        autosaveRevision=engine->stateRevision;
    }
    checkpointNote="Checkpoint \""+label+"\" written and validated: energy "+
        written.energy+", "+QDir::toNativeSeparators(written.dumpPath)+".";
    transcript->appendPlainText("["+checkpointNote+
        " It restores the surface, not the session: the Checkpoints panel lists "
        "what it does not put back.]");
    if(automatic) {
        // Bounded: the oldest autosaves go when a new one arrives.
        QList<Checkpoint> autos;
        for(const auto &entry : listCheckpoints()) if(entry.automatic) autos.append(entry);
        while(autos.size()>qMax(1,autosaveKeep)) {
            const auto oldest=autos.takeFirst();
            QString ignored;
            deleteCheckpoint(oldest.manifestPath,&ignored);
        }
    }
    writeRecoveryRecord(false);
    renderCheckpoints();
}

// ---------------------------------------------------------------------------
// Restoring.
// ---------------------------------------------------------------------------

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
    // The numbers in a checkpoint belong to the build that produced them. A
    // differing REAL width, ambient dimension or element-ID width would make
    // the comparison meaningless, so it is refused and named rather than run.
    const auto recorded=checkpoint.document.value("engine").toObject();
    const auto capabilities=engine->stateValues.value("capabilities").toObject();
    for(const auto &key : {"real_kind","max_coordinates","element_id_bits"}) {
        const auto want=recorded.value(key),have=capabilities.value(key);
        if(want.isUndefined() || have.isUndefined()) continue;
        if(want!=have)
            return refuse(QString("this engine's ")+key+" is "+plain(have)+
                " and the checkpoint was taken with "+plain(want)+
                "; the recorded numbers would not be comparable");
    }
    restoreReport=RestoreReport();
    restoreReport.attempted=true;
    restoreReport.label=checkpoint.label;
    restoreReport.manifestPath=checkpoint.manifestPath;
    restoreReport.energyBefore=checkpoint.energy;
    QJsonObject pending;
    pending.insert("manifest",checkpoint.manifestPath);
    pending.insert("dump",checkpoint.dumpPath);
    pending.insert("generation_before",QString::number(engine->stateGeneration));
    pending.insert("stage",(engine->failed||engine->finished)?
        QString("await_engine"):QString("load"));
    pending.insert("deadline",QString::number(
        QDateTime::currentMSecsSinceEpoch()+180000));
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
    auto finish=[&](const QString &note) {
        restorePending=false; pendingRestore=QJsonObject();
        restoreReport.note=note;
        transcript->appendPlainText("["+note+"]");
        renderCheckpoints();
    };
    if(QDateTime::currentMSecsSinceEpoch()>
       pendingRestore.value("deadline").toString().toLongLong()) {
        finish("Restore gave up: the engine did not reach a usable boundary in time.");
        return;
    }
    if(!engine || engine->failed || engine->finished) {
        // A crash-recovery restore waits for the fresh engine rather than
        // failing; an ordinary one has nothing left to load into.
        if(pendingRestore.value("stage").toString()=="await_engine") return;
        finish("Restore stopped: the engine is gone."); return;
    }
    const auto stage=pendingRestore.value("stage").toString();
    if(stage=="await_engine") {
        if(!engine->ready && engine->inputContext()!="file_name") return;
        pendingRestore.insert("stage","load");
        pendingRestore.insert("generation_before",QString::number(engine->stateGeneration));
        pumpRestore(); return;
    }
    if(stage=="load") {
        if(engine->busy()) return;
        const auto context=engine->inputContext();
        if(!engine->ready && context!="file_name") return;
        if(!context.isEmpty() && context!="file_name") return;
        const auto manifest=pendingRestore.value("manifest").toString();
        if(!openModel(pendingRestore.value("dump").toString())) {
            finish("Restore stopped: the engine would not take the load command.");
            return;
        }
        // The origin datafile travels with the checkpoint, so a chain of
        // restores still names the source this work began from.
        checkpointOrigin=readCheckpoint(manifest).originModel;
        pendingRestore.insert("stage","settle");
        renderCheckpoints();
        return;
    }
    // stage == "settle": wait for the engine to publish the new model.
    if(engine->busy() || !engine->ready || !engine->inputContext().isEmpty()) return;
    if(!engine->haveState) return;
    if(engine->stateGeneration==
       pendingRestore.value("generation_before").toString().toULongLong()) return;
    const auto checkpoint=readCheckpoint(pendingRestore.value("manifest").toString());
    if(!engine->stateValues.value("model_present").toBool()) {
        restoreReport.loaded=false;
        finish("Restore failed: the engine loaded no model from the checkpoint's dump.");
        return;
    }
    restoreReport.loaded=true;
    restoreReport.energyAfter=engine->stateValues.value("total_energy").toString();
    const auto after=countsOf(engine->stateValues.value("counts").toObject());
    restoreReport.countsMatch=true;
    QStringList differing;
    for(auto it=checkpoint.counts.begin();it!=checkpoint.counts.end();++it)
        if(after.value(it.key())!=it.value()) {
            restoreReport.countsMatch=false;
            differing<<it.key()+" "+it.value()+" -> "+after.value(it.key(),"absent");
        }
    const double was=restoreReport.energyBefore.toDouble();
    const double now=restoreReport.energyAfter.toDouble();
    const double relative=was!=0?std::fabs(was-now)/std::fabs(was):std::fabs(now);
    restoreReport.relative=QString::number(relative,'g',3);
    restoreReport.withinFidelity=restoreReport.countsMatch && relative<=checkpointFidelity;
    QString note;
    if(restoreReport.withinFidelity)
        note="Restored \""+checkpoint.label+"\". Counts identical; energy "+
            restoreReport.energyBefore+" -> "+restoreReport.energyAfter+
            ", relative difference "+restoreReport.relative+
            ", within the documented dump/reload fidelity of "+
            QString::number(checkpointFidelity,'g',3)+".";
    else if(!restoreReport.countsMatch)
        note="Restored \""+checkpoint.label+"\", but NOT within the documented "
             "fidelity: element counts differ ("+differing.join("; ")+").";
    else
        note="Restored \""+checkpoint.label+"\", but NOT within the documented "
             "fidelity: energy "+restoreReport.energyBefore+" -> "+
             restoreReport.energyAfter+", relative difference "+
             restoreReport.relative+" exceeds "+
             QString::number(checkpointFidelity,'g',3)+".";
    finish(note);
}

// ---------------------------------------------------------------------------
// Bounded autosave.
// ---------------------------------------------------------------------------

void Shell::pumpAutosave()
{
    if(!autosaveEnabled || checkpointPending || restorePending) return;
    if(!engine || engine->failed || engine->finished) return;
    if(!engine->ready || engine->busy() || !engine->inputContext().isEmpty()) return;
    if(!engine->haveState || !engine->stateValues.value("model_present").toBool()) return;
    if(!promptPlan.isEmpty() || !pendingWorkspace.isEmpty()) return;
    // Something has to have happened since the last autosave, and enough time
    // has to have passed. That is the whole policy, and it is why an idle
    // window writes nothing at all.
    if(engine->stateRevision<=autosaveRevision) return;
    if(!autosaveLast.isValid()) {
        // The first published boundary of a session establishes the mark to
        // autosave *from*; it is not itself autosaved.
        autosaveRevision=engine->stateRevision;
        autosaveLast=QDateTime::currentDateTimeUtc();
        return;
    }
    if(autosaveLast.secsTo(QDateTime::currentDateTimeUtc())<qMax(1,autosaveIntervalSeconds))
        return;
    QString problem;
    beginCheckpoint(QString(),true,&problem);
}

// ---------------------------------------------------------------------------
// Crash restart and the recovery record.
// ---------------------------------------------------------------------------

void Shell::writeRecoveryRecord(bool clean)
{
    if(sessionId.isEmpty()) return;
    QJsonObject record;
    record.insert("kind",QString::fromLatin1(recoveryKind));
    record.insert("recovery_version",checkpointVersion);
    record.insert("session",sessionId);
    record.insert("updated_utc",QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    record.insert("clean_exit",clean);
    record.insert("model_path",loadedModelPath);
    record.insert("origin_model",checkpointOriginModel());
    if(engine) record.insert("engine_options",QJsonArray::fromStringList(engine->options));
    QString newest;
    for(const auto &entry : listCheckpoints()) if(entry.valid) newest=entry.manifestPath;
    record.insert("newest_valid_checkpoint",newest);
    QFile file(QDir(checkpointDirectory()).filePath("recovery.json"));
    if(!file.open(QIODevice::WriteOnly|QIODevice::Truncate)) return;
    file.write(QJsonDocument(record).toJson(QJsonDocument::Indented));
    file.close();
    if(!recoveryPending) recoveryRecord=record;
}

void Shell::scanForRecovery()
{
    if(recoveryScanned || !engine) return;
    recoveryScanned=true;
    if(sessionId.isEmpty())
        sessionId=QUuid::createUuid().toString(QUuid::WithoutBraces);
    QFile file(QDir(checkpointDirectory()).filePath("recovery.json"));
    if(file.open(QIODevice::ReadOnly)) {
        const auto previous=QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        if(previous.value("kind").toString()==QString::fromLatin1(recoveryKind) &&
           !previous.value("clean_exit").toBool() &&
           previous.value("session").toString()!=sessionId) {
            recoveryPending=true;
            recoveryRecord=previous;
            const auto newest=previous.value("newest_valid_checkpoint").toString();
            recoveryNote="A previous session (last seen "+
                previous.value("updated_utc").toString()+" UTC) did not close "
                "normally. "+(newest.isEmpty()?
                    QString("It left no valid checkpoint."):
                    "Its newest valid checkpoint is "+
                        QDir::toNativeSeparators(newest)+".")+
                " Nothing has been restored: choose below.";
            transcript->appendPlainText("["+recoveryNote+"]");
        }
    }
    // This session is live from here until the window closes cleanly.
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
    status->setObjectName("checkpointStatus");
    status->setWordWrap(true);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(status);
    auto exactPaths=new QLabel;exactPaths->setObjectName("checkpointExactPaths");layout->addWidget(exactPaths);

    // Recovery comes first because it is the only group that is ever about
    // something that already went wrong. It stays hidden otherwise.
    auto recovery=new QGroupBox("Recover a session that did not finish");
    recovery->setObjectName("checkpointRecovery");
    auto recoveryLayout=new QVBoxLayout(recovery);
    auto recoveryText=new QLabel;
    recoveryText->setObjectName("checkpointRecoveryText");
    recoveryText->setWordWrap(true);
    recoveryLayout->addWidget(recoveryText);
    auto restoreNewest=new QPushButton("Restore the newest valid checkpoint"); Theme::setRole(restoreNewest,"command","rotate-ccw");
    restoreNewest->setObjectName("checkpointRecoverRestore");
    restoreNewest->setToolTip("Loads that checkpoint's dump through the engine's "
                              "ordinary load route, then reports the difference.");
    connect(restoreNewest,&QPushButton::clicked,this,[this] {
        const auto newest=recoveryRecord.value("newest_valid_checkpoint").toString();
        if(newest.isEmpty()) {
            transcript->appendPlainText("[That session left no valid checkpoint]");
            return;
        }
        if(engine && (engine->failed || engine->finished) && restartRequested)
            restartRequested();
        QString problem;
        if(beginRestore(newest,&problem)) { recoveryPending=false; renderCheckpoints(); }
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
        if(openModel(model)) { recoveryPending=false; renderCheckpoints(); }
    });
    recoveryLayout->addWidget(reloadModel);
    auto dismiss=new QPushButton("Continue without recovering"); Theme::setRole(dismiss,"command","arrow-right");
    dismiss->setObjectName("checkpointRecoverDismiss");
    connect(dismiss,&QPushButton::clicked,this,[this] {
        recoveryPending=false;
        recoveryNote.clear();
        writeRecoveryRecord(false);
        renderCheckpoints();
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
    list->setObjectName("checkpointList");
    list->setAlternatingRowColors(true);
    savedLayout->addWidget(list);
    auto restoreButton=new QPushButton("Restore selected"); Theme::setRole(restoreButton,"caution","rotate-ccw");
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
               "Delete "+QFileInfo(manifest).fileName()+" and its dump? This "
               "removes the files permanently.")!=QMessageBox::Yes) return;
        QString problem;
        deleteCheckpoint(manifest,&problem);
    });
    savedLayout->addWidget(deleteButton);
    layout->addWidget(saved);

    auto autosave=new QGroupBox("Autosave (bounded)");
    auto autosaveForm=new QFormLayout(autosave);
    auto enabled=new QCheckBox("Autosave a checkpoint while the model changes");
    enabled->setObjectName("checkpointAutosaveEnabled");
    enabled->setChecked(autosaveEnabled);
    connect(enabled,&QCheckBox::toggled,this,[this](bool on) {
        autosaveEnabled=on; renderCheckpoints();
    });
    autosaveForm->addRow(QString(),enabled);
    auto interval=new QSpinBox;
    interval->setObjectName("checkpointAutosaveInterval");
    interval->setRange(1,86400);
    interval->setSuffix(" s");
    interval->setValue(autosaveIntervalSeconds);
    interval->setToolTip("At most one autosave per this many seconds, and only "
                         "when the engine's state revision has moved.");
    connect(interval,&QSpinBox::valueChanged,this,[this](int value) {
        autosaveIntervalSeconds=value; renderCheckpoints();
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
    auto status=checkpointDock->findChild<QLabel *>("checkpointStatus");
    auto list=checkpointDock->findChild<QListWidget *>("checkpointList");
    auto recovery=checkpointDock->findChild<QGroupBox *>("checkpointRecovery");
    auto recoveryText=checkpointDock->findChild<QLabel *>("checkpointRecoveryText");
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
    if(auto exactPaths=checkpointDock->findChild<QLabel *>("checkpointExactPaths"))Responsive::exactText(exactPaths,paths.join('\n'));

    recovery->setVisible(recoveryPending);
    if(recoveryPending) recoveryText->setText(recoveryNote.toHtmlEscaped());

    {
    auto restoreButton=checkpointDock->findChild<QPushButton *>("checkpointRestore");
    auto createButton=checkpointDock->findChild<QPushButton *>("checkpointCreate");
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

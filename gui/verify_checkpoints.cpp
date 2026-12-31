// Phase 20 acceptance: real checkpoints, the real isolated engine, a real
// process crash, and the plain command-line Evolver.
//
// Nothing here is asserted from a message this window printed about itself.
// A checkpoint is validated by reading its files back; a restore is validated
// by comparing the engine's own published numbers against what the manifest
// recorded; a rejection is validated by showing the state did not move; and
// the crash is a real TerminateProcess on the real engine process.
#include "engine.h"
#include "shell.h"
#include "actions.h"
#include <QCoreApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextStream>
#include <QWindow>
#include <QUuid>
#include <QtTest/QTest>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

bool copyOver(const QString &from,const QString &to)
{
    if(QFileInfo::exists(to)) QFile::remove(to);
    return QFile::copy(from,to);
}

// Copy a checkpoint pair under a new base name, so a deliberately damaged
// copy never touches the good one.
bool copyCheckpoint(const Shell::Checkpoint &source,const QString &directory,
                    const QString &base,QString *manifestOut,QString *dumpOut)
{
    const auto manifest=QDir(directory).absoluteFilePath(base+".evc");
    const auto dump=QDir(directory).absoluteFilePath(base+".dmp");
    if(!copyOver(source.dumpPath,dump)) return false;
    QFile file(source.manifestPath);
    if(!file.open(QIODevice::ReadOnly)) return false;
    auto document=QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    auto block=document.value("dump").toObject();
    block.insert("file",QFileInfo(dump).fileName());
    document.insert("dump",block);
    QFile out(manifest);
    if(!out.open(QIODevice::WriteOnly|QIODevice::Truncate)) return false;
    out.write(QJsonDocument(document).toJson(QJsonDocument::Indented));
    out.close();
    if(manifestOut) *manifestOut=manifest;
    if(dumpOut) *dumpOut=dump;
    return true;
}

bool truncateFile(const QString &path,qint64 keep)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadWrite)) return false;
    const bool ok=file.resize(keep);
    file.close();
    return ok;
}

// Change one byte without changing the size: a hash failure that a size check
// alone would not catch.
bool flipByte(const QString &path,qint64 at)
{
    QFile file(path);
    if(!file.open(QIODevice::ReadWrite)) return false;
    if(!file.seek(at)) { file.close(); return false; }
    char byte=0;
    if(file.read(&byte,1)!=1) { file.close(); return false; }
    byte=(byte=='9')?'8':'9';
    if(!file.seek(at)) { file.close(); return false; }
    const bool ok=file.write(&byte,1)==1;
    file.close();
    return ok;
}

QMap<QString,QString> publishedCounts(const QJsonObject &values)
{
    QMap<QString,QString> counts;
    const auto object=values.value("counts").toObject();
    for(auto it=object.begin();it!=object.end();++it)
        counts.insert(it.key(),it.value().toString());
    return counts;
}

}

int verifyCheckpoints(Shell &shell,Engine &started,const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(directory+"/checks.txt");
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true;
    auto check=[&](bool ok,const QString &name) {
        log << (ok?"PASS ":"FAIL ") << name << '\n'; log.flush(); passed &= ok;
    };
    auto note=[&](const QString &text) { log << "note " << text << '\n'; log.flush(); };
    // The engine object is replaced when the crashed one is restarted, so
    // every check reads the shell's current engine.
    auto engine=[&]() -> Engine & { return *shell.engine; };
    Q_UNUSED(started);
    auto wait=[&](auto condition) {
        QElapsedTimer timer; timer.start();
        while(!condition() && timer.elapsed()<180000) QTest::qWait(20);
        return condition();
    };
    auto ready=[&] {
        return wait([&] { return shell.engine && !shell.engine->failed &&
                                 engine().ready && !engine().busy() &&
                                 engine().inputContext().isEmpty(); });
    };
    auto energy=[&] { return engine().stateValues.value("total_energy").toString(); };
    auto settled=[&] {
        return wait([&] { return !shell.checkpointPending && !shell.restorePending; })
               && ready();
    };

    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real window is exposed");
    check(shell.checkpointDock!=nullptr,
          "the Checkpoints panel is integrated in the dockable shell");
    const auto store=shell.checkpointDirectory();
    note("checkpoint store "+QDir::toNativeSeparators(store));

    if(!engine().stateValues.value("model_present").toBool()) {
        check(wait([&] { return engine().inputContext()=="file_name" || engine().ready; }),
              "engine reaches a load boundary");
        check(shell.openModel(QFileInfo("fe/cube.fe").absoluteFilePath()) && ready(),
              "cube loads through the ordinary engine file route");
    } else check(ready(),"engine is ready with a real model");

    // ---- 1. a checkpoint exists only for validated state -------------------
    // While the engine is waiting on its own prompt there is no boundary to
    // checkpoint at, and the refusal says so rather than dumping anyway.
    check(shell.dispatch("'P'","Checkpoints gate") &&
          wait([&] { return !engine().inputContext().isEmpty(); }),
          "the engine is put at one of its own prompts");
    QString promptProblem;
    check(!shell.beginCheckpoint("at a prompt",false,&promptProblem),
          "a checkpoint is refused while the engine is waiting for a prompt answer");
    check(promptProblem.contains("prompt"),"the refusal names the prompt: "+promptProblem);
    check(shell.dispatchAnswer("0","Checkpoints gate (menu cancel)",shell.currentPrompt()) && ready(),
          "the console answers the engine's menu and the session returns to ready");
    const int afterPrompt=QDir(store).entryList(QStringList{"*.evc"},QDir::Files).size();
    check(afterPrompt==0,"the refused checkpoint wrote nothing into the store");

    // ---- 2. an evolved and refined fixture, checkpointed -------------------
    check(shell.runAction("evolve.go",{{"count","10"}},"Checkpoints gate") && ready(),
          "ten iterations run through the shared registry");
    check(shell.runAction("mesh.refine",{},"Checkpoints gate") && ready(),
          "the mesh refines through the shared registry");
    check(shell.runAction("evolve.go",{{"count","10"}},"Checkpoints gate") && ready(),
          "ten more iterations run on the refined mesh");
    const auto evolvedEnergy=energy();
    const auto evolvedCounts=publishedCounts(engine().stateValues);
    note("evolved+refined energy "+evolvedEnergy);
    note("evolved+refined counts "+QStringList(evolvedCounts.values()).join(' '));

    QString problem;
    check(shell.beginCheckpoint("evolved and refined",false,&problem) && settled(),
          "a labelled checkpoint is created from validated state");
    auto listed=shell.listCheckpoints();
    check(listed.size()==1 && listed.first().valid,
          "the store holds exactly one checkpoint and it validates");
    if(listed.isEmpty()) { log<<"RESULT FAIL\n"; return 1; }
    const auto evolved=listed.first();
    note("checkpoint dump "+QDir::toNativeSeparators(evolved.dumpPath));
    note("checkpoint sha256 "+evolved.dumpSha256);
    check(evolved.label=="evolved and refined","the checkpoint carries its label");
    // E3: listing an unchanged store reuses what it read; a changed file is
    // read and hashed again, so a damaged dump is never shown as valid.
    {
        const auto reads=shell.checkpointReads;
        QElapsedTimer listing; listing.start();
        const auto fresh=Shell::readCheckpoint(evolved.manifestPath);
        const auto freshNs=listing.nsecsElapsed(); listing.restart();
        const auto again=shell.listCheckpoints();
        note("E3 one checkpoint: fresh read and hash "+QString::number(freshNs/1000)+" us, cached listing "+
             QString::number(listing.nsecsElapsed()/1000)+" us (dump "+QString::number(evolved.dumpBytes)+" bytes)");
        check(fresh.valid && shell.checkpointReads==reads && again.size()==1 && again.first().valid &&
              again.first().dumpSha256==evolved.dumpSha256,
              "listing the unchanged store again reads and hashes no checkpoint");
        QString copyManifest,copyDump;
        const bool copied=copyCheckpoint(evolved,shell.checkpointDirectory(),"e3-cache-copy",&copyManifest,&copyDump);
        auto withCopy=shell.listCheckpoints();
        auto copyEntry=[&](const QList<Shell::Checkpoint> &entries) {
            for(const auto &entry:entries) if(QFileInfo(entry.manifestPath)==QFileInfo(copyManifest)) return entry;
            return Shell::Checkpoint();
        };
        const auto afterCopy=shell.checkpointReads;
        check(copied && withCopy.size()==2 && copyEntry(withCopy).valid && afterCopy==reads+1,
              "a new checkpoint in the store is read once, the unchanged one is reused");
        QTest::qWait(20);
        check(flipByte(copyDump,QFileInfo(copyDump).size()/2),"one byte of the copy's dump is changed");
        withCopy=shell.listCheckpoints();
        check(!copyEntry(withCopy).valid && copyEntry(withCopy).problem.contains("SHA-256") &&
              shell.checkpointReads==afterCopy+1,
              "the changed dump is read again and rejected ("+copyEntry(withCopy).problem+")");
        QFile::remove(copyManifest); QFile::remove(copyDump);
        check(shell.listCheckpoints().size()==1,"the copy is removed from the store");
    }
    check(Shell::fileKind(evolved.dumpPath)==Shell::FileKind::Snapshot,
          "the checkpoint's data file identifies itself as an engine dump");
    check(evolved.energy==evolvedEnergy,
          "the manifest records the engine's own published energy, digit for digit");
    check(evolved.counts==evolvedCounts,
          "the manifest records the engine's own published element counts");
    check(evolved.document.value("engine").toObject().contains("real_kind"),
          "the manifest records the build settings the numbers depend on");
    check(evolved.document.value("not_restored").toArray().size()==
              Shell::notRestoredNotes().size() &&
          !Shell::notRestoredNotes().isEmpty(),
          "the manifest carries the list of what a restore does not put back");

    // ---- 3. move the surface away, then restore ---------------------------
    // History may be writing a saved state here; a command sent meanwhile is refused.
    check(ready(),"the engine is free before the surface is evolved further");
    const bool further=shell.runAction("evolve.go",{{"count","20"}},"Checkpoints gate") && ready();
    if(!further) note("not evolved: "+shell.transcript->toPlainText().right(400));
    check(further,"the surface is evolved further, away from the checkpoint");
    const auto movedEnergy=energy();
    note("energy after moving on "+movedEnergy);
    check(movedEnergy!=evolvedEnergy,"the surface really is at a different energy now");

    check(shell.beginRestore(evolved.manifestPath,&problem) && settled(),
          "the checkpoint restores through the engine's ordinary load route");
    check(shell.restoreReport.loaded,"the engine loaded a model from the checkpoint");
    check(shell.restoreReport.countsMatch,
          "every element count comes back identical to the manifest's");
    note("restore relative energy difference "+shell.restoreReport.relative);
    note("restored energy "+shell.restoreReport.energyAfter);
    check(shell.restoreReport.withinFidelity,
          "the restore is within the documented dump/reload fidelity of 1e-12 relative");
    check(shell.restoreReport.energyAfter==energy(),
          "the reported restored energy is the engine's own published value");
    check(publishedCounts(engine().stateValues)==evolvedCounts,
          "the engine's published counts after the restore are the checkpointed ones");
    // The bound is documented, not silently loose: the difference has to be
    // real and small, not zero because nothing happened.
    const double relative=shell.restoreReport.relative.toDouble();
    check(relative<=1e-12,"the measured relative difference is within the bound");
    note("restore fidelity bound asserted 1e-12; measured "+
         shell.restoreReport.relative);

    // ---- 4. corrupt and incomplete checkpoints are rejected ---------------
    const auto damaged=QDir(directory).filePath("damaged");
    QDir().mkpath(damaged);
    const auto safeEnergy=energy();
    const auto safeRevision=engine().stateRevision;
    auto rejects=[&](const QString &manifest,const QString &because,const QString &name) {
        const auto read=Shell::readCheckpoint(manifest);
        check(!read.valid,name+": the manifest does not validate");
        check(read.problem.contains(because),
              name+": the reason names what is wrong (\""+read.problem+"\")");
        QString why;
        check(!shell.beginRestore(manifest,&why),name+": the restore is refused");
        check(engine().stateRevision==safeRevision && energy()==safeEnergy,
              name+": the refused restore moved no engine state");
    };

    QString manifest,dump;
    check(copyCheckpoint(evolved,damaged,"truncated",&manifest,&dump),
          "a copy of the checkpoint is made for the truncation case");
    check(truncateFile(dump,QFileInfo(dump).size()/2),"the copy's dump is truncated");
    rejects(manifest,"truncated or was replaced","a truncated dump");

    check(copyCheckpoint(evolved,damaged,"flipped",&manifest,&dump),
          "a copy of the checkpoint is made for the corrupted-byte case");
    check(flipByte(dump,QFileInfo(dump).size()/2),
          "one byte of the copy's dump is changed, and its size is not");
    check(QFileInfo(dump).size()==evolved.dumpBytes,
          "the corrupted dump is still exactly the recorded size");
    rejects(manifest,"SHA-256","a dump whose bytes changed but whose size did not");

    check(copyCheckpoint(evolved,damaged,"missing",&manifest,&dump),
          "a copy of the checkpoint is made for the missing-dump case");
    check(QFile::remove(dump),"the copy's dump is removed");
    rejects(manifest,"is missing","a checkpoint whose dump is gone");

    check(copyCheckpoint(evolved,damaged,"notjson",&manifest,&dump),
          "a copy of the checkpoint is made for the unreadable-manifest case");
    {
        QFile file(manifest);
        check(file.open(QIODevice::WriteOnly|QIODevice::Truncate) &&
              file.write("{ this is not JSON at all")>0,"the copy's manifest is damaged");
        file.close();
    }
    rejects(manifest,"not valid JSON","a manifest that is not JSON");

    check(copyCheckpoint(evolved,damaged,"version",&manifest,&dump),
          "a copy of the checkpoint is made for the unknown-version case");
    {
        QFile file(manifest);
        file.open(QIODevice::ReadOnly);
        auto document=QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        document.insert("checkpoint_version",99);
        QFile out(manifest);
        out.open(QIODevice::WriteOnly|QIODevice::Truncate);
        out.write(QJsonDocument(document).toJson());
        out.close();
    }
    rejects(manifest,"is not one this build reads","a manifest from a future version");

    // A file with the right size and the right hash that is simply not an
    // engine dump: the check that a copied hash cannot satisfy.
    check(copyCheckpoint(evolved,damaged,"notadump",&manifest,&dump),
          "a copy of the checkpoint is made for the wrong-kind case");
    {
        const auto workspace=QDir(damaged).filePath("pretend.evw");
        check(shell.saveWorkspace(workspace),"a workspace is written to stand in for a dump");
        check(copyOver(workspace,dump),"the checkpoint's data file is replaced by it");
        QFile data(dump);
        data.open(QIODevice::ReadOnly);
        const auto bytes=data.readAll();
        data.close();
        QFile file(manifest);
        file.open(QIODevice::ReadOnly);
        auto document=QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        auto block=document.value("dump").toObject();
        block.insert("bytes",QString::number(bytes.size()));
        block.insert("sha256",QString::fromLatin1(
            QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex()));
        document.insert("dump",block);
        QFile out(manifest);
        out.open(QIODevice::WriteOnly|QIODevice::Truncate);
        out.write(QJsonDocument(document).toJson());
        out.close();
    }
    rejects(manifest,"not an engine dump",
            "a data file whose size and hash agree but which is not a dump");

    // ---- 4b. FIX-080: publication and restore are transactions -------------
    // A dump whose own execution reports an error publishes no manifest, even
    // when 600 later warnings saturate the bounded list (engine.cpp evicts at
    // 512) and the last diagnostic is a warning. The error is injected through
    // the engine's own diagnostic path, synchronously at execution start.
    {
        const int manifestsBefore=QDir(store).entryList(QStringList{"*.evc"},QDir::Files).size();
        const auto original=engine().executionStarted;
        bool inject=true;
        Engine *target=&engine();
        target->executionStarted=[&,original] {
            if(original) original();
            if(!inject) return;
            inject=false;
            auto emitOne=[&](const QString &severity,const QString &text) {
                Engine::Diagnostic item;
                item.severity=severity; item.text=text;
                item.execution=target->executionId();
                if(target->diagnostics.size()>=512) target->diagnostics.removeFirst();
                target->diagnostics.append(item);
                if(target->diagnostic) target->diagnostic(item);
            };
            emitOne("error","injected dump error");
            for(int i=0;i<600;++i) emitOne("warning","injected warning "+QString::number(i));
        };
        QString why;
        const bool began=shell.beginCheckpoint("saturated diagnostics",false,&why);
        const auto partial=shell.pendingCheckpoint.dumpPath;
        check(began && settled(),"a checkpoint whose dump reports an error settles");
        target->executionStarted=original;
        check(!inject,"the error was injected into the dump's own execution");
        check(engine().diagnostics.size()==512 && engine().diagnostics.last().severity=="warning",
              "the bounded list is saturated and ends in a warning");
        check(QDir(store).entryList(QStringList{"*.evc"},QDir::Files).size()==manifestsBefore,
              "no manifest is published for a dump whose execution reported an error");
        check(shell.checkpointNote.contains("injected dump error"),
              "the refusal names the dump's own error: "+shell.checkpointNote);
        check(!QFileInfo::exists(partial) || shell.checkpointNote.contains("left in place"),
              "an incomplete dump is named and left in place, not claimed for cleanup");
        if(QFileInfo::exists(partial)) QFile::remove(partial);
    }
    // A pair replaced or removed after it was validated, while the restore
    // waits for the engine, is refused before the load and moves nothing.
    auto waitsThenChanges=[&](const QString &name,auto change,const QString &because) {
        QString copyManifest,copyDump;
        check(copyCheckpoint(evolved,damaged,name,&copyManifest,&copyDump),
              name+": a valid copy of the checkpoint is made");
        check(Shell::readCheckpoint(copyManifest).valid,name+": the copy validates");
        check(shell.runAction("evolve.go",{{"count","5"}},"Checkpoints gate") &&
              !engine().ready,name+": the engine is running a command");
        QString why;
        check(shell.beginRestore(copyManifest,&why) && shell.restorePending,
              name+": the restore is accepted and waits for the boundary");
        const auto generation=engine().stateGeneration;
        change(copyManifest,copyDump);
        check(settled(),name+": the restore settles");
        check(shell.restoreReport.note.contains(because) && !shell.restoreReport.loaded,
              name+": it is refused before the load ("+shell.restoreReport.note+")");
        check(engine().stateGeneration==generation,name+": no model was loaded");
    };
    waitsThenChanges("replaced-manifest",[&](const QString &copyManifest,const QString &) {
        QFile file(copyManifest);
        file.open(QIODevice::ReadOnly);
        auto document=QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        document.insert("label","a different checkpoint");
        QFile out(copyManifest);
        out.open(QIODevice::WriteOnly|QIODevice::Truncate);
        out.write(QJsonDocument(document).toJson());
        out.close();
        check(Shell::readCheckpoint(copyManifest).valid,
              "replaced-manifest: the replacement is itself a valid manifest");
    },"manifest was replaced");
    waitsThenChanges("missing-dump",[&](const QString &,const QString &copyDump) {
        check(QFile::remove(copyDump),"missing-dump: the dump is removed while waiting");
    },"no longer validates");
    // A manifest whose recorded counts disagree with its own dump restores,
    // and says plainly it is not within fidelity.
    {
        QString copyManifest,copyDump;
        check(copyCheckpoint(evolved,damaged,"wrong-counts",&copyManifest,&copyDump),
              "wrong-counts: a copy of the checkpoint is made");
        QFile file(copyManifest);
        file.open(QIODevice::ReadOnly);
        auto document=QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        auto counts=document.value("counts").toObject();
        check(!counts.isEmpty(),"wrong-counts: the manifest records counts");
        if(!counts.isEmpty()) counts.insert(counts.begin().key(),QStringLiteral("999999"));
        document.insert("counts",counts);
        QFile out(copyManifest);
        out.open(QIODevice::WriteOnly|QIODevice::Truncate);
        out.write(QJsonDocument(document).toJson());
        out.close();
        QString why;
        check(shell.beginRestore(copyManifest,&why) && settled(),"wrong-counts: the restore settles");
        check(shell.restoreReport.loaded && !shell.restoreReport.countsMatch &&
              !shell.restoreReport.withinFidelity && shell.restoreReport.note.contains("NOT within"),
              "wrong-counts: the report says the counts differ ("+shell.restoreReport.note+")");
    }

    // A damaged checkpoint placed in the live store stays visible and says
    // why, rather than disappearing as though it had never been taken.
    check(copyCheckpoint(evolved,store,"cp-rejected-in-store",&manifest,&dump),
          "a damaged checkpoint is placed in the live store");
    check(truncateFile(dump,16),"and its dump is truncated there");
    shell.checkpointListKey.clear();
    shell.renderCheckpoints();
    auto listWidget=shell.checkpointDock->findChild<QListWidget *>("checkpointList");
    bool showsRejection=false;
    if(listWidget)
        for(int i=0;i<listWidget->count();++i)
            if(listWidget->item(i)->text().contains("REJECTED")) showsRejection=true;
    check(showsRejection,"the panel lists the damaged checkpoint as REJECTED with its reason");
    check(shell.deleteCheckpoint(manifest,&problem) && QFileInfo::exists(dump),
          "deleting a rejected manifest preserves the unverified dump");
    QFile::remove(dump);

    const auto sentinel=QDir(damaged).absoluteFilePath("sentinel.dmp");
    const auto unsafe=QDir(store).absoluteFilePath("auto-outside.evc");
    auto forged=evolved.document;
    auto target=forged.value("dump").toObject();
    target.insert("file",sentinel);
    forged.insert("dump",target);
    forged.insert("automatic",true);
    QFile out(unsafe);
    check(QFile::copy(evolved.dumpPath,sentinel) && out.open(QIODevice::WriteOnly) &&
          out.write(QJsonDocument(forged).toJson())>0,"external sentinel fixture created");
    out.close();
    shell.rotateAutosaves();
    check(!shell.deleteCheckpoint(unsafe,&problem) && Shell::readCheckpoint(unsafe).valid,
          "even a valid hash cannot authorize removal outside the store");
    QFile::remove(unsafe);
    const auto duplicate=QDir(store).filePath("duplicate.evc");
    check(QFile::copy(evolved.manifestPath,duplicate) &&
          !shell.deleteCheckpoint(evolved.manifestPath,&problem) &&
          !shell.deleteCheckpoint(duplicate,&problem) &&
          Shell::readCheckpoint(evolved.manifestPath).valid,
          "both sides of a shared reference are protected");
    QFile::remove(duplicate);
#ifdef Q_OS_WIN
    auto alias=QDir(store).filePath("alias.dmp");
    check(CreateHardLinkW(reinterpret_cast<LPCWSTR>(alias.utf16()),
                          reinterpret_cast<LPCWSTR>(evolved.dumpPath.utf16()),nullptr) &&
          !shell.deleteCheckpoint(evolved.manifestPath,&problem) &&
          Shell::readCheckpoint(evolved.manifestPath).valid,
          "a second physical name prevents deletion");
    QFile::remove(alias);
    auto held=CreateFileW(reinterpret_cast<LPCWSTR>(evolved.manifestPath.utf16()),
        GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    check(held!=INVALID_HANDLE_VALUE && !shell.deleteCheckpoint(evolved.manifestPath,&problem) &&
          problem.contains(evolved.manifestPath) && QFileInfo::exists(evolved.dumpPath),
          "a locked manifest reports its path and leaves the dump intact");
    if(held!=INVALID_HANDLE_VALUE) CloseHandle(held);
    check(copyCheckpoint(evolved,store,"cp-locked-dump",&manifest,&dump),
          "partial failure fixture created");
    held=CreateFileW(reinterpret_cast<LPCWSTR>(dump.utf16()),GENERIC_READ,
        FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    check(held!=INVALID_HANDLE_VALUE && !shell.deleteCheckpoint(manifest,&problem) &&
          problem.contains(dump) && QFileInfo::exists(dump),
          "partial deletion identifies the locked dump that remains");
    if(held!=INVALID_HANDLE_VALUE) CloseHandle(held);
    QFile::remove(dump);
#endif

    // ---- 5. external side effects are never claimed to be reversed --------
    const auto sideEffect=QDir(directory).filePath("side-effect.dmp");
    check(shell.saveSnapshot(sideEffect) && ready(),
          "the session writes a file outside the checkpoint store");
    check(QFileInfo(sideEffect).isFile(),"that file exists before the restore");
    check(shell.beginRestore(evolved.manifestPath,&problem) && settled(),
          "the checkpoint is restored again");
    check(QFileInfo(sideEffect).isFile(),
          "the file the session wrote is still there: a restore reverses no file write");
    const auto transcriptText=shell.transcript->toPlainText();
    check(transcriptText.contains("reverses nothing outside it"),
          "the restore says in words that it reverses nothing outside the surface");
    check(!transcriptText.contains("undone") && !transcriptText.contains("Undo"),
          "nothing in the session transcript calls a restore an Undo");
    auto limits=shell.checkpointDock->findChild<QLabel *>("checkpointLimits");
    check(limits && limits->text().contains("NOT reversed") &&
          limits->text().contains("random") && limits->text().contains("conj_grad"),
          "the panel lists the file, random-stream and optimizer limits as unrestored");
    // The limits are the engine's own behaviour, asserted rather than trusted.
    // `random` draws from `kb_drand()`, a static Mersenne-Twister state in
    // `src/utility.c` that no dump writes and that a load does not reset, so a
    // restore does not put the stream back where the checkpoint was taken.
    auto askRandom=[&] {
        // A reload's own output is still arriving on stdout, so the channel is
        // allowed to drain before the mark is taken, and the answer is the
        // last number in what `print random` itself produced.
        ready(); QTest::qWait(400);
        const auto mark=engine().stdoutBytes.size();
        if(!shell.dispatch("print random","Checkpoints gate") || !ready()) return QString();
        QTest::qWait(400);
        const auto text=QString::fromUtf8(engine().stdoutBytes.mid(mark));
        static const QRegularExpression number("(-?\\d+\\.\\d+(?:[eE][-+]?\\d+)?)");
        QString last;
        auto matches=number.globalMatch(text);
        while(matches.hasNext()) last=matches.next().captured(1);
        return last;
    };
    const auto firstRandom=askRandom();
    check(!firstRandom.isEmpty(),"the engine answers `print random` after the restore");
    check(shell.beginRestore(evolved.manifestPath,&problem) && settled(),
          "the same checkpoint is restored once more");
    const auto secondRandom=askRandom();
    check(!secondRandom.isEmpty(),"the engine answers `print random` after that restore");
    note("random after first restore "+firstRandom+", after second "+secondRandom);
    check(firstRandom!=secondRandom,
          "the random stream is NOT put back by a restore, exactly as the panel says");

    // ---- 6. bounded autosave ----------------------------------------------
    auto automatic=shell.checkpointDock->findChild<QCheckBox *>("checkpointAutosaveEnabled");
    if(!automatic) { check(false,"autosave control exists"); return 1; }
    automatic->setChecked(false);
    const int before=QDir(store).entryList(QStringList{"*.evc"},QDir::Files).size();
    check(shell.runAction("evolve.go",{{"count","1"}},"Checkpoints gate") && ready(),
          "the model changes with autosave off");
    QTest::qWait(1500);
    check(QDir(store).entryList(QStringList{"*.evc"},QDir::Files).size()==before,
          "autosave off writes nothing at all");

    automatic->setChecked(true);
    shell.autosaveIntervalSeconds=1;
    shell.autosaveKeep=2;
    for(int i=0;i<5;++i) {
        shell.runAction("evolve.go",{{"count","1"}},"Checkpoints gate");
        ready();
        QTest::qWait(1200);
        settled();
    }
    auto autos=[&] {
        QList<Shell::Checkpoint> found;
        for(const auto &entry : shell.listCheckpoints())
            if(entry.automatic) found.append(entry);
        return found;
    };
    note("autosaves kept "+QString::number(autos().size())+" of a bound of "+
         QString::number(shell.autosaveKeep));
    check(!autos().isEmpty(),"autosave wrote checkpoints while the model was changing");
    check(autos().size()<=shell.autosaveKeep,
          "autosave is bounded: never more than the configured number is kept");
    bool autosValid=true;
    for(const auto &entry : autos()) autosValid=autosValid && entry.valid;
    check(autosValid,"every kept autosave validates like a manual checkpoint");
    bool labelledStillThere=false;
    for(const auto &entry : shell.listCheckpoints())
        if(entry.manifestPath==evolved.manifestPath) labelledStillThere=true;
    check(labelledStillThere,
          "rotation removes only autosaves: the labelled checkpoint survives");
    // Every autosave's dump is gone with it, so the store does not grow dumps
    // that nothing names.
    check(QDir(store).entryList(QStringList{"*.dmp"},QDir::Files).size()==
              shell.listCheckpoints().size(),
          "each dump in the store belongs to exactly one manifest");
    const auto high=shell.autosave.revision;
    const auto firstEngine=shell.checkpointEngineId;
    const auto cube=QFileInfo("fe/cube.fe").absoluteFilePath();
    auto verifyNextModel=[&](const QString &name) {
        const auto prior=shell.lastCheckpointManifest;
        note(name+" initial revision "+QString::number(engine().stateRevision)+
             " baseline "+QString::number(shell.autosave.revision));
        QTest::qWait(1300);
        check(shell.lastCheckpointManifest==prior,name+" idle boundary writes nothing");
        check(shell.runAction("evolve.go",{{"count","1"}},"Checkpoints gate") && ready() &&
              engine().stateRevision<high,name+" advances below the previous save mark");
        QTest::qWait(1400);
        const bool finished=settled();
        const auto saved=Shell::readCheckpoint(shell.lastCheckpointManifest);
        check(finished && saved.valid && saved.automatic && saved.manifestPath!=prior &&
              saved.generation==engine().stateGeneration &&
              saved.document.value("engine_id")==shell.checkpointEngineId,
              name+" saves at the configured interval");
        QTest::qWait(1300);
        check(shell.lastCheckpointManifest==saved.manifestPath,name+" dump causes no feedback");
    };
    check(shell.openModel(cube) && ready(),"reload after a high autosave revision");
    verifyNextModel("reload");
    automatic->setChecked(false);

    // FIX-644: slow and failing saves are spaced out, and a dump that is
    // still running is not given up.
    check(Shell::autosaveWait(120,900,0)==120000 && Shell::autosaveWait(120,2000,0)==120000,
          "a save of up to six seconds keeps the two-minute interval");
    check(Shell::autosaveWait(120,10000,0)==200000 && Shell::autosaveWait(120,800000,0)==3600000,
          "a slower save waits twenty times as long as it took, an hour at most");
    check(Shell::autosaveWait(120,0,1)==240000 && Shell::autosaveWait(120,0,50)==3600000 &&
          Shell::autosaveWait(86400,0,3)==86400000,"failures lengthen the wait, never shorten it");
    {
        QString why;
        const auto prior=shell.lastCheckpointManifest;
        // Once the engine has the command, the time allowed is below zero:
        // it has always run out, also when the command finishes.
        int expired=0;
        const auto limit=shell.engineIdleLimit;
        const auto started=engine().executionStarted;
        engine().executionStarted=[&] {
            if(started) started();
            if(shell.checkpointPending || shell.restorePending) { shell.engineIdleLimit=-1000; ++expired; }
        };
        const bool began=shell.beginCheckpoint("Past the deadline",false,&why);
        const bool finished=settled();
        check(began && finished && expired==1 && shell.lastCheckpointManifest!=prior &&
              Shell::readCheckpoint(shell.lastCheckpointManifest).valid,
              "a dump that outlasts the deadline still becomes a checkpoint: "+why+shell.checkpointNote);
        shell.engineIdleLimit=limit;
        const bool restoring=shell.beginRestore(shell.lastCheckpointManifest,&why);
        const bool restored=settled();
        check(restoring && restored && expired>=2 && shell.restoreReport.loaded &&
              shell.restoreReport.withinFidelity,
              "a load that outlasts the deadline still completes the restore: "+why+shell.restoreReport.note);
        engine().executionStarted=started;
        shell.engineIdleLimit=limit;
    }

    // ---- 7. the checkpoint is a real datafile to the plain CLI ------------
    const auto cli=QFileInfo(engine().executablePath()).dir().filePath("evolver.exe");
    check(QFileInfo(cli).isFile(),"the plain CLI executable is available: "+cli);
    if(QFileInfo(cli).isFile()) {
        const auto replayDir=QDir(QDir(directory).absolutePath()).filePath("cli-restore");
        QDir().mkpath(replayDir);
        QFile tail(QDir(replayDir).filePath("tail.cmd"));
        tail.open(QIODevice::WriteOnly|QIODevice::Text);
        tail.write("printf \"CHECKPOINT %.17g\\n\", total_energy\n");
        tail.close();
        QProcess replay;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",
            QDir::toNativeSeparators(QDir(engine().workingDirectory()).filePath("fe"))+";"+
            QDir::toNativeSeparators(QDir(engine().workingDirectory()).filePath("doc")));
        replay.setProcessEnvironment(environment);
        replay.setWorkingDirectory(replayDir);
        replay.setProgram(cli);
        replay.setArguments({"-p1","-f",QDir(replayDir).filePath("tail.cmd"),
                             evolved.dumpPath});
        replay.start();
        replay.closeWriteChannel();
        const bool finished=replay.waitForFinished(180000);
        const auto out=QString::fromLocal8Bit(replay.readAllStandardOutput());
        QFile out_(QDir(replayDir).filePath("cli.txt"));
        out_.open(QIODevice::WriteOnly|QIODevice::Text);
        out_.write(out.toUtf8());
        out_.close();
        note("CLI exit code "+QString::number(replay.exitCode())+", stderr "+
             QString::fromLocal8Bit(replay.readAllStandardError()).trimmed());
        check(finished,"the CLI process finished");
        static const QRegularExpression printed("CHECKPOINT (-?\\d\\S*)");
        const auto match=printed.match(out);
        check(match.hasMatch(),"the plain CLI loaded the checkpoint's dump and printed its energy");
        if(match.hasMatch()) {
            note("CLI energy from the checkpoint "+match.captured(1));
            const double gui=evolved.energy.toDouble(),other=match.captured(1).toDouble();
            const double difference=gui!=0?qAbs(gui-other)/qAbs(gui):qAbs(other);
            note("CLI vs checkpoint relative difference "+QString::number(difference,'g',3));
            check(difference<=1e-12,
                  "the plain CLI reproduces the checkpointed energy within 1e-12 relative");
        }
    }

    // ---- 8. crash restart and recovery choices -----------------------------
    check(shell.beginCheckpoint("before the crash",false,&problem) && settled(),
          "a checkpoint is taken before the engine is killed");
    auto beforeCrash=Shell::readCheckpoint(QString());
    for(const auto &entry : shell.listCheckpoints())
        if(entry.label=="before the crash") beforeCrash=entry;
    check(beforeCrash.valid,"that checkpoint validates");
    // Keep another real owner live through the interruption, with a newer
    // checkpoint of the same model. Its shutdown must touch only its record.
    auto peer=std::make_unique<Shell>();
    peer->checkpointRoot=store;
    peer->move(-4000,-4000);
    peer->show();
    auto other=new Engine(peer.get());
    peer->attachEngine(other);
    peer->noteModelLoaded(cube,-1,true);
    other->launch(engine().executablePath(),cube,QDir::currentPath());
    check(wait([&] { return other->ready && other->haveState && peer->recoveryScanned; }) &&
          !peer->recoveryPending,"another live owner receives no crash prompt");
    check(peer->beginCheckpoint("another window",false,&problem) &&
          wait([&] { return !peer->checkpointPending; }) &&
          Shell::readCheckpoint(peer->lastCheckpointManifest).valid,
          "second window checkpoints into the same store");
    const auto peerFile=QDir(store).filePath("recovery-"+peer->sessionId+".json");
    check(QFileInfo::exists(peerFile),"second window owns its own record");
    check(shell.runAction("evolve.go",{{"count","5"}},"Checkpoints gate") && ready(),
          "the surface moves on from it");
    check(energy()!=beforeCrash.energy,"the live surface is no longer the checkpointed one");

#ifdef Q_OS_WIN
    HANDLE child=OpenProcess(PROCESS_TERMINATE,FALSE,
                             static_cast<DWORD>(engine().childProcessId()));
    const bool killed=child && TerminateProcess(child,77);
    if(child) CloseHandle(child);
    check(killed,"the real engine process is forcibly terminated");
#else
    check(false,"native Windows engine crash required");
#endif
    check(wait([&] { return shell.engine->failed || shell.engine->finished; }) &&
          shell.isVisible(),"the crash is seen and the window stays usable");
    check(wait([&] { return shell.recoveryPending; }),
          "the crash offers recovery choices rather than restoring by itself");
    check(shell.recoveryNote.contains("Nothing has been restored"),
          "the offer says plainly that nothing has been restored");
    check(shell.recoveryNote.contains("does not undo anything this session wrote"),
          "and that restarting does not undo what the session wrote");
    check(shell.recoveryRecord.value("newest_valid_checkpoint")==beforeCrash.manifestPath &&
          shell.recoveryNote.contains(beforeCrash.label) &&
          shell.recoveryNote.contains(beforeCrash.createdUtc),
          "crash choice identifies its own checkpoint despite another window's newer save");
    peer->close();
    check(wait([&] { return !peer->isVisible(); }),"peer completes an ordinary clean exit");
    peer.reset();
    check(!QFileInfo::exists(peerFile),"clean close retires only the peer record");
    auto recoveryBox=shell.checkpointDock->findChild<QWidget *>("checkpointRecovery");
    check(recoveryBox && recoveryBox->isVisible(),
          "the recovery choices are visible in the panel");
    const auto recoveryFile=QDir(store).filePath("recovery-"+shell.sessionId+".json");
    {
        QFile file(recoveryFile);
        check(file.open(QIODevice::ReadOnly),"the recovery record is on disk");
        const auto record=QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        check(record.value("clean_exit").toBool()==false,
              "the crashed session's record is still marked unclean");
        check(record.value("newest_valid_checkpoint").toString()==
                  beforeCrash.manifestPath,
              "the record names the newest valid checkpoint of that session");
    }

    auto recover=shell.checkpointDock->findChild<QPushButton *>("checkpointRecoverRestore");
    check(recover!=nullptr,"the recovery choice to restore is present");
    if(recover) recover->click();
    check(wait([&] { return shell.engine && !shell.engine->failed &&
                            shell.engine->ready; }),
          "a fresh isolated engine reaches a ready boundary after the crash");
    check(settled(),"the crash-recovery restore finishes at that engine's boundary");
    check(shell.restoreReport.loaded && shell.restoreReport.countsMatch &&
          shell.restoreReport.withinFidelity,
          "the pre-crash checkpoint restores into the new engine within fidelity");
    note("post-crash restore relative difference "+shell.restoreReport.relative);
    check(energy()==shell.restoreReport.energyAfter,
          "the recovered session's published energy is the reported one");
    check(firstEngine!=shell.checkpointEngineId,"replacement engine has a fresh identity");
    automatic->setChecked(true);
    verifyNextModel("recovered model");
    const auto restarted=shell.checkpointEngineId;
    shell.relaunchRequested(engine().options,cube);
    check(ready() && shell.checkpointEngineId!=restarted &&
          engine().stateGeneration==evolved.generation,
          "a new engine reuses the original generation with autosave enabled");
    verifyNextModel("replacement engine");
    automatic->setChecked(false);

    check(shell.dispatch("print 98760","Checkpoints gate") &&
          wait([&] { return shell.engine->ready &&
                            shell.engine->stdoutBytes.contains("98760"); }),
          "the recovered session takes ordinary commands again");

    // ---- 9. the recovery record's own lifecycle ---------------------------
    // A record left unclean by some other session is recognised; a clean one
    // is not offered as a crash.
    shell.recoveryPending=false;
    {
        QJsonObject record;
        record.insert("kind","evolver-gui-recovery");
        record.insert("recovery_version",1);
        record.insert("session","a-previous-session");
        record.insert("updated_utc",QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
        record.insert("clean_exit",false);
        record.insert("model_path",shell.loadedModelPath);
        record.insert("origin_model",shell.loadedModelPath);
        record.insert("newest_valid_checkpoint",beforeCrash.manifestPath);
        QFile file(QDir(store).filePath("recovery.json"));
        file.open(QIODevice::WriteOnly|QIODevice::Truncate);
        file.write(QJsonDocument(record).toJson());
        file.close();
    }
    shell.recoveryScanned=false;
    shell.scanForRecovery();
    check(shell.recoveryPending,
          "an unclean record from another session is recognised on a scan");
    check(shell.recoveryNote.contains("did not close normally"),
          "and it is described as a session that did not finish");
    check(shell.recoveryRecord.value("newest_valid_checkpoint").toString().isEmpty(),
          "legacy recovery cannot suggest another session's checkpoint");
    shell.resolveRecovery();
    shell.writeRecoveryRecord(true);
    shell.recoveryScanned=false;
    shell.scanForRecovery();
    check(!shell.recoveryPending,
          "a record marked clean is not offered as a crash on the next scan");

    QStringList stale;
    for(int i=0;i<2;++i) {
        auto record=shell.currentRecovery();
        const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
        record.insert("session",id);
        stale<<QDir(store).filePath("recovery-"+id+".json");
        QFile file(stale.last());
        check(file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(record).toJson())>0,
              "interrupted owner record staged");
    }
    shell.recoveryScanned=false;
    shell.scanForRecovery();
    check(shell.recoveryPending && shell.recoveryRecord.value("newest_valid_checkpoint")
          .toString().isEmpty(),"missing owner dump gives only manual choices");
    shell.writeRecoveryRecord(false);
    check(QFileInfo::exists(stale.first()) && QFileInfo::exists(stale.last()),
          "another interruption would preserve both unresolved records");
    shell.resolveRecovery();
    check(shell.recoveryPending,"the other interrupted session is offered next");
    shell.resolveRecovery();
    check(!shell.recoveryPending && !QFileInfo::exists(stale.first()) &&
          !QFileInfo::exists(stale.last()),"dismissed recoveries do not return");

    log << "engine generation " << shell.engine->stateGeneration << " revision "
        << shell.engine->stateRevision << '\n';
    log << "RESULT " << (passed?"PASS":"FAIL") << '\n';
    return passed?0:1;
}

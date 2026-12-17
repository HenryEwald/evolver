// D-238 Task 30: see programrunner.h. Moved from gui/programs.cpp; the
// comments that explain a guard or a measurement are kept with it.
#include "ide/programrunner.h"
#include "../commandhistory.h"
#include "actions.h"
#include "authoring/editordocument.h"
#include "authoring/programsource.h"
#include "authoring/expression.h"
#include "shell.h"

#include <QDir>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QTimer>
#include <functional>

using namespace Authoring;

namespace {
// V13: the text line to show for a diagnostic in a block.  The engine's line
// is kept when it falls on the block's own lines; otherwise (a node's line can
// be the line the parser had read ahead to, measured for 2073) the block's
// first line.
int lineInBlock(const ProgramEmission &emission,const AuthorId &block,int line)
{
    int first=0,last=0;
    for(const auto &span: emission.spans) {
        if(span.authorId!=block || span.role=="separator" || span.role=="comment") continue;
        if(!first || span.line<first) first=span.line;
        if(span.line>last) last=span.line;
    }
    if(!first) return line;
    return line>=first && line<=last?line:first;
}

bool writeBytes(const QString &path,const QByteArray &bytes,QString *why)
{
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) {
        if(why) *why="could not write "+QDir::toNativeSeparators(path)+": "+file.errorString();
        return false;
    }
    return true;
}
}

// The engine's published names (ProgramPanel::engineSymbols without the
// Author model's, which the Editor does not have).
QVector<EngineSymbol> ProgramRunner::engineSymbols() const
{
    QVector<EngineSymbol> list;
    if(!shell || !shell->engine) return list;
    for(const auto &value: shell->engine->stateValues.value("symbols").toArray()) {
        const auto o=value.toObject();
        EngineSymbol symbol;
        symbol.name=o.value("name").toString();
        symbol.kind=o.value("kind").toString();
        // Counts are decimal strings on the wire (protocol v1 add_count).
        const auto count=o.value("arg_count");
        symbol.argumentCount=!o.contains("arg_count")?-1:count.isString()?count.toString().toInt():count.toInt();
        for(const auto &a: o.value("arguments").toArray()) {
            symbol.argumentNames<<a.toObject().value("name").toString();
            symbol.argumentTypes<<a.toObject().value("type").toString();
        }
        if(!symbol.name.isEmpty()) list.append(symbol);
    }
    for(const auto &value: shell->engine->stateValues.value("quantities").toArray()) {
        const auto o=value.toObject();
        EngineSymbol quantity; quantity.name=o.value("name").toString(); quantity.kind="quantity";
        if(!quantity.name.isEmpty()) list.append(quantity);
        for(const auto &m: o.value("methods").toArray()) {
            EngineSymbol instance; instance.name=m.toObject().value("name").toString(); instance.kind="method_instance";
            if(!instance.name.isEmpty()) list.append(instance);
        }
    }
    return list;
}

bool ProgramRunner::run(const ProgramDocument &program,QString *why,CheckModel check)
{
    if(!shell || !shell->engine) { if(why) *why="there is no simulation"; return false; }
    if(runPending() || awaitingCheckpoint) { if(why) *why="the program is already running"; return false; }
    QString problem;
    if(!editor.load(program.serialize(),&problem)) { if(why) *why=problem; return false; }
    // The model's names come from the published state: its parameters and
    // representation, as the loaded model has them.
    QStringList parameters;
    for(const auto &p: shell->engine->stateValues.value("parameters").toArray()) parameters<<p.toObject().value("name").toString();
    editor.modelParameters=parameters;
    editor.engineSymbols=engineSymbols();
    editor.modelRepresentation=shell->engine->stateValues.value("representation").toString();
    if(ProgramDocument::hasErrors(editor.program().validate(editor.modelParameters,editor.engineSymbols,
                                                          editor.modelRepresentation))) {
        if(why) *why="the program has errors";
        return false;
    }
    if(!shell->engine->ready || shell->engine->busy() || !shell->engine->inputContext().isEmpty()) {
        if(why) *why="the simulation is busy or waiting for input";
        return false;
    }
    if(checkpointFirst) {
        if(!shell->beginCheckpoint("Before program run",false,&problem)) {
            if(why) *why="the pre-run checkpoint was refused: "+problem;
            return false;
        }
        awaitingCheckpoint=true;
        pendingRunCheckpoint=shell->pendingCheckpoint.manifestPath;
        pendingRunSession=shell->engineSession;
        status="Writing a checkpoint of the live surface; the program runs when it is validated.";
        return true;
    }
    return dispatchRun(why);
}

bool ProgramRunner::dispatchRun(QString *why)
{
    if(!runDirectory) runDirectory=std::make_unique<QTemporaryDir>();
    if(!runDirectory->isValid()) { if(why) *why="could not create a private directory"; return false; }
    runEmission=editor.emission();
    runPath=QDir(runDirectory->path()).filePath(QString("program-%1.cmd").arg(runs.size()+1));
    if(!writeBytes(runPath,runEmission.source,why)) return false;
    mapped.erase(std::remove_if(mapped.begin(),mapped.end(),[](const MappedDiagnostic &m) {
        return m.origin=="run"; }),mapped.end());
    runStdoutStart=shell->engine->stdoutBytes.size();
    if(!shell->runAction("session.read",{{"path",runPath}},"Program: Run")) {
        runStdoutStart=-1;
        if(why) *why="the simulation did not accept the read command (busy, or no model)";
        return false;
    }
    runs.append({shell->lastAppliedRow,runEmission.source,QString(),pendingRunCheckpoint,
                 shell->engine->stateGeneration});
    auto &row=shell->historyRecords[runs.last().record];
    row.dependency=CommandHistory::Dependency::Program;
    row.dependencyPath=runPath;
    row.source=runs.last().bytes;
    row.sha256=QCryptographicHash::hash(row.source,QCryptographicHash::Sha256).toHex();
    pendingRunCheckpoint.clear();
    status="Running the whole program in the simulation: read \""+runPath+"\".";
    return true;
}

void ProgramRunner::engineDiagnostic(const Engine::Diagnostic &diagnostic)
{
    if(runPath.isEmpty() || diagnostic.severity!="error") return;
    auto samePath=[](const QString &a,const QString &b) {
        return QFileInfo(a).absoluteFilePath().compare(QFileInfo(b).absoluteFilePath(),Qt::CaseInsensitive)==0 ||
               QDir::cleanPath(a).compare(QDir::cleanPath(b),Qt::CaseInsensitive)==0;
    };
    QString detailFile; int detail=0;
    const bool haveDetail=ProgramDocument::sourceDetail(diagnostic.text,&detailFile,&detail) &&
                          samePath(detailFile,runPath);
    const bool named=!diagnostic.sourceFile.isEmpty() && samePath(diagnostic.sourceFile,runPath);
    if(!named) {
        // The parser reports a syntax error in two parts: 2408 "syntax error"
        // while the command file is open, then the rule's own explanation
        // after the file has been closed (measured: "stdin line 5").  In the
        // same execution it is the same error and stays with its block.
        if(!mapped.isEmpty() && mapped.last().origin=="run" && mapped.last().code=="2408" &&
                runExecution==diagnostic.execution) {
            MappedDiagnostic m=mapped.last();
            m.code=diagnostic.code; m.text=diagnostic.text; m.file=diagnostic.sourceFile; m.line=diagnostic.line;
            m.location.explanation=QString("continues the syntax error 2408 at line %1 of the program; the engine "
                                           "had already closed the program file").arg(mapped.last().line);
            mapped.append(m);
            return;
        }
        // V13: a typed command that runs code the last Run defined fails
        // inside the program's text.
        if(!haveDetail || runPending()) return;
        MappedDiagnostic m;
        m.origin="call"; m.code=diagnostic.code; m.text=diagnostic.text; m.file=diagnostic.sourceFile;
        m.line=diagnostic.line; m.textLine=detail;
        m.location=editor.program().locate(runEmission,detail,detail);
        if(!m.location.statement.isEmpty()) m.textLine=lineInBlock(runEmission,m.location.statement,detail);
        mapped.append(m);
        status=QString("A typed command failed in program code: block %1 (line %2): %3")
                   .arg(m.location.label).arg(detail).arg(m.text.trimmed().section('\n',0,0));
        return;
    }
    runExecution=diagnostic.execution;
    MappedDiagnostic m;
    m.origin="run"; m.code=diagnostic.code; m.text=diagnostic.text; m.file=diagnostic.sourceFile;
    m.line=diagnostic.line;
    if(!haveDetail) detail=0;
    m.textLine=detail>0?detail:m.line;
    m.location=editor.program().locate(runEmission,diagnostic.line,detail);
    if(!m.location.statement.isEmpty()) m.textLine=lineInBlock(runEmission,m.location.statement,m.textLine);
    mapped.append(m);
    // V13: 2073 is the engine's interrupt error; during a Run it is the Stop.
    if(diagnostic.code=="2073")
        status=QString("Stopped: the engine ended the program in block %1 (line %2); the rest of the "
                       "program did not run.").arg(m.location.label).arg(m.textLine);
    else
        status=QString("The simulation stopped the program at block %1 (line %2): %3")
                   .arg(m.location.label).arg(m.textLine).arg(m.text.trimmed().section('\n',0,0));
}

bool ProgramRunner::stop(QString *why)
{
    if(!shell || !shell->engine) { if(why) *why="there is no simulation"; return false; }
    if(awaitingCheckpoint) {
        // The program has not been sent yet: it simply is not sent.
        awaitingCheckpoint=false; pendingRunCheckpoint.clear(); pendingRunSession=0;
        status="Run cancelled before it started; the checkpoint being written is kept.";
        return true;
    }
    if(!runPending()) { if(why) *why="no program Run is executing"; return false; }
    shell->requestStop();
    status="Stop requested: the engine ends the program at its next iteration boundary.";
    return true;
}

void ProgramRunner::engineEnded(const QString &reason)
{
    if(awaitingCheckpoint) {
        // The queued dispatch in pump() sees the cleared state and sends nothing.
        awaitingCheckpoint=false; pendingRunCheckpoint.clear(); pendingRunSession=0;
        status="Not run: "+reason+" before the program was sent; the checkpoint is kept.";
        return;
    }
    if(!runPending()) return;
    runs.last().outcome="interrupted";
    runStdoutStart=-1;
    status="Run interrupted: "+reason+"; the rest of the program did not run.";
}

void ProgramRunner::commandFinished(const QString &outcome,const QString &boundary)
{
    if(!runPending() || !shell) return;
    auto &run=runs.last();
    // History has just recorded the outcome of the command that finished.
    if(run.record<0 || run.record>=shell->historyRecords.size() ||
       shell->historyRecords[run.record].outcome=="sent") return;
    const auto &record=shell->historyRecords.at(run.record);
    if(record.session!=shell->engine->session || record.execution!=shell->engine->executionId() ||
       record.outcome!=outcome || record.boundary!=boundary) return;
    run.outcome=record.outcome;
    if(!run.checkpoint.isEmpty() && Shell::readCheckpoint(run.checkpoint).valid) lastRunCheckpoint=run.checkpoint;
    // 21aa: a load block ran, so the simulation now holds another model.
    if(shell->engine && shell->engine->stateGeneration!=run.generation) noteRunLoad(run);
    int errors=0;
    for(const auto &m: mapped) errors+=m.origin=="run";
    if(outcome=="ok" && !errors)
        status="Run finished at "+boundary+": the simulation ran the whole program.";
    else if(outcome=="cancelled" && errors==0)
        status="Run stopped at "+boundary+".";
}

void ProgramRunner::noteRunLoad(const ProgramRun &run)
{
    // 21aa: a Run's load block replaced the model, so the model origin
    // follows as an Apply's does. The name is resolved as the engine's
    // path_open() does (src/utility.c); a name the shell cannot know makes
    // the origin a program load whose file is not resolved.
    const auto imported=importProgramText(run.bytes);
    QStringList described,resolved;
    bool unknown=false,moved=false;
    std::function<void(const QVector<Statement> &)> scan=[&](const QVector<Statement> &list) {
        for(const auto &s: list) {
            if(s.kind==Statement::Kind::File && s.verb=="chdir") moved=true;
            if(s.kind==Statement::Kind::Exec || s.kind==Statement::Kind::Opaque) unknown|=
                (s.expression+s.text).contains("load",Qt::CaseInsensitive);
            scan(s.init); scan(s.body); scan(s.elseBody);
        }
    };
    if(imported.valid) scan(imported.program.statements);
    const auto directory=shell->engine && !shell->engine->workingDirectory().isEmpty()?
                         shell->engine->workingDirectory():QDir::currentPath();
    auto resolve=[&](const QString &name)->QString {
        QStringList places{directory};
        const auto search=shell->engine && !shell->engine->searchPath().isEmpty()?
                          shell->engine->searchPath():qEnvironmentVariable("EVOLVERPATH");
        for(const auto &dir: search.split(';',Qt::SkipEmptyParts)) places<<dir;
        for(const auto &suffix: {QString(),QString(".fe")})
            for(int i=0;i<places.size();++i) {
                const QFileInfo info(QDir::isAbsolutePath(name)?name+suffix:QDir(places[i]).filePath(name+suffix));
                if(info.isFile()) return info.absoluteFilePath();
                if(QDir::isAbsolutePath(name)) break;
            }
        return QString();
    };
    if(imported.valid) for(const auto *s: imported.program.modelLoads()) {
        if(s->verb!="load") continue;
        described<<imported.program.statementSource(*s);
        const auto text=s->expression.trimmed();
        if(text.compare("datafilename",Qt::CaseInsensitive)==0 && !shell->loadedModelPath.isEmpty()) {
            resolved<<shell->loadedModelPath; continue;
        }
        const auto parsed=Expressions::parse(text);
        if(!parsed.expr || parsed.expr->kind!=Expressions::Kind::String) { unknown=true; continue; }
        const auto name=Expressions::decodeString(parsed.expr->text);
        const auto path=moved && !QDir::isAbsolutePath(name)?QString():resolve(name);
        if(path.isEmpty()) unknown=true; else resolved<<QFileInfo(path).absoluteFilePath();
    }
    resolved.removeDuplicates();
    if(!unknown && resolved.size()==1) {
        shell->noteModelLoaded(resolved.first(),run.record);
        status="The program loaded "+QDir::toNativeSeparators(resolved.first())+
               ": the simulation now holds "+shell->modelOriginText()+".";
    } else {
        shell->modelOrigin=Shell::ModelOrigin::Program;
        shell->loadedModelPath.clear();
        shell->modelLoadBytes.clear();
        shell->noteLiveDesign();
        shell->modelLoadRecord=run.record;
        shell->modelLoadDescription=described.isEmpty()?QString("a load in command text"):described.join("; ");
        status="The program loaded another model: the simulation now holds "+shell->modelOriginText()+".";
    }
    shell->renderAuthorBinding();
}

void ProgramRunner::pump()
{
    if(!awaitingCheckpoint || checkpointRunQueued || !shell || shell->checkpointPending) return;
    const auto manifest=pendingRunCheckpoint;
    const quint64 session=pendingRunSession;
    if(!shell->currentEngineSession(session)) {
        // FIX-079: a matching manifest alone does not make the engine the one
        // the Run was queued for.
        engineEnded("the engine was replaced");
        return;
    }
    if(!Shell::readCheckpoint(manifest).valid) {
        awaitingCheckpoint=false;
        pendingRunCheckpoint.clear();
        status="Not run: the pre-run checkpoint was not written ("+shell->checkpointNote+").";
        return;
    }
    // Sent from the event loop, not from inside the workflow update that
    // noticed the checkpoint. D-162: keep the waiting state across the
    // queued dispatch, and let Stop cancel it.
    checkpointRunQueued=true;
    QTimer::singleShot(0,shell,[this,manifest,session] {
        checkpointRunQueued=false;
        if(!awaitingCheckpoint||pendingRunCheckpoint!=manifest||pendingRunSession!=session)return;
        if(!shell->currentEngineSession(session)) { engineEnded("the engine was replaced"); return; }
        awaitingCheckpoint=false; pendingRunSession=0;
        QString why;
        if(!dispatchRun(&why)) { pendingRunCheckpoint.clear(); status="Not run: "+why; }
    });
}

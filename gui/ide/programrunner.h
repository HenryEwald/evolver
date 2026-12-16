#pragma once
// D-238 Task 30 (plan section 7.2): a whole-program Run without the Program
// dock. The logic of ProgramPanel::runProgram, dispatchRun, commandFinished,
// engineDiagnostic and pump, with its guards, moved here unchanged except
// the UI: the checkpoint-first box is `checkpointFirst`, the check-model
// choice is a parameter, and results are a `status` text and the mapped
// diagnostics, never a selected block. Design Solve runs through it; Shell
// owns one and forwards the same three engine events to it.
#include "authoring/programdocument.h"
#include "engine.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QTemporaryDir>
#include <memory>

class Shell;

class ProgramRunner {
public:
    explicit ProgramRunner(Shell *shell) : shell(shell) {}
    enum class CheckModel { Loaded };            // D-238 Task 33: the Author model is gone
    // Run `program` as one `read` of its exact text (D-074/75).
    bool run(const Authoring::ProgramDocument &program,QString *why,CheckModel check=CheckModel::Loaded);
    void commandFinished(const QString &outcome,const QString &boundary);
    void engineDiagnostic(const Engine::Diagnostic &diagnostic);
    void pump();
    // FIX-079 (I3): the engine that held the Run failed, finished or was
    // replaced. A Run sent to it ends here as "interrupted", once; a Run
    // still waiting for its pre-run checkpoint is never sent. A completed
    // checkpoint is kept.
    void engineEnded(const QString &reason);
    bool stop(QString *why=nullptr);
    bool running() const { return runPending() || awaitingCheckpoint; }

    QString status;
    bool checkpointFirst=false;
    Authoring::ProgramEditor editor;               // the program the last run held
    Authoring::ProgramEmission runEmission;
    QString runPath;
    struct MappedDiagnostic {
        QString origin;              // "run" or "call"
        QString code,text,file;
        int line=0, textLine=0;
        Authoring::ProgramLocation location;
    };
    QList<MappedDiagnostic> mapped;
    struct ProgramRun { int record=-1; QByteArray bytes; QString outcome,checkpoint; quint64 generation=0; };
    QList<ProgramRun> runs;
    bool runPending() const { return !runs.isEmpty() && runs.last().outcome.isEmpty() && runs.last().record>=0; }
    QString lastRunCheckpoint;

private:
    Shell *shell=nullptr;
    bool awaitingCheckpoint=false, checkpointRunQueued=false;
    QString pendingRunCheckpoint;
    quint64 pendingRunSession=0;                 // FIX-079: the session the queued Run belongs to
    qsizetype runStdoutStart=-1;
    quint64 runExecution=0;
    std::unique_ptr<QTemporaryDir> runDirectory;
    bool dispatchRun(QString *why);
    void noteRunLoad(const ProgramRun &run);
    QVector<Authoring::EngineSymbol> engineSymbols() const;
};

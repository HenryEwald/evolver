#include "validation.h"
#include "../engine.h"
#include "../testwritepolicy.h"

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>

namespace Authoring {

DisposableValidation::DisposableValidation(QObject *parent) : QObject(parent)
{
    timer.setInterval(20);
    connect(&timer,&QTimer::timeout,this,[this] { poll(); });
}

DisposableValidation::~DisposableValidation() = default;

void DisposableValidation::start(const ModelDocument &document,
                                 const QString &engineExecutable,
                                 const QString &workingDirectory)
{
    if(engine || finished) return;
    outcome.documentDiagnostics=document.validate();
    if(ModelDocument::hasErrors(outcome.documentDiagnostics)) {
        finish(false,"The candidate document has structural errors; the engine was not started");
        return;
    }
    emission=document.emitCanonical();
    launch(engineExecutable,workingDirectory);
}

void DisposableValidation::startDatafile(const QByteArray &source,
                                         const QString &engineExecutable,
                                         const QString &workingDirectory)
{
    if(engine || finished) return;
    emission.source=source;
    launch(engineExecutable,workingDirectory);
}

void DisposableValidation::launch(const QString &engineExecutable,
                                  const QString &workingDirectory)
{
    if(!QFileInfo(engineExecutable).isAbsolute() || !QFileInfo(engineExecutable).isFile()) {
        finish(false,"The disposable engine executable does not exist: "+engineExecutable);
        return;
    }
    if(!QFileInfo(workingDirectory).isDir()) {
        finish(false,"The validation working directory does not exist: "+workingDirectory);
        return;
    }
    temporary=std::make_unique<QTemporaryDir>();
    if(!temporary->isValid()) {
        finish(false,"Could not create the private validation directory");
        return;
    }
    outcome.candidatePath=QDir(temporary->path()).filePath("candidate.fe");
    QSaveFile file(outcome.candidatePath);
    if(!file.open(QIODevice::WriteOnly) || file.write(emission.source)!=emission.source.size() ||
            !file.commit()) {
        finish(false,QString("Could not write the temporary validation datafile. %1 Check available disk space and write access to your temporary folder.")
            .arg(file.errorString()));
        return;
    }

    engine=std::make_unique<Engine>(this);
    QStringList options={"-p1","-x"};
    if(!runCommands) options<<"--data-only";
    engine->options=TestWritePolicy::engineOptions(options);
    engine->diagnostic=[this](const Engine::Diagnostic &diagnostic) {
        outcome.engineDiagnostics.append({diagnostic.severity,diagnostic.code,diagnostic.text,
            diagnostic.sourceFile,diagnostic.line,authorAtLine(diagnostic.line)});
    };
    engine->exited=[this](int) { poll(); };
    engine->launch(QFileInfo(engineExecutable).absoluteFilePath(),outcome.candidatePath,
                   QFileInfo(workingDirectory).absoluteFilePath());
    timer.start();
}

AuthorId DisposableValidation::authorAtLine(int line) const
{
    AuthorId result;
    int preceding=-1;
    for(const auto &span: emission.spans)
        if((span.role=="declaration" || span.role=="geometry") &&
                span.line<=line && span.line>preceding) {
            result=span.authorId;
            preceding=span.line;
        }
    if(preceding>=0) return result;
    qsizetype smallest=-1;
    int nearest=-1;
    for(const auto &span: emission.spans)
        if((nearest<0 || qAbs(span.line-line)<nearest ||
                (qAbs(span.line-line)==nearest &&
                 (smallest<0 || span.byteEnd-span.byteBegin<smallest)))) {
            result=span.authorId;
            smallest=span.byteEnd-span.byteBegin;
            nearest=qAbs(span.line-line);
        }
    return result;
}

void DisposableValidation::poll()
{
    if(finished || !engine) return;
    ++ticks;
    if(!acceptedPending && engine->haveState && engine->ready &&
            engine->stateValues.value("model_present").toBool()) {
        outcome.state=engine->stateValues;
        outcome.stdoutBytes=engine->stdoutBytes;
        outcome.stderrBytes=engine->stderrBytes;
        acceptedPending=true;
        engine->stop();
    } else if(acceptedPending && engine->finished && !engine->failed) {
        outcome.stdoutBytes=engine->stdoutBytes;
        outcome.stderrBytes=engine->stderrBytes;
        finish(true);
    } else if(!acceptedPending && engine->haveState && engine->inputContext()=="file_name") {
        outcome.stdoutBytes=engine->stdoutBytes;
        outcome.stderrBytes=engine->stderrBytes;
        finish(false,"The validation engine returned to the file-name prompt without opening the candidate.");
    } else if(engine->failed || engine->finished) {
        outcome.stdoutBytes=engine->stdoutBytes;
        outcome.stderrBytes=engine->stderrBytes;
        const auto detail=engine->lastProtocolError.isEmpty()
            ? QString("The disposable engine exited before accepting the candidate")
            : engine->lastProtocolError;
        finish(false,detail);
    } else if(ticks>=3000) {
        outcome.stdoutBytes=engine->stdoutBytes;
        outcome.stderrBytes=engine->stderrBytes;
        const auto prompt=engine->inputContext();
        engine.reset();
        finish(false,prompt.isEmpty()?"Disposable engine validation timed out after 60 seconds":
            QString("Validation timed out after 60 seconds while waiting for input (%1). Check the datafile's read commands for interactive prompts.").arg(prompt));
    }
}

void DisposableValidation::finish(bool accepted, const QString &failure)
{
    if(finished) return;
    finished=true;
    timer.stop();
    outcome.accepted=accepted;
    outcome.failure=failure;
    if(completed) completed(outcome);
}

} // namespace Authoring

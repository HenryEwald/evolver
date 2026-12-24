#pragma once

#include "modeldocument.h"
#include <QJsonObject>
#include <QObject>
#include <QTemporaryDir>
#include <QTimer>
#include <functional>
#include <memory>

class Engine;

namespace Authoring {

struct EngineDiagnostic {
    QString severity;
    QString code;
    QString message;
    QString sourceFile;
    int line=0;
    AuthorId authorId;
};

struct ValidationResult {
    bool accepted=false;
    QString failure;
    QList<Diagnostic> documentDiagnostics;
    QList<EngineDiagnostic> engineDiagnostics;
    QJsonObject state;
    QByteArray stdoutBytes;
    QByteArray stderrBytes;
    QString candidatePath;
};

// A validation owns a fresh evolver-engine process and a private temporary
// datafile. It never submits candidate text to the active simulation.
// The engine reads the surface only (--data-only): no command of the read
// section runs, so a check writes no file beside the document (FIX-156).
class DisposableValidation : public QObject {
public:
    explicit DisposableValidation(QObject *parent=nullptr);
    ~DisposableValidation();

    void start(const ModelDocument &document, const QString &engineExecutable,
               const QString &workingDirectory);
    void startDatafile(const QByteArray &source, const QString &engineExecutable,
                       const QString &workingDirectory);
    bool isFinished() const { return finished; }
    const ValidationResult &result() const { return outcome; }
    std::function<void(const ValidationResult &)> completed;
    // Set before start. For the application's own practice copies only: a
    // tutorial answer can sit in the read section, and the copy is loaded in
    // the tutorial's private folder.
    bool runCommands=false;

private:
    void poll();
    void finish(bool accepted, const QString &failure={});
    AuthorId authorAtLine(int line) const;
    void launch(const QString &engineExecutable, const QString &workingDirectory);

    std::unique_ptr<QTemporaryDir> temporary;
    std::unique_ptr<Engine> engine;
    QTimer timer;
    Emission emission;
    ValidationResult outcome;
    bool finished=false;
    bool acceptedPending=false;
    int ticks=0;
};

} // namespace Authoring

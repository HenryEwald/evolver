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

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
    // With collectModel, the accepted model as the engine published it before
    // any command: one geometry snapshot and every element page. Empty when
    // the engine gave none; that never turns an acceptance into a refusal.
    struct Model {
        QByteArray geometry;
        QJsonObject manifest;
        QString encoding;
        QList<QJsonObject> pages;     // vertices, edges, facets, then bodies
        bool complete=false;          // the geometry and every page arrived
    } model;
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
    // Set before start: read the accepted model (D-312) before the engine is
    // stopped.
    bool collectModel=false;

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
    bool collectStep();               // false once there is nothing more to read
    bool collecting=false, pictureAsked=false, pageAsked=false;
    int collectIdle=0, pageType=0;
    quint64 pageOffset=0;
    int ticks=0;
};

} // namespace Authoring

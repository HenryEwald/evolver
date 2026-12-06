#pragma once
// D-259 (CAD import): reads a CAD file off the GUI thread. Meshes (STL, OBJ,
// PLY) are read, healed and converted to SI on a worker QThread; STEP and
// IGES run in the evolver-cadimport helper by QProcess (Task 12). Progress,
// cancel and a timeout; exactly one of finished or failed per start, and
// nothing after cancel.
#include "refcache.h"
#include <QObject>
#include <atomic>
#include <memory>
class QThread;
namespace Cad {
class ImportJob : public QObject {
    Q_OBJECT
public:
    struct Request { QString path; QString units; QString up; double accuracy = 0.05; bool heal = true; };
    explicit ImportJob(QObject *parent = nullptr);
    ~ImportJob() override;
    void start(const Request &);
    void cancel();
    bool running() const;
signals:
    void progress(int percent, QString stage);
    void finished(Cad::RefData);
    void failed(QString why);
private:
    QThread *worker = nullptr;
    std::shared_ptr<std::atomic_bool> stop;
    int generation = 0;
};
// The worker's body, callable without a thread (tests, the helper):
// read, heal, convert to SI and hash the source. `report` receives stages.
std::optional<RefData> importMesh(const ImportJob::Request &, const std::function<bool()> &cancelled,
                                  const std::function<void(int, const QString &)> &report, QString *error);
// SHA-256 of a file in hex, streamed; empty on a read error.
QString fileSha256(const QString &path, const std::function<bool()> &cancelled = {});
}

#pragma once
// D-259 (CAD import): reads a CAD file off the GUI thread. Meshes (STL, OBJ,
// PLY) are read, healed and converted to SI on a worker QThread; STEP and
// IGES run in the evolver-cadimport helper by QProcess (Task 12). Progress,
// cancel and a timeout; exactly one of finished or failed per start, and
// nothing after cancel.
#include "refcache.h"
#include "../jobstate.h"
#include <QList>
#include <QObject>
#include <atomic>
#include <memory>
class QThread;
namespace Cad {
class ImportJob : public QObject {
    Q_OBJECT
public:
    // recognise: split the mesh into faces after the SI conversion (recognise.h).
    struct Request { QString path; QString units; QString up; double accuracy = 0.05; bool heal = true; bool recognise = true; };
    explicit ImportJob(QObject *parent = nullptr);
    ~ImportJob() override;
    void start(const Request &);
    // Recognises the faces of an SI mesh on the worker; finished carries
    // the same data with faces (D-259 Task 7: the dialog's units step).
    void recogniseFaces(const RefData &);
    // D-259 Task 12: STEP or IGES through the evolver-cadimport helper
    // (program plus leading arguments, so tests can run a stub), killed on
    // cancel or after timeoutMs. finished carries the helper's SI data.
    void startHelper(const QString &program, const QStringList &prefix, const Request &, int timeoutMs = 120000);
    void cancel();
    bool running() const;
signals:
    void progress(int percent, QString stage);
    void finished(Cad::RefData);
    void failed(QString why);
private:
    using Body = std::function<std::optional<RefData>(const std::function<bool()> &, const std::function<void(int, const QString &)> &, QString *)>;
    void run(const Body &);
    void retire();
    QThread *worker = nullptr;
    // U3 step 2: cancelled workers still finishing. A new start does not wait
    // for them on the owner thread; at most MaxRetiring run at once, and the
    // destructor waits for all of them (each holds a pointer to this job).
    QList<QThread *> retiring;
    static constexpr int MaxRetiring = 2;
    std::shared_ptr<std::atomic_bool> stop;
    Jobs::Ticket ticket;   // E4: identity of the current start
};
// The worker's body, callable without a thread (tests, the helper):
// read, heal, convert to SI and hash the source. `report` receives stages.
std::optional<RefData> importMesh(const ImportJob::Request &, const std::function<bool()> &cancelled,
                                  const std::function<void(int, const QString &)> &report, QString *error);
// The helper's body, callable without a thread: runs program prefix --in
// path --out <temp>.evref --accuracy MM [--heal] and reads the cache.
std::optional<RefData> importWithHelper(const QString &program, const QStringList &prefix, const ImportJob::Request &, int timeoutMs,
                                        const std::function<bool()> &cancelled,
                                        const std::function<void(int, const QString &)> &report, QString *error);
// evolver-cadimport: EVOLVER_CADIMPORT when set, else beside the
// application; "" when there is none.
QString cadHelperPath();
// The message for a helper exit code (0 ok, 2 unreadable, 3 no solids or
// shells, 4 internal error) with the helper's last stderr line.
QString helperExitMessage(int code, const QString &stderrText);
// SHA-256 of a file in hex, streamed; empty on a read error.
QString fileSha256(const QString &path, const std::function<bool()> &cancelled = {});
}

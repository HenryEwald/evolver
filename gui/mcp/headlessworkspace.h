#pragma once
#include "workspace.h"
#include "policy.h"
#include "../engine.h"
#include <QFile>
namespace Mcp {
class HeadlessWorkspace:public Workspace {
public:
    explicit HeadlessWorkspace(QObject *parent=nullptr); // inert fake-launcher fixture
    HeadlessWorkspace(const QString &enginePath,const QString &directory,Policy &,QObject *parent=nullptr,int threads=1);
    ~HeadlessWorkspace() override;
    QString id() const override { return sessionId; }
    QString kind() const override { return "headless"; }
    bool busy() const override;
    qint64 revision() const override { return static_cast<qint64>(engine.stateRevision); }
    qint64 generation() const override { return static_cast<qint64>(engine.stateGeneration); }
    QString engineBuild() const override { return buildHash; }
    void submit(const QString &,const QString &,std::function<void(CommandOutcome)>) override;
    void queryState(std::function<void(QJsonObject,QString)>) override;
    void queryNumericalDetails(std::function<void(QJsonObject,QString)>) override;
    void queryElements(const QJsonObject &,std::function<void(QJsonObject,QString)>) override;
    void cancel() override;
    QJsonObject capabilities() const override;
    bool loadModel(const QString &,QString *) override;
    std::optional<Fluid::FluidDesign> design() const override { return document; }
    bool replaceDesign(const Fluid::FluidDesign &,const QString &,QString *) override;
    QString transcriptPath() const override { return transcript.fileName(); }
    QString error() const override { return failure; }
    bool ready() const;
    // No engine process is left. One that never started sends no exit (FIX-464).
    bool gone() const;
    void shutdown(std::function<void()> done);
    void expireShutdown() {
        if(closing && launched && !engine.hasExited()) engine.terminateOwnedProcess("Sweep shutdown budget");
    }
    qint64 processId() const { return engine.childProcessId(); }
    // For the unit suite: called in the constructor right after the launch.
    static std::function<void()> duringLaunch;
private:
    Engine engine{this}; Policy *policy=nullptr;
    QString sessionId,directory,pendingLoad,failure,operation,buildHash;
    quint64 queryRequest=0;   // E2: the request this workspace waits on
    QFile transcript;
    QTimer timer; QElapsedTimer elapsed,closingClock;
    std::optional<Fluid::FluidDesign> document;
    std::function<void(CommandOutcome)> commandDone;
    std::function<void(QJsonObject,QString)> queryDone;
    std::function<void()> closeDone;
    bool launched=false,closing=false,cancelPending=false,launching=false;
    std::shared_ptr<CommandCapture> capture;
    void tick();
    void finishCommand(const QString &outcome,const QString &error={});
};
}

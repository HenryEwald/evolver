#pragma once
#include "mcp/workspace.h"
#include "mcp/mcpserver.h"
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
class Shell;
namespace Mcp { class SessionManager; }
class ShellWorkspace:public Mcp::Workspace {
public:
    ShellWorkspace(Shell &,Mcp::SessionManager &,Mcp::McpServer &,const QString &client);
    ~ShellWorkspace() override;
    QString id() const override { return "gui"; }
    QString kind() const override { return "attached"; }
    bool busy() const override;
    qint64 revision() const override;
    qint64 generation() const override;
    QString engineBuild() const override;
    QString error() const override;
    QString busyReason() const override;
    std::optional<QJsonArray> commandHistory(int last) const override;
    void submit(const QString &,const QString &,std::function<void(Mcp::CommandOutcome)>) override;
    void queryState(std::function<void(QJsonObject,QString)>) override;
    void queryNumericalDetails(std::function<void(QJsonObject,QString)>) override;
    void queryElements(const QJsonObject &,std::function<void(QJsonObject,QString)>) override;
    void cancel() override;
    QJsonObject capabilities() const override;
    bool loadModel(const QString &,QString *) override;
    std::optional<Fluid::FluidDesign> design() const override;
    QString designPath() const override;
    bool replaceDesign(const Fluid::FluidDesign &,const QString &,QString *) override;
    QString transcriptPath() const override { return {}; }
    Mcp::ViewCapture captureView(const QString &,bool) override;
    void rememberCapturedView(const QJsonObject &) override;
    QString adoptHostApply() override;
    void awaitAvailable(Mcp::ToolContext,std::function<void(QString)>);
    // busy() without an open dialog: the engine itself cannot take a request.
    bool engineBusy() const;
    // The open command or modal dialog's title, or empty.
    QString openDialog() const;
private:
    QPointer<Shell> shell;
    QPointer<Mcp::SessionManager> sessions;
    QPointer<Mcp::McpServer> server;
    QString client,buildHash,loadError;
    qint64 failedGeneration=-1;
    qint64 completedRevision=-1;
    std::shared_ptr<bool> commandActive;
    QTimer watch;
    QElapsedTimer queryClock;
    quint64 queryRequest=0;   // E2: the element read this workspace waits on
    std::shared_ptr<CommandCapture> capture;
    bool running=false,querying=false,numericalQuery=false,registered=false,loading=false,cancelPending=false;
    std::function<void(Mcp::CommandOutcome)> commandDone;
    std::function<void(QJsonObject,QString)> queryDone;
    void finished(const QString &outcome,const QString &why={});
    void finishQuery(QJsonObject,const QString &);
};

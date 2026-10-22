#pragma once
#include "automationpreferences.h"
#include "agentlog.h"
#include <QObject>
#include <memory>
class Shell;
namespace Mcp { class SessionManager; class McpServer; class JobManager; }
class AutomationRuntime:public QObject {
public:
    AutomationRuntime(Shell &,const AutomationPreferences &);
    ~AutomationRuntime() override;
    bool start(QString *error);
    void revoke();
    bool listening() const;
    const AgentLog &log() const;
    void setPaused(bool);
    bool stopJob();
    bool answer(const QString &,const QJsonObject &);
    QString client() const;
    Mcp::SessionManager &sessions();
    Mcp::JobManager &jobs();
    Mcp::McpServer *server() const;
private:
    struct State; std::unique_ptr<State> state;
};

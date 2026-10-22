#pragma once
#include "automationpreferences.h"
#include <QObject>
#include <memory>
class Shell;
namespace Mcp { class SessionManager; class McpServer; }
class AutomationRuntime:public QObject {
public:
    AutomationRuntime(Shell &,const AutomationPreferences &);
    ~AutomationRuntime() override;
    bool start(QString *error);
    void revoke();
    bool listening() const;
    QString client() const;
    Mcp::SessionManager &sessions();
    Mcp::McpServer *server() const;
private:
    struct State; std::unique_ptr<State> state;
};

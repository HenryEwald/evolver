#pragma once
#include <QObject>
#include <functional>
#include <memory>
namespace Mcp { class ToolRegistry; class ResourceRegistry; class PromptRegistry; class McpServer; }
class AutomationHost:public QObject {
public:
    AutomationHost(Mcp::ToolRegistry &,Mcp::ResourceRegistry &,Mcp::PromptRegistry &,QObject *parent=nullptr);
    ~AutomationHost() override;
    bool start(bool enabled,const QString &document,std::function<bool(const QString &)> consent,QString *error,const QString &discoveryDirectory={});
    void stop();
    bool listening() const;
    QString client() const;
    qint64 relayPid() const;
    std::function<void(const QString &)> clientChanged;
    std::function<void(Mcp::McpServer &)> serverCreated;
private:
    struct State; std::unique_ptr<State> state;
    void accept();
};

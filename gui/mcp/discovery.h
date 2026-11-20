#pragma once
#include <QString>
#include <QVector>
namespace Mcp {
struct AgentDiscovery { QString pipe,token,catalog,document,path; qint64 pid=0,modified=0; };
QString agentDirectory();
QString agentToken();
bool agentProcessAlive(qint64 pid);
bool privateDiscoveryFile(const QString &path);
bool writeDiscovery(AgentDiscovery &,QString *error,const QString &directory={});
QVector<AgentDiscovery> discoverAgents(const QString &directory={});
class DiscoveryFile {
public:
    DiscoveryFile()=default;
    DiscoveryFile(const DiscoveryFile &)=delete;
    DiscoveryFile &operator=(const DiscoveryFile &)=delete;
    ~DiscoveryFile();
    bool publish(const QString &pipe,const QString &document,QString *error,const QString &directory={});
    void clear();
    AgentDiscovery record;
};
}

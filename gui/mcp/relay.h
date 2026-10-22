#pragma once
#include "stdiotransport.h"
#include "discovery.h"
#include <QLocalSocket>
namespace Mcp {
class Relay:public QObject {
public:
    bool attach(const AgentDiscovery &,const QString &client,QString *error);
    int run();
private:
    QLocalSocket socket; StdioTransport stdio; LineReader replies;
};
}

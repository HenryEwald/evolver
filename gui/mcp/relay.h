#pragma once
#include "stdiotransport.h"
#include "discovery.h"
#include <QLocalSocket>
namespace Mcp {
class Relay:public QObject {
public:
    bool attach(const AgentDiscovery &,const QString &client,QString *error);
    int run();
    // Set on the client's initialize as capabilities.experimental.evolver
    // when the client did not choose; empty leaves the window's default.
    QString profile; QStringList load;
    static QByteArray injectProfile(const QByteArray &line,const QString &profile,const QStringList &load);
private:
    QLocalSocket socket; StdioTransport stdio; LineReader replies;
};
}

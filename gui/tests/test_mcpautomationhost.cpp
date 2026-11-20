#include "unit.h"
#include "automationhost.h"
#include "mcp/discovery.h"
#include "mcp/toolregistry.h"
#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QTimer>
namespace {
QJsonObject receive(QLocalSocket &socket) {
    if(!socket.canReadLine()) { QEventLoop loop; QObject::connect(&socket,&QLocalSocket::readyRead,&loop,&QEventLoop::quit); QObject::connect(&socket,&QLocalSocket::disconnected,&loop,&QEventLoop::quit); QTimer::singleShot(2000,&loop,&QEventLoop::quit); loop.exec(); }
    return QJsonDocument::fromJson(socket.readLine()).object();
}
void close(QLocalSocket &socket) { socket.abort(); QCoreApplication::processEvents(); }
}
UNIT_SUITE(mcpAutomationHost)
{
    using namespace Mcp; QTemporaryDir temp; ToolRegistry tools; ResourceRegistry resources; PromptRegistry prompts; AutomationHost host(tools,resources,prompts); QString why;
    u.check(!host.listening() && !host.start(false,"doc",{},&why,temp.path()) && discoverAgents(temp.path()).isEmpty(),"no listener or discovery until automation explicitly enabled");
    int asked=0; QString client; qint64 relayPid=-1; host.clientChanged=[&](const QString &name) { client=name; };
    u.check(host.start(true,"doc",[&](const QString &name) { ++asked; relayPid=host.relayPid(); return name=="unit-client"; },&why,temp.path()),"explicitly enabled production local host starts");
    auto records=discoverAgents(temp.path()); u.check(records.size()==1,"host publishes live private discovery"); if(records.isEmpty()) return; const auto record=records[0];
    {
        QLocalSocket socket; socket.connectToServer(record.pipe); u.check(socket.waitForConnected(1000),"real user-only local pipe connects");
        socket.write(QJsonDocument(QJsonObject{{"evolver_attach",1},{"token",QString(64,'0')},{"client","unit-client"}}).toJson(QJsonDocument::Compact)+'\n');
        u.check(receive(socket)["accepted"]==false && asked==0 && client.isEmpty(),"bad token refused before consent or MCP dispatch"); close(socket);
    }
    {
        QLocalSocket socket; socket.connectToServer(record.pipe); socket.waitForConnected(1000);
        socket.write(QJsonDocument(QJsonObject{{"evolver_attach",1},{"token",record.token},{"client","denied-client"}}).toJson(QJsonDocument::Compact)+'\n');
        u.check(receive(socket)["accepted"]==false && asked==1 && client.isEmpty(),"host-owned consent can refuse a valid token"); close(socket);
#ifdef Q_OS_WIN
        u.check(relayPid==QCoreApplication::applicationPid(),"consent sees the actual native relay PID,not a client-provided claim");
#endif
    }
    QLocalSocket accepted; bool earlyAck=false;
    host.serverCreated=[&](McpServer &) { QCoreApplication::processEvents(); earlyAck=accepted.bytesAvailable()>0; };
    accepted.connectToServer(record.pipe); accepted.waitForConnected(1000);
    accepted.write(QJsonDocument(QJsonObject{{"evolver_attach",1},{"token",record.token},{"client","unit-client"}}).toJson(QJsonDocument::Compact)+'\n');
    u.check(receive(accepted)["accepted"]==true && asked==2 && client=="unit-client","valid token and explicit consent attach named client");
    u.check(!earlyAck,"relay acceptance waits for host client hooks before advertising readiness");
    accepted.write("{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"ping\"}\n"); const auto pong=receive(accepted);
    u.check(pong["id"]==7 && pong["result"].isObject(),"authenticated lines reach existing MCP server");
    host.stop(); QCoreApplication::processEvents(); u.check(!host.listening() && host.client().isEmpty() && client.isEmpty() && discoverAgents(temp.path()).isEmpty(),"revoke removes listener/token/client without changing another host");
    close(accepted);
}

#include "automationhost.h"
#include "mcp/discovery.h"
#include "mcp/jsonrpc.h"
#include "mcp/mcpserver.h"
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>
#include <QTimer>
#include <QUuid>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
namespace {
bool equalToken(const QString &a,const QString &b) { if(a.size()!=64 || b.size()!=64) return false; ushort difference=0; for(int i=0;i<64;++i) difference|=a[i].unicode()^b[i].unicode(); return difference==0; }
struct Peer:Mcp::Transport {
    QPointer<QLocalSocket> socket; Mcp::LineReader lines; QString client; bool seen=false,authenticated=false,ready=false; qint64 pendingBytes=0;
    std::unique_ptr<Mcp::McpServer> server;
    qint64 processId=-1;
    void send(const QByteArray &line) override { if(socket) { if(socket->bytesToWrite()>2*Mcp::LineReader::MaxLine) socket->abort(); else socket->write(line); } }
    void answer(bool accepted) { send(QJsonDocument(QJsonObject{{"evolver_attach",1},{"accepted",accepted}}).toJson(QJsonDocument::Compact)+'\n'); if(!accepted && socket) socket->disconnectFromServer(); }
};
}
struct AutomationHost::State {
    Mcp::ToolRegistry &tools; Mcp::ResourceRegistry &resources; Mcp::PromptRegistry &prompts;
    QLocalServer listener; Mcp::DiscoveryFile discovery; std::shared_ptr<Peer> peer;
    std::function<bool(const QString &)> consent;
    State(Mcp::ToolRegistry &t,Mcp::ResourceRegistry &r,Mcp::PromptRegistry &p):tools(t),resources(r),prompts(p) {}
};
AutomationHost::AutomationHost(Mcp::ToolRegistry &t,Mcp::ResourceRegistry &r,Mcp::PromptRegistry &p,QObject *parent):QObject(parent),state(new State(t,r,p))
{ connect(&state->listener,&QLocalServer::newConnection,this,[this] { accept(); }); }
AutomationHost::~AutomationHost() { stop(); }
bool AutomationHost::start(bool enabled,const QString &document,std::function<bool(const QString &)> consent,QString *error,const QString &discoveryDirectory) {
    stop(); error->clear(); if(!enabled) { *error="Automation disabled"; return false; } state->consent=std::move(consent);
    state->listener.setSocketOptions(QLocalServer::UserAccessOption);
    const auto pipe="evolver-agent-"+QUuid::createUuid().toString(QUuid::Id128);
    if(!state->listener.listen(pipe)) { *error=state->listener.errorString(); return false; }
    if(!state->discovery.publish(pipe,document,error,discoveryDirectory)) { state->listener.close(); return false; } return true;
}
void AutomationHost::stop() {
    state->listener.close(); state->discovery.clear(); auto peer=state->peer; state->peer.reset();
    if(peer && peer->socket) peer->socket->abort();
    if(peer && peer->authenticated && clientChanged) clientChanged({});
}
bool AutomationHost::listening() const { return state->listener.isListening(); }
QString AutomationHost::client() const { return state->peer && state->peer->authenticated?state->peer->client:QString(); }
qint64 AutomationHost::relayPid() const { return state->peer?state->peer->processId:-1; }
void AutomationHost::accept() {
    while(state->listener.hasPendingConnections()) {
        auto *socket=state->listener.nextPendingConnection();
        if(state->peer) { socket->disconnectFromServer(); socket->deleteLater(); continue; }
        auto peer=std::make_shared<Peer>(); peer->socket=socket; state->peer=peer; socket->setReadBufferSize(Mcp::LineReader::MaxLine+1); std::weak_ptr<Peer> weak=peer;
#ifdef Q_OS_WIN
        ULONG pid=0; if(GetNamedPipeClientProcessId(reinterpret_cast<HANDLE>(socket->socketDescriptor()),&pid)) peer->processId=pid;
#endif
        connect(socket,&QLocalSocket::disconnected,this,[this,weak,socket] {
            const auto p=weak.lock(); if(p && state->peer==p) { state->peer.reset(); if(p->authenticated && clientChanged) clientChanged({}); } socket->deleteLater();
        });
        QTimer::singleShot(5000,socket,[weak] { if(const auto p=weak.lock();p && !p->seen && p->socket) p->socket->abort(); });
        connect(socket,&QLocalSocket::readyRead,this,[this,weak] {
            const auto p=weak.lock(); if(!p || !p->socket) return; QPointer<AutomationHost> guard(this);
            while(p->socket && p->socket->bytesAvailable()) {
                const auto bytes=p->socket->read(8192); if(!p->ready && (p->pendingBytes+=bytes.size())>65536) { p->socket->abort(); return; } p->lines.append(bytes);
                if(p->seen && !p->ready) return; // consent and setup may run nested event loops
                for(;;) {
                    QByteArray line; QString error; if(!p->lines.next(&line,&error)) { if(!error.isEmpty()) p->socket->abort(); break; }
                    if(!p->seen) {
                        p->seen=true; QJsonParseError parse; const auto doc=QJsonDocument::fromJson(line,&parse); const auto o=doc.object(); p->client=o["client"].toString();
                        bool valid=doc.isObject() && parse.error==QJsonParseError::NoError && o["evolver_attach"]==1 && equalToken(o["token"].toString(),state->discovery.record.token) && !p->client.trimmed().isEmpty() && p->client.size()<=128;
                        for(const auto c:p->client) if(c.unicode()<32 || c.unicode()==127) valid=false;
                        if(!valid) { p->answer(false); return; }
                        const auto consent=state->consent; const bool approved=consent && consent(p->client);
                        if(!guard || !p->socket || state->peer!=p || p->socket->state()!=QLocalSocket::ConnectedState) return;
                        if(!approved) { p->answer(false); return; }
                        p->server=std::make_unique<Mcp::McpServer>(state->tools,state->resources,state->prompts,*p); p->authenticated=true;
                        if(serverCreated) serverCreated(*p->server);
                        if(!guard || state->peer!=p) return;
                        if(clientChanged) clientChanged(p->client);
                        if(!guard || state->peer!=p) return;
                        p->ready=true; p->answer(true);
                    } else if(p->ready && p->server) { p->server->receive(line); if(!guard || state->peer!=p) return; }
                }
            }
        });
    }
}

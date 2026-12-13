#include "relay.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
namespace Mcp {
bool Relay::attach(const AgentDiscovery &record,const QString &client,QString *error) {
    error->clear(); socket.setReadBufferSize(LineReader::MaxLine+1); socket.connectToServer(record.pipe);
    if(!socket.waitForConnected(1000)) { *error="Window pipe unavailable"; socket.abort(); return false; }
    const auto hello=QJsonDocument(QJsonObject{{"evolver_attach",1},{"token",record.token},{"client",client}}).toJson(QJsonDocument::Compact)+'\n';
    if(socket.write(hello)!=hello.size() || (socket.bytesToWrite()>0 && !socket.waitForBytesWritten(1000))) { *error="Attach handshake write failed"; socket.abort(); return false; }
    QElapsedTimer timer; timer.start();
    while(!socket.canReadLine() && timer.elapsed()<15000 && socket.bytesAvailable()<=65536) if(!socket.waitForReadyRead(qMax(1,int(15000-timer.elapsed())))) break;
    if(!socket.canReadLine() || socket.bytesAvailable()>65536) { *error="Window did not accept within 15 seconds"; socket.abort(); return false; }
    QJsonParseError parse; const auto response=QJsonDocument::fromJson(socket.readLine(),&parse).object();
    if(parse.error!=QJsonParseError::NoError || response["evolver_attach"]!=1 || response["accepted"]!=true) { *error="Window refused attached control"; socket.abort(); return false; }
    return true;
}
int Relay::run() {
    connect(&socket,&QLocalSocket::disconnected,this,[] {
        // The window ends the session when Automation stops or the engine is
        // replaced (Restart engine, or a new engine after an exit).
        std::fputs("The window closed the attached session: Automation stopped or the engine was replaced. Attach again to continue.\n",stderr);
        QCoreApplication::exit(2);
    });
    connect(&socket,&QLocalSocket::readyRead,this,[this] {
        replies.append(socket.readAll());
        for(;;) { QByteArray line; QString error; if(replies.next(&line,&error)) stdio.send(line+'\n'); else { if(!error.isEmpty()) { socket.abort(); QCoreApplication::exit(2); } break; } }
    });
    stdio.start([this](const QByteArray &line) {
        if(socket.bytesToWrite()>2*LineReader::MaxLine) { socket.abort(); QCoreApplication::exit(2); }
        else socket.write(injectProfile(line,profile,load)+'\n');
    });
    return QCoreApplication::exec();
}
QByteArray Relay::injectProfile(const QByteArray &line,const QString &profile,const QStringList &load)
{
    if((profile.isEmpty() && load.isEmpty()) || !line.contains("\"initialize\"")) return line;
    QJsonParseError parse; auto message=QJsonDocument::fromJson(line,&parse).object();
    if(parse.error!=QJsonParseError::NoError || message.value("method")!="initialize") return line;
    auto params=message.value("params").toObject(); auto caps=params.value("capabilities").toObject();
    auto experimental=caps.value("experimental").toObject(); auto evolver=experimental.value("evolver").toObject();
    if(!profile.isEmpty() && !evolver.contains("profile")) evolver["profile"]=profile;
    if(!load.isEmpty() && !evolver.contains("load")) evolver["load"]=QJsonArray::fromStringList(load);
    experimental["evolver"]=evolver; caps["experimental"]=experimental; params["capabilities"]=caps; message["params"]=params;
    return QJsonDocument(message).toJson(QJsonDocument::Compact);
}
}

#pragma once
#include "toolregistry.h"
#include <QObject>
#include <QMap>
#include <QElapsedTimer>
#include <memory>
namespace Mcp {
class Transport { public: virtual ~Transport()=default; virtual void send(const QByteArray &line)=0; };
class McpServer:public QObject {
    Q_OBJECT
public:
    McpServer(ToolRegistry &,ResourceRegistry &,PromptRegistry &,Transport &,QObject *parent=nullptr);
    void receive(const QByteArray &line);
    void log(const QString &level,const QString &logger,const QJsonValue &data);
    QString negotiatedVersion() const { return version; }
    QString clientName() const { return client; }
signals:
    void initialized(const QString &clientName,const QString &clientVersion);
    void callStarted(const QString &tool,const QJsonObject &args);
    void callFinished(const QString &tool,bool isError,qint64 milliseconds);
private:
    struct Call { bool cancelled=false,finished=false; QElapsedTimer timer; };
    ToolRegistry &tools; ResourceRegistry &resources; PromptRegistry &prompts; Transport &transport;
    QString version="2025-11-25",client;
    int logLevel=1;
    QMap<QString,std::shared_ptr<Call>> calls;
};
}

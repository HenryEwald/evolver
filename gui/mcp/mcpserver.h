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
    void notify(const QString &method,const QJsonObject &params);
    QString negotiatedVersion() const { return version; }
    QString clientName() const { return client; }
    // Tool context profile. "full" lists every enabled tool; "lean" lists the
    // core toolset plus preloadToolsets and loads others through tool_describe.
    // A client may choose with capabilities.experimental.evolver.profile and
    // .load at initialize; the relay sets these from its own options.
    QString defaultProfile="full";
    QStringList preloadToolsets;
    QString profile() const { return activeProfile; }
    bool listed(const ToolSpec &) const;
    // GUI hosts may defer admission without blocking the event loop.
    std::function<void(const QString &,const QJsonObject &,ToolContext,std::function<void(QString)>)> beforeTool;
    std::function<void(const QString &,const QJsonObject &,ToolContext,ToolReply,std::function<void()>)> authorizeTool;
    void askQuestion(const QString &,const QJsonObject &,const QString &,ToolContext,ToolContext::QuestionReply);
    bool answerQuestion(const QString &,const QJsonObject &);
    QJsonArray pendingQuestions() const;
signals:
    void initialized(const QString &clientName,const QString &clientVersion);
    void callStarted(const QString &tool,const QJsonObject &args);
    void callObserved(const QString &tool,const QJsonObject &args,const QString &outcome,qint64 milliseconds);
    void callFinished(const QString &tool,bool isError,qint64 milliseconds);
    void questionPending(const QString &id,const QString &message,const QJsonObject &schema);
    void questionAnswered(const QString &id,const QJsonObject &answer);
private:
    struct Call { bool cancelled=false,finished=false; QElapsedTimer timer; };
    ToolRegistry &tools; ResourceRegistry &resources; PromptRegistry &prompts; Transport &transport;
    QString version="2025-11-25",client;
    int logLevel=1;
    QMap<QString,std::shared_ptr<Call>> calls;
    struct Question { QString message; QJsonObject schema,answer; ToolContext::QuestionReply done; bool fallback=false; };
    QMap<QString,Question> questions;
    bool formElicitation=false;
    QString activeProfile="full";
    QSet<QString> loadedSets,loadedTools;
    QStringList loadTools(const QStringList &names);
};
}

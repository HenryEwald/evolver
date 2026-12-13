#include "aihelp.h"
#include "assist.h"

#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QUrl>

AiHelp::AiHelp(QObject *parent) : QObject(parent), network(new QNetworkAccessManager(this)) {}

QString AiHelp::apiKey()
{
    const auto environment=qEnvironmentVariable("GEMINI_API_KEY").trimmed();
    if(!environment.isEmpty()) return environment;
    QSettings s(QSettings::defaultFormat(),QSettings::UserScope,"SurfaceEvolver","evolver-gui");
    return s.value("console/geminiKey").toString().trimmed();
}

void AiHelp::setApiKey(const QString &key)
{
    QSettings s(QSettings::defaultFormat(),QSettings::UserScope,"SurfaceEvolver","evolver-gui");
    if(key.trimmed().isEmpty()) s.remove("console/geminiKey");
    else s.setValue("console/geminiKey",key.trimmed());
}

QString AiHelp::model()
{
    const auto name=qEnvironmentVariable("EVOLVER_AI_MODEL").trimmed();
    return name.isEmpty()?QString("gemini-3.1-flash-lite"):name;
}

QString AiHelp::endpoint()
{
    const auto url=qEnvironmentVariable("EVOLVER_AI_ENDPOINT").trimmed();
    if(!url.isEmpty()) return url;
    return "https://generativelanguage.googleapis.com/v1beta/models/"+model()+":generateContent";
}

void AiHelp::cancel()
{
    if(!reply) return;
    auto old=reply.data();
    reply=nullptr;
    old->disconnect(this);
    old->abort();
    old->deleteLater();
}

void AiHelp::ask(const QString &system,const QString &user,
                 std::function<void(const QString &,const QString &)> done)
{
    cancel();
    const auto key=apiKey();
    if(key.isEmpty()) { done({},"no API key is set"); return; }
    QNetworkRequest request{QUrl(endpoint())};
    request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    // The key travels in a header, never in the URL, so it stays out of logs.
    request.setRawHeader("x-goog-api-key",key.toUtf8());
    request.setTransferTimeout(45000);
    sent=QJsonDocument(Console::geminiRequest(system,user)).toJson(QJsonDocument::Compact);
    reply=network->post(request,sent);
    auto current=reply.data();
    connect(current,&QNetworkReply::finished,this,[this,current,done] {
        if(reply!=current) return;   // cancelled or replaced
        reply=nullptr;
        current->deleteLater();
        const auto body=current->readAll();
        QString error;
        auto answer=Console::geminiAnswer(body,&error);
        if(answer.isEmpty() && error.isEmpty()) error="empty reply";
        if(current->error()!=QNetworkReply::NoError && answer.isEmpty()) {
            // Prefer the service's own message over the transport's.
            if(error=="the reply is not JSON" || error.isEmpty()) error=current->errorString();
        }
        if(!answer.isEmpty()) done(answer,{});
        else done({},error);
    });
}

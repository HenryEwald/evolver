#include "interaction.h"
#include "mcpserver.h"
#include "jsonrpc.h"
#include "schema.h"
#include <QJsonDocument>
#include <QPointer>
#include <QTimer>
#include <QUuid>
namespace Mcp {
static QJsonObject pending(const QString &id,const QString &text,const QJsonObject &schema)
{ return {{"needs_confirmation",true},{"question_id",id},{"question",text},{"requested_schema",schema}}; }
bool McpServer::answerQuestion(const QString &id,const QJsonObject &answer)
{
    auto it=questions.find(id); if(it==questions.end()) return false;
    const auto action=answer.value("action").toString();
    if(action!="accept" && action!="decline" && action!="cancel") return false;
    if(action=="accept") {
        QString why; const auto content=answer.value("content");
        if(!content.isObject() || QJsonDocument(content.toObject()).toJson().size()>8192 || !validateArgs(it->schema,content.toObject(),&why)) return false;
    }
    QJsonObject result{{"action",action},{"question_id",id}};
    if(action=="accept") result["content"]=answer.value("content");
    if(it->fallback) { if(!it->answer.isEmpty()) return false; it->answer=result; }
    else { auto done=std::move(it->done); questions.erase(it); emit questionAnswered(id,result); if(done) done(result); return true; }
    emit questionAnswered(id,result); return true;
}
QJsonArray McpServer::pendingQuestions() const
{
    QJsonArray result;
    for(auto it=questions.begin();it!=questions.end();++it) if(it->fallback && it->answer.isEmpty()) result.append(pending(it.key(),it->message,it->schema));
    return result;
}
void McpServer::askQuestion(const QString &text,const QJsonObject &schema,const QString &ticket,ToolContext ctx,ToolContext::QuestionReply done)
{
    if(ctx.cancelled()) { done({{"action","cancel"}}); return; }
    if(!ticket.isEmpty()) {
        auto it=questions.find(ticket);
        if(it==questions.end() || !it->fallback) { done({{"error","Unknown question"}}); return; }
        const auto result=it->answer.isEmpty()?pending(ticket,it->message,it->schema):it->answer;
        if(!it->answer.isEmpty()) questions.erase(it);
        done(result); return;
    }
    if(text.trimmed().isEmpty() || text.size()>4096 || questions.size()>=32) { done({{"error","Empty question, question too long or pending-question limit reached"}}); return; }
    const auto id="evolver-question-"+QUuid::createUuid().toString(QUuid::Id128);
    Question q; q.message=text; q.schema=schema; q.fallback=!formElicitation;
    if(q.fallback) {
        questions.insert(id,q); QPointer<McpServer> guard(this); emit questionPending(id,text,schema);
        if(guard) { const auto value=questions.value(id).answer; done(value.isEmpty()?pending(id,text,schema):value); }
        return;
    }
    q.done=std::move(done); questions.insert(id,q);
    // MCP2025-11-25/client/elicitation: form only; never request credentials.
    auto *timer=new QTimer(this); timer->setInterval(50); QElapsedTimer clock; clock.start();
    connect(timer,&QTimer::timeout,this,[this,timer,id,ctx,clock] {
        if(!questions.contains(id)) { timer->stop(); timer->deleteLater(); return; }
        if(ctx.cancelled() || clock.elapsed()>=60000) {
            timer->stop(); timer->deleteLater();
            transport.send(encodeNotification("notifications/cancelled",{{"requestId",id},{"reason","Question cancelled or timed out"}}));
            answerQuestion(id,{{"action","cancel"}});
        }
    }); timer->start();
    transport.send(encodeRequest(id,"elicitation/create",{{"mode","form"},{"message",text},{"requestedSchema",schema}}));
}
void registerInteractionTools(ToolRegistry &tools)
{
    ToolSpec s; s.name="ui_ask"; s.title="Ask a question"; s.toolset="core";
    s.description="Ask a non-sensitive research question or retrieve a pending answer. Do not request passwords or credentials.";
    s.inputSchema=objectSchema({{"question",prop("string","Question for the user")},{"options",prop("array","Up to20 answer strings")},{"question_id",prop("string","Pending question ticket")}},{});
    s.outputSchema={{"type","object"}};
    s.handler=[](const QJsonObject &a,ToolContext ctx,ToolReply reply) {
        const auto options=a.value("options").toArray(); QStringList values;
        if(options.size()>20) { reply({{{"error","Too many options"}},"Invalid question",{},true}); return; }
        for(const auto &v:options) { if(!v.isString() || v.toString().isEmpty() || v.toString().size()>512) { reply({{{"error","Invalid option"}},"Invalid question",{},true}); return; } values.append(v.toString()); }
        const auto schema=objectSchema({{"answer",values.isEmpty()?prop("string","Your answer"):enumProp(values,"Choose an answer")}}, {"answer"});
        if(!ctx.ask) { reply({{{"needs_confirmation",true},{"question",a.value("question")}},"User input required",{},false}); return; }
        ctx.ask(a.value("question").toString(),schema,a.value("question_id").toString(),[reply](QJsonObject r) { reply({r,r.contains("needs_confirmation")?"User input required":"Question answered",{},r.contains("error")}); });
    }; tools.add(s);
}
}

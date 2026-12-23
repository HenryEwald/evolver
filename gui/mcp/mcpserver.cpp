#include "mcpserver.h"
#include "jsonrpc.h"
#include "schema.h"
#include "version.h"
#include "tools_catalog.h"
#include <QJsonDocument>
#include <QPointer>
#include <exception>
namespace Mcp {
static QString key(const QJsonValue &id) { return QString::fromUtf8(QJsonDocument(QJsonArray{id}).toJson(QJsonDocument::Compact)); }
static QStringList levels() { return {"debug","info","notice","warning","error","critical","alert","emergency"}; }
McpServer::McpServer(ToolRegistry &t,ResourceRegistry &r,PromptRegistry &p,Transport &out,QObject *parent)
    :QObject(parent),tools(t),resources(r),prompts(p),transport(out) {}
void McpServer::log(const QString &level,const QString &logger,const QJsonValue &data)
{
    const int rank=levels().indexOf(level);
    if(rank>=logLevel) transport.send(encodeNotification("notifications/message",{{"level",level},{"logger",logger},{"data",data}}));
}
// D-258 Task 13: host hints such as notifications/evolver/chat.
void McpServer::notify(const QString &method,const QJsonObject &params) { transport.send(encodeNotification(method,params)); }
bool McpServer::listed(const ToolSpec &s) const
{ return activeProfile!="lean" || loadedSets.contains(s.toolset) || loadedTools.contains(s.name); }
QStringList McpServer::loadTools(const QStringList &names)
{
    QStringList added;
    if(activeProfile!="lean") return added;
    for(const auto &name:names) {
        const auto *s=tools.find(name);
        if(!s || listed(*s)) continue;
        loadedTools.insert(name); added.append(name);
    }
    if(!added.isEmpty()) transport.send(encodeNotification("notifications/tools/list_changed",{}));
    return added;
}
void McpServer::receive(const QByteArray &line)
{
    const auto m=parseMessage(line);
    if(m.kind==RpcMessage::Invalid) {
        transport.send(encodeError(QJsonValue::Null,m.invalidReason.startsWith("Parse error") || m.invalidReason=="Invalid UTF-8"?ErrorCode::Parse:ErrorCode::InvalidRequest,m.invalidReason)); return;
    }
    if(m.kind==RpcMessage::Response || m.kind==RpcMessage::Error) {
        const auto id=m.id.toString(); const auto it=questions.constFind(id);
        if(it==questions.cend() || it->fallback) return; // GUI tickets cannot be forged by a client response.
        if(m.kind==RpcMessage::Error || !answerQuestion(id,m.result.toObject())) answerQuestion(id,{{"action","cancel"}});
        return;
    }
    if(m.kind==RpcMessage::Notification) {
        if(m.method=="notifications/cancelled") {
            const auto call=calls.value(key(m.params.value("requestId"))); if(call) call->cancelled=true;
        }
        return;
    }
    auto result=[&](const QJsonValue &value) { transport.send(encodeResult(m.id,value)); };
    auto error=[&](int code,const QString &message) { transport.send(encodeError(m.id,code,message)); };
    const auto p=m.params;
    try {
        if(m.method=="initialize") {
            if(!p.value("protocolVersion").isString()) { error(ErrorCode::InvalidParams,"protocolVersion required"); return; }
            const QString requested=p.value("protocolVersion").toString();
            version=(requested=="2025-11-25" || requested=="2025-06-18")?requested:"2025-11-25";
            const auto info=p.value("clientInfo").toObject(); client=info.value("name").toString();
            const auto capability=p.value("capabilities").toObject().value("elicitation");
            formElicitation=capability.isObject() && (capability.toObject().isEmpty() || capability.toObject().value("form").isObject());
            const auto evolver=p.value("capabilities").toObject().value("experimental").toObject().value("evolver").toObject();
            const auto asked=evolver.value("profile").toString();
            activeProfile=validProfile(asked)?asked:validProfile(defaultProfile)?defaultProfile:QString("full");
            loadedTools.clear(); loadedSets={"core"};
            for(const auto &set:preloadToolsets) loadedSets.insert(set);
            for(const auto &v:evolver.value("load").toArray()) if(v.isString()) loadedSets.insert(v.toString());
            const bool lean=activeProfile=="lean";
            const QJsonObject fixed{{"listChanged",false}};
            QString instructions=serverInstructions(); if(lean) instructions+=leanCatalogInstructions(tools);
            instructions+=property("instructionsSuffix").toString();
            result(QJsonObject{{"protocolVersion",version},{"capabilities",QJsonObject{{"tools",QJsonObject{{"listChanged",lean}}},{"resources",fixed},{"prompts",fixed},{"logging",QJsonObject{}}}},
                {"serverInfo",QJsonObject{{"name",ServerName},{"title","Surface Evolver"},{"version",serverVersion()},{"catalogVersion",catalogVersion()},{"profile",activeProfile}}},
                {"instructions",instructions}});
            emit initialized(client,info.value("version").toString());
        } else if(m.method=="ping") result(QJsonObject{});
        else if(m.method=="tools/list") result(QJsonObject{{"tools",tools.listJson([this](const ToolSpec &s) { return listed(s); })}});
        else if(m.method=="tools/call") {
            if(!p.value("name").isString() || (p.contains("arguments") && !p.value("arguments").isObject())) { error(ErrorCode::InvalidParams,"Invalid tool call"); return; }
            QString requested=p.value("name").toString(); QJsonObject args=p.value("arguments").toObject();
            // tool_run is unwrapped here so admission, consent and logs see the inner tool.
            const bool wrapped=requested=="tool_run" && tools.find(requested);
            if(wrapped) {
                const auto inner=args.value("name"),innerArgs=args.value("arguments");
                if(!inner.isString() || (args.contains("arguments") && !innerArgs.isObject()) || inner.toString()=="tool_run") {
                    const QString why="tool_run needs name (a tool other than tool_run) and an arguments object";
                    result(tools.callResultJson({{{"error",why}},why,{},true})); return;
                }
                requested=inner.toString(); args=innerArgs.toObject();
            }
            const auto *spec=tools.find(requested);
            if(!spec) {
                if(!wrapped) { error(ErrorCode::InvalidParams,"Unknown tool"); return; }
                const QString why="Unknown or disabled tool: "+requested+". Call tool_describe with a toolset to list names.";
                result(tools.callResultJson({{{"error",why}},why,{},true})); return;
            }
            QString why;
            if(!validateArgs(spec->inputSchema,args,&why)) {
                QJsonObject failure{{"error",why}};
                // Lean clients may not have the schema yet; return it so they can correct the call.
                if(wrapped || activeProfile=="lean") { failure["tool"]=spec->name; failure["inputSchema"]=spec->inputSchema; }
                result(tools.callResultJson({failure,why,{},true})); return;
            }
            const QString requestKey=key(m.id),name=spec->name;
            if(calls.contains(requestKey)) { error(ErrorCode::InvalidRequest,"Request id already active"); return; }
            auto call=std::make_shared<Call>(); call->timer.start(); calls.insert(requestKey,call);
            QPointer<McpServer> self(this);
            ToolContext ctx; ctx.requestId=m.id; ctx.progressToken=p.value("_meta").toObject().value("progressToken");
            ctx.cancelled=[self,call] { return !self || call->cancelled || call->finished; };
            ctx.loadTools=[self](const QStringList &names) { return self?self->loadTools(names):QStringList{}; };
            const auto questionContext=ctx;
            ctx.ask=[self,questionContext](const QString &text,const QJsonObject &schema,const QString &ticket,ToolContext::QuestionReply done) {
                if(self) self->askQuestion(text,schema,ticket,questionContext,std::move(done));
            };
            const auto token=ctx.progressToken;
            ctx.progress=[self,call,token](double progress,double total,const QString &message) {
                if(!self || call->finished || call->cancelled || token.isUndefined()) return;
                QJsonObject body{{"progressToken",token},{"progress",progress},{"message",message}};
                if(total>0) body["total"]=total; // an unknown total is left out, not sent as 0
                self->transport.send(encodeNotification("notifications/progress",body));
            };
            ToolReply complete=[self,call,requestKey,id=m.id,name,args](const ToolResult &r) {
                if(!self || call->finished) return;
                call->finished=true; self->calls.remove(requestKey);
                if(!call->cancelled) self->transport.send(encodeResult(id,self->tools.callResultJson(r)));
                emit self->callObserved(name,args,call->cancelled?"cancelled":r.isError?"error":"done",call->timer.elapsed());
                emit self->callFinished(name,r.isError,call->timer.elapsed());
            };
            const auto handler=[invoke=spec->handler,name](QJsonObject arguments,ToolContext context,ToolReply done) {
                if(name!="ui_act" && protectedCall(name,arguments)) arguments.remove("plan_id");
                invoke(arguments,context,done);
            }; const auto input=spec->inputSchema;
            ToolReply reply=[self,ctx,complete,args,handler,input,name](const ToolResult &r) {
                if(!self) return;
                if(!r.structured.value("needs_confirmation").toBool() || r.structured.contains("question_id") || ctx.cancelled()) { complete(r); return; }
                const auto schema=objectSchema({{"approve",prop("boolean","Approve this request")}}, {"approve"});
                QString message=r.summary+"\nTool: "+name;
                for(const auto &field:{"session","run","path","file","to_file","output","destination"})
                    if(args.value(field).isString()) message+="\n"+QString(field)+": "+args.value(field).toString();
                message+="\nBudget limits remain in force; only the user can change the configured budget.";
                ctx.ask(message,schema,{},[self,ctx,complete,args,handler,input,r,name](QJsonObject answer) {
                    if(!self || ctx.cancelled()) { complete(r); return; }
                    const bool approved=answer.value("action")=="accept" && answer.value("content").toObject().value("approve").toBool();
                    if(approved && r.structured.value("kind")=="overwrite" && input.value("properties").toObject().contains("overwrite")) {
                        auto retry=args; retry["overwrite"]=true;
                        QString why; if(!validateArgs(input,retry,&why)) { complete({{{"error",why}},"Invalid confirmed request",{},true}); return; }
                        auto resume=[self,ctx,complete,retry,handler,name](QString reason) {
                            if(!self || ctx.cancelled() || !reason.isEmpty()) {
                                if(reason.isEmpty()) reason="Cancelled";
                                complete({{{"error",reason}},reason,{},true}); return;
                            }
                            auto run=[ctx,complete,retry,handler] {
                                if(ctx.cancelled()) { complete({{},"Cancelled",{},true}); return; }
                                try { handler(retry,ctx,complete); }
                                catch(...) { complete({{{"error","Confirmed request failed"}},"Tool failed",{},true}); }
                            };
                            if(self->authorizeTool) self->authorizeTool(name,retry,ctx,complete,run); else run();
                        };
                        if(self->beforeTool) self->beforeTool(name,retry,ctx,resume); else resume({});
                        return;
                    }
                    auto result=r; result.structured["confirmation"]=answer;
                    if(answer.value("needs_confirmation").toBool()) result.structured["question_id"]=answer.value("question_id");
                    else result.summary=approved?"Approval recorded; adjust the budget or request and retry":"Request not approved";
                    complete(result);
                });
            };
            emit callStarted(name,args);
            auto invoke=[self,handler,args,ctx,reply,name](QString refusal) {
                if(!self) return;
                if(!refusal.isEmpty() || ctx.cancelled()) { const auto why=refusal.isEmpty()?QString("Cancelled"):refusal; reply({{{"error",why}},why,{},true}); return; }
                auto run=[self,handler,args,ctx,reply] {
                    if(!self) return;
                    if(ctx.cancelled()) { reply({{{"error","Cancelled"}},"Cancelled",{},true}); return; }
                    try { handler(args,ctx,reply); }
                    catch(const std::exception &e) { reply({{{"error",QString::fromUtf8(e.what())}},"Tool failed",{},true}); }
                    catch(...) { reply({{{"error","Unhandled tool exception"}},"Tool failed",{},true}); }
                };
                if(self->authorizeTool) self->authorizeTool(name,args,ctx,reply,run); else run();
            };
            if(beforeTool) beforeTool(name,args,ctx,invoke); else invoke({});
        } else if(m.method=="resources/list") result(QJsonObject{{"resources",resources.listJson()}});
        else if(m.method=="resources/templates/list") result(QJsonObject{{"resourceTemplates",resources.templatesJson()}});
        else if(m.method=="resources/read") {
            if(!p.value("uri").isString()) { error(ErrorCode::InvalidParams,"uri required"); return; }
            QString why; const auto r=resources.read(p.value("uri").toString(),&why);
            if(r) result(*r); else error(ErrorCode::InvalidParams,why);
        } else if(m.method=="prompts/list") result(QJsonObject{{"prompts",prompts.listJson()}});
        else if(m.method=="prompts/get") {
            if(!p.value("name").isString() || (p.contains("arguments") && !p.value("arguments").isObject())) { error(ErrorCode::InvalidParams,"Invalid prompt arguments"); return; }
            QString why; const auto r=prompts.get(p.value("name").toString(),p.value("arguments").toObject(),&why);
            if(r) result(*r); else error(ErrorCode::InvalidParams,why);
        } else if(m.method=="logging/setLevel") {
            const int rank=levels().indexOf(p.value("level").toString());
            if(rank<0) error(ErrorCode::InvalidParams,"Unknown log level"); else { logLevel=rank; result(QJsonObject{}); }
        } else error(ErrorCode::MethodNotFound,"Unknown method");
    } catch(const std::exception &e) { error(ErrorCode::Internal,QString::fromUtf8(e.what())); }
    catch(...) { error(ErrorCode::Internal,"Internal error"); }
}
}

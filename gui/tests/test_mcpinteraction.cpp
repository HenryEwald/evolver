#include "unit.h"
#include "mcp/interaction.h"
#include "mcp/mcpserver.h"
#include "mcp/jsonrpc.h"
#include "mcp/schema.h"
#include <QEventLoop>
#include <QTimer>
UNIT_SUITE(mcpInteraction)
{
    using namespace Mcp;
    struct Out:Transport { QVector<QByteArray> lines; void send(const QByteArray &v) override { lines.append(v); } } out;
    ToolRegistry tools; registerInteractionTools(tools); ResourceRegistry resources; PromptRegistry prompts;
    int writes=0;
    ToolSpec s; s.name="save"; s.toolset="core"; s.inputSchema=objectSchema({{"overwrite",prop("boolean",{})},{"path",prop("string",{})}},{});
    s.handler=[&](const QJsonObject &a,ToolContext,ToolReply reply) {
        if(!a.value("overwrite").toBool()) reply({{{"needs_confirmation",true},{"kind","overwrite"}},"Overwrite existing file",{},true});
        else { ++writes; reply({{{"saved",true}},"Saved",{},false}); }
    }; tools.add(s);
    McpServer server(tools,resources,prompts,out);
    auto initialize=[&](QJsonObject capability) { server.receive(encodeRequest(1,"initialize",{{"protocolVersion","2025-11-25"},{"capabilities",QJsonObject{{"elicitation",capability}}}})); };
    auto call=[&](int id,const QString &name,QJsonObject a) { server.receive(encodeRequest(id,"tools/call",{{"name",name},{"arguments",a}})); return parseMessage(out.lines.last()); };
    auto structured=[&] { return callResultData(parseMessage(out.lines.last()).result.toObject()); };
    initialize({});
    auto request=call(10,"ui_ask",{{"question","Choose a schedule"},{"options",QJsonArray{"short","long"}}});
    u.check(request.kind==RpcMessage::Request && request.method=="elicitation/create" && request.params.value("mode")=="form","empty elicitation capability supports form requests");
    u.check(request.params.value("requestedSchema").toObject().value("properties").toObject().value("answer").toObject().value("enum").toArray().size()==2,"question options become the requested enum");
    server.receive(encodeResult(request.id,QJsonObject{{"action","accept"},{"content",QJsonObject{{"answer","short"}}}}));
    u.check(parseMessage(out.lines.last()).id==10 && structured().value("content").toObject().value("answer")=="short","validated client answer completes the original tool");
    request=call(11,"ui_ask",{{"question","Choose"},{"options",QJsonArray{"yes","no"}}});
    server.receive(encodeResult(request.id,QJsonObject{{"action","accept"},{"content",QJsonObject{{"answer","forged"}}}}));
    u.check(structured().value("action")=="cancel","invalid enum answer never establishes acceptance");
    std::shared_ptr<Admission> initial;
    int admissions=0;
    server.authorizeTool=[&](const QString &,const QJsonObject &a,ToolContext ctx,ToolReply reply,std::function<void()> run) {
        if(!admissions++) initial=ctx.admission;
        else if(ctx.admission!=initial || !a.value("overwrite").toBool()) {
            reply({{},"Wrong confirmation",{},true}); return;
        }
        run();
    };
    request=call(12,"save",{{"path","data/result.csv"}});
    u.check(writes==0 && request.method=="elicitation/create","overwrite waits without writing");
    u.check(request.params.value("message").toString().contains("data/result.csv"),"overwrite approval names its concrete destination");
    server.receive(encodeResult(request.id,QJsonObject{{"action","accept"},{"content",QJsonObject{{"approve",true}}}}));
    u.check(writes==1 && structured().value("saved").toBool(),"explicit approval retries with overwrite through the original handler");
    u.check(admissions==2,"confirmation rechecks authorization with the same call identity");
    server.authorizeTool={};
    request=call(13,"save",{});
    server.receive(encodeResult(request.id,QJsonObject{{"action","decline"}}));
    u.check(writes==1 && parseMessage(out.lines.last()).result.toObject().value("isError").toBool(),"declining causes no write");
    initialize({{"url",QJsonObject{}}});
    auto fallback=call(14,"ui_ask",{{"question","Choose"},{"options",QJsonArray{"yes","no"}}});
    const QString ticket=structured().value("question_id").toString();
    u.check(fallback.kind==RpcMessage::Response && structured().value("needs_confirmation").toBool() && !ticket.isEmpty(),"URL-only clients receive a bounded pending ticket instead of a form request");
    u.check(server.pendingQuestions().size()==1,"fallback question is available to the Agent dock");
    server.receive(encodeResult(ticket,QJsonObject{{"action","accept"},{"content",QJsonObject{{"answer","yes"}}}}));
    u.check(server.pendingQuestions().size()==1,"a forged response cannot answer a GUI-only ticket");
    u.check(!server.answerQuestion(ticket,{{"action","accept"},{"content",QJsonObject{{"answer",true}}}}),"GUI answers use the same content validation");
    u.check(server.answerQuestion(ticket,{{"action","accept"},{"content",QJsonObject{{"answer","yes"}}}}),"trusted GUI resolution accepts a valid answer");
    u.check(!server.answerQuestion(ticket,{{"action","decline"}}),"an answer is not overwritten");
    call(15,"ui_ask",{{"question_id",ticket}});
    u.check(structured().value("action")=="accept" && server.pendingQuestions().isEmpty(),"ticket retrieval returns the recorded decision");
    call(16,"ui_ask",{{"question_id",ticket}});
    u.check(parseMessage(out.lines.last()).result.toObject().value("isError").toBool(),"consumed or unknown tickets are refused");
    initialize({{"form",QJsonObject{}}});
    request=call(17,"ui_ask",{{"question","Cancel this question"}});
    server.receive(encodeNotification("notifications/cancelled",{{"requestId",17}}));
    QEventLoop loop; QTimer::singleShot(100,&loop,&QEventLoop::quit); loop.exec();
    auto cancellation=parseMessage(out.lines.last());
    u.check(cancellation.kind==RpcMessage::Notification && cancellation.method=="notifications/cancelled" && cancellation.params.value("requestId")==request.id,"parent cancellation cancels the outstanding elicitation without approval");
    request=call(18,"ui_ask",{{"question","Client error"}});
    server.receive(encodeError(request.id,ErrorCode::MethodNotFound,"unsupported"));
    u.check(structured().value("action")=="cancel","client RPC errors cancel the question");
    call(19,"ui_ask",{{"question","Bad choices"},{"options",QJsonArray{1}}});
    u.check(parseMessage(out.lines.last()).result.toObject().value("isError").toBool(),"non-string options are refused");
    server.authorizeTool=[](const QString &,const QJsonObject &,ToolContext,ToolReply reply,std::function<void()>) { reply({{{"error","Not authorized"}},"Not authorized",{},true}); };
    call(20,"save",{{"overwrite",true}});
    u.check(writes==1 && structured().value("error")=="Not authorized","GUI authorization can refuse before any handler mutation");
}

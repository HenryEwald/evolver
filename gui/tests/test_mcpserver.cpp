#include "unit.h"
#include "mcp/mcpserver.h"
#include "mcp/jsonrpc.h"
#include "mcp/schema.h"
#include <stdexcept>
UNIT_SUITE(mcpServer)
{
    using namespace Mcp;
    struct Out:Transport { QVector<QByteArray> lines; void send(const QByteArray &line) override { lines.append(line); } } out;
    ToolRegistry tools; ResourceRegistry resources; PromptRegistry prompts;
    ToolReply deferred; ToolContext deferredContext;
    ToolSpec s; s.name="sync"; s.toolset="core"; s.inputSchema=objectSchema({},{});
    s.handler=[](const QJsonObject &,ToolContext,ToolReply reply) { reply({{{"ok",true}},"ok",{},false}); }; tools.add(s);
    s.name="deferred"; s.handler=[&](const QJsonObject &,ToolContext ctx,ToolReply reply) { deferred=reply; deferredContext=ctx; }; tools.add(s);
    s.name="throws"; s.handler=[](const QJsonObject &,ToolContext,ToolReply) { throw std::runtime_error("test error"); }; tools.add(s);
    resources.add({"evolver://text","text","Text","Text","text/plain",[](const QString &)->std::optional<QByteArray>{return "hello";},false});
    resources.add({"evolver://blob","blob","Blob","Binary","image/png",[](const QString &)->std::optional<QByteArray>{return QByteArray::fromHex("000102");},false});
    prompts.add({"test","Test","Test",{},[](const QJsonObject &)->QJsonArray{return {QJsonObject{{"role","user"},{"content",QJsonObject{{"type","text"},{"text","go"}}}}};}});
    McpServer server(tools,resources,prompts,out);
    auto send=[&](int id,const QString &method,const QJsonObject &p=QJsonObject{}) { server.receive(encodeRequest(id,method,p)); return parseMessage(out.lines.last()); };
    u.check(send(1,"ping").result.toObject().isEmpty(),"pre-initialize ping");
    auto r=send(2,"initialize",{{"protocolVersion","2025-06-18"},{"clientInfo",QJsonObject{{"name","test"},{"version","1"}}}});
    u.check(r.result.toObject()["protocolVersion"]=="2025-06-18" && server.clientName()=="test","supported negotiation");
    r=send(3,"initialize",{{"protocolVersion","future"}});
    u.check(r.result.toObject()["protocolVersion"]=="2025-11-25","unsupported falls back");
    u.check(send(4,"tools/list").result.toObject()["tools"].toArray().size()==3,"tools list");
    u.check(!send(5,"tools/call",{{"name","sync"}}).result.toObject()["isError"].toBool(),"synchronous reply");
    u.check(send(6,"tools/call",{{"name","throws"}}).result.toObject()["isError"].toBool(),"exception converted");
    u.check(send(7,"tools/call",{{"name","sync"},{"arguments",QJsonObject{{"extra",1}}}}).result.toObject()["isError"].toBool(),"schema error is tool result");
    const int before=out.lines.size();
    server.receive(encodeRequest(8,"tools/call",{{"name","deferred"},{"_meta",QJsonObject{{"progressToken","p"}}}}));
    u.check(out.lines.size()==before,"deferred call has no premature response");
    deferredContext.progress(1,2,"half"); r=parseMessage(out.lines.last());
    u.check(r.kind==RpcMessage::Notification && r.method=="notifications/progress" && r.params["progressToken"]=="p","progress token notification");
    deferred({{},"done",{},false});
    u.check(parseMessage(out.lines.last()).id==8,"deferred response id");
    server.receive(encodeRequest(9,"tools/call",{{"name","deferred"}}));
    server.receive(encodeNotification("notifications/cancelled",{{"requestId",9}}));
    const int cancelled=out.lines.size(); deferred({{},"done",{},false});
    u.check(deferredContext.cancelled() && out.lines.size()==cancelled,"cancel drops reply");
    r=send(10,"resources/read",{{"uri","evolver://text"}});
    u.check(r.result.toObject()["contents"].toArray()[0].toObject()["text"]=="hello","text resource");
    r=send(11,"resources/read",{{"uri","evolver://blob"}});
    u.check(r.result.toObject()["contents"].toArray()[0].toObject()["blob"]=="AAEC","blob resource");
    u.check(send(12,"prompts/get",{{"name","test"}}).result.toObject()["messages"].toArray().size()==1,"prompt messages");
    u.check(send(13,"unknown").errorCode==ErrorCode::MethodNotFound,"unknown method");
    send(14,"logging/setLevel",{{"level","warning"}}); const int logging=out.lines.size();
    server.log("info","test","hidden"); u.check(out.lines.size()==logging,"log level filter");
    server.log("error","test","shown"); u.check(parseMessage(out.lines.last()).method=="notifications/message","log notification");
    std::function<void(QString)> admit;
    server.beforeTool=[&](const QString &,const QJsonObject &,ToolContext,std::function<void(QString)> next) { admit=std::move(next); };
    const int queued=out.lines.size();
    server.receive(encodeRequest(15,"tools/call",{{"name","sync"}}));
    u.check(out.lines.size()==queued,"host admission defers the handler and response");
    u.check(send(16,"ping").result.toObject().isEmpty(),"ping remains responsive while admission waits");
    admit("busy");
    u.check(parseMessage(out.lines.last()).id==15 && parseMessage(out.lines.last()).result.toObject()["isError"].toBool(),"busy refusal completes queued call");
    server.receive(encodeRequest(17,"tools/call",{{"name","sync"}}));
    admit({});
    u.check(parseMessage(out.lines.last()).id==17 && !parseMessage(out.lines.last()).result.toObject()["isError"].toBool(),"admission releases original handler");
    server.receive(encodeRequest(18,"tools/call",{{"name","deferred"}}));
    server.receive(encodeNotification("notifications/cancelled",{{"requestId",18}}));
    const int cancelledQueued=out.lines.size(); deferred=nullptr; admit({});
    u.check(!deferred && out.lines.size()==cancelledQueued,"cancel during admission never invokes handler");
    server.beforeTool=nullptr;
    QVector<ToolReply> replies; QVector<QJsonObject> observed; QStringList outcomes;
    ToolSpec tagged; tagged.name="tagged"; tagged.toolset="core";
    tagged.inputSchema=objectSchema({{"tag",prop("string",{})}}, {"tag"});
    tagged.handler=[&](const QJsonObject &,ToolContext,ToolReply done) { replies.append(done); };
    tools.add(tagged);
    QObject::connect(&server,&McpServer::callObserved,&server,[&](const QString &,const QJsonObject &args,const QString &outcome,qint64) { observed.append(args); outcomes.append(outcome); });
    server.receive(encodeRequest(100,"tools/call",{{"name","tagged"},{"arguments",QJsonObject{{"tag","first"}}}}));
    server.receive(encodeRequest(101,"tools/call",{{"name","tagged"},{"arguments",QJsonObject{{"tag","second"}}}}));
    replies[1]({{},"ok",{},false});
    server.receive(encodeNotification("notifications/cancelled",{{"requestId",100}}));
    replies[0]({{},"ok",{},false});
    u.check(observed.size()==2 && observed[0].value("tag")=="second" && observed[1].value("tag")=="first","out-of-order same-tool completions retain exact arguments");
    u.check(outcomes==QStringList{"done","cancelled"},"cancelled calls have explicit log outcome");
}

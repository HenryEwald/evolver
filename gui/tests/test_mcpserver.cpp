#include "unit.h"
#include "mcp/mcpserver.h"
#include "mcp/jsonrpc.h"
#include "mcp/schema.h"
#include "mcp/hosttools.h"
#include "mcp/sessions.h"
#include "mcp/jobs.h"
#include "mcp/relay.h"
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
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
    {
        QTemporaryDir tmp; const auto doc=tmp.filePath("doc"); QDir().mkpath(doc);
        auto write=[&](const QString &path,const QByteArray &bytes) { QFile file(path); return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size(); };
        u.check(write(doc+"/iterate.htm","<html>Manual</html>"),"manual fixture");
        Policy policy; policy.addRoot(tmp.path(),true);
        EnginePool pool(policy,[]()->HeadlessWorkspace * { return nullptr; });
        SessionManager sessions(pool,policy,tmp.path()); JobManager jobs;
        ToolRegistry hostTools; ResourceRegistry hostResources; PromptRegistry hostPrompts;
        registerHostTools(hostTools,hostResources,sessions,pool,jobs,{},doc); registerPrompts(hostPrompts);
        Out hostOut; McpServer host(hostTools,hostResources,hostPrompts,hostOut);
        auto request=[&](const QString &method,const QJsonObject &params=QJsonObject{}) { host.receive(encodeRequest(200,method,params)); return parseMessage(hostOut.lines.last()); };
        request("initialize",{{"protocolVersion","2025-11-25"}});
        const auto entries=request("prompts/list").result.toObject()["prompts"].toArray();
        u.check(entries.size()==6,"host exposes research, tester and fixer prompts");
        u.check(request("prompts/get",{{"name","replicate-target"}}).kind==RpcMessage::Error,"required target argument refused");
        for(const auto &v:entries) {
            const auto name=v.toObject()["name"].toString();
            QJsonObject arguments;
            if(name=="replicate-target") arguments["target"]="sample";
            if(name=="test-workflow-card") arguments["card"]="dark-theme";
            const auto messages=request("prompts/get",{{"name",name},{"arguments",arguments}}).result.toObject()["messages"].toArray();
            const auto message=messages.isEmpty()?QJsonObject{}:messages[0].toObject();
            const auto text=message["content"].toObject()["text"].toString();
            u.check(messages.size()==1 && message["role"]=="user" && text.contains("evolver://guide/") && !text.contains(QRegularExpression("[0-9]")),"prompt has one user message with guide and no fixed numbers: "+name);
        }
        u.check(request("prompts/get",{{"name","replicate-target"},{"arguments",QJsonObject{{"target",true}}}}).kind==RpcMessage::Error,"non-text target refused");
        u.check(request("prompts/get",{{"name","test-workflow-card"}}).kind==RpcMessage::Error,"tester prompt requires a card");
        auto read=[&](const QString &uri) { return request("resources/read",{{"uri",uri}}); };
        auto page=read("evolver://manual/iterate.htm").result.toObject()["contents"].toArray();
        u.check(page.size()==1 && page[0].toObject()["mimeType"]=="text/html" && page[0].toObject()["text"]=="<html>Manual</html>","manual reads HTML bytes and MIME");
        for(const auto &bad:QStringList{"../iterate.htm","sub/iterate.htm","iterate.txt","%2e%2e%2fiterate.htm","iterate.htm%00"})
            u.check(read("evolver://manual/"+bad).kind==RpcMessage::Error,"unsafe manual refused: "+bad);
        QDir().mkpath(tmp.filePath("runs/test"));
        const QMap<QString,QString> types{{"json","application/json"},{"txt","text/plain"},{"fe","text/plain"},{"cmd","text/plain"},{"csv","text/csv"}};
        for(auto it=types.begin();it!=types.end();++it) {
            u.check(write(tmp.filePath("runs/test/result."+it.key()),"artifact"),"artifact fixture: "+it.key());
            const auto contents=read("evolver://run/test/result."+it.key()).result.toObject()["contents"].toArray();
            u.check(contents.size()==1 && contents[0].toObject()["mimeType"]==it.value() && contents[0].toObject()["text"]=="artifact","run bytes and MIME: "+it.key());
        }
        for(const auto &bad:QStringList{"../result.txt","test/../result.txt","test/..","test/%2e%2e","test/result.txt%00","test/a\\b.txt"})
            u.check(read("evolver://run/"+bad).kind==RpcMessage::Error,"unsafe artifact refused: "+bad);
        QFile large(tmp.filePath("runs/test/large.txt"));
        u.check(write(large.fileName(),QByteArray(16*1024*1024,'x')),"size boundary fixture");
        u.check(read("evolver://run/test/large.txt").kind==RpcMessage::Response,"artifact size limit accepted");
        u.check(large.open(QIODevice::WriteOnly|QIODevice::Append) && large.write("x")==1,"oversize fixture"); large.close();
        u.check(read("evolver://run/test/large.txt").kind==RpcMessage::Error,"oversize artifact refused");
        ToolRegistry internalTools; ResourceRegistry internalResources;
        registerHostTools(internalTools,internalResources,sessions,pool,jobs,{});
        QString why;
        u.check(!internalResources.read("evolver://manual/iterate.htm",&why),"internal caller without manual root refuses manual access");
        policy=Policy{};
        u.check(read("evolver://manual/iterate.htm").kind==RpcMessage::Error && read("evolver://run/test/result.json").kind==RpcMessage::Error,"session policy required for manual and run resources");
    }
    {
        // Lean profile: core listed, other tools described and loaded on demand.
        QTemporaryDir tmp; Policy policy; policy.addRoot(tmp.path(),true);
        EnginePool pool(policy,[]()->HeadlessWorkspace * { return nullptr; });
        SessionManager sessions(pool,policy,tmp.path()); JobManager jobs;
        ToolRegistry leanTools; ResourceRegistry leanResources; PromptRegistry leanPrompts;
        registerHostTools(leanTools,leanResources,sessions,pool,jobs,{});
        Out leanOut; McpServer lean(leanTools,leanResources,leanPrompts,leanOut);
        int id=300;
        auto request=[&](const QString &method,const QJsonObject &params=QJsonObject{}) { lean.receive(encodeRequest(++id,method,params)); return parseMessage(leanOut.lines.last()); };
        auto names=[&] { QStringList n; for(const auto &v:request("tools/list").result.toObject()["tools"].toArray()) n<<v.toObject()["name"].toString(); return n; };
        auto init=request("initialize",{{"protocolVersion","2025-11-25"}}).result.toObject();
        const int full=names().size();
        u.check(init["serverInfo"].toObject()["profile"]=="full" && !init["capabilities"].toObject()["tools"].toObject()["listChanged"].toBool(),"default profile is full with a static list");
        init=request("initialize",{{"protocolVersion","2025-11-25"},{"capabilities",QJsonObject{{"experimental",QJsonObject{{"evolver",QJsonObject{{"profile","lean"}}}}}}}}).result.toObject();
        u.check(init["serverInfo"].toObject()["profile"]=="lean" && init["capabilities"].toObject()["tools"].toObject()["listChanged"].toBool(),"client selects lean; list may change");
        const auto text=init["instructions"].toString();
        u.check(text.contains("tool_describe") && text.contains("design_get") && text.contains("jobs ("),"lean instructions name every toolset's tools");
        auto listed=names();
        u.check(listed.size()<full && listed.contains("tool_describe") && listed.contains("state_get") && !listed.contains("design_get"),"lean lists core only");
        auto r=request("tools/call",{{"name","tool_describe"},{"arguments",QJsonObject{{"toolset","design"}}}}).result.toObject();
        auto summaries=r["structuredContent"].toObject()["tools"].toArray();
        u.check(!r["isError"].toBool() && !summaries.isEmpty() && summaries[0].toObject().contains("summary") && !names().contains("design_get"),"toolset summary does not load");
        const int before=leanOut.lines.size();
        r=request("tools/call",{{"name","tool_describe"},{"arguments",QJsonObject{{"tools",QJsonArray{"design_get","no_such_tool"}}}}}).result.toObject();
        const auto described=r["structuredContent"].toObject()["tools"].toArray();
        bool notified=false; for(int i=before;i<leanOut.lines.size();++i) notified|=parseMessage(leanOut.lines[i]).method=="notifications/tools/list_changed";
        u.check(described.size()==1 && described[0].toObject().contains("inputSchema") && described[0].toObject()["toolset"]=="design"
                && r["structuredContent"].toObject()["unknown"].toArray().size()==1,"describe returns schema and reports unknown names");
        u.check(notified && names().contains("design_get"),"describe loads the tool and notifies list_changed");
        QStringList seen; QObject::connect(&lean,&McpServer::callObserved,&lean,[&](const QString &tool,const QJsonObject &,const QString &,qint64) { seen<<tool; });
        QString admitted; lean.beforeTool=[&](const QString &tool,const QJsonObject &,ToolContext,std::function<void(QString)> next) { admitted=tool; next({}); };
        r=request("tools/call",{{"name","tool_run"},{"arguments",QJsonObject{{"name","acceleration_compute"},{"arguments",QJsonObject{}}}}}).result.toObject();
        u.check(!r["isError"].toBool() && admitted=="acceleration_compute" && seen.contains("acceleration_compute"),"tool_run admits and logs the inner tool");
        r=request("tools/call",{{"name","tool_run"},{"arguments",QJsonObject{{"name","acceleration_compute"},{"arguments",QJsonObject{{"bogus",1}}}}}}).result.toObject();
        u.check(r["isError"].toBool() && r["structuredContent"].toObject().contains("inputSchema"),"invalid inner arguments return the schema");
        r=request("tools/call",{{"name","tool_run"},{"arguments",QJsonObject{{"name","tool_run"}}}}).result.toObject();
        u.check(r["isError"].toBool(),"nested tool_run refused");
        r=request("tools/call",{{"name","tool_run"},{"arguments",QJsonObject{{"name","no_such_tool"}}}}).result.toObject();
        u.check(r["isError"].toBool() && r["structuredContent"].toObject()["error"].toString().contains("tool_describe"),"unknown inner tool points at tool_describe");
        lean.preloadToolsets={"physics"};
        request("initialize",{{"protocolVersion","2025-11-25"},{"capabilities",QJsonObject{{"experimental",QJsonObject{{"evolver",QJsonObject{{"profile","lean"}}}}}}}});
        listed=names();
        u.check(listed.contains("acceleration_compute") && !listed.contains("design_get"),"re-initialize resets loads and applies preload");
        const auto injected=QJsonDocument::fromJson(Relay::injectProfile(encodeRequest(1,"initialize",{{"protocolVersion","2025-11-25"}}),"lean",{"assist"})).object();
        const auto evolver=injected["params"].toObject()["capabilities"].toObject()["experimental"].toObject()["evolver"].toObject();
        u.check(evolver["profile"]=="lean" && evolver["load"].toArray().size()==1,"relay injects profile into initialize");
        u.check(Relay::injectProfile("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"ping\"}","lean",{})=="{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"ping\"}","relay leaves other lines untouched");
    }
}

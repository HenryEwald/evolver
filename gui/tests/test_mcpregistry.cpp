#include "unit.h"
#include "mcp/toolregistry.h"
#include "mcp/schema.h"
UNIT_SUITE(mcpRegistry)
{
    using namespace Mcp;
    ToolRegistry tools; ToolSpec s;
    s.name="read"; s.toolset="core"; s.readOnly=true; s.inputSchema=objectSchema({},{}); tools.add(s);
    s.name="extra"; s.toolset="advanced"; tools.add(s);
    u.check(tools.find("read") && !tools.find("extra"),"default filtering");
    u.check(tools.listJson()[0].toObject()["annotations"].toObject()["readOnlyHint"].toBool(),"annotation serialized");
    tools.setEnabledToolsets({"advanced"});
    u.check(!tools.find("read") && tools.find("extra"),"explicit filtering");
    tools.setEnabledToolsets({}); u.check(tools.find("read"),"empty restores defaults");
    const auto r=tools.callResultJson({{{"x",1}},"one\ntwo\nthree\nfour",{},false});
    u.check(r["structuredContent"].toObject()["x"]==1 && !r["isError"].toBool() && r["content"].toArray()[0].toObject()["text"]=="one\ntwo\nthree","compact result shape");
    const auto failed=tools.callResultJson({{{"error","busy"},{"reason","dialog"}},"Engine busy",{},true});
    const auto failedContent=failed["content"].toArray();
    u.check(failed["isError"].toBool() && !failed.contains("structuredContent") && failedContent.size()==2
            && failedContent[1].toObject()["text"].toString().contains("\"reason\":\"dialog\"")
            && callResultData(failed)["error"]=="busy" && callResultData(r)["x"]==1,"error details travel as text, not structuredContent");
    const auto schema=objectSchema({{"name",enumProp({"a","b"},"choice")},{"n",prop("integer","count")}}, {"name"});
    QString error;
    u.check(validateArgs(schema,{{"name","a"},{"n",2}},&error),"valid schema arguments");
    for(const QJsonObject &bad:QVector<QJsonObject>{{},{{"name",1}},{{"name","c"}},{{"name","a"},{"extra",true}},{{"name","a"},{"n",1.2}}})
        u.check(!validateArgs(schema,bad,&error) && !error.isEmpty(),"invalid arguments refused");
    u.near(compactNumber("1.2345678901234567",false).toDouble(),1.23456789,1e-15,"ten significant digits");
    u.check(compactNumber("1.2345678901234567",true)==QJsonValue("1.2345678901234567"),"full engine decimal preserved");
    u.check(compactNumber("invalid",false).isNull(),"invalid decimal cannot become a numerical result");
    ResourceRegistry resources;
    resources.add({"evolver://run/{id}/{file}","run","Run","Run file","text/plain",[](const QString &uri)->std::optional<QByteArray>{return uri.toUtf8();},true});
    const auto resource=resources.read("evolver://run/123/log",&error);
    u.check(resource && resource->value("contents").toArray()[0].toObject()["text"]=="evolver://run/123/log","concrete URI passed to template reader");
    u.check(resources.listJson().isEmpty() && resources.templatesJson().size()==1 && !resources.read("other",&error),"template catalog and unknown resource");
    PromptRegistry prompts;
    prompts.add({"test","Test","Test prompt",QJsonArray{QJsonObject{{"name","target"},{"required",true}}},[](const QJsonObject &)->QJsonArray{return {};}});
    u.check(!prompts.get("test",{},&error) && !prompts.get("test",{{"target",1}},&error),"required string prompt argument");
    u.check(prompts.get("test",{{"target","R3.1"}},&error).has_value() && !prompts.get("missing",{},&error),"prompt lookup");
    u.check(table({"x"},{{"x","m"}},{QJsonArray{1}})["units"].toObject()["x"]=="m","column units");
}

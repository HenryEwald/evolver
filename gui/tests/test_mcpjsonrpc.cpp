#include "unit.h"
#include "mcp/jsonrpc.h"
UNIT_SUITE(mcpJsonRpc)
{
    using namespace Mcp;
    auto r=parseMessage(encodeRequest("abc","ping",{{"x",1}}));
    u.check(r.kind==RpcMessage::Request && r.id==QJsonValue("abc") && r.params.value("x")==1,"request round trip");
    r=parseMessage(encodeNotification("ready",{}));
    u.check(r.kind==RpcMessage::Notification && r.id.isUndefined(),"notification has no id");
    r=parseMessage(encodeResult(42,QJsonObject{{"ok",true}}));
    u.check(r.kind==RpcMessage::Response && r.id==42 && r.result.toObject().value("ok").toBool(),"integer id and result");
    r=parseMessage(encodeError("error",-1,"bad",QJsonObject{{"why","test"}}));
    u.check(r.kind==RpcMessage::Error && r.errorCode==-1 && r.errorMessage=="bad" && r.errorData.isObject(),"error round trip");
    r=parseMessage(QByteArray("{\"jsonrpc\":\"2.0\",\"id\":99,\"method\":\"ping\"}")+QByteArray::fromHex("c3"));
    u.check(r.kind==RpcMessage::Invalid && r.invalidReason=="Invalid UTF-8","incomplete UTF-8 suffix cannot be dropped to make a valid request");
    const QString unicode=QString::fromUtf8(QByteArray::fromHex("f09f9982"));
    u.check(parseMessage(encodeNotification(unicode,{})).method==unicode,"complete multibyte UTF-8 preserved");
    for(const auto &bad:{QByteArray("[]"),QByteArray("{}"),QByteArray("{"),
        QByteArray("{\"jsonrpc\":\"2.0\",\"method\":\"ping\",\"id\":1.5}"),
        QByteArray("{\"jsonrpc\":\"2.0\",\"method\":\"ping\",\"params\":[]}"),
        QByteArray("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{},\"error\":{}}")})
        u.check(parseMessage(bad).kind==RpcMessage::Invalid,"malformed/batch/positional/conflicting shape refused");
    LineReader reader; QByteArray line; QString error;
    reader.append(QByteArray::fromHex("efbbbf")+"{\"a\":");
    u.check(!reader.next(&line,&error) && error.isEmpty(),"split chunk waits");
    reader.append("1}\r\n\nnext\n");
    u.check(reader.next(&line,&error) && line=="{\"a\":1}","BOM and CRLF removed");
    u.check(reader.next(&line,&error) && line=="next","empty line skipped");
    reader.append(QByteArray(LineReader::MaxLine+1,'x'));
    u.check(!reader.next(&line,&error) && !error.isEmpty(),"oversized partial dropped");
    reader.append("tail\nvalid\n");
    u.check(reader.next(&line,&error) && line=="valid" && error.isEmpty(),"discard until newline then recover");
    reader.append(QByteArray(LineReader::MaxLine+1,'x')+"\nlast\n");
    u.check(!reader.next(&line,&error) && !error.isEmpty(),"oversized complete dropped");
    u.check(reader.next(&line,&error) && line=="last","next complete line preserved");
}

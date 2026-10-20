#include "jsonrpc.h"
#include <QJsonDocument>
#include <QStringDecoder>
#include <cmath>
#include <limits>
namespace Mcp {
static bool validId(const QJsonValue &id)
{
    return id.isString() || (id.isDouble() && std::isfinite(id.toDouble()) &&
        std::floor(id.toDouble())==id.toDouble() && std::abs(id.toDouble())<=9007199254740991.0);
}
RpcMessage parseMessage(const QByteArray &line)
{
    RpcMessage m;
    auto invalid=[&](const QString &why) { m.invalidReason=why; return m; };
    QStringDecoder decoder(QStringDecoder::Utf8,QStringConverter::Flag::Stateless);
    const QString decoded=decoder.decode(line);
    if(decoder.hasError()) return invalid("Invalid UTF-8");
    QJsonParseError error;
    const auto doc=QJsonDocument::fromJson(decoded.toUtf8(),&error);
    if(error.error!=QJsonParseError::NoError) return invalid("Parse error: "+error.errorString());
    if(!doc.isObject()) return invalid("A single JSON-RPC object is required");
    const auto o=doc.object();
    if(o.value("jsonrpc")!=QJsonValue("2.0")) return invalid("jsonrpc must be 2.0");
    m.id=o.value("id");
    if(o.contains("params") && !o.value("params").isObject()) return invalid("params must be an object");
    if(o.contains("method")) {
        if(!o.value("method").isString() || o.value("method").toString().isEmpty() ||
           o.contains("result") || o.contains("error")) return invalid("Invalid request shape");
        if(o.contains("id") && !validId(m.id)) return invalid("Invalid request id");
        m.method=o.value("method").toString(); m.params=o.value("params").toObject();
        m.kind=o.contains("id") ? RpcMessage::Request : RpcMessage::Notification;
    } else {
        if(!o.contains("id") || (!validId(m.id) && !m.id.isNull()) || o.contains("params") ||
           o.contains("result")==o.contains("error")) return invalid("Invalid response shape");
        if(o.contains("result")) { m.result=o.value("result"); m.kind=RpcMessage::Response; }
        else {
            if(!o.value("error").isObject()) return invalid("error must be an object");
            const auto e=o.value("error").toObject(); const auto code=e.value("code");
            if(!code.isDouble() || code.toDouble()!=std::floor(code.toDouble()) ||
               code.toDouble()<std::numeric_limits<int>::min() || code.toDouble()>std::numeric_limits<int>::max() ||
               !e.value("message").isString()) return invalid("Invalid error object");
            m.errorCode=code.toInt(); m.errorMessage=e.value("message").toString();
            m.errorData=e.value("data"); m.kind=RpcMessage::Error;
        }
    }
    return m;
}
static QByteArray encode(QJsonObject o) { o["jsonrpc"]="2.0"; return QJsonDocument(o).toJson(QJsonDocument::Compact)+'\n'; }
QByteArray encodeResult(const QJsonValue &id,const QJsonValue &result) { return encode({{"id",id},{"result",result}}); }
QByteArray encodeError(const QJsonValue &id,int code,const QString &message,const QJsonValue &data)
{
    QJsonObject e{{"code",code},{"message",message}};
    if(!data.isUndefined() && !data.isNull()) e["data"]=data;
    return encode({{"id",id.isUndefined()?QJsonValue(QJsonValue::Null):id},{"error",e}});
}
QByteArray encodeNotification(const QString &method,const QJsonObject &params) { return encode({{"method",method},{"params",params}}); }
QByteArray encodeRequest(const QJsonValue &id,const QString &method,const QJsonObject &params) { return encode({{"id",id},{"method",method},{"params",params}}); }
void LineReader::append(const QByteArray &bytes) { buffer+=bytes; }
bool LineReader::next(QByteArray *line,QString *error)
{
    error->clear();
    while(true) {
        const auto end=buffer.indexOf('\n');
        if(discarding) {
            if(end<0) { buffer.clear(); return false; }
            buffer.remove(0,end+1); discarding=false;
            continue;
        }
        if(end<0) {
            if(buffer.size()>MaxLine) { buffer.clear(); discarding=true; first=false; *error="Line exceeds 16 MiB"; }
            return false;
        }
        QByteArray value=buffer.left(end); buffer.remove(0,end+1);
        if(value.endsWith('\r')) value.chop(1);
        if(first) { first=false; if(value.startsWith("\xEF\xBB\xBF")) value.remove(0,3); }
        if(value.size()>MaxLine) { *error="Line exceeds 16 MiB"; return false; }
        if(value.isEmpty()) continue;
        *line=value; return true;
    }
}
}

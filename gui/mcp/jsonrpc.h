#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QJsonValue>
namespace Mcp {
namespace ErrorCode { constexpr int Parse=-32700, InvalidRequest=-32600,
    MethodNotFound=-32601, InvalidParams=-32602, Internal=-32603; }
struct RpcMessage {
    enum Kind { Request, Notification, Response, Error, Invalid } kind=Invalid;
    QJsonValue id=QJsonValue::Undefined;
    QString method;
    QJsonObject params;
    QJsonValue result;
    int errorCode=0; QString errorMessage; QJsonValue errorData;
    QString invalidReason;
};
RpcMessage parseMessage(const QByteArray &line);
QByteArray encodeResult(const QJsonValue &id,const QJsonValue &result);
QByteArray encodeError(const QJsonValue &id,int code,const QString &message,const QJsonValue &data={});
QByteArray encodeNotification(const QString &method,const QJsonObject &params);
QByteArray encodeRequest(const QJsonValue &id,const QString &method,const QJsonObject &params);
class LineReader {
public:
    static constexpr qsizetype MaxLine=16*1024*1024;
    void append(const QByteArray &bytes);
    bool next(QByteArray *line,QString *error);
private:
    QByteArray buffer; bool first=true; bool discarding=false;
};
}

#include "agentlog.h"
#include <QJsonDocument>
void AgentLog::append(const QString &tool,const QJsonObject &args,const QString &outcome,qint64 milliseconds)
{
    const auto summary=QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact));
    ++rowsRevision;
    rows.append({QDateTime::currentDateTimeUtc().addMSecs(-milliseconds),tool,
                 summary.size()>80?summary.left(79)+QChar(0x2026):summary,outcome,milliseconds});
    if(rows.size()>500) rows.remove(0,rows.size()-500);
}
QString AgentLog::status() const
{ return client.isEmpty()?"disconnected":paused?"paused":(activeCalls>0 || jobActive)?"working":"connected"; }

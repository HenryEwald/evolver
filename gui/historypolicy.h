#pragma once
#include "commandhistory.h"
#include <QJsonObject>

namespace HistoryPolicy {
enum Mode { Ignore,Replay,Save,Boundary };
struct Decision { Mode mode; QString command; };
Decision decide(const CommandHistory::Record &,bool single,bool live,
                const QJsonObject &before,const QJsonObject &after);
QString replayCommand(const QString &,const QJsonObject &);
bool matches(const QJsonValue &,const QJsonValue &,QString key={});
}

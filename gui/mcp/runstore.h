#pragma once
#include "policy.h"
#include <QJsonObject>
#include <QDateTime>
#include <QStringList>
#include <functional>
#include <optional>
namespace Mcp {
struct RunRecord { QString id,time,target,kind,designSha256,paramsJson,engineBuild,schedule,coefficient,energy,status,replay; bool converged=false; };
struct RunRecovery { QString reason; QDateTime now,endedBefore; QStringList activity,evidence; bool legacyOwnerExited=false; std::function<bool(qint64)> alive; };
bool processAlive(qint64 pid);
class RunStore {
public:
    explicit RunStore(QString projectDirectory);
    QString create(const QString &kind,QString *folder);
    void markReplayLive(const QString &id);
    static void markLiveRunsInterrupted();
    static QString cacheKey(const QByteArray &datafile,const QJsonObject &params,const QString &engineBuild,const QString &schedule);
    std::optional<RunRecord> findCached(const QString &key) const;
    // Current replay verdict of a run: status.json joined with its latest ledger row (N5).
    QJsonObject replayEvidence(const RunRecord &) const;
    bool append(const RunRecord &,QString *error);
    bool appendUsage(const QString &tool,const QString &session,double seconds,QString *error);
    QVector<RunRecord> query(const QString &target,const QString &kind,int last) const;
    QString artifactPath(const QString &id,const QString &name) const;
    bool writeArtifact(const QString &id,const QString &name,const QByteArray &,bool overwrite=false);
    bool appendArtifact(const QString &id,const QString &name,const QByteArray &,qint64 reserveBytes=0);
    std::optional<QJsonObject> readJson(const QString &id,const QString &name) const;
    QString artifactHash(const QString &id,const QString &name) const;
    bool copyArtifact(const QString &id,const QString &name,const QString &source);
    double recordedSeconds() const;
    std::optional<QJsonObject> recoverInterrupted(const QString &id,const RunRecovery &,QString *error);
    QString error() const { return diagnostic; }
    double diskGb=2;
private:
    QString project; Policy paths; mutable QString diagnostic;
    QVector<RunRecord> readLedger() const;
    double usageSeconds() const;
    std::optional<QByteArray> read(const QString &) const;
    bool write(const QString &,const QByteArray &,bool overwrite);
    bool room(const QString &,qint64 bytes) const;
};
}

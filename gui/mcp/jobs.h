#pragma once
#include "toolregistry.h"
#include <QDateTime>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <QElapsedTimer>
#include <memory>
namespace Mcp {
struct JobRecord { QString id,kind,session,state; double progress=0,total=0; QString message; QJsonObject result; QDateTime started,finished; };
bool jobTerminal(const QString &state);
QJsonObject jobJson(const JobRecord &,bool result=false);
QJsonObject jobSchema();
class JobManager;
class JobHandle {
public:
    std::function<double()> engineSeconds;
    void setProgress(double p,double total,const QString &message);
    const QString &id() const { return record.id; }
    bool cancelled() const { return cancelRequested; }
    bool budgetCancelled() const { return cancelRequested && record.result.value("kind")=="over_budget"; }
    void setCancelHandler(std::function<void()> handler);
    void finish(const QJsonObject &result);
    void fail(const QString &error,const QJsonObject &details={});
    double elapsedSeconds() const { return clock.isValid()?(jobTerminal(record.state)?elapsedMs:clock.elapsed())/1000.0:0; }
private:
    friend class JobManager;
    JobRecord record; bool cancelRequested=false;
    std::function<void()> cancelHook;
    QMap<int,std::function<void(JobRecord)>> waiters;
    QElapsedTimer clock; qint64 elapsedMs=0;
    void complete(const QString &,const QJsonObject &);
};
class JobManager:public QObject {
public:
    explicit JobManager(QObject *parent=nullptr);
    ~JobManager() override;
    QString start(const QString &kind,const QString &session,std::function<void(JobHandle &)> body);
    std::optional<JobRecord> status(const QString &id) const;
    void wait(const QString &id,int timeoutMs,std::function<void(JobRecord)> done);
    bool cancel(const QString &id);
    void cancelAll();
    QString current() const;
    double runtimeSeconds() const;
    double sweepBalance() const;
    double hourBudget=6;
    double previousSeconds=0; // durable run time loaded when the project host starts
private:
    QMap<QString,std::shared_ptr<JobHandle>> records; int next=1,nextWaiter=1; QTimer budgetTimer;
};
void registerJobTools(ToolRegistry &,JobManager &);
}

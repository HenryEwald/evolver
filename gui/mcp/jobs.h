#pragma once
#include "toolregistry.h"
#include <QDateTime>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <QElapsedTimer>
#include <memory>
#include <optional>
namespace Mcp {
struct JobRecord { QString id,kind,session,state; double progress=0,total=0; QString message; QJsonObject result; QDateTime started,finished;
    // B5: total is 0 unless the number of units is known before the job starts.
    // An attempt cap is a limit, not a total. remaining is an estimate and is
    // set only for a bounded schedule with at least one finished unit.
    QString stage; double elapsed=0,idle=0; std::optional<double> remaining; };
QString durationText(double seconds);
QString jobTiming(const JobRecord &); // stage, elapsed time, last progress and any estimate, one per line
bool jobTerminal(const QString &state);
QJsonObject jobJson(const JobRecord &,bool result=false);
QJsonObject jobSchema();
class JobManager;
class JobHandle {
public:
    std::function<double()> engineSeconds;
    std::function<int()> shutdownEngines; // engines a running sweep must still close
    // idle: seconds since the reported work last advanced.
    void setProgress(double p,double total,const QString &message,double idle=0);
    void touch() { progressAt=elapsedSeconds(); }
    void setStage(const QString &stage);
    // An outer bounded schedule keeps its own count while an adaptive inner
    // step reports with total 0.
    void holdProgress(double p,double total,const QString &message);
    // Units this job finished and units it still has to run. Never call this
    // for an adaptive search.
    void setSchedule(int finished,int left);
    // Bytes of engine output; growth counts as progress.
    void watchOutput(std::function<qint64()> bytes) { outputs.append(std::move(bytes)); }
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
    QVector<std::function<qint64()>> outputs; qint64 outputBytes=0; double progressAt=0;
    QString outer; double outerDone=0,outerTotal=0;
    int unitsDone=0,unitsLeft=0; double unitsAt=0;
    JobRecord snapshot() const;
    void pollOutput();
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
    QMap<QString,std::shared_ptr<JobHandle>> records; int next=1,nextWaiter=1; QTimer budgetTimer,outputTimer;
};
void registerJobTools(ToolRegistry &,JobManager &);
}

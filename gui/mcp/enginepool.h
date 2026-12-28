#pragma once
#include "headlessworkspace.h"
#include <QSet>
#include <algorithm>
namespace Mcp {
class EnginePool:public QObject {
public:
    EnginePool(QString enginePath,QString workingDirectory,Policy &policy);
    EnginePool(Policy &,std::function<HeadlessWorkspace*()> launcher); // test-only injection
    ~EnginePool() override;
    // An interactive session takes the thread setting. Every other engine runs
    // -p1 unless its job asks for a count.
    HeadlessWorkspace *acquire(QString *why,QString *pinnedBuild=nullptr,bool interactive=false,int threads=0);
    bool matchesBuild(const QString &build) const;
    QString build() const; // SHA-256 of the engine file, empty when unreadable
    // `done` runs once the engine has ended and its slot is free.
    void release(HeadlessWorkspace *,std::function<void()> done={});
    bool reserveProcess(QString *why);
    void releaseProcess() { if(processes>0) --processes; }
    int inUse() const { return active.size(); }
    int available() const { return std::max(0,int(policy.budget.engines-active.size()-closing.size()-processes)); }
    bool settling() const { return !closing.isEmpty(); } // an engine is on its way out
private:
    Policy &policy;
    QString executablePath;
    std::function<HeadlessWorkspace*()> launcher;
    QSet<HeadlessWorkspace*> active,closing;
    int processes=0,launchThreads=1;
};
}

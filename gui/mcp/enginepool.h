#pragma once
#include "headlessworkspace.h"
#include <QSet>
namespace Mcp {
class EnginePool:public QObject {
public:
    EnginePool(QString enginePath,QString workingDirectory,Policy &policy);
    EnginePool(Policy &,std::function<HeadlessWorkspace*()> launcher); // test-only injection
    ~EnginePool() override;
    HeadlessWorkspace *acquire(QString *why,QString *pinnedBuild=nullptr);
    bool matchesBuild(const QString &build) const;
    QString build() const; // SHA-256 of the engine file, empty when unreadable
    void release(HeadlessWorkspace *);
    bool reserveProcess(QString *why);
    void releaseProcess() { if(processes>0) --processes; }
    int inUse() const { return active.size(); }
private:
    Policy &policy;
    QString executablePath;
    std::function<HeadlessWorkspace*()> launcher;
    QSet<HeadlessWorkspace*> active,closing;
    int processes=0;
};
}

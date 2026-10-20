#pragma once
#include "headlessworkspace.h"
#include <QSet>
namespace Mcp {
class EnginePool:public QObject {
public:
    EnginePool(QString enginePath,QString workingDirectory,Policy &policy);
    EnginePool(Policy &,std::function<HeadlessWorkspace*()> launcher); // test-only injection
    ~EnginePool() override;
    HeadlessWorkspace *acquire(QString *why);
    void release(HeadlessWorkspace *);
    int inUse() const { return active.size(); }
private:
    Policy &policy;
    std::function<HeadlessWorkspace*()> launcher;
    QSet<HeadlessWorkspace*> active,closing;
};
}

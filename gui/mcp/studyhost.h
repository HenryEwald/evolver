#pragma once
// S4 step 1: the private MCP host a desktop study panel runs its solves
// through. One host per isolated run context: it owns its own policy, tool
// catalog, engine pool, sessions and jobs, and shares none of them. The
// caller passes the project root, the engine executable and the budget
// explicitly; the host never reads the active desktop model.
#include "policy.h"
#include "toolregistry.h"
#include "enginepool.h"
#include "sessions.h"
#include "jobs.h"
#include <QString>

namespace Mcp {
class StudyHost {
public:
    StudyHost(const QString &enginePath,const QString &root,const Budget &budget);
    ~StudyHost();   // cancels this host's jobs and closes its sessions
    StudyHost(const StudyHost &)=delete;
    StudyHost &operator=(const StudyHost &)=delete;
    // Preferences may change during a session; a study reads them again
    // before each run. Applies the budget and the job-hour limit together.
    void setBudget(const Budget &);

    Policy policy; ToolRegistry tools; ResourceRegistry resources;
    EnginePool pool; SessionManager sessions; JobManager jobs;
};
}

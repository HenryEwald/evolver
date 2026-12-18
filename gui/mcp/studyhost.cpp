#include "studyhost.h"
#include "hosttools.h"
#include <QJsonArray>
#include <QJsonObject>

namespace Mcp {
StudyHost::StudyHost(const QString &enginePath,const QString &root,const Budget &budget)
    :pool(enginePath,root,policy),sessions(pool,policy,root)
{
    policy.addRoot(root,true);
    setBudget(budget);
    sessions.setProperty("mcpInteractiveHost",true);
    registerHostTools(tools,resources,sessions,pool,jobs,{});
}

StudyHost::~StudyHost()
{
    jobs.cancelAll();
    for(const auto &v:sessions.listJson()) sessions.close(v.toObject()["session"].toString());
}

void StudyHost::setBudget(const Budget &budget)
{
    policy.budget=budget;
    jobs.hourBudget=budget.jobHours;
}
}

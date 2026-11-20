#include "unit.h"
#include "automationpreferences.h"
#include <QSettings>
#include <QTemporaryDir>
#include <limits>
UNIT_SUITE(automationPreferences)
{
    QTemporaryDir directory; QSettings settings(directory.filePath("automation.ini"),QSettings::IniFormat);
    auto p=readAutomationPreferences(settings); QString why;
    u.check(!p.allowAttach && p.askNewClients && p.askOverBudget && p.askOverwrite && !p.askSolve,"automation defaults require opt-in and mandatory gates");
    u.check(p.projectFolders.isEmpty() && p.budget.jobHours==6 && p.budget.diskGb==2 && p.budget.sweepPoints==200,"default budget and empty allowed folders");
    p.allowAttach=true; u.check(!p.validate(&why) && why.contains("folder"),"enabling without a folder is refused");
    p.projectFolders={"relative"}; u.check(!p.validate(&why),"relative or missing project folder is refused");
    p.projectFolders={directory.path()}; p.budget.engines=3; p.budget.jobHours=1.5; p.budget.diskGb=.25; p.budget.sweepPoints=17; p.askSolve=true;
    u.check(writeAutomationPreferences(settings,p,&why),"valid user configuration saves");
    const auto loaded=readAutomationPreferences(settings);
    u.check(loaded.allowAttach && loaded.projectFolders==p.projectFolders && loaded.askSolve,"attachment,folders and solve preference round trip");
    u.check(loaded.budget.engines==3 && loaded.budget.jobHours==1.5 && loaded.budget.diskGb==.25 && loaded.budget.sweepPoints==17,"all budget fields round trip");
    settings.setValue("automation/askNewClients",false); settings.setValue("automation/askOverBudget",false);
    u.check(readAutomationPreferences(settings).askNewClients && readAutomationPreferences(settings).askOverBudget,"stored values cannot disable mandatory consent/budget gates");
    settings.setValue("automation/jobHours",std::numeric_limits<double>::quiet_NaN()); settings.setValue("automation/diskGb",-2);
    u.check(readAutomationPreferences(settings).budget.jobHours==6 && readAutomationPreferences(settings).budget.diskGb==2,"invalid stored budgets recover to finite defaults");
    p.budget.engines=65; u.check(!writeAutomationPreferences(settings,p,&why),"unsupported engine count is refused before writing");
    p.budget.engines=3; p.budget.jobHours=std::numeric_limits<double>::infinity(); u.check(!p.validate(&why),"nonfinite compute budget is refused");
    u.check(!settings.contains("allowAttach") && settings.contains("automation/allowAttach"),"settings are scoped under automation");
}

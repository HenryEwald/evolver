#include "unit.h"
#include "automationpreferences.h"
#include "assist/consentgate.h"
#include "mcp/toolregistry.h"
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
    // D-258 Task 15: the "Agent may" level.
    p.budget.jobHours=1.5; u.check(readAutomationPreferences(settings).assistConsent=="ask","agent consent defaults to ask");
    p.assistConsent="edit"; u.check(writeAutomationPreferences(settings,p,&why),"edit consent saves");
    { QSettings reopened(directory.filePath("automation.ini"),QSettings::IniFormat);
      u.check(readAutomationPreferences(reopened).assistConsent=="edit" && reopened.value("automation/assistConsent")=="edit","consent persists under automation/assistConsent"); }
    p.assistConsent="always"; u.check(!p.validate(&why) && why.contains("consent"),"unknown consent level is refused before writing");
    settings.setValue("automation/assistConsent","always");
    u.check(readAutomationPreferences(settings).assistConsent=="ask","an invalid stored level falls back to ask, never edit");
}
UNIT_SUITE(consentGate)
{
    using Assist::ConsentGate;
    for(const auto &name:{"engine_command","session_open","design_apply","design_edit","action_run",
                          "viewport_capture","ui_act","design_save","project_create"})
        u.check(Mcp::protectedCall(name,{}),QString("attached change: ")+name);
    for(const auto &name:{"engine_cancel","job_cancel","editor_propose","editor_reveal","state_get","elements_query"})
        u.check(!Mcp::protectedCall(name,{}),QString("no plan: ")+name);
    u.check(Mcp::protectedCall("elements_query",{{"to_file","data.csv"}}),"element export requires consent");
    QString level="explain";
    Mcp::ToolRegistry registry; registry.setEnabledToolsets({"assist"});
    Mcp::ToolSpec read; read.name="ui_snapshot"; read.toolset="assist"; read.readOnly=true; registry.add(read);
    Mcp::ToolSpec write; write.name="ui_act"; write.toolset="assist"; registry.add(write);
    ConsentGate gate([&level] { return level; },ConsentGate::changesFrom(registry));
    const QJsonObject act{{"target","design.plate"},{"action","trigger"}};
    u.check(gate.check("ui_snapshot",{},{}).allowed,"read-only tools pass at every level");
    auto d=gate.check("ui_act",act,{}); u.check(!d.allowed && d.reason.contains("Only explain"),"explain refuses a change with a reason");
    level="ask"; d=gate.check("ui_act",act,{});
    u.check(!d.allowed && d.reason.contains("ui_plan_propose"),"ask without a plan names ui_plan_propose");
    u.check(!gate.check("ui_act",act,"p1").allowed,"ask refuses an unapproved plan");
    gate.approvePlan("p1",{{"ui_act",act},{"ui_act",act}});
    auto changed=act; changed["value"]="1.00";
    u.check(!gate.check("ui_act",changed,"p1").allowed,"extra arguments are not approved");
    u.check(gate.check("ui_act",act,"p1").allowed,"first identical step reserved");
    u.check(gate.hasPlan("p1") && gate.check("ui_act",act,"p1").allowed,"an approved plan step covers its call");
    u.check(!gate.check("ui_act",act,"p1").allowed,"spent steps cannot replay");
    d=gate.check("ui_act",QJsonObject{{"target","design.wall"},{"action","trigger"}},"p1");
    u.check(!d.allowed && d.reason.contains("no approved step"),"a plan does not cover other arguments");
    u.check(!gate.check("engine_command",{},"p1").allowed,"unknown tools count as changing");
    level="edit"; u.check(gate.check("ui_act",act,{}).allowed,"edit allows changes without a plan");
    level="bogus"; u.check(!gate.check("ui_act",act,{}).allowed,"an unknown level counts as ask");
    gate.clearPlans(); level="ask"; u.check(!gate.hasPlan("p1") && !gate.check("ui_act",act,"p1").allowed,"clearPlans forgets approvals");
    gate.setTestMode(true);
    level="explain";
    for (const auto &tool : {"ui_snapshot", "ui_act", "design_edit", "action_run", "engine_command"}) {
        const auto decision=gate.check(tool,act,{});
        u.check(decision.allowed && decision.reason=="test-mode",QString("test mode admits %1 and records its reason").arg(tool));
    }
    gate.setTestMode(false);
    u.check(!gate.check("ui_act",act,{}).allowed,"clearing test mode restores the configured level");
}

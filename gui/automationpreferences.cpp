#include "automationpreferences.h"
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <cmath>
bool validAssistConsent(const QString &level) { return level=="explain" || level=="ask" || level=="edit"; }
bool AutomationPreferences::validate(QString *error) const
{
    error->clear();
    if(!validAssistConsent(assistConsent)) { *error="Agent consent must be explain, ask or edit."; return false; }
    if(budget.engines<1 || budget.engines>64 || budget.sweepPoints<1 || !std::isfinite(budget.jobHours) || budget.jobHours<=0 || !std::isfinite(budget.diskGb) || budget.diskGb<=0) { *error="Budget values must be finite and positive (1..64 engines)."; return false; }
    if(allowAttach && projectFolders.isEmpty()) { *error="Choose an existing project folder before allowing attachment."; return false; }
    if(allowAttach) for(const auto &path:projectFolders) if(!QFileInfo(path).isAbsolute() || !QFileInfo(path).isDir() || QFileInfo(path).canonicalFilePath().isEmpty()) { *error="Project folder must be an existing absolute directory: "+path; return false; }
    return true;
}
AutomationPreferences readAutomationPreferences(QSettings &s)
{
    AutomationPreferences p; s.beginGroup("automation");
    p.allowAttach=s.value("allowAttach",false).toBool(); p.projectFolders=s.value("projectFolders").toStringList();
    p.fixLedger=s.value("fixLedger").toString();
    // An unknown stored level falls back to Ask, never to Edit.
    const auto consent=s.value("assistConsent","ask").toString(); p.assistConsent=validAssistConsent(consent)?consent:QString("ask");
    p.askOverwrite=s.value("askOverwrite",true).toBool(); p.askSolve=s.value("askSolve",false).toBool();
    // MR7/MR8: new-client consent and over-budget permission are mandatory.
    p.askNewClients=true; p.askOverBudget=true;
    p.budget.engines=qBound(1,s.value("engines",p.budget.engines).toInt(),64);
    p.budget.sweepPoints=qBound(1,s.value("sweepPoints",200).toInt(),1000000);
    const double hours=s.value("jobHours",6).toDouble(),disk=s.value("diskGb",2).toDouble();
    p.budget.jobHours=std::isfinite(hours) && hours>0?hours:6;
    p.budget.diskGb=std::isfinite(disk) && disk>0?disk:2;
    s.endGroup(); return p;
}
bool writeAutomationPreferences(QSettings &s,const AutomationPreferences &p,QString *error)
{
    if(!p.validate(error)) return false;
    s.beginGroup("automation");
    s.setValue("allowAttach",p.allowAttach); s.setValue("projectFolders",p.projectFolders);
    if(p.fixLedger.isEmpty()) s.remove("fixLedger"); else s.setValue("fixLedger",p.fixLedger);
    s.setValue("assistConsent",p.assistConsent);
    s.setValue("askNewClients",true); s.setValue("askOverBudget",true);
    s.setValue("askOverwrite",p.askOverwrite); s.setValue("askSolve",p.askSolve);
    s.setValue("engines",p.budget.engines); s.setValue("jobHours",p.budget.jobHours);
    s.setValue("diskGb",p.budget.diskGb); s.setValue("sweepPoints",p.budget.sweepPoints);
    s.endGroup(); s.sync(); if(s.status()!=QSettings::NoError) { *error="Cannot save Automation preferences."; return false; } return true;
}

#pragma once
#include "mcp/policy.h"
#include <QStringList>
class QSettings;
struct AutomationPreferences {
    bool allowAttach=false,askNewClients=true,askOverwrite=true,askOverBudget=true,askSolve=false;
    QStringList projectFolders;
    Mcp::Budget budget=Mcp::defaultBudget();
    bool validate(QString *error) const;
};
AutomationPreferences readAutomationPreferences(QSettings &);
bool writeAutomationPreferences(QSettings &,const AutomationPreferences &,QString *error);

#pragma once
#include "mcp/policy.h"
#include <QStringList>
class QSettings;
struct AutomationPreferences {
    bool allowAttach=false,askNewClients=true,askOverwrite=true,askOverBudget=true,askSolve=false;
    QStringList projectFolders;
    QString fixLedger; // D-258 Task 10: empty is defaultFixLedgerPath()
    QString assistConsent="ask"; // D-258 Task 15: explain|ask|edit
    Mcp::Budget budget=Mcp::defaultBudget();
    bool validate(QString *error) const;
};
AutomationPreferences readAutomationPreferences(QSettings &);
bool writeAutomationPreferences(QSettings &,const AutomationPreferences &,QString *error);
bool validAssistConsent(const QString &level);

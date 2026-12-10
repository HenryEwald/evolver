#pragma once
#include <QString>
class Shell;
void buildAgentDock(Shell &);
// D-258 Task 15: the agent consent level (explain|ask|edit). The setter writes
// it through writeAutomationPreferences and refreshes the Agent dock control.
QString assistConsent(const Shell &);
bool setAssistConsent(Shell &,const QString &level,QString *error);

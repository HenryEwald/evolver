#pragma once
#include "automationpreferences.h"
#include <optional>
class QWidget;
enum class AgentConsent { Deny=0,Once=1,Session=2 };
// assistConsent, when given, shows the "Agent may" level and returns the choice.
AgentConsent askAgentConsent(QWidget *,const QString &client,qint64 relayPid,const QString &project,std::optional<bool> externalProcesses,QString *assistConsent=nullptr);
bool editAutomationPreferences(QWidget *,AutomationPreferences *);

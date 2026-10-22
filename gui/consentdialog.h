#pragma once
#include "automationpreferences.h"
#include <optional>
class QWidget;
enum class AgentConsent { Deny=0,Once=1,Session=2 };
AgentConsent askAgentConsent(QWidget *,const QString &client,qint64 relayPid,const QString &project,std::optional<bool> externalProcesses);
bool editAutomationPreferences(QWidget *,AutomationPreferences *);

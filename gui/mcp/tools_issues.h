#pragma once
#include "toolregistry.h"
namespace Mcp {
class AssistHost;
class SessionManager;
// D-258 Task 10: issue_record and issue_list (toolset core) on the fix ledger.
// The ledger is the SessionManager's "fixLedgerPath" property when set, else
// configuredFixLedgerPath(). Task 16 adds session_summary (core): it posts to
// the host's chat, or with no chat returns the summary text only.
void registerIssueTools(ToolRegistry &, SessionManager &, AssistHost *assist = nullptr);
QString issueLedgerPath(const SessionManager &);
// "agent (<client>)", the session text of the agent's ledger entries.
QString issueSession(const SessionManager &);
}

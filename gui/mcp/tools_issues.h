#pragma once
#include "toolregistry.h"
namespace Mcp {
class SessionManager;
// D-258 Task 10: issue_record and issue_list (toolset core) on the fix ledger.
// The ledger is the SessionManager's "fixLedgerPath" property when set, else
// configuredFixLedgerPath().
void registerIssueTools(ToolRegistry &, SessionManager &);
}

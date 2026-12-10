#pragma once
// D-258 Task 16: the end-of-session summary (plan section 4.7). The agent
// posts it with session_summary; the GUI posts one on Revoke, session_close
// and End chat when the agent did not. Its "Recorded for fixing" section
// lists the fix ledger entries this session reported or saw again since the
// last summary. QtCore only, so the MCP tools and unit tests link it.
#include "assist/fixledger.h"
#include <QHash>
#include <QStringList>

namespace Assist {

class ChatQueue;

// Every entry of the ledger, id to its number of "Seen again" lines.
QHash<QString, int> markLedger(const FixLedger &ledger);
// Entries of `session` that are new since `mark` or were seen again since.
QList<FixEntry> recordedSince(const FixLedger &ledger, const QString &session, const QHash<QString, int> &mark);
// "**Session summary**", the done list (or a line saying the agent reported
// none), the notes, and "**Recorded for fixing**" with one line per entry
// (FIX id, target, observed) or "None".
QString summaryMarkdown(const QStringList &done, const QString &notes, const QList<FixEntry> &recorded);
// An agent reply came after the chat's last summary.
bool agentSinceSummary(const ChatQueue &chat);

}  // namespace Assist

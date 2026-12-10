#include "assist/sessionsummary.h"
#include "assist/chatqueue.h"

namespace Assist {
namespace {
QString oneLine(QString text, int limit)
{
    text = text.simplified();
    return text.size() > limit ? text.left(limit - 1) + QChar(0x2026) : text;
}
}

QHash<QString, int> markLedger(const FixLedger &ledger)
{
    QHash<QString, int> mark;
    for (const auto &e : ledger.entries()) mark.insert(e.id, e.seenAgain.size());
    return mark;
}

QList<FixEntry> recordedSince(const FixLedger &ledger, const QString &session, const QHash<QString, int> &mark)
{
    QList<FixEntry> out;
    for (const auto &e : ledger.forSession(session)) {
        const auto seen = mark.constFind(e.id);
        if (seen == mark.constEnd() || e.seenAgain.size() > *seen) out.append(e);
    }
    return out;
}

QString summaryMarkdown(const QStringList &done, const QString &notes, const QList<FixEntry> &recorded)
{
    QString text = "**Session summary**\n\n";
    if (done.isEmpty()) text += "The agent did not report what was done.\n";
    for (const auto &item : done) text += "- " + oneLine(item, 500) + '\n';
    if (!notes.trimmed().isEmpty()) text += '\n' + notes.trimmed() + '\n';
    text += "\n**Recorded for fixing**\n\n";
    if (recorded.isEmpty()) text += "None\n";
    for (const auto &e : recorded)
        text += "- " + e.id + " `" + oneLine(e.target, 120).replace('`', '\'') + "`: " + oneLine(e.observed, 200) + '\n';
    // A trailing newline after a list renders as an empty bullet.
    return text.trimmed();
}

bool agentSinceSummary(const ChatQueue &chat)
{
    const auto &messages = chat.messages();
    for (int i = messages.size() - 1; i >= 0; --i) {
        if (messages[i].summary) return false;
        if (messages[i].author == "agent") return true;
    }
    return false;
}

}  // namespace Assist

#pragma once
// D-258 Task 13: the chat between the user and the attached agent (plan
// section 4.3). The Agent dock posts user messages with their context; the
// agent takes them with chat_wait and answers with chat_reply. QtCore only,
// so the MCP tools and their unit tests link it without the GUI.
#include "assist/planbook.h"
#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QVector>
#include <functional>
#include <optional>

namespace Assist {

// What the user was looking at when they sent a message. Empty fields are
// left out of the JSON; the user can drop a chip before sending (Task 14).
struct ChatContext
{
    QString workspace, selection, editorFile, lesson, step, fromControl, consent;
    // D-258 Task 19: what Explain error and Find where used add: the engine
    // error {number, kind, message, file?, line?, call_site?, manual?} or the
    // symbol {name, kind, uses[]}.
    QJsonObject error, symbol;
    int editorFrom = -1, editorTo = -1;
    QJsonObject toJson() const;
};

struct ChatMessage
{
    // author is "user", "agent" or "system". An agent message's replyId names
    // its stream: parts with the same replyId build one bubble until final.
    QString id, author, text, replyId;
    ChatContext context;
    QDateTime time;
    bool final = true;
    bool summary = false;  // D-258 Task 16: a "system" session summary
    QJsonObject toJson() const;
};

class ChatQueue : public QObject
{
public:
    static constexpr int TextLimit = 16000, ReplyLimit = 64000, HistoryLimit = 1000;
    explicit ChatQueue(QObject *parent = nullptr);

    // The new message id, or empty when the text is blank or too long.
    QString postUser(const QString &text, const ChatContext &context);
    std::optional<ChatMessage> takeNextUser();
    int unread() const { return pending_.size(); }
    // Starts a reply (empty replyId) or appends a part to the open reply
    // `replyId`. Returns the reply id, or empty with *error set (blank or long
    // text, unknown or final reply, reply longer than ReplyLimit).
    QString postAgent(const QString &text, const QString &replyId, bool final, QString *error = nullptr);
    // A chat_wait is open or ended in the last 30 s.
    bool agentListening() const;
    const QVector<ChatMessage> &messages() const { return messages_; }
    const ChatMessage *find(const QString &id) const;
    // D-258 Task 16: posts a session summary as a "system" message; returns
    // its id (s<n>). ledgerMark is the fix ledger as it was after the last
    // summary (Assist::markLedger), so the next one lists only newer entries.
    QString postSummary(const QString &markdown);
    QHash<QString, int> ledgerMark;
    // D-258 Task 20: the agent's plans; the Chat tab shows the newest as a
    // card. endSession cancels a pending plan and forgets every approval.
    PlanBook plans;
    // D-297 Task 53: the agent's session is over (End chat, Revoke, disconnect):
    // an unsaved lesson_offer is dropped.
    std::function<void()> sessionEnded;

    // Calls done with the next unread user message, at once when one is
    // waiting, or with nothing after ms. A waiter whose call was cancelled
    // is skipped.
    void wait(int ms, std::function<bool()> cancelled, std::function<void(std::optional<ChatMessage>)> done);

    // D-258 Task 14: one chat session per transcript. With transcriptFolder
    // set, every message and reply part is appended as one JSON line to
    // <transcriptFolder>/<session>.jsonl; the session starts with its first
    // message. endSession (End chat) clears the messages and unread queue.
    QString transcriptFolder;
    QString session() const { return session_; }
    QString transcriptPath() const;
    // A non-empty closing summary is posted to the ending transcript and
    // stays on view; the next message starts the new transcript.
    void endSession(const QString &closingSummary = {});

    // The Agent dock (Task 14) listens to these; the attached server sets
    // notifyAgent to send notifications/evolver/chat.
    std::function<void(const ChatMessage &)> messageAdded;
    std::function<void(const QString &replyId)> agentPartUpdated;
    std::function<void(const ChatMessage &, int unread)> notifyAgent;

private:
    struct Waiter
    {
        int serial;
        std::function<bool()> cancelled;
        std::function<void(std::optional<ChatMessage>)> done;
    };
    void append(const ChatMessage &);
    void record(const ChatMessage &, const QString &part);
    QString session_;
    QVector<ChatMessage> messages_;
    QVector<QString> pending_;
    QVector<Waiter> waiters_;
    QElapsedTimer sinceWait_;
    int next_ = 0, nextWaiter_ = 0;
};

}

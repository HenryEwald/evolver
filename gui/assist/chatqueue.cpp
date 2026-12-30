#include "assist/chatqueue.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTimer>
#include <QUuid>

namespace Assist {
namespace {
constexpr qint64 ListeningMs = 30000;

void put(QJsonObject &o, const char *key, const QString &value)
{
    if (!value.isEmpty()) o[key] = value;
}
}

QJsonObject ChatContext::toJson() const
{
    QJsonObject o;
    put(o, "workspace", workspace);
    put(o, "selection", selection);
    put(o, "lesson", lesson);
    put(o, "step", step);
    put(o, "from_control", fromControl);
    if (!error.isEmpty()) o["error"] = error;
    if (!symbol.isEmpty()) o["symbol"] = symbol;
    if (!editorFile.isEmpty()) {
        QJsonObject editor{{"file", editorFile}};
        if (editorFrom >= 0) { editor["from"] = editorFrom; editor["to"] = qMax(editorFrom, editorTo); }
        o["editor"] = editor;
    }
    return o;
}

QJsonObject ChatMessage::toJson() const
{
    QJsonObject o{{"id", id}, {"author", author}, {"text", text}, {"time", time.toUTC().toString(Qt::ISODateWithMs)}};
    if (author == "user") {
        o["context"] = context.toJson();
        o["consent"] = context.consent.isEmpty() ? QStringLiteral("ask") : context.consent;
    }
    if (author == "agent") { o["reply_id"] = replyId; o["final"] = final; }
    if (summary) o["summary"] = true;
    return o;
}

ChatQueue::ChatQueue(QObject *parent) : QObject(parent) {}

QString ChatQueue::transcriptPath() const
{
    if (transcriptFolder.isEmpty() || session_.isEmpty()) return {};
    return QDir(transcriptFolder).filePath(session_ + ".jsonl");
}

void ChatQueue::endSession(const QString &closingSummary)
{
    std::optional<ChatMessage> closing;
    if (!closingSummary.isEmpty()) {
        postSummary(closingSummary);
        closing = messages_.last();
    }
    messages_.clear();
    pending_.clear();
    session_.clear();
    plans.endChat();
    if (sessionEnded) sessionEnded();
    if (closing) messages_.append(*closing);
}

QString ChatQueue::postSummary(const QString &markdown)
{
    ChatMessage m;
    m.id = QString("s%1").arg(++next_);
    m.author = "system";
    m.text = markdown;
    m.summary = true;
    m.time = QDateTime::currentDateTimeUtc();
    append(m);
    return m.id;
}

// One line per message or reply part; a streamed reply is the
// concatenation of its parts' text, in file order.
void ChatQueue::record(const ChatMessage &m, const QString &part)
{
    if (transcriptFolder.isEmpty()) return;
    QJsonObject line = m.toJson();
    line["text"] = part;
    if (!QDir().mkpath(transcriptFolder)) return;
    QFile file(transcriptPath());
    if (file.open(QIODevice::Append))
        file.write(QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n');
}

void ChatQueue::append(const ChatMessage &m)
{
    // The time sorts the transcripts; the random part keeps two chats started
    // in the same millisecond apart, also in two windows (FIX-196).
    if (session_.isEmpty())
        session_ = "chat-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz-")
            + QUuid::createUuid().toString(QUuid::Id128).left(12);
    record(m, m.text);
    messages_.append(m);
    if (messages_.size() > HistoryLimit) messages_.remove(0, messages_.size() - HistoryLimit);
    if (messageAdded) messageAdded(m);
}

const ChatMessage *ChatQueue::find(const QString &id) const
{
    for (const auto &m : messages_)
        if (m.id == id) return &m;
    return nullptr;
}

QString ChatQueue::postUser(const QString &text, const ChatContext &context)
{
    if (text.trimmed().isEmpty() || text.size() > TextLimit) return {};
    ChatMessage m;
    m.id = QString("u%1").arg(++next_);
    m.author = "user";
    m.text = text;
    m.context = context;
    m.time = QDateTime::currentDateTimeUtc();
    append(m);
    // Hand it to the oldest live chat_wait; otherwise it waits unread. The
    // notification is only a hint; chat_wait stays the source of truth.
    bool taken = false;
    while (!taken && !waiters_.isEmpty()) {
        const Waiter w = waiters_.takeFirst();
        if (w.cancelled && w.cancelled()) continue;
        sinceWait_.start();
        w.done(m);
        taken = true;
    }
    if (!taken) pending_.append(m.id);
    if (notifyAgent) notifyAgent(m, pending_.size());
    return m.id;
}

std::optional<ChatMessage> ChatQueue::takeNextUser()
{
    while (!pending_.isEmpty()) {
        // A message that fell out of the history is gone; skip it.
        if (const auto *m = find(pending_.takeFirst())) return *m;
    }
    return std::nullopt;
}

QString ChatQueue::postAgent(const QString &text, const QString &replyId, bool final, QString *error)
{
    auto fail = [error](const QString &why) { if (error) *error = why; return QString(); };
    if (text.isEmpty() || text.size() > TextLimit) return fail("text must be 1 to 16000 characters");
    if (!replyId.isEmpty()) {
        for (int i = messages_.size() - 1; i >= 0; --i) {
            ChatMessage &m = messages_[i];
            if (m.author != "agent" || m.replyId != replyId) continue;
            if (m.final) return fail("reply " + replyId + " is final; start a new reply");
            if (m.text.size() + text.size() > ReplyLimit) return fail("reply " + replyId + " would exceed 64000 characters");
            m.text += text;
            m.final = final;
            record(m, text);
            if (agentPartUpdated) agentPartUpdated(replyId);
            return replyId;
        }
        return fail("unknown reply_id " + replyId + "; omit reply_id to start a reply");
    }
    ChatMessage m;
    m.id = QString("a%1").arg(++next_);
    m.author = "agent";
    m.text = text;
    m.replyId = QString("r%1").arg(next_);
    m.final = final;
    m.time = QDateTime::currentDateTimeUtc();
    append(m);
    return m.replyId;
}

bool ChatQueue::agentListening() const
{
    for (const auto &w : waiters_)
        if (!w.cancelled || !w.cancelled()) return true;
    return sinceWait_.isValid() && sinceWait_.elapsed() < ListeningMs;
}

void ChatQueue::wait(int ms, std::function<bool()> cancelled, std::function<void(std::optional<ChatMessage>)> done)
{
    sinceWait_.start();
    if (auto m = takeNextUser()) { done(m); return; }
    if (ms <= 0) { done(std::nullopt); return; }
    const int serial = ++nextWaiter_;
    waiters_.append({serial, std::move(cancelled), std::move(done)});
    QTimer::singleShot(ms, this, [this, serial] {
        for (int i = 0; i < waiters_.size(); ++i) {
            if (waiters_[i].serial != serial) continue;
            const Waiter w = waiters_.takeAt(i);
            sinceWait_.start();
            if (!w.cancelled || !w.cancelled()) w.done(std::nullopt);
            return;
        }
    });
}

}

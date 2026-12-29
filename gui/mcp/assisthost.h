#pragma once
// D-258 Task 12: what the assist tools need from an attached GUI.
//
// The GUI implements this (gui/assist/assisthostimpl.cpp) over the control
// help catalog, the agent overlay and the local manual. The headless host
// has none, and every assist tool then answers "requires an attached GUI
// session". Everything here runs on the GUI thread and changes nothing but
// the overlay.
#include "learn/advice.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <functional>

namespace Assist { class ChatQueue; }
namespace Ide { class ManualIndex; }

namespace Mcp {

class AssistHost
{
public:
    virtual ~AssistHost() = default;
    // {workspace, controls[{id, label, enabled, disabled_reason?, value?,
    // region}], truncated}: exposed controls of the current workspace, at
    // most `limit`, in catalog order.
    virtual QJsonObject snapshot(int limit) = 0;
    virtual bool testMode() const { return false; }
    virtual QJsonObject inventory(int offset, int limit, bool recordMissing)
    {
        Q_UNUSED(offset); Q_UNUSED(limit); Q_UNUSED(recordMissing);
        return {{"error","inventory requires a desktop window"}};
    }
    virtual QJsonObject capture(const QString &target, const QString &theme, bool checks)
    {
        Q_UNUSED(target); Q_UNUSED(theme); Q_UNUSED(checks);
        return {{"error","capture requires a desktop window"}};
    }
    // {entries[catalog entry + where, visible], unknown[]}.
    virtual QJsonObject describe(const QStringList &ids) = 0;
    // {targets[{id, number, visible, where}]}, or {unknown[]} with the
    // overlay unchanged when an id is neither a catalog id nor a dynamic form.
    virtual QJsonObject highlight(const QStringList &ids, bool numbered, int afterMs) = 0;
    // {id, number, visible, where}, or {unknown[]} as for highlight.
    virtual QJsonObject callout(const QString &id, const QString &title, const QString &text,
                                const QString &placement, int afterMs) = 0;
    virtual void clear(int afterMs) = 0;
    // {file, anchor, title, text, truncated} for a keyword, command or
    // "file.htm#anchor"; empty when the manual has no such topic.
    virtual QJsonObject manual(const QString &query, int limit) = 0;
    // D-297 Task 51: the same manual, for learn_search; null when the host has none.
    virtual const Ide::ManualIndex *manualIndex() { return nullptr; }
    // D-258 Task 13: the chat behind chat_wait and chat_reply; null when the
    // host has no chat.
    virtual Assist::ChatQueue *chat() { return nullptr; }
    // D-258 Task 17: the running lesson (Tutorial::Player::agentState:
    // {active:false} when none), the help_used note (false with `why` when
    // no step runs) and the reason the agent may not operate a control during
    // a lesson (empty when it may; ui_act asks before every operation).
    virtual QJsonObject tutorialState() { return {{"active", false}}; }
    virtual bool tutorialNote(const QString &kind, QString *why)
    {
        Q_UNUSED(kind);
        *why = "no lesson is running";
        return false;
    }
    // D-297 Task 50: the lesson the learner is in, from its first card until it
    // is finished or left, and the folder of the user's own tutorials. Empty
    // when there is none.
    virtual QString runningTutorial() const { return {}; }
    virtual QString tutorialLibrary() const { return {}; }
    // D-297 Task 52: which controls the app has now and which values it
    // publishes, for lesson_draft; without a function that is not checked.
    virtual Learn::AdviceApp lessonApp() { return {}; }
    // D-297 Task 53: shows a checked tutorial as a card in the chat, where only
    // the user can start or save it. Returns the offer's id, or empty with `why`.
    // tutorialState then has `offer`.
    virtual QString offerLesson(Learn::Draft &draft, const QStringList &basedOn, const QString &note, QString *why)
    {
        Q_UNUSED(draft); Q_UNUSED(basedOn); Q_UNUSED(note);
        *why = "requires an attached GUI session";
        return {};
    }
    virtual QString lessonGuard(const QString &id) { Q_UNUSED(id); return {}; }
    // D-258 Task 18: the Editor (gui/assist/editorassist.h has the replies).
    // Each returns {error} when it refuses; the default host has no Editor.
    virtual QJsonObject editorGet(const QString &path, int from, int to, int limit)
    {
        Q_UNUSED(path); Q_UNUSED(from); Q_UNUSED(to); Q_UNUSED(limit);
        return {{"error", "the Editor is not available"}};
    }
    virtual QJsonObject editorOutline(const QString &path, int depth, int limit)
    {
        Q_UNUSED(path); Q_UNUSED(depth); Q_UNUSED(limit);
        return {{"error", "the Editor is not available"}};
    }
    virtual QJsonObject editorMark(const QString &path, const QJsonArray &marks)
    {
        Q_UNUSED(path); Q_UNUSED(marks);
        return {{"error", "the Editor is not available"}};
    }
    virtual QJsonObject editorReveal(const QString &path, int line, int column)
    {
        Q_UNUSED(path); Q_UNUSED(line); Q_UNUSED(column);
        return {{"error", "the Editor is not available"}};
    }
    // D-258 Task 19: editor_propose shows an inline diff ({proposal_id, ...})
    // and editorProposal reads the user's choice; text changes only on Accept.
    virtual QJsonObject editorPropose(const QString &path, int from, int to, const QString &replacement, const QString &reason)
    {
        Q_UNUSED(path); Q_UNUSED(from); Q_UNUSED(to); Q_UNUSED(replacement); Q_UNUSED(reason);
        return {{"error", "the Editor is not available"}};
    }
    virtual QJsonObject editorProposal(const QString &id)
    {
        Q_UNUSED(id);
        return {{"error", "the Editor is not available"}};
    }
    // D-258 Task 21: ui_act, after the tool checked the consent gate and the
    // lesson guard (gui/assist/agentdrive.h). done gets {target, action,
    // value?, where, pointer} or {error}, after the ghost pointer arrives.
    virtual void act(const QJsonObject &args, std::function<void(QJsonObject)> done, std::function<bool()> )
    {
        Q_UNUSED(args);
        done({{"error", "operating controls needs the desktop window"}});
    }
};

}

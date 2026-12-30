#pragma once
// D-258 Task 14: the Agent dock's Chat tab over Shell::chat (plan section
// 4.3). Bubbles render the agent's markdown; evolver-target: links ring the
// control in the agent overlay and evolver-line: links open the Editor.
#include <QString>
#include <functional>

class QWidget;
class Shell;

namespace Assist {
struct ChatContext;
QWidget *buildChatPanel(Shell &);
// Ask agent on a help card: show the Chat tab with that control as context.
// `text` goes into the message box, after any draft; the user sends it.
void askAgentAbout(Shell &, const QString &helpId, const QString &text = {});
// D-258 Task 17: Ask agent on the coach card or the Lesson panel: the Chat
// tab with the running lesson and its current step as context.
void askAgentAboutLesson(Shell &);
// D-258 Task 19: posts `text` as the user's message at once, with the
// context the Chat tab would gather, changed by `adjust`, and shows the Chat
// tab. Empty when there is no chat or the text is blank or too long.
QString postToAgent(Shell &, const QString &text, const std::function<void(ChatContext &)> &adjust = {});
// The handler behind a bubble link; false for a link it does not know.
bool openChatLink(Shell &, const QString &url);
// D-258 Task 16: the summary Evolver posts on `event` (Revoke, session_close,
// End chat) when the agent replied, or recorded fix ledger entries, after the
// last summary; empty otherwise. It marks the ledger for the next summary.
QString automaticSummary(Shell &, const QString &event);
void postAutomaticSummary(Shell &, const QString &event);
}

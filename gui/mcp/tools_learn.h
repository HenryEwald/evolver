#pragma once
// D-297 Task 51: Learn for agents, the tools. learn_search finds tutorials,
// controls and manual sections by the same search as the Learn window. It is in
// the core toolset, because it also works without the desktop app.
//
// Task 52: lesson_draft runs the maker's checks on a lesson an agent wrote. It
// stores and shows nothing.
//
// Task 53: lesson_offer checks it again and shows it on a card in the chat.
#include <QJsonObject>
#include <QString>

namespace Learn { class Draft; }

namespace Mcp {
class AssistHost;
class ToolRegistry;

constexpr int LearnSearchMatches = 8, LearnSearchBytes = 4096;

constexpr int AgentLessonBytes = 64 * 1024, AgentFiles = 4, AgentFileBytes = 256 * 1024, AgentProblems = 30, AgentNote = 300, AgentBasedOn = 5;

// The draft of an agent's lesson: `lesson` as the format has it, but `practice`
// may also be the id of a bundled tutorial, whose practice file it then uses, or
// "own"; `files` is name to text. Empty when it was read. Otherwise the reason:
// `refused` for a lesson or file over a limit or one that can start another
// program, and not for steps that cannot be read. It reads no other file.
QString agentDraft(const QJsonObject &lesson, const QJsonObject &files, Learn::Draft *draft, bool *refused);

// `assist` is null without a desktop window; it must outlive the registry.
// `docRoot` holds the manual, read at the first search that needs it.
void registerLearnTools(ToolRegistry &, AssistHost *assist, const QString &docRoot);
}

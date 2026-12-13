#pragma once
// D-258 Task 21: ui_act in the GUI (plan section 4.4). The tool has already
// checked the consent gate and the lesson guard; this resolves the catalog
// target, moves the ghost pointer to it and operates it through its own
// path: an ActionSpec through Shell::runAction with origin "agent" (so an
// engine command reaches Shell::dispatch tagged agent), a button by click or
// its QAction, a spin box by setValue then editingFinished, a line edit by
// setText then returnPressed, a combo box by setCurrentIndex, or the
// workspace switch. It reads the value back afterwards.
//
// Design operations of one plan run inside one
// QUndoStack::beginMacro("Agent: <plan title>"), ended after the plan's last
// ui_act step, when another plan runs, or after a minute without steps. Esc
// and the Agent dock's Stop end the macro and undo it, and the plan's later
// steps are refused.
#include <QJsonObject>
#include <QString>
#include <functional>

class Shell;

namespace Assist {
class GhostPointer;

// args {target, action, value?, plan_id?}. done gets {target, action, value?
// (read back), where, pointer} or {error}.
void uiAct(Shell &, const QJsonObject &args, std::function<void(QJsonObject)> done, std::function<bool()> current);
// A plan's macro is open or the pointer is on its way.
bool agentRunActive(Shell &);
// Esc or Stop: see above. `why` goes to a step that is waiting.
void stopAgentRun(Shell &, const QString &why);
// For verification; null before the first ui_act.
GhostPointer *ghostPointer(Shell &);
}  // namespace Assist

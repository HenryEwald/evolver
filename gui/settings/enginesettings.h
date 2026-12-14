#pragma once
// D-275 Task 12: engine rows of the settings registry. The engine owns these
// values: the adapter reads what the engine already publishes in its state
// values and builds the same command the Evolution or Display panel control
// sends. Every command leaves through Shell::dispatch (D-031).
#include "settings/settingspec.h"
#include "actions.h"
#include <QJsonObject>
#include <QVariant>

class Shell;

namespace Settings {
namespace EngineSettings {

// The published value of an Engine row: a bool for Bool rows, the engine's
// exact text for Real, Int and Choice rows. Null when the engine publishes no
// value at spec.statePath (or the row has no state path).
QVariant published(const Spec &,const QJsonObject &state);

// The Evolution panel's "No change" rule: a typed value equal to the published
// text, character for character, is already set at published precision.
bool samePublished(const QString &text,const QString &published);

// The text a value contributes to the action's parameter: on/off for a Bool,
// otherwise the value as typed.
QString valueText(const Spec &,const QVariant &value);

// The command that sets this row to `value`, or an empty command with `error`
// set: when the value equals the published value at published precision, when
// a show_trans flip has no published value to flip from, or when the action
// can only set the opposite value. `capability` is always filled.
Actions::Preparation prepare(const Spec &,const QVariant &value,const QJsonObject &state,bool haveState);

// Task 17: the command chip text, the command that sets this row to `value`
// as the page control writes it. Unlike prepare() it ignores the "No change"
// rule and the action's availability, so the chip shows the command for the
// shown value at all times. Empty when no command reaches `value`: a
// show_trans flip whose published value already equals it or is unknown, or
// a one-way action (approx_curv off) asked for the other value.
QString command(const Spec &,const QVariant &value,const QJsonObject &state);

// Send through Shell::dispatch with origin "Settings". Returns false with a
// note, sending nothing, when the action is unavailable, the engine is busy or
// waiting at a prompt, or prepare() gives no command.
bool send(Shell &,const Spec &,const QVariant &value,QString *note);

} // namespace EngineSettings
} // namespace Settings

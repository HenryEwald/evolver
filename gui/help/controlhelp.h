#pragma once
// D-258 Task 1: the control help catalog.
//
// One long help entry per control id (plan section 4.1). The hover card, F1,
// the coverage dialog and the agent's ui_describe tool all read this catalog;
// ActionSpec.summary and ParamSpec.help stay the short texts. The schema is
// gui/help/controls.schema.json and the loader enforces the same rules:
// unknown fields, duplicate ids and empty required strings are errors.
#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace Help {

struct Input { QString name, unit, range, meaning; };

struct Entry {
    QString id, object, workspace, title, shortText, what, how, when,
            command, shortcut, undo, manual, act, since;
    QList<Input> inputs;
    QStringList effects, related, sources;
};

// Parses a catalog document. On failure returns false and sets `error` to a
// message naming the entry id (or index) and the field.
bool load(const QByteArray &json, QList<Entry> *out, QString *error);
// The compiled-in catalog (:/help/controls.json), loaded once. Empty when the
// resource fails to load; the reason is logged with qWarning.
const QList<Entry> &catalog();
const Entry *find(const QString &id);
// The entry whose `object` is this Qt object name or ActionSpec id.
const Entry *findByObject(const QString &objectOrActionId);
// FIX-068: widgets whose object name carries a generated id (one field per
// fluid pair, wall and fluid) name their shared catalog object in this
// dynamic property. The help filter and the agent overlay honour it after the
// object name.
constexpr const char *HelpObjectProperty = "helpObject";
// FIX-477: `how` of a control in a dialog or form starts with the way to open
// it: "Press F2 on a name in the Editor to open the Rename preview dialog."
// Returns the name after "to open the" in that sentence, or an empty string.
QString opens(const Entry &);
// The JSON form of an entry, with the schema's field names (ui_describe).
QJsonObject toJson(const Entry &);

// Task 3: `short` is the tooltip text, at most this many characters. It is
// written for the control and need not equal ActionSpec.summary.
constexpr int ShortLimit = 80;
// Why an entry is not finished: "what", "how" or "sources" still hold TODO,
// or "short" is over ShortLimit. Empty for a complete entry. The lint holds
// workspaces listed in gui/help/complete-workspaces.txt to an empty list.
QStringList incompleteReasons(const Entry &);

}

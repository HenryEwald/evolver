#include "help/controlhelp.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <QtDebug>
#include <QRegularExpression>

namespace Help {
namespace {

const QStringList kWorkspaces{"evolve","design","editor","research","global"};
const QStringList kActs{"trigger","set","toggle","select"};
const QStringList kEffects{"mesh","history","design","file","none"};
const QStringList kUndo{"design-stack","engine-checkpoint","none"};
const QStringList kEntryFields{"id","object","workspace","title","short","what","how",
    "when","inputs","command","shortcut","effects","undo","related","manual","sources",
    "act","since"};
const QStringList kInputFields{"name","unit","range","meaning"};

struct Reader {
    QString where; // "entry <id>" or "entry #n"
    QString *error;
    QString prefix; // "inputs[n]." while reading an input
    bool fail(const QString &field, const QString &why) {
        if (error) *error = QStringLiteral("%1, field '%2%3': %4").arg(where, prefix, field, why);
        return false;
    }
    bool string(const QJsonObject &o, const QString &field, bool required, QString *out) {
        const QJsonValue v = o.value(field);
        if (v.isUndefined()) {
            if (required) return fail(field, QStringLiteral("required field is missing"));
            return true;
        }
        if (!v.isString()) return fail(field, QStringLiteral("must be a string"));
        *out = v.toString();
        if (required && out->trimmed().isEmpty()) return fail(field, QStringLiteral("must not be empty"));
        return true;
    }
    bool oneOf(const QString &field, const QString &value, const QStringList &allowed) {
        if (value.isEmpty() || allowed.contains(value)) return true;
        return fail(field, QStringLiteral("'%1' is not one of %2").arg(value, allowed.join(", ")));
    }
    bool strings(const QJsonObject &o, const QString &field, bool required,
                 const QStringList &allowed, QStringList *out) {
        const QJsonValue v = o.value(field);
        if (v.isUndefined()) {
            if (required) return fail(field, QStringLiteral("required field is missing"));
            return true;
        }
        if (!v.isArray()) return fail(field, QStringLiteral("must be an array of strings"));
        for (const QJsonValue &item : v.toArray()) {
            if (!item.isString() || item.toString().trimmed().isEmpty())
                return fail(field, QStringLiteral("items must be non-empty strings"));
            const QString s = item.toString();
            if (!allowed.isEmpty() && !allowed.contains(s))
                return fail(field, QStringLiteral("'%1' is not one of %2").arg(s, allowed.join(", ")));
            if (out->contains(s)) return fail(field, QStringLiteral("'%1' is listed twice").arg(s));
            out->append(s);
        }
        if (required && out->isEmpty()) return fail(field, QStringLiteral("must not be empty"));
        return true;
    }
    bool unknown(const QJsonObject &o, const QStringList &known) {
        for (auto it = o.begin(); it != o.end(); ++it)
            if (!known.contains(it.key()))
                return fail(it.key(), QStringLiteral("unknown field"));
        return true;
    }
};

bool readEntry(const QJsonObject &o, Reader &r, Entry *e)
{
    if (!r.unknown(o, kEntryFields)) return false;
    if (!r.string(o, "object", true, &e->object)
        || !r.string(o, "workspace", true, &e->workspace)
        || !r.oneOf("workspace", e->workspace, kWorkspaces)
        || !r.string(o, "title", true, &e->title)
        || !r.string(o, "short", true, &e->shortText)
        || !r.string(o, "what", true, &e->what)
        || !r.string(o, "how", false, &e->how)
        || !r.string(o, "when", false, &e->when)
        || !r.string(o, "command", false, &e->command)
        || !r.string(o, "shortcut", false, &e->shortcut)
        || !r.string(o, "undo", false, &e->undo)
        || !r.oneOf("undo", e->undo, kUndo)
        || !r.string(o, "manual", false, &e->manual)
        || !r.string(o, "act", false, &e->act)
        || !r.oneOf("act", e->act, kActs)
        || !r.string(o, "since", false, &e->since)
        || !r.strings(o, "effects", false, kEffects, &e->effects)
        || !r.strings(o, "related", false, {}, &e->related)
        || !r.strings(o, "sources", true, {}, &e->sources))
        return false;
    const QJsonValue inputs = o.value("inputs");
    if (inputs.isUndefined()) return true;
    if (!inputs.isArray()) return r.fail("inputs", QStringLiteral("must be an array of objects"));
    int n = 0;
    for (const QJsonValue &v : inputs.toArray()) {
        if (!v.isObject()) return r.fail(QStringLiteral("inputs[%1]").arg(n), QStringLiteral("must be an object"));
        r.prefix = QStringLiteral("inputs[%1].").arg(n++);
        const QJsonObject io = v.toObject();
        Input in;
        if (!r.unknown(io, kInputFields)
            || !r.string(io, "name", true, &in.name)
            || !r.string(io, "unit", false, &in.unit)
            || !r.string(io, "range", false, &in.range)
            || !r.string(io, "meaning", false, &in.meaning))
            return false;
        e->inputs.append(in);
    }
    r.prefix.clear();
    return true;
}

} // namespace

bool load(const QByteArray &json, QList<Entry> *out, QString *error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    auto fail = [&](const QString &why) { if (error) *error = why; return false; };
    if (pe.error != QJsonParseError::NoError)
        return fail(QStringLiteral("JSON parse error at offset %1: %2").arg(pe.offset).arg(pe.errorString()));
    if (!doc.isObject()) return fail(QStringLiteral("catalog must be a JSON object"));
    const QJsonObject root = doc.object();
    for (auto it = root.begin(); it != root.end(); ++it)
        if (it.key() != "format_version" && it.key() != "entries")
            return fail(QStringLiteral("catalog, field '%1': unknown field").arg(it.key()));
    if (root.value("format_version").toInt(-1) != 1 || !root.value("format_version").isDouble())
        return fail(QStringLiteral("catalog, field 'format_version': must be 1"));
    if (!root.value("entries").isArray())
        return fail(QStringLiteral("catalog, field 'entries': must be an array"));
    QList<Entry> entries;
    QSet<QString> ids;
    int index = 0;
    for (const QJsonValue &v : root.value("entries").toArray()) {
        Reader r{QStringLiteral("entry #%1").arg(index++), error, QString()};
        if (!v.isObject()) return r.fail("entry", QStringLiteral("must be an object"));
        const QJsonObject o = v.toObject();
        Entry e;
        if (!r.string(o, "id", true, &e.id)) return false;
        r.where = QStringLiteral("entry '%1'").arg(e.id);
        if (ids.contains(e.id)) return r.fail("id", QStringLiteral("duplicate id"));
        ids.insert(e.id);
        if (!readEntry(o, r, &e)) return false;
        entries.append(e);
    }
    if (out) *out = entries;
    return true;
}

const QList<Entry> &catalog()
{
    static const QList<Entry> entries = [] {
        QList<Entry> list;
        QFile f(QStringLiteral(":/help/controls.json"));
        QString error;
        if (!f.open(QIODevice::ReadOnly))
            qWarning("control help: cannot open :/help/controls.json");
        else if (!load(f.readAll(), &list, &error))
            qWarning("control help: %s", qPrintable(error));
        return list;
    }();
    return entries;
}

const Entry *find(const QString &id)
{
    for (const Entry &e : catalog())
        if (e.id == id) return &e;
    return nullptr;
}

const Entry *findByObject(const QString &objectOrActionId)
{
    if (objectOrActionId.isEmpty()) return nullptr;
    for (const Entry &e : catalog())
        if (e.object == objectOrActionId) return &e;
    return nullptr;
}

QString opens(const Entry &e)
{
    static const QRegularExpression way("^(?:Press|Choose) [^.]+ to open the ([A-Z][\\w -]* (?:dialog|window|form|tab))\\.(?: |$)");
    return way.match(e.how).captured(1);
}

QJsonObject toJson(const Entry &e)
{
    QJsonObject o{{"id",e.id},{"object",e.object},{"workspace",e.workspace},
                  {"title",e.title},{"short",e.shortText},{"what",e.what}};
    auto put = [&](const char *key, const QString &value) { if (!value.isEmpty()) o.insert(key, value); };
    auto putList = [&](const char *key, const QStringList &value) {
        if (!value.isEmpty()) o.insert(key, QJsonArray::fromStringList(value)); };
    put("how",e.how); put("when",e.when); put("command",e.command); put("shortcut",e.shortcut);
    put("undo",e.undo); put("manual",e.manual); put("act",e.act); put("since",e.since);
    putList("effects",e.effects); putList("related",e.related); putList("sources",e.sources);
    if (!e.inputs.isEmpty()) {
        QJsonArray inputs;
        for (const Input &in : e.inputs) {
            QJsonObject io{{"name",in.name}};
            if (!in.unit.isEmpty()) io.insert("unit",in.unit);
            if (!in.range.isEmpty()) io.insert("range",in.range);
            if (!in.meaning.isEmpty()) io.insert("meaning",in.meaning);
            inputs.append(io);
        }
        o.insert("inputs",inputs);
    }
    return o;
}

QStringList incompleteReasons(const Entry &e)
{
    QStringList why;
    if (e.what.contains("TODO")) why << "what";
    if (e.how.contains("TODO")) why << "how";
    if (e.sources.isEmpty() || e.sources.join('\n').contains("TODO")) why << "sources";
    if (e.shortText.size() > ShortLimit) why << "short";
    return why;
}

}

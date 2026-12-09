// D-258 Task 1: control help catalog loader and lookups.
#include "unit.h"
#include "help/controlhelp.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

QJsonObject minimalEntry(const QString &id)
{
    return {{"id",id},{"object","obj." + id},{"workspace","evolve"},{"title","T"},
            {"short","S"},{"what","W"},{"sources",QJsonArray{"doc/single.htm#r"}}};
}

QByteArray catalogOf(const QJsonArray &entries)
{
    return QJsonDocument(QJsonObject{{"format_version",1},{"entries",entries}}).toJson();
}

bool fails(const QByteArray &json, const QString &needle, QString *got = nullptr)
{
    QList<Help::Entry> out;
    QString error;
    const bool ok = Help::load(json, &out, &error);
    if (got) *got = error;
    return !ok && error.contains(needle);
}

} // namespace

UNIT_SUITE(controlHelp)
{
    // Load success with every field.
    QJsonObject full = minimalEntry("a");
    full.insert("how","H"); full.insert("when","N"); full.insert("command","'r'");
    full.insert("shortcut","Ctrl+R"); full.insert("effects",QJsonArray{"mesh","history"});
    full.insert("undo","engine-checkpoint"); full.insert("related",QJsonArray{"b"});
    full.insert("manual","single.htm#r"); full.insert("act","trigger"); full.insert("since","D-258");
    full.insert("inputs",QJsonArray{QJsonObject{{"name","Iterations"},{"unit","count"},
                                                {"range","1-10"},{"meaning","M"}}});
    QList<Help::Entry> out;
    QString error;
    u.check(Help::load(catalogOf({full, minimalEntry("b")}), &out, &error) && out.size()==2,
            "full and minimal entries load: " + error);
    if (out.size()==2) {
        const Help::Entry &e = out[0];
        u.check(e.shortText=="S" && e.command=="'r'" && e.effects==QStringList{"mesh","history"}
                && e.inputs.size()==1 && e.inputs[0].unit=="count" && e.act=="trigger",
                "fields are read");
        const QJsonObject back = Help::toJson(e);
        u.check(back == full, "toJson round-trips every field with schema names");
        u.check(!Help::toJson(out[1]).contains("how"), "toJson omits empty optional fields");
    }

    // Error cases; each names the entry and the field.
    QString got;
    u.check(fails("{", "parse error"), "malformed JSON");
    u.check(fails(QJsonDocument(QJsonObject{{"format_version",2},{"entries",QJsonArray{}}}).toJson(),
                  "format_version"), "wrong format_version");
    u.check(fails(QJsonDocument(QJsonObject{{"format_version",1},{"entries",QJsonArray{}},{"x",1}}).toJson(),
                  "'x': unknown field"), "unknown top-level field");
    u.check(fails(catalogOf({minimalEntry("a"), minimalEntry("a")}), "entry 'a', field 'id': duplicate id"),
            "duplicate id");
    QJsonObject e = minimalEntry("u"); e.insert("colour","red");
    u.check(fails(catalogOf({e}), "entry 'u', field 'colour': unknown field"), "unknown entry field");
    for (const QString &field : {"object","workspace","title","short","what"}) {
        QJsonObject m = minimalEntry("m"); m.insert(field, "  ");
        u.check(fails(catalogOf({m}), QStringLiteral("entry 'm', field '%1'").arg(field), &got),
                "empty required " + field + ": " + got);
        m.remove(field);
        u.check(fails(catalogOf({m}), QStringLiteral("field '%1': required field is missing").arg(field)),
                "missing required " + field);
    }
    QJsonObject noId = minimalEntry("x"); noId.remove("id");
    u.check(fails(catalogOf({noId}), "entry #0, field 'id'"), "missing id names the index");
    QJsonObject noSources = minimalEntry("s"); noSources.insert("sources", QJsonArray{});
    u.check(fails(catalogOf({noSources}), "entry 's', field 'sources': must not be empty"), "empty sources");
    QJsonObject ws = minimalEntry("w"); ws.insert("workspace","kitchen");
    u.check(fails(catalogOf({ws}), "field 'workspace'"), "workspace outside the enum");
    QJsonObject act = minimalEntry("c"); act.insert("act","press");
    u.check(fails(catalogOf({act}), "field 'act'"), "act outside the enum");
    QJsonObject eff = minimalEntry("f"); eff.insert("effects",QJsonArray{"mesh","weather"});
    u.check(fails(catalogOf({eff}), "field 'effects'"), "effect outside the enum");
    QJsonObject undo = minimalEntry("d"); undo.insert("undo","maybe");
    u.check(fails(catalogOf({undo}), "field 'undo'"), "undo outside the enum");
    QJsonObject typ = minimalEntry("t"); typ.insert("how",3);
    u.check(fails(catalogOf({typ}), "field 'how': must be a string"), "wrong type");
    QJsonObject in = minimalEntry("i");
    in.insert("inputs",QJsonArray{QJsonObject{{"name","n"}},QJsonObject{{"unit","mm"}}});
    u.check(fails(catalogOf({in}), "entry 'i', field 'inputs[1].name'", &got), "input without name: " + got);
    in.insert("inputs",QJsonArray{QJsonObject{{"name","n"},{"size",1}}});
    u.check(fails(catalogOf({in}), "field 'inputs[0].size': unknown field", &got), "unknown input field: " + got);

    // The compiled-in catalog and its lookups.
    u.check(Help::catalog().size() >= 2, "resource catalog loads");
    const Help::Entry *refine = Help::find("evolve.ribbon.refine");
    u.check(refine && refine->object=="mesh.refine" && refine->command=="'r'", "find by id");
    const Help::Entry *run = Help::findByObject("evolve.go");
    u.check(run && run->id=="evolve.ribbon.run" && !run->inputs.isEmpty(), "find by action id");
    u.check(!Help::find("no.such.id") && !Help::findByObject("") && !Help::findByObject("nope"),
            "unknown lookups return null");
}

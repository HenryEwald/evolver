// D-297 Task 24: which fix guide a notice offers.
#include "unit.h"
#include "learn/index.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

UNIT_SUITE(learnFixOffer)
{
    QHash<QString, QByteArray> files{{"/topics", R"({"groups": {}, "topics": []})"}};
    QStringList paths;
    auto guide = [&](const QString &id, const QJsonArray &offers) {
        const QJsonObject read{{"kind", "read"}, {"title", "T"}, {"text", "X"}};
        QJsonObject o{{"format_version", 3}, {"kind", "evolver-tutorial"}, {"id", id}, {"title", id}, {"summary", "S"}, {"objective", "O"},
                      {"category", "fix"}, {"modules", QJsonArray{"a", "b"}}, {"library", QJsonObject{{"a", read}, {"b", read}}}};
        if (!offers.isEmpty()) o.insert("offer_on", offers);
        files["/" + id] = QJsonDocument(o).toJson();
        paths << "/" + id;
    };
    auto on = [](const QString &source, const QString &match) { return QJsonObject{{"source", source}, {"match", match}}; };
    guide("quiet", {});
    guide("hessian", {on("engine-error", "(?i)hessian"), on("editor-problem", "^Unknown edge")});
    guide("any-engine", {on("engine-error", ".")});
    guide("load", {on("load-error", "vertex \\d+")});
    guide("wall", {on("design-check", "support")});
    QStringList faults;
    const auto index = Learn::Index::build(paths, "/topics", [&](const QString &path, QByteArray *bytes) {
        *bytes = files.value(path);
        return files.contains(path);
    }, &faults);
    u.check(index.entries().size() == 5, "the test guides load: " + faults.join("; "));
    auto offer = [&](const QString &source, const QString &text) {
        const auto *e = Learn::fixFor(index, source, text);
        return e ? e->id : QString("none");
    };
    u.check(offer("engine-error", "The HESSIAN is not positive") == "hessian", "of two that fit, the first in index order");
    u.check(offer("engine-error", "Undefined name") == "any-engine", "a later one when the first does not fit");
    u.check(offer("load-error", "Bad vertex 12") == "load" && offer("load-error", "Bad vertex") == "none", "the text decides");
    u.check(offer("load-error", "hessian") == "none", "a guide for another source is not offered");
    u.check(offer("editor-problem", "Unknown edge attribute x") == "hessian" && offer("editor-problem", "An Unknown edge") == "none",
            "a guide can have several sources, each with its own text");
    u.check(offer("design-check", "Nothing supports it") == "wall", "design checks have their own");
    u.check(offer("engine-error", QString()) == "none" && offer("", "hessian") == "none", "no text or no source, no guide");
    for (const auto &e : Learn::bundled().entries())
        u.check(e.offerOn.isEmpty() || e.category == "fix", "only fix guides are offered: " + e.id);
}

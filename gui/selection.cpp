#include "selection.h"
#include <QJsonArray>
#include <QStringList>

QString elementTypeWord(int type)
{
    switch (type) {
    case ElementKey::Vertex: return "vertex";
    case ElementKey::Edge: return "edge";
    case ElementKey::Facet: return "facet";
    case ElementKey::Body: return "body";
    case ElementKey::Facetedge: return "facetedge";
    }
    return QString();
}

QString elementTypePlural(int type)
{
    switch (type) {
    case ElementKey::Vertex: return "vertices";
    case ElementKey::Body: return "bodies";
    }
    const auto word = elementTypeWord(type);
    return word.isEmpty() ? word : word + "s";
}

int elementTypeFromWord(const QString &word)
{
    if (word == "vertex") return ElementKey::Vertex;
    if (word == "edge") return ElementKey::Edge;
    if (word == "facet") return ElementKey::Facet;
    if (word == "body") return ElementKey::Body;
    if (word == "facetedge") return ElementKey::Facetedge;
    return ElementKey::None;
}

QString ElementKey::typeWord() const { return elementTypeWord(type); }

QString ElementKey::reference() const
{
    if (!isSet()) return QString();
    return typeWord() + "[" + QString::number(ordinal) + "]";
}

QString ElementKey::orientedReference() const
{
    if (!isSet()) return QString();
    return (inverted ? "-" : "") + reference();
}

bool ElementKey::sameElement(const ElementKey &other) const
{
    return type == other.type && packedId == other.packedId &&
           generation == other.generation;
}

// The fingerprint deliberately excludes anything evolution moves. Coordinates,
// lengths, areas, volumes and pressures all change while the element stays the
// same element, so only lineage and structure appear here.
QString elementFingerprint(const QJsonObject &entry)
{
    if (!entry.value("valid").toBool()) return QString();
    QStringList parts;
    parts << entry.value("type").toString()
          << entry.value("original").toString();
    auto ref = [&](const char *key) {
        const auto r = entry.value(QString::fromLatin1(key)).toObject();
        if (r.isEmpty()) return;
        parts << QString::fromLatin1(key) + "=" + r.value("id").toString();
    };
    ref("tail"); ref("head");
    ref("edge"); ref("facet");
    ref("front_body"); ref("back_body");
    ref("next_edge"); ref("prev_edge"); ref("next_facet");
    const auto corners = entry.value("corners").toArray();
    for (const auto &corner : corners) {
        const auto c = corner.toObject();
        parts << "c" + c.value("vertex").toObject().value("id").toString();
    }
    return parts.join('|');
}

ElementKey elementKeyFromEntry(const QJsonObject &entry, quint64 generation,
                               quint64 revision)
{
    ElementKey key;
    key.type = elementTypeFromWord(entry.value("type").toString());
    key.packedId = entry.value("id").toString().toULongLong();
    key.ordinal = entry.value("ordinal").toString().toULongLong();
    key.inverted = entry.value("inverted").toBool();
    key.generation = generation;
    key.revision = revision;
    key.fingerprint = elementFingerprint(entry);
    return key;
}

const QStringList &evolverColorNames()
{
    static const QStringList names = {
        "clear", "black", "blue", "green", "cyan", "red", "magenta", "brown",
        "lightgray", "darkgray", "lightblue", "lightgreen", "lightcyan",
        "lightred", "lightmagenta", "yellow", "white"};
    return names;
}

QString evolverColorName(int index)
{
    if (index == -1) return "clear";
    if (index < 0 || index > 15) return QString::number(index);
    return evolverColorNames().at(index + 1);
}

int evolverColorIndex(const QString &name)
{
    const int at = evolverColorNames().indexOf(name);
    return at < 0 ? -2 : at - 1;
}

QJsonObject elementEntry(const QJsonObject &page, quint64 packedId)
{
    const auto elements = page.value("elements").toArray();
    for (const auto &item : elements) {
        const auto entry = item.toObject();
        if (entry.value("id").toString().toULongLong() == packedId) return entry;
    }
    return QJsonObject();
}

#pragma once
// Phase 12 - element identity, picking and revalidation.
//
// A selection is not a coordinate and not a rendering index. It is the
// engine's own typed, oriented packed element ID, taken inside one
// `model_generation` and stamped with the `state_revision` it was last
// confirmed at (D-011). The geometry snapshot already carries that ID on every
// primitive, together with the `view_transforms[]` copy index that produced
// it, so a pick resolves through what the engine published rather than by
// re-deriving any coordinate (D-026 to D-028).
//
// Storage slots are reused. A packed ID alone therefore cannot prove identity
// across a topology change, so a selection also records a fingerprint the
// engine publishes - the element's lineage (`original`) and its structural
// neighbourhood - and is revalidated against it whenever the revision moves.
// A selection that fails revalidation is dropped and said to be dropped; it is
// never silently retargeted onto whatever now occupies the slot.
#include <QJsonObject>
#include <QString>
#include <QVector>

// T4 (FIX-091): what a shown picture belongs to. A pick, a caret jump or a
// context action names what the picture showed; once the model moved without
// a new picture, the same packed ID may name something else. Engine judges
// whether a picture is still current (Engine::pictureStaleReason).
struct PictureIdentity
{
    quint64 generation = 0, stateRevision = 0;
    QString fingerprint;   // counts and energy of the state it showed; empty if unknown
    bool isSet() const { return generation != 0; }
};

struct ElementKey
{
    enum Type { None = -1, Vertex = 0, Edge = 1, Facet = 2, Body = 3, Facetedge = 4 };

    int type = None;
    quint64 packedId = 0;    // exactly the integer the engine published
    quint64 ordinal = 0;     // 1-based; what `vertex[k]` and `.id` mean
    bool inverted = false;   // the sign bit of the packed ID
    quint64 generation = 0;  // model_generation the ID was resolved in
    quint64 revision = 0;    // state_revision it was last confirmed at
    int transformIndex = -1; // view_transforms[] copy clicked, -1 = the source
    bool synthetic = false;  // a display point with no source element
    QString fingerprint;     // lineage and neighbourhood, from the engine

    bool isSet() const { return type != None && packedId != 0; }
    QString typeWord() const;
    // The command-language reference for this element, e.g. `facet[7]`.
    QString reference() const;
    // The oriented reference, which is the reference with a leading `-` when
    // the picked orientation was the inverted one.
    QString orientedReference() const;
    bool sameElement(const ElementKey &other) const;
};

// Packed source IDs may arrive with the orientation bit set (storage.h).
inline quint64 unorientedElementId(quint64 id)
{
    return id & ~(id>0xffffffffULL ? (1ULL<<58) : 0x08000000ULL);
}

QString elementTypeWord(int type);
// "vertices", "edges", "facets", "bodies", "facetedges".
QString elementTypePlural(int type);
int elementTypeFromWord(const QString &word);

// The fingerprint of one `element_page` entry: what must stay the same for a
// packed ID to still name the element it named before.
QString elementFingerprint(const QJsonObject &entry);
// The ordinals of a facet's whole corner loop, "vertex" or "edge", without
// orientation. A long string facet lists its loop in corner_vertices and
// corner_edges instead of in objects (FIX-228). `complete` says whether any
// corner is missing.
QVector<quint64> facetLoop(const QJsonObject &entry, const QString &what,
                           bool *complete = nullptr);
// The same as packed IDs, positively oriented.
QVector<quint64> facetLoopIds(const QJsonObject &entry, const QString &what);
// Build a key from one `element_page` entry.
ElementKey elementKeyFromEntry(const QJsonObject &entry, quint64 generation,
                               quint64 revision);
// Find the entry for one packed ID in a published page, or an empty object.
QJsonObject elementEntry(const QJsonObject &page, quint64 packedId);

// Evolver's colour words, in the engine's own index order (datafile.lex
// colornames). Index -1 is CLEAR. An index outside 0..15 is an RGBA packing
// the command language has no word for, and is shown as its number.
QString evolverColorName(int index);
int evolverColorIndex(const QString &name);
const QStringList &evolverColorNames();


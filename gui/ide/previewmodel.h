#pragma once
// Editor workspace (D-312): the model preview's own model. The private
// engine that checks the text (Authoring::DisposableValidation) also
// publishes the surface it built before any command ran: one geometry
// snapshot and every element page. This joins those pages to the FeIndex of
// the same text, so a row or a declaration names its elements and a picked
// element names its row and declarations. The Evolve session has no part in
// it, and nothing here evaluates an expression (IDE-2).
//
// Keys name things of the text: "vertex:6", "edge:10", "face:2", "body:1",
// and "constraint:1", "boundary:1", "quantity:q", "method:m", "attribute:a",
// "parameter:p", "macro:M" for declarations.
#include "ide/feindex.h"

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QStringList>
#include <memory>

namespace Ide {

// The key of an element row or a declaration; empty for any other symbol.
QString previewKey(const Symbol &symbol);
// The symbol a key names, or -1.
int symbolForKey(const FeIndex &index,const QString &key);
// "Constraint 1", "Quantity q", "Face 2": a key as menus show it.
QString previewKeyTitle(const QString &key);

struct PreviewModel {
    using Ids=QHash<int,QSet<quint64>>;          // ElementKey::Type -> unoriented packed IDs

    quint64 revision=0;                          // the text revision it was built from
    QByteArray geometry; QJsonObject manifest; QString encoding;
    std::shared_ptr<const FeIndex> index;        // of the same text

    // What a key highlights: a body shows its facets, and a string model's
    // facet its edges.
    Ids elementsOf(const QString &key) const;
    // The first engine element of an element row: type and ID, or {-1,0}.
    QPair<int,quint64> primary(const QString &key) const { return first.value(key,{-1,0}); }
    // The row of a picked element, the bodies (and in a string model the
    // faces) it is part of, then every declaration it belongs to. An element
    // the load made (a facet's centre, say) has no row of its own.
    QStringList keysOf(int type,quint64 id) const;
    const QHash<quint64,QString> &vertexNumbers() const { return labels; }

    static std::shared_ptr<const PreviewModel> build(quint64 revision,std::shared_ptr<const FeIndex> index,
        const QString &text,const QByteArray &geometry,const QJsonObject &manifest,const QString &encoding,const QList<QJsonObject> &pages);

private:
    QHash<QString,Ids> members;                  // rows and declarations
    QHash<QString,QPair<int,quint64>> first;
    QHash<int,QHash<quint64,QString>> rows;      // type -> element -> its row's key
    QHash<quint64,QString> labels;
    QHash<quint64,QSet<quint64>> facetEdges;     // string model only
    QStringList groups;                          // bodies and declarations, in the order menus and clicks use
};

}

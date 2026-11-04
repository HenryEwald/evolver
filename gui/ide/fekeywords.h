#pragma once
// Editor workspace (D-238, IDE-4): which keyword is legal where. Spellings
// come from src/datafile.lex through the generated catalogs; the contexts are
// the curated gui/ide/contexts.csv, compiled in as contextcatalog.inc.
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QVector>
#include <optional>

namespace Ide {

enum class Context { Header, VertexAttr, EdgeAttr, FaceAttr, BodyAttr, ConstraintBlock, BoundaryBlock,
    QuantityDecl, MethodInstanceDecl, Read, Script };

struct KeywordInfo {
    QString keyword;      // lower case
    QString kind;         // kw, attr, part, section, command
    QString manualAnchor; // doc/<page>.htm#<anchor>
};

std::optional<Context> contextFromName(QStringView name);
QString contextName(Context);
// Script uses the Read rows (the same command language).
const QVector<KeywordInfo> &keywords(Context);
std::optional<KeywordInfo> lookup(QStringView word, Context);
// Restricted Damerau-Levenshtein, case-insensitive; sorted by distance, then name.
int editDistance(QStringView a, QStringView b);
QStringList suggestions(QStringView word, Context, int maxDistance=2);

}

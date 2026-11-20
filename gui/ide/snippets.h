#pragma once
// Editor workspace (D-238, plan 5.6): snippets with tab stops. A snippet is
// JSON: id, title, prefix, context and body (an array of lines). Body syntax:
//   ${1:placeholder}  a tab stop; the same number again mirrors it; $0 ends
//   $1                a mirror of stop 1 (no placeholder of its own)
//   ${dim}            the space dimension
//   ${next:constraint} the next free label (constraint, boundary, vertex, ...)
//   ${repeat:i} ... ${end}  repeated for i = 1..dim; ${i} is the counter.
//                     A tab stop inside is its own stop in each repetition.
//   ${i?2:text}       text when i is 2 (a number or another counter);
//   ${i!2:text}       text when i is not 2.
// Expansion is text only; the editor turns the stops into its tab walk.
#include "ide/feindex.h"

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>
#include <optional>

namespace Ide {

struct SnippetDef { QString id, title, prefix, context, description; QStringList body; };
struct SnippetEnv { int dim=3; QHash<QString,int> nextLabel; QString indent; };
// One stop of an expansion: [begin, end) in UTF-16 offsets of the text. Stops
// with the same `number` and `repetition` mirror each other; the walk order is
// number (0 last), then repetition, and the first of each group is the one typed.
struct TabStop { int number=0; int repetition=0; int begin=0; int end=0; bool mirror=false; };
struct Expansion { QString text; QVector<TabStop> stops; bool ok=false; QString error; };

std::optional<SnippetDef> parseSnippet(const QByteArray &jsonObject, QString *why);
// A file holds an array of snippet objects; a bad entry refuses the file.
QVector<SnippetDef> parseSnippetFile(const QByteArray &json, QString *why);
Expansion expandSnippet(const SnippetDef &, const SnippetEnv &);
// The walk order of the stops that are typed (no mirrors), $0 last.
QVector<int> walkOrder(const Expansion &);
// Next free labels and the dimension from an index.
SnippetEnv snippetEnv(const FeIndex &, const QString &indent);
// Built-in library (Qt resources :/ide/snippets/*.json), then user snippets
// from `userDir` (plan 5.6: %APPDATA%/SurfaceEvolver/evolver-gui/snippets).
QVector<SnippetDef> loadSnippets(const QString &userDir, QStringList *problems=nullptr);

}

#pragma once
// Editor workspace Task 21 (D-238, IDE-7, plan section 6 items 2 and 10):
// rename a symbol where it is bound, and renumber element labels with every
// signed reference. Plans are text edits; nothing is evaluated (IDE-2).
#include "ide/feindex.h"
#include "ide/textedit.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Ide {

// `files[i]` is the file `edits[i]` applies to (offsets in that file's text;
// empty for the one text a renumber is given);
// `refusal` is set, and `edits` empty, when the change is not allowed.
struct RenamePlan { QVector<TextEdit> edits; QStringList files; QString refusal; };

// `texts` and the indexes are keyed by path. Other files take part only when
// they are .cmd scripts that do not declare the name themselves: there a use
// resolves to the datafile's symbol in the session.
RenamePlan renameSymbol(const QHash<QString,QString> &texts,const QHash<QString,FeIndex> &,const QString &file,int symbol,const QString &newName);
RenamePlan renumberElement(const QString &text,const FeIndex &,SymbolKind type,int from,int to);
RenamePlan renumberSection(const QString &text,const FeIndex &,SymbolKind type);   // 1..N in file order
// Why `name` cannot be a new symbol name, or empty when it can.
QString nameRefusal(const QString &name);

}

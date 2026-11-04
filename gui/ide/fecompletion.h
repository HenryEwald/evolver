#pragma once
// Editor workspace (D-238, plan 5.4): which slot the caret is in and what
// may go there. Keywords come from the engine's tables and contexts.csv
// (IDE-4), labels and names from the FeIndex, methods from the generated
// method catalog; published engine symbols (values.symbols) are used only in
// read and script slots. Nothing is evaluated (IDE-2).
#include "ide/feindex.h"

#include <QJsonArray>

namespace Ide {

// `expecting`: keyword, attribute:<element>, ref:vertex, ref:edge, ref:face,
// number:constraint, number:boundary, name:quantity, method, command, file;
// empty in a comment or where nothing is offered.
struct CompletionContext { QString contextName; QString prefix; int replaceBegin; int replaceEnd; QString expecting; };
// `rank` 0 is an exact context match, 1 this file's symbols, 2 published
// engine symbols, 3 every keyword legal in the context (plan 5.4).
struct CompletionItem { QString label, insertText, kindTag, detail, manualAnchor; int rank; bool snippet=false; };

// `column` is the caret's UTF-16 column in `line` (0-based).
CompletionContext detectContext(const QString &text, const FeIndex &, int line, int column);
QVector<CompletionItem> complete(const CompletionContext &, const FeIndex &,
                                 const QJsonArray &engineSymbols, const QStringList &files);

}

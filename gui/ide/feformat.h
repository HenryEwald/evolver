#pragma once
// Editor workspace (D-238, IDE-8, mockup card F): the formatter. It changes
// only spaces at the start of a line and between the fields of an element
// row, and refuses any result whose token stream differs from the input.
#include "ide/feindex.h"

namespace Ide {

// `refusal` is set, and `text` is the input, when the guard fails.
struct FormatResult { QString text; bool changed=false; QString refusal; };

// `fromLine`..`toLine` (0-based, inclusive) limit the lines that change; -1
// formats the whole text. Column widths always come from the whole section,
// so a range format lines up with the rows around it. The line count and each
// line's newline are kept.
FormatResult format(const QString &text, const FeIndex &, int fromLine=-1, int toLine=-1);

// The guard: the token kinds and spellings of both texts, without spaces, are
// equal (FeLexer, plan IDE-8).
bool sameTokens(const QString &a, const QString &b, bool script);

}

#pragma once
// Editor math view (D-242 Task 3, D-312): where the expressions of a datafile
// line are. Every field counts: the text after `formula:`, `x1:`, `e1:`,
// `scalar_integrand:` and the other component keywords, `parameter name =`,
// a `#define` body, the values of any other header line and of element rows,
// and `name := ...` in the read section. Expressions continued over lines and
// .cmd scripts stay raw. A span is kept only when MathTree parses it, and a
// lone number or name is not one; nothing is evaluated (D-003, IDE-2).
#include "ide/felexer.h"

#include <QString>
#include <QStringView>
#include <QVector>

namespace Ide {

struct MathSpan { int line=0, begin=0, end=0; QString context; };  // UTF-16 columns, end exclusive

// Expression spans of one line, ascending and apart, from its tokens and the state at its start.
QVector<MathSpan> mathSpans(QStringView line, const LexedLine &lexed, const LineState &begin, int lineNumber);

}

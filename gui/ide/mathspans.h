#pragma once
// Editor math view (D-242, Task 3): where the expressions of a datafile line
// are. Single-line header spans only (plan "Expression spans (v1)"): the text
// after `formula:`, `function:`, `x1:`..`x9:`, `e1:`.., `c1:`.., `q1:`..,
// `scalar_integrand:`, `form_integrand:` and `parameter name =`. A span is
// kept only when MathTree parses it; nothing is evaluated (D-003, IDE-2).
#include "ide/felexer.h"

#include <QString>
#include <QStringView>
#include <QVector>

namespace Ide {

struct MathSpan { int line=0, begin=0, end=0; QString context; };  // UTF-16 columns, end exclusive

// Expression spans of one line, from its tokens and the state at its start.
QVector<MathSpan> mathSpans(QStringView line, const LexedLine &lexed, const LineState &begin, int lineNumber);

}

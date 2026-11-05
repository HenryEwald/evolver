#pragma once
// Editor workspace (D-238, plan 5.7): the local checks. They read only the
// labels, keyword spellings and block shapes in the text (IDE-2); the engine
// stays the authority, so a rule that flags an error the engine accepts is a
// wrong rule. Fixes are text edits applied as one undo step (IDE-7).
#include "ide/feindex.h"
#include "ide/textedit.h"

#include <QPair>

namespace Ide {

enum LintSeverity { LintError=0, LintWarning=1, LintInfo=2 };

// `code` is stable: IDE-L01 ... IDE-L12 (felint.cpp lists them). `fixes` are
// in the order the lightbulb offers them: a title and its edits.
struct LintIssue { int severity; QString code, message; Range range; QVector<QPair<QString,QVector<TextEdit>>> fixes; };

QVector<LintIssue> lint(const QString &text, const FeIndex &);

}

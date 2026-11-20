#pragma once
// Editor workspace (D-238, plan 5.7): the Problems list of one document, merged
// from the local checks, the index's import diagnostics, the preview engine and
// the session engine. Engine text is quoted, never rewritten (legend 12).
#include "ide/felint.h"

namespace Ide {

enum ProblemSource { SourceLocal=1, SourceEngine=2, SourceSession=4 };

// `range.line` is -1 for a message without a location. A fix whose edits are
// empty is "Show engine text": it opens Engine output instead of editing.
struct Problem {
    int severity=LintError;          // LintSeverity
    int source=SourceLocal;          // ProblemSource
    QString code, message, origin;   // origin: "local · topology", "evolver-engine preview · 0.4 s"
    Range range{-1,0,-1,0};
    QVector<QPair<QString,QVector<TextEdit>>> fixes;
};

// An engine diagnostic as Engine publishes it (severity "error" or
// "warning"; `line` 1-based, 0 when the engine gave none).
struct EngineMessage { QString severity, code, text; int line=0; };

struct PreviewOutcome {
    bool ran=false, accepted=false;
    double seconds=0;
    QString failure;                 // why the engine stopped, when it did not accept
    QVector<EngineMessage> messages;
};

QVector<Problem> mergeProblems(const QString &text, const QVector<LintIssue> &, const QVector<IndexDiagnostic> &,
                               const PreviewOutcome &, const QVector<EngineMessage> &session);
// `severities` is a mask of 1<<LintSeverity; `sources` a mask of ProblemSource.
QVector<Problem> filterProblems(const QVector<Problem> &, unsigned severities, unsigned sources);
struct ProblemCounts { int errors=0, warnings=0, infos=0; };
ProblemCounts countProblems(const QVector<Problem> &);
// "✖ 2  ⚠ 0  ⓘ 1", the status bar field.
QString countsText(const ProblemCounts &);
// The first engine error line of a preview that rejected, 1-based; 0 if none.
int rejectedLine(const PreviewOutcome &);

}

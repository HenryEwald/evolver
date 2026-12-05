#pragma once
#include <QByteArray>
#include <QRegularExpression>
#include <QString>

// Plan 2026-12-05 steps 1 and 2 add owned, self-contained blocks to every
// generated datafile: the gui_converge_* solve record, the corner volconst
// terms with their fluid_corner_update hook, and the corners and junction
// report lines. Frozen emission baselines compare the remaining bytes after
// removing exactly these additions from a test copy. Each pattern matches
// both author-normalized and raw "// @author <uuid>" line endings.
inline QByteArray withoutSolveRecordAndCorners(const QByteArray &bytes)
{
    static const QString tail = QStringLiteral("[^\\n]*\\n");
    static const QString record = QStringLiteral("gui_converge_(?:reason|iterations|limit|tolerance|change|start|scale0|scale|energy|window) := ");
    QString text = QString::fromUtf8(bytes);
    // Load-time declarations (each followed by one blank line) and the
    // statements around the final loop of fluid_solve.
    text.remove(QRegularExpression(QStringLiteral("(?m)^") + record + tail + QStringLiteral("\\n")));
    text.remove(QRegularExpression(QStringLiteral("(?m)^[ \\t]+") + record + tail));
    // Corner wetting: volconst on the contact quantities, the update procedure and its hooks.
    text.replace(QRegularExpression(QStringLiteral("(?m)^(quantity (?:wetting|wetted_area)_\\S+ \\S+) volconst \\S+")), QStringLiteral("\\1"));
    text.remove(QRegularExpression(QStringLiteral("(?m)^procedure fluid_corner_update \\( \\) \\{") + tail + QStringLiteral("(?:[ \\t]+") + tail + QStringLiteral(")*\\}") + tail + QStringLiteral("\\n")));
    text.remove(QRegularExpression(QStringLiteral("(?m)^\\S+\\.on_assign_call := fluid_corner_update") + tail + QStringLiteral("\\n")));
    // Report: the corners line and the multiphase junction block with its locals.
    text.remove(QRegularExpression(QStringLiteral("(?m)^[ \\t]+printf \"fluid_report corners \\d+\\\\n\";") + tail));
    text.replace(QStringLiteral(", cosine, jn, jsum, jmin, jmax;"), QStringLiteral(", cosine;"));
    text.remove(QRegularExpression(QStringLiteral("(?m)^  jn := 0;") + tail + QStringLiteral("(?:.*\\n)*?  if jn > 0 then \\{") + tail + QStringLiteral("    printf \"fluid_report junction ") + tail + QStringLiteral("  \\};") + tail));
    return text.toUtf8();
}

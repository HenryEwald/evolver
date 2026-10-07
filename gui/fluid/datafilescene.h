// gui/fluid/datafilescene.h
#pragma once
#include "designscene.h"
#include "../theme.h"
#include <QHash>
#include <QPair>
#include <QStringList>
#include <QVector>
namespace Fluid {
struct DatafileScene {
    DesignScene scene;                              // feature id "datafile"
    QHash<QString, QPair<int, int>> ownerLines;     // "facet 3" -> first, last line (0-based)
    QVector<QString> triangleOwner;                 // per scene triangle
    QVector<QString> lineOwner;                     // per scene line
    QVector<QString> lineOwners;                    // per text line: its owner, or empty
    QStringList problems;
    QStringList summary;                            // "8 vertices", "12 edges", ...
};
DatafileScene datafileScene(const QByteArray &fileText, const Theme::Tokens &);
QString ownerAtLine(const DatafileScene &, int line);
// Metres per design length unit; 1 when the unit is unknown.
double datafileUnitScale(const QString &lengthUnit);
// Multiplies every drawn coordinate and the bounds by `scale`.
void scaleDatafileScene(DatafileScene &, double scale);
}

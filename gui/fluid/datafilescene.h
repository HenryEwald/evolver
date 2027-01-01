// gui/fluid/datafilescene.h
#pragma once
#include "designscene.h"
#include "fluiddesign.h"
#include "../theme.h"
#include <QHash>
#include <QPair>
#include <QStringList>
#include <QVector>
#include <functional>
namespace Fluid {
struct DatafileScene {
    DesignScene scene;                              // feature id "datafile"
    QHash<QString, QPair<int, int>> ownerLines;     // "facet 3" -> first, last line (0-based)
    QVector<QString> triangleOwner;                 // per scene triangle
    QVector<QString> lineOwner;                     // per scene line
    QVector<QString> lineOwners;                    // per text line: its owner, or empty
    QStringList problems;
    QStringList declared;                           // the owners the Browser lists, in the order of the text
    QStringList treeSignature;                      // what the Browser shows of it: the summary and the sorted owners
    qint64 ownerSteps = 0;                          // work done to find the line owners (FIX-508)
    QStringList summary;                            // "8 vertices", "12 edges", ...
};
DatafileScene datafileScene(const QByteArray &fileText, const Theme::Tokens &);
void listOwners(DatafileScene &);                   // fills declared and treeSignature from ownerLines
QString ownerAtLine(const DatafileScene &, int line);
// Metres per design length unit; 1 when the unit is unknown.
double datafileUnitScale(const QString &lengthUnit);
// Multiplies every drawn coordinate and the bounds by `scale`.
void scaleDatafileScene(DatafileScene &, double scale);

// What generating a design yields: its datafile text, the length scale L0 and
// any errors.  One run per distinct design hash feeds the viewport scene, the
// Datafile dock and Save.
struct GeneratedText {
    QByteArray text;
    double l0 = 0;
    QStringList errors;
    QStringList warnings;
};
class GeneratedCache {
public:
    const GeneratedText *find(const QString &designHash) const;
    void store(const QString &designHash, const GeneratedText &);
    const GeneratedText &get(const QString &designHash, const std::function<GeneratedText()> &generate);
    int runs() const { return count; }
private:
    QString held;
    GeneratedText value;
    bool has = false;
    int count = 0;
};
struct GeneratedStudy;
GeneratedText generatedTextOf(const GeneratedStudy &);
GeneratedText generatedTextFor(const FluidDesign &);                        // runs the generator
QByteArray composeDatafile(const FluidDesign &, const GeneratedText &, QStringList *problems);
}

#pragma once
#include "fluiddesign.h"
#include "units.h"
#include "geometry.h"
#include "../authoring/programdocument.h"
namespace Fluid {
struct GenerateOptions { bool closeWettedFaces = false; };   // closed variant for the self-check only
struct GeneratedStudy {
    struct Wall { QString label, guard, body, name, area, length, tension, theta, offset, heightMoment, bond; QStringList boundaries; Face face; Vec3 offsetDirection; QVector<QString> normal; bool planar=true; };
    QVector<Wall> reportWalls;
    QMap<QString,QString> bodyNames;
    Authoring::ModelDocument model;
    Authoring::ProgramDocument program;
    Scales scales;
    QMap<QString,double> gravityConstants; // unscaled fixed-disk integrals by Bond parameter
    double energyConstant = 0;          // dimensionless; Results adds it
    QStringList errors, warnings;
    QMap<Id, QString> wallConstraintName;   // wall face key -> constraint label
    QMap<Id, Vec3> boundaryVertexPositions;   // SI positions while composing new two-parameter wall vertices
    QString provenance;                 // "// evolver-fluid-design <id> sha256 <hex>"
};
GeneratedStudy generate(const FluidDesign &, const GenerateOptions & = {});
QByteArray emitDatafile(const GeneratedStudy &);   // provenance line + ProgramDocument::emitDatafile(model, ...)
}

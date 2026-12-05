#pragma once
#include "fluiddesign.h"
#include "units.h"
#include "geometry.h"
#include "obstacle.h"
#include "containment.h"
#include "seamprogram.h"
#include "seamseed.h"
#include <QSet>
#include <limits>
#include "../authoring/programdocument.h"
namespace Fluid {
struct GenerateOptions { bool closeWettedFaces = false; };   // closed variant for the self-check only
struct GeneratedStudy {
    struct SeamInfo {
        bool enabled = false;
        Id bodyFeature, obstacleFeature, containerFeature;
        VaneSet set;
        VaneConstraints constraints;
        SeedState state;
        QVector<SeedVariant> variants;
        int meshTarget = 0, expectedEuler = 0;
        double tankVolume = 0;
        Vec3 tankMoment;
        Vec3 acceleration;
    };
    SeamInfo seam;
    struct BondLoad { QString parameter; double ratio = 0, requested = 0; };
    // cornerArea: signed area (model units) of the fully wetted fixed seams that
    // close this wall's wetted face, carried by the area and wetting quantities'
    // volconst (plan 2026-12-05 step 1); 0 when the face has no such seam.
    // cornerUnresolved: a seam is partially wetted or moves, so the closing arc
    // is unknown and the reported area and wetting energy exclude it.
    struct Wall { QString label, guard, body, name, area, length, tension, theta, offset, heightMoment, bond, wetting; QStringList boundaries; Face face; Vec3 offsetDirection; QVector<QString> normal; bool planar=true; double cornerArea=0; bool cornerUnresolved=false; };
    QVector<Wall> reportWalls;
    // Model coordinates, unique by emitted formula, retaining first feature order.
    QVector<PlateObstacle> obstacles;
    QVector<Containment> containers;
    QVector<Id> obstacleFeatures, containerFeatures; // descriptor provenance, aligned with geometry
    QSet<Id> freeConstraintIds; // composed declarations used for the physical-constraint budget
    QMap<QString,QString> bodyNames;
    QMap<QString,Id> bodyFeatures; // engine body ordinal -> stable primary feature
    QMap<QString,QSet<Id>> bodyFeatureMembers; // includes same-fluid joined features
    QMap<Id,QSet<Id>> containerBodyFeatures; // canonical container -> primary body features
    QMap<Id,QSet<QString>> containerBodies; // canonical container -> final engine body ordinals
    QMap<Id,QString> containerPhases; // Liquid for gas-only contents, otherwise ambient display name
    QMap<Id,Id> containerAliases;
    QMap<Id,QString> containerNames;
    QMap<QString,QStringList> bodyMomentQuantities; // ordinal -> x/y/z quantity names
    QMap<QString,QString> bodyMomentUnavailable;
    QMap<QString,BondLoad> bodyBondLoads; // ordinal -> signed load, frozen before obstacle meshing
    double requestedBaseBond = 0;
    // Plan 2026-12-05 step 4: the coaxial lens seed replaced the stacked
    // cylinders (applied), or why it did not; the solved lens in model units.
    struct LensSeed { bool applied = false; QString why; double energy = NAN, floorR = NAN, ringR = NAN, ringZ = NAN; };
    LensSeed lensSeed;
    bool prismContacts = false; // a contact on a prism wall (plan 2026-12-05 step 3: no automatic polish)
    QSet<QString> runtimeParameters; // exact declared user parameters, never generated controls
    Authoring::ModelDocument model;
    Authoring::ProgramDocument program;
    Scales scales;
    QMap<QString,double> gravityConstants; // unscaled fixed-disk integrals by Bond parameter
    QMap<QString,double> gradientConstants; // unscaled fixed-plane integrals by gradient Bond parameter
    double energyConstant = 0;          // dimensionless; Results adds it
    // Dimensionless wetting energy of resolved corner seams at the generated
    // angles. Current files carry it in quantity volconst (refreshed by
    // fluid_corner_update on parameter assignment); a file generated before
    // that lacks it, so Results adds it back when the report has no
    // "fluid_report corners" line.
    double cornerWettingConstant = 0;
    QString accelerationModel,coefficient,tidal;
    double omega=0;
    QMap<QString,QStringList> pinQuantities; // body ordinal -> info_only stability pins (CC-9)
    double gapConstant = 0;                  // reporting gap constant; 0 means no gap energy (CC-21)
    bool reportFreeArea = false;             // fluid_report prints body free areas (CC-13)
    double reportLength = std::numeric_limits<double>::quiet_NaN(); // SI reference length, NaN when unset
    QString reportLabel;
    QStringList errors, warnings;
    QMap<Id, QString> wallConstraintName;   // wall face key -> constraint label
    QMap<Id, Vec3> boundaryVertexPositions;   // SI positions while composing new two-parameter wall vertices
    QString provenance;                 // "// evolver-fluid-design <id> sha256 <hex>"
};
GeneratedStudy generate(const FluidDesign &, const GenerateOptions & = {});
QByteArray emitDatafile(const GeneratedStudy &);   // provenance line + ProgramDocument::emitDatafile(model, ...)
// Shared typed import, including generated-header and existing-callable binding.
bool appendGeneratedProcedures(GeneratedStudy &, const QString &);
}

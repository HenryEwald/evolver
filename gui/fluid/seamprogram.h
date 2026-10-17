#pragma once
#include "vaneset.h"
#include <array>
#include <optional>
namespace Fluid {
// D-207/D-209: the Evolver procedures of a zero-thickness vane study,
// generalized from fe/vanetank-zero-thickness.fe (V25c). The text imports
// as typed Program blocks: no "u 3", "V 3" or "g <variable>".
struct SeamPatch {
    QString constraint;                  // label whose number + 1 selects it
    std::array<double, 6> box{};         // xmin, xmax, ymin, ymax, zmin, zmax
};
struct SeamProgramInputs {
    VaneSet set;
    VaneConstraints constraints;
    QString tankExpression;              // containment left side in x, y, z; positive inside
    QString tankConstraint = "1";        // the tank constraint label
    double tankVolume = 0;
    Vec3 tankMoment;                     // first moment of the tank volume
    double startFill = 0.8;              // liquid fill of fluid_solve
    double bond = 0;
    Vec3 acceleration;                   // unit; zero when gravity is off
    int refinements = 3;
    int initialFacets = 64;
    QString seedName = "W4 ring";
    int seedEuler = 0;
    double from = 0.8;
    double to = 0.2;
    double step = 0.05;
    QVector<Vec3> pushes;                // unit directions
    double pushBond = 0.1;
    int pushSteps = 30;
    int maxIterations = 2000;
    int polishIterations = 1500;
    QStringList moments;                 // gas body x, y, z moment quantity names
    QVector<SeamPatch> patches;          // empty: no gui_constraint display arrays
    QStringList displayConstraints;      // labels shown with the tank (planes)
};
int seamMeshTarget(const SeamProgramInputs &);
QString seamProgramText(const SeamProgramInputs &);
struct SeamAudit {
    QString seed;
    int bad = 0;
    int missing = 0;
    int degenerate = 0;
    double edgeRatio = 0;
    double areaRatio = 0;
    double volumeError = 0;
    int iterations = 0;
    int converged = 0;
    double change = 0;
    int euler = 0;
    int topologyFailed = 0;
    int wall = 0;
    int windows = 0;
    double width = 0;
    int collapsed = 0;
    int facets = 0;
    double area = 0;
};
std::optional<SeamAudit> parseSeamAudit(const QString &line);
// "valid" or the first failed check: topology, constraint, collapsed crossing,
// wall contact, not converged, mesh, volume, area, buoyancy.
QString seamRowState(const SeamAudit &, int meshTarget, double bond, Vec3 acceleration, Vec3 tankCentroid,
                     Vec3 gasCentroid, Vec3 liquidCentroid, double gasVolume);
}

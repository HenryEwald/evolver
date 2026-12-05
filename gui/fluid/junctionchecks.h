#pragma once
// Material-junction diagnostics (plan 2026-12-05 step 4, audit handoff R9).
//
// materialJunctions() needs only the design: it binds each candidate
// three-phase junction by fluid identity and pairwise interface (ambient
// included), computes the spreading coefficients and, for a strict tension
// triangle, the through-phase Neumann angles. seedJunctionSectors() measures
// the generated seed's oriented sectors at valence-three edges, so it is only
// available once generation has produced geometry.
#include "fluiddesign.h"
#include "generator.h"
#include "geometry.h"
#include <QMap>
namespace Fluid {
struct MaterialJunction {
    enum Kind { Triangle, Spreading, Marginal, Unresolved };
    Kind kind = Unresolved;
    // Phase i is opposite interface i: sigma[i] is the tension between the
    // other two phases. A phase is a fluid; same-fluid bodies meeting along a
    // film (double bubble) appear as two phases with the same fluid id.
    Id fluid[3];
    QString name[3];
    double sigma[3] = {NAN, NAN, NAN};  // design tension units
    double precision[3] = {0, 0, 0};    // declared input precision of sigma[i]
    double spreading[3] = {NAN, NAN, NAN}; // S_i = sigma_jk - sigma_ij - sigma_ik
    double neumann[3] = {NAN, NAN, NAN};   // degrees through phase i (Triangle only)
    QString why;                         // Unresolved reason
    QString sweepValue;                  // set when evaluated at a sweep point
    QString label() const;               // "Water / Light oil / Air"
};
// The design-unit tension of every candidate junction. overrides replaces
// parameter expressions by name (sweep points).
QVector<MaterialJunction> materialJunctions(const FluidDesign &, const QMap<QString, QString> &overrides = {});
// Junctions at each sweep point whose classification or angles differ from
// the design value; empty when no sweep alters a tension.
QVector<MaterialJunction> sweepJunctions(const FluidDesign &);
// Half a unit in the last written digit of a plain decimal literal; a
// relative 1e-12 for any other finite expression value.
double declaredPrecision(const QString &expression, double value);

struct SeedJunction {
    QString body[3];   // engine body ordinals, "" for ambient; phase i owns sector i
    QString name[3];
    Id fluid[3];
    int edges = 0;
    double length = 0;
    double mean[3] = {0, 0, 0};       // length-weighted degrees
    double minimum[3] = {INFINITY, INFINITY, INFINITY};
    double maximum[3] = {-INFINITY, -INFINITY, -INFINITY};
    double imbalance = 0;             // length-weighted |sum sigma u| / sum sigma
    double maxImbalance = 0;
};
struct SeedJunctions {
    QVector<SeedJunction> junctions;
    int unresolvedEdges = 0;          // valence three, but phases not a triangle
    bool available = false;           // generated oriented geometry was present
};
SeedJunctions seedJunctionSectors(const FluidDesign &, const GeneratedStudy &);
// Generation warnings for seed sectors that differ from the Neumann angles by
// more than toleranceDegrees (length-weighted mean or any extreme).
QStringList seedJunctionWarnings(const FluidDesign &, const GeneratedStudy &, double toleranceDegrees = 15);
constexpr double SeedJunctionToleranceDegrees = 15;

// Concus-Finn corner advisory (plan 2026-12-05 step 5, audit handoff R11).
// A wetted seam is a straight line where one liquid lies on two planar wall
// faces that meet; opening is the liquid-side dihedral angle 2 alpha. The
// margin theta_1 + theta_2 + 2 alpha - 180 is negative when no corner
// meniscus exists and the liquid can wick along the corner. Curved seams,
// smooth surfaces, dry corners and phase-wall pairs without a declared angle
// are not reported; curved seams are not validated yet.
struct WettedSeam {
    Id liquid, fluid;                 // liquid feature and its fluid
    Id wall[2];                       // wall features of the two faces (may be equal)
    QString wallName[2];
    double theta[2] = {NAN, NAN};     // degrees
    double opening = NAN;             // liquid-side 2 alpha, degrees
    double margin = NAN;              // theta_1 + theta_2 + 2 alpha - 180, degrees
    double precision = 0;             // declared precision of the two angles
    Vec3 from, to;                    // the shared seam segment (SI)
};
QVector<WettedSeam> wettedSeams(const FluidDesign &, const QVector<Solid> &);
}

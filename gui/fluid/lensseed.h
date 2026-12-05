#pragma once
// Coaxial three-interface Young-Laplace seed (plan 2026-12-05 step 4, audit
// handoff R9 and section 8). A lower liquid sessile on a horizontal floor
// carries an upper liquid lens; both meet the ambient along one triple ring.
// The solve reproduces planning/fluid/validation/mesh-audit/lens_drop_ref.py:
// three axisymmetric meridians shot by arc length,
//   WA lower/ambient from the floor contact, tangent angle 180 - theta,
//   WO lower/upper from the axis, OA upper/ambient from the axis,
// with the ring ends meeting, Neumann balance at the ring and both volumes.
// Units are the generated model's: lengths over L0, tensions over sigma0,
// and b_i = (rho_i - rho_ambient) g L0^2 / sigma0 with gravity along -z.
#include <QString>
#include <QVector>
#include <cmath>
namespace Fluid {
struct GeneratedStudy;
class FluidDesign;
struct LensProblem {
    double sWA = 1, sWO = 1, sOA = 1;   // interface tensions
    double bLower = 0, bUpper = 0;      // hydrostatic coefficients
    double theta = M_PI / 2;            // lower liquid's floor angle, radians
    double vLower = 0, vUpper = 0;      // volumes
};
struct LensCurve {
    QVector<double> r, z, phi;          // RK4 nodes, uniform in arc length
    double length = 0;
    double rAt(double s) const;         // cubic Hermite in arc length
    double zAt(double s) const;
};
struct LensSolution {
    bool ok = false;
    QString why;                        // failure reason
    double pLower = NAN, pUpper = NAN, floorR = NAN, apexWO = NAN, apexOA = NAN;
    double ringR = NAN, ringZ = NAN;
    double angle[3] = {NAN, NAN, NAN};  // through lower, upper, ambient (degrees)
    double energy = NAN, residual = NAN;
    int iterations = 0, start = -1;
    LensCurve wa, wo, oa;
};
LensSolution solveLens(const LensProblem &);
// Replaces the stacked-cylinder seed of a two-liquid floor design by the
// solved lens, keeping every vertex, edge and facet. Returns an empty string
// when applied, otherwise why the existing seed was kept.
QString applyLensSeed(const FluidDesign &effective, GeneratedStudy &);
}

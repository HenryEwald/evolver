#pragma once
#include "../authoring/modeldocument.h"
#include "sketch.h"
#include "regimesettings.h"
namespace Fluid {
using Id = Authoring::AuthorId;
struct Vec3Expr { QString x = "0", y = "0", z = "0"; };
struct Units {
    QString length = "mm", tension = "mN/m", density = "kg/m^3", pressure = "Pa", force = "uN";
    QString system = "si";                    // si | dimensionless (D-186)
    QString lengthScale = "1";                // dimensionless L0 expression
};
struct DesignParameter { Id id; QString name, expression; bool runtime = false; };
struct FluidSpec { Id id; QString name, tension, density, source; bool ambient = false; };   // expressions in design units
struct InterfaceTension { Id a, b; QString tension; };
enum class Role { Liquid, Gas, Wall, PinnedEdge, Ghost, Film, BoundaryCurve, Constraint, Obstacle };
enum class FeatureKind { Box, Cylinder, Sphere, SphericalCap, Plate, Rod, Ring, CylinderTank, BoxTank, Extrude, Revolve, DomedTank, FluidShape,
    Patch };                                   // D-259: one trimmed face with an exact surface (appended; order is the JSON kind list)
// D-259: a CAD reference body. Display only: never part of evaluate(),
// Checks, Generate or Apply. JSON "references" only when non-empty.
struct ReferenceSource { QString path, sha256, format, units; };
struct ReferenceBody {
    Id id; QString name; ReferenceSource source;
    QString up = "+z", scale = "1";
    Vec3Expr origin; Vec3Expr rotationAxis{"0", "0", "1"}; QString rotationDegrees = "0";
    QString cache; bool hidden = false;
};
// D-259: one loop of a Patch face, in design units; kinds[i] is the kind of
// the segment that starts at points[i]: 0 line, 1 arc (through the next point).
struct PatchLoop { QVector<Vec3Expr> points; QVector<int> kinds; };
// D-259: the reference face a converted value came from, for re-import.
struct FeatureLink { Id reference; QString face, key; bool isEmpty() const { return reference.isEmpty() && face.isEmpty() && key.isEmpty(); } };
struct Feature {
    Id id; QString name; FeatureKind kind = FeatureKind::Box; Role role = Role::Liquid;
    Id fluid;                                  // Liquid and Gas
    QMap<QString, QString> dims;               // kind-specific keys (FM1.6 table); Constraint: e1..e3, c1..c3, applies_to
    Vec3Expr origin; Vec3Expr rotationAxis{"0", "0", "1"}; QString rotationDegrees = "0";
    Id sketch; QString distance; bool symmetric = false;      // Extrude
    QString revolveDegrees = "360"; int axisEntity = -1;      // Revolve
    Id axisRef;                                // Revolve about a construction axis when axisEntity < 0
    bool profileOpen = false;                  // the profile index selects an open chain: a surface, no caps
    bool fixed = false;                        // BoundaryCurve: fix contact vertices and edges
    bool suppressed = false;
    QString meshLength;                        // optional override
    QString gasModel = "fixed_volume";         // Gas: fixed_volume | ideal_gas
    bool convex = false;                       // Wall: CONVEX gap energy
    QString wallSurface = "auto";              // Wall: auto | exact | boundary | levelset (RD-10)
    QString variableOffset;                    // Wall: design parameter name moved by virtual work, or empty
    // D-259, each written only when non-default:
    QVector<PatchLoop> loops;                  // Patch: outer loop first, then inner loops (holes)
    QString operation = "new";                 // Extrude, Revolve: new | join | cut | intersect
    QVector<Id> targets;                       // feature ids the operation applies to; empty: every touched body
    QString rim = "seal";                      // Cut through a Wall: seal | pinned | bore
    QString extentTo;                          // face reference for the Up to face extent
    FeatureLink link;                          // reference face this feature was converted from
};
struct ConstructionPlane { Id id; QString name; QString base = "xy"; QString offset = "0"; };   // base: xy | xz | yz
struct ConstructionAxis { Id id; QString name; Vec3Expr point; Vec3Expr direction{"0", "0", "1"}; };
struct ContactAngle { Id fluid, wall; QString degrees; };
struct Gravity {
    bool enabled = true;
    QString magnitude = "9.80665";
    Vec3Expr direction{"0", "0", "-1"};
    QString bond;                             // dimensionless Bond expression (D-186)
};
struct SteadySpin {                           // SE-FIT D3: rotation about an axis through `origin`
    bool enabled = false;
    QString speed = "0", unit = "rad/s";      // signed, right-handed about the axis
    Vec3Expr axis{"0","0","1"}, origin{"0","0","0"};
    bool isDefault() const;
};
struct Acceleration {
    QString model;
    QString body="Earth";
    QString mu,bodyRadius,altitude="320e3",omega;
    Vec3Expr axis{"0","0","1"},normal{"0","1","0"},cm{"0","0","0"};
    QString coefficient="hydrostatic",tidal="radial";
    SteadySpin spin;                          // independent of `model` and the orbit
    bool isDefault() const;
};
struct MeshSettings { QString targetLength = "0.25"; QString order = "linear"; };
// `solver`: "gradient" or "newton" (D-284); JSON "solver" only when not gradient.
struct StudySettings { int refinements = 3; int iterations = 20; QString tolerance = "1e-7"; int convergenceIterations = 2000; bool conjugateGradient = false; bool hessianInterleave = false; bool fixedScaleWindow = false; QString solver = "gradient"; };
struct SweepSettings {
    Id body;
    QString variable = "fill";
    QString from = "0.8", to = "0.2", step = "0.05";
    QVector<Vec3Expr> pushes;
    QString pushBond = "1";
    int maxIterations = 600;
    QString tolerance = "1e-7";
    int pushSteps = 30;
};
struct ReportScales { QString length, label; bool isDefault() const { return length.isEmpty(); } };   // CC-13
class FluidDesign {
public:
    static constexpr int FormatVersion = 1;
    Id id; QString name;
    Units units;
    QVector<DesignParameter> parameters;
    QVector<FluidSpec> fluids;
    QVector<InterfaceTension> tensions;
    QVector<Feature> features;
    QVector<Sketch> sketches;
    QVector<ConstructionPlane> planes;         // R5; JSON "planes" only when non-empty
    QVector<ConstructionAxis> axes;            // R5; JSON "axes" only when non-empty
    QVector<ReferenceBody> references;         // D-259; JSON "references" only when non-empty
    QVector<ContactAngle> angles;
    Gravity gravity; MeshSettings mesh; StudySettings study;
    Acceleration acceleration;
    RegimeSettings regime;                     // JSON "regime" only when not default
    ReportScales reportScales;                 // JSON "report_scales" only when set
    SweepSettings sweep;
    QByteArray userText;                       // the datafile text the user owns; never part of toJson()
    static FluidDesign created();              // D-284: empty() with the newton solver, for a new document
    static FluidDesign empty();                // air ambient + water liquid, units mm
    QJsonObject toJson() const;
    static std::optional<FluidDesign> fromJson(const QJsonObject &, QString *error);
    QByteArray serialize() const;              // QJsonDocument::Indented of toJson()
    bool sameDocument(const FluidDesign &) const;
    QString sha256Hex() const;                 // of serialize()
    const FluidSpec *fluid(const Id &) const;
    const Feature *feature(const Id &) const;
    const FluidSpec *ambient() const;
    const ReferenceBody *reference(const Id &) const;
    // Anything a saved .fe must keep in its design block: features, sketches,
    // construction planes and axes, and imported references (D-259).
    bool hasGeometry() const { return !features.isEmpty() || !sketches.isEmpty() || !planes.isEmpty() || !axes.isEmpty() || !references.isEmpty(); }
};
}

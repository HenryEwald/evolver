#pragma once
// SE-FIT D2 (Screen 10): a closed convex shell with planar walls, read from a
// triangle mesh. Scale, closure, orientation and convexity are checked before
// coplanar facets are grouped; every refusal names one reason. The groups
// become plane Patch walls that face the fluid, each linked to its source
// group, and the generator gives each an inward one-sided constraint. Pure: no
// widget, no file, no engine.
#include "refcache.h"
#include "../fluid/fluiddesign.h"
namespace Cad {
struct CavityGroup {
    QString name, kind;                      // "Side 2" of kind "Sides"; kind: Floor, Lid or Sides
    QString direction;                       // inward: "+Z", or "(0.6, 0, 0.8)"
    Fluid::Vec3 inward;
    int facets = 0;
    int face = -1;                           // index in CavityMesh::data.faces: the source group
};
struct CavityMesh {
    bool ok = false;
    QString why, check;                      // the first failed check: scale, closed, manifold, normals, convex, planes
    bool closed = false, convex = false;     // passed before the failure, for the form's rows
    bool turned = false;                     // every facet faced inward in the file
    int facets = 0;
    double capacity = 0;                     // m^3
    Fluid::Vec3 centroid, size;              // m
    double clearance = 0;                    // from the centroid to the nearest wall, m
    QVector<CavityGroup> groups;             // aligned with data.faces
    RefData data;                            // SI, outward facets, one planar face per group
};
constexpr int MaxCavityFacets = 100000;    // the form checks on the interface thread
constexpr int MaxCavityPlanes = 20;           // the engine's budget of global constraints
// file: as read, unhealed, with `metres` per coordinate unit. tolerance in m.
// perUnit and unit only write positions in messages.
CavityMesh planarCavity(const RefData &file, double metres, double tolerance, double perUnit, const QString &unit);
struct CavityOptions {
    QString name = "Cavity";
    bool seed = true;
    QString potential;                       // one of cavityPotentials; empty keeps the design's
};
QStringList cavityPotentials(const Fluid::FluidDesign &);
struct CavityDesign {
    std::optional<Fluid::FluidDesign> design;   // empty when refused
    QString why, note;
    QVector<Fluid::Id> walls;                // aligned with the groups
    Fluid::Id gas;
    double seedRadius = 0;                   // m
};
// The design with the cavity's walls and an optional gas start. reference is
// the hidden source record the walls link to; ids name the cavity, the gas and
// then each wall, so a preview keeps its identities.
CavityDesign cavityDesign(const Fluid::FluidDesign &, const CavityMesh &, const CavityOptions &, const Fluid::Id &reference, const QStringList &ids);
}

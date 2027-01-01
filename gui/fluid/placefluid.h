// gui/fluid/placefluid.h
// CC-6/CC-20 (Task 37): the pure model behind Place fluid. Builds the candidate
// design with one new FluidShape, finds the wall point under a click and owns
// the OK/Cancel outcome through a commit function. No widget, no engine.
#pragma once
#include "designchecks.h"
#include "prismwall.h"
#include <functional>
#include <optional>
namespace Fluid {
struct PlaceRequest {
    QString shape = "plug";                 // drop, plug, sleeve, bridge, blob
    Id source;                              // construction extrusion for a solid seed
    Id host;                                // a Tube wall feature id
    QString volume = "1", volumeMode = "physical", thickness, radius, centre;   // expressions in design units
    QString anchorS, anchorW;               // empty: the shape's defaults
    QString name;                           // empty: "<Shape> n"
};
// Unsuppressed Tube walls (Extrude, Wall, tube=inside), in design order.
QVector<Id> tubeWallHosts(const FluidDesign &);
QVector<Id> placeFluidHosts(const FluidDesign &);
QVector<Id> solidSeedSources(const FluidDesign &);
// The wall point nearest x: anchor_s by 256 samples in s and golden-section
// refinement, anchor_w by projection on the axis. Profile units; nothing for
// an empty profile or a non-finite point.
std::optional<QPair<double, double>> nearestWallAnchor(const PrismProfile &, const Vec3 &x);
// The anchor expressions for a click at x on the host, in design units; for a
// blob the centre half a radius inside the wall. False when the host is no Tube wall.
bool anchorFromPoint(const FluidDesign &, PlaceRequest &, const Vec3 &x, QString *why);
// Place on a sharp profile corner, preserving an existing axial pick.
bool anchorAtCorner(const FluidDesign &, PlaceRequest &, int segment, QString *why);
struct PlaceCandidate {
    FluidDesign design;
    Id feature;
    QStringList suppressed;                 // names of the shapes on the host this place suppresses
};
std::optional<PlaceCandidate> placeCandidate(const FluidDesign &, const PlaceRequest &, QString *why);
// The candidate's checks for the new shape, and whether OK may commit.
QVector<DesignCheck> placeChecks(const PlaceCandidate &);
bool placeBlocked(const QVector<DesignCheck> &);
// Task 39: the Browser's "Starting shapes" under each Tube wall.
struct ShapeEntry { Id id; QString name; bool active = false; };
struct ShapeGroup { Id host; QString hostName; QVector<ShapeEntry> shapes; };
QVector<ShapeGroup> startingShapeGroups(const FluidDesign &);
// Unsuppresses `shape` and suppresses the other shapes on its host (CC-20).
std::optional<FluidDesign> activateShape(const FluidDesign &, const Id &shape);
class PlaceFluidController {
public:
    using Commit = std::function<void(const FluidDesign &, const QString &what)>;
    PlaceFluidController(const FluidDesign &before, Commit);
    PlaceRequest request;
    std::optional<PlaceCandidate> candidate(QString *why) const;
    // One commit ("Place <shape>") when the candidate has no error; false otherwise.
    bool accept(QString *why);
    void cancel();
    bool finished() const { return done; }
    const FluidDesign &before() const { return opened; }
private:
    FluidDesign opened;
    Commit commit;
    bool done = false;
};
}

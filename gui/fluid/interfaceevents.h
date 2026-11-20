#pragma once
#include "interface.h"
#include <limits>
#include <optional>
namespace Fluid {
struct EventInput {
    QVector<Vec3> vertices; QVector<std::array<int,3>> facets;
    QVector<QVector<int>> loops;                     // from classifyInterface
    std::shared_ptr<const PrismProfile> profile;
    double proximityFactor = 0.5, wallFactor = 0.25; // CC-10 defaults
    int wrapEdges = 8;                               // same-loop separation, CC-10
    std::optional<Vec3> mirrorNormal;                // unit; plane through the profile centre (CC-22)
};
struct EventResult {
    double meanEdge = 0;
    double minWallRatio = std::numeric_limits<double>::infinity();   // min f / h over non-loop vertices
    double minSelfRatio = std::numeric_limits<double>::infinity();   // min distance / h between non-neighbouring facets
    double minLoopRatio = std::numeric_limits<double>::infinity();   // min distance / h between vertices of different loops, or of one loop at least wrapEdges apart both ways
    double minMirrorRatio = std::numeric_limits<double>::infinity(); // min |signed distance| / h of any vertex to the mirror plane
    QStringList events;               // subset of: wall_touch, self_proximity, loop_proximity, mirror_touch (existence adds contact_fold from the report)
};
EventResult detectEvents(const EventInput &);
}
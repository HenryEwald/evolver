#pragma once
#include "vecmath.h"
#include <QVector>
#include <array>
#include <functional>
namespace Fluid {
struct TopologyInput {
    QVector<Vec3> gasVertices;
    QVector<std::array<int,3>> gasFacets; // closed surface, indices into gasVertices
    std::function<double(const Vec3 &)> wallDistance; // >=0 inside; zero on wall
    std::function<bool(const Vec3 &)> insideTank;
    QVector<QVector<Vec3>> barriers; // simple planar vane polygons
    Vec3 axis{0,0,1},axisPoint,drain;
    Vec3 boxMin,boxMax;
    double contactTolerance=1e-6; int voxels=96; // cells along the longest box edge
};
struct TopologyRegion { double volume=0; bool hasDrain=false; };
struct TopologyResult {
    int contactVertices=0; double ringCoverage=0; bool ringClosed=false;
    QVector<TopologyRegion> regions; bool severed=false; double voxelSize=0;
    double reachableFraction=0;
};
// Advisory voxel estimates, never engine quantities. Throws std::invalid_argument
// for invalid geometry/settings, std::runtime_error for ambiguous parity.
TopologyResult classifyTopology(const TopologyInput &);
}

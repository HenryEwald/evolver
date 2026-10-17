#pragma once
#include "geometry.h"
#include "../theme.h"
#include <QSet>
#include <array>
namespace Fluid {
struct DesignTriangle { float p[3][3]; float n[3]; float rgba[4]; Id feature; int face; };
struct DesignEdge {std::array<float,6> p;Id feature;int face;bool construction=false;};
struct DesignScene {
    QVector<DesignTriangle> triangles;
    QVector<DesignTriangle> meshTriangles;
    QVector<std::array<float,6>> lines;
    QVector<std::array<float,6>> pinnedLines, meshLines, contactLines;
    // Zero-vane window perimeters (D-207), drawn 2 logical px in the seam colour.
    QVector<std::array<float,6>> windowLines;
    QVector<DesignEdge> pickEdges;
    // GUI-owned sketch curves, retained after Finish Sketch (D-179).
    QVector<DesignEdge> sketchEdges;
    double low[3]={0,0,0}, high[3]={0,0,0};
};
DesignScene tessellate(const QVector<Solid> &,const Theme::Tokens &,const QSet<Id> &hidden,const Id &selected);
// Design-only obstacle mid-surfaces use the same placed copies as generation.
DesignScene tessellateDesign(const FluidDesign &, const Theme::Tokens &, const QSet<Id> &hidden,
                            const Id &selected, QStringList *diagnostics = nullptr);
}

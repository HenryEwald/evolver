#pragma once
#include "geometry.h"
#include "../theme.h"
#include <QSet>
#include <array>
namespace Fluid {
struct DesignTriangle { float p[3][3]; float n[3]; float rgba[4]; Id feature; int face; };
struct DesignEdge {std::array<float,6> p;Id feature;int face;};
struct DesignScene {
    QVector<DesignTriangle> triangles;
    QVector<DesignTriangle> meshTriangles;
    QVector<std::array<float,6>> lines;
    QVector<std::array<float,6>> pinnedLines, meshLines, contactLines;
    QVector<DesignEdge> pickEdges;
    double low[3]={0,0,0}, high[3]={0,0,0};
};
DesignScene tessellate(const QVector<Solid> &,const Theme::Tokens &,const QSet<Id> &hidden,const Id &selected);
}

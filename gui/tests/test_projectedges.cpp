// D-259 Task 16: imported edges and silhouettes for the sketch Project tool.
#include "unit.h"
#include "cad/meshreaders.h"
#include "cad/projectedges.h"
#include "fluid/sketchedit.h"
#include "fluid/sketchgeom.h"
#include "fluid/vecmath.h"
#include <cmath>
using namespace Fluid;
using namespace Cad;

namespace {
std::optional<TriMesh> fixture(const QString &name)
{
    QString format, error;
    auto m = readMesh(":/cad/" + name, {}, &format, &error);
    if (m)
        heal(*m, 1e-6, true);
    return m;
}
bool closedLine(const QVector<QPointF> &l)
{
    return l.size() > 2 && l.first() == l.last();
}
QString num(double x) { return QString::number(x, 'g', 9); }
}

UNIT_SUITE(projectEdgesCube)
{
    const auto m = fixture("cube-flipped-binary.stl");
    u.check(m.has_value(), "cube fixture reads");
    if (!m)
        return;
    const auto sharp = sharpEdges(*m, 8);
    u.check(sharp.size() == 12, "a cube has 12 sharp edges, the face diagonals are not: " + QString::number(sharp.size()));
    // Seen along z the top and bottom squares coincide; vertical edges are points.
    const auto lines = projectSegments(sharp, frame({0, 0, 0}, {0, 0, 1}), 1, 1e-9);
    u.check(lines.size() == 1 && closedLine(lines[0]) && lines[0].size() == 5,
            "XY projection is one square of 4 corners: " + QString::number(lines.size()) + " lines, " + QString::number(lines.value(0).size()) + " points");
    const auto outline = silhouetteEdges(*m, {0, 0, 1});
    const auto seen = projectSegments(outline, frame({0, 0, 0}, {0, 0, 1}), 1, 1e-9);
    u.check(seen.size() == 1 && closedLine(seen[0]) && seen[0].size() == 5, "the silhouette along z is the same square");
    // A general direction shows a hexagonal outline.
    const auto skew = silhouetteEdges(*m, {1, 1, 1});
    const auto hexagon = projectSegments(skew, frame({0, 0, 0}, {1, 1, 1}), 1, 1e-9);
    u.check(hexagon.size() == 1 && closedLine(hexagon[0]) && hexagon[0].size() == 7,
            "the silhouette along (1, 1, 1) is a hexagon: " + QString::number(hexagon.value(0).size() - 1) + " corners");
}

UNIT_SUITE(projectEdgesCylinder)
{
    const auto m = fixture("cylinder-binary.stl");
    u.check(m.has_value(), "cylinder fixture reads");
    if (!m)
        return;
    // Facet steps of the R 60 shell stay under 8 degrees: only the two rims are sharp.
    const auto sharp = sharpEdges(*m, 8);
    const auto top = projectSegments(sharp, frame({0, 0, 0}, {0, 0, 1}), 1, 1e-6);
    u.check(top.size() == 1 && closedLine(top[0]), "XY: the two rims project to one closed curve");
    if (top.size() == 1) {
        double worst = 0;
        for (QPointF p : top[0])
            worst = std::max(worst, std::fabs(std::hypot(p.x(), p.y()) - 60));
        u.check(worst < 1e-4, "every rim sample lies on R 60: " + num(worst));
    }
    // Seen from the side, each rim is a line; the silhouette is the 120 x 186 rectangle.
    const auto side = frame({0, 0, 0}, {0, -1, 0});
    const auto rims = projectSegments(sharp, side, 1, 1e-6);
    u.check(rims.size() == 2 && rims[0].size() == 2 && rims[1].size() == 2, "XZ: each rim is one straight line");
    const auto outline = projectSegments(silhouetteEdges(*m, side.n), side, 1, 1e-6);
    u.check(outline.size() == 1 && closedLine(outline[0]) && outline[0].size() == 5, "XZ silhouette is a rectangle");
    if (outline.size() == 1) {
        double w = 0, lo = 1e9, hi = -1e9;
        for (QPointF p : outline[0]) {
            w = std::max(w, std::fabs(p.x()));
            lo = std::min(lo, p.y());
            hi = std::max(hi, p.y());
        }
        u.check(std::fabs(w - 60) < 1e-4 && std::fabs(hi - lo - 186) < 1e-3, "rectangle half width 60: " + num(w) + ", height " + num(hi - lo));
    }
    // Sketch units: millimetres in metres scale by 1000.
    const auto scaled = projectSegments(sharp, frame({0, 0, 0}, {0, 0, 1}), 1e-3, 1e-3);
    u.check(scaled.size() == 1 && std::fabs(std::hypot(scaled[0][0].x(), scaled[0][0].y()) - 60000) < 0.1, "unit divides the coordinates");
}

UNIT_SUITE(projectEdgesOpen)
{
    const auto m = fixture("open-box-binary.stl");
    u.check(m.has_value(), "open box fixture reads");
    if (!m)
        return;
    // Open rim edges always count; the result still chains into closed loops.
    const auto sharp = sharpEdges(*m, 8);
    u.check(sharp.size() == 12, "open box: 8 sharp edges and 4 open rim edges: " + QString::number(sharp.size()));
    const auto lines = projectSegments(sharp, frame({0, 0, 0}, {1, 0, 0}), 1, 1e-9);
    u.check(!lines.isEmpty(), "the open box projects");
}

UNIT_SUITE(projectPolylinesSketch)
{
    Sketch s;
    s.points = {{0, 0, 0}};
    s.constraints = {{0, ConstraintKind::Fixed, {0}, "0,0"}};
    QString why;
    const QVector<QVector<QPointF>> lines = {{{0, 0}, {10, 0}, {10, 5}}, {{20, 0}, {30, 0}, {30, 10}, {20, 0}}};
    const auto out = projectPolylines(s, lines, &why);
    u.check(out.has_value(), "open and closed polylines project: " + why);
    if (out) {
        int projected = 0;
        for (const auto &e : out->entities)
            projected += e.projected && e.kind == EntityKind::Line;
        u.check(projected == 5, "2 open segments and a 3-line loop: " + QString::number(projected));
        u.check(danglingReferences(*out).isEmpty(), "no dangling references");
    }
    u.check(!projectPolylines(s, {}, &why) && why == "Project found no edges", "nothing to project is refused: " + why);
    u.check(!projectPolylines(s, {{{1, 1}}}, &why), "a single sample is refused");
    u.check(!projectPolylines(s, {{{1, 1}, {1, 1}, {2, 2}}}, &why), "repeated samples are refused");
}

// SE-FIT E5 (D-EXP-8): review overlays on synthetic frames. The expected
// numbers are worked by hand from the unit cube (index = x + 2y + 4z), not from
// the code under test.
#include "unit.h"
#include "export/reviewoverlay.h"
#include "fluid/designscene.h"
#include <cmath>
#include <limits>
using namespace ReviewOverlay;
namespace {
const int kQuads[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};

// Adds a unit cube (outward triangles) at offset, vertex ids base+1..base+8.
// front: body on the outward side's interior (front body); back: the facets
// are written inward and name the body as back. skipTop drops the z = 1 face.
void addCube(StlExport::Source &s, const Vec3 &offset, int base, const QString &body, bool asBack = false, bool skipTop = false)
{
    for (int i = 0; i < 8; ++i)
        s.vertices.insert(QString::number(base + i + 1), {offset[0] + (i & 1), offset[1] + ((i >> 1) & 1), offset[2] + ((i >> 2) & 1)});
    for (int q = 0; q < 6; ++q) {
        if (skipTop && q == 1) continue;
        const int *v = kQuads[q];
        const int tris[2][3] = {{v[0], v[1], v[2]}, {v[0], v[2], v[3]}};
        for (const auto &t : tris) {
            StlExport::Facet f;
            f.ordinal = QString::number(s.facets.size() + 1);
            if (asBack) {
                f.vertices = {QString::number(base + t[0] + 1), QString::number(base + t[2] + 1), QString::number(base + t[1] + 1)};
                f.back = body;
            } else {
                f.vertices = {QString::number(base + t[0] + 1), QString::number(base + t[1] + 1), QString::number(base + t[2] + 1)};
                f.front = body;
            }
            s.facets.append(f);
        }
    }
    if (!s.bodies.contains(body)) { s.bodies.append(body); s.bodies.sort(); }
}
StlExport::Source cube(bool skipTop = false)
{
    StlExport::Source s;
    s.representation = "SOAPFILM";
    s.modelType = "LINEAR";
    addCube(s, {0, 0, 0}, 0, "1", false, skipTop);
    return s;
}
// Engine read of the source: every vertex gets h and a normal of sign * (p - centre).
FrameRead readOf(const StlExport::Source &s, double h, double sign, const Vec3 &centre = {0.5, 0.5, 0.5})
{
    FrameRead r;
    for (auto it = s.vertices.cbegin(); it != s.vertices.cend(); ++it) {
        VertexRead v;
        v.h = h;
        v.x = it.value();
        double n2 = 0;
        for (int k = 0; k < 3; ++k) { v.normal[k] = sign * (it.value()[k] - centre[k]); n2 += v.normal[k] * v.normal[k]; }
        for (int k = 0; k < 3; ++k) v.normal[k] /= std::sqrt(n2);
        r.vertices.insert(it.key(), v);
    }
    return r;
}
bool sameColour(const float *rgba, const QColor &c)
{
    return std::abs(rgba[0] - float(c.redF())) < 1e-6f && std::abs(rgba[1] - float(c.greenF())) < 1e-6f &&
           std::abs(rgba[2] - float(c.blueF())) < 1e-6f;
}
} // namespace

UNIT_SUITE(reviewOverlay)
{
    // Command and parsing.
    const QString cmd = overlayCommand("C:\\run\\scratch\\frame-3.txt");
    u.check(cmd.contains(">>> \"C:/run/scratch/frame-3.txt\""), "overlayCommand overwrites the file with forward slashes");
    u.check(cmd.contains("\\n") && cmd.contains("mean_curvature") && cmd.contains("vertexnormal[3]") && cmd.contains("bb.density"),
            "overlayCommand prints newline-terminated vertex and body records");
    FrameRead r;
    QString why = parseFrameRead("v 1 0.5 0 0 1 1 2 3\n\nb 1 1.25 0\n", &r);
    u.check(why.isEmpty() && r.vertices.size() == 1 && r.bodies.size() == 1, "parseFrameRead reads a vertex and a body: " + why);
    u.check(r.vertices.value("1").h == 0.5 && r.vertices.value("1").x[2] == 3 && r.vertices.value("1").normal[2] == 1 &&
                r.bodies[0].volume == 1.25 && r.bodies[0].density == 0,
            "parseFrameRead keeps the numbers");
    u.check(!parseFrameRead("v 1 nan 0 0 1 1 2 3\n", &r).isEmpty(), "parseFrameRead refuses a non-finite value");
    u.check(!parseFrameRead("v 1 0.5 0 0 1\n", &r).isEmpty(), "parseFrameRead refuses a short vertex record");
    u.check(!parseFrameRead("Error: no such file\n", &r).isEmpty(), "parseFrameRead refuses foreign text");
    u.check(!parseFrameRead("b 1 1 0\n", &r).isEmpty(), "parseFrameRead refuses a read with no vertices");

    // Sign convention: the declared value is positive for the outward closed cube
    // whichever way the engine's vertexnormal points.
    const StlExport::Source closed = cube();
    Curvature c = curvature(closed, readOf(closed, -2, -1));
    u.check(c.problem.isEmpty() && c.vertex.size() == 8 && c.unsupported == 0, "closed cube: 8 supported vertices: " + c.problem);
    u.check(c.low == 2 && c.high == 2 && c.mean == 2 && c.rmsDeviation == 0, "inward engine normal with h = -2 declares +2");
    c = curvature(closed, readOf(closed, 2, 1));
    u.check(c.problem.isEmpty() && c.low == 2 && c.high == 2, "outward engine normal with h = 2 declares +2");

    const StlExport::Source open = cube(true);
    c = curvature(open, readOf(open, 2, 1));
    u.check(c.problem.isEmpty() && c.unsupported == 4 && c.vertex.size() == 4, "open cube: the 4 top vertices are unsupported");
    bool topMissing = true;
    for (int i = 4; i < 8; ++i) topMissing = topMissing && !c.vertex.contains(QString::number(i + 1));
    u.check(topMissing, "open cube: no value (not zero) on the open rim");

    StlExport::Source quad = closed;
    quad.modelType = "QUADRATIC";
    c = curvature(quad, readOf(quad, 2, 1));
    u.check(!c.problem.isEmpty() && c.vertex.isEmpty(), "quadratic model has no curvature field");
    StlExport::Source string = closed;
    string.representation = "STRING";
    u.check(!curvature(string, readOf(string, 2, 1)).problem.isEmpty(), "string model has no curvature field");

    FrameRead moved = readOf(closed, 2, 1);
    moved.vertices["1"].x[0] = 0.1;
    c = curvature(closed, moved);
    u.check(!c.problem.isEmpty() && c.vertex.isEmpty(), "a moved vertex coordinate refuses the field");
    FrameRead missing = readOf(closed, 2, 1);
    missing.vertices.remove("8");
    u.check(!curvature(closed, missing).problem.isEmpty(), "a missing vertex record refuses the field");

    FrameRead side = readOf(closed, 2, 1);
    side.vertices["1"].normal = {1 / std::sqrt(2.0), -1 / std::sqrt(2.0), 0};
    c = curvature(closed, side);
    u.check(c.problem.isEmpty() && c.unsupported == 1 && !c.vertex.contains("1"), "a perpendicular engine normal is unsupported");

    // Per-triangle values follow the plan's triangles by exact coordinates.
    FrameRead ramped = readOf(closed, 0, 1);
    for (auto it = ramped.vertices.begin(); it != ramped.vertices.end(); ++it) it->h = it.key().toInt() - 1;
    c = curvature(closed, ramped);
    const StlExport::Plan plan = StlExport::plan(closed, StlExport::Options{});
    const QVector<double> values = triangleValues(plan, closed, c);
    bool match = plan.problem.isEmpty() && values.size() == plan.triangles.size() && values.size() == 12;
    for (int n = 0; match && n < values.size(); ++n) {
        double e = 0;
        for (const Vec3 &p : plan.triangles[n]) e += (p[0] + 2 * p[1] + 4 * p[2]) / 3.0;
        match = std::abs(values[n] - e) < 1e-12;
    }
    u.check(match, "triangleValues are the mean of the corner values (index = x + 2y + 4z)");
    c.problem = "Unsupported";
    bool allNaN = true;
    for (double v : triangleValues(plan, closed, c)) allNaN = allNaN && std::isnan(v);
    u.check(allNaN, "triangleValues are no-data when the field has a problem");

    // Volume centroids.
    StlExport::Source shifted;
    shifted.representation = "SOAPFILM";
    shifted.modelType = "LINEAR";
    addCube(shifted, {1, 2, 3}, 0, "1");
    FrameRead sr = readOf(shifted, 0, 1, {1.5, 2.5, 3.5});
    sr.bodies.append({"1", 1.1, 0});
    QVector<Centroid> cs = volumeCentroids(shifted, sr);
    u.check(cs.size() == 1 && cs[0].available, "shifted cube has a centroid");
    u.near(cs.value(0).c[0], 1.5, 1e-12, "centroid x");
    u.near(cs.value(0).c[1], 2.5, 1e-12, "centroid y");
    u.near(cs.value(0).c[2], 3.5, 1e-12, "centroid z");
    u.near(cs.value(0).volume, 1, 1e-12, "facet volume");
    u.check(!cs.value(0).note.isEmpty(), "engine volume 1.1 vs facet volume 1 gives a note");
    sr.bodies[0].volume = 1;
    u.check(volumeCentroids(shifted, sr).value(0).note.isEmpty(), "matching engine volume gives no note");

    StlExport::Source backed;
    addCube(backed, {0, 0, 0}, 0, "1", true);
    cs = volumeCentroids(backed, readOf(backed, 0, 1));
    u.check(cs.size() == 1 && cs[0].available && std::abs(cs[0].volume - 1) < 1e-12 && std::abs(cs[0].c[2] - 0.5) < 1e-12,
            "back-body facets are reversed: volume 1, centroid z 0.5");
    cs = volumeCentroids(open, readOf(open, 0, 1));
    u.check(cs.size() == 1 && !cs[0].available && cs[0].problem.startsWith("Unavailable"), "open body has no centroid: " + cs.value(0).problem);

    // Mass center.
    StlExport::Source two;
    addCube(two, {0, 0, 0}, 0, "1");
    addCube(two, {3, 0, 0}, 8, "2");
    FrameRead tr = readOf(two, 0, 1);
    tr.bodies = {{"1", 1, 0}, {"2", 1, 3}};
    MassCenter mc = massCenter(volumeCentroids(two, tr));
    u.check(!mc.available && mc.problem == "Unavailable - no density", "a body without density makes the mass center unavailable");
    tr.bodies[0].density = 1;
    mc = massCenter(volumeCentroids(two, tr));
    u.check(mc.available, "two dense bodies have a mass center");
    u.near(mc.c[0], 2.75, 1e-12, "mass center x is density weighted (plain centroid mean 2.0)");
    u.near(mc.c[1], 0.5, 1e-12, "mass center y");
    u.near(mc.mass, 4, 1e-12, "mass = sum rho V");
    u.check(!massCenter(volumeCentroids(open, readOf(open, 0, 1))).available, "no closed body: no mass center");

    // Ramp and colouring.
    u.check(ramp(0) == QColor(0x38, 0xc6, 0xe4) && ramp(1) == QColor(0xd9, 0xe1, 0x3a), "ramp ends are cyan and yellow");
    u.check(ramp(-1) == ramp(0) && ramp(2) == ramp(1), "ramp clamps");
    Fluid::DesignScene scene;
    scene.triangles.resize(2);
    const QColor noData(0x80, 0x80, 0x80);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    u.check(colourScene(scene, {nan, 1.0}, 0, 1, noData), "colourScene accepts matching sizes");
    u.check(sameColour(scene.triangles[0].rgba, noData) && sameColour(scene.triangles[1].rgba, ramp(1)),
            "NaN is no-data, the high end is yellow");
    u.check(!colourScene(scene, {1.0}, 0, 1, noData), "colourScene refuses a size mismatch");
}

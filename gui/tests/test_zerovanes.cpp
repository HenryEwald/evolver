#include "unit.h"
#include "fluid/convexpieces.h"
#include "fluid/containment.h"
#include "fluid/vaneset.h"
#include "fluid/seamseed.h"
#include "fluid/seamprogram.h"
#include "authoring/programsource.h"
#include "fluid/vecmath.h"
#include <QMap>
#include <QSet>
#include <cmath>
using namespace Fluid;
namespace {
// fe/vanetank-zero-thickness.fe: RD 1, HC 0.6, BB 0.5, VW 0.15, UVH 0.35, FILL 0.8, SA 0.9, SB 0.3.
const double Pi = std::acos(-1.0);
const double VTank = 2 * Pi * 0.6 + 4.0 / 3 * Pi * 0.5;
const double SH = (1 - 0.8) * VTank / (4 * (0.81 - 0.09));
PlateObstacle homeworkVane()
{
    const QVector<QPointF> outline{{0, -1.3}, {1.3, -1.3}, {1.3, -0.6}, {0.15, -0.6}, {0.15, 0.95}, {1.3, 0.95}, {1.3, 1.3}, {0, 1.3}};
    PlateObstacle plate;
    plate.origin = {0, 0, 0};
    plate.eu = {1, 0, 0};
    plate.ev = {0, 0, 1};
    plate.n = cross(plate.eu, plate.ev);
    QString error;
    plate.pieces = convexPieces(outline, &error);
    return plate;
}
Containment homeworkTank()
{
    return domedTank({0, 0, 0}, {0, 0, 1}, 1, 1.2, 0.5, 0.5);
}
VaneSet homeworkSet()
{
    QString error;
    auto set = radialVanes(homeworkVane(), {0, 0, 0}, {0, 0, 1}, 4, &error);
    set->window = *vaneWindow(*set, homeworkTank(), &error);
    return *set;
}
QVector<Vec3> diamond(double r, double z)
{
    return {{r, 0, z}, {0, r, z}, {-r, 0, z}, {0, -r, z}};
}
QString key(Vec3 p)
{
    auto c = [](double v) { return QString::number(std::round(v * 1e9) / 1e9 + 0.0, 'f', 9); };
    return c(p.x) + "," + c(p.y) + "," + c(p.z);
}
}
UNIT_SUITE(fluidVaneSet)
{
    u.check(shortest(0.15) == "0.15" && shortest(-0.6) == "-0.6" && shortest(1) == "1", "shortest round-trip text");
    u.check(linearText({0, -1, 0}, 0) == "-y" && linearText({0.5, 0, 0}, -0.25) == "0.5*x-0.25" && linearText({0, 0, 0}, 0) == "0", "linear text");
    QString error;
    const auto set = radialVanes(homeworkVane(), {0, 0, 0}, {0, 0, 1}, 4, &error);
    u.check(set.has_value(), "homework vane accepted: " + error);
    if (!set)
        return;
    u.check(norm(set->e1 - Vec3{1, 0, 0}) < 1e-12 && norm(set->e2 - Vec3{0, 1, 0}) < 1e-12, "copy 0 points along +x");
    u.check(vaneLabel(*set, 0) == "+x" && vaneLabel(*set, 1) == "+y" && vaneLabel(*set, 2) == "-x" && vaneLabel(*set, 3) == "-y", "axis labels");
    const auto window = vaneWindow(*set, homeworkTank(), &error);
    u.check(window.has_value(), "window derived: " + error);
    if (!window)
        return;
    u.near(window->s0, 0.15, 0, "window s0");
    u.near(window->s1, 1, 1e-12, "window s1");
    u.near(window->t0, -0.6, 0, "window t0");
    u.near(window->t1, 0.95, 0, "window t1");
    auto placed = *set;
    placed.window = *window;
    const auto vc = vaneConstraints(placed);
    QStringList listed;
    for (const auto &c : vc.list)
        listed.append(c.name + ":" + c.expression + (c.nonnegative ? ">=" : "="));
    const QStringList expected{"zv_lock_1:y>=", "zv_lock_2:x>=", "zv_lock_3:-x>=", "zv_lock_4:-y>=", "zv_plane_1:y=", "zv_plane_2:x=",
        "zv_win_1:(x-0.15)*(1-x)>=", "zv_win_2:(y-0.15)*(1-y)>=", "zv_win_3:(-x-0.15)*(1+x)>=", "zv_win_4:(-y-0.15)*(1+y)>=",
        "zv_height:(0.95-z)*(z+0.6)>="};
    u.check(listed == expected, "constraints equal the hand file's: " + listed.join(" "));
    u.check(vc.sectorLocks.value(0) == QStringList{"zv_lock_1", "zv_lock_2"} && vc.sectorLocks.value(3) == QStringList{"zv_lock_2", "zv_lock_4"}, "sector locks Q1 and Q4");
    u.check(vc.seam.value(2) == QStringList{"zv_plane_1", "zv_win_3", "zv_height"}, "seam constraints of the -x copy");
    const auto section = sectionPolygon(placed, homeworkTank(), 64, &error);
    u.check(section && section->first() == QPointF(0, -1.1) && section->last() == QPointF(0, 1.1), "section runs pole to pole");
    if (section) {
        const auto vanes = vaneRegion(placed, *section);
        u.check(vanes.size() == 3, "vane region is strip, bottom cap and top cap");
        double area = 0;
        const auto opening = windowRegion(placed, *section);
        for (int i = 0; i < opening.size(); ++i)
            area += opening[i].x() * opening[(i + 1) % opening.size()].y() - opening[(i + 1) % opening.size()].x() * opening[i].y();
        double reference = 0.85 * 1.2;
        for (int i = 0; i < 20000; ++i) {
            const double t = 0.6 + 0.35 * (i + 0.5) / 20000;
            reference += (std::sqrt(1 - std::pow((t - 0.6) / 0.5, 2)) - 0.15) * 0.35 / 20000;
        }
        u.near(area / 2, reference, 2e-3, "opening area");
    }
    u.check(!radialVanes(homeworkVane(), {0, 0, 0}, {0, 0, 1}, 1, &error) && error.contains("at least 2"), "one copy refused");
    u.check(!radialVanes(homeworkVane(), {0, 0, 0}, {0, 1, 0}, 4, &error) && error.contains("contain the copy axis"), "plane without the axis refused");
    auto both = homeworkVane();
    for (auto &piece : both.pieces)
        for (auto &p : piece)
            p.setX(p.x() - 0.5);
    u.check(!radialVanes(both, {0, 0, 0}, {0, 0, 1}, 4, &error) && error.contains("one side"), "outline across the axis refused");
    PlateObstacle notch = homeworkVane();
    notch.pieces.append({{0.5, 0.1}, {0.6, 0.1}, {0.6, 0.2}, {0.5, 0.2}});
    auto notched = radialVanes(notch, {0, 0, 0}, {0, 0, 1}, 4, &error);
    u.check(notched && !vaneWindow(*notched, homeworkTank(), &error) && error.contains("one rectangle"), "opening that is not a rectangle refused");

    // A frame vane: the opening is a hole and stops short of the wall.
    PlateObstacle frame = homeworkVane();
    frame.pieces = convexPieces({{0, -1.3}, {1.3, -1.3}, {1.3, 1.3}, {0, 1.3}},
        {{{0.15, -0.6}, {0.85, -0.6}, {0.85, 0.95}, {0.15, 0.95}}}, &error);
    auto framed = radialVanes(frame, {0, 0, 0}, {0, 0, 1}, 4, &error);
    const auto frameWindow = framed ? vaneWindow(*framed, homeworkTank(), &error) : std::optional<VaneWindow>{};
    u.check(frameWindow && frameWindow->s0 == 0.15 && frameWindow->s1 == 0.85 && frameWindow->wall == 1
        && frameWindow->t0 == -0.6 && frameWindow->t1 == 0.95, "frame opening derived: " + error);
    if (frameWindow && section) {
        framed->window = *frameWindow;
        const auto boxes = vaneRegion(*framed, *section);
        u.check(boxes.size() == 4, "frame region adds the outer strip");
        // The vane region and the opening tile the section.
        auto area = [](const QVector<QPointF> &q) {
            double a = 0;
            for (int i = 0; i < q.size(); ++i)
                a += q[i].x() * q[(i + 1) % q.size()].y() - q[(i + 1) % q.size()].x() * q[i].y();
            return a / 2;
        };
        double tiled = area(windowRegion(*framed, *section));
        for (const auto &box : boxes)
            tiled += area(box);
        u.near(tiled, area(*section), 1e-12, "frame region and opening tile the section");
    }
}

UNIT_SUITE(fluidSeamSeed)
{
    const auto set = homeworkSet();
    const auto vc = vaneConstraints(set);
    const auto ring = seamSeed(set, vc, diamond(0.9, 0), diamond(0.3, 0), -SH, SH, ringState(4));
    u.check(ring.errors.isEmpty(), "ring seed builds: " + ring.errors.join("; "));
    u.check(ring.mesh.vertices.size() == 32 && ring.mesh.triangles.size() == 64 && ring.edges == 96 && ring.euler == 0, "ring: 32/96/64, Euler 0");
    u.near(ring.volume, 0.2 * VTank, 1e-12, "ring volume is the gas volume at fill 0.8");
    // Hand file seed: vertices 11-26, edges 21-52, faces 1-16 (constraint 1 is global and omitted).
    const QMap<QString, QString> rename{{"ypos", "zv_lock_1"}, {"xpos", "zv_lock_2"}, {"xneg", "zv_lock_3"}, {"yneg", "zv_lock_4"},
        {"yzero", "zv_plane_1"}, {"xzero", "zv_plane_2"}, {"xpv", "zv_win_1"}, {"ypv", "zv_win_2"}, {"xnv", "zv_win_3"},
        {"ynv", "zv_win_4"}, {"vz", "zv_height"}};
    QMap<int, Vec3> hv;
    QMap<int, QStringList> hvTags;
    const double r[] = {0.9, 0.3};
    for (int ring2 = 0; ring2 < 2; ++ring2) {
        for (int level = 0; level < 2; ++level) {
            for (int k = 0; k < 4; ++k) {
                const int id = 11 + ring2 * 8 + level * 4 + k;
                const double z = level ? SH : -SH;
                const Vec3 p[] = {{r[ring2], 0, z}, {0, r[ring2], z}, {-r[ring2], 0, z}, {0, -r[ring2], z}};
                hv[id] = p[k];
                const QStringList tags[] = {{"yzero", "xpv", "vz"}, {"xzero", "ypv", "vz"}, {"yzero", "xnv", "vz"}, {"xzero", "ynv", "vz"}};
                hvTags[id] = tags[k];
            }
        }
    }
    struct HandEdge { int tail, head; QStringList tags; };
    const QStringList q1{"xpos", "ypos"};
    const QStringList q2{"xneg", "ypos"};
    const QStringList q3{"xneg", "yneg"};
    const QStringList q4{"xpos", "yneg"};
    const QStringList quads[] = {q1, q2, q3, q4};
    QMap<int, HandEdge> he;
    for (int k = 0; k < 4; ++k) {
        he[21 + k] = {11 + k, 11 + (k + 1) % 4, quads[k]};
        he[25 + k] = {15 + k, 15 + (k + 1) % 4, quads[k]};
        he[29 + k] = {11 + k, 15 + k, hvTags[11 + k]};
        he[33 + k] = {19 + k, 19 + (k + 1) % 4, quads[k]};
        he[37 + k] = {23 + k, 23 + (k + 1) % 4, quads[k]};
        he[41 + k] = {19 + k, 23 + k, hvTags[11 + k]};
        he[45 + k] = {19 + k, 11 + k, hvTags[11 + k]};
        he[49 + k] = {23 + k, 15 + k, hvTags[11 + k]};
    }
    QVector<QPair<QVector<int>, QStringList>> hf;
    for (int k = 0; k < 4; ++k) {
        const int n = (k + 1) % 4;
        hf.append({{21 + k, 29 + n, -(25 + k), -(29 + k)}, quads[k]});
        hf.append({{-(33 + k), 41 + k, 37 + k, -(41 + n)}, quads[k]});
        hf.append({{33 + k, 45 + n, -(21 + k), -(45 + k)}, quads[k]});
        hf.append({{-(37 + k), 49 + k, 25 + k, -(49 + n)}, quads[k]});
    }
    auto mapped = [&](QStringList tags) {
        for (auto &t : tags)
            t = rename.value(t, t);
        tags.sort();
        return tags;
    };
    QMap<QString, QStringList> expectedVertex;
    for (auto it = hv.cbegin(); it != hv.cend(); ++it)
        expectedVertex[key(it.value())] = mapped(hvTags[it.key()]);
    QSet<QString> expectedTriangles;
    QMap<QString, QStringList> expectedEdges;
    for (const auto &face : hf) {
        QVector<Vec3> corners;
        for (int signedEdge : face.first) {
            const auto &e = he[std::abs(signedEdge)];
            corners.append(hv[signedEdge > 0 ? e.tail : e.head]);
        }
        Vec3 centre;
        for (const auto &c : corners)
            centre = centre + c;
        centre = centre * 0.25;
        expectedVertex[key(centre)] = mapped(face.second);
        for (int i = 0; i < 4; ++i) {
            const QString a = key(centre);
            const QString b = key(corners[i]);
            const QString c = key(corners[(i + 1) % 4]);
            expectedTriangles.insert(a + "|" + b + "|" + c);
            expectedEdges[a < b ? a + "|" + b : b + "|" + a] = mapped(face.second);
        }
    }
    for (const auto &e : he)
        expectedEdges[key(hv[e.tail]) < key(hv[e.head]) ? key(hv[e.tail]) + "|" + key(hv[e.head]) : key(hv[e.head]) + "|" + key(hv[e.tail])] = mapped(e.tags);
    QMap<QString, QStringList> actualVertex;
    for (int i = 0; i < ring.mesh.vertices.size(); ++i) {
        auto tags = ring.vertexConstraints[i];
        tags.sort();
        actualVertex[key(ring.mesh.vertices[i].p)] = tags;
    }
    u.check(actualVertex == expectedVertex, "vertex positions and constraints equal the hand seed");
    QSet<QString> actualTriangles;
    for (const auto &t : ring.mesh.triangles) {
        const QString a = key(ring.mesh.vertices[t.v[0]].p);
        const QString b = key(ring.mesh.vertices[t.v[1]].p);
        const QString c = key(ring.mesh.vertices[t.v[2]].p);
        actualTriangles.insert(a + "|" + b + "|" + c);
    }
    u.check(actualTriangles == expectedTriangles, "64 oriented triangles equal the hand seed fanned at face centres");
    QMap<QString, QStringList> actualEdges;
    for (auto it = ring.edgeConstraints.cbegin(); it != ring.edgeConstraints.cend(); ++it) {
        const QString a = key(ring.mesh.vertices[it.key().first].p);
        const QString b = key(ring.mesh.vertices[it.key().second].p);
        auto tags = it.value();
        tags.sort();
        actualEdges[a < b ? a + "|" + b : b + "|" + a] = tags;
    }
    u.check(actualEdges == expectedEdges, "96 edges and their constraints equal the hand seed");
    const auto seeds = standardSeeds(4);
    QStringList names;
    for (const auto &s : seeds)
        names.append(s.name + "=" + seedStateText(s.state));
    u.check(names == QStringList{"W4 ring=keep=1111;open=1111", "W3=keep=1111;open=1110", "W2=keep=1101;open=1100", "W1=keep=1100;open=0100"},
        "standard seeds match PT2-ring-seeds.cjs: " + names.join(" "));
    const int expectedCounts[][4] = {{32, 64, 96, 0}, {38, 72, 108, 2}, {30, 56, 84, 2}, {22, 40, 60, 2}};
    const double fractions[] = {1, 1, 0.75, 0.5};
    for (int i = 0; i < seeds.size(); ++i) {
        const auto seed = seamSeed(set, vc, diamond(0.9, 0), diamond(0.3, 0), -SH, SH, seeds[i].state);
        const auto summary = summarizeSeed(seeds[i].state, 4);
        u.check(seed.errors.isEmpty() && summary.valid && summary.name == seeds[i].name, seeds[i].name + " valid and named");
        u.check(seed.mesh.vertices.size() == expectedCounts[i][0] && seed.mesh.triangles.size() == expectedCounts[i][1]
            && seed.edges == expectedCounts[i][2] && seed.euler == expectedCounts[i][3] && summary.euler == expectedCounts[i][3],
            seeds[i].name + " counts " + QString::number(seed.mesh.vertices.size()) + "/" + QString::number(seed.edges) + "/" + QString::number(seed.mesh.triangles.size()));
        u.near(seed.volume, fractions[i] * 0.2 * VTank, 1e-12, seeds[i].name + " volume");
    }
    const auto parsed = parseSeedState("keep=1101;open=1100", 4);
    u.check(parsed && parsed->keep == seeds[2].state.keep && parsed->open == seeds[2].state.open, "seed state text round trip");
    u.check(!parseSeedState("keep=11;open=11", 4) && !parseSeedState("keep=1121;open=1100", 4), "malformed seed state refused");
    const auto variants = parseSeedVariants(seedVariantsText(seeds), 4);
    u.check(variants.size() == 4 && variants[2].name == "W2" && variants[2].sweep, "variant list round trip");
    SeedState split{{true, false, true, false}, {false, false, false, false}};
    const auto splitSummary = summarizeSeed(split, 4);
    u.check(!splitSummary.valid && splitSummary.why.contains("2 separate pieces"), "two separate pieces refused");
    const auto off = seamSeed(set, vc, diamond(0.9, 0), {{0.5, 0.1, 0}, {0.6, 0.1, 0}, {0.6, 0.2, 0}}, -SH, SH, ringState(4));
    u.check(!off.errors.isEmpty() && off.errors.join(" ").contains("once around"), "inner loop not around the axis refused");
    const auto inverted = seamSeed(set, vc, diamond(0.3, 0), diamond(0.9, 0), -SH, SH, ringState(4));
    u.check(inverted.errors.join(" ").contains("inside the outer loop"), "inner loop outside the outer loop refused");
}

UNIT_SUITE(fluidSeamProgram)
{
    SeamProgramInputs in;
    in.set = homeworkSet();
    in.constraints = vaneConstraints(in.set);
    in.tankExpression = "1-(x^2+y^2)";
    in.tankVolume = VTank;
    in.bond = 0.3;
    in.acceleration = {0, 1, 0};
    in.seedName = "W2";
    in.seedEuler = 2;
    in.pushes = {{1, 0, 0}};
    in.moments = {"moment_Gas_x", "moment_Gas_y", "moment_Gas_z"};
    in.patches = {{"zv_plane_1", {0, 0.15, 0, 0, -0.6, 0.95}}};
    in.displayConstraints = {"zv_plane_1", "zv_plane_2"};
    const QString text = seamProgramText(in);
    u.check(seamMeshTarget(in) == 4096, "mesh target 64*4^3");
    u.check(text.contains("fluid_seed_name := \"W2\";") && text.contains("fluid_seed_chi := 2;"), "seed identity");
    u.check(text.contains("if vv.on_constraint zv_win_1 and (vv.x-0.15)*(1-vv.x) < -1e-8 then bad := 1;"), "window check text");
    u.check(text.contains("if vv.on_constraint zv_plane_2 and abs(vv.x) > 1e-8 then bad := 1;"), "plane check text");
    u.check(text.contains("return 1-(xx^2+yy^2);"), "tank function");
    u.check(text.contains("fluid_pushrelax(1,0,0,0.1,30,1500); fluid_polish(1500);"), "V25c push row");
    u.check(text.contains("\"W2 +x\""), "push row label");
    u.check(text.contains("  r; g 20; u; V; V; V;\n  r; g 20; u; V; V; V;\n  r; g 30; u; V; V; V;\n"), "hand gomesh schedule");
    u.check(!text.contains("u 3") && !text.contains("V 3") && !text.contains("g steps"), "no opaque forms");
    const auto imported = Authoring::importProgramText(text.toUtf8());
    QStringList opaque;
    for (const auto &o : imported.opaque)
        opaque.append(o.label);
    u.check(imported.valid && imported.opaque.isEmpty(), "imports as typed Program blocks: " + opaque.join("; "));
    const auto audit = parseSeamAudit("FLUID_SEAM_AUDIT,W2,0,0,0,4.64,9.8,5e-10,350,1,1.2e-8,2,0,0,2,0.812876,0,4726,5.58051");
    u.check(audit && audit->seed == "W2" && audit->facets == 4726 && audit->windows == 2, "audit line parsed");
    u.check(!parseSeamAudit("FLUID_SEAM_AUDIT,W2,0") && !parseSeamAudit("FLUID_SWEEP,1,2"), "short or foreign lines refused");
    if (audit) {
        const Vec3 zero;
        u.check(seamRowState(*audit, 4096, 0, zero, zero, {0.37, 0.37, 0.01}, {-0.09, -0.09, 0}, 1.17286) == "valid", "valid row");
        auto wall = *audit;
        wall.wall = 15;
        u.check(seamRowState(wall, 4096, 0, zero, zero, zero, zero, 1.17286) == "wall contact", "wall contact row");
        auto collapsed = *audit;
        collapsed.collapsed = 1;
        collapsed.wall = 3;
        u.check(seamRowState(collapsed, 4096, 0, zero, zero, zero, zero, 1.17286) == "collapsed crossing", "collapse outranks wall contact");
        u.check(seamRowState(*audit, 4096, 0.3, {0, 1, 0}, zero, {0, -0.1, 0}, {0, 0.1, 0}, 1.17286) == "buoyancy", "buoyancy sign checked");
    }
}

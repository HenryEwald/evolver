#include "unit.h"
#include "fluid/convexpieces.h"
#include "fluid/obstacle.h"
#include "fluid/obstacleunion.h"
#include <QDir>
#include <QFile>
#include <cmath>
#include <random>
using namespace Fluid;
namespace {
QString number(double value)
{
    return QString::number(value, 'g', 17);
}
QString arguments(Vec3 p)
{
    return number(p.x) + "," + number(p.y) + "," + number(p.z);
}
Vec3 world(const PlateObstacle &o, Vec3 local)
{
    return o.origin + o.eu * local.x + o.ev * local.y + o.n * local.z;
}
}
UNIT_SUITE(fluidObstacleText)
{
    PlateObstacle square;
    square.pieces = {{{0, 0}, {1, 0}, {1, 1}}, {{0, 0}, {1, 1}, {0, 1}}};
    u.check(!plateDistanceText(square).contains(" ? "), "orthogonal union eliminates diagonal partition branch");
    u.check(plateDistanceText(square).startsWith("maximum(abs("), "normal absolute distance is first tie branch at interior midpoint");
    PlateObstacle notch;
    QString error;
    notch.pieces = convexPieces({{0, 0}, {2, 0}, {2, 2}, {1, 2}, {1, 1}, {0, 1}}, &error);
    u.check(error.isEmpty() && !plateDistanceText(notch).contains(" ? "), "nonconvex orthogonal union uses exact slabs");
    u.near(plateDistance(notch, {0.5, 1.5, 0}), 0.5, 1e-12, "notch remains outside union");
    PlateObstacle vane;
    vane.pieces = convexPieces({{0, -1.2}, {1.2, -1.2}, {1.2, .6}, {.85, .6}, {.85, -.6}, {0, -.6}}, &error);
    u.check(error.isEmpty() && !plateDistanceText(vane).contains(" ? "), "reference trapezoid partition uses exact rectangular union");
    PlateObstacle strip;
    strip.pieces = {{{1.2, -1.2}, {1.2, .6}, {.85, .6}, {.85, -1.2}}};
    bool sourceEndpoints = true;
    for (const auto &edge : plateBoundary(strip))
        sourceEndpoints = sourceEndpoints && strip.pieces[0].contains(edge.a) && strip.pieces[0].contains(edge.b);
    u.check(sourceEndpoints, "unsplit boundary retains exact stored endpoints instead of a+(b-a)");
    PlateObstacle reference = vane;
    reference.pieces += QVector<QVector<QPointF>>{{{0, .95}, {1.2, .95}, {1.2, 1.2}, {0, 1.2}}};
    const auto opposite = rotatedCopy(reference, {}, reference.ev, std::acos(-1.0));
    QStringList groupErrors;
    const auto groups = obstacleCrossingGroups({reference, opposite}, &groupErrors);
    u.check(groupErrors.isEmpty() && groups.size() == 2, "opposing disconnected reference profiles form one physical coplanar union");
    if (groups.size() == 2) {
        const QString text = plateDistanceText(groups[0]);
        u.check(!text.contains(" ? ") && text.size() < 1600, "full reference union emits compact exact slab field");
        u.near(crossingDepth(groups[0], {.95, -.6, -1}, {.95, -.6, 1}), .1, 1e-12, "union strip-outflow junction has physical depth");
        u.near(crossingDepth(groups[0], {0, -.8, -1}, {0, -.8, 1}), .2, 1e-12, "opposing outflow seam is interior");
        u.near(plateDistance(groups[0], {.5, .8, .1}), std::hypot(.1, .15), 1e-12, "upper strip gap stays clear with rounded cap distance");
    }
    PlateObstacle ring;
    ring.pieces = {{{0, 0}, {3, 0}, {3, 1}, {0, 1}}, {{0, 2}, {3, 2}, {3, 3}, {0, 3}},
        {{0, 1}, {1, 1}, {1, 2}, {0, 2}}, {{2, 1}, {3, 1}, {3, 2}, {2, 2}}};
    u.check(!plateDistanceText(ring).contains(" ? "), "orthogonal union with hole uses exact slabs");
    u.near(plateDistance(ring, {1.5, 1.5, 0}), 0.5, 1e-12, "hole remains outside union");
    PlateObstacle disconnected;
    disconnected.pieces = {{{0, 0}, {1, 0}, {1, 1}, {0, 1}}, {{2, 2}, {3, 2}, {3, 3}, {2, 3}}};
    u.check(!plateDistanceText(disconnected).contains(" ? "), "disconnected orthogonal union uses exact slabs");
    PlateObstacle slanted = square;
    slanted.pieces = {{{0, 0}, {1, 0}, {1 + 1e-14, 1}, {0, 1}}};
    u.check(plateDistanceText(slanted).contains(" ? "), "even tiny actual slanted boundary retains general field");
    u.check(plateDistanceText(slanted).startsWith("maximum(abs("), "general field also retains midpoint normal");
    PlateObstacle rotated = rotatedCopy(notch, {2, -3, 0}, {1, 2, 3}, 0.37);
    u.check(!plateDistanceText(rotated).contains(" ? "), "world rotated and translated local rectangles stay exact");

    QString commands;
    QString expected;
    int probes = 0;
    QVector<PlateObstacle> cases{square, notch, ring, disconnected, slanted, rotated, vane};
    if (groups.size() == 2)
        cases.append(groups[0]);
    std::mt19937_64 random(0x11A013);
    std::uniform_real_distribution<double> plane(-1, 4);
    auto emitProbe = [&](const QString &expression, double value) {
        commands += "printf \"OBS_TEXT_CLI " + QString::number(probes) + " %.17g\\n\", " + expression + "\n";
        expected += QString::number(probes++) + "\t" + number(value) + "\n";
    };
    for (int k = 0; k < cases.size(); ++k) {
        const auto &o = cases[k];
        const QString name = "obs_text_" + QString::number(k);
        QString expression = plateDistanceText(o, {"xx", "yy", "zz"});
        expression.replace(",", ",\n");
        commands += "function real " + name + "(real xx,real yy,real zz) { return\n" + expression + "; }\n";
        // Both sides of free corners, actual corners, shared seams and random
        // points exercise the emitted field against the independent C++ path.
        QVector<Vec3> points{{0, 0, .3}, {1, 1, .3}, {1 - 1e-7, 1 + 1e-7, .3},
            {1 + 1e-7, 1 - 1e-7, .3}, {1.5, 1.5, .3}, {.5, .5, .3}, {2, 2, .3},
            {.5, .5, 0}, {1, 1, 0}, {1 + 1e-7, 1 - 1e-7, 0}, {1.5, 1.5, 0}};
        for (int i = 0; i < 100; ++i)
            points.append({plane(random), plane(random), .3});
        for (const auto &local : points) {
            const Vec3 p = world(o, local);
            emitProbe(name + "(" + arguments(p) + ")", plateDistance(o, p));
        }
        // Central and one-sided difference witnesses around a rounded free
        // corner compare the same formula evaluations without changing a gate.
        const Vec3 p = world(o, {1, 1, .3});
        for (const auto &axis : QVector<Vec3>{o.eu, o.ev, o.n}) {
            const Vec3 before = p - axis * 1e-5;
            const Vec3 after = p + axis * 1e-5;
            const QString at = name + "(" + arguments(p) + ")";
            const QString a = name + "(" + arguments(before) + ")";
            const QString b = name + "(" + arguments(after) + ")";
            emitProbe("(" + b + "-" + at + ")", plateDistance(o, after) - plateDistance(o, p));
            emitProbe("(" + at + "-" + a + ")", plateDistance(o, p) - plateDistance(o, before));
        }
    }
    commands += "q\nq\n";
    const auto evidence = qEnvironmentVariable("EVOLVER_OBSTACLE_TEXT_EVIDENCE_DIR");
    if (!evidence.isEmpty()) {
        QDir().mkpath(evidence);
        QFile script(QDir(evidence).filePath("text-cli-probes.cmd"));
        QFile baseline(QDir(evidence).filePath("text-cli-expected.tsv"));
        const bool opened = script.open(QIODevice::WriteOnly) && baseline.open(QIODevice::WriteOnly);
        const bool written = opened && script.write(commands.toUtf8()) == commands.toUtf8().size()
            && baseline.write(expected.toUtf8()) == expected.toUtf8().size();
        u.check(written, "export exact optimized expressions and " + QString::number(probes) + " CLI witnesses");
    }
}

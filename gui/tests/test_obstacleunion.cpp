#include "unit.h"
#include "fluid/obstacleunion.h"
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <algorithm>
#include <limits>
using namespace Fluid;
namespace {
PlateObstacle rectangle(double left, double right, double bottom, double top, double h = 0.02)
{
    PlateObstacle result;
    result.halfThickness = h;
    result.pieces = {{{left, bottom}, {right, bottom}, {right, top}, {left, top}}};
    return result;
}
Vec3 world(const PlateObstacle &o, Vec3 local)
{
    return o.origin + o.eu * local.x + o.ev * local.y + o.n * local.z;
}
double depth(const PlateObstacle &o, double x, double y)
{
    return crossingDepth(o, world(o, {x, y, -1}), world(o, {x, y, 1}));
}
QString number(double value)
{
    return QString::number(value, 'g', 17);
}
QString arguments(Vec3 point)
{
    return number(point.x) + "," + number(point.y) + "," + number(point.z);
}
QString wrapped(const QString &expression)
{
    const QRegularExpression tokens("[A-Za-z_][A-Za-z_0-9]*|(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]+)?|>=|<=|==|!=|&&|\\|\\||\\S");
    auto matches = tokens.globalMatch(expression);
    QString result;
    int column = 0;
    while (matches.hasNext()) {
        const QString token = matches.next().captured();
        if (column + token.size() + 1 > 180) {
            result += '\n';
            column = 0;
        }
        result += token + ' ';
        column += token.size() + 1;
    }
    return result;
}
}
UNIT_SUITE(fluidObstacleUnion)
{
    QStringList errors;
    const PlateObstacle left = rectangle(-1, 0, -1, 1);
    const PlateObstacle right = rectangle(0, 1, -1, 1);
    u.check(obstacleCrossingGroups({}, &errors).isEmpty() && errors.isEmpty(), "no obstacles need no crossing group");
    u.near(depth(left, 0, 0), 0, 1e-12, "individual rectangle has seam-sensitive zero depth");
    const auto halves = obstacleCrossingGroups({left, right}, &errors);
    u.check(errors.isEmpty() && halves.size() == 2, "half-square union preserves input count");
    if (halves.size() != 2)
        return;
    u.near(depth(halves[0], 0, 0), 1, 1e-12, "first half sees physical square exposed depth");
    u.near(depth(halves[1], 0, 0), 1, 1e-12, "second half sees same physical union depth");
    u.near(depth(halves[0], 1.3, 1.4), -0.5, 1e-12, "physical union retains signed exterior corner distance");
    u.check(halves[0].pieces.size() == 2 && halves[1].pieces == halves[0].pieces,
            "touching nonoverlapping pieces reuse D-189 partition cancellation");
    u.near(plateDistance(left, {0.5, 0, 0}), 0.5, 1e-12, "individual distance geometry is unchanged");

    PlateObstacle reflected = left;
    reflected.eu = {-1, 0, 0};
    reflected.n = {0, 0, -1};
    const auto reflectedGroup = obstacleCrossingGroups({left, reflected}, &errors);
    u.check(errors.isEmpty() && reflectedGroup.size() == 2, "opposite normal with reflected basis groups as coplanar");
    if (reflectedGroup.size() == 2) {
        u.near(depth(reflectedGroup[1], 0, 0), 1, 1e-12, "reflection restores CCW before shared seam cancellation");
        u.near(dot(reflectedGroup[1].eu, left.eu), 1, 1e-12, "first physical frame is canonical for every copy");
    }
    PlateObstacle oppositeNormal = right;
    oppositeNormal.n = {0, 0, -1};
    QStringList frameErrors;
    const auto normalGroup = obstacleCrossingGroups({left, oppositeNormal}, &frameErrors);
    u.check(!frameErrors.isEmpty() && normalGroup.isEmpty(), "left-handed frame violates n=eu cross ev contract");

    const auto partial = obstacleCrossingGroups({left, rectangle(0, 1, 0, 1)}, &errors);
    u.check(errors.isEmpty() && partial.size() == 2, "partial shared edge accepted");
    if (partial.size() == 2) {
        u.near(depth(partial[0], 0, 0.5), 0.5, 1e-12, "partial seam uses exposed notch corner");
        u.near(depth(partial[0], 0, 0), 0, 1e-12, "exposed partial-edge endpoint remains boundary");
    }
    const auto junction = obstacleCrossingGroups({left, rectangle(0, 1, -1, 0), rectangle(0, 1, 0, 1)}, &errors);
    u.check(errors.isEmpty() && junction.size() == 3, "T-junction joins transitively");
    if (junction.size() == 3)
        u.near(depth(junction[2], 0, 0), 1, 1e-12, "T-junction point uses complete physical exterior");

    PlateObstacle movedLeft = rotatedCopy(left, {}, {1, 2, 3}, 0.73);
    PlateObstacle movedRight = rotatedCopy(right, {}, {1, 2, 3}, 0.73);
    movedLeft.origin = movedLeft.origin + Vec3{3, -2, 4};
    movedRight.origin = movedRight.origin + Vec3{3, -2, 4};
    // Independently translated local origin/basis represents the same right half.
    movedRight.origin = movedRight.origin + movedRight.eu * 2;
    for (auto &piece : movedRight.pieces) {
        for (auto &p : piece)
            p.setX(p.x() - 2);
    }
    const auto moved = obstacleCrossingGroups({movedLeft, movedRight}, &errors);
    u.check(errors.isEmpty() && moved.size() == 2, "translated origins and arbitrary 3D rotation group");
    if (moved.size() == 2)
        u.near(crossingDepth(moved[1], world(movedLeft, {0, 0, -1}), world(movedLeft, {0, 0, 1})),
               1, 1e-12, "world crossing maps correctly into canonical physical frame");

    PlateObstacle vane;
    vane.eu = {0, 1, 0};
    vane.ev = {0, 0, 1};
    vane.n = {1, 0, 0};
    vane.pieces = {{{0, -1.2}, {1.2, -1.2}, {1.2, -0.6}, {0, -0.6}},
                   {{0.85, -0.6}, {1.2, -0.6}, {1.2, 0.6}, {0.85, 0.6}},
                   {{0, 0.95}, {1.2, 0.95}, {1.2, 1.2}, {0, 1.2}}};
    QVector<PlateObstacle> vanes;
    for (int i = 0; i < 4; ++i)
        vanes.append(rotatedCopy(vane, {}, {0, 0, 1}, i * std::acos(-1.0) / 2));
    const auto caps = obstacleCrossingGroups(vanes, &errors);
    u.check(errors.isEmpty() && caps.size() == 4, "opposing reference vanes form two coplanar physical groups");
    if (caps.size() == 4) {
        u.near(crossingDepth(caps[0], {-1, 0, -0.9}, {1, 0, -0.9}), 0.3, 1e-12,
               "bottom cap axis seam has positive exposed depth");
        u.near(crossingDepth(caps[2], {-1, 0, 1.075}, {1, 0, 1.075}), 0.125, 1e-12,
               "vent cap axis seam has positive exposed depth");
        u.check(caps[0].pieces == caps[2].pieces && caps[1].pieces == caps[3].pieces,
                "physical order and paired function count are retained");
    }

    auto refused = [&](const QVector<PlateObstacle> &input, const QString &reason, const QString &name) {
        QStringList diagnostics;
        const auto result = obstacleCrossingGroups(input, &diagnostics);
        u.check(result.isEmpty() && !diagnostics.isEmpty() && diagnostics.join(" ").contains(reason), name);
    };
    refused({left, rectangle(-0.5, 1, -1, 1)}, "overlapping", "true interior overlap explicitly refused");
    refused({left, left}, "overlapping", "coincident physical copies explicitly refused");
    refused({rectangle(-2, 2, -2, 2), rectangle(-1, 1, -1, 1)}, "overlapping",
            "contained physical copies explicitly refused");
    refused({left, rectangle(0, 1, -1, 1, 0.03)}, "unequal", "shared-edge unequal h explicitly refused");
    refused({left, rectangle(0, 1, 1, 2, 0.03)}, "unequal", "shared-point unequal h explicitly refused");
    const auto distant = obstacleCrossingGroups({left, rectangle(2, 3, -1, 1, 0.03)}, &errors);
    u.check(errors.isEmpty() && distant.size() == 2 && distant[0].pieces == left.pieces
            && distant[1].halfThickness == 0.03 && distant[1].pieces.size() == 1,
            "distant coplanar unequal h retain individual crossing geometry");
    PlateObstacle above = right;
    above.origin.z = 0.1;
    above.halfThickness = 0.03;
    const auto parallel = obstacleCrossingGroups({left, above}, &errors);
    u.check(errors.isEmpty() && parallel.size() == 2 && parallel[0].pieces.size() == 1,
            "parallel separated planes remain independent with different h");
    PlateObstacle farLeft = left;
    PlateObstacle farRight = right;
    farLeft.origin.x = 1e7;
    farRight.origin.x = 1e7;
    farRight.origin.z = 1e-7;
    farLeft.halfThickness = 1e-9;
    farRight.halfThickness = 1e-9;
    const auto translatedParallel = obstacleCrossingGroups({farLeft, farRight}, &errors);
    u.check(errors.isEmpty() && translatedParallel.size() == 2
            && translatedParallel[0].pieces.size() == 1 && translatedParallel[1].pieces.size() == 1,
            "large common tangential translation cannot merge exactly separated planes");
    if (translatedParallel.size() == 2)
        u.near(depth(translatedParallel[0], 0, 0), 0, 1e-12,
               "translated separated half-square retains exposed seam depth zero");
    farRight.origin.z = 0;
    const auto translatedHalves = obstacleCrossingGroups({farLeft, farRight}, &errors);
    u.check(errors.isEmpty() && translatedHalves.size() == 2 && translatedHalves[0].pieces.size() == 2,
            "same-plane half-square still merges after large common translation");
    if (translatedHalves.size() == 2)
        u.near(depth(translatedHalves[0], 0, 0), 1, 1e-12,
               "large translated actual union retains positive physical seam depth");
    PlateObstacle wideLeft = rectangle(-1e7, 0, -1, 1, 1e-9);
    PlateObstacle wideRight = rectangle(0, 1e7, -1, 1, 1e-9);
    wideRight.origin.z = 1e-7;
    const auto wideParallel = obstacleCrossingGroups({wideLeft, wideRight}, &errors);
    u.check(errors.isEmpty() && wideParallel.size() == 2
            && wideParallel[0].pieces.size() == 1 && wideParallel[1].pieces.size() == 1,
            "large tangential extent cannot merge exactly separated midplanes");
    if (wideParallel.size() == 2)
        u.near(depth(wideParallel[0], 0, 0), 0, 1e-12,
               "wide separated half-plates retain exposed seam depth zero");
    const PlateObstacle tiltedRight = rotatedCopy(rectangle(0, 1e7, -1, 1, 1e-9), {}, {0, 1, 0}, 5e-14);
    const auto tiltedPlanes = obstacleCrossingGroups({wideLeft, tiltedRight}, &errors);
    u.check(errors.isEmpty() && tiltedPlanes.size() == 2
            && tiltedPlanes[0].pieces.size() == 1 && tiltedPlanes[1].pieces.size() == 1,
            "tiny normal angle cannot flatten a large thin noncoplanar plate");
    if (tiltedPlanes.size() == 2) {
        const Vec3 lower{5e6, 0, -1e-8};
        const Vec3 upper{5e6, 0, 1e-8};
        u.check(crossingDepth(tiltedPlanes[0], lower, upper) < 0
                && crossingDepth(tiltedPlanes[1], lower, upper) == -INFINITY,
                "thin segment remains outside left plate and never crosses tilted right plane");
    }
    PlateObstacle invalid = left;
    invalid.origin.x = std::numeric_limits<double>::infinity();
    refused({invalid}, "invalid/nonfinite", "nonfinite origin refused");
    invalid = left;
    invalid.eu.x = 2;
    refused({invalid}, "invalid/nonfinite", "nonorthonormal frame refused");
    invalid = left;
    invalid.pieces[0][0].setX(std::numeric_limits<double>::quiet_NaN());
    refused({invalid}, "invalid/nonfinite", "nonfinite polygon refused");
    invalid = left;
    invalid.halfThickness = 0;
    refused({invalid}, "invalid/nonfinite", "nonpositive thickness refused");
    invalid = left;
    std::reverse(invalid.pieces[0].begin(), invalid.pieces[0].end());
    refused({invalid}, "invalid/nonfinite", "clockwise input partition refused");
    invalid = left;
    invalid.pieces += rectangle(-0.5, 1, -1, 1).pieces;
    refused({invalid}, "overlapping", "overlap within one partition explicitly refused");

    // Export exact shared-union expressions for an independent real CLI probe.
    const QString evidence = qEnvironmentVariable("EVOLVER_OBSTACLE_UNION_EVIDENCE_DIR");
    if (!evidence.isEmpty()) {
        QString commands;
        QString expected;
        int count = 0;
        auto probe = [&](const PlateObstacle &o, Vec3 a, Vec3 b, double value) {
            const QString name = "obs_union_" + QString::number(count);
            QString expression = crossingDepthText(o);
            expression.replace(QRegularExpression("\\b([xyz][12])\\b"), "a\\1");
            commands += "function real " + name
                + "(real ax1, real ay1, real az1, real ax2, real ay2, real az2) { return\n"
                + wrapped(expression) + "; }\n";
            commands += "printf \"OBS_UNION_CLI " + QString::number(count) + " %.17g\\n\", "
                + name + "(" + arguments(a) + "," + arguments(b) + ")\n";
            expected += QString::number(count++) + "\t" + number(value) + "\n";
        };
        probe(halves[0], {0, 0, -1}, {0, 0, 1}, 1);
        probe(halves[1], {1.3, 1.4, -1}, {1.3, 1.4, 1}, -0.5);
        if (reflectedGroup.size() == 2)
            probe(reflectedGroup[1], {0, 0, -1}, {0, 0, 1}, 1);
        if (partial.size() == 2)
            probe(partial[0], {0, 0.5, -1}, {0, 0.5, 1}, 0.5);
        if (moved.size() == 2)
            probe(moved[1], world(movedLeft, {0, 0, -1}), world(movedLeft, {0, 0, 1}), 1);
        if (caps.size() == 4) {
            probe(caps[0], {-1, 0, -0.9}, {1, 0, -0.9}, 0.3);
            probe(caps[2], {-1, 0, 1.075}, {1, 0, 1.075}, 0.125);
        }
        commands += "q\nq\n";
        QDir().mkpath(evidence);
        QFile script(QDir(evidence).filePath("union-cli-probes.cmd"));
        QFile baseline(QDir(evidence).filePath("union-cli-expected.tsv"));
        const bool opened = script.open(QIODevice::WriteOnly) && baseline.open(QIODevice::WriteOnly);
        const bool written = opened && script.write(commands.toUtf8()) == commands.toUtf8().size()
            && baseline.write(expected.toUtf8()) == expected.toUtf8().size();
        u.check(written, "export exact physical union CLI expressions and expectations");
    }
}

#include "unit.h"
#include "fluid/containment.h"
#include "fluid/convexpieces.h"
#include "fluid/obstacle.h"
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <random>
using namespace Fluid;
namespace {
double referenceVanes(Vec3 p)
{
    auto radial = [&](double coordinate) {
        const double side = std::max(0.0, 0.85 - std::fabs(coordinate));
        const double end = std::max(0.0, std::fabs(p.z) - 0.6);
        const double low = std::max(0.0, p.z + 0.6);
        const double high = std::max(0.0, 0.95 - p.z);
        return std::min(side * side + end * end, std::min(low * low, high * high));
    };
    return std::min(std::sqrt(p.x * p.x + radial(p.y)), std::sqrt(p.y * p.y + radial(p.x)));
}
QString num(double value)
{
    return QString::number(value, 'g', 17);
}
QString arguments(Vec3 p)
{
    return num(p.x) + "," + num(p.y) + "," + num(p.z);
}
}
UNIT_SUITE(fluidObstacle)
{
    QString error;
    PlateObstacle vane;
    vane.eu = {0, 1, 0};
    vane.ev = {0, 0, 1};
    vane.n = {1, 0, 0};
    vane.pieces = convexPieces({{0, -1.2}, {1.2, -1.2}, {1.2, 1.2}, {0, 1.2},
                               {0, 0.95}, {0.85, 0.95}, {0.85, -0.6}, {0, -0.6}}, &error);
    u.check(error.isEmpty() && !vane.pieces.isEmpty(), "reference vane convex partition");
    u.near(plateDistance(vane, {0.5, 0.9, 0}), 0.5, 1e-12, "normal distance");
    u.near(plateDistance(vane, {0, 0.5, 0}), 0.35, 1e-12, "radial free edge");
    u.near(plateDistance(vane, {0, 0.5, -0.7}), 0, 1e-12, "outflow sector");
    u.near(plateDistance(vane, {0.1, 0.5, 0.8}), std::hypot(0.1, 0.15), 1e-12, "rounded vent corner");
    u.near(crossingDepth(vane, {-0.05, 0.95, 0}, {0.05, 0.95, 0}), 0.1, 1e-12, "deep vane crossing");
    u.near(crossingDepth(vane, {-0.05, 0.5, 0}, {0.05, 0.5, 0}), -0.35, 1e-12, "crossing outside vane");
    u.near(crossingDepth(vane, {-0.05, 0.95, -0.6}, {0.05, 0.95, -0.6}), 0.1, 1e-12,
           "outflow-strip seam depth uses exposed notch corner");
    u.check(crossingDepth(vane, {0.05, 0.95, 0}, {0.1, 0.95, 0}) == -INFINITY, "same-side has no crossing");
    u.check(crossingDepth(vane, {0, 0.95, 0}, {0.05, 0.95, 0}) == -INFINITY, "endpoint on plane is not strict crossing");
    u.check(crossingDepth(vane, {0, 0.95, 0}, {0, 1, 0}) == -INFINITY, "coplanar has no crossing");
    const double pi = std::acos(-1.0);
    QVector<PlateObstacle> copies;
    for (int i = 0; i < 4; ++i)
        copies.append(rotatedCopy(vane, {}, {0, 0, 1}, i * pi / 2));
    u.near(plateDistance(copies[1], {-0.9, 0.3, 0}), 0.3, 1e-12, "quarter-turn vane");
    u.near(crossingDepth(copies[1], {-0.95, -0.05, 0}, {-0.95, 0.05, 0}), 0.1, 1e-12, "rotated deep crossing");
    const PlateObstacle placed = rotatedCopy(vane, {2, 3, 4}, {0, 0, 2}, pi / 2);
    u.near(plateDistance(placed, {4.1, 1.3, 0}), 0.3, 1e-12, "rotation about offset axis");
    u.near(dot(placed.eu, placed.ev), 0, 1e-12, "rotation preserves frame orthogonality");
    u.near(norm(placed.n), 1, 1e-12, "rotation preserves unit normal");
    PlateObstacle square;
    square.pieces = {{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};
    u.near(plateDistance(square, {1.3, 1.4, 0}), 0.5, 1e-12, "Euclidean corner distance, not max violation 0.4");
    u.near(crossingDepth(square, {1.3, 1.4, -1}, {1.3, 1.4, 1}), -0.5, 1e-12, "outside corner signed depth");
    PlateObstacle diagonal = square;
    diagonal.pieces = {{{0, 0}, {1, 0}, {1, 1}}, {{0, 0}, {1, 1}, {0, 1}}};
    u.near(crossingDepth(diagonal, {0.5, 0.5, -1}, {0.5, 0.5, 1}), 0.5, 1e-12, "diagonal partition seam is not free edge");
    u.near(plateDistance(diagonal, {1.3, 1.4, 0}), 0.5, 1e-12, "partition preserves corner distance");
    PlateObstacle junction;
    junction.pieces = {{{0, 0}, {1, 0}, {1, 2}, {0, 2}},
                       {{1, 0}, {2, 0}, {2, 1}, {1, 1}},
                       {{1, 1}, {2, 1}, {2, 2}, {1, 2}}};
    u.near(crossingDepth(junction, {1, 0.5, -1}, {1, 0.5, 1}), 0.5, 1e-12, "partially shared edge cancellation");
    u.near(crossingDepth(junction, {1, 1, -1}, {1, 1, 1}), 1, 1e-12, "T-junction has full exterior depth");
    u.near(plateDistance(junction, {2.3, 2.4, 0}), 0.5, 1e-12, "T-partition exterior corner distance");
    u.near(crossingDepth(junction, {2.3, 2.4, -1}, {2.3, 2.4, 1}), -0.5, 1e-12, "T-partition exterior signed distance");
    u.near(crossingDepth(junction, {0, 1, -1}, {0, 1, 1}), 0, 1e-12, "boundary crossing has zero depth");
    PlateObstacle slanted = junction;
    auto slant = [](QPointF p) {
        const double c = std::cos(0.37);
        const double s = std::sin(0.37);
        return QPointF(3 + c * p.x() - s * p.y(), -2 + s * p.x() + c * p.y());
    };
    for (auto &piece : slanted.pieces)
        for (auto &p : piece)
            p = slant(p);
    const QPointF centre = slant({1, 1});
    const QPointF seam = slant({1, 0.5});
    u.near(crossingDepth(slanted, {centre.x(), centre.y(), -1}, {centre.x(), centre.y(), 1}), 1, 1e-12,
           "nonaxis-aligned T-junction cancels rounded shared endpoints");
    u.near(crossingDepth(slanted, {seam.x(), seam.y(), -1}, {seam.x(), seam.y(), 1}), 0.5, 1e-12,
           "nonaxis-aligned partial seam is not exterior");
    u.near(crossingDepth(square, {0.5, 0.5, -1e-200}, {0.5, 0.5, 1e-200}), 0.5, 1e-12,
           "strict sign crossing does not underflow product");
    const QString formula = plateFormula(vane);
    u.check(formula.contains("sqrt(") && formula.contains("maximum(0,") && formula.endsWith(" = 0"), "plate formula syntax");
    const QString rotatedText = plateDistanceText(copies[1]);
    u.check(!rotatedText.contains(QRegularExpression("[eE]-[1-9][0-9]")), "quarter-turn text drops tiny coefficients");
    u.check(plateDistanceText(vane, {"xx", "yy", "zz"}).contains("yy")
        && crossingDepthText(vane).contains("x1") && crossingDepthText(vane).contains("-1e30"), "custom names and crossing sentinel");

    // Optional evidence export keeps the unit suite independent of an engine.
    // The separate CLI check evaluates these exact emitted expressions.
    QString commands;
    QString expected;
    int probe = 0;
    auto function = [&](const QString &name, const QString &parameters, const QString &expression) {
        QString wrapped = expression;
        wrapped.replace(",", ",\n");
        commands += "function real " + name + "(" + parameters + ") { return " + wrapped + "; }\n";
    };
    // The prescribed eight-corner outline extends the strip to z=.95.
    // vanef instead ends it at z=.6, leaving a gap before the upper cap.
    PlateObstacle referencePlate = vane;
    referencePlate.pieces = {{{0, -1.2}, {1.2, -1.2}, {1.2, -0.6}, {0, -0.6}},
                             {{0.85, -0.6}, {1.2, -0.6}, {1.2, 0.6}, {0.85, 0.6}},
                             {{0, 0.95}, {1.2, 0.95}, {1.2, 1.2}, {0, 1.2}}};
    QVector<PlateObstacle> referenceCopies;
    for (int i = 0; i < 4; ++i) {
        referenceCopies.append(rotatedCopy(referencePlate, {}, {0, 0, 1}, i * pi / 2));
        function("obs_dist_" + QString::number(i), "real xx, real yy, real zz",
                 plateDistanceText(referenceCopies[i], {"xx", "yy", "zz"}));
    }
    u.near(plateDistance(vane, {0, 0.95, 0.8}), 0, 1e-12, "planned outline includes upper strip gap");
    u.near(plateDistance(referencePlate, {0, 0.95, 0.8}), 0.15, 1e-12, "hand reference upper strip gap is physically distinct");
    function("obs_vaneref", "real xx, real yy, real zz",
        "minimum(sqrt(xx^2+minimum(maximum(0,0.85-abs(yy))^2+maximum(0,abs(zz)-0.6)^2,"
        "minimum(maximum(0,zz+0.6)^2,maximum(0,0.95-zz)^2))),"
        "sqrt(yy^2+minimum(maximum(0,0.85-abs(xx))^2+maximum(0,abs(zz)-0.6)^2,"
        "minimum(maximum(0,zz+0.6)^2,maximum(0,0.95-zz)^2))))");
    auto emitProbe = [&](const QString &expression, double value) {
        commands += "printf \"OBS_CLI " + QString::number(probe) + " %.17g\\n\", " + expression + "\n";
        expected += QString::number(probe++) + "\t" + num(value) + "\n";
    };
    std::mt19937_64 random(0x183184);
    std::uniform_real_distribution<double> xy(-1, 1);
    std::uniform_real_distribution<double> z(-1.1, 1.1);
    const auto tank = domedTank({}, {0, 0, 1}, 1, 1.2, 0.5, 0.5);
    for (int i = 0; i < 200;) {
        const Vec3 p{xy(random), xy(random), z(random)};
        if (containmentValue(tank, p) < 0)
            continue;
        double best = INFINITY;
        for (int k = 0; k < referenceCopies.size(); ++k) {
            const double distance = plateDistance(referenceCopies[k], p);
            best = std::min(best, distance);
            emitProbe("obs_dist_" + QString::number(k) + "(" + arguments(p) + ")", distance);
        }
        const double reference = referenceVanes(p);
        u.near(best, reference, 1e-12, "four vanes match reference inside tank, seeded point " + QString::number(i++));
        QStringList values;
        for (int k = 0; k < copies.size(); ++k)
            values.append("obs_dist_" + QString::number(k) + "(" + arguments(p) + ")");
        emitProbe("minimum(minimum(" + values[0] + "," + values[1] + "),minimum(" + values[2] + "," + values[3] + "))", reference);
        emitProbe("obs_vaneref(" + arguments(p) + ")", reference);
    }
    function("obs_square", "real xx, real yy, real zz", plateDistanceText(square, {"xx", "yy", "zz"}));
    function("obs_placed", "real xx, real yy, real zz", plateDistanceText(placed, {"xx", "yy", "zz"}));
    emitProbe("obs_square(1.3,1.4,0)", 0.5);
    emitProbe("obs_placed(4.1,1.3,0)", 0.3);
    // x1..z2 are reserved coordinate tokens, so function probes alpha-rename
    // the public expression's edge-end names to legal formal parameters.
    const QString parameters = "real ax1, real ay1, real az1, real ax2, real ay2, real az2";
    auto depthFunction = [&](const QString &name, const PlateObstacle &plate) {
        QString expression = crossingDepthText(plate);
        expression.replace(QRegularExpression("\\b([xyz][12])\\b"), "a\\1");
        function(name, parameters, expression);
    };
    depthFunction("obs_vane_depth", vane);
    depthFunction("obs_diag_depth", diagonal);
    depthFunction("obs_t_depth", junction);
    depthFunction("obs_slant_depth", slanted);
    emitProbe("obs_vane_depth(-0.05,0.95,0,0.05,0.95,0)", 0.1);
    emitProbe("obs_vane_depth(-0.05,0.5,0,0.05,0.5,0)", -0.35);
    emitProbe("obs_vane_depth(-0.05,0.95,-0.6,0.05,0.95,-0.6)", 0.1);
    emitProbe("obs_vane_depth(0.05,0.95,0,0.1,0.95,0)", -1e30);
    emitProbe("obs_vane_depth(0,0.95,0,0,1,0)", -1e30);
    emitProbe("obs_vane_depth(0,0.95,0,0.05,0.95,0)", -1e30);
    emitProbe("obs_diag_depth(0.5,0.5,-1,0.5,0.5,1)", 0.5);
    emitProbe("obs_t_depth(1,0.5,-1,1,0.5,1)", 0.5);
    emitProbe("obs_t_depth(1,1,-1,1,1,1)", 1);
    emitProbe("obs_t_depth(2.3,2.4,-1,2.3,2.4,1)", -0.5);
    emitProbe("obs_t_depth(0,1,-1,0,1,1)", 0);
    emitProbe("obs_diag_depth(0.5,0.5,-1e-200,0.5,0.5,1e-200)", 0.5);
    emitProbe("obs_slant_depth(" + arguments({centre.x(), centre.y(), -1}) + ","
        + arguments({centre.x(), centre.y(), 1}) + ")", 1);
    emitProbe("obs_slant_depth(" + arguments({seam.x(), seam.y(), -1}) + ","
        + arguments({seam.x(), seam.y(), 1}) + ")", 0.5);
    commands += "q\nq\n";
    const QString evidence = qEnvironmentVariable("EVOLVER_OBSTACLE_EVIDENCE_DIR");
    if (!evidence.isEmpty()) {
        QDir().mkpath(evidence);
        QFile script(QDir(evidence).filePath("cli-probes.cmd"));
        QFile baseline(QDir(evidence).filePath("cli-expected.tsv"));
        const bool opened = script.open(QIODevice::WriteOnly) && baseline.open(QIODevice::WriteOnly);
        const bool written = opened && script.write(commands.toUtf8()) == commands.toUtf8().size()
            && baseline.write(expected.toUtf8()) == expected.toUtf8().size();
        u.check(written, "export exact generated expressions and " + QString::number(probe) + " CLI expectations");
    }
}

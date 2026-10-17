// TEMPORARY planning probe: writes a zero-vane datafile from the pure units (removed after planning).
#include "unit.h"
#include "fluid/convexpieces.h"
#include "fluid/containment.h"
#include "fluid/seamprogram.h"
#include "fluid/seamseed.h"
#include "fluid/vaneset.h"
#include "fluid/vecmath.h"
#include <QFile>
#include <QMap>
#include <cmath>
using namespace Fluid;
UNIT_SUITE(zzSeamEmit)
{
    const QString path = qEnvironmentVariable("ZV_OUT");
    const QString seedName = qEnvironmentVariable("ZV_SEED", "W2");
    const double bond = qEnvironmentVariable("ZV_BOND", "0").toDouble();
    const double Pi = std::acos(-1.0);
    const double VTank = 2 * Pi * 0.6 + 4.0 / 3 * Pi * 0.5;
    const double SH = (1 - 0.8) * VTank / (4 * (0.81 - 0.09));
    const QVector<QPointF> outline{{0, -1.3}, {1.3, -1.3}, {1.3, -0.6}, {0.15, -0.6}, {0.15, 0.95}, {1.3, 0.95}, {1.3, 1.3}, {0, 1.3}};
    PlateObstacle plate;
    plate.eu = {1, 0, 0};
    plate.ev = {0, 0, 1};
    plate.n = cross(plate.eu, plate.ev);
    QString error;
    plate.pieces = convexPieces(outline, &error);
    const auto tank = domedTank({0, 0, 0}, {0, 0, 1}, 1, 1.2, 0.5, 0.5);
    auto set = *radialVanes(plate, {0, 0, 0}, {0, 0, 1}, 4, &error);
    set.window = *vaneWindow(set, tank, &error);
    const auto vc = vaneConstraints(set);
    SeedState state = ringState(4);
    for (const auto &s : standardSeeds(4))
        if (s.name.startsWith(seedName))
            state = s.state;
    const auto summary = summarizeSeed(state, 4);
    const QVector<Vec3> outer{{0.9, 0, 0}, {0, 0.9, 0}, {-0.9, 0, 0}, {0, -0.9, 0}};
    const QVector<Vec3> hole{{0.3, 0, 0}, {0, 0.3, 0}, {-0.3, 0, 0}, {0, -0.3, 0}};
    const auto seed = seamSeed(set, vc, outer, hole, -SH, SH, state);
    u.check(seed.errors.isEmpty(), "seed: " + seed.errors.join(";"));
    auto num = [](double v) { return shortest(v); };
    QString formula = containmentFormula(tank);
    QString lhs = formula.left(formula.lastIndexOf('=')).trimmed();
    QString t;
    t += "// zero-vane planning probe\n";
    t += "parameter fluid_bond = 0\nparameter fluid_ax = 0\nparameter fluid_ay = 1\nparameter fluid_az = 0\n";
    t += "parameter fluid_fill = 0.8\nparameter fluid_tank_volume = " + num(VTank) + "\n\n";
    t += "constraint 1 global nonnegative\nformula: " + formula + "\n\n";
    for (const auto &c : vc.list)
        t += "constraint " + c.name + (c.nonnegative ? " nonnegative" : "") + "\nformula: " + c.expression + " = 0\n\n";
    t += "quantity fluid_accel energy method facet_vector_integral global\nvector_integrand:\n";
    const QStringList a{"fluid_ax", "fluid_ay", "fluid_az"};
    for (int i = 0; i < 3; ++i)
        t += "q" + QString::number(i + 1) + ": -fluid_bond*(fluid_ax*x+fluid_ay*y+fluid_az*z)^2/2*" + a[i] + "\n";
    const QStringList axes{"x", "y", "z"};
    for (int i = 0; i < 3; ++i) {
        t += "quantity moment_Gas_" + axes[i] + " info_only method facet_vector_integral global\nvector_integrand:\n";
        for (int j = 0; j < 3; ++j)
            t += "q" + QString::number(j + 1) + ": " + (i == j ? axes[i] + "^2/2" : QString("0")) + "\n";
    }
    t += "\nvertices\n";
    for (int i = 0; i < seed.mesh.vertices.size(); ++i) {
        const auto p = seed.mesh.vertices[i].p;
        t += QString::number(i + 1) + " " + num(p.x) + " " + num(p.y) + " " + num(p.z) + " constraints " + seed.vertexConstraints[i].join(" ") + "\n";
    }
    t += "\nedges\n";
    QMap<QPair<int, int>, int> edgeIds;
    int next = 0;
    for (auto it = seed.edgeConstraints.cbegin(); it != seed.edgeConstraints.cend(); ++it) {
        edgeIds[it.key()] = ++next;
        t += QString::number(next) + " " + QString::number(it.key().first + 1) + " " + QString::number(it.key().second + 1) + " constraints " + it.value().join(" ") + "\n";
    }
    t += "\nfaces\n";
    for (int f = 0; f < seed.mesh.triangles.size(); ++f) {
        const auto &tri = seed.mesh.triangles[f];
        QStringList refs;
        for (int j = 0; j < 3; ++j) {
            const int p = tri.v[j];
            const int q = tri.v[(j + 1) % 3];
            const int id = edgeIds.value(qMakePair(std::min(p, q), std::max(p, q)));
            refs.append(QString::number(p < q ? id : -id));
        }
        t += QString::number(f + 1) + " " + refs.join(" ") + " constraints " + seed.triangleConstraints[f].join(" ") + "\n";
    }
    t += "\nbodies\n1";
    for (int f = 0; f < seed.mesh.triangles.size(); ++f)
        t += " " + QString::number(f + 1);
    t += " volume " + num(seed.volume) + "\n\nread\n";
    SeamProgramInputs in;
    in.set = set;
    in.constraints = vc;
    in.tankExpression = lhs;
    in.tankVolume = VTank;
    in.bond = bond;
    in.acceleration = {0, 1, 0};
    in.seedName = summary.name;
    in.seedEuler = summary.euler;
    in.from = 0.8;
    in.to = 0.75;
    in.step = 0.05;
    in.pushes = {{1, 0, 0}};
    in.moments = {"moment_Gas_x", "moment_Gas_y", "moment_Gas_z"};
    in.displayConstraints = {vc.planes[0], vc.planes[1]};
    const QVector<QPointF> section = *sectionPolygon(set, tank, 64, &error);
    in.patches.append({"1", {-1, 1, -1, 1, -1.1, 1.1}});
    for (int k = 0; k < 4; ++k) {
        const Vec3 d = vaneDirection(set, k);
        for (const auto &piece : vaneRegion(set, section)) {
            std::array<double, 6> box{INFINITY, -INFINITY, INFINITY, -INFINITY, INFINITY, -INFINITY};
            for (const auto &p : piece) {
                const Vec3 x = set.point + d * p.x() + set.axis * p.y();
                const double c[] = {x.x, x.y, x.z};
                for (int j = 0; j < 3; ++j) {
                    box[2 * j] = std::min(box[2 * j], std::fabs(c[j]) < 1e-12 ? 0.0 : c[j]);
                    box[2 * j + 1] = std::max(box[2 * j + 1], std::fabs(c[j]) < 1e-12 ? 0.0 : c[j]);
                }
            }
            in.patches.append({vc.planes[k], box});
        }
    }
    t += seamProgramText(in);
    QFile out(path);
    u.check(out.open(QIODevice::WriteOnly) && out.write(t.toUtf8()) > 0, "written " + path);
}

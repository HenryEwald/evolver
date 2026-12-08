// D-259 gate G-CAD2 (plan 6): a pinned meniscus over a hole. A 5 mm plate
// wall has a circular Cut of radius a = 10 mm with a pinned rim; with zero
// gravity a liquid column of volume V (R 10, 8 mm) stands on the hole. The
// generated study must pin the contact line to the rim (the circle on both
// the wall plane and the tool's cylinder). With EVOLVER_CAD_GATE_CLI set to
// a Surface Evolver CLI, the datafile runs refine 3 with convergence and the
// cap height h must satisfy V = pi h (3 a^2 + h^2) / 6 within 1e-3
// relative, with every rim vertex on both surfaces within 1e-8 mm. The
// datafile, commands, transcript and summary go to EVOLVER_CAD_GATE_DIR/g-cad2
// (default: a temporary folder).
#include "unit.h"
#include "fluid/generator.h"
#include "fluid/geometry.h"
#include "fluid/vecmath.h"
#include "sidesignfixture.h"
#include "authoring/testauthorids.h"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>
#include <cmath>
using namespace Fluid;

namespace {
QString num(double x) { return QString::number(x, 'g', 17); }

FluidDesign pinnedHoleDesign()
{
    auto d = siDesignFixture();
    d.gravity.enabled = false;
    d.mesh.targetLength = "2";
    Feature plate;
    plate.id = Authoring::newAuthorId();
    plate.name = "Plate";
    plate.kind = FeatureKind::Box;
    plate.role = Role::Wall;
    plate.dims = {{"width", "60"}, {"depth", "60"}, {"height", "5"}};
    Sketch port;
    port.id = Authoring::newAuthorId();
    port.name = "Port";
    port.offset = "-10";
    port.points = {{0, 0, 0}};
    SketchEntity circle;
    circle.id = 0;
    circle.kind = EntityKind::Circle;
    circle.centre = 0;
    circle.radius = 10;
    port.entities = {circle};
    Feature cut;
    cut.id = Authoring::newAuthorId();
    cut.name = "Port cut";
    cut.kind = FeatureKind::Extrude;
    cut.role = Role::Wall;
    cut.sketch = port.id;
    cut.distance = "30";
    cut.operation = "cut";
    cut.rim = "pinned";
    Feature liquid;
    liquid.id = Authoring::newAuthorId();
    liquid.name = "Meniscus";
    liquid.kind = FeatureKind::Cylinder;
    liquid.fluid = d.fluids[1].id;
    liquid.dims = {{"radius", "10"}, {"height", "8"}};
    liquid.origin.z = "5";
    d.sketches = {port};
    d.features = {plate, cut, liquid};
    return d;
}
}

UNIT_SUITE(cadGate2PinnedHole)
{
    Authoring::ScopedTestAuthorIds ids;
    const auto d = pinnedHoleDesign();
    QStringList errors;
    const auto solids = evaluate(d, &errors);
    u.check(errors.isEmpty() && solids.size() == 2, "the plate with its pinned port and the liquid evaluate: " + errors.join("; "));
    const auto study = generate(d);
    u.check(study.errors.isEmpty(), "the study generates: " + study.errors.join("; "));
    if (!study.errors.isEmpty())
        return;
    const QByteArray text = emitDatafile(study);
    const double L0 = study.scales.L0;
    // The rim is a parametric boundary: the circle of radius a at the plate's top.
    const QString fe = QString::fromUtf8(text);
    u.check(fe.contains("boundary ") && fe.contains("cos(p1)"), "the rim is written as a circular boundary: " + study.warnings.join("; "));
    u.check(!fe.contains("theta_"), "no wetting contact: the liquid spans the hole");
    const QString cli = qEnvironmentVariable("EVOLVER_CAD_GATE_CLI");
    if (cli.isEmpty()) {
        QTextStream(stdout) << "NOT RUN G-CAD2 engine half: set EVOLVER_CAD_GATE_CLI\n";
        return;
    }
    QTemporaryDir scratch;
    const QDir dir(qEnvironmentVariable("EVOLVER_CAD_GATE_DIR", scratch.path()) + "/g-cad2");
    QDir().mkpath(dir.path());
    QFile model(dir.filePath("pinned-hole.fe"));
    model.open(QIODevice::WriteOnly);
    model.write(text);
    model.close();
    // Model units are SI / L0. a and the plate top in those units.
    const double a = 10e-3 / L0, z0 = 5e-3 / L0;
    const QByteArray commands = QString(
        "g 50\nr\ng 50\nr\ng 100\nr\ng 200\nV\ng 200\nhessian\nhessian\n"
        "printf \"GATE VOLUME %.17g\\n\", body[1].volume\n"
        "printf \"GATE TOP %.17g\\n\", max(vertex, z)\n"
        "printf \"GATE RIMR %.17g\\n\", max(vertex where on_boundary 1, abs(sqrt(x^2+y^2)-%1))\n"
        "printf \"GATE RIMZ %.17g\\n\", max(vertex where on_boundary 1, abs(z-%2))\n"
        "printf \"GATE RIMN %d\\n\", sum(vertex where on_boundary 1, 1)\n"
        "printf \"GATE ENERGY %.17g\\n\", total_energy\nq\nq\n").arg(num(a), num(z0)).toUtf8();
    QFile cmd(dir.filePath("pinned-hole.cmd"));
    cmd.open(QIODevice::WriteOnly);
    cmd.write(commands);
    cmd.close();
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.setStandardInputFile(cmd.fileName());
    p.start(cli, {"-x", model.fileName()});
    p.waitForFinished(1200000);
    const QString log = QString::fromLocal8Bit(p.readAll());
    QFile transcript(dir.filePath("pinned-hole.log"));
    transcript.open(QIODevice::WriteOnly);
    transcript.write(log.toLocal8Bit());
    transcript.close();
    QMap<QString, double> got;
    for (auto it = QRegularExpression("GATE (\\w+) (\\S+)").globalMatch(log); it.hasNext();) {
        const auto m = it.next();
        got[m.captured(1)] = m.captured(2).toDouble();
    }
    u.check(got.contains("VOLUME") && got.contains("TOP") && got.contains("RIMR") && got.value("RIMN") > 0, "the engine reports volume, height and rim vertices");
    const double V = got.value("VOLUME"), h = got.value("TOP") - z0;
    const double cap = M_PI * h * (3 * a * a + h * h) / 6;
    const double rel = std::fabs(cap - V) / V;
    // Rim distances back to millimetres.
    const double rimR = got.value("RIMR") * L0 * 1e3, rimZ = got.value("RIMZ") * L0 * 1e3;
    QFile summary(dir.filePath("g-cad2-summary.txt"));
    if (summary.open(QIODevice::WriteOnly))
        summary.write(QString("G-CAD2 pinned meniscus over a hole (a = 10 mm, column R 10 x 8 mm, zero gravity), refine 3 and convergence\n"
                              "L0 %1 m\nV %2 (model units; 800 pi mm^3 = %3)\nh %4 (model units) = %5 mm\n"
                              "pi h (3 a^2 + h^2) / 6 = %6, relative %7 (limit 1e-3)\n"
                              "rim vertices %8: max |r - a| %9 mm, max |z - z0| %10 mm (limit 1e-8)\nenergy %11\nResult: %12\n")
                          .arg(num(L0), num(V), num(800 * M_PI * 1e-9 / (L0 * L0 * L0)), num(h), num(h * L0 * 1e3), num(cap), num(rel))
                          .arg(got.value("RIMN")).arg(num(rimR), num(rimZ), num(got.value("ENERGY")))
                          .arg(rel <= 1e-3 && rimR <= 1e-8 && rimZ <= 1e-8 ? "PASS" : "FAIL").toUtf8());
    u.check(rel <= 1e-3, QString("cap height satisfies V = pi h (3a^2 + h^2)/6: relative %1, h = %2 mm").arg(num(rel), num(h * L0 * 1e3)));
    u.check(got.value("RIMN") > 0 && rimR <= 1e-8 && rimZ <= 1e-8, QString("rim vertices on both surfaces: %1 and %2 mm").arg(num(rimR), num(rimZ)));
    u.check(std::fabs(V - 800 * M_PI * 1e-9 / (L0 * L0 * L0)) / V < 1e-6, "the volume constraint holds the column volume within 1e-6");
}

// Task 19: a sealed rim is display only (the column wets the wall across
// it), a bored rim keeps its hole and adds the bore as a wall face.
UNIT_SUITE(cadRimRoles)
{
    Authoring::ScopedTestAuthorIds ids;
    auto d = pinnedHoleDesign();
    d.features[1].rim = "seal";
    d.angles = {{d.fluids[1].id, d.features[0].id, "60"}};
    auto study = generate(d);
    QString fe = QString::fromUtf8(emitDatafile(study));
    u.check(study.errors.isEmpty() && fe.contains("theta_") && !fe.contains("cos(p1)"),
            "sealed: the column's base wets the plate as if the hole were not there: " + study.errors.join("; "));
    d.features[1].rim = "bore";
    d.features[1].dims["bore_angle"] = "30";
    d.features[2].dims["radius"] = "8";   // clear of the bore
    QStringList errors;
    const auto solids = evaluate(d, &errors);
    int bores = 0;
    for (const auto &s : solids)
        for (const auto &f : s.faces)
            bores += !f.boreOf.isEmpty();
    u.check(errors.isEmpty() && bores == 1, "bored: one bore face through the plate: " + errors.join("; "));
    study = generate(d);
    fe = QString::fromUtf8(emitDatafile(study));
    u.check(study.errors.isEmpty() && !fe.contains("theta_") && !fe.contains("cos(p1)"),
            "bored: a column standing in the hole neither wets the plate nor is pinned: " + study.errors.join("; "));
    // A pinned rim the liquid does not reach is reported.
    d.features[1].rim = "pinned";
    d.features[2].origin.z = "20";
    study = generate(d);
    u.check(study.warnings.join(' ').contains("does not reach the pinned rim"), "an unreached pinned rim is reported: " + study.warnings.join("; "));
}

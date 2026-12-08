// D-259 gate G-CAD3 (plan 6), geometry half: the revolved vessel (lid, R 60
// shell, R 12 knuckle, R 120 dish) through Convert body gives one Revolve
// wall whose cavity volume is within 0.1 % of the source and whose deviation
// is at most the fit tolerance (0.05 mm). The STEP vessel is read by
// evolver-cadimport at 0.005 mm chord accuracy, so its mesh volume is within
// 0.02 % of the exact part; the STL (72 segments) is reported against its own
// polygon volume. The Apply and solve half is the --verify-cad-body route.
// Numbers go to EVOLVER_CAD_GATE_DIR/g-cad3/g-cad3-summary.txt when set.
#include "unit.h"
#include "cad/bodyconvert.h"
#include "cad/importjob.h"
#include "cad/meshreaders.h"
#include "cad/recognise.h"
#include "cad/section.h"
#include "authoring/testauthorids.h"
#include "fluid/vecmath.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cmath>
using namespace Fluid;
using namespace Cad;

namespace {
QString num(double x) { return QString::number(x, 'g', 10); }
struct GateRun { bool ok = false; QString line; };
GateRun runVessel(Unit &u, const QString &label, const RefData &data, double volumeLimit)
{
    auto d = FluidDesign::empty();
    ReferenceBody r;
    r.id = Authoring::newAuthorId();
    r.name = label;
    d.references = {r};
    QString why;
    QStringList report;
    const auto after = convertBody(d, r, data, {}, &why, &report);
    u.check(after.has_value(), label + ": Convert body gives one wall: " + why);
    if (!after)
        return {};
    int walls = 0;
    for (const auto &f : after->features)
        walls += f.kind == FeatureKind::Revolve && f.role == Role::Wall;
    u.check(walls == 1 && after->features.size() == 1, label + ": one Revolve wall");
    const auto dev = deviation(*after, r, data);
    const double rel = (dev.convertedVolume - dev.sourceVolume) / dev.sourceVolume;
    const bool pass = dev.ok && dev.max <= 5e-5 && std::fabs(rel) <= volumeLimit;
    u.check(dev.ok && dev.max <= 5e-5, QString("%1: deviation %2 mm max (limit 0.05)").arg(label).arg(dev.max * 1e3, 0, 'g', 3));
    u.check(std::fabs(rel) <= volumeLimit, QString("%1: cavity volume %2 m^3 against the source's %3, relative %4 (limit %5)")
                                               .arg(label, num(dev.convertedVolume), num(dev.sourceVolume), num(rel), num(volumeLimit)));
    return {pass, QString("%1: %2; deviation max %3 mm, RMS %4 mm; cavity %5 m^3, source %6 m^3, relative %7 (limit %8): %9")
                      .arg(label, report.join(" | "), num(dev.max * 1e3), num(dev.rms * 1e3), num(dev.convertedVolume), num(dev.sourceVolume), num(rel),
                           num(volumeLimit), pass ? "PASS" : "FAIL")};
}
}

UNIT_SUITE(cadGate3Vessel)
{
    Authoring::ScopedTestAuthorIds ids;
    QStringList lines;
    // STEP: exact faces, fine tessellation.
    const QString helper = QDir(QCoreApplication::applicationDirPath()).filePath("evolver-cadimport.exe");
    if (QFile::exists(helper)) {
        QTemporaryDir dir;
        const QString path = dir.filePath("vessel.step");
        QFile::copy(":/cad/vessel.step", path);
        ImportJob::Request request;
        request.path = path;
        request.accuracy = 0.005;
        request.heal = true;
        QString why;
        const auto data = importWithHelper(helper, {}, request, 120000, {}, {}, &why);
        u.check(data.has_value(), "vessel.step imports at 0.005 mm: " + why);
        if (data)
            lines << runVessel(u, "vessel.step", *data, 1e-3).line;
    } else {
        lines << "NOT RUN vessel.step: evolver-cadimport is not beside the unit executable";
    }
    // STL: its own polygon volume is 0.14 % under the true part.
    QString format, error;
    auto mesh = readMesh(":/cad/vessel-binary.stl", {}, &format, &error);
    if (mesh) {
        heal(*mesh, 1e-6, true);
        for (auto &p : mesh->v)
            p = p * 1e-3;
        RefData data;
        data.mesh = *mesh;
        data.report = inspect(data.mesh);
        data.faces = recognise(data.mesh, {});
        lines << runVessel(u, "vessel-binary.stl", data, 2e-3).line;
    }
    const QString out = qEnvironmentVariable("EVOLVER_CAD_GATE_DIR");
    if (!out.isEmpty()) {
        QDir().mkpath(out + "/g-cad3");
        QFile summary(out + "/g-cad3/g-cad3-summary.txt");
        if (summary.open(QIODevice::WriteOnly))
            summary.write(("G-CAD3 body conversion, geometry half (Convert body defaults: Detected, Wetted, 0.05 mm)\n" + lines.join("\n") + "\n").toUtf8());
    }
}

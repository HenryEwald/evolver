// D-259 Task 12: STEP and IGES through evolver-cadimport, and the ImportJob
// helper path (exit codes, timeout) with the unit executable as a stub.
#include "unit.h"
#include "cad/importjob.h"
#include "fluid/vecmath.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cmath>
using namespace Fluid;
using namespace Cad;

namespace {
QString helperBeside()
{
    const QString path = QDir(QCoreApplication::applicationDirPath()).filePath("evolver-cadimport.exe");
    return QFile::exists(path) ? path : QString();
}
std::optional<RefData> readFixture(const QString &helper, const QString &name, QTemporaryDir &dir, QString *why)
{
    const QString path = dir.filePath(name);
    QFile::remove(path);
    if (!QFile::copy(":/cad/" + name, path)) {
        *why = "fixture missing: " + name;
        return std::nullopt;
    }
    ImportJob::Request r;
    r.path = path;
    r.accuracy = 0.05;
    r.heal = true;
    return importWithHelper(helper, {}, r, 120000, {}, {}, why);
}
const RefFace *faceOf(const RefData &d, SurfaceType type)
{
    for (const auto &f : d.faces)
        if (f.surface.type == type)
            return &f;
    return nullptr;
}
int count(const RefData &d, SurfaceType type)
{
    int n = 0;
    for (const auto &f : d.faces)
        n += f.surface.type == type;
    return n;
}
bool near(double a, double b, double tol = 1e-12) { return std::fabs(a - b) <= tol; }
QString num(double x) { return QString::number(x, 'g', 12); }

void checkVessel(Unit &u, const RefData &d, const QString &label)
{
    u.check(d.faces.size() == 4 && count(d, SurfaceType::Plane) == 1 && count(d, SurfaceType::Cylinder) == 1
                && count(d, SurfaceType::Torus) == 1 && count(d, SurfaceType::Sphere) == 1,
            label + ": lid plane, shell cylinder, knuckle torus and dish sphere (" + QString::number(d.faces.size()) + " faces)");
    bool exact = !d.faces.isEmpty();
    for (const auto &f : d.faces)
        exact = exact && f.exact && f.residual == 0 && !f.freeform && !f.loops.isEmpty();
    u.check(exact, label + ": every face exact with residual 0 and loops");
    const double zc = std::sqrt(108.0 * 108.0 - 48.0 * 48.0) * 1e-3;
    if (auto lid = faceOf(d, SurfaceType::Plane))
        u.check(near(std::fabs(lid->surface.axis.z), 1) && near(lid->surface.point.z, 0.16, 1e-12) && lid->surface.axis.z > 0,
                label + ": lid z = 160 mm, outward +z: " + num(lid->surface.point.z));
    if (auto shell = faceOf(d, SurfaceType::Cylinder))
        u.check(near(shell->surface.radius, 0.06) && near(std::fabs(shell->surface.axis.z), 1)
                    && near(std::hypot(shell->surface.point.x, shell->surface.point.y), 0),
                label + ": shell R 60 mm on the z axis: " + num(shell->surface.radius));
    if (auto knuckle = faceOf(d, SurfaceType::Torus))
        u.check(near(knuckle->surface.radius, 0.048) && near(knuckle->surface.minor, 0.012) && near(Fluid::norm(knuckle->surface.point), 0),
                label + ": knuckle torus R 48, r 12 mm about the origin: " + num(knuckle->surface.radius) + ", " + num(knuckle->surface.minor));
    if (auto dish = faceOf(d, SurfaceType::Sphere))
        u.check(near(dish->surface.radius, 0.12) && near(dish->surface.point.z, zc, 1e-12) && near(std::hypot(dish->surface.point.x, dish->surface.point.y), 0),
                label + ": dish R 120 mm centred at z = " + num(dish->surface.point.z));
    u.check(d.units == "mm" && d.sha256.size() == 64 && d.report.watertight, label + ": units mm, hash, watertight mesh");
}
}

UNIT_SUITE(cadHelperFixtures)
{
    const QString helper = helperBeside();
    if (helper.isEmpty()) {
        u.check(true, "skipped: evolver-cadimport is not beside the unit executable (EVOLVER_WITH_OCCT off)");
        return;
    }
    QTemporaryDir dir;
    QString why;
    const auto step = readFixture(helper, "vessel.step", dir, &why);
    u.check(step.has_value() && step->format == "step", "vessel.step reads: " + why);
    if (step)
        checkVessel(u, *step, "vessel.step");
    const auto iges = readFixture(helper, "vessel.igs", dir, &why);
    u.check(iges.has_value() && iges->format == "iges", "vessel.igs reads: " + why);
    if (iges)
        checkVessel(u, *iges, "vessel.igs");
    const auto cylinder = readFixture(helper, "cylinder.step", dir, &why);
    u.check(cylinder && cylinder->faces.size() == 3 && count(*cylinder, SurfaceType::Plane) == 2 && count(*cylinder, SurfaceType::Cylinder) == 1,
            "cylinder.step: two caps and the R 60 side: " + why);
    if (cylinder) {
        const auto side = faceOf(*cylinder, SurfaceType::Cylinder);
        u.check(side && near(side->surface.radius, 0.06), "cylinder side radius 60 mm");
        const double height = cylinder->report.boxMax.z - cylinder->report.boxMin.z;
        u.check(near(height, 0.186, 1e-9), "cylinder height 186 mm: " + num(height));
    }
    const auto plate = readFixture(helper, "plate-with-hole.step", dir, &why);
    u.check(plate && count(*plate, SurfaceType::Plane) == 6 && count(*plate, SurfaceType::Cylinder) == 1,
            "plate-with-hole.step: six planes and the R 10 bore: " + why);
    if (plate) {
        const auto bore = faceOf(*plate, SurfaceType::Cylinder);
        u.check(bore && near(bore->surface.radius, 0.01), "bore radius 10 mm");
        int holed = 0;
        for (const auto &f : plate->faces)
            holed += f.surface.type == SurfaceType::Plane && f.loops.size() == 2;
        u.check(holed == 2, "top and bottom faces have an outer loop and the hole: " + QString::number(holed));
    }
    // A file that is not STEP: exit 2 with the reason.
    const QString bad = dir.filePath("bad.step");
    QFile junk(bad);
    if (junk.open(QIODevice::WriteOnly))
        junk.write("not a step file\n");
    junk.close();
    ImportJob::Request r;
    r.path = bad;
    u.check(!importWithHelper(helper, {}, r, 120000, {}, {}, &why) && why.startsWith("The file cannot be read as STEP or IGES"),
            "a malformed STEP file is refused: " + why);
}

UNIT_SUITE(cadHelperStub)
{
    const QString self = QCoreApplication::applicationFilePath();
    const QStringList prefix{"--stub-cadimport"};
    ImportJob::Request r;
    r.path = "part.step";
    QString why;
    const auto run = [&](int code, int sleep, const QString &message, int timeout) {
        qputenv("EVOLVER_STUB_EXIT", QByteArray::number(code));
        qputenv("EVOLVER_STUB_SLEEP", QByteArray::number(sleep));
        qputenv("EVOLVER_STUB_MESSAGE", message.toUtf8());
        return importWithHelper(self, prefix, r, timeout, {}, {}, &why);
    };
    u.check(!run(2, 0, "bad header", 30000) && why == "The file cannot be read as STEP or IGES (bad header)", "exit 2: " + why);
    u.check(!run(3, 0, "", 30000) && why == "The file has no solids or shells", "exit 3: " + why);
    u.check(!run(4, 0, "Standard_Failure", 30000) && why == "The CAD import component failed (Standard_Failure)", "exit 4: " + why);
    u.check(!run(7, 0, "", 30000) && why.contains("code 7"), "other codes name the code: " + why);
    u.check(!run(0, 0, "", 30000) && why.startsWith("The CAD import component wrote no usable cache"), "exit 0 without a cache: " + why);
    u.check(!run(0, 20000, "", 1000) && why == "The CAD import took longer than 1 s and was stopped", "timeout kills the helper: " + why);
    std::atomic_bool stop{false};
    qputenv("EVOLVER_STUB_SLEEP", "20000");
    const auto cancelled = [&] { stop = true; return true; };
    u.check(!importWithHelper(self, prefix, r, 30000, cancelled, {}, &why) && why == "Cancelled", "cancel kills the helper: " + why);
    u.check(!importWithHelper("", {}, r, 1000, {}, {}, &why) && why.contains("not installed"), "no helper: " + why);
    {
        // F4 (FIX-086): the helper path binds the stored hash to the bytes read.
        QTemporaryDir dir;
        const QString part = dir.filePath("part.step"), cache = dir.filePath("prepared.evref");
        QFile f(part);
        u.check(f.open(QIODevice::WriteOnly) && f.write("ISO-10303-21;\n") > 0, "helper hash fixture written");
        f.close();
        const QString hash = fileSha256(part);
        RefData prepared;
        prepared.units = "mm";
        prepared.format = "step";
        prepared.sha256 = hash;
        QString writeWhy;
        u.check(writeCache(cache, prepared, &writeWhy), "prepared cache written: " + writeWhy);
        ImportJob::Request p;
        p.path = part;
        qputenv("EVOLVER_STUB_EXIT", "0");
        qputenv("EVOLVER_STUB_SLEEP", "0");
        qputenv("EVOLVER_STUB_CACHE", cache.toUtf8());
        const auto same = importWithHelper(self, prefix, p, 30000, {}, {}, &why);
        u.check(same && same->sha256 == hash, "unchanged source keeps the hash of the bytes read: " + why);
        qputenv("EVOLVER_STUB_APPEND", "extra\n");
        u.check(!importWithHelper(self, prefix, p, 30000, {}, {}, &why) && why.contains("changed while it was being imported"),
                "a source changed while the helper ran is refused: " + why);
        qunsetenv("EVOLVER_STUB_APPEND");
        qunsetenv("EVOLVER_STUB_CACHE");
    }
    qunsetenv("EVOLVER_STUB_EXIT");
    qunsetenv("EVOLVER_STUB_SLEEP");
    qunsetenv("EVOLVER_STUB_MESSAGE");
}

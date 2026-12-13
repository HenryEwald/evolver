// D-259 Task 4: the reference cache round trip and errors, and ImportJob
// on a mesh fixture (finish, cancel).
#include "unit.h"
#include "cad/importjob.h"
#include "cad/meshreaders.h"
#include <QCborMap>
#include <QCborValue>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QTimer>
using namespace Cad;
using Fluid::SurfaceType;
namespace {
RefData sample()
{
    RefData d;
    d.units = "mm";
    d.format = "stl";
    d.sha256 = QString(64, 'b');
    d.mesh.v = {{0, 0, 0}, {0.01, 0, 0}, {0, 0.01, 0}, {0, 0, 0.01}};
    d.mesh.t = {{0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3}};
    d.mesh.faceOf = {0, 1, 1, 2};
    RefFace plane;
    plane.index = 0;
    plane.surface.type = SurfaceType::Plane;
    plane.surface.point = {0, 0, 0};
    plane.surface.axis = {0, 0, -1};
    plane.loops = {Fluid::Loop{{{0, 0, 0}, {0, 0.01, 0}, {0.01, 0, 0}}, {0, 0, 0}, false}};
    plane.triangles = {0};
    plane.area = 5e-5;
    plane.exact = true;
    plane.fingerprint = "plane:0,0,-1:0";
    RefFace cylinder;
    cylinder.index = 1;
    cylinder.surface.type = SurfaceType::Cylinder;
    cylinder.surface.point = {0.001, 0.002, 0.003};
    cylinder.surface.axis = {0, 0, 1};
    cylinder.surface.radius = 0.06;
    cylinder.loops = {Fluid::Loop{{{0.06, 0, 0}, {-0.06, 0, 0}}, {1, 1}, true}, Fluid::Loop{{{0.06, 0, 0.1}, {0, 0.06, 0.1}}, {0, 1}, false}};
    cylinder.triangles = {1, 2};
    cylinder.residual = 1.25e-6;
    cylinder.area = 0.07;
    cylinder.fingerprint = "cylinder:60";
    RefFace torus;
    torus.index = 2;
    torus.surface.type = SurfaceType::Torus;
    torus.surface.axis = {0, 0, 1};
    torus.surface.radius = 0.048;
    torus.surface.minor = 0.012;
    torus.surface.k = 0.5;
    torus.surface.s0 = -0.25;
    torus.triangles = {3};
    torus.freeform = false;
    RefFace freeform;
    freeform.index = 3;
    freeform.surface.type = SurfaceType::Freeform;
    freeform.freeform = true;
    d.faces = {plane, cylinder, torus, freeform};
    d.report = inspect(d.mesh);
    d.report.warnings = {"Welded 3 vertices"};
    return d;
}
bool same(const RefData &a, const RefData &b) { return encodeCache(a) == encodeCache(b); }
}

UNIT_SUITE(refCacheRoundTrip)
{
    const RefData d = sample();
    QString error;
    const auto back = decodeCache(encodeCache(d), &error);
    u.check(back.has_value(), "the cache decodes: " + error);
    if (!back)
        return;
    u.check(same(*back, d), "decode then encode gives the same bytes");
    u.check(back->units == "mm" && back->format == "stl" && back->sha256 == QString(64, 'b'), "units, format and sha256 survive");
    u.check(back->mesh.v.size() == 4 && back->mesh.t.size() == 4 && back->mesh.faceOf == QVector<int>{0, 1, 1, 2}, "mesh and face_of survive");
    u.check(back->faces.size() == 4, "four faces");
    const auto &c = back->faces[1];
    u.check(c.surface.type == SurfaceType::Cylinder && c.surface.radius == 0.06 && c.surface.point.y == 0.002 && c.surface.axis.z == 1,
            "cylinder surface survives exactly");
    u.check(c.loops.size() == 2 && c.loops[0].sampled && c.loops[0].curveKind == QVector<int>{1, 1} && c.loops[1].points[1].y == 0.06,
            "loops survive with kinds and the sampled flag");
    u.check(c.residual == 1.25e-6 && c.area == 0.07 && c.fingerprint == "cylinder:60" && c.triangles == QVector<int>{1, 2}, "fit data survives");
    u.check(back->faces[0].exact && back->faces[3].freeform && back->faces[3].surface.type == SurfaceType::Freeform, "exact and freeform flags survive");
    const auto &t = back->faces[2];
    u.check(t.surface.minor == 0.012 && t.surface.k == 0.5 && t.surface.s0 == -0.25, "torus minor, k and s0 survive");
    u.check(back->report.warnings == QStringList{"Welded 3 vertices"} && back->report.watertight == d.report.watertight
                && back->report.triangles == 4,
            "report survives");
    QTemporaryDir dir;
    const QString path = dir.filePath("design.refs/abc.evref");
    u.check(writeCache(path, d, &error), "writeCache creates the .refs folder: " + error);
    const auto file = readCache(path, &error);
    u.check(file && same(*file, d), "readCache returns what writeCache wrote");
}

UNIT_SUITE(refCacheErrors)
{
    QString error;
    const QByteArray bytes = encodeCache(sample());
    u.check(!decodeCache(bytes.left(bytes.size() / 2), &error) && error.startsWith("byte offset"), "truncated cache names the offset: " + error);
    QCborMap root = QCborValue::fromCbor(bytes).toMap();
    root[QStringLiteral("version")] = 2;
    u.check(!decodeCache(QCborValue(root).toCbor(), &error) && error.contains("version 2") && error.contains("reads version 1"),
            "a newer cache version is an error, not a guess: " + error);
    root.remove(QStringLiteral("version"));
    u.check(!decodeCache(QCborValue(root).toCbor(), &error) && error.contains("version missing"), "a missing version is an error: " + error);
    root = QCborValue::fromCbor(bytes).toMap();
    root[QStringLiteral("format")] = QStringLiteral("something-else");
    u.check(!decodeCache(QCborValue(root).toCbor(), &error) && error.contains("Not an evolver reference cache"), "foreign CBOR is refused");
    root = QCborValue::fromCbor(bytes).toMap();
    QCborMap mesh = root.value(QStringLiteral("mesh")).toMap();
    QByteArray triangles = mesh.value(QStringLiteral("triangles")).toByteArray();
    triangles[0] = char(99);
    mesh[QStringLiteral("triangles")] = triangles;
    root[QStringLiteral("mesh")] = mesh;
    u.check(!decodeCache(QCborValue(root).toCbor(), &error) && error.contains("names vertex 99"), "a triangle naming a missing vertex is refused: " + error);
    u.check(!readCache("/nonexistent/x.evref", &error) && error.contains("x.evref"), "a missing file names the file: " + error);
    u.check(metresPerUnit("mm") == 0.001 && metresPerUnit("in") == 0.0254 && metresPerUnit("furlong") == 0, "unit table");
}

UNIT_SUITE(refCacheImportJob)
{
    // Finishes on a fixture with SI coordinates and the file hash.
    {
        ImportJob job;
        std::optional<RefData> result;
        QString failure;
        QStringList stages;
        QEventLoop loop;
        QObject::connect(&job, &ImportJob::finished, &loop, [&](const RefData &d) { result = d; loop.quit(); });
        QObject::connect(&job, &ImportJob::failed, &loop, [&](const QString &why) { failure = why; loop.quit(); });
        QObject::connect(&job, &ImportJob::progress, &loop, [&](int, const QString &stage) { stages << stage; });
        QTimer::singleShot(60000, &loop, &QEventLoop::quit);
        job.start({":/cad/cylinder-binary.stl", "mm", "+z"});
        loop.exec();
        u.check(result.has_value(), "ImportJob finishes on cylinder-binary.stl: " + failure);
        if (result) {
            u.near(result->report.boxMax.z, 0.186, 1e-9, "coordinates are SI (186 mm = 0.186 m)");
            u.check(result->mesh.t.size() == 256 && result->report.watertight, "256 triangles, watertight");
            u.check(result->sha256 == fileSha256(":/cad/cylinder-binary.stl") && result->sha256.size() == 64, "sha256 of the source file");
            u.check(result->units == "mm" && result->format == "stl", "units and format recorded");
        }
        u.check(stages.contains("Reading") && stages.last() == "Done", "progress stages: " + stages.join(','));
    }
    // A bad file fails with the reader's message and no result.
    {
        ImportJob job;
        QString failure;
        bool finished = false;
        QEventLoop loop;
        QObject::connect(&job, &ImportJob::finished, &loop, [&](const RefData &) { finished = true; loop.quit(); });
        QObject::connect(&job, &ImportJob::failed, &loop, [&](const QString &why) { failure = why; loop.quit(); });
        QTimer::singleShot(60000, &loop, &QEventLoop::quit);
        job.start({":/cad/missing.stl", "mm", "+z"});
        loop.exec();
        u.check(!finished && failure.contains("missing.stl"), "missing file fails: " + failure);
    }
    // Units are required.
    {
        QString why;
        u.check(!importMesh({":/cad/cylinder-binary.stl", "", "+z"}, {}, {}, &why) && why.contains("units"), "no units: " + why);
    }
    // Cancel: no finished and no failed afterwards.
    {
        ImportJob job;
        int signals_ = 0;
        QObject::connect(&job, &ImportJob::finished, [&](const RefData &) { ++signals_; });
        QObject::connect(&job, &ImportJob::failed, [&](const QString &) { ++signals_; });
        job.start({":/cad/vessel-ascii.stl", "mm", "+z"});
        job.cancel();
        QEventLoop loop;
        QTimer::singleShot(3000, &loop, &QEventLoop::quit);
        loop.exec();
        u.check(signals_ == 0 && !job.running(), "cancel stops the job with no result");
    }
    // E4: a second start replaces the first; only the second reports, once.
    {
        ImportJob job;
        int results = 0;
        QStringList formats;
        QEventLoop loop;
        QObject::connect(&job, &ImportJob::finished, [&](const RefData &d) { ++results; formats << d.format; loop.quit(); });
        QObject::connect(&job, &ImportJob::failed, [&](const QString &) { ++results; loop.quit(); });
        job.start({":/cad/missing.stl", "mm", "+z"});
        job.start({":/cad/cylinder-binary.stl", "mm", "+z"});
        QTimer::singleShot(60000, &loop, &QEventLoop::quit);
        loop.exec();
        QEventLoop settle;
        QTimer::singleShot(500, &settle, &QEventLoop::quit);
        settle.exec();
        u.check(results == 1 && formats.size() == 1 && !job.running(),
                "a replaced start never reports; the current one reports exactly once (" + formats.join(',') + ")");
    }
    // The worker honours the cancel flag itself.
    {
        QString why;
        u.check(!importMesh({":/cad/vessel-ascii.stl", "mm", "+z"}, [] { return true; }, {}, &why) && why == "Cancelled", "importMesh stops on cancel");
    }
}

// D-259 Task 4: the reference cache round trip and errors, and ImportJob
// on a mesh fixture (finish, cancel).
#include "unit.h"
#include "cad/importjob.h"
#include "cad/meshreaders.h"
#include <QCborMap>
#include <QCborValue>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QThread>
#include <QTemporaryDir>
#include <QTimer>
#include <memory>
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

// FIX-086: a Save that cannot write every cache leaves the ones it already
// replaced as they were, and removes the ones it created.
UNIT_SUITE(refCacheCommitAllOrNothing)
{
    QTemporaryDir dir;
    const auto bytesOf = [](const QString &p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
    const auto put = [](const QString &p, const QByteArray &b) { QFile f(p); return f.open(QIODevice::WriteOnly) && f.write(b) == b.size(); };
    const QString old = dir.filePath("d.refs/old.evref"), fresh = dir.filePath("d.refs/new.evref"), blocked = dir.filePath("d.refs/blocked.evref");
    u.check(QDir(dir.path()).mkpath("d.refs/blocked.evref") && put(old, "previous"), "a previous cache and a folder in the way of another");
    QVector<ReferenceCopy> copies{{"A", {}, old, "replacement"}, {"B", {}, fresh, "created"}, {"C", {}, blocked, "never"}};
    QString why;
    u.check(!commitReferenceCaches(copies, &why) && why.contains("C: "), "a blocked cache fails the save by name: " + why);
    u.check(bytesOf(old) == "previous", "the cache replaced before the failure is restored");
    u.check(!QFile::exists(fresh), "the cache created before the failure is removed");
    copies.removeLast();
    why.clear();
    u.check(commitReferenceCaches(copies, &why) && bytesOf(old) == "replacement" && bytesOf(fresh) == "created", "the retry writes both caches " + why);
    u.check(rollbackReferenceCaches(copies, &why) && bytesOf(old) == "previous" && !QFile::exists(fresh), "a rollback undoes a completed commit " + why);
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
    // F4 (FIX-086): a source replaced during reading or recognition is refused;
    // an unchanged source keeps the hash of the bytes that were read.
    {
        QTemporaryDir folder;
        const QString path = folder.filePath("part.stl");
        u.check(QFile::copy(":/cad/cylinder-binary.stl", path) &&
                QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner), "copy the fixture");
        QString why;
        const auto kept = importMesh({path, "mm", "+z"}, {}, {}, &why);
        u.check(kept && kept->sha256 == fileSha256(path), "unchanged source keeps its hash: " + why);
        bool replaced = false;
        const auto changed = importMesh({path, "mm", "+z"}, {}, [&](int, const QString &stage) {
            if (stage != "Healing" || replaced) return;
            QFile f(path);
            replaced = f.open(QIODevice::Append) && f.write("x", 1) == 1;
        }, &why);
        u.check(replaced && !changed && why.contains("changed while it was being imported"),
                "source replaced during import is refused: " + why);
    }
    // The worker honours the cancel flag itself.
    {
        QString why;
        u.check(!importMesh({":/cad/vessel-ascii.stl", "mm", "+z"}, [] { return true; }, {}, &why) && why == "Cancelled", "importMesh stops on cancel");
    }
}

// U3 step 2: how long a second start, or the job's destruction, holds the
// owner thread while an earlier import is still working. A grid of
// n x n squares (2 n^2 triangles) is read, healed, recognised and hashed.
UNIT_SUITE(importJobOwnerWait)
{
    QTemporaryDir folder;
    const QString path = folder.filePath("grid.stl");
    {
        const int n = 400;
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        QByteArray header(80, ' ');
        f.write(header);
        const quint32 count = 2u * n * n;
        f.write(reinterpret_cast<const char *>(&count), 4);
        const auto tri = [&](float ax, float ay, float bx, float by, float cx, float cy) {
            const float v[12] = {0, 0, 1, ax, ay, 0, bx, by, 0, cx, cy, 0};
            f.write(reinterpret_cast<const char *>(v), 48);
            f.write("\0\0", 2);
        };
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) {
                tri(i, j, i + 1, j, i + 1, j + 1);
                tri(i, j, i + 1, j + 1, i, j + 1);
            }
    }
    QElapsedTimer whole;
    {
        ImportJob job;
        QEventLoop loop;
        bool done = false;
        QObject::connect(&job, &ImportJob::finished, &loop, [&](const RefData &) { done = true; loop.quit(); });
        QObject::connect(&job, &ImportJob::failed, &loop, [&](const QString &) { loop.quit(); });
        QTimer::singleShot(120000, &loop, &QEventLoop::quit);
        whole.start();
        job.start({path, "mm", "+z"});
        loop.exec();
        u.check(done, QString("grid import finishes in %1 ms").arg(whole.elapsed()));
    }
    qint64 worst = 0, worstClose = 0;
    QStringList waits;
    for (int offset : {0, 30, 100, 300, 600, 1000, 1500}) {
        auto job = std::make_unique<ImportJob>();
        job->start({path, "mm", "+z"});
        QThread::msleep(offset);
        QElapsedTimer wait;
        wait.start();
        job->start({path, "mm", "+z"});
        const qint64 restart = wait.elapsed();
        QThread::msleep(offset);
        wait.restart();
        job.reset();
        const qint64 close = wait.elapsed();
        waits << QString("%1:%2/%3").arg(offset).arg(restart).arg(close);
        worst = std::max(worst, restart);
        worstClose = std::max(worstClose, close);
    }
    // Before: the second start waited for the first worker, up to 12 s in
    // face recognition. Now it retires the worker; closing waits for the
    // cancelled worker's next poll (healing is the longest unpolled stage).
    u.check(worst < 250 && worstClose < 1500,
            QString("a second start holds the owner thread at most %1 ms, closing %2 ms (offset:restart/close %3)")
                .arg(worst).arg(worstClose).arg(waits.join(' ')));
    // Rapid restarts beyond the retiring bound: only the last start reports, once.
    {
        ImportJob job;
        int results = 0, done = 0;
        QEventLoop loop;
        QObject::connect(&job, &ImportJob::finished, &loop, [&](const RefData &) { ++results; ++done; loop.quit(); });
        QObject::connect(&job, &ImportJob::failed, &loop, [&](const QString &) { ++results; loop.quit(); });
        QElapsedTimer starts;
        starts.start();
        for (int i = 0; i < 5; ++i) {
            job.start({path, "mm", "+z"});
            QThread::msleep(700);
        }
        const qint64 startTime = starts.elapsed() - 5 * 700;
        QTimer::singleShot(120000, &loop, &QEventLoop::quit);
        loop.exec();
        QEventLoop settle;
        QTimer::singleShot(500, &settle, &QEventLoop::quit);
        settle.exec();
        u.check(results == 1 && done == 1, QString("five rapid starts report once (%1 results)").arg(results));
        u.check(startTime < 3000, QString("five starts held the owner thread %1 ms in all").arg(startTime));
    }
}

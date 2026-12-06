#include "importjob.h"
#include "recognise.h"
#include "meshreaders.h"
#include "../fluid/vecmath.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QThread>
#include <cmath>

namespace Cad {
QString fileSha256(const QString &path, const std::function<bool()> &cancelled)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while (!file.atEnd()) {
        if (cancelled && cancelled())
            return {};
        const QByteArray block = file.read(1 << 20);
        if (block.isEmpty() && file.error() != QFile::NoError)
            return {};
        hash.addData(block);
    }
    return QString::fromLatin1(hash.result().toHex());
}

std::optional<RefData> importMesh(const ImportJob::Request &request, const std::function<bool()> &cancelled,
                                  const std::function<void(int, const QString &)> &report, QString *error)
{
    const auto fail = [&](const QString &why) -> std::optional<RefData> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    const double metres = metresPerUnit(request.units);
    if (!(metres > 0))
        return fail("Choose the file's units (m, cm, mm, um, in or ft)");
    if (report)
        report(5, "Reading");
    ReadLimits limits;
    limits.cancelled = cancelled;
    QString format, why;
    auto mesh = readMesh(request.path, limits, &format, &why);
    if (!mesh)
        return fail(why);
    if (cancelled && cancelled())
        return fail("Cancelled");
    if (report)
        report(60, "Healing");
    RefData d;
    d.units = request.units;
    d.format = format;
    // Weld at a millionth of the box diagonal (file units): joins the
    // corners exporters write with rounding, never distinct features.
    const MeshReport before = inspect(*mesh);
    const double diagonal = std::hypot(before.boxMax.x - before.boxMin.x, std::hypot(before.boxMax.y - before.boxMin.y, before.boxMax.z - before.boxMin.z));
    d.report = request.heal ? heal(*mesh, 1e-6 * diagonal, true) : before;
    for (auto &p : mesh->v)
        p = p * metres;
    d.report.boxMin = d.report.boxMin * metres;
    d.report.boxMax = d.report.boxMax * metres;
    d.mesh = std::move(*mesh);
    if (cancelled && cancelled())
        return fail("Cancelled");
    if (request.recognise) {
        if (report)
            report(65, "Recognising faces");
        d.faces = recognise(d.mesh, {}, [&](int percent) {
            if (report)
                report(65 + percent / 5, "Recognising faces");
            return !(cancelled && cancelled());
        });
        if (cancelled && cancelled())
            return fail("Cancelled");
    }
    if (report)
        report(85, "Hashing");
    d.sha256 = fileSha256(request.path, cancelled);
    if (d.sha256.isEmpty())
        return fail(cancelled && cancelled() ? QStringLiteral("Cancelled") : "Cannot read " + QFileInfo(request.path).fileName());
    if (report)
        report(100, "Done");
    return d;
}

ImportJob::ImportJob(QObject *parent) : QObject(parent) { qRegisterMetaType<Cad::RefData>(); }

ImportJob::~ImportJob()
{
    cancel();
    if (worker) {
        worker->wait();
        delete worker;
    }
}

bool ImportJob::running() const { return worker && worker->isRunning(); }

void ImportJob::cancel()
{
    ++generation;                             // results of earlier starts are dropped
    if (stop)
        stop->store(true);
}

void ImportJob::start(const Request &request)
{
    run([request](const std::function<bool()> &cancelled, const std::function<void(int, const QString &)> &report, QString *why) {
        return importMesh(request, cancelled, report, why);
    });
}

void ImportJob::recogniseFaces(const RefData &data)
{
    auto shared = std::make_shared<RefData>(data);
    run([shared](const std::function<bool()> &cancelled, const std::function<void(int, const QString &)> &report, QString *why) -> std::optional<RefData> {
        RefData d = *shared;
        report(0, "Recognising faces");
        d.faces = recognise(d.mesh, {}, [&](int percent) {
            report(percent, "Recognising faces");
            return !cancelled();
        });
        if (cancelled()) {
            *why = "Cancelled";
            return std::nullopt;
        }
        return d;
    });
}

void ImportJob::run(const Body &body)
{
    cancel();
    if (worker) {
        worker->wait();
        delete worker;
        worker = nullptr;
    }
    stop = std::make_shared<std::atomic_bool>(false);
    const int mine = ++generation;
    const auto flag = stop;
    QPointer<ImportJob> self(this);
    // Results come back as queued calls on this object's thread and are
    // dropped when cancel() or a later start() changed the generation.
    const auto post = [self, mine](std::function<void(ImportJob *)> call) {
        if (!self)
            return;
        QMetaObject::invokeMethod(self.data(), [self, mine, call] {
            if (self && self->generation == mine)
                call(self.data());
        }, Qt::QueuedConnection);
    };
    worker = QThread::create([body, flag, post] {
        QString why;
        const auto cancelled = [flag] { return flag->load(); };
        const auto report = [post](int percent, const QString &stage) {
            post([percent, stage](ImportJob *job) { emit job->progress(percent, stage); });
        };
        auto data = body(cancelled, report, &why);
        if (flag->load())
            return;
        if (data) {
            auto shared = std::make_shared<RefData>(std::move(*data));
            post([shared](ImportJob *job) { emit job->finished(*shared); });
        } else {
            post([why](ImportJob *job) { emit job->failed(why); });
        }
    });
    worker->start();
}
}

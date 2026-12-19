#include "importjob.h"
#include "recognise.h"
#include "meshreaders.h"
#include "../fluid/vecmath.h"
#include <QCoreApplication>
#include <utility>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QProcess>
#include <QTemporaryDir>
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
    // F4 (FIX-086): hash the bytes before reading them and again after
    // recognition, so a file replaced while it was imported cannot pair new
    // bytes with geometry read from the old ones.
    if (report)
        report(2, "Hashing");
    const QString hashBefore = fileSha256(request.path, cancelled);
    if (hashBefore.isEmpty())
        return fail(cancelled && cancelled() ? QStringLiteral("Cancelled") : "Cannot read " + QFileInfo(request.path).fileName());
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
    if (d.sha256 != hashBefore)
        return fail(QFileInfo(request.path).fileName() + " changed while it was being imported. Import it again.");
    if (report)
        report(100, "Done");
    return d;
}

QString cadHelperPath()
{
    const QString forced = qEnvironmentVariable("EVOLVER_CADIMPORT");
    if (!forced.isEmpty())
        return QFileInfo(forced).isExecutable() ? forced : QString();
    const QString beside = QDir(QCoreApplication::applicationDirPath()).filePath(
#ifdef Q_OS_WIN
        "evolver-cadimport.exe"
#else
        "evolver-cadimport"
#endif
    );
    return QFileInfo(beside).isExecutable() ? beside : QString();
}

QString helperExitMessage(int code, const QString &stderrText)
{
    QString detail;
    const auto lines = stderrText.trimmed().split('\n', Qt::SkipEmptyParts);
    if (!lines.isEmpty())
        detail = " (" + lines.last().trimmed() + ")";
    switch (code) {
    case 0: return {};
    case 2: return "The file cannot be read as STEP or IGES" + detail;
    case 3: return "The file has no solids or shells" + detail;
    case 4: return "The CAD import component failed" + detail;
    default: return QString("The CAD import component stopped with code %1").arg(code) + detail;
    }
}

std::optional<RefData> importWithHelper(const QString &program, const QStringList &prefix, const ImportJob::Request &request, int timeoutMs,
                                        const std::function<bool()> &cancelled,
                                        const std::function<void(int, const QString &)> &report, QString *error)
{
    const auto fail = [&](const QString &why) -> std::optional<RefData> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    if (program.isEmpty())
        return fail("STEP and IGES need the CAD import component (evolver-cadimport), which is not installed.");
    QTemporaryDir folder;
    if (!folder.isValid())
        return fail("Cannot create a temporary folder for the CAD import");
    const QString out = folder.filePath("part.evref");
    // F4 (FIX-086): the helper hashes the file after reading it, so a change
    // during the read would be recorded as the new bytes. Hash before it
    // starts and again after; an unreadable file is left to the helper's own
    // error.
    const QString hashBefore = fileSha256(request.path, cancelled);
    QStringList arguments = prefix;
    arguments << "--in" << request.path << "--out" << out << "--accuracy" << QString::number(request.accuracy, 'g', 9);
    if (request.heal)
        arguments << "--heal";
    if (report)
        report(5, "Reading with the CAD import component");
    QProcess helper;
    helper.setProcessChannelMode(QProcess::SeparateChannels);
    helper.setStandardOutputFile(QProcess::nullDevice());   // OCCT's progress text
    helper.start(program, arguments);
    if (!helper.waitForStarted(10000))
        return fail("The CAD import component did not start: " + helper.errorString());
    QElapsedTimer clock;
    clock.start();
    QByteArray errors;
    while (!helper.waitForFinished(100)) {
        errors += helper.readAllStandardError();
        if (cancelled && cancelled()) {
            helper.kill();
            helper.waitForFinished(5000);
            return fail("Cancelled");
        }
        if (clock.elapsed() > timeoutMs) {
            helper.kill();
            helper.waitForFinished(5000);
            return fail(QString("The CAD import took longer than %1 s and was stopped").arg(timeoutMs / 1000));
        }
        if (helper.state() == QProcess::NotRunning)
            break;
    }
    errors += helper.readAllStandardError();
    if (helper.exitStatus() != QProcess::NormalExit)
        return fail("The CAD import component stopped unexpectedly");
    if (helper.exitCode() != 0)
        return fail(helperExitMessage(helper.exitCode(), QString::fromLocal8Bit(errors)));
    if (report)
        report(90, "Reading the cache");
    QString why;
    auto data = readCache(out, &why);
    if (!data)
        return fail("The CAD import component wrote no usable cache: " + why);
    const QString name = QFileInfo(request.path).fileName();
    if (hashBefore.isEmpty())
        return fail(cancelled && cancelled() ? QStringLiteral("Cancelled") : "Cannot read " + name);
    const QString hashAfter = fileSha256(request.path, cancelled);
    if (hashAfter != hashBefore || data->sha256.compare(hashBefore, Qt::CaseInsensitive) != 0)
        return fail(cancelled && cancelled() ? QStringLiteral("Cancelled") : name + " changed while it was being imported. Import it again.");
    data->sha256 = hashBefore;
    if (report)
        report(100, "Done");
    return data;
}

void ImportJob::startHelper(const QString &program, const QStringList &prefix, const Request &request, int timeoutMs)
{
    run([program, prefix, request, timeoutMs](const std::function<bool()> &cancelled, const std::function<void(int, const QString &)> &report, QString *why) {
        return importWithHelper(program, prefix, request, timeoutMs, cancelled, report, why);
    });
}

ImportJob::ImportJob(QObject *parent) : QObject(parent) { qRegisterMetaType<Cad::RefData>(); }

ImportJob::~ImportJob()
{
    cancel();
    if (worker)
        retiring << worker;
    worker = nullptr;
    for (QThread *t : std::as_const(retiring)) {
        t->wait();
        delete t;
    }
}

void ImportJob::retire()
{
    if (!worker)
        return;
    QThread *old = std::exchange(worker, nullptr);
    if (old->isFinished()) {
        delete old;
        return;
    }
    // The oldest retiring worker has been cancelled longest; waiting for it
    // bounds the threads to MaxRetiring + 1 without stalling on the newest.
    while (retiring.size() >= MaxRetiring) {
        QThread *oldest = retiring.takeFirst();
        oldest->wait();
        delete oldest;
    }
    retiring << old;
    connect(old, &QThread::finished, this, [this, old] {
        if (!retiring.removeOne(old))
            return;
        old->wait();
        delete old;
    }, Qt::QueuedConnection);
}

bool ImportJob::running() const { return worker && worker->isRunning(); }

void ImportJob::cancel()
{
    ticket.cancel();                          // results of earlier starts are dropped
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
    retire();
    stop = std::make_shared<std::atomic_bool>(false);
    const quint64 mine = ticket.begin();
    const auto flag = stop;
    QPointer<ImportJob> self(this);
    // Results come back as queued calls on this object's thread and are
    // dropped when cancel() or a later start() replaced this start's ticket.
    // E4: the terminal result settles the ticket, so exactly one of finished
    // or failed reaches the owner per start.
    const auto post = [self, mine](Jobs::Terminal terminal, std::function<void(ImportJob *)> call) {
        if (!self)
            return;
        QMetaObject::invokeMethod(self.data(), [self, mine, terminal, call] {
            if (!self || !self->ticket.current(mine))
                return;
            if (terminal != Jobs::Terminal::None && !self->ticket.settle(mine, terminal))
                return;
            call(self.data());
        }, Qt::QueuedConnection);
    };
    worker = QThread::create([body, flag, post] {
        QString why;
        const auto cancelled = [flag] { return flag->load(); };
        const auto report = [post](int percent, const QString &stage) {
            post(Jobs::Terminal::None, [percent, stage](ImportJob *job) { emit job->progress(percent, stage); });
        };
        auto data = body(cancelled, report, &why);
        if (flag->load())
            return;
        if (data) {
            auto shared = std::make_shared<RefData>(std::move(*data));
            post(Jobs::Terminal::Done, [shared](ImportJob *job) { emit job->finished(*shared); });
        } else {
            post(Jobs::Terminal::Failed, [why](ImportJob *job) { emit job->failed(why); });
        }
    });
    worker->start();
}
}

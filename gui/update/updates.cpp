#include "updates.h"
#include "apply.h"
#include "system.h"
#include "updatepanel.h"
#include "../appsettings.h"
#include "../engine.h"
#include "../filehash.h"
#include "../ide/editorworkspace.h"
#include "../install.h"
#include "../modelhistory.h"
#include "../shell.h"
#include "../theme.h"
#include <QAction>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QMenu>
#include <QPushButton>
#include <QMessageBox>
#include <QNetworkReply>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStatusBar>
#include <QToolButton>

namespace Update {
namespace {
constexpr int longestTries = 3;
constexpr char checkedKey[] = "updates/checked", skippedKey[] = "updates/skipped", onCloseKey[] = "updates/onClose",
               resumeKey[] = "updates/resume", newVersionKey[] = "updates/newVersion", newNotesKey[] = "updates/newNotes";

QString mode() { return appSettings().value("updates/mode", "auto").toString(); }
bool betasWanted(const QString &version)
{
    const auto channel = appSettings().value("updates/channel", "match").toString();
    return channel == "beta" || (channel != "stable" && GitHub::isBeta(version));
}
bool checkDue()
{
    const auto last = appSettings().value(checkedKey).toDateTime();
    const auto now = QDateTime::currentDateTimeUtc();
    return !last.isValid() || last > now || last.secsTo(now) >= 24 * 3600;
}
void checked() { appSettings().setValue(checkedKey, QDateTime::currentDateTimeUtc()); }

QJsonObject readObject(const QString &file)
{
    QFile in(file);
    return in.open(QIODevice::ReadOnly) && in.size() < 1024 * 1024 ? QJsonDocument::fromJson(in.readAll()).object() : QJsonObject();
}
} // namespace

Updates::Place Updates::Place::real()
{
    Place place;
    place.site = GitHub::site;
    place.feed = "https://api.github.com/repos/HenryEwald/evolver/releases?per_page=100";
    place.folder = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).filePath("SurfaceEvolver/updates");
    place.install = updatable(Install::root()) ? Install::root() : QString();
    place.version = qApp->applicationVersion();
    return place;
}

Updates::Updates(QMenu *help, Shell &owner) : QObject(&owner), shell(owner), where(Place::real())
{
    setObjectName("updates");
    auto manual = help->addAction("Check for Updates...", this, [this] {
        showPanel();
        if (now != Downloading && now != Unpacking && now != Ready) check(true);
    });
    manual->setObjectName("githubCheck");
    auto restore = help->addAction("Restore Previous Version...", this, [this] {
        const auto version = restorable();
        if (version.isEmpty()) return;
        const auto in = blockers();
        if (engineBusy() || !in.isEmpty()) {
            QMessageBox::information(&shell, "Restore Previous Version",
                engineBusy() ? QString("The engine is working. Stop it or wait until it is done, then try again.")
                             : "Close these first, then try again:\n\n" + in.join('\n'));
            return;
        }
        QMessageBox ask(QMessageBox::Question, "Restore Previous Version",
                        "Go back to version " + version + "?", QMessageBox::Cancel, &shell);
        ask.setInformativeText("Surface Evolver closes, puts the previous version back and opens again. "
                               "Your models and settings stay as they are. Version " + where.version + " will not be offered again.");
        const QAbstractButton *go = ask.addButton("Restore and restart", QMessageBox::AcceptRole);
        ask.exec();
        if (ask.clickedButton() == go) restorePrevious();
    });
    restore->setObjectName("restorePreviousVersion");
    const auto offer = [this, restore] { restore->setEnabled(!restorable().isEmpty()); };
    connect(help, &QMenu::aboutToShow, restore, offer);
    offer();

    shell.statusBar()->addPermanentWidget(updateButton(*this));
    shell.exitRefused = [this] {
        if (!restartWanted && !restoreWanted) return;
        restartWanted = restoreWanted = false;
        emit changed();
    };
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { leave(); });
    waiting.setInterval(3000);
    connect(&waiting, &QTimer::timeout, this, [this] { fetch(); });
    if (!qApp->property("interactiveStartup").toBool()) return;
    daily.setInterval(60 * 60 * 1000);
    connect(&daily, &QTimer::timeout, this, [this] { check(false); });
    daily.start();
    QTimer::singleShot(5000, this, [this] {
        takeReady();
        check(false);
    });
}

Updates::~Updates()
{
    if (reply) { reply->disconnect(this); reply->abort(); }
    join();
}

void Updates::setPlace(const Place &place)
{
    cancelDownload();
    join();
    where = place;
    found = {};
    become(Idle);
}

void Updates::join()
{
    stop = true;
    if (worker.joinable()) worker.join();
    stop = false;
}

void Updates::become(State state, const QString &error)
{
    now = state;
    why = error;
    if (state != Downloading) { other = false; waiting.stop(); }
    if (state != Downloading && state != Unpacking) lock.reset();
    emit changed();
}

QNetworkReply *Updates::get(const QUrl &url, qint64 from)
{
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, "SurfaceEvolver-Desktop");
    request.setRawHeader("Accept-Encoding", "identity");
    if (from > 0) request.setRawHeader("Range", "bytes=" + QByteArray::number(from) + '-');
    request.setTransferTimeout(30000);
    return network.get(request);
}

QString Updates::versionFolder(const QString &version) const { return where.folder + '/' + version; }

void Updates::check(bool manual)
{
    if (now == Checking || now == Downloading || now == Unpacking) return;
    if (!manual && (mode() == "off" || !checkDue())) return;
    const bool ready = now == Ready;
    // A prepared update stays on offer while the list is read.
    if (!ready || manual) become(Checking);
    auto answer = get(QUrl(where.feed));
    connect(answer, &QNetworkReply::readyRead, this, [answer] { if (answer->bytesAvailable() > 16 * 1024 * 1024) answer->abort(); });
    connect(answer, &QNetworkReply::finished, this, [this, answer, manual, ready] {
        answer->deleteLater();
        if (now != Checking && !(ready && now == Ready)) return;
        QString error;
        GitHub::Release release;
        if (answer->error() != QNetworkReply::NoError) error = "GitHub could not be reached. " + answer->errorString();
        else release = GitHub::selectRelease(answer->readAll(), where.version, betasWanted(where.version), error, where.site);
        const bool known = !release.tag.isEmpty();
        if (!known) {
            // No news, but an update prepared earlier is still good.
            if (takeReady()) { if (error.isEmpty()) checked(); return; }
            if (error.isEmpty()) checked();
            return become(error.isEmpty() ? UpToDate : CheckFailed, error);
        }
        if (!manual && release.version() == appSettings().value(skippedKey).toString()) { checked(); return become(UpToDate); }
        if (now == Ready && found.version() == release.version()) return checked();
        found = release;
        if (takeReady()) return checked();
        become(Available, error);
        if (mode() == "auto" && !found.url.isEmpty() && installable()) download();
    });
}

bool Updates::takeReady()
{
    if (!installable()) return false;
    GitHub::Release best;
    for (const auto &info : QDir(where.folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto o = readObject(info.filePath() + "/ready.json");
        const auto version = o.value("version").toString();
        if (version != info.fileName() || !GitHub::newer(version, where.version) || !QFileInfo::exists(info.filePath() + "/stage/evolver-gui.exe")) continue;
        if (!found.tag.isEmpty() ? version != found.version()
                                 : version == appSettings().value(skippedKey).toString() || (GitHub::isBeta(version) && !betasWanted(where.version))) continue;
        if (!best.tag.isEmpty() && !GitHub::newer(version, best.version())) continue;
        best.tag = 'v' + version;
        best.size = o.value("size").toInteger();
        best.sha256 = QByteArray::fromHex(o.value("sha256").toString().toLatin1());
        best.page = QUrl(where.site + "/releases/tag/" + best.tag);
        best.notes = o.value("notes").toString();
    }
    if (best.tag.isEmpty()) return false;
    found = best;
    become(Ready);
    forgetOld();
    return true;
}

// Deletes what is left of other versions. Only folders named after a version are ours.
void Updates::forgetOld()
{
    for (const auto &info : QDir(where.folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const auto version = info.fileName();
        if (!GitHub::newer(version, "0.0") || version == found.version()) continue;
        if (found.tag.isEmpty() && GitHub::newer(version, where.version)) continue;
        QFile::remove(info.filePath() + "/ready.json");
        QDir(info.filePath()).removeRecursively();
    }
}

void Updates::download()
{
    if (found.url.isEmpty() || !installable() || now == Downloading || now == Unpacking || now == Ready) return;
    if (appSettings().value(skippedKey).toString() == found.version()) appSettings().remove(skippedKey);
    tries = 0;
    part = 0;
    have = 0;
    become(Downloading);
    fetch();
}

void Updates::fetch()
{
    if (now != Downloading || reply) return;
    if (!lock) {
        QDir().mkpath(where.folder);
        auto mine = std::make_unique<QLockFile>(where.folder + "/download.lock");
        mine->setStaleLockTime(0);
        if (!mine->tryLock(0)) {
            if (mine->error() != QLockFile::LockFailedError) return become(DownloadFailed, "Cannot write to " + QDir::toNativeSeparators(where.folder) + ".");
            if (!other) { other = true; waiting.start(); emit changed(); }
            takeReady();
            return;
        }
        lock = std::move(mine);
        waiting.stop();
        other = false;
        if (takeReady()) return;          // the other window finished it
        forgetOld();
    }
    const auto folder = versionFolder(found.version());
    QDir().mkpath(folder);
    file = std::make_unique<QFile>(folder + '/' + QString::fromLatin1(found.sha256.toHex()) + ".part");
    if (file->size() > found.size) file->remove();
    have = file->size();
    if (have == found.size) return prepare();
    if (!file->open(QIODevice::WriteOnly | QIODevice::Append)) return become(DownloadFailed, "Cannot write to " + QDir::toNativeSeparators(folder) + ".");
    const qint64 from = have;
    part = double(have) / found.size;
    emit changed();
    reply = get(found.url, from);
    auto accepted = std::make_shared<bool>(false);
    auto local = std::make_shared<QString>();
    auto told = std::make_shared<QElapsedTimer>();
    told->start();
    const auto take = [this, from, accepted, local, told] {
        if (!local->isEmpty()) return;
        if (!*accepted) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status == 206) {
                if (!reply->rawHeader("Content-Range").startsWith("bytes " + QByteArray::number(from) + '-')) *local = "The server sent the wrong part of the file.";
            } else if (status == 200) {
                // The server starts again from the beginning.
                if (from && !file->resize(0)) *local = file->errorString();
                have = 0;
            } else return;                  // an error page; finished() reports it
            *accepted = local->isEmpty();
        }
        const auto bytes = *accepted ? reply->readAll() : QByteArray();
        if (*accepted && have + bytes.size() > found.size) *local = "The download is larger than announced.";
        else if (*accepted && file->write(bytes) != bytes.size()) *local = "Cannot save the download. " + file->errorString();
        if (!local->isEmpty()) return reply->abort();
        if (!bytes.isEmpty()) tries = 0;
        have += bytes.size();
        part = double(have) / found.size;
        if (told->elapsed() > 100) { told->start(); emit changed(); }
    };
    connect(reply, &QNetworkReply::readyRead, this, take);
    connect(reply, &QNetworkReply::finished, this, [this, take, local] {
        if (reply->error() == QNetworkReply::NoError) take();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto error = !local->isEmpty() ? *local : reply->error() != QNetworkReply::NoError ? reply->errorString() : QString();
        reply->deleteLater();
        reply = nullptr;
        const bool flushed = file->flush();
        file->close();
        if (now != Downloading) return;
        if (have == found.size && flushed) return prepare();
        if (status == 416 || (!local->isEmpty() && have > 0 && local->startsWith("The "))) file->remove();
        if (++tries <= longestTries && !(status >= 400 && status < 500 && status != 408 && status != 416 && status != 429)) {
            QTimer::singleShot(where.retryMs, this, [this] { fetch(); });
            return;
        }
        become(DownloadFailed, "The download stopped. " + (error.isEmpty() ? QString("The connection closed early.") : error));
    });
}

void Updates::cancelDownload()
{
    if (now == Unpacking) stop = true;
    if (now != Downloading) return;
    become(Available);
    if (reply) reply->abort();
}

void Updates::prepare()
{
    join();
    part = 0;
    become(Unpacking);
    const auto package = file->fileName(), folder = versionFolder(found.version()), target = stage();
    const auto release = found;
    auto share = std::make_shared<std::atomic<double>>(0);
    auto poll = new QTimer(this);
    connect(poll, &QTimer::timeout, this, [this, share] { part = *share; emit changed(); });
    poll->start(100);
    worker = std::thread([this, package, folder, target, release, share, poll] {
        QString error;
        bool damaged = false;
        if (fileSha256(package) != QString::fromLatin1(release.sha256.toHex())) {
            error = "The download was damaged and has been deleted.";
            damaged = true;
        } else {
            QDir(target).removeRecursively();
            if (unpack(package, target, release.version(), &error, [share](double x) { *share = x; }, &stop)) {
                QSaveFile out(folder + "/ready.json");
                const auto bytes = QJsonDocument(QJsonObject{{"version", release.version()}, {"size", release.size},
                    {"sha256", QString::fromLatin1(release.sha256.toHex())}, {"notes", release.notes}}).toJson();
                if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) error = "Cannot write to " + QDir::toNativeSeparators(folder) + ".";
            } else if (error.isEmpty()) error = "The update could not be unpacked.";
        }
        if (damaged || error.isEmpty()) QFile::remove(package);
        const bool cancelled = stop;
        QMetaObject::invokeMethod(this, [this, poll, error, cancelled] {
            if (worker.joinable()) worker.join();
            stop = false;
            delete poll;
            if (now != Unpacking) return;
            if (cancelled && !error.isEmpty()) return become(Available);
            if (!error.isEmpty()) return become(DownloadFailed, error);
            checked();
            forgetOld();
            become(Ready);
        }, Qt::QueuedConnection);
    });
}

void Updates::skip()
{
    if (found.tag.isEmpty()) return;
    cancelDownload();
    appSettings().setValue(skippedKey, found.version());
    appSettings().remove(onCloseKey);
    if (now == Ready) {
        QFile::remove(versionFolder(found.version()) + "/ready.json");
        QDir(versionFolder(found.version())).removeRecursively();
    }
    found = {};
    become(UpToDate);
}

bool Updates::engineBusy() const { return shell.engine && !shell.engine->finished && !shell.engine->failed && shell.engine->busy(); }

QStringList Updates::blockers() const
{
    QStringList names;
    if (!installable()) return names;
    for (const auto &holder : holders(where.install, QCoreApplication::applicationPid())) names << holder.text();
    return names;
}

bool Updates::onClose() const { return now == Ready && appSettings().value(onCloseKey).toString() == found.version(); }
void Updates::setOnClose(bool on)
{
    if (on && now == Ready) appSettings().setValue(onCloseKey, found.version());
    else appSettings().remove(onCloseKey);
    emit changed();
}

bool Updates::restartAndUpdate()
{
    if (now != Ready || !installable() || engineBusy() || !blockers().isEmpty()) return false;
    restartWanted = true;
    shell.close();
    return true;
}

QString Updates::restorable() const { return installable() ? previousVersion(where.install) : QString(); }
bool Updates::restorePrevious()
{
    if (restorable().isEmpty() || engineBusy() || !blockers().isEmpty()) return false;
    restoreWanted = true;
    shell.close();
    return true;
}

void Updates::showPanel()
{
    auto panel = shell.findChild<QDialog *>("updatePanel");
    if (!panel) panel = new UpdatePanel(*this, &shell);
    panel->show();
    panel->raise();
    panel->activateWindow();
}

static void saveResume(Shell &shell)
{
    const auto shared = [&shell](const QString &path) {
        return path.isEmpty() || !QFileInfo::exists(path) || (shell.modelHistory && shell.modelHistory->privateInput(path)) ? QString() : QFileInfo(path).absoluteFilePath();
    };
    QJsonArray files;
    QString current;
    if (const auto *editor = shell.editorWorkspace) {
        for (int i = 0; i < editor->documentCount(); ++i)
            if (const auto path = shared(editor->pathAt(i)); !path.isEmpty()) files << path;
        if (editor->currentIndex() >= 0) current = shared(editor->pathAt(editor->currentIndex()));
    }
    appSettings().setValue(resumeKey, QJsonDocument(QJsonObject{
        {"at", QDateTime::currentSecsSinceEpoch()}, {"workspace", int(shell.workspace())}, {"model", shared(shell.loadedModelPath)},
        {"design", shared(shell.designPath)}, {"files", files}, {"current", current}}).toJson(QJsonDocument::Compact));
}

Resume takeResume()
{
    auto settings = appSettings();
    Resume resume;
    if (!settings.contains(resumeKey)) return resume;
    const auto o = QJsonDocument::fromJson(settings.value(resumeKey).toByteArray()).object();
    settings.remove(resumeKey);
    const auto age = QDateTime::currentSecsSinceEpoch() - o.value("at").toInteger();
    if (age < 0 || age > 3600) return resume;
    const auto file = [](const QJsonValue &value) { return QFileInfo(value.toString()).isFile() ? value.toString() : QString(); };
    resume.present = true;
    resume.workspace = std::clamp(o.value("workspace").toInt(), 0, 2);
    resume.model = file(o.value("model"));
    resume.design = file(o.value("design"));
    resume.current = file(o.value("current"));
    for (const auto &value : o.value("files").toArray()) if (const auto path = file(value); !path.isEmpty()) resume.files << path;
    return resume;
}

void restorePlace(Shell &shell, const Resume &resume)
{
    if (!resume.present) return;
    const auto workspace = Shell::Workspace(resume.workspace);
    shell.buildEditorWorkspace();   // otherwise built on first use
    for (const auto &path : resume.files) shell.editorWorkspace->openFile(path);
    if (const int index = resume.current.isEmpty() ? -1 : shell.editorWorkspace->indexOfPath(resume.current); index >= 0) shell.editorWorkspace->setCurrent(index);
    if (!resume.design.isEmpty()) { QString why; shell.openDesign(resume.design, &why); }
    else if (workspace == Shell::Workspace::Design) shell.startUntitledDesign();
    shell.selectWorkspace(workspace);
}

void Updates::leave()
{
    if (left || !installable() || shuttingDown()) return;
    const bool update = now == Ready && (restartWanted || (onClose() && blockers().isEmpty()));
    if (!update && !restoreWanted) return;
    left = true;
    Launch launch;
    const auto pid = QString::number(QCoreApplication::applicationPid());
    if (restoreWanted) {
        launch.program = where.install + "/evolver-gui.exe";
        launch.arguments = QStringList{"--restore-previous", where.install, "--wait", pid, "--relaunch"};
    } else {
        launch.program = stage() + "/evolver-gui.exe";
        launch.arguments = QStringList{"--apply-update", where.install, "--from", where.version, "--wait", pid};
        if (restartWanted) launch.arguments << "--relaunch";
    }
    launch.elevate = !writable(where.install);
    auto settings = appSettings();
    settings.remove(onCloseKey);
    if (restoreWanted) {
        settings.setValue(skippedKey, where.version);
        settings.remove(newVersionKey);
    } else {
        settings.setValue(newVersionKey, found.version());
        settings.setValue(newNotesKey, found.notes);
    }
    if (restartWanted || restoreWanted) saveResume(shell);
    settings.sync();
    if (launcher) return launcher(launch);
    if (!restoreWanted) armRecovery(where.install, launch.program);
    // A working directory inside the installation would hold its folder.
    QDir::setCurrent(QDir::tempPath());
    const bool started = launch.elevate ? startElevated(launch.program, launch.arguments) == Start::Started
                                        : QProcess::startDetached(launch.program, launch.arguments, QDir::tempPath());
    if (started) return;
    disarmRecovery(where.install);
    if (restartWanted || restoreWanted) startNormally(where.install + "/evolver-gui.exe");
}

void addActions(QMenu *help, QWidget *window)
{
    if (auto shell = dynamic_cast<Shell *>(window)) new Updates(help, *shell);
}

bool mayStart()
{
    const auto install = QCoreApplication::applicationDirPath();
    if (!updatable(install) && !unfinished(install)) return true;
    const auto lock = updaterLock();
    if (!lock->tryLock(0) && lock->error() == QLockFile::LockFailedError) {
        QMessageBox::information(nullptr, "Surface Evolver", "Surface Evolver is being updated. It can be opened when the update is done.");
        return false;
    }
    if (!unfinished(install)) return true;
    const auto program = QCoreApplication::applicationFilePath();
    if (!writable(install)) {
        lock->unlock();
        QMessageBox::information(nullptr, "Surface Evolver", "An update was interrupted. Windows will ask for permission to put the previous version back.");
        const auto pid = QString::number(QCoreApplication::applicationPid());
        return startElevated(program, {"--recover-update", install, "--wait", pid, "--relaunch"}) != Start::Started;
    }
    QString error;
    const auto outcome = recover(install, &error);
    lock->unlock();
    if (outcome == Recovery::Undone) return !startNormally(program);   // the files of this process may be the new ones
    if (outcome == Recovery::Failed)
        QMessageBox::warning(nullptr, "Surface Evolver", "An interrupted update could not be undone. " + error +
                             "\n\nRun the Surface Evolver setup program again. Your models and settings are not affected.");
    return true;
}

void settled(Shell &shell)
{
    const auto install = Install::root();
    if (updatable(install)) {
        disarmRecovery(install);
        if (const auto lock = updaterLock(); lock->tryLock(0)) clean(install);
    }
    auto settings = appSettings();
    const auto version = settings.value(newVersionKey).toString();
    if (version.isEmpty()) return;
    const auto notes = settings.value(newNotesKey).toString();
    settings.remove(newVersionKey);
    settings.remove(newNotesKey);
    // Another version is running when the update was undone.
    if (version == qApp->applicationVersion()) showWhatsNew(&shell, version, notes);
}

} // namespace Update

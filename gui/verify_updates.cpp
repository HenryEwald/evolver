// D-314: the update manager and its panel against a small local release
// server. Nothing leaves this computer and no installation is changed.
#include "appsettings.h"
#include "ide/editorworkspace.h"
#include "engine.h"
#include "shell.h"
#include "theme.h"
#include "update/apply.h"
#include "update/package.h"
#include "update/updatepanel.h"
#include "update/updates.h"
#include <QAbstractButton>
#include <QApplication>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLockFile>
#include <QMenu>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTextStream>
#include <QToolButton>
#include <QtTest/QTest>

namespace {
// Answers GET with files from memory, honours Range and can hang up early.
class Releases : public QTcpServer {
public:
    QMap<QByteArray, QByteArray> files;
    QStringList requests;             // "path from"
    int cuts = 0;                     // connections to drop half way
    bool ranges = true;
    Releases()
    {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (auto socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                auto head = std::make_shared<QByteArray>();
                connect(socket, &QTcpSocket::readyRead, this, [this, socket, head] {
                    *head += socket->readAll();
                    if (!head->endsWith("\r\n\r\n")) return;
                    answer(socket, *head);
                    head->clear();
                });
            }
        });
        listen(QHostAddress::LocalHost);
    }
    QString site() const { return QString("http://127.0.0.1:%1").arg(serverPort()); }
    int count(const QString &part) const { return int(requests.filter(part).size()); }

private:
    void answer(QTcpSocket *socket, const QByteArray &head)
    {
        const auto path = head.split(' ').value(1);
        qint64 from = 0;
        for (const auto &line : head.split('\n'))
            if (line.toLower().startsWith("range: bytes=")) from = line.mid(13).split('-').value(0).trimmed().toLongLong();
        requests << QString::fromLatin1(path) + ' ' + QString::number(from);
        if (!files.contains(path)) { socket->write("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n"); socket->disconnectFromHost(); return; }
        const auto all = files.value(path);
        if (!ranges) from = 0;
        const auto body = all.mid(from);
        QByteArray reply = from ? "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes " + QByteArray::number(from) + '-' + QByteArray::number(all.size() - 1) + '/' + QByteArray::number(all.size()) + "\r\n"
                                : QByteArray("HTTP/1.1 200 OK\r\n");
        reply += "Content-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n";
        const bool cut = path.endsWith(".evup") && cuts > 0;
        if (cut) --cuts;
        socket->write(reply + (cut ? body.left(body.size() / 2) : body));
        socket->disconnectFromHost();
    }
};

void put(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) f.write(bytes);
}
void tree(const QString &root, const QMap<QString, QByteArray> &files)
{
    QByteArray manifest;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        put(root + '/' + it.key(), it.value());
        manifest += QCryptographicHash::hash(it.value(), QCryptographicHash::Sha256).toHex() + "  " + it.key().toUtf8() + '\n';
    }
    put(root + '/' + Update::mainManifest, manifest);
}
}

int verifyUpdates(Shell &shell, Engine &engine, const QString &directory)
{
    using Update::Updates;
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    const auto check = [&](bool ok, const QString &name) { log << (ok ? "PASS " : "FAIL ") << name << Qt::endl; passed &= ok; };
    const auto done = [&] { log << "RESULT " << (passed ? "PASS" : "FAIL") << Qt::endl; return passed ? 0 : 1; };

    auto updates = shell.findChild<Updates *>("updates");
    auto chip = shell.findChild<QToolButton *>("updateChip");
    auto restore = shell.findChild<QAction *>("restorePreviousVersion");
    check(updates && chip && !chip->isVisible() && updates->state() == Updates::Idle, "a start in verification looks for nothing and shows no button");
    check(restore && !restore->isEnabled(), "Restore Previous Version is off without a previous version");
    if (!updates || !chip) return done();

    QTemporaryDir temp;
    QByteArray noise(3000000, 0);
    quint32 x = 1;
    for (auto &c : noise) { x = x * 1664525 + 1013904223; c = char(x >> 24); }
    const auto stage = temp.filePath("release"), package = temp.filePath("p.evup"), install = temp.filePath("install");
    tree(stage, {{"evolver-gui.exe", noise}, {"evolver-engine.exe", "engine 2"}});
    tree(install, {{"evolver-gui.exe", "gui 1"}, {"evolver-engine.exe", "engine 1"}});
    QString error;
    check(Update::pack(stage, {}, "2.70a-beta.6", package, &error), "writes a package " + error);
    QFile in(package);
    in.open(QIODevice::ReadOnly);
    const auto bytes = in.readAll();
    in.close();

    Releases server;
    const QString site = server.site(), asset = "/releases/download/v2.70a-beta.6/SurfaceEvolver-2.70a-win64-update.evup";
    const QString notes = "## Fluids\n\n- Drops keep their **contact angle**\n- [Manual](https://example.org)\n\n<script>no</script>";
    const auto publish = [&](const QByteArray &data, bool withPackage = true) {
        QJsonObject file{{"name", "SurfaceEvolver-2.70a-win64-update.evup"}, {"size", bytes.size()}, {"browser_download_url", site + asset},
                         {"digest", "sha256:" + QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex())}};
        QJsonObject release{{"tag_name", "v2.70a-beta.6"}, {"draft", false}, {"prerelease", true}, {"body", notes}, {"assets", withPackage ? QJsonArray{file} : QJsonArray{}}};
        server.files["/feed"] = QJsonDocument(QJsonArray{release}).toJson();
        server.files[asset.toLatin1()] = data;
    };
    publish(bytes);
    Updates::Place place;
    place.site = site;
    place.feed = site + "/feed";
    place.folder = temp.filePath("updates");
    place.install = install;
    place.version = "2.70a-beta.5";
    place.retryMs = 50;
    updates->setPlace(place);
    const auto reaches = [&](Updates::State state, int ms = 15000) { return QTest::qWaitFor([&] { return updates->state() == state; }, ms); };
    const auto panel = [&] { return shell.findChild<QDialog *>("updatePanel"); };
    const auto button = [&](const char *name) { return panel()->findChild<QAbstractButton *>(name); };
    const auto text = [&](const char *name) { return panel()->findChild<QLabel *>(name)->text(); };
    const auto picture = [&](const QString &name) { QTest::qWait(50); panel()->grab().save(QDir(directory).filePath(name + ".png")); };

    // Settings.
    appSettings().setValue("updates/mode", "off");
    updates->check(false);
    check(updates->state() == Updates::Idle && server.requests.isEmpty(), "Do nothing makes no request");
    appSettings().setValue("updates/mode", "notify");
    updates->check(false);
    check(reaches(Updates::Available) && chip->isVisible() && chip->text() == "Update available" && !server.count(".evup"), "Only tell me offers without downloading");
    check(!QApplication::activeModalWidget(), "no pop-up");
    appSettings().setValue("updates/channel", "stable");
    updates->check(true);
    check(reaches(Updates::UpToDate) && !chip->isVisible(), "Releases only leaves betas out");
    appSettings().remove("updates/channel");

    // The panel, and a download by hand that is cut twice.
    shell.findChild<QAction *>("githubCheck")->trigger();
    check(panel() && panel()->isVisible() && !panel()->isModal() && panel()->frameGeometry().right() < 0, "Check for Updates opens a panel beside the work");
    if (!panel()) return done();
    check(reaches(Updates::Available) && text("updateTitle").contains("2.70a-beta.6") && button("updatePrimary")->text() == "Download" && text("updateVersions").contains("2.70a-beta.5"),
          "the panel names both versions");
    auto shown = panel()->findChild<QTextBrowser *>("updateNotes");
    check(shown->toPlainText().contains("contact angle") && !shown->toPlainText().contains("##"), "shows the release notes as formatted text");
    picture("available");
    server.cuts = 2;
    server.requests.clear();
    button("updatePrimary")->click();
    check(reaches(Updates::Ready), "downloads and prepares after two lost connections " + updates->error());
    const auto parts = server.requests.filter(".evup");
    check(parts.size() == 3 && !parts[1].endsWith(" 0") && !parts[2].endsWith(" 0"), "continues where the connection was lost: " + parts.join(", ").remove(asset));
    check(QFile::exists(place.folder + "/2.70a-beta.6/stage/evolver-gui.exe") && QDir(place.folder + "/2.70a-beta.6").entryList({"*.part"}).isEmpty(), "keeps the prepared version, not the package");
    check(chip->isVisible() && chip->text() == "Update ready" && button("updatePrimary")->text() == "Restart and update" && button("updatePrimary")->isEnabled(), "offers Restart and update");
    picture("ready");

    // Never the same download twice.
    server.requests.clear();
    updates->setPlace(place);
    check(!chip->isVisible(), "a fresh start shows nothing yet");
    appSettings().setValue("updates/mode", "auto");
    appSettings().remove("updates/checked");
    updates->check(false);
    check(reaches(Updates::Ready) && !server.count(".evup"), "a later start uses the prepared version");
    server.requests.clear();
    updates->check(false);
    QTest::qWait(100);
    check(server.requests.isEmpty() && updates->state() == Updates::Ready, "looks once a day");

    // What blocks it.
    QProcess other;
    const auto helper = install + "/evolver-mcp.exe";
    QFile::copy(qEnvironmentVariable("WINDIR") + "/System32/ping.exe", helper);
    // Started by another program: this window's own children do not count.
    other.start("cmd.exe", {"/c", QDir::toNativeSeparators(helper), "-n", "8", "127.0.0.1"});
    check(other.waitForStarted() && QTest::qWaitFor([&] { return !updates->blockers().isEmpty(); }, 3000) && updates->blockers().value(0).contains("agent server", Qt::CaseInsensitive), "finds a program of the installation that still runs: " + updates->blockers().join("; "));
    check(QTest::qWaitFor([&] { return !button("updatePrimary")->isEnabled(); }, 3000) && text("updateStatus").contains("agent server", Qt::CaseInsensitive) && !updates->restartAndUpdate(),
          "the panel names it and waits");
    picture("blocked");
    other.waitForFinished(20000);
    check(QTest::qWaitFor([&] { return button("updatePrimary")->isEnabled(); }, 3000), "continues once it has closed");
    QFile::remove(helper);

    button("updateOnClose")->click();
    check(updates->onClose() && !panel()->isVisible(), "Update when I close is remembered");
    updates->showPanel();
    button("updateOnClose")->click();
    check(!updates->onClose(), "and can be taken back");

    // Skip, and a later check by hand.
    button("updateSkip")->click();
    appSettings().remove("updates/checked");
    updates->check(false);
    check(reaches(Updates::UpToDate) && !chip->isVisible() && !QFile::exists(place.folder + "/2.70a-beta.6"), "a skipped version stays away and frees its space");
    appSettings().setValue("updates/mode", "notify");
    updates->check(true);
    check(reaches(Updates::Available), "a check by hand offers it again");

    // Damage, a server without ranges, another window, no package.
    auto bad = bytes;
    bad[bad.size() / 2] = char(bad[bad.size() / 2] ^ 1);
    publish(bad);
    updates->download();
    check(reaches(Updates::DownloadFailed) && updates->error().contains("damaged") && !QFile::exists(place.folder + "/2.70a-beta.6/stage/evolver-gui.exe"), "refuses a changed package");
    updates->showPanel();
    picture("failed");
    publish(bytes);
    {
        QLockFile held(place.folder + "/download.lock");
        check(held.tryLock(1000), "another window holds the download");
        server.requests.clear();
        updates->download();
        QTest::qWait(200);
        check(updates->waitingForOther() && !server.count(".evup") && text("updateStatus").contains("Another"), "waits for the other window");
    }
    server.ranges = false;
    server.cuts = 1;
    check(reaches(Updates::Ready), "then downloads it, also from a server that cannot continue a file " + updates->error());

    // Restart: what would be started, and where the program continues.
    // This route's engine still runs; the exit below ends it.
    QList<Updates::Launch> launches;
    updates->launcher = [&](const Updates::Launch &launch) { launches << launch; };
    updates->leave();
    check(launches.isEmpty(), "closing normally starts nothing");
    const auto model = shell.loadedModelPath;
    {
        const bool unbuilt = !shell.editorWorkspace;
        Update::Resume place;
        place.present = true;
        place.workspace = int(Shell::Workspace::Editor);
        place.files = QStringList{model};
        place.current = model;
        Update::restorePlace(shell, place);
        check(unbuilt && shell.workspace() == Shell::Workspace::Editor && shell.editorWorkspace && shell.editorWorkspace->indexOfPath(model) >= 0,
              "opens the workspace and its files again");
    }
    check(QTest::qWaitFor([&] { return !engine.busy(); }, 5000) && updates->restartAndUpdate(), "Restart and update closes the window");
    updates->leave();
    const auto launch = launches.value(0);
    check(launches.size() == 1 && launch.program == place.folder + "/2.70a-beta.6/stage/evolver-gui.exe" && !launch.elevate &&
              launch.arguments == QStringList{"--apply-update", install, "--from", "2.70a-beta.5", "--wait", QString::number(QCoreApplication::applicationPid()), "--relaunch"},
          "starts the prepared version as the updater: " + launch.arguments.join(' ').remove(temp.path()));
    const auto resume = Update::takeResume();
    check(resume.present && resume.workspace == int(Shell::Workspace::Editor) && !model.isEmpty() && QFileInfo(resume.model) == QFileInfo(model), "remembers the workspace and the model");
    check(!Update::takeResume().present, "only once");

    appSettings().setValue("updates/newVersion", qApp->applicationVersion());
    appSettings().setValue("updates/newNotes", notes);
    Update::settled(shell);
    auto whatsNew = shell.findChild<QDialog *>("whatsNew");
    check(whatsNew && whatsNew->findChild<QTextBrowser *>("whatsNewNotes")->toPlainText().contains("contact angle"), "What's new appears after the update");
    if (whatsNew) { QTest::qWait(50); whatsNew->grab().save(QDir(directory).filePath("whatsnew.png")); whatsNew->close(); }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    Update::settled(shell);
    check(!shell.findChild<QDialog *>("whatsNew"), "once");

    publish(bytes, false);
    auto elsewhere = place;
    elsewhere.install.clear();
    elsewhere.folder = temp.filePath("updates2");
    updates->setPlace(elsewhere);
    updates->check(true);
    check(reaches(Updates::Available) && !button("updatePage")->isHidden() && button("updatePrimary")->isHidden(), "a copy that was not installed gets the release page");
    updates->showPanel();
    picture("portable");
    panel()->hide();
    return done();
}

// D-314: update packages, and replacing an installation's files and back.
#include "unit.h"
#include "update/apply.h"
#include "update/package.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QTemporaryDir>

namespace {
using Files = QMap<QString, QByteArray>;

void put(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) f.write(bytes);
}
QByteArray get(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("(missing)");
}
void tree(const QString &root, const Files &files)
{
    QByteArray manifest;
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        put(root + '/' + it.key(), it.value());
        manifest += QCryptographicHash::hash(it.value(), QCryptographicHash::Sha256).toHex() + "  " + it.key().toUtf8() + '\n';
    }
    put(root + '/' + Update::mainManifest, manifest);
}
// Everything but the updater's own folder.
Files read(const QString &root)
{
    Files all;
    QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const auto path = QDir(root).relativeFilePath(it.next());
        if (!path.startsWith(".update")) all.insert(path, get(root + '/' + path));
    }
    return all;
}
const Files one = {{"evolver-gui.exe", "gui 1"}, {"evolver-engine.exe", "engine 1"}, {"Qt6Core.dll", "qt"}, {"fe/cube.fe", "cube 1"},
                   {"fe/old/gone.fe", "gone"}, {"doc/a b.htm", "manual 1"}};
const Files two = {{"evolver-gui.exe", "gui 2"}, {"evolver-engine.exe", "engine 2"}, {"Qt6Core.dll", "qt"}, {"fe/cube.fe", "cube 2"},
                   {"fe/new/fresh.fe", QByteArray(300000, 'x')}, {"doc/a b.htm", "manual 1"}, {"empty.txt", ""}};
}

UNIT_SUITE(updatepackage)
{
    using namespace Update;
    for (const char *bad : {"", "/a", "../a", "a/../b", "C:/a", "a\\b", "a//b", ".update/x", ".UPDATE/x", "a/", "./a", "a:b", "nul\n"})
        u.check(!safePath(bad), QString("rejects the path '%1'").arg(bad).simplified());
    u.check(safePath("doc/a b.htm") && safePath("evolver-gui.exe"), "accepts ordinary paths");

    QTemporaryDir dir;
    const auto stage = dir.filePath("stage"), package = dir.filePath("p.evup");
    tree(stage, two);
    QString error;
    u.check(pack(stage, {}, "2.0-beta.1", package, &error), "packs a stage " + error);
    Index index;
    u.check(readIndex(package, &index, &error) && index.version == "2.0-beta.1" && index.files.size() == two.size() + 1, "reads the index back " + error);
    double last = 0;
    u.check(unpack(package, dir.filePath("out"), "2.0-beta.1", &error, [&](double x) { last = x; }) && read(dir.filePath("out")) == read(stage) && last == 1,
            "unpacks the same files " + error);
    u.check(!unpack(package, dir.filePath("other"), "2.0", &error), "refuses another version's package");
    const auto bytes = get(package);
    int accepted = 0, tried = 0;
    for (qsizetype at = 0; at < bytes.size(); at += std::max<qsizetype>(1, bytes.size() / 60)) {
        auto bad = bytes;
        bad[at] = char(bad[at] ^ 0x41);
        put(dir.filePath("bad.evup"), bad);
        const auto out = dir.filePath(QString("bad%1").arg(tried++));
        if (unpack(dir.filePath("bad.evup"), out, "2.0-beta.1", &error) && read(out) != read(stage)) ++accepted;
    }
    u.check(tried > 20 && !accepted, QString("a changed byte never yields changed files (%1 places)").arg(tried));
    put(dir.filePath("short.evup"), bytes.left(bytes.size() - 5));
    u.check(!unpack(dir.filePath("short.evup"), dir.filePath("short"), "2.0-beta.1", &error), "refuses a shortened package");
    put(stage + "/evolver-gui.exe", "altered");
    u.check(!pack(stage, {}, "2.0", dir.filePath("q.evup"), &error), "does not pack a file that differs from its manifest");
}

UNIT_SUITE(updateapply)
{
    using namespace Update;
    QTemporaryDir dir;
    const auto stage = dir.filePath("stage");
    tree(stage, two);
    int number = 0;
    const auto fresh = [&] { const auto path = dir.filePath(QString("install%1").arg(number++)); tree(path, one); put(path + "/mine.txt", "mine"); return path; };
    auto after = read(stage);
    after.insert("mine.txt", "mine");
    Plan plan;
    QString error;

    auto install = fresh();
    const auto before = read(install);
    u.check(updatable(install) && !updatable(dir.path()), "recognises an installation");
    u.check(makePlan(install, stage, "1", "2", &plan, &error) && plan.changes.size() == 7 && plan.changes.last().path == "evolver-gui.exe",
            QString("plans only the differences, the program last (%1)").arg(plan.changes.size()));
    QStringList steps;
    auto result = apply(install, plan, {}, [&](const QString &step) { steps << step; return true; });
    u.check(result.state == Result::Done && read(install) == after, "installs the new files and keeps others " + result.error);
    u.check(!QFileInfo::exists(install + "/fe/old") && !unfinished(install), "removes files and folders the release dropped");
    Plan again;
    u.check(makePlan(install, stage, "2", "2", &again, &error) && again.changes.isEmpty() && apply(install, again).state == Result::Done
            && previousVersion(install) == "1", "keeps the previous version, also when the same release is applied again");
    Plan back;
    u.check(makeRestorePlan(install, &back, &error), "plans the way back " + error);
    result = apply(install, back);
    u.check(result.state == Result::Done && read(install) == before && previousVersion(install).isEmpty(), "restores the previous version exactly " + result.error);
    clean(install);
    u.check(!QFileInfo::exists(install + "/.update"), "leaves nothing behind after a restore");

    // A power cut before every step, then the repair, which itself is repeated.
    int wrong = 0, undone = 0, finished = 0;
    for (const auto &cut : steps) {
        install = fresh();
        makePlan(install, stage, "1", "2", &plan, &error);
        const auto stopped = apply(install, plan, {}, [&](const QString &step) { return step != cut; });
        const auto outcome = recover(install, &error);
        const auto now = read(install);
        const bool old = now == before, next = now == after;
        undone += old;
        finished += next;
        if (stopped.state != Result::Interrupted || outcome == Recovery::Failed || unfinished(install) || !(old || next)
            || recover(install) != Recovery::Nothing) { ++wrong; u.check(false, "recovers from a cut at " + cut + ' ' + error); continue; }
        if (old) {
            makePlan(install, stage, "1", "2", &plan, &error);
            if (apply(install, plan).state != Result::Done || read(install) != after) { ++wrong; u.check(false, "updates after a cut at " + cut); }
        }
    }
    u.check(!wrong && undone > 20 && finished == 1, QString("every cut leaves one whole version (%1 old, %2 new)").arg(undone).arg(finished));

    install = fresh();
    put(install + "/fe/cube.fe", "my cube");
    put(install + "/doc/a b.htm", "my manual");
    put(install + "/Qt6Core.dll", "broken");
    makePlan(install, stage, "1", "2", &plan, &error);
    result = apply(install, plan);
    u.check(result.kept == QStringList{"fe/cube (your copy).fe"} && get(install + "/fe/cube (your copy).fe") == "my cube" && get(install + "/fe/cube.fe") == "cube 2",
            "keeps an edited sample beside the new one");
    u.check(get(install + "/doc/a b.htm") == "my manual" && get(install + "/Qt6Core.dll") == "qt", "leaves an edit the release does not touch; repairs a damaged program file");

    install = fresh();
    makePlan(install, stage, "1", "2", &plan, &error);
    put(stage + "/fe/cube.fe", "damaged");
    result = apply(install, plan);
    u.check(result.state == Result::Unchanged && read(install) == before && !unfinished(install), "a damaged stage changes nothing");
    put(stage + "/fe/cube.fe", "cube 2");
#ifdef Q_OS_WIN
    {
        QFile held(install + "/evolver-engine.exe");
        held.open(QIODevice::ReadOnly);   // without delete sharing, as a program that reads it
        result = apply(install, plan);
    }
    u.check(result.state == Result::RolledBack && read(install) == before && !result.error.isEmpty(), "a file in use puts everything back: " + result.error);
#endif
}

// --verify-cad-import DIR (D-259 Task 5): opens the Import dialog on each
// mesh fixture in a real window, checks the report text, commits the import
// (one Design Undo step "Import <file>"), the Browser's References rows and
// the metal reference triangles, Undo and Redo, Save and reopen with the
// cache found beside the design, and that a corrupt file leaves the design
// byte for byte unchanged. Captures the whole window at QT_SCALE_FACTOR 1
// and runs itself again at 2. Nothing here sends an engine command.
#include "verify_workspacecommon.h"
#include "commandhistory.h"
#include "shell.h"
#include "engine.h"
#include "viewport.h"
#include "verifycapture.h"
#include "cad/cadshell.h"
#include "cad/importdialog.h"
#include "cad/refcache.h"
#include "authoring/generatedauthorids.h"
#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeWidget>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>
#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#endif

namespace {
const char *childVariable = "EVOLVER_CAD_IMPORT_CHILD";

bool copyResource(const QString &resource, const QString &target)
{
    QFile in(resource), out(target);
    return in.open(QIODevice::ReadOnly) && out.open(QIODevice::WriteOnly) && out.write(in.readAll()) == in.size();
}
}

int verifyCadImport(Shell &shell, Engine &engine, const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return 2;
    QTextStream log(&file);
    bool passed = true;
    auto check = [&](bool ok, const QString &text) {
        log << (ok ? "PASS " : "FAIL ") << text << '\n';
        log.flush();
        passed &= ok;
    };
    auto wait = [&](auto predicate, int limit = 30000) {
        QElapsedTimer clock;
        clock.start();
        while (!predicate() && clock.elapsed() < limit)
            QTest::qWait(20);
        return predicate();
    };
    const QString scale = qEnvironmentVariable("QT_SCALE_FACTOR", "1");
    check(wait([&] { return engine.ready && !engine.busy(); }), "real engine ready");
    log << "platform " << QGuiApplication::platformName() << " renderer " << shell.viewport->renderer << '\n';
    check(QGuiApplication::platformName() == "windows" && shell.isVisible() && shell.windowHandle()->isExposed()
          && shell.frameGeometry().right() < 0 && shell.frameGeometry().bottom() < 0, "real window exposed off desktop");
    check(shell.viewport->isValid(), "real graphics context");
    if (auto autosave = shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))
        autosave->setChecked(false);
    shell.setMinimumSize(1600, 960);
    shell.resize(1600, 960);
    const int engineHistory = shell.historyRecords.size();
    auto mode = WorkspaceEvidence::selector(shell);
    check(mode != nullptr, "workspace switch exists");
    if (!mode)
        return 1;
    mode->setCurrentIndex(2);
    QTest::qWait(200);
    check(shell.designMode, "Design workspace");
    auto start = FluidDesign::empty();
    start.gravity.enabled = false;
    shell.applyDesignEdit(start, "CAD import route fixture");
    shell.designUndo.clear();

    QTemporaryDir scratch;
    check(scratch.isValid(), "scratch folder");
    const QDir work(scratch.path());
    // The shell starts on the live model's datafile; caches go beside the
    // design, so the route first saves its design into the scratch folder.
    QString why;
    check(shell.saveDesign(work.filePath("start.evfd"), &why) && Cad::cacheFolder(shell).startsWith(work.path()),
          "design saved in the scratch folder: " + why + " " + Cad::cacheFolder(shell));
    auto capture = [&](const QString &name) {
        shell.viewport->fit();
        wait([&] { return !shell.viewport->navigation.animating(); });
        QTest::qWait(150);
        check(Verify::captureWindow(&shell, out, name), "whole-window capture " + name + " at scale " + scale);
    };
    auto referenceRows = [&] {
        QStringList rows;
        auto tree = shell.findChild<QTreeWidget *>("designTree");
        for (QTreeWidgetItemIterator it(tree); tree && *it; ++it)
            if ((*it)->data(0, Qt::UserRole + 1).toString() == "reference")
                rows << (*it)->text(0) + ((*it)->font(0).italic() ? " italic" : " upright");
        return rows;
    };
    auto referenceTriangles = [&](const QString &id) {
        int n = 0;
        for (const auto &t : shell.viewport->designScene().triangles)
            if (t.feature == id && t.face <= Cad::ReferenceFace)
                ++n;
        return n;
    };
    // Opens the dialog on one file and waits for the worker read to settle.
    auto open = [&](const QString &path) -> Cad::ImportDialog * {
        bool settled = false;
        auto dialog = Cad::openImportDialog(shell, path);
        if (!dialog)
            return nullptr;
        dialog->settled = [&] { settled = true; };
        wait([&] { return settled || dialog->ready() || !dialog->failure().isEmpty(); });
        QTest::qWait(100);
        return dialog;
    };

    struct Fixture { QString file, units; int triangles; bool closed; };
    QVector<Fixture> fixtures{
        {"cylinder-ascii.stl", "mm", -1, true}, {"vessel-binary.stl", "mm", -1, true},
        {"cylinder.obj", "mm", -1, true}, {"cylinder.ply", "mm", -1, true},
        {"open-box-ascii.stl", "mm", -1, false}};
    // D-259 Task 12: STEP through evolver-cadimport when it is installed.
    if (Cad::cadHelperPath().isEmpty())
        log << "SKIP vessel.step: evolver-cadimport is not beside evolver-gui\n";
    else
        fixtures << Fixture{"vessel.step", "mm", -1, true};
    int imported = 0;
    for (const auto &f : fixtures) {
        const QString path = work.filePath(f.file);
        if (!copyResource(":/cad/" + f.file, path)) {
            check(false, "fixture " + f.file + " is in the route's resources");
            continue;
        }
        auto dialog = open(path);
        check(dialog && dialog->ready(), f.file + " reads: " + (dialog ? dialog->failure() : QString("no dialog")));
        if (!dialog || !dialog->ready()) {
            if (dialog)
                dialog->reject();
            continue;
        }
        auto lines = dialog->findChild<QListWidget *>("cadImportChecks");
        QStringList text;
        for (int i = 0; lines && i < lines->count(); ++i)
            text << lines->item(i)->text();
        log << f.file << " report: " << text.join(" | ") << '\n';
        check(text.join(' ').contains(f.closed ? "Closed surface" : "open edges"), f.file + " report says " + (f.closed ? "closed surface" : "open edges"));
        check(dialog->units() == f.units, f.file + " units guess " + dialog->units());
        check(text.join(' ').contains("faces recognised"), f.file + " report lists the recognised faces");
        if (imported == 0) {
            capture("import-dialog-window");
            check(dialog->grab().save(out.filePath("import-dialog.png")), "Import dialog capture at scale " + scale);
        }
        const int before = shell.designUndo.index();
        const int count = shell.design.references.size();
        auto ok = dialog->findChild<QPushButton *>("cadImportOk");
        check(ok && ok->isEnabled(), f.file + " OK enabled");
        if (ok)
            QTest::mouseClick(ok, Qt::LeftButton);
        QTest::qWait(200);
        check(shell.design.references.size() == count + 1 && shell.designUndo.index() == before + 1
              && shell.designUndo.text(before).startsWith("Import "), f.file + " import is one Undo step: " + shell.designUndo.text(before));
        if (shell.design.references.size() == count + 1) {
            const auto r = shell.design.references.last();
            check(QFileInfo::exists(Cad::resolveCache(shell, r)), f.file + " cache written");
            check(referenceTriangles(r.id) > 0, f.file + " draws metal reference triangles");
            const auto *data = Cad::referenceData(shell, r);
            check(data && !data->faces.isEmpty(), f.file + " cache carries " + QString::number(data ? data->faces.size() : 0) + " recognised faces");
            if (f.file.endsWith(".step")) {
                bool exact = data && data->faces.size() == 4;
                for (int i = 0; data && i < data->faces.size(); ++i)
                    exact = exact && data->faces[i].exact && data->faces[i].residual == 0;
                check(exact, f.file + ": four exact faces (lid, shell, knuckle, dish) with residual 0");
            }
            ++imported;
        }
    }
    const auto rows = referenceRows();
    log << "rows: " << rows.join(" | ") << '\n';
    check(rows.size() == imported && rows.join(' ').count("italic") == imported, "Browser lists every reference in italics");
    auto card = shell.findChild<QWidget *>("designStartCard");
    check(!card || !card->isVisible(), "the start card is hidden once the design has a reference");
    capture("references");

    // Undo and Redo of the last import.
    const auto withAll = shell.design.serialize();
    shell.designUndo.undo();
    check(shell.design.references.size() == imported - 1, "Undo removes the last reference");
    shell.designUndo.redo();
    check(shell.design.serialize() == withAll, "Redo restores the design byte for byte");

    // Save, reopen, cache found.
    const QString saved = work.filePath("route.evfd");
    check(shell.saveDesign(saved, &why), "Save: " + why);
    check(QDir(saved + ".refs").exists() || QDir(work.filePath("route.refs")).exists(), "the .refs folder exists beside the design");
    check(shell.openDesign(saved, &why, true), "reopen: " + why);
    int found = 0;
    for (const auto &r : shell.design.references)
        found += QFileInfo::exists(Cad::resolveCache(shell, r)) && Cad::referenceData(shell, r);
    check(found == imported && shell.design.references.size() == imported, "every cache found after reopen: " + QString::number(found));

    // F4 (FIX-086): Save As copies this design's own caches. Another document
    // with the same reference id and cache name but a moved mesh is loaded
    // first and never wins. A cache that cannot be read stops the save before
    // anything is written and keeps the previous copy.
    {
        auto bytesOf = [](const QString &p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
        const QString ownCache = Cad::resolveCache(shell, shell.design.references.first());
        const QByteArray ownBytes = bytesOf(ownCache);
        const QString cacheName = QFileInfo(ownCache).fileName();
        const QString other = work.filePath("other.evfd"), otherCache = work.filePath("other.refs/" + cacheName);
        QDir(work.path()).mkpath("other.refs");
        auto moved = Cad::readCache(ownCache, &why);
        bool made = moved.has_value();
        if (moved)
            for (auto &v : moved->mesh.v)
                v.x += 1;
        made = made && QFile::copy(saved, other) && Cad::writeCache(otherCache, *moved, &why);
        made = made && shell.openDesign(other, &why, true) && Cad::referenceData(shell, shell.design.references.first());
        made = made && shell.openDesign(saved, &why, true) && Cad::referenceData(shell, shell.design.references.first());
        const QString copyPath = work.filePath("copy.evfd"), copied = work.filePath("copy.refs/" + cacheName);
        check(made && shell.saveDesign(copyPath, &why), "F4: Save As while another document's same-named cache is loaded: " + why);
        check(!ownBytes.isEmpty() && bytesOf(copied) == ownBytes && bytesOf(otherCache) != ownBytes,
              "F4: the copy holds this design's own cache, not the other document's");
        check(shell.openDesign(copyPath, &why, true) &&
                  QFileInfo(Cad::resolveCache(shell, shell.design.references.first())) == QFileInfo(copied) &&
                  Cad::referenceData(shell, shell.design.references.first()) &&
                  std::abs(Cad::referenceData(shell, shell.design.references.first())->mesh.v.value(0).x -
                           Cad::readCache(ownCache, &why)->mesh.v.value(0).x) < 1e-12,
              "F4: reopening the copy uses its own verified cache: " + why + " resolved " + Cad::resolveCache(shell, shell.design.references.first()));
#ifdef Q_OS_WIN
        const QByteArray copyDesign = bytesOf(copyPath);
        bool refused = false, keptCache = false, keptDesign = false;
        QString refusal;
        const bool openedOther = shell.openDesign(other, &why, true);
        log << "F4 open other: " << openedOther << " " << why << '\n';
        if (openedOther) {
            int fd = -1;
            _wsopen_s(&fd, reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(otherCache).utf16()), _O_RDONLY | _O_BINARY,
                      _SH_DENYRW, _S_IREAD);
            refused = fd >= 0 && !shell.saveDesign(copyPath, &refusal);
            if (fd >= 0)
                _close(fd);
            keptCache = bytesOf(copied) == ownBytes;
            keptDesign = bytesOf(copyPath) == copyDesign && QFileInfo(shell.designPath) == QFileInfo(other);
        }
        log << "F4 unreadable cache: " << refusal << '\n';
        check(refused && refusal.contains("cannot be read") && keptCache && keptDesign,
              "F4: an unreadable cache refuses Save As and keeps the destination's design and cache: " + refusal);
#endif
        check(shell.openDesign(saved, &why, true), "F4: back to the route design: " + why);
    }

    // A corrupt file changes nothing.
    const QString corrupt = work.filePath("corrupt.stl");
    {
        QFile c(corrupt);
        c.open(QIODevice::WriteOnly);
        c.write("solid broken\n facet normal 0 0 1\n  outer loop\n   vertex 0 0 nan_here\n");
    }
    const auto bytes = shell.design.serialize();
    const int index = shell.designUndo.index();
    auto bad = open(corrupt);
    check(bad && !bad->ready() && !bad->failure().isEmpty(), "corrupt file fails: " + (bad ? bad->failure() : QString()));
    auto okBad = bad ? bad->findChild<QPushButton *>("cadImportOk") : nullptr;
    check(okBad && !okBad->isEnabled(), "OK disabled after a failed read");
    if (bad) {
        check(bad->grab().save(out.filePath("import-failed.png")), "failed Import dialog capture at scale " + scale);
        bad->reject();
    }
    QTest::qWait(100);
    check(shell.design.serialize() == bytes && shell.designUndo.index() == index, "a failed import leaves the design unchanged");
    check(shell.historyRecords.size() == engineHistory, "no engine command from CAD import");

    // D-259 Task 8: a Patch shows its surface read-only in Properties.
    {
        auto after = shell.design;
        Fluid::Feature patch;
        patch.id = Authoring::newAuthorId();
        patch.name = "Route patch";
        patch.kind = Fluid::FeatureKind::Patch;
        patch.role = Fluid::Role::Wall;
        patch.dims = {{"surface", "cylinder"}, {"px", "0"}, {"py", "0"}, {"pz", "0"}, {"ax", "0"}, {"ay", "0"}, {"az", "1"}, {"radius", "5"}};
        for (double z : {0.0, 10.0}) {
            Fluid::PatchLoop loop;
            for (int i = 0; i < 48; ++i) {
                const double a = 2 * M_PI * (z == 0 ? i : 48 - i) / 48;
                loop.points << Fluid::Vec3Expr{QString::number(5 * std::cos(a), 'g', 17), QString::number(5 * std::sin(a), 'g', 17), QString::number(z)};
                loop.kinds << 1;
            }
            patch.loops << loop;
        }
        after.features << patch;
        const int undoAt = shell.designUndo.index();
        shell.applyDesignEdit(after, "Route patch");
        shell.designSelection = patch.id;
        shell.renderDesign();
        QTest::qWait(100);
        auto surface = shell.findChild<QLabel *>("designPatchSurface");
        check(surface && surface->isVisible() && surface->text().startsWith("cylinder") && surface->text().contains("radius 5")
                  && surface->text().endsWith("2 loops"), "Properties shows the Patch surface read-only: " + (surface ? surface->text() : QString("missing")));
        check(!shell.findChild<QLineEdit *>("designProperty_dim_radius") && !shell.findChild<QLineEdit *>("designProperty_dim_surface"),
              "the Patch surface parameters are not editable fields");
        capture("patch-properties");
        shell.designUndo.setIndex(undoAt);
        check(shell.design.serialize() == bytes, "Undo removes the route patch");
    }

    if (!qEnvironmentVariableIsSet(childVariable)) {
        QProcess child;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("QT_SCALE_FACTOR", "2");
        environment.insert(childVariable, "1");
        child.setProcessEnvironment(environment);
        child.setWorkingDirectory(QDir::currentPath());
        child.start(QCoreApplication::applicationFilePath(), {"--engine", engine.executablePath(), "--model", "fe/cube.fe", "--directory", ".", "--verify-cad-import", out.filePath("scale-2"), "-qwindowgeometry", "1600x960+-4000+-4000"});
        const bool done = child.waitForStarted(10000) && child.waitForFinished(300000);
        if (!done) {
            child.kill();
            child.waitForFinished(5000);
        }
        check(done && child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, "CAD import at QT_SCALE_FACTOR 2");
    }
    log << "RESULT " << (passed ? "PASS" : "FAIL") << '\n';
    return passed ? 0 : 1;
}

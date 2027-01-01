// SE-FIT E1: --verify-stl-export DIR. Real window off the desktop, real engine
// on fe/cube.fe (also dumped and reread as a retained mesh in a separate
// engine), fe/cat.fe, then (SE-FIT E2) the fixture halfcat.fe with its
// mirror view transform: reflect, view transform and all-view copies, live
// and retained. Drives the Results dock "Export STL" tab
// programmatically (button click(), combo activated, check boxes); no global
// input. Writes the STLs, their sidecars and expected.json (engine-published
// values) for the independent reader planning/gui/validation/se-fit-export/stl_reader.py.
#include "stlexportpanel.h"
#include "../shell.h"
#include "../engine.h"
#include "../verifysettle.h"
#include "../viewport.h"
#include "../theme.h"
#include "../fluid/browseroverlay.h"
#include <QScrollBar>
#include <QToolButton>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QSpinBox>
#include <QLocale>
#include <QPushButton>
#include <QSaveFile>
#include <QScreen>
#include <QScrollArea>
#include <QStatusBar>
#include <QApplication>
#include <QSet>
#include <QTabWidget>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifyStlExport(Shell &shell, Engine &, const QString &directory)
{
    QDir().mkpath(directory);
    QDir out(QFileInfo(directory).absoluteFilePath());
    QFile file(out.filePath("checks.txt"));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&file);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << Qt::endl;
        passed &= ok;
        return ok;
    };
    auto note = [&](const QString &text) { log << "  " << text << Qt::endl; };
    auto waitFor = [&](auto pred, int limit = 30000) {
        QElapsedTimer t; t.start();
        while (!pred() && t.elapsed() < limit) QTest::qWait(20);
        return bool(pred());
    };
    auto idle = [&] {
        return waitFor([&] { Engine *e = shell.engine; return e && (e->failed || (e->ready && !e->busy())); }, 60000) &&
               shell.engine && !shell.engine->failed;
    };
    // After a model-changing command: idle, the revision moved past `before`, and it stayed
    // unchanged for 400 ms (a command can publish more than one revision).
    auto settled = [&](quint64 before) {
        if (!idle() || !waitFor([&] { return shell.engine->stateRevision != before; }, 30000)) return false;
        quint64 seen = shell.engine->stateRevision; QElapsedTimer quiet; quiet.start();
        while (quiet.elapsed() < 400) {
            QTest::qWait(20);
            if (!idle()) return false;
            if (shell.engine->stateRevision != seen) { seen = shell.engine->stateRevision; quiet.restart(); }
        }
        return true;
    };
    auto bytes = [&](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
    auto rel = [](double a, double b) { return std::abs(a - b) / std::max(std::abs(b), 1e-300); };
    auto num = [](const QJsonValue &v) { return v.isString() ? v.toString().toDouble() : v.toDouble(); };
    auto bodyVolume = [&](const QString &ordinal) {
        for (const auto &b : shell.engine->stateValues.value("bodies").toArray())
            if (b.toObject().value("ordinal").toString() == ordinal) return num(b.toObject().value("volume"));
        return std::nan("");
    };
    auto facetsPublished = [&] { return qint64(num(shell.engine->stateValues.value("counts").toObject().value("facets"))); };

    check(idle(), "real engine ready on cube.fe");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0,
          "real window exposed off the desktop");
    check(shell.viewport && shell.viewport->isValid(), "real OpenGL context");

    auto *c = StlExportController::of(&shell);
    QString chosen;                       // what the save dialog hook returns
    c->choosePath = [&](const QString &suggested) { note("dialog suggested " + QDir::toNativeSeparators(suggested)); return chosen; };

    // Open the tab the way a user does: Results dock, Export STL tab.
    check(shell.showDesignPanel("Results"), "Results dock shown");
    QTest::qWait(100);
    auto tabs = [&] { return shell.designResultsDock ? shell.designResultsDock->findChild<QTabWidget *>("fluidResultsTabs") : nullptr; };
    auto openTab = [&] {
        QTabWidget *t = tabs();
        if (!t) return false;
        for (int i = 0; i < t->count(); ++i)
            if (t->tabText(i) == "Export STL") { t->setCurrentIndex(i); QTest::qWait(30); return true; }
        return false;
    };
    check(openTab(), "Export STL tab present in the Results dock");
    auto w = [&](const char *name) { return shell.designResultsDock ? shell.designResultsDock->findChild<QWidget *>(name) : nullptr; };
    auto label = [&](const char *name) { auto *l = qobject_cast<QLabel *>(w(name)); return l ? l->text() : QString("<missing %1>").arg(name); };
    auto button = [&](const char *name) { return qobject_cast<QPushButton *>(w(name)); };
    auto activate = [&](const char *name, auto match) {
        auto *box = qobject_cast<QComboBox *>(w(name));
        if (!box) return false;
        for (int i = 0; i < box->count(); ++i)
            if (match(box, i)) { box->setCurrentIndex(i); emit box->activated(i); QTest::qWait(10); return true; }
        return false;
    };
    auto selectText = [&](const QString &text) { return activate("stlExport_selection", [&](QComboBox *b, int i) { return b->itemText(i) == text; }); };
    auto precision = [&](int digits) { return activate("stlExport_precision", [&](QComboBox *b, int i) { return b->itemData(i).toInt() == digits; }); };
    auto ready = [&] { return waitFor([&] { return c->phase() != StlExportController::Phase::Reading; }, 60000) &&
                              c->phase() == StlExportController::Phase::Ready; };
    auto clickRead = [&] { auto *b = button("stlExport_read"); if (!b || !b->isEnabled()) return false; b->click(); return ready(); };
    auto save = [&](const QString &name) {
        chosen = out.filePath(name);
        QFile::remove(chosen); QFile::remove(chosen + ".json");
        auto *b = button("stlExport_save");
        if (!b || !b->isEnabled()) { note("save unavailable: " + c->saveBlocked()); return false; }
        b->click();
        note(label("stlExport_status"));
        return QFileInfo::exists(chosen) && QFileInfo::exists(chosen + ".json");
    };
    auto facetLines = [&](const QString &name) { return bytes(out.filePath(name)).count("facet normal"); };
    auto shot = [&](const QString &name) {
        QTest::qWait(50);
        // The whole tab page (the dock itself may be short in a 1280 x 800
        // route window) plus the window client area for context.
        if (auto *page = w("stlExportPage")) page->grab().save(out.filePath(name));
        shell.grab().save(out.filePath("window-" + name));
    };

    QJsonObject expected;
    // ---- 1. cube.fe: auto read on first view, body 1 closed ----
    check(ready(), "first view reads the current revision: " + c->status());
    const auto &s = c->source();
    check(s.facets.size() == facetsPublished() && s.facets.size() == 24, QString("cube.fe facets read %1 = published %2").arg(s.facets.size()).arg(facetsPublished()));
    check(s.generation == shell.engine->stateGeneration && s.revision == shell.engine->stateRevision,
          "read identity equals the published generation and revision");
    check(s.bodies == QStringList{"1"}, "bodies found: " + s.bodies.join(","));
    // FIX-480: a read takes several pages; none of them may refresh the whole window.
    check(Verify::settled(shell, *shell.engine) && clickRead() && c->pagesRead() >= 2 && c->refreshesWhileReading() == 0,
          QString("a read of %1 pages refreshes the window %2 times").arg(c->pagesRead()).arg(c->refreshesWhileReading()));
    note(QString("read took %1 ms").arg(c->readMilliseconds()));
    check(c->options().selection == StlExport::Selection::Body && c->options().body == "1", "a new model defaults to its first body");
    check(selectText("Body 1") && c->options().selection == StlExport::Selection::Body && c->options().body == "1", "Body 1 selected");
    const auto &d = c->plan().d;
    const double engineVolume = bodyVolume("1");
    note(QString("body 1 signed volume %1 engine %2").arg(d.signedVolume, 0, 'g', 17).arg(engineVolume, 0, 'g', 17));
    check(d.triangles == 24 && d.closed() && d.reversed == 0 && d.inconsistentEdges == 0, "body 1: 24 triangles, closed, consistent");
    check(rel(d.signedVolume, engineVolume) <= 1e-12, "body 1 signed volume matches engine-published volume (1e-12 rel)");
    check(std::abs(d.lo[0]) + std::abs(d.lo[1]) + std::abs(d.lo[2]) <= 1e-12 &&
          std::abs(d.hi[0] - 1) + std::abs(d.hi[1] - 1) + std::abs(d.hi[2] - 1) <= 1e-12, "body 1 bounds [0,1]^3");
    check(label("stlExport_triangles") == "24" && label("stlExport_boundaries").startsWith("None"), "preview labels: " + label("stlExport_triangles") + " / " + label("stlExport_boundaries"));
    check(!c->plan().needsAcknowledgement() && !w("stlExport_ack")->isVisible(), "closed body needs no open-film acknowledgement");
    expected["cube_body1"] = QJsonObject{{"file", "cube-body1-ascii17.stl"}, {"triangles", 24}, {"volume", engineVolume},
                                         {"boundary_edges", 0}, {"lo", QJsonArray{0, 0, 0}}, {"hi", QJsonArray{1, 1, 1}},
                                         {"engine_revision", QString::number(s.revision)}};
    check(precision(17) && c->options().digits == 17 && !c->options().binary, "precision ASCII 17 digits");
    check(save("cube-body1-ascii17.stl") && facetLines("cube-body1-ascii17.stl") == 24, "saved body 1 ASCII-17 with sidecar, 24 facets");
    shot("screen12-cube-body1.png");
    check(precision(0) && c->options().binary, "precision binary float32");
    check(save("cube-body1-binary.stl") && QFileInfo(out.filePath("cube-body1-binary.stl")).size() == 84 + 50 * 24, "saved body 1 binary, 84+50x24 bytes");
    expected["cube_body1_binary"] = QJsonObject{{"file", "cube-body1-binary.stl"}, {"triangles", 24}, {"volume", engineVolume}, {"boundary_edges", 0}};

    // ---- 2. scale 10 mm, all facets ASCII-17 (comparable with CLI fe/stl.cmd) ----
    auto *scale = qobject_cast<QDoubleSpinBox *>(w("stlExport_scale"));
    check(scale && (scale->setValue(10), true) && std::abs(c->options().scale - 10) < 1e-15, "scale 10");
    check(activate("stlExport_unit", [](QComboBox *b, int i) { return b->itemText(i) == "mm"; }) && c->options().unit == "mm", "unit mm");
    check(selectText("All facets") && precision(17), "All facets, ASCII 17");
    check(c->plan().d.triangles == 24 && std::abs(c->plan().d.hi[2] - 10) < 1e-12 && rel(c->plan().d.signedVolume, 1000 * engineVolume) <= 1e-12,
          "scaled plan: bounds to 10 mm, volume x1000");
    check(save("cube-all-10mm.stl"), "saved all facets at 10 mm");
    const QJsonObject side = QJsonDocument::fromJson(bytes(out.filePath("cube-all-10mm.stl.json"))).object();
    check(side.value("scale").toDouble() == 10 && side.value("unit").toString() == "mm" && side.value("significant_digits").toInt() == 17 &&
          side.value("selection").toObject().value("kind").toString() == "all_facets" &&
          side.value("source").toObject().value("revision").toString() == QString::number(c->source().revision),
          "sidecar records scale 10, unit mm, 17 digits, selection and source revision");
    expected["cube_all_10mm"] = QJsonObject{{"file", "cube-all-10mm.stl"}, {"triangles", 24}, {"volume", 1000 * engineVolume}, {"scale", 10},
                                            {"boundary_edges", 0}, {"lo", QJsonArray{0, 0, 0}}, {"hi", QJsonArray{10, 10, 10}}};
    // Back to model length for the rest.
    scale->setValue(1);
    activate("stlExport_unit", [](QComboBox *b, int i) { return b->itemText(i) == "model length"; });
    check(selectText("All facets") && save("cube-all-ascii17.stl"), "saved all facets ASCII-17 model length (CLI comparison)");
    expected["cube_all"] = QJsonObject{{"file", "cube-all-ascii17.stl"}, {"triangles", 24}, {"volume", engineVolume}, {"boundary_edges", 0}};

    // ---- 3. save dialog cancelled, failing writer keeps the destination ----
    const QString keep = out.filePath("cube-all-ascii17.stl");
    const QByteArray before = bytes(keep), beforeSide = bytes(keep + ".json");
    chosen = QString();
    button("stlExport_save")->click();
    check(c->status().contains("cancelled") && bytes(keep) == before, "dialog cancel writes nothing: " + c->status());
    c->writer = [](QSaveFile &, const QByteArray &) -> qint64 { return -1; };
    chosen = keep;
    button("stlExport_save")->click();
    check(c->status().startsWith("Not saved") && bytes(keep) == before && bytes(keep + ".json") == beforeSide,
          "failing writer keeps the destination byte-identical: " + c->status());
    c->writer = {};

    // ---- 4. cancel during a read frees the slot; a second read works ----
    check(c->read() && c->phase() == StlExportController::Phase::Reading, "read started");
    button("stlExport_cancel")->click();
    check(c->phase() == StlExportController::Phase::Empty && !shell.exportQueryInFlight, "cancel during read frees the query slot: " + c->status());
    check(idle() && clickRead() && c->source().facets.size() == 24, "second read after cancel completes");

    // ---- 5. refine: stale, refused save keeps the destination, reread 96 ----
    selectText("Body 1");
    check(shell.dispatch("r", "Console") && idle() && waitFor([&] { return facetsPublished() == 96; }), "r refines to 96 facets");
    QTest::qWait(50);
    check(!c->staleReason().isEmpty() && !button("stlExport_save")->isEnabled(), "after r the preview is stale and Save is disabled: " + c->staleReason());
    check(label("stlExport_status") == c->staleReason(), "status shows the stale reason");
    check(shell.viewport->showingExportPreview() && shell.viewport->exportPreviewChipText().contains("Source changed: read again"),
          "stale preview chip: " + QString(shell.viewport->exportPreviewChipText()).replace('\n', " | "));
    {
        const QString dest = out.filePath("cube-body1-ascii17.stl");
        const QByteArray was = bytes(dest);
        QString why;
        check(!c->saveTo(dest, &why) && bytes(dest) == was, "stale save refused, destination unchanged: " + why);
    }
    check(clickRead() && c->source().facets.size() == 96 && c->plan().d.triangles == 96 && rel(c->plan().d.signedVolume, bodyVolume("1")) <= 1e-12,
          "reread after r: 96 triangles, volume matches engine");

    // ---- 5b. retained mesh: dump the refined cube, read it in a separate engine ----
    {
        const QString dmp = out.filePath("cube-r.dmp");
        QFile::remove(dmp);
        check(shell.dispatch("dump \"" + QDir::fromNativeSeparators(dmp) + "\"", "Console") && idle() &&
              waitFor([&] { return QFileInfo(dmp).size() > 0; }, 10000), "dumped the refined cube to cube-r.dmp");
        // FIX-457: History's own dump of the state follows, and can advance the revision.
        check(Verify::settled(shell, *shell.engine), "the engine settles before the live revision is read");
        Engine *const liveEngine = shell.engine;
        const quint64 liveGeneration = liveEngine->stateGeneration, liveRevision = liveEngine->stateRevision;
        const QString liveModel = shell.loadedModelPath;
        const double liveVolume = bodyVolume("1");
        auto liveUntouched = [&] {
            return shell.engine == liveEngine && liveEngine->stateGeneration == liveGeneration &&
                   liveEngine->stateRevision == liveRevision && shell.loadedModelPath == liveModel && facetsPublished() == 96;
        };
        auto sha = [&](const QString &path) { return QCryptographicHash::hash(bytes(path), QCryptographicHash::Sha256); };
        auto source = [&](const QString &kind) {
            return activate("stlExport_source", [&](QComboBox *b, int i) { return b->itemData(i).toString() == kind; });
        };
        QString mesh;
        c->chooseMesh = [&] { return mesh; };
        mesh.clear();
        bool ok = source("retained") && c->status().contains("No saved mesh chosen") && c->source().kind == "current";
        check(ok, "Saved mesh... cancelled keeps the current source: " + c->status());
        mesh = dmp;
        ok = source("retained") && ready();
        check(ok, "Saved mesh... reads cube-r.dmp: " + c->status());
        const auto &rs = c->source();
        check(rs.kind == "retained" && rs.label == "cube-r.dmp" && rs.sha256 == sha(dmp) && !rs.sha256.isEmpty(),
              "retained source: label cube-r.dmp, identity = file SHA-256");
        check(rs.facets.size() == 96 && rs.bodies == QStringList{"1"}, QString("retained facets %1, bodies %2").arg(rs.facets.size()).arg(rs.bodies.join(",")));
        check(liveUntouched(), "live engine, generation, revision and model unchanged by the retained read");
        check(waitFor([&] { return c->readerEngines() == 0; }, 10000), "the separate reader engine shut down after the read");
        auto *srcBox = qobject_cast<QComboBox *>(w("stlExport_source"));
        check(srcBox && srcBox->currentText() == "Saved · cube-r.dmp", "Source shows " + (srcBox ? srcBox->currentText() : QString("<missing>")));
        check(selectText("Body 1") && c->options().selection == StlExport::Selection::Body, "retained Body 1 selected");
        const auto &rd = c->plan().d;
        note(QString("retained body 1 signed volume %1 live engine %2").arg(rd.signedVolume, 0, 'g', 17).arg(liveVolume, 0, 'g', 17));
        check(rd.triangles == 96 && rd.closed() && rd.inconsistentEdges == 0 && rel(rd.signedVolume, liveVolume) <= 1e-12,
              "retained body 1: 96 triangles, closed, volume = live published volume (1e-12 rel)");
        check(std::abs(rd.lo[0]) + std::abs(rd.lo[1]) + std::abs(rd.lo[2]) <= 1e-12 &&
              std::abs(rd.hi[0] - 1) + std::abs(rd.hi[1] - 1) + std::abs(rd.hi[2] - 1) <= 1e-12, "retained bounds [0,1]^3");
        check(c->suggestedPath().startsWith(QDir::fromNativeSeparators(out.absolutePath())) || c->suggestedPath().startsWith(out.absolutePath()),
              "suggested path beside the saved mesh: " + QDir::toNativeSeparators(c->suggestedPath()));
        precision(17);
        check(save("cube-r-retained-body1.stl") && facetLines("cube-r-retained-body1.stl") == 96, "saved retained body 1 ASCII-17");
        const QJsonObject rside = QJsonDocument::fromJson(bytes(out.filePath("cube-r-retained-body1.stl.json"))).object().value("source").toObject();
        check(rside.value("kind").toString() == "retained" && rside.value("sha256").toString() == QString::fromLatin1(sha(dmp).toHex()),
              "sidecar records the retained kind and file SHA-256");
        expected["cube_r_retained_body1"] = QJsonObject{{"file", "cube-r-retained-body1.stl"}, {"triangles", 96}, {"volume", liveVolume},
                                                        {"boundary_edges", 0}, {"lo", QJsonArray{0, 0, 0}}, {"hi", QJsonArray{1, 1, 1}}};
        shot("screen12-retained.png");
        // Modify the saved mesh: stale, Save disabled, a direct save is refused.
        const QByteArray original = bytes(dmp);
        { QFile f(dmp); if (f.open(QIODevice::Append)) f.write("\n// modified after the read\n"); }
        QTest::qWait(50);
        emit c->changed();
        QTest::qWait(20);
        check(c->staleReason().contains("changed") && !button("stlExport_save")->isEnabled() && label("stlExport_status") == c->staleReason(),
              "modified saved mesh: stale, Save disabled: " + c->staleReason());
        {
            const QString dest = out.filePath("cube-r-retained-body1.stl");
            const QByteArray was = bytes(dest);
            QString why;
            const bool refused = !c->saveTo(dest, &why) && bytes(dest) == was;
            check(refused, "save of a modified saved mesh refused, destination unchanged: " + why);
        }
        // Identity is the content: restoring the bytes makes it current again.
        { QFile f(dmp); if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(original); }
        QTest::qWait(50);
        check(c->saveBlocked().isEmpty(), "restored bytes: the retained identity matches again: " + c->saveBlocked());
        QFile::remove(dmp);
        check(!c->staleReason().isEmpty() && !c->saveBlocked().isEmpty(), "removed saved mesh: stale: " + c->staleReason());
        { QFile f(dmp); if (f.open(QIODevice::WriteOnly)) f.write(original); }
        // A malformed saved mesh fails cleanly and leaves the live engine alone.
        const QString bad = out.filePath("malformed.fe");
        { QFile f(bad); if (f.open(QIODevice::WriteOnly)) f.write("vertices\n1 0 0 0\nedges\n1 1 7\nfaces\n1 1 2 3\n"); }
        mesh = bad;
        ok = source("retained") && waitFor([&] { return c->phase() != StlExportController::Phase::Reading; }, 150000) &&
             c->phase() == StlExportController::Phase::Failed;
        check(ok, "malformed saved mesh fails: " + c->status());
        check(liveUntouched() && waitFor([&] { return c->readerEngines() == 0; }, 10000),
              "malformed read leaves the live engine unchanged and its reader shut down");
        check(!button("stlExport_save")->isEnabled(), "nothing to save after a failed read");
        // Back to the live source.
        ok = source("current") && ready() && c->source().kind == "current" && c->source().facets.size() == 96 &&
             c->source().revision == liveRevision;
        check(ok, "Current revision source reads the live model again: " + c->status());
    }

    // ---- 6. reverse one facet: body export still outward, all-facets inconsistent ----
    const quint64 beforeReverse = shell.engine->stateRevision;
    check(shell.dispatch("reverse_orientation facet[1]", "Console") && settled(beforeReverse), "reverse_orientation facet[1]");
    QTest::qWait(50);
    check(!c->staleReason().isEmpty(), "reverse makes the preview stale");
    check(clickRead(), "reread after reverse");
    selectText("Body 1");
    const auto &rb = c->plan().d;
    note(QString("body 1 after reverse: reversed %1 inconsistent %2 volume %3 engine %4").arg(rb.reversed).arg(rb.inconsistentEdges)
             .arg(rb.signedVolume, 0, 'g', 17).arg(bodyVolume("1"), 0, 'g', 17));
    check(rb.reversed == 1 && rb.inconsistentEdges == 0 && rb.closed() && rel(rb.signedVolume, bodyVolume("1")) <= 1e-12,
          "body 1 after reverse: one facet reversed, closed, volume still +engine");
    check(label("stlExport_winding").contains("1 facets reversed"), "winding label: " + label("stlExport_winding"));
    precision(17);
    check(save("cube-r-reversed-body1.stl"), "saved reversed-facet body 1");
    expected["cube_r_reversed_body1"] = QJsonObject{{"file", "cube-r-reversed-body1.stl"}, {"triangles", 96}, {"volume", bodyVolume("1")}, {"boundary_edges", 0}};
    selectText("All facets");
    note("all facets after reverse: " + label("stlExport_winding"));
    check(c->plan().d.inconsistentEdges == 3 && label("stlExport_winding").contains("3 inconsistent edges"), "all facets show the 3 inconsistent edges");
    check(save("cube-r-reversed-all.stl"), "saved reversed all facets");
    expected["cube_r_reversed_all"] = QJsonObject{{"file", "cube-r-reversed-all.stl"}, {"triangles", 96}, {"inconsistent_edges", 3}, {"boundary_edges", 0}};

    // ---- 7. g 1: stale ----
    const quint64 beforeStep = shell.engine->stateRevision;
    check(shell.dispatch("g 1", "Console") && settled(beforeStep), "g 1");
    QTest::qWait(50);
    check(!c->staleReason().isEmpty() && !button("stlExport_save")->isEnabled(), "after g 1 the preview is stale: " + c->staleReason());

    // ---- 8. cat.fe: open film, two loops on boundaries, acknowledgement ----
    const QString cat = QDir(shell.engine->workingDirectory()).filePath("fe/cat.fe");
    check(shell.openModel(cat) && idle() && waitFor([&] { return shell.engine->haveState && shell.loadedModelPath.endsWith("cat.fe"); }),
          "opened fe/cat.fe");
    QTest::qWait(100);
    check(!c->staleReason().isEmpty() || c->phase() != StlExportController::Phase::Ready, "cube preview is stale after opening cat.fe");
    shell.showDesignPanel("Results");
    openTab();
    check(clickRead() && c->source().label == "cat.fe" && c->source().facets.size() == facetsPublished(), "cat.fe read: " + c->status());
    check(c->source().bodies.isEmpty() && c->options().selection == StlExport::Selection::FreeFacets, "no bodies: Free facets selected");
    const auto &cd = c->plan().d;
    note(QString("cat: triangles %1 boundary edges %2 loops %3 walls %4").arg(cd.triangles).arg(cd.boundaryEdges).arg(cd.openLoops).arg(cd.wallEdges));
    check(cd.triangles == facetsPublished() && cd.openLoops == 2 && cd.wallEdges == cd.boundaryEdges && cd.wallEdges > 0,
          "cat.fe: 2 open loops, every boundary edge on a boundary wire");
    check(c->plan().needsAcknowledgement() && w("stlExport_warning")->isVisible() && !button("stlExport_save")->isEnabled(),
          "open film: warning shown, Save disabled until acknowledged: " + button("stlExport_save")->toolTip());
    shot("screen12-cat-open.png");
    auto *ack = qobject_cast<QCheckBox *>(w("stlExport_ack"));
    check(ack && ack->isVisible() && (ack->setChecked(true), c->acknowledged()) && button("stlExport_save")->isEnabled(), "acknowledgement enables Save");
    precision(17);
    check(save("cat-free.stl") && facetLines("cat-free.stl") == cd.triangles, "saved cat.fe open film");
    expected["cat_free"] = QJsonObject{{"file", "cat-free.stl"}, {"triangles", cd.triangles}, {"boundary_edges", cd.boundaryEdges},
                                       {"open_loops", 2}};
    shot("screen12-cat-saved.png");

    // ---- 9. SE-FIT E2: halfcat.fe, transformed copies (D-EXP-4) ----
    // The x >= 0 half of the catenoid; its view transform 1 is the mirror
    // x -> -x. Reflect X, View transform 1 and All view transforms must each
    // write the whole catenoid (2 open loops, seam welded, no doubled faces),
    // and none of it may change the engine model or its display transforms.
    const QString halfcat = QDir(shell.engine->workingDirectory()).filePath("planning/gui/validation/se-fit-export/fixtures/halfcat.fe");
    check(shell.openModel(halfcat) && idle() && waitFor([&] { return shell.engine->haveState && shell.loadedModelPath.endsWith("halfcat.fe"); }),
          "opened fixtures/halfcat.fe");
    {
        quint64 before = shell.engine->stateRevision;
        check(shell.dispatch("r", "Console") && settled(before), "halfcat r");
        before = shell.engine->stateRevision;
        check(shell.dispatch("r", "Console") && settled(before), "halfcat r again");
        // Evolve toward the catenoid so the Screen 12 preview reads as one.
        // The cut stays on constraint 1 (x = 0) and the counts do not change.
        before = shell.engine->stateRevision;
        check(shell.dispatch("g 20", "Console") && settled(before), "halfcat g 20");
    }
    shell.showDesignPanel("Results");
    openTab();
    check(clickRead() && c->source().label == "halfcat.fe" && c->source().facets.size() == facetsPublished(),
          QString("halfcat.fe read: fundamental region only, %1 facets = published %2").arg(c->source().facets.size()).arg(facetsPublished()));
    const auto displayObject = [&] { return shell.engine->stateValues.value("display").toObject(); };
    const QJsonArray engineMatrices = displayObject().value("view_transform_matrices").toArray();
    {
        const auto &hs = c->source();
        const QJsonArray m1 = engineMatrices.at(1).toArray();
        bool same = hs.transforms.size() == engineMatrices.size() && m1.size() == 16;
        for (int i = 0; same && i < 16; ++i) same = hs.transforms.value(1)[i] == num(m1.at(i));
        const bool mirror = m1.size() == 16 && num(m1.at(0)) == -1 && num(m1.at(5)) == 1 && num(m1.at(10)) == 1 && num(m1.at(15)) == 1;
        note(QString("engine display.view_transform_matrix_count %1, matrices %2, truncated %3")
                 .arg(num(displayObject().value("view_transform_matrix_count"))).arg(engineMatrices.size())
                 .arg(displayObject().value("view_transform_matrices_truncated").toBool()));
        check(num(displayObject().value("view_transform_matrix_count")) == 2 && engineMatrices.size() == 2 && mirror &&
                  !displayObject().value("view_transform_matrices_truncated").toBool(),
              "engine publishes 2 view transforms; transform 1 is the mirror x -> -x");
        check(same && hs.transformCount == 2 && !hs.transformsTruncated && StlExport::sameMatrix(hs.transforms.value(0), StlExport::identity()),
              "export source holds the engine matrices exactly (0 = identity)");
    }
    const quint64 halfRevision = shell.engine->stateRevision, halfGeneration = shell.engine->stateGeneration;
    const StlExport::Diagnostics half = c->plan().d;
    int seamVertices = 0;
    QSet<QString> seamSet;
    for (auto it = c->source().vertices.cbegin(); it != c->source().vertices.cend(); ++it)
        if (std::abs(it.value()[0]) < 1e-12) { ++seamVertices; seamSet.insert(it.key()); }
    // Seam edges: facet edges with both ends on x = 0 (no facet lies in the plane).
    QSet<QString> seamEdgeSet;
    for (const auto &f : c->source().facets)
        for (int i = 0; i < f.vertices.size(); ++i) {
            const QString a = f.vertices[i], b = f.vertices[(i + 1) % f.vertices.size()];
            if (seamSet.contains(a) && seamSet.contains(b)) seamEdgeSet.insert(a < b ? a + '-' + b : b + '-' + a);
        }
    const int seamEdges = int(seamEdgeSet.size());
    note(QString("half: triangles %1 boundary edges %2 loops %3 walls %4 seam vertices %5")
             .arg(half.triangles).arg(half.boundaryEdges).arg(half.openLoops).arg(half.wallEdges).arg(seamVertices) + QString(" seam edges %1").arg(seamEdges));
    check(c->options().operation == StlExport::Operation::None && half.copies == 1 && half.openLoops == 1 && seamVertices > 4 &&
              half.wallEdges == half.boundaryEdges && label("stlExport_reflectedNormals") == "No copies",
          "operation None: the half film, 1 open loop (rings and seam), all boundary edges on walls");
    {
        auto *op = qobject_cast<QComboBox *>(w("stlExport_operation"));
        QStringList items;
        for (int i = 0; op && i < op->count(); ++i) items << op->itemText(i);
        check(items == QStringList{"None", "Reflect across X = 0", "Reflect across Y = 0", "Reflect across Z = 0", "View transform 1", "All view transforms (2)"},
              "operations offered: " + items.join(" | "));
        auto *copiesBox = qobject_cast<QSpinBox *>(w("stlExport_copies"));
        auto *seamBox = qobject_cast<QComboBox *>(w("stlExport_seam"));
        check(copiesBox && !copiesBox->isEnabled() && seamBox && !seamBox->isEnabled(), "Copies and Seam disabled for None");
    }
    auto operation = [&](const QString &text) { return activate("stlExport_operation", [&](QComboBox *b, int i) { return b->itemText(i) == text; }); };
    auto ackOpen = [&] { auto *a = qobject_cast<QCheckBox *>(w("stlExport_ack")); if (a) a->setChecked(true); return c->acknowledged(); };
    const int n = half.triangles;
    auto wholeCatenoid = [&](const StlExport::Diagnostics &d) {
        return d.copies == 2 && d.reflectedCopies == 1 && d.trianglesPerCopy == n && d.trianglesBeforeSeam == 2 * n &&
               d.seamFacesRemoved == 0 && d.triangles == 2 * n && d.openLoops == 2 && d.nonManifoldEdges == 0 &&
               d.inconsistentEdges == 0 && d.weldedVertices == seamVertices && d.wallEdges == d.boundaryEdges &&
               d.boundaryEdges == 2 * (half.boundaryEdges - seamEdges) &&
               std::abs(d.lo[0] + d.hi[0]) <= 1e-12 * std::max(1.0, d.hi[0]);
    };
    auto describe = [&](const StlExport::Diagnostics &d) {
        return QString("copies %1 reflected %2 per copy %3 before seam %4 removed %5 triangles %6 loops %7 boundary %8 welded %9 nonmanifold %10 x [%11, %12]")
            .arg(d.copies).arg(d.reflectedCopies).arg(d.trianglesPerCopy).arg(d.trianglesBeforeSeam).arg(d.seamFacesRemoved)
            .arg(d.triangles).arg(d.openLoops).arg(d.boundaryEdges).arg(d.weldedVertices).arg(d.nonManifoldEdges).arg(d.lo[0]).arg(d.hi[0]);
    };
    check(ackOpen(), "half film acknowledged");
    check(operation("Reflect across X = 0") && c->options().operation == StlExport::Operation::ReflectX && !c->acknowledged(),
          "Reflect across X = 0 chosen; the open-film acknowledgement resets");
    const auto reflectX = c->plan();
    note("reflect X: " + describe(reflectX.d));
    check(wholeCatenoid(reflectX.d), "reflect X: whole catenoid, 2 open loops, seam vertices welded, mirror copy reversed");
    {
        const QString tri = label("stlExport_triangles");
        const bool shown = tri.startsWith(QLocale(QLocale::English, QLocale::UnitedStates).toString(n) + " × 2 = ");
        check(shown && label("stlExport_reflectedNormals").startsWith("Reversed for winding"),
              "preview: " + tri + " / " + label("stlExport_reflectedNormals"));
        auto *copiesBox = qobject_cast<QSpinBox *>(w("stlExport_copies"));
        auto *seamBox = qobject_cast<QComboBox *>(w("stlExport_seam"));
        check(copiesBox && copiesBox->isEnabled() && seamBox && seamBox->isEnabled() && seamBox->currentText() == "Merge coincident edges",
              "Copies and Seam enabled; seam defaults to Merge coincident edges");
    }
    check(c->suggestedPath().endsWith("halfcat-free-reflectx.stl"), "suggested file name " + QFileInfo(c->suggestedPath()).fileName());
    shot("screen12-halfcat-reflect.png");
    // D-EXP-5: while the Export STL tab is visible the viewport draws the
    // export plan itself (original, reflected copy, merged seam, open loops).
    {
        Viewport *vp = shell.viewport;
        QTest::qWait(50);
        const auto &p = c->plan();
        const Fluid::DesignScene &scene = vp->exportPreviewScene();
        int original = 0, mirrored = 0;
        for (const auto &t : scene.triangles) ++(t.face == 0 ? original : mirrored);
        note(QString("preview scene: triangles %1 (copy 0 %2, copy 1 %3) seam lines %4 boundary lines %5 x [%6, %7]")
                 .arg(scene.triangles.size()).arg(original).arg(mirrored).arg(scene.pinnedLines.size())
                 .arg(scene.windowLines.size()).arg(scene.low[0]).arg(scene.high[0]));
        check(vp->showingExportPreview() && scene.triangles.size() == p.triangles.size() && original == n && mirrored == n,
              "viewport shows the export preview: plan triangles, n original + n reflected");
        check(scene.pinnedLines.size() == seamEdges && p.seamSegments.size() == seamEdges,
              QString("merged seam drawn: %1 seam lines = %2 seam edges").arg(scene.pinnedLines.size()).arg(seamEdges));
        check(scene.windowLines.size() == p.d.boundaryEdges && std::abs(scene.low[0] + scene.high[0]) <= 1e-6 * std::max(1.0, double(scene.high[0])),
              "open boundary drawn for every boundary edge; the preview spans both halves");
        const QString chip = vp->exportPreviewChipText();
        check(chip.startsWith("STL preview / halfcat.fe") &&
                  chip.contains(QLocale(QLocale::English).toString(qlonglong(2 * n)) + " triangles") && !chip.contains("Source changed"),
              "chip: " + QString(chip).replace('\n', " | "));
        // Framing: saturated (surface or line) pixels of the preview frame must
        // not touch the viewport border, so the camera shows the whole export.
        const QImage framed = vp->grabFramebuffer().convertToFormat(QImage::Format_RGB32);
        const auto saturated = [](QRgb q) { return std::max({qRed(q), qGreen(q), qBlue(q)}) - std::min({qRed(q), qGreen(q), qBlue(q)}) > 40; };
        QRect box; int surface = 0;
        for (int y = 0; y < framed.height(); ++y) {
            const QRgb *row = reinterpret_cast<const QRgb *>(framed.constScanLine(y));
            for (int x = 0; x < framed.width(); ++x)
                if (saturated(row[x])) { ++surface; box |= QRect(x, y, 1, 1); }
        }
        note(QString("preview frame %1x%2: %3 saturated pixels in [%4,%5]-[%6,%7]").arg(framed.width()).arg(framed.height())
                 .arg(surface).arg(box.left()).arg(box.top()).arg(box.right()).arg(box.bottom()));
        check(surface > 1000 && box.left() > 2 && box.top() > 2 && box.right() < framed.width() - 3 && box.bottom() < framed.height() - 3,
              "the camera frames the whole preview (no surface pixel on the viewport border)");
        framed.save(out.filePath("viewport-halfcat-preview.png"));
        QTabWidget *t = tabs();
        int report = -1;
        for (int i = 0; t && i < t->count(); ++i)
            if (t->tabText(i) == "Report") report = i;
        if (t && report >= 0) t->setCurrentIndex(report);
        QTest::qWait(100);
        check(report >= 0 && !vp->showingExportPreview() && vp->exportPreviewChipText().isEmpty(),
              "Report tab: the preview is cleared and the live surface returns");
        const QImage liveFrame = vp->grabFramebuffer().convertToFormat(QImage::Format_RGB32);
        liveFrame.save(out.filePath("viewport-halfcat-live.png"));
        check(liveFrame.size() == framed.size() && liveFrame != framed, "live frame differs from the preview frame");
        check(openTab() && (QTest::qWait(50), vp->showingExportPreview()) && vp->exportPreviewScene().triangles.size() == p.triangles.size(),
              "Export STL tab again: the preview returns");
    }
    precision(17);
    check(ackOpen() && save("halfcat-reflectx.stl") && facetLines("halfcat-reflectx.stl") == 2 * n, "saved halfcat reflect X");
    auto transformExpected = [&](const QString &file, const StlExport::Diagnostics &d) {
        return QJsonObject{{"file", file}, {"triangles", d.triangles}, {"boundary_edges", d.boundaryEdges}, {"open_loops", 2},
                           {"duplicate_faces", 0}, {"nonmanifold_edges", 0}, {"symmetric_x", true}};
    };
    expected["halfcat_reflectx"] = transformExpected("halfcat-reflectx.stl", reflectX.d);

    check(operation("View transform 1") && c->options().operation == StlExport::Operation::ViewTransform && c->options().transformIndex == 1,
          "View transform 1 chosen");
    note("view transform 1: " + describe(c->plan().d));
    check(wholeCatenoid(c->plan().d) && c->plan().triangles == reflectX.triangles, "view transform 1 writes exactly the reflect X triangles");
    check(ackOpen() && save("halfcat-view1.stl") && bytes(out.filePath("halfcat-view1.stl")) == bytes(out.filePath("halfcat-reflectx.stl")),
          "halfcat-view1.stl is byte-identical to halfcat-reflectx.stl");
    expected["halfcat_view1"] = transformExpected("halfcat-view1.stl", c->plan().d);

    check(operation("All view transforms (2)") && c->options().operation == StlExport::Operation::AllViewTransforms, "All view transforms chosen");
    note("all view transforms: " + describe(c->plan().d));
    check(wholeCatenoid(c->plan().d) && c->plan().triangles == reflectX.triangles &&
              !qobject_cast<QSpinBox *>(w("stlExport_copies"))->isEnabled(),
          "all view transforms = the engine list exactly (identity + mirror), Copies disabled");
    check(ackOpen() && save("halfcat-allviews.stl") && bytes(out.filePath("halfcat-allviews.stl")) == bytes(out.filePath("halfcat-reflectx.stl")),
          "halfcat-allviews.stl is byte-identical to halfcat-reflectx.stl");
    expected["halfcat_allviews"] = transformExpected("halfcat-allviews.stl", c->plan().d);

    // Repetition is bounded and never doubles a copy: a reflection repeats after one.
    check(operation("Reflect across X = 0"), "reflect X again");
    {
        auto *copiesBox = qobject_cast<QSpinBox *>(w("stlExport_copies"));
        if (copiesBox) copiesBox->setValue(3);
        QTest::qWait(10);
        const auto &d = c->plan().d;
        note("reflect X x3: " + describe(d) + " skipped " + QString::number(d.skippedCopies));
        check(c->options().copies == 3 && d.skippedCopies == 2 && d.copies == 2 && c->plan().triangles == reflectX.triangles &&
                  label("stlExport_triangles").contains("2 repeated copies skipped"),
              "copies 3: the identity and the repeated mirror are skipped, output unchanged: " + label("stlExport_triangles"));
        check(copiesBox && copiesBox->maximum() == StlExport::kMaxCopies, "Copies is bounded at 64");
        if (copiesBox) copiesBox->setValue(1);
        QTest::qWait(10);
    }
    check(activate("stlExport_seam", [](QComboBox *b, int i) { return b->itemText(i) == "Keep copies separate"; }) &&
              c->options().seam == StlExport::Seam::Keep, "Seam: Keep copies separate");
    {
        const auto &d = c->plan().d;
        note("reflect X keep: " + describe(d));
        check(d.weldedVertices == 0 && d.triangles == 2 * n && d.boundaryEdges == 2 * half.boundaryEdges && d.openLoops == 2,
              "keep: nothing welded, each half keeps its own seam boundary");
        check(ackOpen() && save("halfcat-reflectx-keep.stl") && facetLines("halfcat-reflectx-keep.stl") == 2 * n, "saved halfcat reflect X, seams kept");
        expected["halfcat_reflectx_keep"] = QJsonObject{{"file", "halfcat-reflectx-keep.stl"}, {"triangles", d.triangles},
                                                        {"duplicate_faces", 0}, {"symmetric_x", true}};
    }
    activate("stlExport_seam", [](QComboBox *b, int i) { return b->itemText(i) == "Merge coincident edges"; });
    {
        QFile sidecarFile(out.filePath("halfcat-reflectx.stl.json"));
        const QJsonObject sidecar = sidecarFile.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(sidecarFile.readAll()).object() : QJsonObject();
        const QJsonObject tr = sidecar.value("transform").toObject();
        note("sidecar transform: " + QString::fromUtf8(QJsonDocument(tr).toJson(QJsonDocument::Compact)).left(300));
        check(tr.value("operation").toString() == "reflect_x" && tr.value("matrices").toArray().size() == 2, "sidecar records the operation and both copy matrices");
    }
    check(shell.engine->stateRevision == halfRevision && shell.engine->stateGeneration == halfGeneration &&
              displayObject().value("view_transform_matrices").toArray() == engineMatrices && facetsPublished() == c->source().facets.size(),
          "engine revision, generation, facets and view transforms unchanged by every transformed export");

    // Retained source: the dump keeps VIEW_TRANSFORMS; the separate reader engine publishes them too.
    {
        const QString dmp = out.filePath("halfcat-r.dmp");
        QFile::remove(dmp);
        check(shell.dispatch("dump \"" + QDir::fromNativeSeparators(dmp) + "\"", "Console") && idle() &&
              waitFor([&] { return QFileInfo(dmp).size() > 0; }, 10000), "dumped the refined halfcat to halfcat-r.dmp");
        check(Verify::settled(shell, *shell.engine), "the engine settles after the halfcat dump");
        const quint64 dumpedRevision = shell.engine->stateRevision;
        note(QString("revision %1 before the dump, %2 after").arg(halfRevision).arg(dumpedRevision));
        c->chooseMesh = [dmp] { return dmp; };
        const bool read = activate("stlExport_source", [&](QComboBox *b, int i) { return b->itemData(i).toString() == "retained"; }) && ready();
        check(read && c->source().kind == "retained" && c->source().transforms.size() == 2 &&
                  StlExport::sameMatrix(c->source().transforms.value(1), StlExport::reflection(0)),
              "retained halfcat-r.dmp: the reader engine publishes the same 2 view transforms: " + c->status());
        // This retained dump stores 15 significant digits, so compare topology exactly
        // and bounds to 1e-13 rather than the triangles bit for bit.
        const bool chosen = operation("View transform 1");
        const auto &rd = c->plan().d;
        note("retained view transform 1: " + describe(rd));
        double worst = 0;
        for (int k = 0; k < 3; ++k)
            worst = std::max({worst, std::abs(rd.lo[k] - reflectX.d.lo[k]), std::abs(rd.hi[k] - reflectX.d.hi[k])});
        check(chosen && wholeCatenoid(rd) && rd.boundaryEdges == reflectX.d.boundaryEdges && worst <= 1e-13,
              QString("retained view transform 1 = live reflect X topology, bounds within %1").arg(worst));
        check(shell.engine->stateRevision == dumpedRevision, "retained read left the live revision unchanged");
        check(waitFor([&] { return c->readerEngines() == 0; }, 10000), "the retained reader engine shut down");
    }

    // ---- 10. Screen 12 captures (GATES.md row 12, approved/12-*.png) ----
    // Retained open film, reflected copy with the merged seam, both open
    // loops, 1 unit = 1 mm, ASCII 12 digits; the open-film acknowledgement is
    // unchecked, so Save stays disabled. Both themes at 1440 x 900 with a
    // 394 px dock, then the compact 1280 x 800 and 1000 x 768 clients.
    {
        check(operation("Reflect across X = 0") && c->source().kind == "retained" &&
                  activate("stlExport_unit", [](QComboBox *b, int i) { return b->itemText(i) == "mm"; }) && precision(12),
              "screen 12 state: retained halfcat-r.dmp, Reflect across X = 0, mm, ASCII 12 digits");
        if (auto *scale = qobject_cast<QDoubleSpinBox *>(w("stlExport_scale"))) scale->setValue(1);
        if (auto *ack = qobject_cast<QCheckBox *>(w("stlExport_ack"))) ack->setChecked(false);
        // Approved 12 is the Design workspace: Results dock with Export STL at
        // full height and the export preview in the (Local camera) viewport.
        check(shell.selectWorkspace(Shell::Workspace::Design) && shell.viewport->cameraMode == CameraMode::Local,
              "Design workspace selected (Local camera)");
        shell.showDesignPanel("Results");
        QTest::qWait(150);
        check(openTab() && (QTest::qWait(80), shell.viewport->showingExportPreview()),
              "Design: Export STL tab open, the preview is the viewport content");
        {
            QWidget *card = shell.findChild<QWidget *>("designStartCard");
            check(card && !card->isVisible(), "Design: the Start a design card is hidden while the export preview shows");
        }
        // Approved 12 has no Browser over the viewport: fold it the way a
        // user does (its header button), so the preview is not covered.
        BrowserOverlay *browser = nullptr;   // no Q_OBJECT: findChild cannot cast to it
        for (QWidget *x : shell.findChildren<QWidget *>())
            if (!browser) browser = dynamic_cast<BrowserOverlay *>(x);
        if (browser) {
            if (!browser->collapsed())
                if (auto *fold = browser->findChild<QToolButton *>("browserCollapse")) fold->click();
            QTest::qWait(150);
            check(browser->collapsed(), "Design Browser folded to its header for the capture");
        }
        // Side view so the original (x > 0) and its mirror copy sit side by side.
        const double side[3] = {0.35, -1.0, 0.45};
        shell.viewport->standardView(side);
        check(waitFor([&] { return !shell.viewport->navigation.animating(); }, 10000), "camera turned to a side view");
        QTest::qWait(400);
        {
            // D-EXP-6: the Design frame draws the plan through a paint-time fit
            // of the design camera; the design camera itself is not changed.
            const QVector<double> designView = shell.viewport->camera.view;
            const QImage framed = shell.viewport->grabFramebuffer().convertToFormat(QImage::Format_RGB32);
            const auto saturated = [](QRgb q) { return std::max({qRed(q), qGreen(q), qBlue(q)}) - std::min({qRed(q), qGreen(q), qBlue(q)}) > 40; };
            QRect box; int surface = 0;
            for (int y = 0; y < framed.height(); ++y) {
                const QRgb *row = reinterpret_cast<const QRgb *>(framed.constScanLine(y));
                for (int x = 0; x < framed.width(); ++x)
                    if (saturated(row[x])) { ++surface; box |= QRect(x, y, 1, 1); }
            }
            framed.save(out.filePath("viewport-design-preview.png"));
            note(QString("design preview frame %1x%2: %3 saturated pixels in [%4,%5]-[%6,%7]").arg(framed.width()).arg(framed.height())
                     .arg(surface).arg(box.left()).arg(box.top()).arg(box.right()).arg(box.bottom()));
            check(surface > 1000 && box.left() > 2 && box.top() > 2 && box.right() < framed.width() - 3 && box.bottom() < framed.height() - 3,
                  "Design frame shows the whole export preview (saturated pixels, none on the border)");
            check(shell.viewport->camera.view == designView, "painting the preview left the design camera unchanged");
            const auto &texts = shell.viewport->exportPreviewLabelTexts;
            const auto &boxes = shell.viewport->exportPreviewLabelBoxes;
            bool apart = boxes.size() == texts.size();
            for (int i = 0; i < boxes.size(); ++i) {
                apart = apart && QRectF(shell.viewport->rect()).contains(boxes[i]) && !boxes[i].intersects(QRectF(shell.viewport->exportPreviewChipBox));
                for (int j = 0; j < i; ++j) apart = apart && !boxes[i].intersects(boxes[j]);
            }
            check(texts.contains("Original") && texts.contains("Reflected copy") && texts.contains("Open loop 1") &&
                      texts.contains("Open loop 2") && texts.contains("Merged seam") && apart,
                  "D-EXP-6 labels (not colour-only), inside the viewport, apart: " + texts.join(", "));
        }
        const auto original = Theme::current();
        const QSize client(1440, 900);
        for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
            Theme::setOverride(scheme);
            Theme::apply(*qApp);
            QTest::qWait(250);
            const QString theme = scheme == Theme::Scheme::Dark ? "dark" : "light";
            const auto &tok = Theme::tokens(scheme);
            const auto &scene = shell.viewport->exportPreviewScene();
            bool tinted = !scene.triangles.isEmpty();
            for (const auto &t : scene.triangles) {
                const QColor want = t.face == 0 ? tok.frontTint : tok.finish;
                tinted = tinted && std::abs(t.rgba[0] - float(want.redF())) < 1e-6f && std::abs(t.rgba[1] - float(want.greenF())) < 1e-6f &&
                         std::abs(t.rgba[2] - float(want.blueF())) < 1e-6f;
            }
            check(tinted, "screen 12 " + theme + ": the preview uses this theme's original and copy colours");
            for (const QSize &size : {client, QSize(1280, 800), QSize(1000, 768)}) {
                shell.setFixedSize(size);
                if (size == client) shell.resizeDocks({shell.designResultsDock}, {394}, Qt::Horizontal);
                // Every capture starts at the top of the dock (Source first), as approved.
                if (QWidget *first = w("stlExport_source"))
                    for (QWidget *p = first->parentWidget(); p; p = p->parentWidget())
                        if (auto *area = qobject_cast<QScrollArea *>(p)) area->verticalScrollBar()->setValue(0);
                QTest::qWait(450);
                const QString tag = QString("screen12-%1-%2").arg(theme).arg(size.width());
                // QWidget::grab omits the OpenGL painter overlays on Windows.
                const QImage image = shell.screen()->grabWindow(shell.winId()).toImage();
                image.save(out.filePath(tag + ".png"));
                int dockX = -1;
                if (shell.designResultsDock && shell.designResultsDock->isVisible()) dockX = shell.designResultsDock->mapTo(&shell, QPoint(0, 0)).x();
                const int contentTop = shell.centralWidget() ? shell.centralWidget()->mapTo(&shell, QPoint(0, 0)).y() : -1;
                const int statusTop = shell.statusBar() && shell.statusBar()->isVisible() ? shell.statusBar()->mapTo(&shell, QPoint(0, 0)).y() : -1;
                note(QString("%1 landmarks content top %2 dock x %3 dock width %4 status top %5 image %6x%7")
                         .arg(tag).arg(contentTop).arg(dockX).arg(shell.designResultsDock ? shell.designResultsDock->width() : -1)
                         .arg(statusTop).arg(image.width()).arg(image.height()));
                // Primary action, warning and acknowledgement reachable in the scrollable dock.
                bool reachable = true;
                QStringList unreachable;
                for (const char *name : {"stlExport_warning", "stlExport_ack", "stlExport_save", "stlExport_operation", "stlExport_triangles"}) {
                    QWidget *x = w(name);
                    QScrollArea *area = nullptr;
                    for (QWidget *p = x ? x->parentWidget() : nullptr; p && !area; p = p->parentWidget()) area = qobject_cast<QScrollArea *>(p);
                    if (area) area->ensureWidgetVisible(x);
                    QTest::qWait(20);
                    const bool seen = x && x->isVisible() && !x->visibleRegion().isEmpty();
                    if (!seen) unreachable << name;
                    reachable = reachable && seen;
                }
                check(image.size() == size && shell.workspace() == Shell::Workspace::Design && shell.viewport->showingExportPreview() && !button("stlExport_save")->isEnabled() &&
                          shell.viewport->exportPreviewChipText().startsWith("STL preview / halfcat-r.dmp"),
                      tag + ": client " + QString("%1x%2").arg(image.width()).arg(image.height()) + ", Design, preview and chip shown, Save disabled");
                check(reachable, tag + ": warning, acknowledgement, Save, operation and counts reachable" +
                                     (unreachable.isEmpty() ? QString() : " (not: " + unreachable.join(", ") + ")"));
            }
            shell.setFixedSize(client);
        }
        Theme::setOverride(original);
        Theme::apply(*qApp);
    }

    QFile e(out.filePath("expected.json"));
    if (e.open(QIODevice::WriteOnly)) e.write(QJsonDocument(expected).toJson());
    log << (passed ? "RESULT PASS" : "RESULT FAIL") << Qt::endl;
    return passed ? 0 : 1;
}

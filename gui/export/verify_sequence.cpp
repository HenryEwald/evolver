// SE-FIT E3 (D-EXP-7): --verify-sequence DIR. Real window off the desktop,
// real engine on fe/cube.fe. Builds a sequence folder from the mound fixture
// (mound_075/090/120.dmp, a garbage mound_135.dmp and a copy mound_150.dmp),
// so the listing has a Missing frame (105) and a Malformed frame (135) in the
// middle. Drives the Results dock "Sequence" tab programmatically (button
// click(), combo activated, check box, table current cell); no global input.
// Checks listing order and states, that every frame is read in a separate
// engine that is closed afterwards, playback pauses at the gap and at the
// malformed frame, the read-only preview and its camera bounds (locked =
// union of ready frames, unlocked = the shown frame), the E5 overlays
// (D-EXP-8: mound contact line unsupported, open body without centroid,
// legend, colours per frame, Per frame and None; bubble fixture numerics:
// mean H vs 1/R_eq, convergence, spread, centroid, mass center), and that the
// live session (revision, generation, History, loaded file, dumped surface)
// is unchanged.
#include "sequencepanel.h"
#include "../shell.h"
#include "../engine.h"
#include "../commandhistory.h"
#include "../viewport.h"
#include "../theme.h"
#include "readonlyviewer.h"
#include <QPointer>
#include <QProcess>
#include <QOpenGLWidget>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifySequence(Shell &shell, Engine &, const QString &directory)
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
    auto bytes = [&](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
    // A dump names its own file on line 1; hash the rest.
    auto surfaceHash = [&](const QString &path) {
        QByteArray b = bytes(path);
        const int eol = b.indexOf('\n');
        if (b.isEmpty() || eol < 0) return QByteArray();
        return QCryptographicHash::hash(b.mid(eol + 1), QCryptographicHash::Sha256).toHex();
    };
    auto dumpLive = [&](const QString &name) {
        const QString path = out.filePath(name);
        QFile::remove(path);
        return shell.dispatch("dump \"" + QDir::fromNativeSeparators(path) + "\"", "Console") && idle() &&
               waitFor([&] { return QFileInfo(path).size() > 0; }, 10000) && (QTest::qWait(300), idle());
    };

    check(idle(), "real engine ready on cube.fe");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed() && shell.frameGeometry().right() < 0,
          "real window exposed off the desktop");
    check(shell.viewport && shell.viewport->isValid(), "real OpenGL context");

    // ---- 0. the sequence folder: 075 090 [105 missing] 120 135(garbage) 150 ----
    const QString fixtures = QDir(shell.engine->workingDirectory()).filePath("planning/gui/validation/se-fit-export/fixtures/sequence");
    const QString seq = out.filePath("frames");
    QDir(seq).removeRecursively();
    QDir().mkpath(seq);
    bool copied = true;
    for (const char *n : {"mound_075.dmp", "mound_090.dmp", "mound_120.dmp"})
        copied &= QFile::copy(QDir(fixtures).filePath(n), QDir(seq).filePath(n));
    copied &= QFile::copy(QDir(fixtures).filePath("mound_120.dmp"), QDir(seq).filePath("mound_150.dmp"));
    {
        QFile g(QDir(seq).filePath("mound_135.dmp"));
        copied &= g.open(QIODevice::WriteOnly) &&
                  g.write("this is not a datafile\nvertices\n1 0 0 zz\nfacets )(\n") > 0;
    }
    { QFile t(QDir(seq).filePath("notes.txt")); copied &= t.open(QIODevice::WriteOnly) && t.write("not a frame\n") > 0; }
    check(copied, "sequence folder built: 3 fixture dumps, a garbage 135, a copy as 150, and notes.txt");

    // ---- isolation baseline (after a dump: dump bumps the revision) ----
    check(dumpLive("live-before.dmp"), "live surface dumped before the sequence");
    const quint64 rev0 = shell.engine->stateRevision, gen0 = shell.engine->stateGeneration;
    const int history0 = shell.historyRecords.size();
    const QString model0 = shell.loadedModelPath;
    const QByteArray hash0 = surfaceHash(out.filePath("live-before.dmp"));
    note(QString("baseline revision %1 generation %2 history %3 model %4").arg(rev0).arg(gen0).arg(history0).arg(model0));

    // ---- 1. open the Sequence tab the way a user does ----
    auto *c = SequenceController::of(&shell);
    check(c == SequenceController::of(&shell), "one SequenceController per window");
    QString chosen;
    c->chooseFolder = [&] { return chosen; };
    c->tickMs = 60;
    check(shell.selectWorkspace(Shell::Workspace::Design) && shell.showDesignPanel("Results"), "Design workspace, Results dock shown");
    QTest::qWait(100);
    auto tabs = [&] { return shell.designResultsDock ? shell.designResultsDock->findChild<QTabWidget *>("fluidResultsTabs") : nullptr; };
    auto openTab = [&](const QString &text) {
        QTabWidget *t = tabs();
        for (int i = 0; t && i < t->count(); ++i)
            if (t->tabText(i) == text) { t->setCurrentIndex(i); QTest::qWait(50); return true; }
        return false;
    };
    check(openTab("Sequence"), "Sequence tab present in the Results dock");
    auto w = [&](const char *name) { return shell.designResultsDock ? shell.designResultsDock->findChild<QWidget *>(name) : nullptr; };
    auto label = [&](const char *name) { auto *l = qobject_cast<QLabel *>(w(name)); return l ? l->text() : QString("<missing %1>").arg(name); };
    auto button = [&](const char *name) { return qobject_cast<QPushButton *>(w(name)); };
    auto click = [&](const char *name) { auto *b = button(name); if (!b || !b->isEnabled()) return false; b->click(); QTest::qWait(10); return true; };
    auto activate = [&](const char *name, int data) {
        auto *box = qobject_cast<QComboBox *>(w(name));
        for (int i = 0; box && i < box->count(); ++i)
            if (box->itemData(i).toInt() == data) { box->setCurrentIndex(i); emit box->activated(i); QTest::qWait(10); return true; }
        return false;
    };
    auto *table = qobject_cast<QTableWidget *>(w("sequence_table"));
    check(table && button("sequence_choose") && button("sequence_play") && button("sequence_prev") && button("sequence_next") &&
              w("sequence_filter") && w("sequence_order") && w("sequence_lockCamera"),
          "Sequence controls present");
    check(label("sequence_folder") == "No folder chosen" && label("sequence_position") == "No frames" && !button("sequence_play")->isEnabled(),
          "empty state: no folder, no frames, Play disabled");
    check(c->readerEngines() == 0, "no reader engine before a folder is chosen");

    chosen = QDir(out.filePath("does-not-exist")).absolutePath();
    click("sequence_choose");
    check(c->folder().isEmpty() && c->status().contains("does not exist") && c->readerEngines() == 0,
          "a missing folder is refused: " + c->status());

    // ---- 2. choose the folder and play while the frames are being read ----
    chosen = seq;
    check(click("sequence_choose") && QFileInfo(c->folder()) == QFileInfo(seq), "folder chosen through the Choose folder button");
    const auto &fs = c->listing().frames;
    QStringList names;
    for (const auto &f : fs) names << f.name;
    check(names == QStringList{"mound_075.dmp", "mound_090.dmp", "mound_105.dmp", "mound_120.dmp", "mound_135.dmp", "mound_150.dmp"},
          "listing in key order with the gap named: " + names.join(" "));
    check(c->listing().step == 15 && c->listing().missing == 1 && fs.size() == 6 && fs[2].state == Sequence::State::Missing,
          QString("step %1, %2 missing; note: %3").arg(c->listing().step).arg(c->listing().missing).arg(c->listing().note));
    check(c->reading() && c->readerEngines() == 1, "frames are read in one separate engine: " + c->status());
    check(shell.engine->stateRevision == rev0, "choosing the folder left the live revision unchanged");
    check(click("sequence_play") && c->playback().playing && label("sequence_position") == "Frame 1 of 6" && button("sequence_play")->text() == "Pause",
          "Play during reading: playing, Pause shown, held on frame 1");
    check(waitFor([&] { return !c->playback().playing; }, 240000), "playback paused by itself");
    check(c->playback().current == 2 && c->playback().paused.contains("Paused at frame 3 (missing)"),
          QString("paused at the gap (frame %1): %2").arg(c->playback().current + 1).arg(c->playback().paused));
    check(table->currentRow() == 2 && label("sequence_position") == "Frame 3 of 6" && button("sequence_play")->text() == "Play",
          "the gap row is selected, position Frame 3 of 6, Play shown");
    const bool allRead = waitFor([&] { return !c->reading(); }, 300000);
    check(allRead, "all frames read: " + c->status());
    const bool closed = waitFor([&] { return c->readerEngines() == 0; }, 30000);
    check(closed, QString("every reader engine closed (%1 alive)").arg(c->readerEngines()));
    QStringList states;
    for (const auto &f : fs) states << Sequence::stateLabel(f.state);
    note("states: " + states.join(", ") + "; status: " + c->status());
    using S = Sequence::State;
    check(fs.size() == 6 && fs[0].state == S::Ready && fs[1].state == S::Ready && fs[2].state == S::Missing &&
              fs[3].state == S::Ready && fs[4].state == S::Malformed && fs[5].state == S::Ready,
          "states Ready Ready Missing Ready Malformed Ready");
    note("malformed problem: " + fs[4].problem);
    check(!fs[4].problem.isEmpty() && !fs[2].problem.isEmpty(), "Missing and Malformed frames carry a reason");
    check(fs.size() == 6 && fs[4].problem.contains("ERROR") && !fs[4].problem.endsWith(": error"),
          "the Malformed reason names the engine's error, not a bare outcome: " + (fs.size() == 6 ? fs[4].problem : QString()));
    check(c->status().startsWith("4 ready, 1 missing, 1 malformed"), "summary status: " + c->status());
    bool rows = table->rowCount() == 6;
    for (int i = 0; rows && i < 6; ++i)
        rows = table->item(i, 2) && table->item(i, 2)->text() == names[i] && table->item(i, 3)->text() == states[i] &&
               table->item(i, 0)->text() == QString("%1").arg(i + 1, 2, 10, QLatin1Char('0'));
    check(rows && table->item(2, 1)->text() == "105" && table->item(4, 3)->toolTip() == fs[4].problem,
          "table rows: frame, number, source, state; problem as tooltip");
    // A narrow dock: all four columns stay inside the table, nothing wraps.
    const int viewW = table->viewport()->width();
    check(table->columnViewportPosition(3) + table->columnWidth(3) <= viewW && table->columnWidth(2) > 40 &&
              table->height() >= table->horizontalHeader()->height() + 6 * table->rowHeight(0),
          QString("table %1 px wide: State column visible (x %2 + %3), Source %4 px, all six rows without scrolling")
              .arg(viewW).arg(table->columnViewportPosition(3)).arg(table->columnWidth(3)).arg(table->columnWidth(2)));
    check(label("sequence_folder") == "Folder: frames" && w("sequence_folder")->toolTip() == QDir::toNativeSeparators(c->folder()),
          "folder label: " + label("sequence_folder") + ", full path in the tooltip");
    {
        auto *pos = w("sequence_position");
        check(pos && pos->height() < 2 * pos->fontMetrics().height(), "position label on one line: " + label("sequence_position"));
    }
    const int tri0 = c->frameTriangles(0), tri3 = c->frameTriangles(3), tri5 = c->frameTriangles(5);
    check(tri0 > 0 && tri3 > 0 && tri5 == tri3 && c->frameTriangles(2) < 0 && c->frameTriangles(4) < 0,
          QString("triangles: 075 %1, 120 %2, 150 %3; none for the gap and the malformed frame").arg(tri0).arg(tri3).arg(tri5));

    // ---- 3. preview and chip on the gap ----
    Viewport *vp = shell.viewport;
    auto chip = [&] { return QString(vp->exportPreviewChipText()).replace('\n', " | "); };
    check(shell.workspace() == Shell::Workspace::Design && c->previewShown() && vp->showingExportPreview() && c->shownFrame() == 1,
          QString("Design workspace (%1): the preview shows the last ready frame before the gap (shown %2, preview %3/%4)")
              .arg(shell.workspace() == Shell::Workspace::Design).arg(c->shownFrame() + 1).arg(c->previewShown()).arg(vp->showingExportPreview()));
    check(chip().startsWith("Read-only preview · mound_090.dmp") && chip().contains("Frame 3 is missing; showing frame 2"),
          "gap chip: " + chip());
    check(label("sequence_status").contains("Paused at frame 3"), "status explains the pause: " + QString(label("sequence_status")).replace('\n', " | "));

    // ---- 4. step out of and into the gap; resume to the malformed frame ----
    // Act first, then check: a message built in the same call could be evaluated before the action.
    bool acted = click("sequence_next");
    check(acted && c->playback().current == 3 && c->shownFrame() == 3 && chip().startsWith("Read-only preview · mound_120.dmp") &&
              !chip().contains("showing"), "Next: frame 4 (120) shown: " + chip());
    check(click("sequence_prev") && c->playback().current == 2 && c->shownFrame() == 1 && chip().contains("Frame 3 is missing"),
          "Previous steps back into the gap");
    acted = click("sequence_play") && waitFor([&] { return !c->playback().playing; }, 10000);
    check(acted && c->playback().current == 4 && c->playback().paused.contains("Paused at frame 5 (malformed)"),
          "Play from the gap pauses at the malformed frame: " + c->playback().paused);
    check(chip().contains("Frame 5 is malformed; showing frame 4") && label("sequence_status").startsWith(fs[4].problem),
          "malformed chip and status: " + chip());
    check(click("sequence_play") && waitFor([&] { return !c->playback().playing; }, 10000) && c->playback().current == 5 &&
              c->playback().paused == "End of sequence." && !button("sequence_next")->isEnabled(),
          "Play from the malformed frame runs to the end; Next disabled");
    check(click("sequence_play") && waitFor([&] { return !c->playback().playing; }, 10000) && c->playback().current == 2,
          "Play at the end replays from frame 1 and pauses at the gap again");
    table->setCurrentCell(0, 0);
    QTest::qWait(20);
    check(c->playback().current == 0 && !button("sequence_prev")->isEnabled() && chip().startsWith("Read-only preview · mound_075.dmp"),
          "selecting table row 1 selects frame 1; Previous disabled");

    // ---- 5. camera bounds: unlocked = per frame, locked = union, unchanged across frames ----
    auto *lock = qobject_cast<QCheckBox *>(w("sequence_lockCamera"));
    check(lock && lock->isChecked() && c->lockCamera(), "camera locked by default");
    auto boundsText = [](const double *lo, const double *hi) {
        return QString("[%1 %2 %3]-[%4 %5 %6]").arg(lo[0], 0, 'g', 6).arg(lo[1], 0, 'g', 6).arg(lo[2], 0, 'g', 6)
            .arg(hi[0], 0, 'g', 6).arg(hi[1], 0, 'g', 6).arg(hi[2], 0, 'g', 6);
    };
    auto same = [](const double *a, const double *b) { for (int k = 0; k < 3; ++k) if (std::abs(a[k] - b[k]) > 1e-12 * std::max(1.0, std::abs(b[k]))) return false; return true; };
    lock->setChecked(false);
    QTest::qWait(20);
    check(!c->lockCamera(), "Lock camera unchecked");
    double unionLo[3] = {0, 0, 0}, unionHi[3] = {0, 0, 0}, firstLo[3], firstHi[3];
    bool any = false, sceneMatches = true, differ = false;
    for (int i : {0, 1, 3, 5}) {
        c->select(i);
        QTest::qWait(20);
        double lo[3], hi[3];
        const bool ok = c->previewBounds(lo, hi);
        note(QString("frame %1 own bounds %2").arg(i + 1).arg(boundsText(lo, hi)));
        const auto &scene = vp->exportPreviewScene();
        sceneMatches = sceneMatches && ok && same(scene.low, lo) && same(scene.high, hi) && scene.triangles.size() == c->frameTriangles(i);
        if (!any) { std::copy(lo, lo + 3, firstLo); std::copy(hi, hi + 3, firstHi); }
        else if (!same(lo, firstLo) || !same(hi, firstHi)) differ = true;
        for (int k = 0; k < 3; ++k) {
            unionLo[k] = any ? std::min(unionLo[k], lo[k]) : lo[k];
            unionHi[k] = any ? std::max(unionHi[k], hi[k]) : hi[k];
        }
        any = true;
    }
    check(sceneMatches, "unlocked: the preview scene uses each frame's own bounds and triangles");
    check(differ, "unlocked: frame bounds differ across contact angles");
    lock->setChecked(true);
    QTest::qWait(20);
    bool locked = c->lockCamera();
    for (int i : {0, 1, 2, 3, 4, 5}) {
        c->select(i);
        QTest::qWait(20);
        double lo[3], hi[3];
        const auto &scene = vp->exportPreviewScene();
        locked = locked && c->previewBounds(lo, hi) && same(lo, unionLo) && same(hi, unionHi) && same(scene.low, unionLo) && same(scene.high, unionHi);
    }
    note("union " + boundsText(unionLo, unionHi));
    check(locked, "locked: every frame (gap and malformed included) is framed by the union of the ready frames");

    // ---- 6. filter and order: cached states, no re-read ----
    check(activate("sequence_filter", int(Sequence::Filter::Fe)) && c->listing().frames.isEmpty() && c->readerEngines() == 0 &&
              label("sequence_position") == "No frames" && !c->previewShown() && !vp->showingExportPreview(),
          "Filter .fe: no frames, preview cleared");
    check(activate("sequence_filter", int(Sequence::Filter::FeAndDmp)) && c->listing().frames.size() == 6 && !c->reading() &&
              c->readerEngines() == 0 && c->listing().frames[4].state == S::Malformed && c->frameTriangles(3) == tri3,
          "Filter .fe and .dmp: states restored from the cache without a new reader");
    check(activate("sequence_order", int(Sequence::Order::Name)) && c->listing().frames.size() == 5 && c->listing().missing == 0 &&
              !c->reading(), "Order by name: 5 files, no gap inferred");
    check(activate("sequence_order", int(Sequence::Order::Key)) && c->listing().frames.size() == 6 && c->listing().missing == 1,
          "Order by number: the gap returns");

    // ---- 7. the preview belongs to the tab ----
    c->select(3);
    QTest::qWait(50);
    if (QWidget *page = w("sequencePage")) page->grab().save(out.filePath("sequence-tab.png"));
    shell.screen()->grabWindow(shell.winId()).save(out.filePath("window-sequence.png"));
    check(openTab("Report") && (QTest::qWait(100), !vp->showingExportPreview() && !c->previewShown()),
          "Report tab: the preview is cleared");
    check(openTab("Sequence") && (QTest::qWait(100), vp->showingExportPreview()) && chip().startsWith("Read-only preview · mound_120.dmp"),
          "Sequence tab again: the preview returns");

    // ---- 8. E5 overlays on the mound frames (D-EXP-8) ----
    // The mound is a sessile drop: its body is closed by the wall constraint,
    // so the contact-line vertices carry no curvature and no centroid exists.
    auto painted = [&] { vp->update(); QTest::qWait(150); return vp->exportPreviewLegendBox; };
    auto colours = [&] {
        QVector<QRgb> v;
        for (const auto &t : vp->exportPreviewScene().triangles)
            v << qRgba(int(t.rgba[0] * 255 + 0.5f), int(t.rgba[1] * 255 + 0.5f), int(t.rgba[2] * 255 + 0.5f), int(t.rgba[3] * 255 + 0.5f));
        return v;
    };
    check(c->curvatureColour() && c->fixedScale() && c->showCentroid(), "overlay defaults: Mean curvature, Fixed scale, centroid on");
    bool overlaysRead = true, contact = true, noCentroid = true;
    for (int i : {0, 1, 3, 5}) {
        const auto *k = c->curvatureOf(i);
        const auto *cs = c->centroidsOf(i);
        const auto *m = c->massCenterOf(i);
        overlaysRead = overlaysRead && c->overlayProblemOf(i).isEmpty() && k && k->problem.isEmpty() && !k->vertex.isEmpty();
        contact = contact && k && k->unsupported > 0 && k->low < k->high;
        bool none = cs && !cs->isEmpty() && m && !m->available && !m->problem.isEmpty();
        for (int j = 0; none && j < cs->size(); ++j) none = !(*cs)[j].available && !(*cs)[j].problem.isEmpty();
        noCentroid = noCentroid && none;
        if (k) note(QString("frame %1: H mean %2 range [%3, %4], %5 supported, %6 unsupported; overlay problem '%7'; centroid: %8")
                        .arg(i + 1).arg(k->mean, 0, 'g', 6).arg(k->low, 0, 'g', 6).arg(k->high, 0, 'g', 6).arg(k->vertex.size())
                        .arg(k->unsupported).arg(c->overlayProblemOf(i)).arg(cs && !cs->isEmpty() ? (*cs)[0].problem : QString("none")));
    }
    check(overlaysRead, "every Ready frame has an overlay read by its reader engine and a curvature field");
    check(contact, "contact-line vertices are unsupported (no value), the field has a range");
    check(noCentroid, "open body: volume centroid and mass center unavailable with a reason");
    check(c->overlayProblemOf(2) == "Not ready" && !c->curvatureOf(2) && !c->curvatureOf(4), "no overlay for the gap or the malformed frame");
    c->select(3);
    const QRectF legend3 = painted();
    const auto &po = vp->exportPreviewOverlayState();
    double flo = 0, fhi = 0;
    const bool haveFixed = c->curvatureRange(3, &flo, &fhi);
    check(po.legend && po.legendTitle == "Mean curvature (1/model length)" && po.text.isEmpty() && haveFixed && po.low == flo &&
              po.high == fhi && po.legendNote.startsWith("Fixed across 4 frames") && po.legendNote.contains("unsupported"),
          QString("legend: %1 [%2, %3] %4").arg(po.legendTitle).arg(po.low, 0, 'g', 6).arg(po.high, 0, 'g', 6).arg(po.legendNote));
    check(!legend3.isEmpty() && QRectF(vp->rect()).contains(legend3), QString("legend plate painted inside the viewport (%1,%2 %3x%4)")
              .arg(legend3.x()).arg(legend3.y()).arg(legend3.width()).arg(legend3.height()));
    check(po.centroids.isEmpty() && !po.massCenter, "no centroid or mass marker for the open body");
    check(label("sequence_curvature").contains("unsupported") && label("sequence_massCenter") == c->massCenterOf(3)->problem,
          "panel: " + label("sequence_curvature") + " / " + label("sequence_massCenter"));
    // Colours follow the shown frame: 150 is a copy of 120 (same colours), 090 differs.
    const QVector<QRgb> col3 = colours();
    c->select(1);
    QTest::qWait(30);
    const QVector<QRgb> col1 = colours();
    c->select(5);
    QTest::qWait(30);
    const QVector<QRgb> col5 = colours();
    check(!col3.isEmpty() && col5 == col3 && col1 != col3 && col1.size() == c->frameTriangles(1),
          QString("scene colours follow the frame: 150 == 120 (%1 triangles), 090 differs (%2)").arg(col3.size()).arg(col1.size()));
    bool ramped = false;
    for (QRgb q : col3) ramped |= q != col3[0];
    check(ramped, "the curvature field varies across the frame's facets");
    // Per frame: the range is the frame's own and differs from the fixed one.
    bool acted8 = activate("sequence_scale", 0);
    double plo = 0, phi = 0;
    const bool havePer = c->curvatureRange(1, &plo, &phi);
    c->select(1);
    painted();
    const auto &po1 = vp->exportPreviewOverlayState();
    double f1lo = 0, f1hi = 0;
    c->setFixedScale(true);
    c->curvatureRange(1, &f1lo, &f1hi);
    c->setFixedScale(false);
    c->select(1);
    check(acted8 && !c->fixedScale() && havePer && plo == c->curvatureOf(1)->low && phi == c->curvatureOf(1)->high &&
              (plo != f1lo || phi != f1hi) && po1.legendNote.startsWith("Per frame") && po1.low == plo && po1.high == phi,
          QString("Per frame: frame 2 range [%1, %2] vs fixed [%3, %4]").arg(plo, 0, 'g', 6).arg(phi, 0, 'g', 6).arg(f1lo, 0, 'g', 6).arg(f1hi, 0, 'g', 6));
    acted8 = activate("sequence_scale", 1);
    check(acted8 && c->fixedScale(), "Scale back to Fixed across frames");
    // None: no legend, no plate, base colours.
    acted8 = activate("sequence_facetColour", 0);
    const QRectF legendNone = painted();
    check(acted8 && !c->curvatureColour() && !vp->exportPreviewOverlayState().legend && vp->exportPreviewOverlayState().text.isEmpty() &&
              legendNone.isEmpty() && !w("sequence_curvature")->isVisible() && !w("sequence_scale")->isEnabled(),
          "Facet colour None: no legend, no plate, curvature note hidden, Scale disabled");
    const QVector<QRgb> plain = colours();
    bool uniform = !plain.isEmpty();
    for (QRgb q : plain) uniform = uniform && q == plain[0];
    check(uniform && plain != col1, "Facet colour None: the frame is drawn in the single base colour");
    acted8 = activate("sequence_facetColour", 1);
    check(acted8 && c->curvatureColour() && vp->exportPreviewOverlayState().legend, "Mean curvature again: legend back");
    {
        c->select(3);
        QTest::qWait(150);
        shell.screen()->grabWindow(shell.winId()).save(out.filePath("window-overlay-mound.png"));
    }

    // ---- 9. E5 numerics on the bubble (cube.fe relaxed to a sphere, V = 1) ----
    const QString bubbleFix = QDir(shell.engine->workingDirectory()).filePath("planning/gui/validation/se-fit-export/fixtures/bubble");
    const QString bub = out.filePath("bubble");
    QDir(bub).removeRecursively();
    QDir().mkpath(bub);
    bool bcopied = true;
    for (const char *n : {"bubble_0.dmp", "bubble_1.dmp", "bubble_3.dmp"})
        bcopied &= QFile::copy(QDir(bubbleFix).filePath(n), QDir(bub).filePath(n));
    check(bcopied, "bubble folder built: frames 0, 1, 3");
    chosen = bub;
    acted = click("sequence_choose");
    check(acted && QFileInfo(c->folder()) == QFileInfo(bub), "bubble folder chosen");
    const bool bubbleRead = waitFor([&] { return !c->reading(); }, 300000) && waitFor([&] { return c->readerEngines() == 0; }, 30000);
    const auto &bf = c->listing().frames;
    check(bubbleRead && bf.size() == 4 && bf[0].state == S::Ready && bf[1].state == S::Ready && bf[2].state == S::Missing && bf[3].state == S::Ready,
          "bubble frames Ready Ready Missing Ready: " + c->status());
    const double pi = 3.14159265358979323846;
    double err[4] = {0, 0, 0, 0};
    bool bubbleOk = bubbleRead && bf.size() == 4;
    for (int i : {0, 1, 3}) {
        const auto *k = bubbleOk ? c->curvatureOf(i) : nullptr;
        const auto *cs = bubbleOk ? c->centroidsOf(i) : nullptr;
        if (!k || !cs || cs->size() != 1 || !k->problem.isEmpty()) { bubbleOk = false; break; }
        const auto &b = (*cs)[0];
        const double r = std::cbrt(3 * b.engineVolume / (4 * pi));
        err[i] = std::abs(k->mean * r - 1);
        const double sd = k->rmsDeviation / std::abs(k->mean);
        const double dc = std::max({std::abs(b.c[0] - 0.5), std::abs(b.c[1] - 0.5), std::abs(b.c[2] - 0.5)});
        note(QString("bubble frame %1: V %2, R_eq %3, mean H %4, |H R - 1| %5, rel sd %6, unsupported %7, centroid (%8, %9, %10), |c - 0.5| %11")
                 .arg(i + 1).arg(b.engineVolume, 0, 'g', 10).arg(r, 0, 'g', 8).arg(k->mean, 0, 'g', 8).arg(err[i], 0, 'g', 4)
                 .arg(sd, 0, 'g', 4).arg(k->unsupported).arg(b.c[0], 0, 'g', 10).arg(b.c[1], 0, 'g', 10).arg(b.c[2], 0, 'g', 10).arg(dc, 0, 'g', 3));
        check(k->unsupported == 0 && std::abs(b.engineVolume - 1.0) < 1e-6, QString("frame %1: closed surface, every vertex supported, V = 1").arg(i + 1));
        check(sd < 0.01, QString("frame %1: relative sd of H %2 < 1%").arg(i + 1).arg(sd, 0, 'g', 4));
        check(b.available && dc < 1e-6, QString("frame %1: volume centroid at (0.5, 0.5, 0.5) within 1e-6 (%2)").arg(i + 1).arg(dc, 0, 'g', 3));
    }
    check(bubbleOk, "bubble overlays read for frames 1, 2 and 4");
    check(bubbleOk && err[3] < 0.01, QString("finest frame: mean H within 1% of 1/R_eq (|H R - 1| = %1)").arg(err[3], 0, 'g', 4));
    check(bubbleOk && err[3] < err[0], QString("refinement converges: |H R - 1| %1 (frame 4) < %2 (frame 1)").arg(err[3], 0, 'g', 4).arg(err[0], 0, 'g', 4));
    const auto *m1 = bubbleOk ? c->massCenterOf(1) : nullptr;
    const auto *m3 = bubbleOk ? c->massCenterOf(3) : nullptr;
    check(m1 && !m1->available && m1->problem.contains("density"), "frame 2 mass center unavailable: " + (m1 ? m1->problem : QString("none")));
    check(m3 && m3->available && std::max({std::abs(m3->c[0] - 0.5), std::abs(m3->c[1] - 0.5), std::abs(m3->c[2] - 0.5)}) < 1e-6,
          "frame 4 (density 1) mass center at (0.5, 0.5, 0.5)");
    c->select(1);
    painted();
    check(label("sequence_massCenter").contains("density") && vp->exportPreviewOverlayState().centroids.size() == 1 &&
              !vp->exportPreviewOverlayState().massCenter, "frame 2: centroid marker, no mass marker; panel: " + label("sequence_massCenter"));
    c->select(3);
    painted();
    check(vp->exportPreviewOverlayState().massCenter && vp->exportPreviewOverlayState().centroids.size() == 1 &&
              label("sequence_massCenter").contains("mass 1"), "frame 4: centroid and mass markers; panel: " + label("sequence_massCenter"));
    shell.screen()->grabWindow(shell.winId()).save(out.filePath("window-overlay-bubble.png"));

    // ---- 9b. E4 read-only viewer (D-EXP-9) ----
    const int viewports0 = int(shell.findChildren<QOpenGLWidget *>().size());
    const Camera mainCamera0 = vp->camera;
    check(button("sequence_openViewer") && button("sequence_openViewer")->isEnabled() && !c->viewerWindow(),
          "Open read-only viewer... enabled with frame 4 shown; no viewer yet");
    acted = click("sequence_openViewer");
    ReadonlyViewer *rv = c->viewerWindow();
    Viewport *rvp = rv ? rv->viewport() : nullptr;
    check(acted && rv && rvp && rv->isWindow() && !rv->parent() && rv->isVisible() &&
              rv->frameGeometry().intersects(shell.frameGeometry().adjusted(-100, -100, 100, 100)),
          "the viewer opens as a separate top-level window over the main window");
    const bool exposed = rv && waitFor([&] { return rv->windowHandle() && rv->windowHandle()->isExposed() && rvp->frames > 0; }, 10000);
    check(exposed && rvp->failure.isEmpty() && rvp->cameraMode == CameraMode::Local,
          QString("viewer viewport exposed and painted (%1 frames, Local camera)").arg(rvp ? rvp->frames : -1));
    const int t3 = c->frameTriangles(3);
    check(rvp && rv->sourceName() == "bubble_3.dmp" && rvp->showingExportPreview() && int(rvp->exportPreviewScene().triangles.size()) == t3 &&
              rvp->exportPreviewChipText() == vp->exportPreviewChipText(),
          QString("viewer shows frame 4: %1 triangles == frameTriangles %2, same chip").arg(rvp ? rvp->exportPreviewScene().triangles.size() : -1).arg(t3));
    check(rvp && rvp->exportPreviewOverlayState().centroids.size() == 1 && rvp->exportPreviewOverlayState().massCenter &&
              rvp->exportPreviewOverlayState().legend == vp->exportPreviewOverlayState().legend,
          "viewer carries the frame's overlay (centroid, mass center, legend)");
    check(rv && rv->infoText().contains("Read-only: no edits, scripts, autosave or study launch") && rv->infoText().contains("bubble_3.dmp"),
          "viewer states read-only: " + (rv ? rv->infoText().section(QChar(10), 0, 0) : QString()));
    check(rv && !rv->findChild<QProcess *>() && rv->findChildren<QPushButton *>().size() == 1 && c->readerEngines() == 0 &&
              int(shell.findChildren<QOpenGLWidget *>().size()) == viewports0,
          "viewer has no engine process, only a Close button; no reader started; main window viewports unchanged");
    if (rv) shell.screen()->grabWindow(rv->winId()).save(out.filePath("viewer-frame4.png"));
    // Rotate the viewer's own Local camera: it repaints, the picture changes,
    // the main viewport camera does not move and nothing reaches the engine.
    QImage before = rvp ? rvp->grabFramebuffer() : QImage();
    const Camera viewerCamera0 = rvp ? rvp->camera : Camera();
    const int frames0 = rvp ? rvp->frames : 0;
    if (rvp) rvp->orbit(140, 60);
    const bool repainted = rvp && waitFor([&] { return rvp->frames > frames0; }, 5000);
    QImage after = rvp ? rvp->grabFramebuffer() : QImage();
    check(repainted && rvp->camera.differsFrom(viewerCamera0, 1e-9) && !before.isNull() && before != after,
          "rotating the viewer repaints a different picture");
    if (rv) shell.screen()->grabWindow(rv->winId()).save(out.filePath("viewer-rotated.png"));
    check(!vp->camera.differsFrom(mainCamera0, 0) && shell.engine->stateRevision == rev0 && shell.historyRecords.size() == history0,
          "rotation left the main camera, live revision and History unchanged");
    check(rvp && !rvp->exportPreviewChipBox.isEmpty() && !rvp->exportPreviewLegendBox.isEmpty(),
          QString("viewer paints the chip (%1x%2) and the legend (%3x%4)").arg(rvp ? rvp->exportPreviewChipBox.width() : 0)
              .arg(rvp ? rvp->exportPreviewChipBox.height() : 0).arg(rvp ? rvp->exportPreviewLegendBox.width() : 0, 0, 'f', 0)
              .arg(rvp ? rvp->exportPreviewLegendBox.height() : 0, 0, 'f', 0));
    // A snapshot: changing the sequence frame leaves the viewer as it was.
    c->select(1);
    painted();
    check(rv && rv->sourceName() == "bubble_3.dmp" && int(rvp->exportPreviewScene().triangles.size()) == t3 &&
              vp->exportPreviewChipText().contains("bubble_1.dmp"),
          "selecting frame 2 leaves the viewer on frame 4 (a snapshot)");
    acted = click("sequence_openViewer");
    check(acted && c->viewerWindow() == rv && rv->sourceName() == "bubble_1.dmp" &&
              int(rvp->exportPreviewScene().triangles.size()) == c->frameTriangles(1),
          "opening again refreshes the same window to frame 2");
    QPointer<ReadonlyViewer> watch(rv);
    acted = rv && (rv->findChild<QPushButton *>("readonlyViewer_close")->click(), true);
    check(acted && waitFor([&] { return watch.isNull(); }, 5000) && !c->viewerWindow() && shell.isVisible(),
          "Close destroys the viewer; the main window stays");
    c->select(3);
    painted();

    // ---- 9c. Screen 13 captures (GATES.md row 13, approved/13-*.png) ----
    // Bubble sequence (frames 1, 2, [3 missing], 4), frame 2 selected, camera
    // locked, Mean curvature on a Fixed scale, volume centroid on, mass center
    // unavailable (frame 2 has no density); Design workspace, Results dock on
    // the Sequence tab. Both themes at 1440 x 900 with a 394 px dock, then the
    // compact 1280 x 800 and 1000 x 768 clients.
    {
        auto *lock13 = qobject_cast<QCheckBox *>(w("sequence_lockCamera"));
        if (lock13 && !lock13->isChecked()) lock13->click();
        bool acted13 = activate("sequence_facetColour", 1) && activate("sequence_scale", 1);
        if (auto *cb = qobject_cast<QCheckBox *>(w("sequence_centroid")); cb && !cb->isChecked()) cb->click();
        c->select(1);
        painted();
        const auto &bf13 = c->listing().frames;
        check(acted13 && c->lockCamera() && c->curvatureColour() && c->fixedScale() && c->showCentroid() && c->shownFrame() == 1 &&
                  bf13.size() == 4 && bf13[2].state == S::Missing && !c->playback().playing,
              "screen 13 state: bubble frame 2 selected, frame 3 missing, paused, camera locked, Mean curvature, Fixed, centroid on");
        check(shell.selectWorkspace(Shell::Workspace::Design) && shell.showDesignPanel("Results") && openTab("Sequence") &&
                  vp->showingExportPreview() && vp->exportPreviewChipText().contains("bubble_1.dmp"),
              "Design workspace, Results dock on the Sequence tab, frame 2 is the viewport content");
        {
            // The design under the preview is hidden, so a click or a handle press must not reach it.
            const auto picked = vp->designPicked;
            const auto started = vp->commandHandleStarted;
            const auto handles = vp->commandHandles;
            int picks = 0, starts = 0;
            vp->designPicked = [&](const Fluid::DesignPick &) { ++picks; };
            vp->commandHandleStarted = [&](int) { ++starts; return false; };
            Fluid::CommandHandle handle;
            handle.direction = {0, 0, 1};
            handle.factor = 1;
            auto press = [&] {
                vp->commandHandles = {handle};
                const QPoint grip = vp->commandHandlePixel(0).toPoint();
                const bool inside = vp->rect().contains(grip);
                QTest::mouseClick(vp, Qt::LeftButton, Qt::NoModifier, grip);
                vp->commandHandles.clear();
                QTest::mouseClick(vp, Qt::LeftButton, Qt::NoModifier, vp->rect().center());
                return inside;
            };
            const bool inside = press();
            const int hiddenPicks = picks, hiddenStarts = starts;
            const bool report = openTab("Report") && !vp->showingExportPreview();
            picks = starts = 0;
            const bool insideLive = press();
            check(inside && hiddenPicks == 0 && hiddenStarts == 0 && report && insideLive && picks >= 1 && starts == 1,
                  QString("a click under the preview leaves the hidden design alone (preview %1 picks %2 handles; design %3 picks %4 handles)")
                      .arg(hiddenPicks).arg(hiddenStarts).arg(picks).arg(starts));
            vp->designPicked = picked;
            vp->commandHandleStarted = started;
            vp->commandHandles = handles;
            check(openTab("Sequence") && (QTest::qWait(100), vp->showingExportPreview()), "the Sequence tab shows the frame again");
        }
        const QSize size0 = shell.size();
        const auto original = Theme::current();
        const QSize client(1440, 900);
        for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
            Theme::setOverride(scheme);
            Theme::apply(*qApp);
            QTest::qWait(250);
            const QString theme = scheme == Theme::Scheme::Dark ? "dark" : "light";
            for (const QSize &size : {client, QSize(1280, 800), QSize(1000, 768)}) {
                shell.setFixedSize(size);
                if (size == client) shell.resizeDocks({shell.designResultsDock}, {394}, Qt::Horizontal);
                // Every capture starts at the top of the dock (Folder first), as approved.
                if (QWidget *first = w("sequence_folder"))
                    for (QWidget *p = first->parentWidget(); p; p = p->parentWidget())
                        if (auto *area = qobject_cast<QScrollArea *>(p)) area->verticalScrollBar()->setValue(0);
                QTest::qWait(450);
                const QRectF legend = painted();
                const QString tag = QString("screen13-%1-%2").arg(theme).arg(size.width());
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
                const auto &ov = vp->exportPreviewOverlayState();
                check(image.size() == size && shell.workspace() == Shell::Workspace::Design && vp->showingExportPreview() &&
                          vp->exportPreviewChipText().contains("bubble_1.dmp") && ov.legend && !legend.isEmpty() &&
                          ov.legendNote.startsWith("Fixed across") && ov.centroids.size() == 1 && !ov.massCenter &&
                          label("sequence_massCenter").contains("density"),
                      tag + ": client " + QString("%1x%2").arg(image.width()).arg(image.height()) +
                          ", frame 2 chip, fixed legend, centroid marker, mass center unavailable");
                // Playback, frame table, mass-center reason and the viewer button reachable in the scrollable dock.
                bool reachable = true;
                QStringList unreachable;
                for (const char *name : {"sequence_table", "sequence_play", "sequence_position", "sequence_facetColour", "sequence_scale",
                                         "sequence_centroid", "sequence_massCenter", "sequence_openViewer"}) {
                    QWidget *x = w(name);
                    QScrollArea *area = nullptr;
                    for (QWidget *p = x ? x->parentWidget() : nullptr; p && !area; p = p->parentWidget()) area = qobject_cast<QScrollArea *>(p);
                    if (area) area->ensureWidgetVisible(x);
                    QTest::qWait(20);
                    const bool seen = x && x->isVisible() && !x->visibleRegion().isEmpty();
                    if (!seen) unreachable << name;
                    reachable = reachable && seen;
                }
                check(reachable, tag + ": table, playback, overlays, mass center and viewer button reachable" +
                                     (unreachable.isEmpty() ? QString() : " (not: " + unreachable.join(", ") + ")"));
                auto *t13 = qobject_cast<QTableWidget *>(w("sequence_table"));
                QTableWidgetItem *state3 = t13 && t13->rowCount() > 2 ? t13->item(2, t13->columnCount() - 1) : nullptr;
                check(t13 && t13->horizontalScrollBar()->maximum() == 0 && state3 && state3->text() == "Missing",
                      tag + ": frame table without horizontal scroll, State column shows Missing for frame 3");
            }
        }
        Theme::setOverride(original);
        Theme::apply(*qApp);
        shell.setMinimumSize(0, 0);
        shell.setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        shell.resize(size0);
        QTest::qWait(150);
    }

    // ---- 10. isolation: the live session is unchanged ----
    check(shell.engine->stateRevision == rev0 && shell.engine->stateGeneration == gen0,
          QString("live revision %1 and generation %2 unchanged").arg(shell.engine->stateRevision).arg(shell.engine->stateGeneration));
    check(shell.historyRecords.size() == history0, QString("History unchanged (%1 records)").arg(shell.historyRecords.size()));
    check(shell.loadedModelPath == model0, "loaded model unchanged: " + shell.loadedModelPath);
    check(dumpLive("live-after.dmp") && !hash0.isEmpty() && surfaceHash(out.filePath("live-after.dmp")) == hash0,
          "the live surface dumps identically after the sequence (SHA-256 " + QString::fromLatin1(hash0.left(16)) + "...)");
    // ---- 11. layout, and another design ----
    const bool open = openTab("Sequence");
    QTest::qWait(100);
    auto *list = w("sequence_table"), *play = w("sequence_play");   // the tab was rebuilt above
    check(open && list && play && list->mapTo(&shell, QPoint(0, list->height())).y() <= play->mapTo(&shell, QPoint()).y(),
          "the Play row is below the frame table");
    const QString empty = out.filePath("empty.evfd");
    QFile::remove(empty);
    QString why;
    const bool shown = vp->showingExportPreview();
    shell.confirmDiscard = [](const QString &) { return true; };
    check(shown && QFile::copy(":/tutorials/tank-form/empty.evfd", empty) && shell.openDesignFile(empty, &why) &&
              shell.runDesignAction("design.configure_tank") && waitFor([&] { return !vp->showingExportPreview(); }, 3000),
          "a form of another design shows that design, not the saved frame " + why);
    openTab("Report");
    QTest::qWait(50);

    log << (passed ? "RESULT PASS" : "RESULT FAIL") << Qt::endl;
    return passed ? 0 : 1;
}

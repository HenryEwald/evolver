// SE-FIT E3 (D-EXP-7): --verify-sequence DIR. Real window off the desktop,
// real engine on fe/cube.fe. Builds a sequence folder from the mound fixture
// (mound_075/090/120.dmp, a garbage mound_135.dmp and a copy mound_150.dmp),
// so the listing has a Missing frame (105) and a Malformed frame (135) in the
// middle. Drives the Results dock "Sequence" tab programmatically (button
// click(), combo activated, check box, table current cell); no global input.
// Checks listing order and states, that every frame is read in a separate
// engine that is closed afterwards, playback pauses at the gap and at the
// malformed frame, the read-only preview and its camera bounds (locked =
// union of ready frames, unlocked = the shown frame), and that the live
// session (revision, generation, History, loaded file, dumped surface) is
// unchanged.
#include "sequencepanel.h"
#include "../shell.h"
#include "../engine.h"
#include "../commandhistory.h"
#include "../viewport.h"
#include "../theme.h"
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

    // ---- 8. isolation: the live session is unchanged ----
    check(shell.engine->stateRevision == rev0 && shell.engine->stateGeneration == gen0,
          QString("live revision %1 and generation %2 unchanged").arg(shell.engine->stateRevision).arg(shell.engine->stateGeneration));
    check(shell.historyRecords.size() == history0, QString("History unchanged (%1 records)").arg(shell.historyRecords.size()));
    check(shell.loadedModelPath == model0, "loaded model unchanged: " + shell.loadedModelPath);
    check(dumpLive("live-after.dmp") && !hash0.isEmpty() && surfaceHash(out.filePath("live-after.dmp")) == hash0,
          "the live surface dumps identically after the sequence (SHA-256 " + QString::fromLatin1(hash0.left(16)) + "...)");
    openTab("Report");
    QTest::qWait(50);

    log << (passed ? "RESULT PASS" : "RESULT FAIL") << Qt::endl;
    return passed ? 0 : 1;
}

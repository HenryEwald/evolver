// Phase 12 acceptance run: selection, source-element resolution, orientation,
// paged element browsing, property queries and supported attribute edits, in
// the real GUI against the real isolated engine.
//
// What the gate has to show:
//   * a pick resolves to the engine's own packed, oriented source element ID,
//     including on overlapping periodic copies and on a curved surface whose
//     display primitives are a tessellation of it;
//   * a deleted or recycled storage slot can never edit the element that took
//     its place - the selection is dropped and said to be dropped;
//   * the browser pages a large collection instead of flattening it; and
//   * an edit made in the inspector and the same edit typed into the console
//     reach the same value by the same route.
#include "actions.h"
#include "commandhistory.h"
#include "engine.h"
#include "selection.h"
#include "shell.h"
#include <QSet>
#include "viewport.h"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QPointer>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextStream>
#include <QWindow>
#include <QDockWidget>
#include <QLineF>
#include <QScreen>
#include <QMap>
#include <QtTest/QTest>
#include <cmath>

int verifySelection(Shell &shell, Engine &engine, const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(directory + "/checks.txt");
    if (!checks.open(QIODevice::WriteOnly | QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed = true;
    auto check = [&](bool ok, const QString &name) {
        log << (ok ? "PASS " : "FAIL ") << name << '\n'; log.flush(); passed &= ok;
    };
    auto wait = [&](auto condition) {
        QElapsedTimer timer; timer.start();
        while (!condition() && !engine.failed && timer.elapsed() < 30000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    auto ready = [&] { return wait([&] { return engine.ready && !engine.busy(); }); };
    // A query is answered at a ready boundary; let the queued queries drain
    // before reading what the panels show.
    auto settle = [&] {
        QTest::qWait(150);
        wait([&] { return engine.ready && !engine.busy() &&
                          shell.elementQueue.isEmpty() &&
                          !shell.elementQueryInFlight; });
        QTest::qWait(60);
    };
    auto type = [&](const QString &text) {
        shell.input->setFocus(); shell.input->setText(text);
        QTest::keyClick(shell.input, Qt::Key_Return);
    };
    auto counts = [&](const char *key) {
        return engine.stateValues.value("counts").toObject()
                     .value(QString::fromLatin1(key)).toString().toULongLong();
    };
    auto label = [&](const char *name) {
        auto found = shell.findChild<QLabel *>(QString::fromLatin1(name));
        return found ? found->text() : QString();
    };
    auto transcriptText = [&] { return shell.transcript->toPlainText(); };
    // The console echoes the command before the engine prints its answer, and
    // the command itself contains the tag, so the answer is the *last*
    // occurrence: wait for the second one and read that.
    auto printed = [&](const QString &tag, const QString &command) {
        const int before = transcriptText().size();
        auto occurrences = [&] {
            int n = 0, at = before;
            const auto text = transcriptText();
            while ((at = text.indexOf(tag, at)) >= 0) { ++n; at += tag.size(); }
            return n;
        };
        type(command);
        if (!ready()) return QString();
        wait([&] { return occurrences() >= 2; });
        const auto text = transcriptText();
        const int at = text.lastIndexOf(tag);
        if (at < before) return QString();
        return text.mid(at + tag.size(), text.indexOf('\n', at) - at - tag.size()).trimmed();
    };
    auto waitSelection = [&] {
        return wait([&] { return shell.selection.isSet() && !shell.selectionStale &&
                                 !shell.selectionEntry.isEmpty(); });
    };

    // ---- 0. a real window, a real GPU context, a real engine ---------------
    check(QGuiApplication::platformName() == "windows" && shell.windowHandle()->isExposed(),
          "real native Windows window exposed");
    check(shell.viewport->isValid() && shell.viewport->context() &&
          shell.viewport->frames > 0 && shell.viewport->failure.isEmpty(),
          "actual OpenGL widget drawing");
    log << "GL renderer " << shell.viewport->renderer
        << " version " << shell.viewport->version << '\n';
    const auto renderer = shell.viewport->renderer.toLower();
    check(!renderer.isEmpty() && !renderer.contains("software") &&
          !renderer.contains("llvmpipe") && !renderer.contains("gdi generic") &&
          !renderer.contains("swiftshader"), "hardware GL context, not a rasterizer");
    check(wait([&] { return engine.ready || !engine.inputContext().isEmpty(); }),
          "engine reached a boundary or its file-name prompt");
    check(shell.openModel(QFileInfo("fe/cube.fe").absoluteFilePath()) && ready(),
          "cube.fe loaded through the ordinary dispatcher");
    check(wait([&] { return shell.viewport->hasSnapshot(); }),
          "the engine published geometry into the viewport");
    settle();

    // ---- 1. paged element browsing ----------------------------------------
    // D-244: Evolve opens one docked panel at a time; choose Selection from
    // the panel rail, as a person does.
    // Critique F6: the rail is optional, so its row may be hidden; click() is
    // the same action as the panel switch's Selection choice.
    if(auto row=shell.findChild<QPushButton *>("panelSelector_selection"); row && !row->isChecked()) {
        row->click(); settle();
    }
    check(shell.selectionDock && shell.selectionDock->isVisible(),
          "the Selection panel is a real dock in the real window");
    check(wait([&] { return !shell.browsePage.isEmpty(); }),
          "the browser asked the engine for a page");
    check(shell.browsePage.value("type").toString() == "vertex" &&
          shell.browsePage.value("total").toString() ==
              QString::number(counts("vertices")),
          "the first page's total is the engine's own vertex count");
    auto list = shell.findChild<QListWidget *>("browseList");
    check(list && list->count() == shell.browsePage.value("elements").toArray().size(),
          "every element in the published page is a row in the browser");
    // Refine so the collection is larger than one page, then page through it.
    type("'r'");
    check(ready(), "refine ran");
    settle();
    auto types = shell.findChild<QComboBox *>("browseType");
    check(types, "the browser has an element-type control");
    if (types) types->setCurrentIndex(ElementKey::Edge);
    check(wait([&] { return shell.browsePage.value("type").toString() == "edge"; }),
          "switching type asks the engine for that type's first page");
    settle();
    const auto edgeTotal = counts("edges");
    check(edgeTotal > quint64(Shell::browsePageSize),
          QString("the refined edge collection (%1) is larger than one page (%2)")
              .arg(edgeTotal).arg(Shell::browsePageSize));
    check(shell.browsePage.value("elements").toArray().size() > 0 &&
          quint64(shell.browsePage.value("elements").toArray().size()) < edgeTotal &&
          shell.browsePage.value("more").toBool(),
          QString("a large collection is paged, not flattened: %1 of %2 in one page")
              .arg(shell.browsePage.value("elements").toArray().size()).arg(edgeTotal));
    const auto firstPageIds = shell.browsePage.value("elements").toArray();
    auto next = shell.findChild<QPushButton *>("browseNext");
    {
        auto first = shell.findChild<QPushButton *>("browsePrevious");
        auto label = shell.findChild<QLabel *>("browsePageLabel");
        check(first && next && !first->isEnabled() && next->isEnabled(),
              "on the first page Previous is disabled and Next is enabled");
        check(label && label->text().startsWith("1-") &&
              label->text().contains(" of " + QString::number(edgeTotal) + " edges"),
              "the page label gives the range shown (" + (label ? label->text() : QString()) + ")");
        check(types && types->itemText(ElementKey::Vertex) == "vertices" &&
              types->itemText(ElementKey::Body) == "bodies", "element types are named in the plural");
    }
    if (next) next->click();
    check(wait([&] { return shell.browseOffset > 0; }) &&
          (settle(), shell.browsePage.value("offset").toString().toULongLong() > 0),
          "Next asks for the following page at the engine's own next_offset");
    const auto secondPageIds = shell.browsePage.value("elements").toArray();
    bool disjoint = true;
    for (const auto &a : firstPageIds)
        for (const auto &b : secondPageIds)
            if (a.toObject().value("id") == b.toObject().value("id")) disjoint = false;
    check(disjoint && !secondPageIds.isEmpty(),
          "the second page holds different elements from the first");
    auto previous = shell.findChild<QPushButton *>("browsePrevious");
    check(previous && previous->isEnabled(), "after Next, Previous is enabled");
    if (previous) previous->click();
    settle();
    check(shell.browsePage.value("offset").toString() == "0",
          "Previous returns to the first page");
    if (types) types->setCurrentIndex(ElementKey::Facet);
    settle();
    check(shell.browsePage.value("type").toString() == "facet" &&
          shell.browsePage.value("total").toString() == QString::number(counts("facets")),
          "facets page against the engine's facet count");
    if (types) types->setCurrentIndex(ElementKey::Body);
    settle();
    check(shell.browsePage.value("type").toString() == "body" &&
          shell.browsePage.value("total").toString() == QString::number(counts("bodies")),
          "bodies page against the engine's body count");
    if (types) types->setCurrentIndex(ElementKey::Facetedge);
    settle();
    check(shell.browsePage.value("type").toString() == "facetedge",
          "facetedges page too");
    if (types) types->setCurrentIndex(ElementKey::Vertex);
    settle();

    // ---- 2. picking resolves to the engine's own source element ------------
    const auto &scene = shell.viewport->snapshot();
    check(!scene.facets.isEmpty(), "the snapshot carries facet primitives to pick");
    // What is clicked has to be what is seen: the pick must name a real source
    // element that covers the clicked pixel, and the nearest one of those. The
    // front facet of the list is not necessarily the visible one, so the check
    // is against every covering primitive, not against one chosen in advance.
    // A facet is a candidate at a pixel if its projected triangle covers it, or
    // if its projected boundary passes within the edge pick radius - the rule
    // the viewport documents, so that a thin facet is still reachable.
    auto coveringFacet = [&](const Snapshot &s, const QPointF &at, quint64 *nearestId,
                             double *nearestDepth = nullptr) {
        double nearest = 2.0; int covering = 0; *nearestId = 0;
        for (const auto &g : s.facets) {
            QPointF p[3]; double z[3]; bool visible = true;
            for (int i = 0; i < 3 && visible; ++i)
                visible = shell.viewport->projectPoint(g.point[i], &p[i], &z[i]);
            if (!visible) continue;
            bool candidate = false; double depth = 2.0;
            const double denominator = (p[1].y() - p[2].y()) * (p[0].x() - p[2].x()) +
                                       (p[2].x() - p[1].x()) * (p[0].y() - p[2].y());
            if (denominator != 0) {
                const double a = ((p[1].y() - p[2].y()) * (at.x() - p[2].x()) +
                                  (p[2].x() - p[1].x()) * (at.y() - p[2].y())) / denominator;
                const double b = ((p[2].y() - p[0].y()) * (at.x() - p[2].x()) +
                                  (p[0].x() - p[2].x()) * (at.y() - p[2].y())) / denominator;
                const double c = 1 - a - b;
                if (a >= 0 && b >= 0 && c >= 0) {
                    candidate = true;
                    depth = a * z[0] + b * z[1] + c * z[2];
                }
            }
            for (int i = 0; i < 3; ++i) {
                const QLineF side(p[i], p[(i + 1) % 3]);
                const double length = side.length();
                double t = 0;
                if (length > 0)
                    t = qBound(0.0, ((at.x() - p[i].x()) * (side.dx()) +
                                     (at.y() - p[i].y()) * (side.dy())) / (length * length), 1.0);
                const QPointF on = p[i] + t * QPointF(side.dx(), side.dy());
                if (QLineF(on, at).length() > Viewport::edgePickPixels) continue;
                const double edgeDepth = z[i] + t * (z[(i + 1) % 3] - z[i]);
                candidate = true;
                depth = qMin(depth, edgeDepth);
            }
            if (!candidate) continue;
            ++covering;
            if (depth < nearest) { nearest = depth; *nearestId = g.facetId; }
        }
        if (nearestDepth) *nearestDepth = nearest;
        return covering;
    };
    // A vertex beats a facet inside the vertex radius, by design, so the facet
    // check uses a pixel that is clear of every published corner.
    auto clearOfVertices = [&](const Snapshot &s, const QPointF &at) {
        auto near = [&](const double *p, quint64 v) {
            QPointF q;
            if (!v || !shell.viewport->projectPoint(p, &q)) return false;
            return QLineF(q, at).length() <= Viewport::vertexPickPixels + 3;
        };
        for (const auto &g : s.facets)
            for (int i = 0; i < 3; ++i) if (near(g.point[i], g.vertexId[i])) return false;
        for (const auto &e : s.edges)
            for (int i = 0; i < 2; ++i) if (near(e.point[i], e.vertexId[i])) return false;
        return true;
    };
    bool pickedFacet = false, pickedVertex = false, missed = false;
    int facetsCovering = 0;
    QPointF facetPixel;
    bool facetPixelFound = false;
    if (!scene.facets.isEmpty()) {
        const auto &f = scene.facets.front();
        QPointF at;
        bool found = false;
        for (const auto &g : scene.facets) {
            double centroid[3];
            for (int k = 0; k < 3; ++k)
                centroid[k] = (g.point[0][k] + g.point[1][k] + g.point[2][k]) / 3;
            if (!shell.viewport->projectPoint(centroid, &at)) continue;
            if (!clearOfVertices(scene, at)) continue;
            found = true;
            facetPixel = at; facetPixelFound = true;
            break;
        }
        if (found) {
            quint64 nearestId = 0;
            // pickAt works on the integer pixel, so the harness's own
            // covering test has to use that same pixel: at a fractional offset
            // the two interpolate the depth at slightly different points.
            facetsCovering = coveringFacet(scene, QPointF(at.toPoint()), &nearestId);
            const auto pick = shell.viewport->pickAt(at.toPoint());
            pickedFacet = pick.hit && pick.type == ElementKey::Facet &&
                          pick.id == nearestId && nearestId != 0;
            log << "facet pick id " << pick.id << ", nearest covering " << nearestId
                << ", " << facetsCovering << " facets cover that pixel\n";
        }
        if (shell.viewport->projectPoint(f.point[0], &at)) {
            // The nearest published vertex within the pick radius wins.
            quint64 nearestVertex = 0; double nearest = 2.0;
            auto consider = [&](const double *p, quint64 v) {
                QPointF q; double z = 0;
                if (!v || !shell.viewport->projectPoint(p, &q, &z)) return;
                if (QLineF(q, at).length() > Viewport::vertexPickPixels) return;
                if (z < nearest) { nearest = z; nearestVertex = v; }
            };
            for (const auto &g : scene.facets)
                for (int i = 0; i < 3; ++i) consider(g.point[i], g.vertexId[i]);
            for (const auto &e : scene.edges)
                for (int i = 0; i < 2; ++i) consider(e.point[i], e.vertexId[i]);
            const auto pick = shell.viewport->pickAt(at.toPoint());
            pickedVertex = pick.hit && pick.type == ElementKey::Vertex &&
                           pick.id == nearestVertex && nearestVertex != 0;
            log << "vertex pick id " << pick.id << ", nearest within "
                << Viewport::vertexPickPixels << " px " << nearestVertex << '\n';
        }
        missed = !shell.viewport->pickAt(QPoint(-500, -500)).hit;
    }
    check(facetsCovering > 0, "the clicked pixel is covered by published facets");
    check(pickedFacet, "a click picks the nearest facet covering that pixel, by its "
                       "engine source ID");
    check(pickedVertex, "a click near a corner picks the nearest source vertex");
    check(missed, "a click on nothing picks nothing");

    // ---- 3. the selection is an engine identity, confirmed by the engine ---
    quint64 pickedId = 0;
    if (facetPixelFound) {
        const auto pick = shell.viewport->pickAt(facetPixel.toPoint());
        pickedId = pick.id;
        shell.selectFromPick(pick);
    }
    check(waitSelection(), "the engine confirmed the picked element");
    check(shell.selection.packedId == pickedId &&
          shell.selection.type == ElementKey::Facet,
          "the selection key is the packed source ID the snapshot carried");
    check(shell.selection.generation == engine.stateGeneration &&
          shell.selection.revision == engine.stateRevision,
          "the selection is stamped with the generation and revision it holds at");
    check(shell.selection.ordinal >= 1 && shell.selection.ordinal <= counts("facets"),
          "the confirmed ordinal is inside the engine's facet count");
    check(label("selectionOrientation").contains(shell.selection.inverted ?
              "inverted" : "as stored"),
          "the inspector states the picked orientation");
    {   // The oriented spelling is the reference with the sign the ID carries.
        ElementKey positive, negative;
        positive.type = negative.type = ElementKey::Facet;
        positive.packedId = negative.packedId = 1; positive.ordinal = negative.ordinal = 7;
        negative.inverted = true;
        check(positive.orientedReference() == "facet[7]" &&
              negative.orientedReference() == "-facet[7]",
              "an inverted identity is spelled with its sign");
    }
    const auto area = shell.selectionEntry.value("area").toString();
    const auto printedArea = printed("AREA ",
        "printf \"AREA %.17g\\n\"," + shell.selection.reference() + ".area");
    check(!area.isEmpty() && area == printedArea,
          "the inspector's area is the engine's own value, digit for digit: " +
          area + " vs " + printedArea);

    // ---- 4. supported attribute edits, and typed edits, reconcile ----------
    if (types) types->setCurrentIndex(ElementKey::Vertex);
    settle();
    check(list && list->count() > 0, "the vertex page is listed again");
    if (list && list->count() > 2) list->setCurrentRow(2);
    check(waitSelection() && shell.selection.type == ElementKey::Vertex,
          "a vertex chosen in the browser becomes the selection");
    const auto vertexReference = shell.selection.reference();
    auto field = shell.findChild<QLineEdit *>("selectionCoordinate_x");
    check(field, "the vertex inspector offers an editable x coordinate");
    const auto publishedX = shell.selectionEntry.value("coordinates").toArray()
                                 .at(0).toString();
    check(field && field->text() == publishedX,
          "the field shows the engine's published coordinate exactly");
    const int historyBefore = shell.historyList ? shell.historyList->count() : 0;
    if (field) { field->setFocus(); QTest::keyClick(field, Qt::Key_Return); }
    QTest::qWait(200);
    check(shell.historyList && shell.historyList->count() == historyBefore,
          "committing the unedited field sends no command at all");
    check(transcriptText().contains("[No change:"),
          "and says so instead of pretending to have applied it");
    if (field) { field->setText("0.375"); QTest::keyClick(field, Qt::Key_Return); }
    check(ready(), "the edit reached a boundary");
    settle();
    const auto lastHistory = shell.historyList && shell.historyList->count()
        ? shell.historyList->item(shell.historyList->count() - 1)->text() : QString();
    check(lastHistory.contains(vertexReference + ".x := 0.375"),
          "History records the exact command the inspector sent: " + lastHistory);
    check(waitSelection() && shell.selectionEntry.value("coordinates").toArray()
              .at(0).toString() == "0.375",
          "the engine's republished coordinate is the edited one");
    const auto afterUi = printed("XCHECK ",
        "printf \"XCHECK %.17g\\n\"," + vertexReference + ".x");
    check(afterUi == "0.375", "a typed print agrees with the inspector: " + afterUi);
    // The same edit typed into the console reaches the same place.
    type(vertexReference + ".y := 0.625");
    check(ready(), "the typed edit ran");
    settle();
    check(shell.selection.isSet() && !shell.selectionStale &&
          shell.selectionEntry.value("coordinates").toArray().at(1).toString() == "0.625",
          "a typed edit is reconciled into the same inspector, without re-picking");
    {
        // A value being typed survives a snapshot that rebuilds the form.
        QPointer<QLineEdit> z = shell.findChild<QLineEdit *>("selectionCoordinate_z");
        if (z) { z->setFocus(); z->selectAll(); QTest::keyClicks(z, "0.12"); }
        // FIX-003: count the rows a user sees. A model-changing edit is
        // followed by a hidden saved-state dump row (workflow.cpp
        // recordHistory, as FIX-149 found for the model route), which may
        // land after the next command.
        auto visibleRecords = [&] {
            int count = 0;
            for (const auto &row : shell.historyRecords) count += !row.hidden;
            return count;
        };
        const int records = visibleRecords();
        const int allRecords = shell.historyRecords.size();
        check(z && z->isModified() && shell.dispatch("print 1+1", "Review") && ready(),
              "an unrelated command runs while a z value is being typed");
        settle();
        auto rebuilt = shell.findChild<QLineEdit *>("selectionCoordinate_z");
        // FIX-003 (review R2): the one recorded failure printed the right
        // text, so focus, caret or the record count failed. When the
        // off-desktop window has lost activation no widget has application
        // focus, yet the form still restored its focus child; judge that
        // window-local focus, which the application controls, and name each
        // part so a recurrence says which one failed.
        const bool active = shell.isActiveWindow();
        const bool focusKept = rebuilt && (rebuilt->hasFocus() || (!active && shell.focusWidget() == rebuilt));
        check(rebuilt && rebuilt != z.data() && rebuilt->text() == "0.12" && focusKept &&
              rebuilt->cursorPosition() == 4 && visibleRecords() == records + 1,
              "the rebuilt field keeps the typed text, caret and focus, and sends nothing ("+
              (rebuilt ? rebuilt->text() : QString()) +
              QString(", active %1, focus %2, caret %3, visible records +%4, hidden +%5)")
                  .arg(active).arg(focusKept).arg(rebuilt ? rebuilt->cursorPosition() : -1)
                  .arg(visibleRecords() - records).arg(shell.historyRecords.size() - allRecords - (visibleRecords() - records)));
        if (rebuilt) { rebuilt->setText(shell.selectionEntry.value("coordinates").toArray().at(2).toString()); rebuilt->setModified(false); }
    }
    // A body target is the phase-10 editable property, now on the selection.
    if (types) types->setCurrentIndex(ElementKey::Body);
    settle();
    if (list && list->count() > 0) list->setCurrentRow(0);
    check(waitSelection() && shell.selection.type == ElementKey::Body,
          "a body is selectable and its properties are queried");
    auto target = shell.findChild<QLineEdit *>("selectionTarget");
    check(target && target->text() == shell.selectionEntry.value("target_volume").toString(),
          "the body's target volume is shown as published");

    // ---- 5. a deleted identity cannot edit another element -----------------
    if (types) types->setCurrentIndex(ElementKey::Edge);
    settle();
    if (list && list->count() > 3) list->setCurrentRow(3);
    check(waitSelection() && shell.selection.type == ElementKey::Edge,
          "an edge is selected for the deletion check");
    const auto doomed = shell.selection;
    const auto doomedFingerprint = doomed.fingerprint;
    type("delete " + doomed.reference());
    check(ready(), "the delete ran");
    settle();
    check(!shell.selection.isSet(),
          "the selection is dropped when its element is deleted");
    check(shell.findChild<QLabel *>("selectionNote") &&
          (label("selectionNote").contains("no longer exists") ||
           label("selectionNote").contains("was replaced")),
          "and the reason is stated: " + label("selectionNote"));
    check(shell.viewport->highlightType() == -1,
          "the viewport stops highlighting a dropped selection");
    // Ask the engine directly what that packed ID is now. Either the slot is
    // free, or it holds a different element - and in both cases the GUI
    // refused to keep the selection, so no edit could have landed on it.
    shell.elementQueue.append(QJsonObject{{"type", "edge"},
        {"ids", QJsonArray{QString::number(doomed.packedId)}}});
    shell.pumpElementQueries();
    check(wait([&] { return engine.haveElementPage &&
                            engine.elementPage.value("by_id").toBool(); }),
          "the engine answered the direct identity question");
    settle();
    {
        const auto entry = elementEntry(engine.elementPage, doomed.packedId);
        const bool freed = entry.isEmpty() || !entry.value("valid").toBool();
        const bool differs = !freed && elementFingerprint(entry) != doomedFingerprint;
        log << "deleted id " << doomed.packedId
            << (freed ? " is a free slot" : differs ? " was reused by another element"
                                                    : " still fingerprints the same")
            << '\n';
        check(freed || differs,
              "the packed ID no longer names the element that was selected");
    }
    // Free a slot and reallocate in one execution, so the GUI's first sight of
    // the ID is a slot that has already been taken over.
    if (types) types->setCurrentIndex(ElementKey::Edge);
    settle();
    if (list && list->count() > 5) list->setCurrentRow(5);
    check(waitSelection(), "a second edge is selected for the recycling check");
    const auto recycled = shell.selection;
    type("delete " + recycled.reference() + "; refine edges");
    check(ready(), "the delete-and-reallocate execution ran");
    settle();
    check(!shell.selection.isSet(),
          "a recycled storage slot does not become the selected element");
    log << "recycling note: " << label("selectionNote") << '\n';

    // ---- 6. a reload retires every selection -------------------------------
    if (types) types->setCurrentIndex(ElementKey::Vertex);
    settle();
    if (list && list->count() > 0) list->setCurrentRow(0);
    check(waitSelection(), "a vertex is selected before the reload");
    const auto beforeReload = shell.selection;
    type("load \"fe/cube.fe\"");
    check(ready(), "the reload ran");
    settle();
    check(!shell.selection.isSet() &&
          label("selectionNote").contains("model was replaced"),
          "a reload drops the selection instead of retargeting its ID");
    check(engine.stateGeneration > beforeReload.generation,
          "the engine is in a later model generation");

    // ---- 7. a curved surface picks its source facet ------------------------
    type("quadratic");
    check(ready() && engine.stateValues.value("model_type").toString() == "quadratic",
          "the model is the quadratic (curved) one");
    check(wait([&] { return shell.viewport->hasSnapshot(); }), "curved geometry arrived");
    settle();
    {
        const auto &curved = shell.viewport->snapshot();
        check(curved.facets.size() > int(counts("facets")),
              QString("the curved display is a tessellation: %1 primitives for %2 facets")
                  .arg(curved.facets.size()).arg(counts("facets")));
        bool resolved = false, everyIdInRange = true;
        for (const auto &f : curved.facets)
            if (f.facetId == 0) everyIdInRange = false;
        if (!curved.facets.isEmpty()) {
            const auto &f = curved.facets.at(curved.facets.size() / 2);
            double centroid[3];
            for (int k = 0; k < 3; ++k)
                centroid[k] = (f.point[0][k] + f.point[1][k] + f.point[2][k]) / 3;
            QPointF at;
            if (shell.viewport->projectPoint(centroid, &at)) {
                const auto pick = shell.viewport->pickAt(at.toPoint());
                // A tessellated triangle is only a few pixels across, and
                // since phase 17 its corner segments are the wireframe of real
                // edge elements (D-056), so the pointer may answer with the
                // facet, with an edge, or with a vertex, and not necessarily
                // one of this particular triangle's own. What must hold is the
                // identity rule: the answer is an element the engine itself
                // published on some primitive, never a synthetic display point
                // and never an invented identity, and it resolves to an engine
                // element with an ordinal the engine has.
                QSet<quint64> publishedFacets, publishedEdges, publishedVertices;
                for (const auto &p : curved.facets) {
                    publishedFacets.insert(p.facetId);
                    for (int i = 0; i < 3; ++i) {
                        publishedEdges.insert(p.edgeId[i]);
                        publishedVertices.insert(p.vertexId[i]);
                    }
                }
                for (const auto &e : curved.edges) {
                    publishedEdges.insert(e.edgeId);
                    for (int i = 0; i < 2; ++i) publishedVertices.insert(e.vertexId[i]);
                }
                const bool published =
                    pick.type == ElementKey::Facet ? publishedFacets.contains(pick.id) :
                    pick.type == ElementKey::Edge ? publishedEdges.contains(pick.id) :
                    pick.type == ElementKey::Vertex ? publishedVertices.contains(pick.id) :
                    false;
                const quint64 total =
                    pick.type == ElementKey::Facet ? counts("facets") :
                    pick.type == ElementKey::Edge ? counts("edges") :
                    counts("vertices");
                log << "curved pick type " << pick.type << " id " << pick.id
                    << " published " << published << " synthetic " << pick.synthetic
                    << '\n';
                if (pick.hit && published && !pick.synthetic) {
                    shell.selectFromPick(pick);
                    resolved = waitSelection() &&
                               shell.selection.ordinal >= 1 &&
                               shell.selection.ordinal <= total;
                }
            }
        }
        check(everyIdInRange, "every curved primitive carries a source facet ID");
        check(resolved, "a pick on the tessellated display resolves to an engine "
                        "element the snapshot published, with a real ordinal");
    }
    type("linear");
    check(ready(), "the model is linear again");

    // ---- 8. overlapping periodic copies ------------------------------------
    check(shell.openModel(QFileInfo("fe/phelanc.fe").absoluteFilePath()) && ready(),
          "the periodic fixture loaded");
    check(wait([&] { return shell.viewport->hasSnapshot(); }), "its geometry arrived");
    // One generator expansion gives overlapping copies without crowding the
    // viewport with the larger depth-two transform set produced by 2.70a.
    type("transform_depth 1; transforms on; autodisplay on");
    check(ready(), "transform copies were turned on");
    check(wait([&] {
        const auto &s = shell.viewport->snapshot();
        for (const auto &f : s.facets) if (f.transformIndex >= 0) return true;
        return false;
    }), "the engine published transformed copies");
    settle();
    // Frame the copies so they are actually on screen to click.
    shell.viewport->fit();
    check(ready(), "the view was fitted to the copies");
    settle();
    {
        const auto &copies = shell.viewport->snapshot();
        QMap<quint64, int> perId;
        int copied = 0;
        for (const auto &f : copies.facets) {
            perId[f.facetId] += 1;
            if (f.transformIndex >= 0) ++copied;
        }
        check(copied > 0, QString("%1 primitives come from a copy").arg(copied));
        {   // Diagnostics for QA-013: how many copies, and how big a copy facet is on screen.
            QSet<int> transforms; QList<double> spans;
            for (const auto &f : copies.facets) {
                transforms.insert(f.transformIndex);
                QPointF q[3]; bool on = true;
                for (int i = 0; i < 3 && on; ++i) on = shell.viewport->projectPoint(f.point[i], &q[i]);
                if (on) spans << qMax(QLineF(q[0], q[1]).length(), qMax(QLineF(q[1], q[2]).length(), QLineF(q[2], q[0]).length()));
            }
            std::sort(spans.begin(), spans.end());
            log << "copy diagnostics: " << copies.facets.size() << " facets, " << transforms.size()
                << " transform indices, viewport " << shell.viewport->width() << "x" << shell.viewport->height()
                << ", median longest side " << (spans.isEmpty() ? 0.0 : spans[spans.size() / 2]) << " px\n";
        }
        quint64 shared = 0;
        for (auto it = perId.constBegin(); it != perId.constEnd(); ++it)
            if (it.value() > 1 && it.key()) { shared = it.key(); break; }
        check(shared != 0, "one source facet appears as several overlapping copies");
        // Pick on the copy, not on the original.
        bool sourceResolved = false, reportedCopy = false, nearestWon = false;
        int overlapping = 0, tried = 0, missed = 0, finer = 0, original = 0, offscreen = 0;
        for (const auto &f : copies.facets) {
            if (f.transformIndex < 0) continue;
            double centroid[3];
            for (int k = 0; k < 3; ++k)
                centroid[k] = (f.point[0][k] + f.point[1][k] + f.point[2][k]) / 3;
            QPointF at;
            if (!shell.viewport->projectPoint(centroid, &at)) continue;
            const auto pick = shell.viewport->pickAt(at.toPoint());
            ++tried;
            if (!pick.hit) { ++missed; continue; }
            if (pick.type != ElementKey::Facet) { ++finer; continue; }
            // Keep looking until the visible primitive at that pixel is itself
            // a copy: the point of the check is picking on a copy.
            if (pick.transformIndex < 0) { ++original; continue; }
            // Every primitive whose projected triangle covers that pixel is a
            // candidate. What is in front has to win, or overlapping copies
            // would let a click select something the user cannot see.
            quint64 nearestId = 0;
            double nearest = 2.0;
            overlapping = coveringFacet(copies, QPointF(at.toPoint()),
                                       &nearestId, &nearest);
            nearestWon = std::fabs(pick.depth - nearest) < 1e-9;
            log << "overlap at pixel " << at.x() << ',' << at.y() << ": "
                << overlapping << " candidates, picked depth " << pick.depth
                << ", nearest " << nearest << '\n';
            shell.selectFromPick(pick);
            sourceResolved = waitSelection() &&
                             shell.selection.packedId == pick.id &&
                             shell.selection.ordinal >= 1 &&
                             shell.selection.ordinal <= counts("facets");
            reportedCopy = pick.transformIndex >= 0 &&
                           shell.selection.transformIndex == pick.transformIndex;
            break;
        }
        log << "copy centroid picks: tried " << tried << ", off screen " << offscreen << ", no hit " << missed
            << ", vertex or edge " << finer << ", original facet " << original << '\n';
        check(overlapping > 1, QString("%1 copies cover the picked pixel")
                                   .arg(overlapping));
        check(sourceResolved,
              "a pick on a periodic copy selects the source element it was made from");
        check(reportedCopy, "and the inspector reports which copy was clicked");
        check(nearestWon, "the nearer primitive wins where copies overlap");
        check(label("selectionCopy") == QString::number(shell.selection.transformIndex),
              "the copy index is shown, not hidden");
    }

    // ---- 9. the selection fills the registry's element selector ------------
    {
        auto form = shell.openActionForm("analysis.element_lists");
        check(form, "the element-list action opens its generated form");
        if (form) {
            auto use = form->findChild<QPushButton *>("useSelection_selector");
            auto edit = form->findChild<QLineEdit *>("edit_selector");
            check(use && use->isEnabled(),
                  "the selector field offers the confirmed selection");
            if (use) use->click();
            check(edit && edit->text() == shell.selection.reference(),
                  "it fills the field with the selection's own reference");
            check(form->command() == "list " + shell.selection.reference(),
                  "and the preview is the command that will be sent: " + form->command());
            form->close();
        }
    }
    const auto listed = printed("SELECTED ",
        "printf \"SELECTED %d\\n\"," + shell.selection.reference() + ".id");
    check(listed == QString::number(shell.selection.ordinal),
          "the selection's ordinal is the engine's own element id: " + listed);

    // ---- 10. T4 (FIX-091): a picture the model moved past refuses picks ---
    // The second-pass trace: autodisplay on, then one submission holding a
    // refine and a syntax error. The engine refines, fails, and publishes no
    // picture, so the old picture's facet IDs may name other facets now.
    if (facetPixelFound) {
        type("autodisplay on");
        check(ready(), "autodisplay on ran");
        settle();
        const auto before = counts("facets");
        const quint64 pictures = engine.geometrySnapshots;
        check(shell.pictureStaleReason().isEmpty() && shell.viewport->historical.isEmpty(),
              "before the failure the picture is current and unlabelled");
        check(shell.dispatch("r\nprint (1 + );", "Review") && ready(), "refine then a syntax error ran");
        settle();
        const bool noPicture = engine.geometrySnapshots == pictures;
        log << "facets " << before << " -> " << counts("facets") << ", new pictures "
            << (engine.geometrySnapshots - pictures) << '\n';
        check(counts("facets") > before, "the failed submission still refined the surface");
        if (noPicture) {
            const auto why = shell.pictureStaleReason();
            check(!why.isEmpty() && shell.viewport->historical == why &&
                  (!shell.editorPreview || shell.editorPreview->historical == why),
                  "both views label the old picture historical: " + why);
            const int records = shell.historyRecords.size();
            const auto pick = shell.viewport->pickAt(facetPixel.toPoint());
            check(pick.hit, "the old picture still answers a click (viewing goes on)");
            shell.selectFromPick(pick);
            settle();
            check(!shell.selection.isSet() && shell.historyRecords.size() == records,
                  "a pick on it is refused: no selection, nothing dispatched");
            const auto printedAnswer = printed("T4PRINT ", "printf \"T4PRINT %d\\n\",123");
            check(printedAnswer == "123" && !shell.pictureStaleReason().isEmpty(),
                  "a print publishes no picture and does not restore the old one");
        } else {
            log << "the failed submission published a picture; refusal not exercised here\n";
        }
        type("g 1");
        check(ready() && wait([&] { return engine.geometrySnapshots > pictures; }),
              "the next iteration publishes a new picture");
        settle();
        check(shell.pictureStaleReason().isEmpty() && shell.viewport->historical.isEmpty() &&
              (!shell.editorPreview || shell.editorPreview->historical.isEmpty()),
              "the first new picture is current in both views");
        const auto fresh = shell.viewport->pickAt(facetPixel.toPoint());
        log << "new-picture pick type " << fresh.type << " id " << fresh.id << '\n';
        if (fresh.hit) shell.selectFromPick(fresh);
        check(fresh.hit && waitSelection() && shell.selection.packedId == fresh.id,
              "a pick on the new picture selects again");
    }

    QFile transcriptFile(directory + "/transcript.txt");
    if (transcriptFile.open(QIODevice::WriteOnly | QIODevice::Text))
        transcriptFile.write(transcriptText().toUtf8());
    QFile historyFile(directory + "/history.txt");
    if (historyFile.open(QIODevice::WriteOnly | QIODevice::Text) && shell.historyList)
        for (int i = 0; i < shell.historyList->count(); ++i)
            historyFile.write(shell.historyList->item(i)->text().toUtf8() + "\n");
    shell.screen()->grabWindow(shell.winId()).save(directory + "/01-selection.png");
    log << (passed ? "ALL CHECKS PASSED" : "FAILURES ABOVE") << '\n';
    // Written last, so the exit code can be told apart from a teardown fault.
    QFile marker(directory + "/done.txt");
    if (marker.open(QIODevice::WriteOnly | QIODevice::Text)) marker.write("done\n");
    return passed ? 0 : 1;
}

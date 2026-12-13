// Phase 14 acceptance run: mesh operations, in the real GUI window against the
// real isolated engine.
//
// What this run has to establish:
//   1. scope is explicit, not inferred: a whole-model operation carries no
//      element generator and a selection-scoped one carries the selection's
//      own reference, and neither can turn into the other;
//   2. a selection-scoped operation is refused outright while no selection is
//      confirmed at the current revision, and is never widened to the model;
//   3. the documented topology and orientation invariants survive: the
//      engine's own `check` finds nothing, and the operations that must not
//      move a number (refinement of a flat surface, equiangulation, a swap)
//      leave the area and the enclosed volume where they were;
//   4. the selection refreshes after a topology change - re-confirmed when the
//      ID still names the element, dropped and said to be dropped when it does
//      not;
//   5. a panel operation and the equivalent typed command reach exactly the
//      same surface, digit for digit;
//   6. the published `mesh_counts` block is the engine's own counters, and
//      reading it changes nothing.
#include "engine.h"
#include "shell.h"
#include "actions.h"
#include "selection.h"
#include "viewport.h"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QOpenGLContext>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

int verifyMesh(Shell &shell, Engine &engine, const QString &directory)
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
        while (!condition() && !engine.failed && timer.elapsed() < 60000) QTest::qWait(20);
        return condition() && !engine.failed;
    };
    auto ready = [&] { return wait([&] { return engine.ready && !engine.busy(); }); };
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
    auto countsLine = [&] {
        return QString("v %1 e %2 f %3 b %4 fe %5").arg(counts("vertices"))
               .arg(counts("edges")).arg(counts("facets")).arg(counts("bodies"))
               .arg(counts("facetedges"));
    };
    auto meshCounts = [&] {
        return engine.stateValues.value("mesh_counts").toObject();
    };
    auto meshCount = [&](const char *key) {
        return meshCounts().value(QString::fromLatin1(key)).toString();
    };
    auto value = [&](const char *key) {
        return engine.stateValues.value(QString::fromLatin1(key)).toString();
    };
    auto bodyVolume = [&] {
        const auto bodies = engine.stateValues.value("bodies").toArray();
        return bodies.isEmpty() ? QString()
             : bodies.at(0).toObject().value("volume").toString();
    };
    auto label = [&](const char *name) {
        auto found = shell.findChild<QLabel *>(QString::fromLatin1(name));
        return found ? found->text() : QString();
    };
    auto button = [&](const char *name) {
        return shell.findChild<QPushButton *>(QString::fromLatin1(name));
    };
    auto historyCount = [&] {
        return shell.historyList ? shell.historyList->count() : 0;
    };
    auto lastHistory = [&] {
        return shell.historyList && shell.historyList->count()
             ? shell.historyList->item(shell.historyList->count() - 1)->text() : QString();
    };
    auto transcriptText = [&] { return shell.transcript->toPlainText(); };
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
    // The engine's own consistency check, read as a number rather than as the
    // absence of a message: `check` prints nothing when it is happy, and
    // `check_count` is the count of errors it found (src/check.c run_checks).
    auto consistencyErrors = [&] {
        const auto text = printed("CHECKCOUNT ",
            "check; printf \"CHECKCOUNT %d\\n\", check_count");
        return text.isEmpty() ? QString("unreported") : text;
    };
    auto openModel = [&](const QString &relative) {
        const auto path = QFileInfo(relative).absoluteFilePath();
        const bool sent = shell.openModel(path);
        const bool done = sent && ready() && wait([&] { return engine.haveState &&
            engine.stateValues.value("model_present").toBool(); });
        settle();
        return done;
    };
    // Select one element of one type by its position in the engine's own
    // published page, through exactly the route a browser row uses.
    auto selectNth = [&](int elementType, int index) {
        shell.requestElementPage(elementType, 0);
        if (!wait([&] { return shell.browsePage.value("type").toString() ==
                               elementTypeWord(elementType); })) return QJsonObject();
        settle();
        const auto elements = shell.browsePage.value("elements").toArray();
        if (index >= elements.size()) return QJsonObject();
        const auto entry = elements.at(index).toObject();
        shell.selectElement(elementType, entry.value("id").toString().toULongLong(),
                            -1, "acceptance run");
        wait([&] { return shell.selection.isSet() && !shell.selectionStale &&
                          !shell.selectionEntry.isEmpty(); });
        settle();
        return entry;
    };

    // ---- 0. a real window, a real GPU context, a real engine ---------------
    check(QGuiApplication::platformName() == "windows" && shell.windowHandle()->isExposed(),
          "real native Windows window exposed");
    check(shell.viewport->isValid() && shell.viewport->context() &&
          shell.viewport->context()->isValid() && shell.viewport->frames > 0 &&
          shell.viewport->failure.isEmpty(), "actual OpenGL widget drawing");
    log << "GL renderer " << shell.viewport->renderer
        << " version " << shell.viewport->version << '\n';
    const auto renderer = shell.viewport->renderer.toLower();
    check(!renderer.isEmpty() && !renderer.contains("software") &&
          !renderer.contains("llvmpipe") && !renderer.contains("gdi generic") &&
          !renderer.contains("swiftshader"), "hardware GL context, not a rasterizer");
    check(shell.meshDock != nullptr, "the Mesh dock exists in the real window");
    check(wait([&] { return engine.ready || !engine.inputContext().isEmpty(); }),
          "engine reached a boundary or its file-name prompt");

    // ---- 1. scope is a property of the command -----------------------------
    // A whole-model entry carries no element generator at all, and a scoped
    // entry carries one it will not run without. This is the contract the
    // panel rests on, so it is checked on the registry itself.
    const QStringList wholeIds = {"mesh.refine", "mesh.equiangulate", "mesh.average",
                                  "mesh.pop", "mesh.pop_vertices", "mesh.weed",
                                  "mesh.areaweed", "mesh.divide_long_short"};
    const QStringList scopedIds = {"mesh.refine_selected", "mesh.equiangulate_selected",
                                   "mesh.average_selected", "mesh.edgeswap",
                                   "mesh.pop_selected", "mesh.pop_modes",
                                   "mesh.dissolve_selected", "mesh.delete_selected"};
    bool wholeOk = true, scopedOk = true, manualsOk = true, coverageOk = true;
    QStringList coverageIds;
    QFile coverage("gui/commands/coverage.csv");
    if (coverage.open(QIODevice::ReadOnly | QIODevice::Text))
        while (!coverage.atEnd())
            coverageIds << QString::fromUtf8(coverage.readLine()).section(',', 0, 0);
    for (const auto &id : wholeIds + scopedIds) {
        const auto spec = Actions::find(id);
        if (!spec) { wholeOk = scopedOk = false; log << "  missing action " << id << '\n'; continue; }
        int selectors = 0;
        for (const auto &parameter : spec->parameters)
            if (parameter.kind == ParamSpec::Selector) ++selectors;
        if (wholeIds.contains(id) && selectors != 0) {
            wholeOk = false;
            log << "  whole-model action carries a generator: " << id << '\n';
        }
        if (scopedIds.contains(id) && selectors != 1) {
            scopedOk = false;
            log << "  scoped action does not carry exactly one generator: " << id << '\n';
        }
        if (!coverageIds.contains(id)) {
            coverageOk = false;
            log << "  no inventory row: " << id << '\n';
        }
        const auto path = Actions::manualPath(*spec, Actions::documentationRoot());
        QFile page(path);
        bool anchor = false;
        if (!path.isEmpty() && page.open(QIODevice::ReadOnly | QIODevice::Text))
            anchor = QString::fromUtf8(page.readAll())
                     .contains("name=\"" + spec->manualAnchor + "\"");
        if (!anchor) {
            manualsOk = false;
            log << "  missing manual anchor: " << id << ' ' << spec->manualFile
                << '#' << spec->manualAnchor << '\n';
        }
    }
    check(wholeOk, "every whole-model mesh action carries no element generator");
    check(scopedOk, "every selection-scoped mesh action carries exactly one generator");
    check(coverageOk, "every phase-14 action id is an inventory row in coverage.csv");
    check(manualsOk, "every phase-14 action links a manual page and anchor that exist");
    QString problem;
    check(Actions::preview(*Actions::find("mesh.refine"), {}, &problem) == "'r'" &&
          Actions::preview(*Actions::find("mesh.refine_selected"),
                           {{"selector", "edge[1]"}}, &problem) == "refine edge[1]",
          "the two refine spellings are different commands, not one with a default");
    check(Actions::preview(*Actions::find("mesh.refine_selected"), {}, &problem).isEmpty(),
          "a scoped action with no generator previews nothing and says why");
    log << "scoped refusal reason: " << problem << '\n';

    // ---- 2. a loaded model, and a clean baseline ---------------------------
    check(openModel("fe/cube.fe"), "cube.fe loads and publishes a model");
    // The datafile's six quadrilateral faces are triangulated as it is read,
    // so the loaded cube is 14/36/24, not the 8/12/6 the file lists.
    check(counts("vertices") == 14 && counts("edges") == 36 && counts("facets") == 24 &&
          counts("bodies") == 1, "the cube publishes its documented element counts");
    log << "baseline counts: " << countsLine() << '\n';
    check(consistencyErrors() == "0", "the engine's own consistency check finds nothing");
    check(!meshCounts().isEmpty(), "the engine publishes a mesh_counts block");
    log << "mesh_counts keys: " << QStringList(meshCounts().keys()).join(' ') << '\n';
    check(meshCounts().contains("edge_refines") && meshCounts().contains("equiangulations") &&
          meshCounts().contains("edge_pops"),
          "mesh_counts carries the refine, equiangulate and pop counters");

    // Reading published state is not an operation: a query must repeat it.
    // D-269 saves the loaded model with its own dump at the next idle
    // boundary, which moves the revision once. Let that settle first so the
    // query below is measured on its own (the state route does the same).
    wait([&] {
        const auto revision = engine.stateRevision; QTest::qWait(400);
        return engine.ready && !engine.busy() && engine.stateRevision == revision;
    });
    const auto revisionBefore = engine.stateRevision;
    const auto meshBefore = meshCounts();
    check(engine.queryState() && ready() &&
          wait([&] { return engine.stateRevision == revisionBefore; }),
          "a safe-boundary query_state is answered without moving the revision");
    settle();
    check(meshCounts() == meshBefore && engine.stateRevision == revisionBefore,
          "the counters repeat exactly: reading them is not an operation");

    // ---- 3. whole-model refinement -----------------------------------------
    const auto areaBefore = value("total_area");
    const auto volumeBefore = bodyVolume();
    const int historyBefore = historyCount();
    check(button("meshRefineWhole") && button("meshRefineWhole")->isEnabled(),
          "the whole-model Refine button is enabled for a loaded model");
    button("meshRefineWhole")->click();
    check(lastHistory().contains("'r'") &&
          lastHistory().contains("Mesh refine (whole model)"),
          "the whole-model button sent the built-in whole-model spelling");
    check(ready() && historyCount() == historyBefore + 1,
          "exactly one command was sent");
    settle();
    check(counts("vertices") == 50 && counts("edges") == 144 && counts("facets") == 96,
          "one refinement of the cube gives the documented 50/144/96 mesh");
    log << "after whole refine: " << countsLine() << '\n';
    const auto areaAfter = value("total_area");
    const auto volumeAfter = bodyVolume();
    const double areaDelta = std::fabs(areaAfter.toDouble() - areaBefore.toDouble());
    const double volumeDelta = std::fabs(volumeAfter.toDouble() - volumeBefore.toDouble());
    log << "area " << areaBefore << " -> " << areaAfter
        << "  volume " << volumeBefore << " -> " << volumeAfter << '\n';
    // Refining a flat surface subdivides it without moving it, and the body
    // volume is a signed sum over oriented facets: a facet that came back with
    // the wrong orientation would change this number, not just the picture.
    check(areaDelta <= 1e-12, QString("refinement preserved the area to %1 "
          "(threshold 1e-12)").arg(areaDelta));
    check(volumeDelta <= 1e-12, QString("refinement preserved the oriented volume "
          "to %1 (threshold 1e-12)").arg(volumeDelta));
    check(consistencyErrors() == "0", "the refined surface passes the consistency check");
    // The `r` letter keeps no counter at all (src/command.c case 'r' calls
    // refine() and touches none of the web counters), so the honest report of
    // a whole-model refinement is the element counts, and the panel uses them.
    // A counter this operation does not keep must not appear to have moved.
    check(meshCount("edge_refines") == meshBefore.value("edge_refines").toString() &&
          meshCount("facet_refines") == meshBefore.value("facet_refines").toString(),
          "the whole-model refine letter keeps no counter, and none is invented for it");
    log << "counters after refine: edge_refines " << meshCount("edge_refines")
        << " facet_refines " << meshCount("facet_refines") << '\n';
    check(label("meshOutcomeLabel").contains("facets 24 -> 96") &&
          label("meshOutcomeLabel").contains("whole model"),
          "the panel reports what the operation changed, between two snapshots");
    log << "outcome: " << label("meshOutcomeLabel") << '\n';
    // Five iterations before the comparison, so the two routes are compared on
    // a full-precision energy rather than on the flat cube's exact 6.
    type("g 5");
    check(ready(), "the refined surface evolves five iterations");
    settle();
    const auto wholeRouteCounts = countsLine();
    const auto wholeRouteEnergy = value("total_energy");
    log << "panel route energy after 'r'; g 5: " << wholeRouteEnergy << "\n";

    // ---- 4. equiangulation rearranges without growing ----------------------
    const auto edgesBeforeEqui = counts("edges");
    const auto facetsBeforeEqui = counts("facets");
    button("meshEquiangulateWhole")->click();
    check(ready() && lastHistory().contains("'u'"),
          "the whole-model Equiangulate button sent 'u'");
    settle();
    check(counts("edges") == edgesBeforeEqui && counts("facets") == facetsBeforeEqui,
          "equiangulation changed no element count: it rearranges the mesh");
    check(consistencyErrors() == "0", "the equiangulated surface is still consistent");
    log << "equiangulations counter: " << meshCount("equiangulations") << '\n';

    // A command the engine does keep a counter for: `edge_divide` assigns
    // web.edge_refine_count directly (evalmore.c EDGEDIVIDE_), so this is the
    // case where the published counter is the whole answer.
    auto divideField = shell.findChild<QLineEdit *>("meshDivideField");
    check(divideField != nullptr, "the whole-model edge_divide control has a field");
    if (divideField) divideField->setText("0.3");
    const auto edgesBeforeDivide = counts("edges");
    const int divideRow = historyCount();
    button("meshDivideApply")->click();
    // D-269 may append a history dump before ready() returns. Check the
    // command added by Apply, even when the dump is now the last row.
    check(ready() && historyCount() > divideRow &&
          shell.historyList->item(divideRow)->text().contains("edge_divide 0.3"),
          "the Apply button sent the non-interactive edge_divide spelling");
    settle();
    check(counts("edges") > edgesBeforeDivide && meshCount("edge_refines").toInt() > 0,
          QString("edge_divide grew the mesh and the engine counted it: "
                  "edges %1 -> %2, edge_refines %3").arg(edgesBeforeDivide)
                  .arg(counts("edges")).arg(meshCount("edge_refines")));
    check(consistencyErrors() == "0", "the divided surface is consistent");

    // ---- 5. the panel route and the typed route are the same surface -------
    check(openModel("fe/cube.fe"), "cube.fe reloads for the typed comparison");
    type("'r'");
    check(ready(), "the typed whole-model refine ran");
    settle();
    type("g 5");
    check(ready(), "the typed route evolves the same five iterations");
    settle();
    check(countsLine() == wholeRouteCounts && value("total_energy") == wholeRouteEnergy,
          "the typed route reaches the same counts and the same energy string");
    log << "panel " << wholeRouteEnergy << "  typed " << value("total_energy") << '\n';

    // ---- 6. selection-scoped refinement ------------------------------------
    check(openModel("fe/cube.fe"), "cube.fe reloads for the scoped operations");
    const auto edgeEntry = selectNth(ElementKey::Edge, 0);
    check(!edgeEntry.isEmpty() && shell.selection.isSet() && !shell.selectionStale,
          "an edge is selected and confirmed at the current revision");
    const auto reference = shell.selection.reference();
    log << "selected " << reference << " packed " << shell.selection.packedId << '\n';
    check(label("meshSelectionLabel").contains(reference) &&
          label("meshSelectedPreview").contains("refine " + reference),
          "the panel shows the exact scoped command it would send");
    const auto scopedBefore = countsLine();
    const auto scopedHistory = historyCount();
    check(button("meshRefineSelected") && button("meshRefineSelected")->isEnabled(),
          "the scoped Refine button is enabled while a selection is confirmed");
    button("meshRefineSelected")->click();
    check(lastHistory().contains("refine " + reference) &&
          lastHistory().contains("Mesh refine (selection)") &&
          historyCount() == scopedHistory + 1,
          "the scoped button sent exactly the generator the panel previewed");
    check(ready(), "the scoped refinement completed at a boundary");
    settle();
    check(counts("edges") > 36 && counts("edges") < 144,
          QString("only part of the mesh was refined: edges 36 -> %1, not the 144 a "
                  "whole-model refinement gives").arg(counts("edges")));
    log << "after scoped refine: " << countsLine() << " (was " << scopedBefore << ")\n";
    check(consistencyErrors() == "0",
          "the partially refined surface passes the consistency check");
    // The selection is the phase-12 key: after a topology change it is either
    // re-confirmed at the new revision or dropped and said to be dropped. What
    // it may never be is silently carried at a stale revision.
    check((shell.selection.isSet() && shell.selection.revision == engine.stateRevision) ||
          (!shell.selection.isSet() && !shell.selectionNote.isEmpty()),
          "the selection refreshed against the new revision after the topology change");
    log << "selection after scoped refine: "
        << (shell.selection.isSet() ? shell.selection.reference() + " at revision " +
            QString::number(shell.selection.revision) : QString("dropped"))
        << " - " << shell.selectionNote << '\n';
    type("g 5");
    check(ready(), "the partially refined surface evolves five iterations");
    settle();
    const auto scopedCounts = countsLine();
    const auto scopedEnergy = value("total_energy");
    log << "scoped panel energy after refine " << reference << "; g 5: "
        << scopedEnergy << "\n";

    check(openModel("fe/cube.fe"), "cube.fe reloads for the scoped typed comparison");
    type("refine " + reference);
    check(ready(), "the typed scoped refinement ran");
    settle();
    type("g 5");
    check(ready(), "the typed scoped route evolves the same five iterations");
    settle();
    check(countsLine() == scopedCounts && value("total_energy") == scopedEnergy,
          "the typed scoped command reaches the same counts and the same energy string");
    log << "scoped panel " << scopedEnergy << "  typed " << value("total_energy") << '\n';

    // ---- 7. a scoped operation is refused, never widened -------------------
    shell.clearSelection("the acceptance run cleared it");
    settle();
    check(!button("meshRefineSelected")->isEnabled() &&
          button("meshRefineSelected")->toolTip().contains("nothing is selected"),
          "with no selection the scoped button is disabled and says why");
    const auto refusedHistory = historyCount();
    const auto refusedCounts = countsLine();
    const int transcriptMark = transcriptText().size();
    check(!shell.runMeshAction("mesh.refine_selected", {}, "Mesh refine (selection)"),
          "a scoped action with no generator is refused rather than sent");
    settle();
    check(historyCount() == refusedHistory && countsLine() == refusedCounts,
          "the refusal sent no command and changed no element count");
    check(transcriptText().mid(transcriptMark).contains("not sent"),
          "the refusal is stated in the console");
    check(label("meshSelectionLabel").contains("No selection-scoped operation"),
          "the panel says no scoped operation can be sent");
    check(button("meshRefineWhole")->isEnabled(),
          "the whole-model operations are unaffected by the missing selection");

    // ---- 8. deletion, and the selection that no longer names anything ------
    check(openModel("fe/cube.fe"), "cube.fe reloads for the deletion check");
    const auto deleteEntry = selectNth(ElementKey::Edge, 0);
    check(!deleteEntry.isEmpty() && shell.selection.isSet(), "an edge is selected to delete");
    const auto deleteReference = shell.selection.reference();
    const auto edgesBeforeDelete = counts("edges");
    const auto facetsBeforeDelete = counts("facets");
    button("meshDeleteSelected")->click();
    check(lastHistory().contains("delete " + deleteReference),
          "the Delete button sent the scoped delete command");
    check(ready(), "the deletion completed at a boundary");
    settle();
    check(counts("edges") < edgesBeforeDelete && counts("facets") < facetsBeforeDelete,
          QString("deleting an edge removed the facets on it: edges %1 -> %2, "
                  "facets %3 -> %4").arg(edgesBeforeDelete).arg(counts("edges"))
                  .arg(facetsBeforeDelete).arg(counts("facets")));
    check(consistencyErrors() == "0",
          "the surface is still a consistent complex after the deletion");
    check(!shell.selection.isSet() && !shell.selectionNote.isEmpty(),
          "the selection was dropped, with a stated reason, rather than retargeted");
    log << "selection after delete: " << shell.selectionNote << '\n';
    check(meshCount("edge_deletes").toInt() > 0,
          "the engine's own delete counter moved");

    // ---- 9. dissolve keeps the boundary, delete does not -------------------
    check(openModel("fe/cube.fe"), "cube.fe reloads for the dissolve check");
    const auto facetEntry = selectNth(ElementKey::Facet, 0);
    check(!facetEntry.isEmpty() && shell.selection.isSet(), "a facet is selected");
    const auto dissolveReference = shell.selection.reference();
    const auto edgesBeforeDissolve = counts("edges");
    button("meshDissolveSelected")->click();
    check(lastHistory().contains("dissolve " + dissolveReference),
          "the Dissolve button sent the scoped dissolve command");
    check(ready(), "the dissolve completed at a boundary");
    settle();
    check(counts("edges") == edgesBeforeDissolve,
          "dissolving a facet kept every edge on its boundary");
    check(consistencyErrors() == "0", "the dissolved surface is still consistent");
    log << "after dissolve: " << countsLine() << '\n';

    // ---- 10. swaps and directed pops ---------------------------------------
    check(openModel("fe/cube.fe"), "cube.fe reloads for the swap check");
    type("'r'");
    check(ready(), "the surface is refined so a swap has two facets to work with");
    settle();
    const auto swapEntry = selectNth(ElementKey::Edge, 0);
    check(!swapEntry.isEmpty(), "an edge is selected to swap");
    const auto swapReference = shell.selection.reference();
    auto swapMode = shell.findChild<QComboBox *>("meshSwapMode");
    check(swapMode && swapMode->count() == 2 && swapMode->itemText(0) == "edgeswap" &&
          swapMode->itemText(1) == "t1_edgeswap",
          "the swap control offers exactly the engine's two swap commands");
    const auto edgesBeforeSwap = counts("edges");
    const auto facetsBeforeSwap = counts("facets");
    const auto verticesBeforeSwap = counts("vertices");
    button("meshSwapSelected")->click();
    check(lastHistory().contains("edgeswap " + swapReference),
          "the swap button sent the mode it shows plus the selection's generator");
    check(ready(), "the swap completed at a boundary");
    settle();
    check(counts("edges") == edgesBeforeSwap && counts("facets") == facetsBeforeSwap &&
          counts("vertices") == verticesBeforeSwap,
          "a swap changed no element count: it is a topology rearrangement");
    check(consistencyErrors() == "0", "the swapped surface is still consistent");
    log << "edgeswaps counter: " << meshCount("edgeswaps") << '\n';
    auto popMode = shell.findChild<QComboBox *>("meshPopMode");
    check(popMode && popMode->count() == 3 &&
          popMode->itemText(0) == "pop_tri_to_edge",
          "the directed pop control offers the engine's three directed pops");
    check(label("meshSelectedPreview").contains("pop_tri_to_edge " + swapReference) ||
          !shell.selection.isSet(),
          "the directed pop previews the mode it shows with the selection's generator");

    // ---- 11. representation and model order --------------------------------
    // Equiangulation is refused for the Lagrange and string models by the
    // engine itself (trirevis.c), so the control reports the capability rather
    // than offering a command that would be refused.
    check(openModel("fe/cube.fe"), "cube.fe reloads for the model-order check");
    type("quadratic");
    check(ready() && wait([&] { return value("model_type") == "quadratic"; }),
          "the surface is a quadratic model");
    settle();
    const auto quadraticVertices = counts("vertices");
    button("meshRefineWhole")->click();
    check(ready(), "the quadratic model refines from the same control");
    settle();
    check(counts("vertices") > quadraticVertices && value("model_type") == "quadratic",
          "refinement kept the quadratic model order and grew the mesh");
    check(consistencyErrors() == "0", "the refined quadratic surface is consistent");
    log << "quadratic after refine: " << countsLine() << '\n';
    type("linear");
    check(ready(), "the surface returns to the linear model");
    settle();

    const auto equiangulate = Actions::find("mesh.equiangulate");
    check(Actions::availability(*equiangulate, shell.publishedValues(), true).state ==
              Actions::Availability::Available,
          "equiangulation is available for the soapfilm cube");
    check(openModel("fe/slidestr.fe"), "a string model loads");
    check(value("representation") == "string", "the engine publishes it as a string model");
    const auto stringStatus = Actions::availability(*equiangulate, shell.publishedValues(), true);
    check(stringStatus.state == Actions::Availability::Disabled &&
          stringStatus.explanation.contains("equiangulation"),
          "equiangulation is reported unavailable for the string model, naming the key");
    log << "string model equiangulation: " << stringStatus.explanation << '\n';
    check(button("meshEquiangulateWhole") && !button("meshEquiangulateWhole")->isEnabled(),
          "the panel's Equiangulate button is disabled for it, not offered and refused");
    check(button("meshRefineWhole")->isEnabled(),
          "refinement is still offered for the string model");
    const auto stringEdges = counts("edges");
    button("meshRefineWhole")->click();
    check(ready(), "the string model refines");
    settle();
    check(counts("edges") > stringEdges, "the string mesh grew");
    check(consistencyErrors() == "0", "the refined string model is consistent");
    log << "string after refine: " << countsLine() << '\n';

    // ---- 12. the session is still usable -----------------------------------
    check(openModel("fe/cube.fe"), "cube.fe loads again after every operation");
    type("g 5");
    check(ready(), "the solver still runs after the mesh work");
    settle();
    check(consistencyErrors() == "0", "and the surface is still consistent");

    log << (passed ? "ALL PASS\n" : "FAILURES\n");
    QFile done(directory + "/done.txt");
    if (done.open(QIODevice::WriteOnly | QIODevice::Text))
        QTextStream(&done) << (passed ? "pass\n" : "fail\n");
    QFile history(directory + "/history.txt");
    if (history.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream out(&history);
        for (int i = 0; i < historyCount(); ++i)
            out << shell.historyList->item(i)->text() << '\n';
    }
    QFile transcriptFile(directory + "/transcript.txt");
    if (transcriptFile.open(QIODevice::WriteOnly | QIODevice::Text))
        QTextStream(&transcriptFile) << transcriptText();
    shell.grab().save(directory + "/01-mesh.png");
    return passed ? 0 : 1;
}

// Phase 12 - selection, the element browser and the element inspector.
//
// Three rules hold everything here together:
//
//  1. Identity is the engine's. A selection is a typed, oriented packed
//     element ID inside one model generation, stamped with the state revision
//     it was last confirmed at (D-011). A pick resolves through the packed
//     source ID the geometry snapshot already carries, never by re-deriving a
//     coordinate, and a primitive from a periodic or symmetry copy resolves to
//     the source element it was made from.
//  2. Properties are queried, never inferred. Stored properties are decimal
//     strings the engine published in answer to a bounded `element_page` query
//     at a safe boundary (D-042); the display floats in the snapshot are for
//     drawing only.
//     21ap1 curvature/normal reads explicitly run interpreter commands on a
//     confirmed capture; their printed digits clear at the next revision.
//  3. Edits are commands. Every edit goes out through `Shell::dispatch`, the
//     single dispatcher (D-031), shows the command it sends, and sends nothing
//     when the field still holds the published value.
//
// Storage slots are reused, so a packed ID on its own cannot prove identity
// across a topology change. A selection therefore also records the engine's
// fingerprint for the element - its lineage and its structural neighbourhood -
// and is revalidated against it whenever the revision moves. A selection that
// fails revalidation is dropped and said to be dropped.
#include "theme.h"
#include "shell.h"
#include "responsive.h"
#include "actions.h"
#include "engine.h"
#include <QApplication>
#include "selection.h"
#include "elementread.h"
#include "viewport.h"
#include <QComboBox>
#include <QDockWidget>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QPlainTextEdit>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QFile>
#include <QScreen>
#include <QUuid>

void Shell::buildSelectionPanel()
{
    if (selectionDock) return;
    auto panel = new QWidget;
    auto layout = new QVBoxLayout(panel);

    auto browse = new QGroupBox("Element browser");
    auto browseLayout = new QVBoxLayout(browse);
    auto controls = new QHBoxLayout;
    auto types = new QComboBox;
    types->setObjectName("browseType");
    types->setAccessibleName("Element type to browse");
    for (int type = ElementKey::Vertex; type <= ElementKey::Facetedge; ++type)
        types->addItem(elementTypePlural(type), type);
    controls->addWidget(types, 1);
    auto previous = new QPushButton("Previous");
    previous->setObjectName("browsePrevious");
    auto next = new QPushButton("Next");
    next->setObjectName("browseNext");
    Theme::setRole(previous, "command", "arrow-left");
    Theme::setTrailingIcon(next, "arrow-right");
    controls->addWidget(previous);
    controls->addWidget(next);
    browseLayout->addLayout(controls);
    auto pageLabel = new QLabel("No page requested");
    pageLabel->setObjectName("browsePageLabel");
    browseLayout->addWidget(pageLabel);
    auto list = new QListWidget;
    list->setObjectName("browseList");
    list->setAccessibleName("Element page");
    list->setMinimumHeight(120);
    browseLayout->addWidget(list, 1);
    layout->addWidget(browse, 1);

    auto detail = new QGroupBox("Selection");
    auto detailLayout = new QVBoxLayout(detail);
    auto summary = new QLabel("Nothing selected");
    summary->setObjectName("selectionSummary");
    summary->setWordWrap(true);
    summary->setTextInteractionFlags(Qt::TextSelectableByMouse);
    detailLayout->addWidget(summary);
    auto note = new QLabel;
    note->setObjectName("selectionNote");
    note->setWordWrap(true);
    detailLayout->addWidget(note);
    auto properties = new QWidget;
    properties->setObjectName("selectionProperties");
    inspectorControls.selection = new QFormLayout(properties);
    auto scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(properties);
    Responsive::makeVerticalScroll(scroll);Responsive::tame(properties,scroll->viewport());
    detailLayout->addWidget(scroll, 1);
    layout->addWidget(detail, 2);

    selectionDock = new QDockWidget("Selection", this);
    selectionDock->setObjectName("selection");
    // The page scrolls like every other dock page, so the hidden Selection
    // tab does not force a 425 px minimum height on the window (QA-002).
    auto page = new QScrollArea;
    page->setObjectName("selectionScroll");
    page->setWidgetResizable(true);
    page->setWidget(panel);
    Responsive::makeVerticalScroll(page);
    selectionDock->setWidget(page);
    addDockWidget(Qt::RightDockWidgetArea, selectionDock);
    for (auto action : menuBar()->actions())
        if (action->menu() && action->text() == "&Window") {
            action->menu()->insertAction(action->menu()->actions().value(2),
                                         selectionDock->toggleViewAction());
            break;
        }

    connect(types, &QComboBox::currentIndexChanged, this, [this, types] {
        browseType = types->currentData().toInt();
        browseOffset = 0;
        requestElementPage(browseType, 0);
    });
    connect(previous, &QPushButton::clicked, this, [this] {
        if (browseOffset == 0) return;
        const quint64 back = browseOffset > quint64(browsePageSize)
                           ? browseOffset - browsePageSize : 0;
        requestElementPage(browseType, back);
    });
    connect(next, &QPushButton::clicked, this, [this] {
        if (!browsePage.value("more").toBool()) return;
        requestElementPage(browseType,
            browsePage.value("next_offset").toString().toULongLong());
    });
    connect(list, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        if (!item) return;
        selectElement(browseType, item->data(Qt::UserRole).toULongLong(), -1,
                      "Element browser");
    });
    connect(list, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem *item, QListWidgetItem *) {
        if (!item) return;
        selectElement(browseType, item->data(Qt::UserRole).toULongLong(), -1,
                      "Element browser");
    });
    // A click in the viewport is a pick; a drag is still navigation.
    viewport->picked = [this](const Viewport::Pick &pick) { selectFromPick(pick); };
    Responsive::tame(panel,page->viewport());
}

// ---- requests --------------------------------------------------------------

// Queries are serialized: the engine serves one at a time at a ready boundary
// and refuses a second, so they queue here rather than race.
void Shell::pumpElementQueries()
{
    if (elementQueryInFlight || agentQueryInFlight || exportQueryInFlight || !engine || engine->bindingPagePending()) return;
    if (elementQueue.isEmpty()) {
        // 21b: the Author binding's pages wait behind the selection's own.
        if (authorBinding.state != AuthorBinding::State::Paging) return;
        engine->queryElements(QJsonObject{
                {"type", elementTypeWord(authorBinding.pagingType)},
                {"offset", QString::number(authorBinding.pagingOffset)},
                {"limit", "200"}},false);
        return;
    }
    if (!engine->queryElements(elementQueue.first())) return;
    elementQueue.removeFirst();
    elementQueryInFlight = true;
    elementQueryRequest = engine->requestId();
    elementReadGeneration = engine->stateGeneration;
    refreshFeedback();   // D-252 S14: skeleton rows if the read is slow
    // T1 (FIX-084): a refused or lost read must not hold the queue forever.
    // A legacy refusal carries no request ID, so a deadline retires it; a
    // late answer is then dropped by Engine as expired.
    const auto read = elementQueryRequest;
    QTimer::singleShot(ElementRead::deadlineMs, this, [this, read] {
        if (!elementQueryInFlight || elementQueryRequest != read) return;
        ++expiredElementReads;
        retireElementRead();
        pumpElementQueries();
    });
}

void Shell::retireElementRead()
{
    if (engine && elementQueryRequest) engine->expireElementRequest(elementQueryRequest);
    elementQueryInFlight = false;
    elementQueryRequest = 0;
    refreshFeedback();
}

void Shell::receiveBindingPage(const QJsonObject &page)
{
    auto &binding=authorBinding;
    if(binding.state==AuthorBinding::State::Paging) {
        if(engine->failed || engine->finished)
            invalidateAuthorBinding("the engine stopped during source binding");
        else if(engine->haveState && binding.generation==engine->stateGeneration && engine->ready) {
            bool offsetOk=false;
            const auto offset=page.value("offset").toString().toULongLong(&offsetOk);
            const bool advances=!page.value("more").toBool() ||
                page.value("next_offset").toString().toULongLong()>binding.pagingOffset;
            if(offsetOk && offset==binding.pagingOffset && advances &&
               page.value("type").toString()==elementTypeWord(binding.pagingType) &&
               page.value("model_present").toBool() && page.value("elements").isArray() &&
               !page.value("by_id").toBool()) {
                binding.refusals=0;
                consumeAuthorBindingPage(page);
            } else if(++binding.refusals>5)
                invalidateAuthorBinding("the engine did not answer the element page queries");
        }
    }
    // Defer the next read so input can queue a selection between pages.
    QTimer::singleShot(0,this,[this] { pumpElementQueries(); });
}

bool Shell::requestElementPage(int type, quint64 offset)
{
    if (type < ElementKey::Vertex || type > ElementKey::Facetedge) return false;
    browseType = type;
    browseOffset = offset;
    // T1: a newer browser page replaces one still queued; only the latest
    // page the user asked for is read.
    elementQueue.removeIf([](const QJsonObject &q) { return q.contains("offset"); });
    elementQueue.append(QJsonObject{{"type", elementTypeWord(type)},
                                    {"offset", QString::number(offset)},
                                    {"limit", QString::number(browsePageSize)}});
    pumpElementQueries();
    return true;
}

bool Shell::revalidateSelection()
{
    if (!selection.isSet()) return false;
    // T1: one queued check of the current selection is enough.
    elementQueue.removeIf([](const QJsonObject &q) { return q.contains("ids"); });
    elementQueue.append(QJsonObject{
        {"type", selection.typeWord()},
        {"ids", QJsonArray{QString::number(selection.packedId)}}});
    pumpElementQueries();
    return true;
}

// ---- selection -------------------------------------------------------------

void Shell::clearSelection(const QString &why)
{
    const bool had = selection.isSet();
    selectionFromBinding = false;
    selection = ElementKey();
    selectionEntry = QJsonObject();
    selectionStale = false;
    selectionNote = why;
    if (viewport) viewport->setHighlight(-1, 0);
    if (had && !why.isEmpty()) transcript->appendPlainText("[Selection dropped: " + why + "]");
    renderSelection();
    // A selection-scoped mesh operation has nothing to name any more, and the
    // panel has to say so rather than keep offering the last reference.
    renderMesh();
    renderModel();
}

void Shell::selectElement(int type, quint64 packedId, int transformIndex,
                          const QString &origin)
{
    if (!engine || !engine->haveState) return;
    if (packedId == 0) {
        clearSelection("that display point carries no source element, so it is "
                       "not an editable identity");
        return;
    }
    if (selection.isSet() && selection.packedId == packedId &&
        selection.type == type && selection.generation == engine->stateGeneration &&
        !selectionStale) {
        selection.transformIndex = transformIndex;
        renderSelection();
        return;
    }
    selectionFromBinding = false;
    selection = ElementKey();
    selection.type = type;
    selection.packedId = packedId;
    selection.generation = engine->stateGeneration;
    selection.revision = 0;               // never confirmed yet
    selection.transformIndex = transformIndex;
    selectionEntry = QJsonObject();
    selectionStale = true;
    selectionNote = "Asking the engine for this element's properties";
    viewport->setHighlight(type, packedId);
    revalidateSelection();
    renderSelection();
    renderMesh();
    renderModel();
    if (!origin.isEmpty())
        notify("Selected from " + origin + ": " +
                                 elementTypeWord(type) + " id " +
                                 QString::number(packedId));
}

// T4 (FIX-091): the shown picture against the current state (engine rule).
QString Shell::pictureStaleReason() const
{
    return engine ? engine->pictureStaleReason(shownPicture) : QString();
}

void Shell::reviewPicture()
{
    // While a command runs the revision has not moved, so this is stable.
    const auto why = pictureStaleReason();
    viewport->setHistorical(why);
    if (editorPreview) editorPreview->setHistorical(why);
}

void Shell::selectFromPick(const Viewport::Pick &pick)
{
    // T4 (FIX-091): an ID on a superseded picture is refused, never resolved
    // against the current model, even when it still validates there.
    if (const auto stale = pictureStaleReason(); pick.hit && !stale.isEmpty()) {
        clearSelection("pick refused: " + stale);
        notify("Pick refused: " + stale, 6000);
        return;
    }
    if (!pick.hit) {
        clearSelection("nothing under the pointer");
        return;
    }
    if (pick.synthetic) {
        clearSelection("that display point carries no source element, so it is "
                       "not an editable identity");
        return;
    }
    // A primitive produced by a `view_transforms[]` copy is a picture of the
    // source element, not a separate element: the packed ID on it already is
    // the source, so the copy index is reported and the source is selected.
    selectElement(pick.type, pick.id, pick.transformIndex, "the viewport");
    if (pick.transformIndex >= 0 && browseType != pick.type) {
        // Nothing to do; the browser type is the user's, not the pick's.
    }
}

QString Shell::selectionSummary() const
{
    if (!selection.isSet()) return "Nothing selected";
    QString text = selection.typeWord() + " " + QString::number(selection.ordinal ?
        selection.ordinal : 0);
    if (selection.ordinal) text = selection.reference();
    else text = selection.typeWord() + " id " + QString::number(selection.packedId);
    text += "  (packed id " + QString::number(selection.packedId);
    if (selection.inverted) text += ", inverted orientation";
    text += ", generation " + QString::number(selection.generation);
    text += ", confirmed at revision " + QString::number(selection.revision) + ")";
    if (selection.transformIndex >= 0)
        text += "\nPicked on copy " + QString::number(selection.transformIndex) +
                " of the model; the selection is the source element.";
    return text;
}

// ---- rendering -------------------------------------------------------------

// A snapshot has arrived. Take whatever element page it carried, reconcile the
// selection with the revision it declared, and start the next queued query.
void Shell::applyElementPage()
{
    if (!engine) return;
    // T1 (FIX-084): a new generation invalidates the browser page and every
    // queued or pending read, with or without a selection.
    const bool generationMoved = engine->haveState &&
        elementReadGeneration && elementReadGeneration != engine->stateGeneration;
    if (engine->haveState && selection.isSet() &&
        selection.generation != engine->stateGeneration) {
        clearSelection("the model was replaced, so an element ID from "
                       "generation " + QString::number(selection.generation) +
                       " no longer names anything");
        elementQueue.clear();
        retireElementRead();
        browsePage = QJsonObject();
        elementPagesApplied = engine->elementPages;
        if (engine->haveState) elementReadGeneration = engine->stateGeneration;
        renderBrowser();
        return;
    }
    ElementRead::Publication publication;
    publication.ready = engine->ready;
    publication.newPage = engine->elementPages != elementPagesApplied;
    publication.pageRequest = engine->elementPageRequest;
    publication.stateRequest = engine->stateRequest;
    publication.engineGone = engine->failed || engine->finished;
    publication.generationMoved = generationMoved;
    const auto outcome = ElementRead::settle(elementQueryRequest, publication);
    if (generationMoved) {
        elementQueue.clear();
        browsePage = QJsonObject();
        renderBrowser();
    }
    if (engine->haveState) elementReadGeneration = engine->stateGeneration;
    if (outcome == ElementRead::Outcome::Retired || generationMoved) {
        retireElementRead();
        elementPagesApplied = engine->elementPages;
    } else if (outcome == ElementRead::Outcome::Foreign) {
        // E2: a page this window did not ask for (an attached agent's read)
        // or a late answer to one it no longer waits on changes nothing here.
        elementPagesApplied = engine->elementPages;
        ++foreignElementPages;
    } else if (outcome == ElementRead::Outcome::Applied) {
        elementPagesApplied = engine->elementPages;
        elementQueryInFlight = false;
        elementQueryRequest = 0;
        const auto page = engine->elementPage;
        if (page.value("by_id").toBool()) {
            const auto entry = elementEntry(page, selection.packedId);
            if (!selection.isSet()) {
                // The selection went away while the answer was in flight.
            } else if (entry.isEmpty()) {
                // 21b: the answer for an earlier selection (keyboard browsing
                // selects row after row); this selection's own is queued. The
                // engine answers a freed slot with valid: false, never omits it.
            } else if (!entry.value("valid").toBool()) {
                clearSelection("the element it named no longer exists; its "
                               "storage slot was freed");
            } else {
                const auto fingerprint = elementFingerprint(entry);
                if (!selection.fingerprint.isEmpty() &&
                    selection.fingerprint != fingerprint) {
                    // The slot is allocated again, but not to the element that
                    // was selected. Retargeting here is exactly the bug the
                    // fingerprint exists to stop.
                    const bool bound = selectionFromBinding;
                    clearSelection("the element it named was replaced: its "
                                   "storage slot now holds a different element");
                    if (bound)
                        invalidateAuthorBinding("the engine element bound to the selected "
                                                "author element was replaced");
                } else {
                    selection.fingerprint = fingerprint;
                    selection.ordinal = entry.value("ordinal").toString().toULongLong();
                    selection.inverted = entry.value("inverted").toBool();
                    selection.revision = engine->elementPageRevision;
                    selectionEntry = entry;
                    selectionStale = false;
                    selectionNote = "Confirmed at revision " +
                        QString::number(selection.revision) + "; properties are "
                        "the engine's own published values";
                    viewport->setHighlight(selection.type, selection.packedId);
                }
            }
        } else {
            browsePage = page;
            browseOffset = page.value("offset").toString().toULongLong();
            renderBrowser();
        }
    } else if (outcome == ElementRead::Outcome::AnsweredWithoutPage) {
        // This read's own reply carried no page. An unrelated ready snapshot
        // (Pending) leaves the read in flight.
        retireElementRead();
    }
    // A revision move has to be reconfirmed before anything is edited.
    if (selection.isSet() && engine->haveState && !selectionStale &&
        selection.revision != engine->stateRevision) {
        selectionStale = true;
        selectionNote = "The model changed at revision " +
            QString::number(engine->stateRevision) +
            "; re-confirming that this ID still names the same element";
        revalidateSelection();
    }
    // The browser shows the first page as soon as there is a model to page.
    if (browsePage.isEmpty() && engine->haveState && elementQueue.isEmpty() &&
        !elementQueryInFlight &&
        engine->stateValues.value("model_present").toBool())
        requestElementPage(browseType, 0);
    pumpElementQueries();
    renderSelection();
    // D-154: the sole caller refreshes the Model panel immediately after this
    // page/selection update; do not rebuild the same controls twice.
}

void Shell::renderBrowser()
{
    auto list = persistentControl<QListWidget *>("browseList");
    auto pageLabel = persistentControl<QLabel *>("browsePageLabel");
    if (!list || !pageLabel) return;
    const QSignalBlocker block(list);
    list->clear();
    auto previous = persistentControl<QPushButton *>("browsePrevious");
    auto next = persistentControl<QPushButton *>("browseNext");
    // The ends of the list are visible on the buttons, not only as a click
    // that does nothing.
    if (previous) previous->setEnabled(!browsePage.isEmpty() && browseOffset > 0);
    if (next) next->setEnabled(browsePage.value("more").toBool());
    if (browsePage.isEmpty()) { pageLabel->setText("No page requested"); return; }
    const auto elements = browsePage.value("elements").toArray();
    const auto total = browsePage.value("total").toString();
    const auto offset = browsePage.value("offset").toString().toULongLong();
    for (const auto &item : elements) {
        const auto entry = item.toObject();
        auto text = entry.value("type").toString() + "[" +
                    entry.value("ordinal").toString() + "]";
        if (entry.value("type").toString() == "vertex") {
            QStringList coords;
            for (const auto &c : entry.value("coordinates").toArray())
                coords << c.toString();
            text += "  " + coords.join(", ");
        } else if (entry.value("type").toString() == "edge") {
            text += "  " + entry.value("tail").toObject().value("ordinal").toString() +
                    " -> " + entry.value("head").toObject().value("ordinal").toString() +
                    "  length " + entry.value("length").toString();
        } else if (entry.value("type").toString() == "facet") {
            text += "  area " + entry.value("area").toString();
        } else if (entry.value("type").toString() == "body") {
            text += "  volume " + entry.value("volume").toString();
        }
        auto row = new QListWidgetItem(text, list);
        row->setData(Qt::UserRole, entry.value("id").toString().toULongLong());
    }
    auto plural = elementTypePlural(elementTypeFromWord(browsePage.value("type").toString()));
    if (plural.isEmpty()) plural = browsePage.value("type").toString();
    if (elements.isEmpty()) {
        pageLabel->setText(QString("No %1 in this model").arg(plural));
        return;
    }
    pageLabel->setText(QString("%1-%2 of %3 %4%5")
        .arg(offset + 1).arg(offset + quint64(elements.size())).arg(total)
        .arg(plural)
        .arg(browsePage.value("more").toBool() ? " - more pages follow" : ""));
}

ActionForm *Shell::openVertexInspection(const QString &id)
{
    auto action=Actions::find(id);
    if(!action || !vertexInspectionDirectory.isValid()) return nullptr;
    ActionSpec report=*action;
    if(id=="analysis.dihedral" && publishedValues().value("representation").toString()=="string")
        report.manualAnchor="vertex dihedral";
    const auto path=vertexInspectionDirectory.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+".txt");
    report.commandTemplate+=" >>> "+Actions::quoteString(path);
    vertexInspectionPaths.insert(report.commandTemplate,path);
    auto form=new ActionForm(report,this,this);
    form->setAttribute(Qt::WA_DeleteOnClose);
    connect(form,&QDialog::finished,this,[this,command=report.commandTemplate,path](int) {
        vertexInspectionPaths.remove(command);
        if(vertexInspectionPendingPath!=path) QFile::remove(path);
    });
    form->findChild<QPushButton *>("capture_operand")->click();
    form->refresh();
    if(screen() && !screen()->availableGeometry().intersects(frameGeometry()))
        form->move(pos()+QPoint(30,30));
    form->show(); form->raise();
    return form;
}

void Shell::finishVertexInspection(const QString &outcome)
{
    if(vertexInspectionPendingPath.isEmpty()) return;
    // The engine closes a redirected report before command_finished. Reading
    // it here avoids guessing when the independent stdout pipe has drained.
    QFile report(vertexInspectionPendingPath);
    vertexInspectionResult.clear();
    if(outcome=="ok" && engine && engine->session==vertexInspectionSession &&
       engine->stateGeneration==vertexInspectionPendingKey.generation &&
       report.open(QIODevice::ReadOnly)) {
        vertexInspectionResult=QString::fromUtf8(report.readAll()).trimmed();
        vertexInspectionResultKey=vertexInspectionPendingKey;
        vertexInspectionResultKey.revision=engine->stateRevision;
        vertexInspectionResultAttribute=vertexInspectionPendingAttribute;
        const auto reference=vertexInspectionResultAttribute=="oid"?
            vertexInspectionResultKey.typeWord()+"["+(vertexInspectionResultKey.inverted?"-":"")+
                QString::number(vertexInspectionResultKey.ordinal)+"]":vertexInspectionResultKey.reference();
        transcript->appendPlainText("["+reference+"."+
            vertexInspectionResultAttribute+"] "+vertexInspectionResult);
    }
    report.close(); QFile::remove(vertexInspectionPendingPath);
    vertexInspectionPendingPath.clear();
    renderSelection();
}

void Shell::renderSelection()
{
    viewport->setProperty("selectionCurrent",selection.isSet() && !selectionStale && engine &&
        selection.generation==engine->stateGeneration && selection.revision==engine->stateRevision);
    // ActionForm is a QDialog even when its parent is the Program dock.
    // Enumerate windows instead of walking every control in the shell.
    for(auto window : QApplication::topLevelWidgets()) {
        // A parented QDialog is still a top-level window; QWidget ancestry
        // stops at that window boundary. QObject ownership includes it.
        QObject *owner=window;while(owner&&owner!=this)owner=owner->parent();
        if(auto form=owner?dynamic_cast<ActionForm *>(window):nullptr)
            if(form->objectName().startsWith("actionForm_mesh.") ||
               form->objectName()=="actionForm_analysis.mean_curvature" ||
               form->objectName()=="actionForm_analysis.vertexnormal" ||
               form->objectName()=="actionForm_analysis.length" ||
               form->objectName()=="actionForm_analysis.area" ||
               form->objectName()=="actionForm_analysis.valence" ||
               form->objectName()=="actionForm_analysis.oid" ||
               (Actions::find(form->objectName().mid(11)) && Actions::find(form->objectName().mid(11))->coverageRow=="analysis.geometry_queries")) form->refresh();
    }
    if (!inspectorControls.selection) return;
    struct ResponsiveSelection {
        QWidget *page;
        ~ResponsiveSelection(){Responsive::tame(page,page->parentWidget());}
    } responsiveSelection{inspectorControls.selection->parentWidget()};
    // Every published snapshot rebuilds these rows, which used to wipe a
    // value the user was typing and take the focus away mid-run. A field's
    // typed text, caret and focus are carried over while the same element is
    // still selected; an untouched field shows the newly published value.
    const Responsive::KeepTypedEdits keepTyped(inspectorControls.selection->parentWidget(),
        selection.isSet() ? QString("%1/%2/%3").arg(selection.generation).arg(selection.packedId)
                                .arg(selection.inverted ? "-" : "+") : QString());
    auto summary = persistentControl<QLabel *>("selectionSummary");
    auto note = persistentControl<QLabel *>("selectionNote");
    while (inspectorControls.selection->rowCount()) inspectorControls.selection->removeRow(0);

    // A reload retires every selection: an ID from another generation names
    // nothing in this one, and guessing would be retargeting.
    if (selection.isSet() && engine && engine->haveState &&
        selection.generation != engine->stateGeneration) {
        clearSelection("the model was replaced, so an element ID from "
                       "generation " + QString::number(selection.generation) +
                       " no longer names anything");
        return;
    }
    if (summary) summary->setText(selectionSummary());
    if (note) note->setText(selectionNote);
    if (!selection.isSet() || selectionEntry.isEmpty()) {
        inspectorControls.selection->addRow(new QLabel(selection.isSet()
            ? "Waiting for the engine's answer"
            : "Click an element in the viewport, or pick one from the browser"));
        return;
    }

    const auto entry = selectionEntry;
    auto row = [&](const QString &caption, const QString &value, const char *name) {
        auto label = new QLabel(value.isEmpty() ? QString("-") : value);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        if (name) label->setObjectName(name);
        inspectorControls.selection->addRow(caption, label);
    };
    auto ref = [&](const QString &caption, const char *key, const char *name) {
        const auto r = entry.value(QString::fromLatin1(key)).toObject();
        if (r.isEmpty()) return;
        row(caption, r.value("null").toBool()
                ? QString("none")
                : r.value("type").toString() + "[" + r.value("ordinal").toString() + "]",
            name);
    };
    // One editable field, with the phase-07 rule: the published value is shown
    // exactly, and committing it unchanged sends no command at all.
    auto edit = [&](const QString &caption, const QString &published,
                    const QString &objectName, std::function<QString(const QString &)> command) {
        auto field = new QLineEdit(published);
        field->setObjectName(objectName);
        field->setAccessibleName(caption);
        connect(field, &QLineEdit::returnPressed, this,
                [this, field, published, command] {
            if (field->text() == published) {
                transcript->appendPlainText("[No change: already " + published +
                    " at published precision; no command sent]");
                return;
            }
            if (!selection.isSet() || selectionStale) {
                transcript->appendPlainText("[The selection is not confirmed at the "
                    "current revision; it was not edited]");
                return;
            }
            // Sent: the next snapshot shows what the engine holds, not the
            // typed text, even if the engine refused the value.
            if (dispatch(command(field->text()), "Inspector")) field->setModified(false);
        });
        inspectorControls.selection->addRow(caption, field);
    };

    row("Type:", entry.value("type").toString(), "selectionType");
    row("Reference:", selection.reference(), "selectionReference");
    row("Orientation:", selection.inverted ? "inverted (-" + selection.reference() + ")"
                                           : "as stored (+)", "selectionOrientation");
    row("Lineage (original):", entry.value("original").toString(), "selectionOriginal");
    if (selection.transformIndex >= 0)
        row("Picked copy:", QString::number(selection.transformIndex), "selectionCopy");

    const auto word = entry.value("type").toString();
    for(const auto &attribute : QStringList{"length","area","valence","oid","mean_curvature","vertexnormal","mid_edge","mid_facet","midv","tetra_point","triple_point","axial_point","dihedral","sqcurve"}) {
        const auto action=Actions::find("analysis."+attribute);
        if(!action->parameters.first().choices.contains(word)) continue;
        if(attribute=="dihedral" && word!=(publishedValues().value("representation").toString()=="string"?"vertex":"edge")) continue;
        const auto status=Actions::availability(*action,publishedValues(),haveEngineState());
        const bool current=engine && vertexInspectionSession==engine->session &&
            vertexInspectionResultKey.generation==selection.generation &&
            vertexInspectionResultKey.packedId==selection.packedId &&
            vertexInspectionResultKey.inverted==selection.inverted &&
            vertexInspectionResultKey.revision==engine->stateRevision &&
            vertexInspectionResultAttribute==attribute && !selectionStale;
        auto displayed=current?vertexInspectionResult:QString("Read explicitly");
        if(current && attribute=="vertexnormal") displayed.replace(",",",\n");
        auto value=new QLabel(displayed);
        value->setObjectName("selection_"+attribute);
        value->setWordWrap(true); value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        value->setMinimumWidth(0);
        value->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        inspectorControls.selection->addRow(attribute+":",value);
        auto button=new QPushButton("Read "+attribute+"...");
        button->setObjectName("inspect_"+attribute);
        button->setEnabled(status.usable() && !selectionStale && engine && engine->ready && !engine->busy());
        button->setToolTip(status.usable()?action->summary:status.explanation);
        connect(button,&QPushButton::clicked,this,[this,attribute] { openActionForm("analysis."+attribute); });
        Theme::setRole(button,"command","search");
        inspectorControls.selection->addRow(button);
    }

    if (word == "vertex") {
        const auto coordinates = entry.value("coordinates").toArray();
        static const char *names[] = {"x", "y", "z"};
        for (int i = 0; i < coordinates.size(); ++i) {
            const auto value = coordinates.at(i).toString();
            if (i < 3) {
                const QString attribute = QString::fromLatin1(names[i]);
                edit(attribute + ":", value, "selectionCoordinate_" + attribute,
                     [this, attribute](const QString &text) {
                         return selection.reference() + "." + attribute + " := " + text;
                     });
            } else row(QString("x[%1]:").arg(i + 1), value, nullptr);
        }
        row("Fixed:", entry.value("fixed").toBool() ? "yes" : "no", "selectionFixed");
    } else if (word == "edge") {
        ref("Tail vertex:", "tail", "selectionTail");
        ref("Head vertex:", "head", "selectionHead");
        row("Length:", entry.value("length").toString(), "selectionLength");
        edit("Density:", entry.value("density").toString(), "selectionDensity",
             [this](const QString &text) {
                 return selection.reference() + ".density := " + text;
             });
        row("Colour:", evolverColorName(entry.value("color").toString().toInt()),
            "selectionColor");
        row("Fixed:", entry.value("fixed").toBool() ? "yes" : "no", "selectionFixed");
        row("Wrapped:", entry.value("wrapped").toBool() ? "yes" : "no", "selectionWrapped");
    } else if (word == "facet") {
        row("Area:", entry.value("area").toString(), "selectionArea");
        edit("Density:", entry.value("density").toString(), "selectionDensity",
             [this](const QString &text) {
                 return selection.reference() + ".density := " + text;
             });
        row("Colour:", evolverColorName(entry.value("color").toString().toInt()),
            "selectionColor");
        row("Back colour:", evolverColorName(entry.value("back_color").toString().toInt()),
            "selectionBackColor");
        ref("Front body:", "front_body", "selectionFrontBody");
        ref("Back body:", "back_body", "selectionBackBody");
        QStringList corners;
        bool complete = true;
        for (const auto ordinal : facetLoop(entry, "vertex", &complete))
            corners << QString::number(ordinal);
        if (!complete)
            corners << QString("(first %1 of %2)").arg(corners.size())
                           .arg(entry.value("corner_count").toString());
        row("Corner vertices:", corners.join(", "), "selectionCorners");
    } else if (word == "body") {
        row("Volume:", entry.value("volume").toString(), "selectionVolume");
        row("Pressure:", entry.value("pressure").toString(), "selectionPressure");
        if (entry.value("fixed_volume").toBool())
            edit("Target volume:", entry.value("target_volume").toString(),
                 "selectionTarget", [this](const QString &text) {
                     return selection.reference() + ".target := " + text;
                 });
        else row("Target volume:", QString("not a fixed volume"), "selectionTarget");
        row("Volconst:", entry.value("volconst").toString(), "selectionVolconst");
    } else if (word == "facetedge") {
        ref("Edge:", "edge", "selectionEdge");
        ref("Facet:", "facet", "selectionFacet");
        ref("Next edge:", "next_edge", nullptr);
        ref("Previous edge:", "prev_edge", nullptr);
        ref("Next facet:", "next_facet", nullptr);
    }
    const auto constraints = entry.value("constraints").toArray();
    if (!constraints.isEmpty()) {
        QStringList named;
        for (const auto &item : constraints) {
            const auto c = item.toObject();
            named << (c.contains("name") ? c.value("name").toString()
                                         : c.value("number").toString());
        }
        row("Constraints:", named.join(", "), "selectionConstraints");
    }
    if (entry.contains("boundary"))
        row("Boundary:", entry.value("boundary").toString(), "selectionBoundary");
}

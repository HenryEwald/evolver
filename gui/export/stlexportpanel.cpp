#include "stlexportpanel.h"
#include "../shell.h"
#include "../engine.h"
#include "../theme.h"
#include "../testwritepolicy.h"
#include "../mcp/headlessworkspace.h"
#include "../viewport.h"
#include "stlpreview.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QSpinBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace {
constexpr int waitStepMs = 50;
constexpr int shownWait = 5;       // 250 ms: say what the read waits for
constexpr int progressMs = 100;    // the panel shows progress at most this often
constexpr int maxWaits = 600;      // 30 s for the engine to reach a ready boundary
constexpr int retainedLoadWaits = 2400;   // 120 s for the headless engine to load a saved mesh

QByteArray fileSha256(const QString &path, bool *ok)
{
    QFile f(path);
    QCryptographicHash h(QCryptographicHash::Sha256);
    *ok = f.open(QIODevice::ReadOnly) && h.addData(&f);
    return *ok ? h.result() : QByteArray();
}

qint64 count(const QJsonValue &v)
{
    return v.isString() ? v.toString().toLongLong() : v.toVariant().toLongLong();
}

QString number(double v, int digits = 6) { return QString::number(v, 'g', digits); }
QString grouped(qint64 n) { return QLocale(QLocale::English, QLocale::UnitedStates).toString(n); }

// Engine view transforms ride in the state's display object; a refused list
// is dropped with the reason kept as a reading note.
void readTransforms(StlExport::Source &source, const QJsonObject &values)
{
    const QString why = StlExport::addTransforms(source, values.value("display").toObject());
    if (why.isEmpty()) return;
    source.transforms.clear();
    source.notes << "View transforms unavailable: " + why;
}
}

StlExportController *StlExportController::of(Shell *shell)
{
    if (!shell) return nullptr;
    if (auto *c = shell->findChild<StlExportController *>(QString(), Qt::FindDirectChildrenOnly)) return c;
    return new StlExportController(shell);
}

StlExportController::StlExportController(Shell *s) : QObject(s), shell(s)
{
    setObjectName("stlExportController");
    shell->exportStateChanged = [this] { published(); };
    connect(this, &StlExportController::changed, this, &StlExportController::updatePreview);
    choosePath = [this](const QString &suggested) {
        return QFileDialog::getSaveFileName(shell, "Save STL", suggested, "STL files (*.stl)");
    };
    chooseMesh = [this] {
        const QString dir = shell && !shell->loadedModelPath.isEmpty() ? QFileInfo(shell->loadedModelPath).absolutePath() : QDir::homePath();
        return QFileDialog::getOpenFileName(shell, "Open saved mesh", dir, "Saved meshes (*.dmp *.fe);;All files (*)");
    };
}

StlExportController::~StlExportController()
{
    delete headless;   // terminates a retained reader still running
    headless = nullptr;
    if (shell) {
        shell->exportStateChanged = nullptr;
        shell->exportQueryInFlight = false;
    }
}

StlExport::Identity StlExportController::identity() const
{
    if (src.kind == "retained") return retainedIdentity(false);
    StlExport::Identity id;
    const Engine *e = shell ? shell->engine : nullptr;
    if (!e || e->failed || e->hasExited() || !e->haveState) return id;
    id.available = true;
    id.generation = e->stateGeneration;
    id.revision = e->stateRevision;
    return id;
}

QString StlExportController::staleReason() const
{
    if (state != Phase::Ready) return {};
    return StlExport::staleReason(src, identity());
}

bool StlExportController::read()
{
    const Engine *e = shell ? shell->engine : nullptr;
    if (state == Phase::Reading) return true;
    if (!e || !e->ready || !e->haveState || !e->stateValues.value("model_present").toBool()) {
        message = "Load a model before reading its surface";
        state = src.facets.isEmpty() ? Phase::Empty : state;
        emit changed();
        return false;
    }
    ++attempt;
    readEngine = shell->engine;
    reading = StlExport::Source{};
    reading.kind = "current";
    reading.label = shell->loadedModelPath.isEmpty() ? QString("Current model") : QFileInfo(shell->loadedModelPath).fileName();
    pageType = "vertex";
    walk = StlExport::ElementWalk(pageType);
    pages = 0;
    publishedWhileReading = 0;
    readClock.start();
    waits = 0;
    request = 0;
    state = Phase::Reading;
    message = "Reading the current revision";
    emit changed();
    pump();
    return true;
}

void StlExportController::cancel()
{
    if (state == Phase::Reading && reading.kind != "retained") {
        if (request && readEngine) readEngine->retireRead(request);
        request = 0;
        ++attempt;
        if (shell) {
            shell->exportQueryInFlight = false;
            QTimer::singleShot(0, shell.data(), [s = shell] { if (s) s->pumpElementQueries(); });
        }
        message = "Read cancelled; nothing was written";
    } else if (state == Phase::Reading) {
        ++attempt;
        closeRetained();
        message = "Read cancelled; nothing was written";
    } else {
        message = state == Phase::Ready ? "Preview cleared; nothing was written" : message;
    }
    state = Phase::Empty;
    src = StlExport::Source{};
    planned = StlExport::Plan{};
    ack = false;
    emit changed();
}

// What the read waits for, in the words the panel shows; empty when the engine can answer.
QString StlExportController::waitReason() const
{
    const Engine *e = shell ? shell->engine : nullptr;
    if (!e || !e->ready || e->busy()) return "the engine to finish its command";
    if (shell->agentQueryInFlight) return "an agent's read of the engine";
    if (shell->elementQueryInFlight || e->readPending() || e->bindingPagePending()) return "another read of the engine";
    return {};
}

void StlExportController::pump()
{
    if (state != Phase::Reading || !shell) return;
    if (shell->engine != readEngine) { finishRead("The engine was replaced while reading; read again"); return; }
    // A selection or browser page the user asked for goes between two pages of this read.
    if (!shell->elementQueue.isEmpty()) shell->pumpElementQueries();
    const QString why = waitReason();
    Engine *e = shell->engine;
    const bool asked = why.isEmpty() && e->queryElementsFor(
        walk.query(),
        [self = QPointer(this), a = attempt](const QJsonObject &page) { if (self && a == self->attempt) self->receivePage(page); });
    if (!asked) {
        if (++waits > maxWaits) { finishRead(why.isEmpty() ? QString("The engine refused the element read") : "Waited 30 s for " + why + "; read again"); return; }
        if (waits == shownWait) { message = "Waiting for " + (why.isEmpty() ? QString("the engine") : why); emit changed(); }
        QTimer::singleShot(waitStepMs, this, [this, a = attempt] { if (a == attempt) pump(); });
        return;
    }
    request = e->requestId();
    shell->exportQueryInFlight = true;
}

// One page of this read. Only the panel redraws for it (FIX-480).
void StlExportController::receivePage(const QJsonObject &page)
{
    if (state != Phase::Reading || !request || !shell) return;
    Engine *e = shell->engine;
    request = 0;
    shell->exportQueryInFlight = false;
    if (e != readEngine) { finishRead("The engine was replaced while reading; read again"); return; }
    ++pages;
    if (pages > 1 && (e->stateGeneration != reading.generation || e->stateRevision != reading.revision)) {
        finishRead("The surface changed while it was being read; read again");
        return;
    }
    if (page.isEmpty()) { finishRead("An element page did not arrive, or the surface changed; read again"); return; }
    if (pages == 1) {
        const auto &v = e->stateValues;
        reading.generation = e->stateGeneration;
        reading.revision = e->stateRevision;
        reading.representation = v.value("representation").toString();
        reading.modelType = v.value("model_type").toString();
        reading.spaceDimension = int(count(v.value("space_dimension")));
        const auto caps = v.value("capabilities").toObject();
        reading.torus = caps.value("torus").toBool();
        reading.symmetry = caps.value("symmetry_group").toBool();
        readTransforms(reading, v);
    }
    const QString why = pageType == "vertex" ? StlExport::addVertexPage(reading, page)
                                             : StlExport::addFacetPage(reading, page);
    if (!why.isEmpty()) { finishRead(why); return; }
    if (!walk.take(page)) { finishRead("An element page failed to advance"); return; }
    if (walk.done()) {
        if (pageType == "facet") { finishRead({}); return; }
        pageType = "facet";
        walk = StlExport::ElementWalk(pageType);
    }
    waits = 0;
    if (!shownProgress.isValid() || shownProgress.elapsed() >= progressMs) {
        const auto counts = e->stateValues.value("counts").toObject();
        message = QString("Reading the current revision: %1 of %2 vertices and facets").arg(reading.vertices.size() + reading.facets.size())
                      .arg(count(counts.value("vertices")) + count(counts.value("facets")));
        shownProgress.start();
        emit changed();
    }
    QTimer::singleShot(0, this, [this, a = attempt] { if (a == attempt) pump(); });
}

// A boundary the engine published: a shown surface may be out of date now.
void StlExportController::published()
{
    if (state == Phase::Reading) ++publishedWhileReading;
    if (state == Phase::Ready || state == Phase::Empty) emit changed();
}

void StlExportController::finishRead(const QString &problem)
{
    const bool retained = reading.kind == "retained";
    QString why = problem;
    if (!retained) readTook = readClock.elapsed();
    ++attempt;
    if (retained) {
        closeRetained();
        if (why.isEmpty() && expectedFacets != reading.facets.size())
            why = QString("Read %1 of %2 facets of the saved mesh; read again").arg(reading.facets.size()).arg(expectedFacets);
        if (why.isEmpty()) {
            // The file must not change while it is read: the digest taken
            // before loading is the identity, so recheck it now.
            bool ok = false;
            if (fileSha256(readingFile, &ok) != reading.sha256 || !ok)
                why = "The saved mesh changed while it was read; read again";
        }
        if (why.isEmpty()) retainedFile = readingFile;
    } else {
        if (request && readEngine) readEngine->retireRead(request);
        request = 0;
        if (shell) {
            shell->exportQueryInFlight = false;
            QTimer::singleShot(0, shell.data(), [s = shell] { if (s) s->pumpElementQueries(); });
        }
    }
    if (why.isEmpty() && !retained && shell && shell->engine) {
        // The read must cover every live facet the published counts name.
        const auto counts = shell->engine->stateValues.value("counts").toObject();
        const qint64 facets = count(counts.value("facets"));
        if (facets != reading.facets.size())
            why = QString("Read %1 of %2 facets; read again").arg(reading.facets.size()).arg(facets);
    }
    if (!why.isEmpty()) {
        state = Phase::Failed;
        message = why;
        src = StlExport::Source{};
        planned = StlExport::Plan{};
        ack = false;
        emit changed();
        return;
    }
    src = reading;
    reading = StlExport::Source{};
    state = Phase::Ready;
    ack = false;
    // A newly read model (another file or engine generation) starts at its
    // default selection: its first body, else its free facets. Rereads of the
    // same model keep the user's choice while it still exists.
    const QString key = src.kind == "retained" ? src.label + '#' + QString::fromLatin1(src.sha256.toHex())
                                               : src.label + '#' + QString::number(src.generation);
    const bool newModel = key != modelKey;
    modelKey = key;
    if (newModel || (opts.selection == StlExport::Selection::Body && !src.bodies.contains(opts.body))) {
        opts.selection = src.bodies.isEmpty() ? StlExport::Selection::FreeFacets : StlExport::Selection::Body;
        opts.body = src.bodies.value(0);
    }
    // A view-transform operation the newly read model cannot carry falls back
    // to None; reflections are export defined and stay.
    const bool viewOp = opts.operation == StlExport::Operation::ViewTransform ||
                        opts.operation == StlExport::Operation::AllViewTransforms;
    if (newModel && viewOp && (src.transforms.size() < 2 || src.transformsTruncated ||
                               (opts.operation == StlExport::Operation::ViewTransform && opts.transformIndex >= src.transforms.size()))) {
        opts.operation = StlExport::Operation::None;
        opts.transformIndex = 1;
    }
    message = src.kind == "retained"
                  ? QString("Read %1 vertices and %2 facets of the saved mesh %3")
                        .arg(src.vertices.size()).arg(src.facets.size()).arg(src.label)
                  : QString("Read %1 vertices and %2 facets of %3, revision %4")
                        .arg(src.vertices.size()).arg(src.facets.size()).arg(src.label).arg(src.revision);
    replan();
}

// ---- retained mesh ----------------------------------------------------------
//
// A saved mesh is read by a disposable sandboxed headless engine (the MCP
// HeadlessWorkspace) whose working folder is a scratch directory, so its
// transcript never lands beside the user's files and the live engine, its
// revision and the document are untouched. Pages are the same bridge pages
// as the live read (protocol D-042), so the same pure core plans them.

StlExport::Identity StlExportController::retainedIdentity(bool fresh) const
{
    StlExport::Identity id;
    const QFileInfo info(retainedFile);
    if (retainedFile.isEmpty() || !info.isFile()) return id;
    const qint64 modified = info.lastModified().toMSecsSinceEpoch();
    if (fresh || shaCache.size != info.size() || shaCache.modified != modified || shaCache.sha.isEmpty()) {
        bool ok = false;
        const QByteArray sha = fileSha256(retainedFile, &ok);
        if (!ok) return id;
        shaCache = {info.size(), modified, sha};
    }
    id.available = true;
    id.sha256 = shaCache.sha;
    return id;
}

bool StlExportController::readRetained(const QString &path)
{
    if (state == Phase::Reading) return true;
    auto refuse = [this](const QString &why) {
        message = why;
        state = src.facets.isEmpty() ? Phase::Empty : state;
        emit changed();
        return false;
    };
    const QFileInfo info(path);
    if (!info.isFile()) return refuse("The saved mesh " + QDir::toNativeSeparators(path) + " does not exist");
    const Engine *live = shell ? shell->engine : nullptr;
    const QString program = live ? live->executablePath() : QString();
    if (program.isEmpty() || !QFileInfo(program).isFile()) return refuse("No engine executable is available to read the saved mesh");
    bool ok = false;
    const QByteArray sha = fileSha256(info.absoluteFilePath(), &ok);
    if (!ok) return refuse("Cannot read " + QDir::toNativeSeparators(path));

    ++attempt;
    closeRetained();
    scratch = std::make_shared<QTemporaryDir>(QDir(QDir::tempPath()).filePath("evolver-stl-retained-XXXXXX"));
    if (!scratch->isValid()) { scratch.reset(); return refuse("Cannot create a scratch folder for the saved-mesh reader"); }
    policy = std::make_shared<Mcp::Policy>();
    policy->dataOnly = true;   // a saved mesh is data: its read section must not run
    policy->addRoot(scratch->path(), true);
    policy->addRoot(info.absolutePath(), false);
    headless = new Mcp::HeadlessWorkspace(program, scratch->path(), *policy, this);
    ++readersAlive;
    connect(headless, &QObject::destroyed, this, [this] { --readersAlive; });
    readingFile = info.absoluteFilePath();
    reading = StlExport::Source{};
    reading.kind = "retained";
    reading.label = info.fileName();
    reading.sha256 = sha;
    expectedFacets = -1;
    pageType = "load";
    pages = 0;
    waits = 0;
    state = Phase::Reading;
    message = "Loading the saved mesh " + info.fileName() + " in a separate engine";
    QString why = headless->error();
    if (why.isEmpty()) headless->loadModel(readingFile, &why);
    if (!why.isEmpty()) { finishRead("The saved-mesh reader could not start: " + why); return false; }
    emit changed();
    QTimer::singleShot(waitStepMs, this, [this, a = attempt] { if (a == attempt) pumpRetained(); });
    return true;
}

void StlExportController::pumpRetained()
{
    if (state != Phase::Reading || reading.kind != "retained" || !headless) return;
    if (!headless->error().isEmpty()) { finishRead("The saved mesh did not load: " + headless->error()); return; }
    if (headless->busy() || !headless->ready()) {
        if (++waits > retainedLoadWaits) { finishRead("The saved mesh did not load within 120 s"); return; }
        QTimer::singleShot(waitStepMs, this, [this, a = attempt] { if (a == attempt) pumpRetained(); });
        return;
    }
    const quint64 a = attempt;
    if (pageType == "load") {
        pageType = "state";
        headless->queryState([this, a](QJsonObject values, QString error) {
            if (a == attempt) QTimer::singleShot(0, this, [this, a, values, error] { if (a == attempt) retainedState(values, error); });
        });
        return;
    }
    headless->queryElements(walk.query(),
                            [this, a](QJsonObject page, QString error) {
        if (a == attempt) QTimer::singleShot(0, this, [this, a, page, error] { if (a == attempt) retainedPage(page, error); });
    });
}

void StlExportController::retainedState(const QJsonObject &v, const QString &error)
{
    if (!error.isEmpty()) { finishRead("The saved-mesh state was unavailable: " + error); return; }
    if (!v.value("model_present").toBool()) { finishRead("The saved mesh did not load a model"); return; }
    reading.generation = quint64(headless->generation());
    reading.revision = quint64(headless->revision());
    reading.representation = v.value("representation").toString();
    reading.modelType = v.value("model_type").toString();
    reading.spaceDimension = int(count(v.value("space_dimension")));
    const auto caps = v.value("capabilities").toObject();
    reading.torus = caps.value("torus").toBool();
    reading.symmetry = caps.value("symmetry_group").toBool();
    readTransforms(reading, v);
    expectedFacets = count(v.value("counts").toObject().value("facets"));
    pageType = "vertex";
    walk = StlExport::ElementWalk(pageType);
    waits = 0;
    pumpRetained();
}

void StlExportController::retainedPage(const QJsonObject &page, const QString &error)
{
    if (!error.isEmpty()) { finishRead("A saved-mesh page was unavailable: " + error); return; }
    if (quint64(headless->revision()) != reading.revision || quint64(headless->generation()) != reading.generation) {
        finishRead("The saved-mesh reader changed while it was read; read again");
        return;
    }
    ++pages;
    const QString why = pageType == "vertex" ? StlExport::addVertexPage(reading, page)
                                             : StlExport::addFacetPage(reading, page);
    if (!why.isEmpty()) { finishRead(why); return; }
    if (!walk.take(page)) { finishRead("An element page failed to advance"); return; }
    if (walk.done()) {
        if (pageType == "facet") { finishRead({}); return; }
        pageType = "facet";
        walk = StlExport::ElementWalk(pageType);
    }
    waits = 0;
    message = QString("Reading the saved mesh %1 (%2 pages)").arg(reading.label).arg(pages);
    emit changed();
    pumpRetained();
}

void StlExportController::closeRetained()
{
    if (!headless) return;
    // The reader shuts down on its own; the policy and scratch folder live
    // until its engine has exited (the workspace holds the policy by reference).
    QPointer<Mcp::HeadlessWorkspace> w = headless;
    headless = nullptr;
    w->shutdown([w, p = policy, d = scratch] { if (w) w->deleteLater(); });
    policy.reset();
    scratch.reset();
}

void StlExportController::replan()
{
    planned = state == Phase::Ready ? StlExport::plan(src, opts) : StlExport::Plan{};
    emit changed();
}

void StlExportController::setOptions(const StlExport::Options &o)
{
    // Selection and copies decide whether the output is closed, so the
    // open-film acknowledgement belongs to one combination of them.
    const bool selectionChanged = o.selection != opts.selection || o.body != opts.body ||
                                  o.operation != opts.operation || o.transformIndex != opts.transformIndex ||
                                  o.copies != opts.copies || o.seam != opts.seam;
    opts = o;
    opts.digits = std::clamp(opts.digits, 6, 17);
    opts.copies = std::clamp(opts.copies, 1, StlExport::kMaxCopies);
    if (selectionChanged) ack = false;   // acknowledgement belongs to one selection
    replan();
}

void StlExportController::setAcknowledged(bool on)
{
    if (ack == on) return;
    ack = on;
    emit changed();
}

QString StlExportController::saveBlocked() const
{
    if (state == Phase::Reading) return "Wait for the read to finish";
    if (state != Phase::Ready) return "Read the surface first";
    if (!planned.problem.isEmpty()) return planned.problem;
    if (planned.d.triangles == 0) return "The selection has no triangles to write";
    if (const QString stale = staleReason(); !stale.isEmpty()) return stale;
    if (planned.needsAcknowledgement() && !ack) return "Open film: check \"Export as an open film\" to save it";
    return {};
}

QString StlExportController::suggestedPath() const
{
    QString base = "surface";
    QString dir = QDir::homePath();
    const QString origin = src.kind == "retained" ? retainedFile : shell ? shell->loadedModelPath : QString();
    if (!origin.isEmpty()) {
        const QFileInfo info(origin);
        base = info.completeBaseName();
        dir = info.absolutePath();
    }
    if (opts.selection == StlExport::Selection::Body) base += "-body" + opts.body;
    else if (opts.selection == StlExport::Selection::FreeFacets) base += "-free";
    const QString times = opts.copies > 1 ? QString("x%1").arg(opts.copies) : QString();
    switch (opts.operation) {
    case StlExport::Operation::None: break;
    case StlExport::Operation::ReflectX: base += "-reflectx" + times; break;
    case StlExport::Operation::ReflectY: base += "-reflecty" + times; break;
    case StlExport::Operation::ReflectZ: base += "-reflectz" + times; break;
    case StlExport::Operation::ViewTransform: base += QString("-view%1").arg(opts.transformIndex) + times; break;
    case StlExport::Operation::AllViewTransforms: base += "-allviews"; break;
    }
    return QDir(dir).filePath(base + ".stl");
}

bool StlExportController::saveTo(const QString &path, QString *why)
{
    QString problem = saveBlocked();
    if (problem.isEmpty() && TestWritePolicy::writeRefused(path, &problem)) {}
    if (problem.isEmpty())   // a retained file is hashed again, never from the display cache
        StlExport::save(path, src, opts, planned, ack, src.kind == "retained" ? retainedIdentity(true) : identity(),
                        &problem, writer);
    if (why) *why = problem;
    message = problem.isEmpty() ? QString("Saved %1 triangles to %2").arg(planned.d.triangles).arg(QDir::toNativeSeparators(path))
                                : "Not saved: " + problem;
    emit changed();
    return problem.isEmpty();
}

void StlExportController::saveInteractive()
{
    if (const QString blocked = saveBlocked(); !blocked.isEmpty()) {
        message = "Not saved: " + blocked;
        emit changed();
        return;
    }
    const QString path = choosePath ? choosePath(suggestedPath()) : QString();
    if (path.isEmpty()) {
        message = "Save cancelled; nothing was written";
        emit changed();
        return;
    }
    saveTo(path, nullptr);
}

// ---- view -------------------------------------------------------------------

QWidget *StlExportController::buildView()
{
    const auto &t = Theme::tokens(Theme::current());
    auto *page = new QWidget;
    page->setObjectName("stlExportPage");
    view = page;
    page->installEventFilter(this);
    connect(page, &QObject::destroyed, this, [this] { QTimer::singleShot(0, this, &StlExportController::updatePreview); });
    auto *outer = new QVBoxLayout(page);
    auto heading = [&](const QString &text) {
        auto *l = new QLabel(text);
        QFont f = l->font(); f.setBold(true); l->setFont(f);
        outer->addWidget(l);
    };
    auto newForm = [&] {
        auto *f = new QFormLayout;
        f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        outer->addLayout(f);
        return f;
    };

    heading("Export STL");
    auto *form = newForm();
    auto *sourceBox = new QComboBox; sourceBox->setObjectName("stlExport_source");
    auto *selection = new QComboBox; selection->setObjectName("stlExport_selection");
    auto *scaleRow = new QWidget; auto *scaleLayout = new QHBoxLayout(scaleRow); scaleLayout->setContentsMargins(0, 0, 0, 0);
    auto *scale = new QDoubleSpinBox; scale->setObjectName("stlExport_scale");
    scale->setDecimals(6); scale->setRange(1e-6, 1e6); scale->setValue(opts.scale);
    scale->setToolTip("Output length per model length; coordinates are multiplied by this factor.");
    auto *unit = new QComboBox; unit->setObjectName("stlExport_unit");
    unit->addItems({"model length", "mm", "cm", "m", "in"});
    unit->setCurrentText(opts.unit);
    unit->setToolTip("What one output length means. STL itself stores no unit; the .json sidecar records it.");
    scaleLayout->addWidget(scale, 1); scaleLayout->addWidget(unit);
    auto *precision = new QComboBox; precision->setObjectName("stlExport_precision");
    for (int d = 6; d <= 17; ++d) precision->addItem(QString("ASCII · %1 digits").arg(d), d);
    precision->addItem("Binary · float32", 0);
    precision->setCurrentIndex(opts.binary ? precision->count() - 1 : opts.digits - 6);
    form->addRow("Source", sourceBox);
    form->addRow("Selection", selection);
    form->addRow("Scale", scaleRow);
    form->addRow("Precision", precision);
    auto *readRow = new QHBoxLayout;
    auto *readButton = new QPushButton("Read surface"); readButton->setObjectName("stlExport_read");
    readButton->setToolTip("Read the exact vertex coordinates and facets of the current revision from the engine.");
    readRow->addStretch(1); readRow->addWidget(readButton);
    outer->addLayout(readRow);

    // SE-FIT E2 (D-EXP-4): copies made in the export only; the engine model
    // and its display transforms are never changed.
    heading("Transformed copies");
    auto *copiesForm = newForm();
    auto *operation = new QComboBox; operation->setObjectName("stlExport_operation");
    auto *copies = new QSpinBox; copies->setObjectName("stlExport_copies");
    copies->setRange(1, StlExport::kMaxCopies);
    copies->setToolTip(QString("Apply the operation 1 to %1 times. A copy that repeats an earlier one is skipped and counted.")
                           .arg(StlExport::kMaxCopies));
    auto *seam = new QComboBox; seam->setObjectName("stlExport_seam");
    seam->addItem("Merge coincident edges", int(StlExport::Seam::Merge));
    seam->addItem("Keep copies separate", int(StlExport::Seam::Keep));
    seam->setToolTip("Merge welds vertices of different copies closer than 1e-9 of the bounding diagonal and removes "
                     "faces two copies share (an interior wall). Keep writes every copy unchanged.");
    auto *reflected = new QLabel; reflected->setObjectName("stlExport_reflectedNormals"); reflected->setWordWrap(true);
    reflected->setToolTip("A copy whose matrix has a negative determinant is a mirror image; its corner order is "
                          "reversed so the normals still point outward.");
    copiesForm->addRow("Operation", operation);
    copiesForm->addRow("Copies", copies);
    copiesForm->addRow("Seam", seam);
    copiesForm->addRow("Reflected normals", reflected);

    heading("Output preview");
    auto *preview = newForm();
    auto value = [&](const char *name, const QString &label) {
        auto *l = new QLabel; l->setObjectName(name); l->setWordWrap(true);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        preview->addRow(label, l);
        return l;
    };
    auto *triangles = value("stlExport_triangles", "Triangles");
    auto *boundaries = value("stlExport_boundaries", "Open boundaries");
    auto *walls = value("stlExport_walls", "Walls");
    auto *winding = value("stlExport_winding", "Winding");
    auto *volume = value("stlExport_volume", "Signed volume");
    auto *bounds = value("stlExport_bounds", "Bounds");

    auto *warning = new QFrame; warning->setObjectName("stlExport_warning");
    warning->setStyleSheet(QString("QFrame#stlExport_warning { background: %1; border-left: 3px solid %2; }")
                               .arg(t.raised.name(), t.warning.name()));
    auto *warningLayout = new QVBoxLayout(warning);
    auto *warningText = new QLabel; warningText->setObjectName("stlExport_warningText"); warningText->setWordWrap(true);
    warningText->setStyleSheet(QString("color: %1;").arg(t.cautionText.name()));
    warningLayout->addWidget(warningText);
    outer->addWidget(warning);
    auto *acknowledge = new QCheckBox("Export as an open film"); acknowledge->setObjectName("stlExport_ack");
    outer->addWidget(acknowledge);

    auto *status = new QLabel; status->setObjectName("stlExport_status"); status->setWordWrap(true);
    status->setStyleSheet(QString("color: %1;").arg(t.mutedText.name()));
    outer->addWidget(status);
    auto *buttons = new QHBoxLayout;
    auto *cancelButton = new QPushButton("Cancel"); cancelButton->setObjectName("stlExport_cancel");
    auto *saveButton = new QPushButton("Save STL..."); saveButton->setObjectName("stlExport_save");
    buttons->addStretch(1); buttons->addWidget(cancelButton); buttons->addWidget(saveButton);
    outer->addLayout(buttons);
    outer->addStretch(1);

    // Fill every field from the controller; inputs only send changes back.
    auto refresh = [=] {
        QSignalBlocker b1(sourceBox), b2(selection), b3(scale), b4(unit), b5(precision), b6(acknowledge),
                       b7(operation), b8(copies), b9(seam);
        sourceBox->clear();
        const bool retainedShown = (state == Phase::Ready && src.kind == "retained") ||
                                   (state == Phase::Reading && reading.kind == "retained");
        sourceBox->addItem(state == Phase::Ready && src.kind == "current" ? QString("Current · %1 · rev %2").arg(src.label).arg(src.revision)
                                                                          : QString("Current revision"), "current");
        sourceBox->addItem(state == Phase::Ready && src.kind == "retained" ? QString("Saved · %1").arg(src.label)
                                                                           : QString("Saved mesh..."), "retained");
        sourceBox->setCurrentIndex(retainedShown ? 1 : 0);
        sourceBox->setToolTip(retainedShown
            ? QString("A saved mesh read in a separate engine; the live model is untouched. Its SHA-256 is checked again when you save.")
            : QString("The live engine revision. The identity is checked again when you save."));
        selection->clear();
        for (const auto &b : src.bodies) selection->addItem("Body " + b, QStringList{"body", b});
        selection->addItem("Free facets", QStringList{"free"});
        selection->addItem("All facets", QStringList{"all"});
        int index = selection->count() - 1;
        if (opts.selection == StlExport::Selection::Body) index = std::max(0, int(src.bodies.indexOf(opts.body)));
        else if (opts.selection == StlExport::Selection::FreeFacets) index = selection->count() - 2;
        selection->setCurrentIndex(index);
        scale->setValue(opts.scale);
        unit->setCurrentText(opts.unit);
        precision->setCurrentIndex(opts.binary ? precision->count() - 1 : opts.digits - 6);
        using Op = StlExport::Operation;
        operation->clear();
        operation->addItem("None", QVariantList{int(Op::None), 1});
        operation->addItem("Reflect across X = 0", QVariantList{int(Op::ReflectX), 1});
        operation->addItem("Reflect across Y = 0", QVariantList{int(Op::ReflectY), 1});
        operation->addItem("Reflect across Z = 0", QVariantList{int(Op::ReflectZ), 1});
        const bool views = src.transforms.size() > 1 && !src.transformsTruncated;
        if (views) {
            for (int k = 1; k < src.transforms.size(); ++k)
                operation->addItem(QString("View transform %1").arg(k), QVariantList{int(Op::ViewTransform), k});
            operation->addItem(QString("All view transforms (%1)").arg(src.transforms.size()), QVariantList{int(Op::AllViewTransforms), 1});
        }
        int opIndex = -1;
        for (int i = 0; i < operation->count() && opIndex < 0; ++i) {
            const auto d = operation->itemData(i).toList();
            if (d.value(0).toInt() == int(opts.operation) && (opts.operation != Op::ViewTransform || d.value(1).toInt() == opts.transformIndex))
                opIndex = i;
        }
        if (opIndex < 0) {   // kept from an earlier read but not offered now: show it, the plan says why
            operation->addItem(opts.operation == Op::ViewTransform ? QString("View transform %1 (unavailable)").arg(opts.transformIndex)
                                                                   : QString("All view transforms (unavailable)"),
                               QVariantList{int(opts.operation), opts.transformIndex});
            opIndex = operation->count() - 1;
        }
        operation->setCurrentIndex(opIndex);
        operation->setToolTip(views ? QString("Reflections are defined by the export; view transforms are the engine's own matrices (%1).").arg(src.transforms.size())
                                    : QString("Reflections are defined by the export. View transforms are offered when the model defines them."));
        const bool repeated = opts.operation != Op::None && opts.operation != Op::AllViewTransforms;
        copies->setValue(opts.copies);
        copies->setEnabled(repeated);
        seam->setCurrentIndex(opts.seam == StlExport::Seam::Keep ? 1 : 0);
        seam->setEnabled(opts.operation != Op::None);
        readButton->setText(state == Phase::Reading ? "Reading..." : state == Phase::Ready ? "Read again" : "Read surface");
        readButton->setEnabled(state != Phase::Reading);
        readButton->setToolTip(state == Phase::Ready && src.kind == "retained"
            ? QString("Read the saved mesh file again in a separate engine.")
            : QString("Read the exact vertex coordinates and facets of the current revision from the engine."));

        const bool ready = state == Phase::Ready && planned.problem.isEmpty();
        const auto &d = planned.d;
        const QString u = opts.unit == "model length" ? QString() : " " + opts.unit;
        if (!ready) {
            const QString none = state == Phase::Ready ? planned.problem : QString("—");
            for (auto *l : {triangles, boundaries, walls, winding, volume, bounds, reflected}) l->setText("—");
            reflected->setStyleSheet(QString());
            triangles->setText(none);
        } else {
            QString tri = grouped(d.triangles);
            if (d.copies > 1 && d.trianglesPerCopy >= 0 && d.trianglesBeforeSeam == d.trianglesPerCopy * d.copies)
                tri = QString("%1 × %2 = %3").arg(grouped(d.trianglesPerCopy), grouped(d.copies), grouped(d.trianglesBeforeSeam));
            else if (d.copies > 1)
                tri = QString("%1 in %2 copies").arg(grouped(d.trianglesBeforeSeam), grouped(d.copies));
            if (d.trianglesBeforeSeam != d.triangles)
                tri += QString(", %1 seam faces removed: %2").arg(grouped(d.seamFacesRemoved), grouped(d.triangles));
            QStringList extra;
            if (d.skippedCopies) extra << QString("%1 repeated copies skipped").arg(d.skippedCopies);
            if (d.weldedVertices) extra << QString("%1 vertices welded").arg(d.weldedVertices);
            if (d.fanned) extra << QString("%1 facets fanned").arg(d.fanned);
            if (d.degenerate) extra << QString("%1 degenerate omitted").arg(d.degenerate);
            if (!extra.isEmpty()) tri += " (" + extra.join(", ") + ")";
            triangles->setText(tri);
            boundaries->setText(d.boundaryEdges == 0 ? QString("None (closed)")
                                                     : QString("%1 loop%2, %3 edges").arg(d.openLoops).arg(d.openLoops == 1 ? "" : "s").arg(d.boundaryEdges));
            boundaries->setStyleSheet(d.boundaryEdges ? QString("color: %1;").arg(t.cautionText.name()) : QString());
            walls->setText(d.boundaryEdges == 0 ? QString("None") :
                           d.wallEdges ? QString("Excluded: %1 boundary edges lie on a constraint or boundary").arg(d.wallEdges)
                                       : QString("No boundary edge lies on a constraint"));
            QStringList w;
            if (d.reversed) w << QString("%1 facets reversed to point outward").arg(d.reversed);
            if (d.inconsistentEdges) w << QString("%1 inconsistent edges").arg(d.inconsistentEdges);
            if (d.nonManifoldEdges) w << QString("%1 non-manifold edges").arg(d.nonManifoldEdges);
            winding->setText(w.isEmpty() ? QString("Consistent") : w.join("; "));
            if (opts.operation == StlExport::Operation::None) {
                reflected->setText("No copies");
                reflected->setStyleSheet(QString());
            } else if (d.reflectedCopies) {
                reflected->setText(QString("Reversed for winding (%1 of %2 copies mirrored)").arg(d.reflectedCopies).arg(d.copies));
                reflected->setStyleSheet(QString("color: %1;").arg(t.finish.name()));
            } else {
                reflected->setText("No mirrored copies; winding kept");
                reflected->setStyleSheet(QString());
            }
            winding->setStyleSheet(d.inconsistentEdges || d.nonManifoldEdges ? QString("color: %1;").arg(t.cautionText.name()) : QString());
            volume->setText(d.closed() ? number(d.signedVolume, 10) + u + (u.isEmpty() ? "" : "³")
                                       : number(d.signedVolume, 10) + " (open surface: not a volume)");
            bounds->setText(QString("[%1, %2] × [%3, %4] × [%5, %6]%7")
                                .arg(number(d.lo[0]), number(d.hi[0]), number(d.lo[1]), number(d.hi[1]),
                                     number(d.lo[2]), number(d.hi[2]), u));
        }
        const bool open = ready && planned.needsAcknowledgement();
        warning->setVisible(open);
        warningText->setText("Open film. The STL cannot be used as a closed volume. The engine model stays unchanged.");
        acknowledge->setVisible(open);
        acknowledge->setChecked(ack);
        QString text = message;
        const QString stale = staleReason();
        if (!stale.isEmpty()) text = stale;
        status->setText(text);
        status->setStyleSheet(QString("color: %1;").arg((state == Phase::Failed || !stale.isEmpty()) ? t.cautionText.name() : t.mutedText.name()));
        cancelButton->setEnabled(state == Phase::Reading || state == Phase::Ready);
        const QString blocked = saveBlocked();
        saveButton->setEnabled(blocked.isEmpty());
        saveButton->setToolTip(blocked.isEmpty() ? QString("Choose a file and write the STL and its .json sidecar atomically.") : blocked);
        saveButton->setProperty("unavailable", blocked);
    };
    refresh();
    connect(this, &StlExportController::changed, page, refresh);
    connect(readButton, &QPushButton::clicked, this, [this] {
        if (state == Phase::Ready && src.kind == "retained") readRetained(retainedFile);
        else read();
    });
    connect(sourceBox, &QComboBox::activated, this, [this, sourceBox](int) {
        if (sourceBox->currentData().toString() == "current") {
            if (!(state == Phase::Ready && src.kind == "current")) read();
            return;
        }
        const QString path = chooseMesh ? chooseMesh() : QString();
        if (path.isEmpty()) { message = "No saved mesh chosen; the source is unchanged"; emit changed(); return; }
        readRetained(path);
    });
    connect(cancelButton, &QPushButton::clicked, this, [this] { cancel(); });
    connect(saveButton, &QPushButton::clicked, this, [this] { saveInteractive(); });
    connect(acknowledge, &QCheckBox::toggled, this, [this](bool on) { setAcknowledged(on); });
    connect(selection, &QComboBox::activated, this, [this, selection](int) {
        const QStringList data = selection->currentData().toStringList();
        auto o = opts;
        o.selection = data.value(0) == "body" ? StlExport::Selection::Body
                    : data.value(0) == "free" ? StlExport::Selection::FreeFacets : StlExport::Selection::AllFacets;
        o.body = data.value(1);
        setOptions(o);
    });
    connect(scale, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        if (std::abs(v - opts.scale) <= 0) return;
        auto o = opts; o.scale = v; setOptions(o);
    });
    connect(operation, &QComboBox::activated, this, [this, operation](int) {
        const auto d = operation->currentData().toList();
        auto o = opts;
        o.operation = StlExport::Operation(d.value(0).toInt());
        o.transformIndex = d.value(1).toInt();
        setOptions(o);
    });
    connect(copies, &QSpinBox::valueChanged, this, [this](int n) {
        if (n == opts.copies) return;
        auto o = opts; o.copies = n; setOptions(o);
    });
    connect(seam, &QComboBox::activated, this, [this, seam](int) {
        auto o = opts; o.seam = StlExport::Seam(seam->currentData().toInt()); setOptions(o);
    });
    connect(unit, &QComboBox::activated, this, [this, unit](int) { auto o = opts; o.unit = unit->currentText(); setOptions(o); });
    connect(precision, &QComboBox::activated, this, [this, precision](int) {
        auto o = opts;
        const int d = precision->currentData().toInt();
        o.binary = d == 0;
        if (d) o.digits = d;
        setOptions(o);
    });
    // First view of a loaded model reads it once; later reads are explicit.
    if (state == Phase::Empty && message.isEmpty())
        QTimer::singleShot(0, this, [this] { if (state == Phase::Empty && message.isEmpty() && identity().available) read(); });
    return page;
}

bool StlExportController::eventFilter(QObject *watched, QEvent *event)
{
    // A theme switch changes the palette: rebuild the preview in the new copy colours.
    if (watched == view && (event->type() == QEvent::Show || event->type() == QEvent::Hide ||
                            event->type() == QEvent::PaletteChange))
        QTimer::singleShot(0, this, &StlExportController::updatePreview);
    return QObject::eventFilter(watched, event);
}

void StlExportController::updatePreview()
{
    if (!shell || !shell->viewport) return;
    const bool want = view && view->isVisible() && shell->designResultsDock && shell->designResultsDock->property("designPanelExposed").toBool() &&
                      state == Phase::Ready && planned.problem.isEmpty() &&
                      !planned.triangles.isEmpty();
    if (!want) {
        if (previewOn) { shell->viewport->setExportPreview({}, {}); shell->layoutDesignOverlays(); }
        previewOn = false;
        return;
    }
    QString chip = StlExport::previewChip(planned, src.label);
    const QString stale = staleReason();
    if (!stale.isEmpty()) chip += QStringLiteral("\nSource changed: read again");
    shell->viewport->setExportPreview(StlExport::previewScene(planned, opts.scale, Theme::tokens(Theme::current())), chip,
                                     StlExport::previewCopyNames(planned));
    previewOn = true;
    shell->layoutDesignOverlays();   // D-EXP-6: hides the Design start card
}

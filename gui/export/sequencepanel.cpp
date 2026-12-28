#include "sequencepanel.h"
#include "../shell.h"
#include "../engine.h"
#include "../theme.h"
#include "../mcp/headlessworkspace.h"
#include "../viewport.h"
#include "stlpreview.h"
#include "readonlyviewer.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <limits>

using Sequence::State;

namespace {
constexpr int pageLimit = 200;
constexpr int waitStepMs = 50;
constexpr int loadWaits = 2400;   // 120 s for the reader engine to load one frame
qint64 count(const QJsonValue &v)
{
    if (v.isString()) return v.toString().toLongLong();
    return qint64(v.toDouble(-1));
}
QString grouped(qint64 n) { return QLocale(QLocale::English, QLocale::UnitedStates).toString(n); }
QString point(const StlExport::Vec3 &p)
{
    return QString("(%1, %2, %3)").arg(p[0], 0, 'g', 7).arg(p[1], 0, 'g', 7).arg(p[2], 0, 'g', 7);
}
}

SequenceController *SequenceController::of(Shell *shell)
{
    auto *c = shell->findChild<SequenceController *>(QString(), Qt::FindDirectChildrenOnly);
    return c ? c : new SequenceController(shell);
}

SequenceController::SequenceController(Shell *s) : QObject(s), shell(s)
{
    timer.setSingleShot(false);
    connect(&timer, &QTimer::timeout, this, &SequenceController::tick);
}

SequenceController::~SequenceController()
{
    ++attempt;
    closeReader();
    delete viewer.data();
}

// ---- listing ----------------------------------------------------------------

bool SequenceController::openFolder(const QString &directory)
{
    const QFileInfo info(directory);
    if (directory.isEmpty() || !info.isDir()) {
        message = "The folder " + QDir::toNativeSeparators(directory) + " does not exist";
        emit changed();
        return false;
    }
    stopReading();
    timer.stop();
    dir = info.absoluteFilePath();
    cache.clear();
    relist();
    pb.reset(frames.frames.size());
    message = frames.frames.isEmpty() ? QString("No %1 files in this folder").arg(Sequence::filterLabel(filt))
                                      : QString("Listed %1 frames").arg(frames.frames.size());
    readNext();
    updatePreview();
    emit changed();
    return true;
}

void SequenceController::relist()
{
    const QString keep = pb.current >= 0 && pb.current < frames.frames.size() ? frames.frames[pb.current].name : QString();
    frames = dir.isEmpty() ? Sequence::Listing{} : Sequence::list(Sequence::scan(dir), filt, ord);
    for (auto &f : frames.frames) {
        const auto it = cache.constFind(f.name);
        if (f.state == State::Missing || it == cache.constEnd()) continue;
        f.state = it->state;
        f.problem = it->problem;
    }
    pb.reset(frames.frames.size());
    for (int i = 0; i < frames.frames.size(); ++i)
        if (frames.frames[i].name == keep) pb.current = i;
}

void SequenceController::setFilter(Sequence::Filter f)
{
    if (f == filt) return;
    filt = f;
    stopReading();
    timer.stop();
    relist();
    readNext();
    updatePreview();
    emit changed();
}

void SequenceController::setOrder(Sequence::Order o)
{
    if (o == ord) return;
    ord = o;
    stopReading();
    timer.stop();
    relist();
    readNext();
    updatePreview();
    emit changed();
}

void SequenceController::setLockCamera(bool on)
{
    if (on == locked) return;
    locked = on;
    updatePreview();
    emit changed();
}

// ---- playback ---------------------------------------------------------------

void SequenceController::select(int frame)
{
    if (frame < 0 || frame >= frames.frames.size()) return;
    timer.stop();
    if (pb.playing) pb.pause("Paused by a selection.");
    pb.current = frame;
    updatePreview();
    emit changed();
}

void SequenceController::step(int delta)
{
    timer.stop();
    pb.step(frames.frames, delta);
    updatePreview();
    emit changed();
}

void SequenceController::play()
{
    pb.play(frames.frames);
    if (pb.playing) timer.start(std::max(1, tickMs));
    updatePreview();
    emit changed();
}

void SequenceController::pause()
{
    timer.stop();
    pb.pause();
    emit changed();
}

void SequenceController::tick()
{
    if (!pb.tick(frames.frames)) timer.stop();
    updatePreview();
    emit changed();
}

// ---- reader -----------------------------------------------------------------
//
// Frames are read in order by one disposable sandboxed headless engine whose
// working folder is a scratch directory and whose policy reads only the
// sequence folder (the D-EXP-3 retained-mesh pattern). A file the engine
// refuses is Malformed; the reader that refused it is retired (its failure is
// sticky) and the next frame gets a fresh one.

void SequenceController::readNext()
{
    if (readIndex >= 0) return;
    int next = -1;
    for (int i = 0; i < frames.frames.size() && next < 0; ++i)
        if (frames.frames[i].state == State::Unread) next = i;
    if (next < 0) {
        closeReader();
        if (!frames.frames.isEmpty()) {
            int ready = 0, malformed = 0;
            for (const auto &f : frames.frames) { ready += f.state == State::Ready; malformed += f.state == State::Malformed; }
            message = QString("%1 ready, %2 missing, %3 malformed; the reader engine is closed")
                          .arg(ready).arg(frames.missing).arg(malformed);
        }
        return;
    }
    const Engine *live = shell ? shell->engine : nullptr;
    const QString program = live ? live->executablePath() : QString();
    if (program.isEmpty() || !QFileInfo(program).isFile()) {
        message = "No engine executable is available to read the frames";
        return;
    }
    if (!headless || !headless->error().isEmpty()) {
        closeReader();
        scratch = std::make_shared<QTemporaryDir>(QDir(QDir::tempPath()).filePath("evolver-sequence-XXXXXX"));
        if (!scratch->isValid()) { scratch.reset(); message = "Cannot create a scratch folder for the frame reader"; return; }
        policy = std::make_shared<Mcp::Policy>();
        policy->dataOnly = true;   // E4: a frame is data; its read section never runs
        policy->addRoot(scratch->path(), true);
        policy->addRoot(dir, false);
        headless = new Mcp::HeadlessWorkspace(program, scratch->path(), *policy, this);
        ++readersAlive;
        connect(headless, &QObject::destroyed, this, [this] { --readersAlive; emit changed(); });
    }
    ++attempt;
    readIndex = next;
    readName = frames.frames[next].name;
    frames.frames[next].state = State::Reading;
    source = StlExport::Source{};
    overlay = ReviewOverlay::FrameRead{};
    overlayNote.clear();
    source.kind = "retained";
    source.label = readName;
    pageType = "load";
    offset = 0;
    waits = 0;
    message = QString("Reading frame %1 of %2 (%3) in a separate engine").arg(next + 1).arg(frames.frames.size()).arg(readName);
    QString why = headless->error();
    if (why.isEmpty()) headless->loadModel(QDir(dir).filePath(readName), &why);
    if (!why.isEmpty()) { finishFrame("The reader could not load it: " + why); return; }
    QTimer::singleShot(waitStepMs, this, [this, a = attempt] { if (a == attempt) pumpReader(); });
}

void SequenceController::pumpReader()
{
    if (readIndex < 0 || !headless) return;
    if (!headless->error().isEmpty()) { finishFrame("The engine refused the file: " + headless->error()); return; }
    if (headless->busy() || !headless->ready()) {
        if (++waits > loadWaits) { finishFrame("The frame did not load within 120 s"); return; }
        QTimer::singleShot(waitStepMs, this, [this, a = attempt] { if (a == attempt) pumpReader(); });
        return;
    }
    const quint64 a = attempt;
    if (pageType == "load") {
        pageType = "state";
        headless->queryState([this, a](QJsonObject values, QString error) {
            if (a == attempt) QTimer::singleShot(0, this, [this, a, values, error] { if (a == attempt) readerState(values, error); });
        });
        return;
    }
    headless->queryElements(QJsonObject{{"type", pageType}, {"offset", QString::number(offset)}, {"limit", QString::number(pageLimit)}},
                            [this, a](QJsonObject page, QString error) {
        if (a == attempt) QTimer::singleShot(0, this, [this, a, page, error] { if (a == attempt) readerPage(page, error); });
    });
}

void SequenceController::readerState(const QJsonObject &v, const QString &error)
{
    if (!error.isEmpty()) { finishFrame("The frame state was unavailable: " + error); return; }
    if (!v.value("model_present").toBool()) { finishFrame("The engine loaded no model from the file"); return; }
    source.generation = quint64(headless->generation());
    source.revision = quint64(headless->revision());
    source.representation = v.value("representation").toString();
    source.modelType = v.value("model_type").toString();
    source.spaceDimension = int(count(v.value("space_dimension")));
    const auto caps = v.value("capabilities").toObject();
    source.torus = caps.value("torus").toBool();
    source.symmetry = caps.value("symmetry_group").toBool();
    pageType = "vertex";
    offset = 0;
    waits = 0;
    pumpReader();
}

void SequenceController::readerPage(const QJsonObject &page, const QString &error)
{
    if (!error.isEmpty()) { finishFrame("A frame page was unavailable: " + error); return; }
    if (quint64(headless->revision()) != source.revision || quint64(headless->generation()) != source.generation) {
        finishFrame("The reader changed while the frame was read");
        return;
    }
    const QString why = pageType == "vertex" ? StlExport::addVertexPage(source, page) : StlExport::addFacetPage(source, page);
    if (!why.isEmpty()) { finishFrame(why); return; }
    const bool more = page.value("more").toBool();
    bool ok = false;
    const qint64 next = page.value("next_offset").toString().toLongLong(&ok);
    if (more && (!ok || next <= offset)) { finishFrame("An element page failed to advance"); return; }
    if (more) offset = next;
    else if (pageType == "vertex") { pageType = "facet"; offset = 0; }
    else { readOverlay(); return; }
    waits = 0;
    pumpReader();
}

// D-EXP-8: after the element pages, the reader engine writes its own vertex
// mean curvature, normals, coordinates and body volume and density to a file
// in its scratch folder. A failure here leaves the frame Ready without overlays.
void SequenceController::readOverlay()
{
    pageType = "overlay";
    if (!scratch || !headless) { overlayNote = "Overlays unavailable: the reader has no scratch folder"; finishFrame({}); return; }
    const QString path = QDir(scratch->path()).filePath(QString("frame-%1.txt").arg(attempt));
    QFile::remove(path);
    const quint64 a = attempt;
    headless->submit(ReviewOverlay::overlayCommand(path), "sequence overlay", [this, a, path](Mcp::CommandOutcome r) {
        if (a == attempt) QTimer::singleShot(0, this, [this, a, path, r] { if (a == attempt) overlayDone(path, r); });
    });
}

void SequenceController::overlayDone(const QString &path, const Mcp::CommandOutcome &r)
{
    if (!r.ok) {
        overlayNote = "Overlays unavailable: the reader refused the overlay command" + (r.error.isEmpty() ? QString() : ": " + r.error);
    } else {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) overlayNote = "Overlays unavailable: the reader wrote no overlay file";
        else {
            const QString why = ReviewOverlay::parseFrameRead(f.readAll(), &overlay);
            if (!why.isEmpty()) overlayNote = "Overlays unavailable: " + why;
        }
        f.close();
        QFile::remove(path);
    }
    finishFrame({});
}

void SequenceController::finishFrame(const QString &problem)
{
    ++attempt;
    Cached c;
    if (problem.isEmpty()) {
        c.plan = StlExport::plan(source, StlExport::Options{});
        if (!c.plan.problem.isEmpty() || c.plan.triangles.isEmpty()) {
            c.state = State::Malformed;
            c.problem = "Cannot be previewed: " + (c.plan.problem.isEmpty() ? QString("no facets") : c.plan.problem);
            c.plan = {};
        } else {
            c.state = State::Ready;
            for (int i = 0; i < 3; ++i) { c.low[i] = c.plan.d.lo[i]; c.high[i] = c.plan.d.hi[i]; }
            if (!overlayNote.isEmpty()) {
                c.overlayProblem = overlayNote;
                c.curvature.problem = overlayNote;
                c.mass.problem = overlayNote;
                c.values = QVector<double>(c.plan.triangles.size(), std::numeric_limits<double>::quiet_NaN());
            } else {
                c.curvature = ReviewOverlay::curvature(source, overlay);
                c.values = ReviewOverlay::triangleValues(c.plan, source, c.curvature);
                c.centroids = ReviewOverlay::volumeCentroids(source, overlay);
                c.mass = ReviewOverlay::massCenter(c.centroids);
            }
        }
    } else {
        c.state = State::Malformed;
        c.problem = problem;
        closeReader();   // a refused load leaves the reader's failure set
    }
    overlay = ReviewOverlay::FrameRead{};
    overlayNote.clear();
    cache.insert(readName, c);
    if (readIndex >= 0 && readIndex < frames.frames.size() && frames.frames[readIndex].name == readName) {
        frames.frames[readIndex].state = c.state;
        frames.frames[readIndex].problem = c.problem;
    }
    readIndex = -1;
    readNext();
    if (pb.playing && !timer.isActive()) timer.start(std::max(1, tickMs));
    updatePreview();
    emit changed();
}

void SequenceController::stopReading()
{
    ++attempt;
    if (readIndex >= 0 && readIndex < frames.frames.size() && frames.frames[readIndex].state == State::Reading)
        frames.frames[readIndex].state = State::Unread;
    readIndex = -1;
    closeReader();
}

void SequenceController::closeReader()
{
    if (!headless) return;
    QPointer<Mcp::HeadlessWorkspace> w = headless;
    headless = nullptr;
    w->shutdown([w, p = policy, d = scratch] { if (w) w->deleteLater(); });
    policy.reset();
    scratch.reset();
}

// ---- preview ----------------------------------------------------------------

int SequenceController::frameTriangles(int frame) const
{
    if (frame < 0 || frame >= frames.frames.size()) return -1;
    const auto it = cache.constFind(frames.frames[frame].name);
    return it != cache.constEnd() && it->state == State::Ready ? int(it->plan.triangles.size()) : -1;
}

int SequenceController::shownFrame() const
{
    for (int i = std::min(pb.current, int(frames.frames.size()) - 1); i >= 0; --i)
        if (frameTriangles(i) >= 0) return i;
    return -1;
}

bool SequenceController::previewBounds(double low[3], double high[3]) const
{
    const int shown = shownFrame();
    if (shown < 0) return false;
    bool any = false;
    for (int i = 0; i < frames.frames.size(); ++i) {
        if ((!locked && i != shown) || frameTriangles(i) < 0) continue;
        const Cached &c = *cache.constFind(frames.frames[i].name);
        for (int k = 0; k < 3; ++k) {
            low[k] = any ? std::min(low[k], c.low[k]) : c.low[k];
            high[k] = any ? std::max(high[k], c.high[k]) : c.high[k];
        }
        any = true;
    }
    return any;
}

// ---- overlays (D-EXP-8) --------------------------------------------------------

const SequenceController::Cached *SequenceController::readyCache(int frame) const
{
    if (frame < 0 || frame >= frames.frames.size()) return nullptr;
    const auto it = cache.constFind(frames.frames[frame].name);
    return it != cache.constEnd() && it->state == State::Ready ? &*it : nullptr;
}
const ReviewOverlay::Curvature *SequenceController::curvatureOf(int frame) const
{
    const Cached *c = readyCache(frame);
    return c ? &c->curvature : nullptr;
}
const QVector<ReviewOverlay::Centroid> *SequenceController::centroidsOf(int frame) const
{
    const Cached *c = readyCache(frame);
    return c ? &c->centroids : nullptr;
}
const ReviewOverlay::MassCenter *SequenceController::massCenterOf(int frame) const
{
    const Cached *c = readyCache(frame);
    return c ? &c->mass : nullptr;
}
QString SequenceController::overlayProblemOf(int frame) const
{
    const Cached *c = readyCache(frame);
    return c ? c->overlayProblem : QString("Not ready");
}

bool SequenceController::curvatureRange(int frame, double *low, double *high) const
{
    const Cached *own = readyCache(frame);
    if (!own || !own->curvature.problem.isEmpty()) return false;
    *low = own->curvature.low;
    *high = own->curvature.high;
    if (!fixedOn) return true;
    for (int i = 0; i < frames.frames.size(); ++i) {
        const Cached *c = readyCache(i);
        if (!c || !c->curvature.problem.isEmpty()) continue;
        *low = std::min(*low, c->curvature.low);
        *high = std::max(*high, c->curvature.high);
    }
    return true;
}

void SequenceController::setCurvatureColour(bool on) { colourOn = on; updatePreview(); emit changed(); }
void SequenceController::setFixedScale(bool on) { fixedOn = on; updatePreview(); emit changed(); }
void SequenceController::setShowCentroid(bool on) { centroidOn = on; updatePreview(); emit changed(); }

QString SequenceController::curvatureText() const
{
    const int shown = shownFrame();
    const Cached *c = readyCache(shown);
    if (!c) return "No frame shown";
    if (!c->curvature.problem.isEmpty()) return c->curvature.problem;
    const auto &k = c->curvature;
    QString text = QString("Mean curvature %1 (1/model length) over %2 vertices").arg(k.mean, 0, 'g', 6).arg(k.vertex.size());
    if (k.mean != 0) text += QString(", relative spread %1%").arg(100 * k.rmsDeviation / std::abs(k.mean), 0, 'f', 2);
    if (k.unsupported > 0) text += QString("; %1 vertices unsupported (no value, drawn grey)").arg(k.unsupported);
    return text;
}

QString SequenceController::centroidText() const
{
    const Cached *c = readyCache(shownFrame());
    if (!c) return "No frame shown";
    if (!c->overlayProblem.isEmpty()) return c->overlayProblem;
    if (c->centroids.isEmpty()) return "Unavailable - the frame has no bodies";
    QStringList lines;
    for (const auto &b : c->centroids) {
        QString l = QString("Body %1: ").arg(b.body) + (b.available ? point(b.c) : b.problem);
        if (!b.note.isEmpty()) l += " (" + b.note + ")";
        lines << l;
    }
    return lines.join('\n');
}

QString SequenceController::massCenterText() const
{
    const Cached *c = readyCache(shownFrame());
    if (!c) return "No frame shown";
    if (!c->mass.available) return c->mass.problem;
    return QString("%1, mass %2").arg(point(c->mass.c)).arg(c->mass.mass, 0, 'g', 7);
}

bool SequenceController::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == view && (event->type() == QEvent::Show || event->type() == QEvent::Hide ||
                            event->type() == QEvent::PaletteChange))
        QTimer::singleShot(0, this, &SequenceController::updatePreview);
    if (watched == view && (event->type() == QEvent::Show || event->type() == QEvent::Resize))
        QTimer::singleShot(0, view, [this] { fitPage(); });
    return QObject::eventFilter(watched, event);
}

// Wrapped labels are not in the page's minimum height, so a squeezed page drew
// the Play row over the frame list (FIX-346).
void SequenceController::fitPage()
{
    if (!view || !view->isVisible() || !view->layout()) return;
    view->layout()->activate();
    const int height = view->layout()->totalHeightForWidth(view->width());
    if (height > 0 && height != view->minimumHeight()) view->setMinimumHeight(height);
}

bool SequenceController::framePreview(Fluid::DesignScene *sceneOut, QString *chipOut, StlExport::PreviewOverlay *poOut) const
{
    const int shown = shownFrame();
    if (shown < 0) return false;
    const Cached *cp = readyCache(shown);
    if (!cp) return false;
    const Cached &c = *cp;
    *sceneOut = StlExport::previewScene(c.plan, 1.0, Theme::tokens(Theme::current()));
    Fluid::DesignScene &scene = *sceneOut;
    previewBounds(scene.low, scene.high);
    QString &chip = *chipOut;
    chip = QString("Read-only preview · %1\n%2 triangles").arg(frames.frames[shown].name, grouped(c.plan.triangles.size()));
    if (shown != pb.current && pb.current >= 0)
        chip += QString("\nFrame %1 is %2; showing frame %3").arg(pb.current + 1)
                    .arg(QString(Sequence::stateLabel(frames.frames[pb.current].state)).toLower()).arg(shown + 1);
    // D-EXP-8: colours and markers come only from this shown frame's cache.
    StlExport::PreviewOverlay &po = *poOut;
    po = {};
    const auto &tk = Theme::tokens(Theme::current());
    if (colourOn) {
        double lo = 0, hi = 0;
        if (c.curvature.problem.isEmpty() && curvatureRange(shown, &lo, &hi) &&
            ReviewOverlay::colourScene(scene, c.values, lo, hi, tk.mutedText)) {
            po.legend = true;
            po.legendTitle = "Mean curvature (1/model length)";
            po.low = lo;
            po.high = hi;
            int used = 0;
            for (int i = 0; i < frames.frames.size(); ++i)
                if (const Cached *r = readyCache(i)) used += r->curvature.problem.isEmpty();
            po.legendNote = fixedOn ? QString("Fixed across %1 frames").arg(used) : QString("Per frame");
            if (c.curvature.unsupported > 0) po.legendNote += QString(" · %1 unsupported").arg(c.curvature.unsupported);
        } else {
            ReviewOverlay::colourScene(scene, QVector<double>(scene.triangles.size(), std::numeric_limits<double>::quiet_NaN()), 0, 1,
                                       tk.mutedText);
            po.text = c.curvature.problem.isEmpty() ? QString("Unsupported: no curvature field") : c.curvature.problem;
        }
    }
    if (centroidOn)
        for (const auto &b : c.centroids)
            if (b.available) po.centroids.append(b.c);
    if (c.mass.available) { po.massCenter = true; po.massPoint = c.mass.c; }
    return true;
}

void SequenceController::updatePreview()
{
    if (!shell || !shell->viewport) return;
    Fluid::DesignScene scene;
    QString chip;
    StlExport::PreviewOverlay po;
    if (!(view && view->isVisible() && shell->designResultsDock && shell->designResultsDock->property("designPanelExposed").toBool()) ||
        !framePreview(&scene, &chip, &po)) {
        if (previewOn) { shell->viewport->setExportPreview({}, {}); shell->layoutDesignOverlays(); }
        previewOn = false;
        return;
    }
    shell->viewport->setExportPreview(scene, chip);
    shell->viewport->setExportPreviewOverlay(po);
    previewOn = true;
    shell->layoutDesignOverlays();
}

ReadonlyViewer *SequenceController::openViewer()
{
    Fluid::DesignScene scene;
    QString chip;
    StlExport::PreviewOverlay po;
    if (!framePreview(&scene, &chip, &po)) return nullptr;
    const int shown = shownFrame();
    if (!viewer) {
        // Opened over the main window, so it lands where that window is.
        auto *v = new ReadonlyViewer;
        if (shell) v->move(shell->window()->geometry().topLeft() + QPoint(48, 48));
        viewer = v;
    }
    auto *v = viewerWindow();
    v->showFrame(scene, chip, po, frames.frames[shown].name, frameTriangles(shown));
    v->show();
    return v;
}

ReadonlyViewer *SequenceController::viewerWindow() const { return static_cast<ReadonlyViewer *>(viewer.data()); }

// ---- view -------------------------------------------------------------------

QWidget *SequenceController::buildView()
{
    auto *page = new QWidget;
    page->setObjectName("sequencePage");
    view = page;
    page->installEventFilter(this);
    connect(page, &QObject::destroyed, this, [this] { QTimer::singleShot(0, this, &SequenceController::updatePreview); });
    auto *outer = new QVBoxLayout(page);
    auto *heading = new QLabel("Saved sequence / Read-only");
    QFont bold = heading->font(); bold.setBold(true); heading->setFont(bold);
    outer->addWidget(heading);

    auto *folderRow = new QHBoxLayout;
    auto *folderLabel = new QLabel; folderLabel->setObjectName("sequence_folder");
    folderLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *choose = new QPushButton("Choose folder..."); choose->setObjectName("sequence_choose");
    choose->setToolTip("List the .fe and .dmp files of a folder as frames. They are read in a separate engine; the live model is not changed.");
    folderRow->addWidget(folderLabel, 1); folderRow->addWidget(choose);
    outer->addLayout(folderRow);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *filterBox = new QComboBox; filterBox->setObjectName("sequence_filter");
    for (auto f : {Sequence::Filter::FeAndDmp, Sequence::Filter::Fe, Sequence::Filter::Dmp})
        filterBox->addItem(Sequence::filterLabel(f), int(f));
    filterBox->setCurrentIndex(filterBox->findData(int(filt)));
    auto *orderBox = new QComboBox; orderBox->setObjectName("sequence_order");
    for (auto o : {Sequence::Order::Key, Sequence::Order::Name, Sequence::Order::Modified})
        orderBox->addItem(Sequence::orderLabel(o), int(o));
    orderBox->setCurrentIndex(orderBox->findData(int(ord)));
    orderBox->setToolTip("Number in name orders by the last number in each file name and shows skipped numbers as missing frames.");
    form->addRow("Filter", filterBox);
    form->addRow("Order", orderBox);
    outer->addLayout(form);
    auto *lock = new QCheckBox("Lock camera across frames"); lock->setObjectName("sequence_lockCamera");
    lock->setToolTip("Frame the union of all ready frames, so the surface moves within one fixed view.");
    lock->setChecked(locked);
    outer->addWidget(lock);

    auto *table = new QTableWidget(0, 4); table->setObjectName("sequence_table");
    table->setHorizontalHeaderLabels({"Frame", "Number", "Source", "State"});
    table->verticalHeader()->hide();
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for (int col : {0, 1, 3}) table->horizontalHeader()->setSectionResizeMode(col, QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table->setTextElideMode(Qt::ElideMiddle);
    table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(table);

    auto *controls = new QHBoxLayout;
    auto *prev = new QPushButton("◀"); prev->setObjectName("sequence_prev"); prev->setToolTip("Previous frame");
    auto *playButton = new QPushButton("Play"); playButton->setObjectName("sequence_play");
    playButton->setToolTip("Advance one equilibrium per step; pauses at a missing or malformed frame");
    auto *next = new QPushButton("▶"); next->setObjectName("sequence_next"); next->setToolTip("Next frame");
    for (auto *b : {prev, next}) b->setFixedWidth(b->fontMetrics().horizontalAdvance("MM") + 16);
    playButton->setFixedWidth(playButton->fontMetrics().horizontalAdvance("Pause") + 24);
    auto *position = new QLabel; position->setObjectName("sequence_position");
    controls->addWidget(prev); controls->addWidget(playButton); controls->addWidget(next); controls->addWidget(position, 1);
    outer->addLayout(controls);
    auto *note = new QLabel("Each frame is an equilibrium. Playback pauses at the missing file.");
    note->setObjectName("sequence_note"); note->setWordWrap(true);
    outer->addWidget(note);
    auto *gaps = new QLabel; gaps->setObjectName("sequence_gaps"); gaps->setWordWrap(true);
    outer->addWidget(gaps);
    auto *status = new QLabel; status->setObjectName("sequence_status"); status->setWordWrap(true);
    outer->addWidget(status);
    // D-EXP-8 Overlays group (Screen 13).
    auto *overlayHeading = new QLabel("Overlays");
    overlayHeading->setFont(bold);
    outer->addWidget(overlayHeading);
    auto *overlayForm = new QFormLayout;
    overlayForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *colourBox = new QComboBox; colourBox->setObjectName("sequence_facetColour");
    colourBox->addItem("None", false);
    colourBox->addItem("Mean curvature", true);
    colourBox->setToolTip("Colour facets by the engine's vertex mean curvature (1/model length), positive where the surface "
                          "bends away from its facet normals. A facet takes the mean of its supported corners.");
    auto *scaleBox = new QComboBox; scaleBox->setObjectName("sequence_scale");
    scaleBox->addItem("Fixed across frames", true);
    scaleBox->addItem("Per frame", false);
    scaleBox->setToolTip("Fixed: one colour range over all ready frames, so colours compare between frames.");
    overlayForm->addRow("Facet colour", colourBox);
    overlayForm->addRow("Scale", scaleBox);
    outer->addLayout(overlayForm);
    auto *curvatureNote = new QLabel; curvatureNote->setObjectName("sequence_curvature"); curvatureNote->setWordWrap(true);
    outer->addWidget(curvatureNote);
    auto *centroidBox = new QCheckBox("Volume centroid"); centroidBox->setObjectName("sequence_centroid");
    centroidBox->setToolTip("Mark the centroid of each closed body's facet volume. Open bodies (closed by a wall or "
                            "constraint) have none.");
    outer->addWidget(centroidBox);
    auto *centroidNote = new QLabel; centroidNote->setObjectName("sequence_centroidText"); centroidNote->setWordWrap(true);
    outer->addWidget(centroidNote);
    auto *massRow = new QFormLayout;
    auto *massText = new QLabel; massText->setObjectName("sequence_massCenter"); massText->setWordWrap(true);
    massText->setToolTip("Density-weighted center of the closed bodies, sum(rho V c) / sum(rho V); unavailable when a body "
                         "has no density.");
    massRow->addRow("Mass center", massText);
    outer->addLayout(massRow);
    auto overlayRefresh = [this, colourBox, scaleBox, curvatureNote, centroidBox, centroidNote, massText] {
        const QSignalBlocker b1(colourBox), b2(scaleBox), b3(centroidBox);
        const auto &t = Theme::tokens(Theme::current());
        colourBox->setCurrentIndex(colourOn ? 1 : 0);
        scaleBox->setCurrentIndex(fixedOn ? 0 : 1);
        scaleBox->setEnabled(colourOn);
        centroidBox->setChecked(centroidOn);
        curvatureNote->setText(colourOn ? curvatureText() : QString());
        curvatureNote->setVisible(colourOn);
        centroidNote->setText(centroidOn ? centroidText() : QString());
        centroidNote->setVisible(centroidOn);
        massText->setText(massCenterText());
        for (QLabel *l : {curvatureNote, centroidNote, massText})
            l->setStyleSheet(QString("color: %1;").arg(t.mutedText.name()));
    };
    overlayRefresh();
    connect(this, &SequenceController::changed, page, overlayRefresh);
    connect(colourBox, &QComboBox::activated, this, [this, colourBox](int) { setCurvatureColour(colourBox->currentData().toBool()); });
    connect(scaleBox, &QComboBox::activated, this, [this, scaleBox](int) { setFixedScale(scaleBox->currentData().toBool()); });
    connect(centroidBox, &QCheckBox::toggled, this, [this](bool on) { setShowCentroid(on); });

    auto *trust = new QLabel("Frames are read by a separate sandboxed engine; a datafile's own commands are not run. "
                             "Preview leaves the live session unchanged.");
    trust->setObjectName("sequence_trust"); trust->setWordWrap(true);
    outer->addWidget(trust);
    outer->addStretch(1);
    // D-EXP-9 (Screen 13): the read-only viewer, a separate window showing a
    // snapshot of the shown frame.
    auto *viewerRow = new QHBoxLayout;
    auto *viewerButton = new QPushButton("Open read-only viewer...");
    viewerButton->setObjectName("sequence_openViewer");
    viewerButton->setToolTip("Open the shown frame in a separate read-only window to rotate and inspect it. "
                             "No edits, scripts, autosave or study launch; the live session is unchanged.");
    viewerRow->addStretch(1);
    viewerRow->addWidget(viewerButton);
    outer->addLayout(viewerRow);
    connect(viewerButton, &QPushButton::clicked, this, [this] { openViewer(); });

    auto refresh = [this, folderLabel, table, prev, next, playButton, position, gaps, status, lock, viewerButton, page] {
        const QSignalBlocker block(table);   // rebuilding rows must not select a frame
        const auto &t = Theme::tokens(Theme::current());
        // The folder's own name; the full path is the tooltip (a dock is narrow).
        folderLabel->setText(dir.isEmpty() ? QString("No folder chosen") : "Folder: " + QFileInfo(dir).fileName());
        folderLabel->setToolTip(QDir::toNativeSeparators(dir));
        lock->setChecked(locked);
        const auto &fs = frames.frames;
        table->setRowCount(int(fs.size()));
        for (int i = 0; i < fs.size(); ++i) {
            const auto &f = fs[i];
            auto set = [&](int col, const QString &text) {
                auto *item = table->item(i, col);
                if (!item) { item = new QTableWidgetItem; table->setItem(i, col, item); }
                item->setText(text);
                item->setToolTip(f.problem);
                item->setForeground(col == 3 && (f.state == State::Missing || f.state == State::Malformed)
                                        ? QBrush(t.cautionText) : QBrush());
            };
            set(0, QString("%1").arg(i + 1, 2, 10, QLatin1Char('0')));
            set(1, f.hasKey ? f.keyText : QString("-"));
            set(2, f.name);
            set(3, Sequence::stateLabel(f.state));
        }
        // Rows fit the table up to about ten frames; beyond that it scrolls.
        int h = 2 * table->frameWidth() + table->horizontalHeader()->sizeHint().height();
        for (int i = 0; i < std::min(int(fs.size()), 10); ++i) h += table->verticalHeader()->sectionSize(i);
        table->setFixedHeight(std::max(h, 2 * table->frameWidth() + table->horizontalHeader()->sizeHint().height() + 24));
        if (pb.current >= 0 && pb.current < fs.size()) table->selectRow(pb.current);
        else table->clearSelection();
        prev->setEnabled(pb.current > 0);
        next->setEnabled(pb.current >= 0 && pb.current < fs.size() - 1);
        playButton->setText(pb.playing ? "Pause" : "Play");
        playButton->setEnabled(!fs.isEmpty());
        viewerButton->setEnabled(shownFrame() >= 0);
        position->setText(pb.position(int(fs.size())));
        gaps->setText(frames.note);
        gaps->setStyleSheet(QString("color: %1;").arg(t.mutedText.name()));
        QString text = pb.paused.isEmpty() ? message : pb.paused + "\n" + message;
        if (pb.current >= 0 && pb.current < fs.size() && !fs[pb.current].problem.isEmpty())
            text = fs[pb.current].problem + "\n" + text;
        status->setText(text);
        status->setStyleSheet(QString("color: %1;").arg(t.mutedText.name()));
        QTimer::singleShot(0, page, [this] { fitPage(); });
    };
    refresh();
    connect(this, &SequenceController::changed, page, refresh);
    connect(choose, &QPushButton::clicked, this, [this, page] {
        const QString d = chooseFolder ? chooseFolder()
                                       : QFileDialog::getExistingDirectory(page, "Choose a sequence folder",
                                             dir.isEmpty() && shell && !shell->designPath.isEmpty() ? QFileInfo(shell->designPath).absolutePath() : dir);
        if (!d.isEmpty()) openFolder(d);
    });
    connect(filterBox, &QComboBox::activated, this, [this, filterBox](int) { setFilter(Sequence::Filter(filterBox->currentData().toInt())); });
    connect(orderBox, &QComboBox::activated, this, [this, orderBox](int) { setOrder(Sequence::Order(orderBox->currentData().toInt())); });
    connect(lock, &QCheckBox::toggled, this, [this](bool on) { setLockCamera(on); });
    connect(table, &QTableWidget::currentCellChanged, this, [this](int row, int, int, int) { if (row != pb.current) select(row); });
    connect(prev, &QPushButton::clicked, this, [this] { step(-1); });
    connect(next, &QPushButton::clicked, this, [this] { step(1); });
    connect(playButton, &QPushButton::clicked, this, [this] { if (pb.playing) pause(); else play(); });
    return page;
}

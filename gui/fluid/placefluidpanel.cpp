// gui/fluid/placefluidpanel.cpp
#include "theme.h"
#include "placefluidpanel.h"
#include "checksmodel.h"
#include "fluidshape.h"
#include "units.h"
#include "../shell.h"
#include "../theme.h"
#include "../viewcube.h"
#include <QButtonGroup>
#include <QComboBox>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStatusBar>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>
#include <memory>

namespace {
struct ShapeCard { const char *key, *label, *object, *text; };
const ShapeCard shapeCards[] = {
    {"drop", "Drop", "placeShapeDrop", "A drop on the wall at the clicked point"},
    {"plug", "Plug", "placeShapePlug", "Liquid filling the channel between two menisci"},
    {"sleeve", "Sleeve", "placeShapeSleeve", "An annulus coating the wall around an open core"},
    {"bridge", "Bridge", "placeShapeBridge", "A column across the channel to the opposite wall"},
    {"blob", "Blob", "placeShapeBlob", "A sphere clipped by the wall, from a centre and a radius"},
    {"solid", "From solid", "placeShapeSolid", "A free drop from a closed construction extrusion"},
};
QString shapeLabel(const QString &key)
{
    for (const auto &c : shapeCards) if (key == c.key) return c.label;
    return key;
}
// The cards keep the plain text ink, not the muted one of a segment button.
void drawCard(QAbstractButton *card)
{
    const QString key = card->property("shapeKey").toString();
    card->setIcon(Theme::icon(key == "solid" ? QString("ev-extrude") : "ev-shape-" + key));
}
}

PlaceFluidPanel::PlaceFluidPanel(QWidget *viewportCentre, Shell *owner, const Fluid::Id &hostId)
    : QFrame(viewportCentre), shell(owner),
      controller(owner->design, [owner](const Fluid::FluidDesign &after, const QString &what) { owner->applyDesignEdit(after, what); })
{
    setObjectName("fluidPlaceDialog");
    setFrameShape(QFrame::StyledPanel);
    setAutoFillBackground(true);
    setFocusPolicy(Qt::StrongFocus);
    controller.request.host = hostId;
    if (!Fluid::tubeWallHosts(shell->design).contains(hostId))
        controller.request.shape = "solid";
    auto column = new QVBoxLayout(this);
    column->setContentsMargins(12, 10, 12, 10);
    column->setSpacing(8);
    auto title = new QLabel("Place fluid");
    title->setObjectName("placeTitle");
    QFont bold = title->font(); bold.setBold(true); title->setFont(bold);
    column->addWidget(title);
    auto row = new QHBoxLayout;
    row->setSpacing(4);
    cards = new QButtonGroup(this);
    cards->setExclusive(true);
    for (const auto &c : shapeCards) {
        auto card = new QToolButton;
        card->setObjectName(c.object);
        card->setText(c.label);
        card->setToolTip(c.text);
        card->setProperty("shapeKey", QString(c.key));
        card->setIconSize(QSize(24, 24));
        card->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        card->setCheckable(true);
        card->setProperty("role", "segment");   // pick-one shape cards (D-253); icon stays the Evolver card icon
        card->setMinimumSize(56, 52);
        card->setChecked(controller.request.shape == c.key);
        cards->addButton(card);
        drawCard(card);
        row->addWidget(card);
        const QString key = c.key;
        connect(card, &QToolButton::toggled, this, [this, key](bool on) {
            if (!on) return;
            controller.request.shape = key;
            syncFields();
            schedule();
        });
    }
    column->addLayout(row);
    description = new QLabel;
    description->setObjectName("placeShapeDescription");
    description->setWordWrap(true);
    column->addWidget(description);
    form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight);
    hostBox = new QComboBox;
    hostBox->setObjectName("placeHost");
    for (const auto &id : Fluid::placeFluidHosts(shell->design)) {
        const auto *f = shell->design.feature(id);
        hostBox->addItem(f ? f->name : id, id);
    }
    hostBox->setCurrentIndex(qMax(0, hostBox->findData(hostId)));
    if (hostBox->count() && controller.request.host.isEmpty())
        controller.request.host = hostBox->currentData().toString();
    form->addRow("Host", hostBox);
    connect(hostBox, &QComboBox::activated, this, [this](int) {
        controller.request.host = hostBox->currentData().toString();
        controller.request.anchorS.clear(); controller.request.anchorW.clear();
        controller.request.centre.clear(); cornerBox->clear();
        if (!Fluid::tubeWallHosts(shell->design).contains(controller.request.host))
            findChild<QToolButton *>("placeShapeSolid")->setChecked(true);
        syncFields(); schedule();
    });
    sourceBox = new QComboBox;
    sourceBox->setObjectName("placeSourceSolid");
    for (const auto &id : Fluid::solidSeedSources(shell->design))
        sourceBox->addItem(shell->design.feature(id)->name, id);
    controller.request.source = sourceBox->currentData().toString();
    form->addRow("Source solid", sourceBox);
    connect(sourceBox, &QComboBox::activated, this, [this](int) {
        controller.request.source = sourceBox->currentData().toString();
        schedule();
    });
    auto volumeRow = new QWidget;
    auto volumeLayout = new QHBoxLayout(volumeRow);
    volumeLayout->setContentsMargins(0, 0, 0, 0);
    volume = new QLineEdit(controller.request.volume);
    volume->setObjectName("placeVolume");
    mode = new QComboBox;
    mode->setObjectName("placeVolumeMode");
    mode->addItem(shell->design.units.system == "dimensionless" ? "L^3" : Fluid::effectiveUnits(shell->design.units).length + "^3", "physical");
    if (!shell->design.reportScales.isDefault())
        mode->addItem("V*", "normalized");
    volumeLayout->addWidget(volume, 1);
    volumeLayout->addWidget(mode);
    form->addRow("Volume", volumeRow);
    connect(volume, &QLineEdit::textEdited, this, [this](const QString &text) { controller.request.volume = text; schedule(); });
    connect(mode, &QComboBox::activated, this, [this](int) { controller.request.volumeMode = mode->currentData().toString(); schedule(); });
    thickness = new QLineEdit;
    thickness->setObjectName("placeThickness");
    thickness->setPlaceholderText("0.15 x inradius");
    form->addRow("Thickness", thickness);
    connect(thickness, &QLineEdit::textEdited, this, [this](const QString &text) { controller.request.thickness = text; schedule(); });
    radius = new QLineEdit;
    radius->setObjectName("placeRadius");
    form->addRow("Radius", radius);
    connect(radius, &QLineEdit::textEdited, this, [this](const QString &text) { controller.request.radius = text; if (cornerBox->currentIndex() > 0) syncFields(); schedule(); });
    cornerBox = new QComboBox;
    cornerBox->setObjectName("placeCorner");
    cornerBox->setToolTip("Start across a sharp corner. Pick the wall first to set the axial position.");
    form->addRow("Placement", cornerBox);
    connect(cornerBox, &QComboBox::activated, this, [this](int index) {
        if (!index) {
            controller.request.anchorS.clear();
            controller.request.centre.clear();
        }
        syncFields();
        schedule();
    });
    anchor = new QLabel;
    anchor->setObjectName("placeAnchor");
    anchor->setWordWrap(true);
    form->addRow("Anchor", anchor);
    volumes = new QLabel;
    volumes->setObjectName("placeVolumes");
    volumes->setWordWrap(true);
    form->addRow("Seed", volumes);
    column->addLayout(form);
    checksStrip = new QWidget;
    checksStrip->setObjectName("placeChecks");
    checksRows = new QVBoxLayout(checksStrip);
    checksRows->setContentsMargins(0, 0, 0, 0);
    checksRows->setSpacing(4);
    column->addWidget(checksStrip);
    reason = new QLabel;
    reason->setObjectName("placeReason");
    reason->setWordWrap(true);
    column->addWidget(reason);
    auto buttons = new QHBoxLayout;
    buttons->addStretch();
    auto cancel = new QPushButton("Cancel");
    cancel->setObjectName("placeCancel");
    ok = new QPushButton("OK");
    ok->setObjectName("placeOk");
    ok->setDefault(true);
    Theme::setRole(cancel, "command");
    Theme::setRole(ok, "primary");
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    column->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, this, [this] { reject(); });
    connect(ok, &QPushButton::clicked, this, [this] { accept(); });
    debounce = new QTimer(this);
    debounce->setSingleShot(true);
    debounce->setInterval(250);
    connect(debounce, &QTimer::timeout, this, [this] { rebuild(); });
    setFixedWidth(360);
    syncFields();
    show();
    raise();
    if (shell->viewport) shell->viewport->installEventFilter(this);
    reposition();
    rebuild();
    setFocus();
}

void PlaceFluidPanel::syncFields()
{
    const QString shape = controller.request.shape;
    const bool tube = Fluid::tubeWallHosts(shell->design).contains(controller.request.host);
    for (auto *card : cards->buttons())
        card->setEnabled(tube || card->property("shapeKey").toString() == "solid");
    for (const auto &c : shapeCards) if (shape == c.key) description->setText(c.text);
    const auto setRow = [this](QWidget *w, bool visible) { form->setRowVisible(w, visible); };
    setRow(volume->parentWidget(), shape != "blob");
    setRow(thickness, shape == "sleeve");
    setRow(radius, shape == "blob");
    setRow(sourceBox, shape == "solid");
    setRow(anchor, shape != "solid");
    const int selected = cornerBox->currentIndex() > 0 ? cornerBox->currentData().toInt() : -1;
    cornerBox->clear();
    cornerBox->addItem("Pick on wall", -1);
    if (tube && (shape == "drop" || shape == "blob" || shape == "bridge")) {
        Fluid::Feature probe; probe.dims["host"] = controller.request.host;
        QString why;
        if (const auto host = Fluid::fluidShapeHost(shell->design, probe, &why)) {
            for (int segment : host->sharpCorners)
                cornerBox->addItem(QString("Corner %1").arg(segment + 1), segment);
            if (host->sharpCorners.contains(selected) &&
                Fluid::anchorAtCorner(shell->design, controller.request, selected, &why))
                cornerBox->setCurrentIndex(cornerBox->findData(selected));
        }
    }
    setRow(cornerBox, cornerBox->count() > 1);
    const auto &r = controller.request;
    if (shape == "blob")
        anchor->setText(r.centre.isEmpty() ? "Click the wall to set the centre" : "Centre " + [&] { QStringList p; for (const auto &x : r.centre.split(',')) p << QString::number(x.toDouble(), 'g', 4); return p.join(", "); }());
    else if (r.anchorS.isEmpty())
        anchor->setText(shape == "plug" || shape == "sleeve" ? "Axial position 0; click the wall to move it" : "Profile start; click the wall to move it");
    else
        anchor->setText("s " + QString::number(r.anchorS.toDouble(), 'g', 4) + ", w " + QString::number(r.anchorW.toDouble(), 'g', 4));
    adjustSize();
}

void PlaceFluidPanel::schedule()
{
    ++generation;
    volumes->setProperty("seedVolume", QString());
    ok->setEnabled(false);
    debounce->start();
}

void PlaceFluidPanel::rebuild()
{
    const int mine = ++generation;
    QString why;
    const auto candidate = controller.candidate(&why);
    if (!candidate) {
        reason->setText(why);
        volumes->setText("—");
        showChecks({}, nullptr);
        ok->setEnabled(false);
        shell->endDesignPreview();
        return;
    }
    reason->setText(candidate->suppressed.isEmpty() ? QString() : "Suppresses " + candidate->suppressed.join(", ") + " on this wall");
    showChecks({}, nullptr);
    // The candidate checks can mesh the construction source, so run them
    // with the seed preview and discard both when a newer edit takes over.
    auto result = std::make_shared<std::pair<double, int>>(NAN, 0);
    auto failure = std::make_shared<QString>();
    const auto design = candidate->design;
    const auto feature = candidate->feature;
    const auto checks = std::make_shared<QVector<Fluid::DesignCheck>>();
    auto thread = QThread::create([candidate = *candidate, feature, result, failure, checks] {
        *checks = Fluid::placeChecks(candidate);
        const auto &design = candidate.design;
        const auto *f = design.feature(feature);
        QString why;
        const Fluid::Evaluator e(design);
        const double h = e.length(f && !f->meshLength.isEmpty() ? f->meshLength : design.mesh.targetLength, &why).value_or(NAN);
        if (!f || !(h > 0)) { *failure = why.isEmpty() ? QString("No seed mesh") : why; return; }
        const auto mesh = Fluid::fluidShapeMesh(design, *f, e, h);
        if (!mesh.errors.isEmpty()) { *failure = mesh.errors.join("; "); return; }
        *result = {mesh.seedVolume, int(mesh.mesh.triangles.size())};
    });
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, thread, [thread] { thread->wait(); });
    QPointer<PlaceFluidPanel> self(this);
    const QString requested = controller.request.shape == "blob" ? QString() : controller.request.volume;
    connect(thread, &QThread::finished, thread, [self, thread, mine, candidate = *candidate, design, result, failure, requested, checks] {
        thread->deleteLater();
        if (!self || self->done || mine != self->generation) return;
        self->showChecks(*checks, &candidate);
        if (!failure->isEmpty()) {
            self->volumes->setText(*failure);
            self->ok->setEnabled(false);
            self->shell->endDesignPreview();
            return;
        }
        const auto unit = Fluid::effectiveUnits(design.units).length;
        const QString seed = QString::number(Fluid::fromSI(Fluid::Quantity::Volume, unit, result->first), 'g', 6);
        self->volumes->setText("seed " + seed + (requested.isEmpty() ? QString() : ", requested " + requested) + QString(" (%1 triangles)").arg(result->second));
        self->volumes->setProperty("seedVolume", seed);
        self->ok->setEnabled(!Fluid::placeBlocked(*checks));
        self->shell->previewDesign(design);
    });
    thread->start();
}

QString PlaceFluidPanel::seedVolumeText() const { return volumes->property("seedVolume").toString(); }

void PlaceFluidPanel::showChecks(const QVector<Fluid::DesignCheck> &checks, const Fluid::PlaceCandidate *candidate)
{
    while (auto item = checksRows->takeAt(0)) { delete item->widget(); delete item; }
    const auto &tokens = Theme::tokens(Theme::current());
    for (const auto &check : checks) {
        auto line = new QWidget;
        auto layout = new QHBoxLayout(line);
        layout->setContentsMargins(0, 0, 0, 0);
        auto text = new QLabel((check.severity == Fluid::DesignCheck::Error ? "Error: " : check.severity == Fluid::DesignCheck::Warning ? "Warning: " : "") + check.message);
        text->setObjectName("placeCheck_" + check.code);
        text->setWordWrap(true);
        if (check.severity == Fluid::DesignCheck::Error) text->setStyleSheet("color: #e5484d;");
        else if (check.severity == Fluid::DesignCheck::Warning) text->setStyleSheet(QString("color: %1;").arg(tokens.warning.name()));
        layout->addWidget(text, 1);
        if (candidate && !check.fix.isEmpty()) {
            auto fix = new QPushButton(check.fixLabel.isEmpty() ? QString("Fix") : check.fixLabel);
            fix->setObjectName("placeFix_" + check.code);
            Theme::setRole(fix, "command", "check");
            layout->addWidget(fix);
            const auto design = candidate->design;
            const auto feature = candidate->feature;
            connect(fix, &QPushButton::clicked, this, [this, design, feature, check] {
                const auto after = Fluid::applyRowFix(design, check);
                const auto *f = after ? after->feature(feature) : nullptr;
                if (!f) return;
                // A fix edits the candidate; read the shape back into the request.
                auto &r = controller.request;
                r.shape = f->dims.value("shape", r.shape);
                r.anchorS = f->dims.value("anchor_s"); r.anchorW = f->dims.value("anchor_w");
                if (f->dims.contains("volume")) r.volume = f->dims.value("volume");
                if (f->dims.contains("centre")) r.centre = f->dims.value("centre");
                if (f->dims.contains("host")) r.host = f->dims.value("host");
                for (auto button : cards->buttons()) button->setChecked(button->property("shapeKey").toString() == r.shape);
                volume->setText(r.volume);
                syncFields();
                schedule();
            });
        }
        checksRows->addWidget(line);
    }
    checksStrip->setVisible(!checks.isEmpty());
    adjustSize();
}

bool PlaceFluidPanel::picked(const Fluid::Vec3 &point)
{
    if (controller.request.shape == "solid") return true;
    QString why;
    if (!Fluid::anchorFromPoint(shell->design, controller.request, point, &why)) {
        reason->setText(why);
        return false;
    }
    cornerBox->setCurrentIndex(0);
    syncFields();
    schedule();
    return true;
}

void PlaceFluidPanel::hovered(const Fluid::Vec3 &point, bool onHost)
{
    if (!shell->viewport) return;
    shell->viewport->designMarkers.clear();
    if (onHost && controller.request.shape != "solid") {
        Fluid::Feature probe;
        probe.dims["host"] = controller.request.host;
        const auto host = Fluid::fluidShapeHost(shell->design, probe, nullptr);
        const auto anchorAt = host ? Fluid::nearestWallAnchor(*host, point) : std::nullopt;
        if (anchorAt) {
            const QString shape = controller.request.shape;
            // Plugs and sleeves follow the axial position; the others the wall point.
            if (shape == "plug" || shape == "sleeve")
                shell->viewport->designMarkers << host->c + host->a * anchorAt->second;
            else
                shell->viewport->designMarkers << Fluid::prismPoint(*host, anchorAt->first, anchorAt->second);
        }
    }
    shell->viewport->update();
}

void PlaceFluidPanel::accept()
{
    if (done) return;
    if (debounce->isActive()) { debounce->stop(); rebuild(); }
    QString why;
    const auto candidate = controller.candidate(&why);
    const QStringList suppressed = candidate ? candidate->suppressed : QStringList();
    if (!controller.accept(&why)) {
        reason->setText(why);
        return;
    }
    if (!suppressed.isEmpty())
        shell->notify("Placed " + shapeLabel(controller.request.shape) + "; suppressed " + suppressed.join(", ") + " on the same wall (one active starting shape per wall)", 8000);
    finish(true);
}

void PlaceFluidPanel::reject()
{
    if (done) return;
    controller.cancel();
    finish(false);
}

void PlaceFluidPanel::finish(bool accepted)
{
    done = true;
    debounce->stop();
    if (shell->viewport) {
        shell->viewport->removeEventFilter(this);
        shell->viewport->designMarkers.clear();
    }
    if (!accepted) shell->endDesignPreview();
    if (finished) finished(accepted);
    hide();
    deleteLater();
}

void PlaceFluidPanel::changeEvent(QEvent *event)
{
    QFrame::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && cards)
        for (auto *card : cards->buttons()) drawCard(card);
}

void PlaceFluidPanel::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) { reject(); return; }
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && ok->isEnabled()) { accept(); return; }
    QFrame::keyPressEvent(event);
}

bool PlaceFluidPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Resize) reposition();
    if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) { reject(); return true; }
    return QFrame::eventFilter(watched, event);
}

void PlaceFluidPanel::reposition()
{
    auto centre = parentWidget();
    if (!centre || !shell->viewport) return;
    const auto cube = ViewCube::layout(shell->viewport->rect());
    const auto cubeBottom = shell->viewport->mapTo(centre, QPoint(0, qRound(cube.cube.bottom())));
    move(qMax(0, centre->width() - width() - 14), cubeBottom.y() + 14);
}

// gui/fluid/placefluidpanel.cpp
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
};
QString shapeLabel(const QString &key)
{
    for (const auto &c : shapeCards) if (key == c.key) return c.label;
    return key;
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
        card->setIcon(Theme::icon(QString("ev-shape-") + c.key));
        card->setIconSize(QSize(24, 24));
        card->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        card->setCheckable(true);
        card->setMinimumSize(56, 52);
        card->setChecked(controller.request.shape == c.key);
        cards->addButton(card);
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
    for (const auto &id : Fluid::tubeWallHosts(shell->design)) {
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
        syncFields(); schedule();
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
    connect(radius, &QLineEdit::textEdited, this, [this](const QString &text) { controller.request.radius = text; schedule(); });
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
    for (const auto &c : shapeCards) if (shape == c.key) description->setText(c.text);
    const auto setRow = [this](QWidget *w, bool visible) { form->setRowVisible(w, visible); };
    setRow(volume->parentWidget(), shape != "blob");
    setRow(thickness, shape == "sleeve");
    setRow(radius, shape == "blob");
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
    const auto checks = Fluid::placeChecks(*candidate);
    showChecks(checks, &*candidate);
    // The seed mesh and its volume come from a worker; the UI never waits for it.
    auto result = std::make_shared<std::pair<double, int>>(NAN, 0);
    auto failure = std::make_shared<QString>();
    const auto design = candidate->design;
    const auto feature = candidate->feature;
    auto thread = QThread::create([design, feature, result, failure] {
        const auto *f = design.feature(feature);
        QString why;
        const Fluid::Evaluator e(design);
        const auto profile = f ? Fluid::fluidShapeHost(design, *f, &why) : std::nullopt;
        const double h = e.length(f && !f->meshLength.isEmpty() ? f->meshLength : design.mesh.targetLength, &why).value_or(NAN);
        if (!f || !profile || !(h > 0)) { *failure = why.isEmpty() ? QString("No seed mesh") : why; return; }
        const auto mesh = Fluid::fluidShapeMesh(design, *f, e, h);
        if (!mesh.errors.isEmpty()) { *failure = mesh.errors.join("; "); return; }
        *result = {Fluid::shapeVolume(mesh, *profile), int(mesh.mesh.triangles.size())};
    });
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, thread, [thread] { thread->wait(); });
    QPointer<PlaceFluidPanel> self(this);
    const QString requested = controller.request.shape == "blob" ? QString() : controller.request.volume;
    const bool blocked = Fluid::placeBlocked(checks);
    connect(thread, &QThread::finished, thread, [self, thread, mine, design, result, failure, requested, blocked] {
        thread->deleteLater();
        if (!self || self->done || mine != self->generation) return;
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
        self->ok->setEnabled(!blocked);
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
                for (auto button : cards->buttons()) button->setChecked(button->text().toLower() == r.shape);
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
    QString why;
    if (!Fluid::anchorFromPoint(shell->design, controller.request, point, &why)) {
        reason->setText(why);
        return false;
    }
    syncFields();
    schedule();
    return true;
}

void PlaceFluidPanel::hovered(const Fluid::Vec3 &point, bool onHost)
{
    if (!shell->viewport) return;
    shell->viewport->designMarkers.clear();
    if (onHost) {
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
        shell->statusBar()->showMessage("Placed " + shapeLabel(controller.request.shape) + "; suppressed " + suppressed.join(", ") + " on the same wall (one active starting shape per wall)", 8000);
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

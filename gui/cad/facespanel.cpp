#include "facespanel.h"
#include "cadshell.h"
#include "recognise.h"
#include "../shell.h"
#include "../fluid/units.h"
#include "../fluid/vecmath.h"
#include <QDockWidget>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace Cad {
namespace {
const QColor Metal("#9aa3ad");

// View state of the Faces panel, owned by the shell; never in the Undo stack.
struct FaceState : QObject {
    Fluid::Id reference;
    const RefData *data = nullptr;
    QSet<int> selected;
    double hatch = 1;
    bool updating = false;
    QPointer<QDockWidget> dock;
    QPointer<QTreeWidget> list;
    QPointer<QLabel> summary;
};

FaceState &state(const Shell &shell)
{
    auto &owner = const_cast<Shell &>(shell);
    if (auto s = owner.findChild<QObject *>("cadFaceState", Qt::FindDirectChildrenOnly))
        return *static_cast<FaceState *>(s);
    auto s = new FaceState;
    s->setObjectName("cadFaceState");
    s->setParent(&owner);
    return *s;
}

QString typeName(const RefFace &f)
{
    if (f.freeform || f.surface.type == Fluid::SurfaceType::Freeform)
        return "Freeform";
    switch (f.surface.type) {
    case Fluid::SurfaceType::Plane: return "Plane";
    case Fluid::SurfaceType::Cylinder: return "Cylinder";
    case Fluid::SurfaceType::Sphere: return "Sphere";
    case Fluid::SurfaceType::Cone: return "Cone";
    case Fluid::SurfaceType::Torus: return "Torus";
    default: return "Freeform";
    }
}

QIcon swatch(const QColor &c, bool hatched, qreal dpr)
{
    QPixmap pixmap(QSize(14, 14) * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(c.darker(140), 1));
    p.setBrush(hatched ? QBrush(c, Qt::BDiagPattern) : QBrush(c));
    p.drawRoundedRect(QRectF(1.5, 1.5, 11, 11), 2, 2);
    return QIcon(pixmap);
}

void showSelection(Shell &shell)
{
    auto &st = state(shell);
    if (!st.list || !st.data)
        return;
    st.updating = true;
    for (int i = 0; i < st.list->topLevelItemCount(); ++i) {
        auto item = st.list->topLevelItem(i);
        item->setSelected(st.selected.contains(item->data(0, Qt::UserRole).toInt()));
    }
    st.updating = false;
    int fitted = 0;
    for (const auto &f : st.data->faces)
        fitted += !(f.freeform || f.surface.type == Fluid::SurfaceType::Freeform);
    st.summary->setText(QString("%1 faces · %2 fitted · %3 freeform · selection: %4")
                            .arg(st.data->faces.size()).arg(fitted).arg(st.data->faces.size() - fitted).arg(st.selected.size()));
}

void populate(Shell &shell)
{
    auto &st = state(shell);
    if (!st.list)
        return;
    st.updating = true;
    st.list->clear();
    st.updating = false;
    if (!st.data)
        return;
    // Fits are shown in the reference's own file units, as the import chose them.
    const QString units = st.data->units.isEmpty() ? QString("m") : st.data->units;
    const auto L = [&](double si, int digits = 5) {
        return QString::number(Fluid::fromSI(Fluid::Quantity::Length, units, si), 'g', digits) + " " + units;
    };
    QHash<QString, int> count;
    const qreal dpr = st.list->devicePixelRatioF();
    for (int i = 0; i < st.data->faces.size(); ++i) {
        const auto &f = st.data->faces[i];
        const QString type = typeName(f);
        const bool free = type == "Freeform";
        QString fit;
        const auto &s = f.surface;
        if (free)
            fit = "no exact surface";
        else if (s.type == Fluid::SurfaceType::Plane)
            fit = QString("normal %1, %2, %3").arg(s.axis.x, 0, 'f', 3).arg(s.axis.y, 0, 'f', 3).arg(s.axis.z, 0, 'f', 3);
        else if (s.type == Fluid::SurfaceType::Cylinder || s.type == Fluid::SurfaceType::Sphere)
            fit = "R " + L(s.radius);
        else if (s.type == Fluid::SurfaceType::Cone)
            fit = QString("half-angle %1°").arg(std::atan(s.k) * 180 / M_PI, 0, 'f', 2);
        else if (s.type == Fluid::SurfaceType::Torus)
            fit = "R " + L(s.radius) + ", r " + L(s.minor);
        auto item = new QTreeWidgetItem(st.list, {QString("%1 %2").arg(type).arg(++count[type]), fit, free ? QString("—") : L(f.residual, 3)});
        item->setData(0, Qt::UserRole, i);
        item->setIcon(0, swatch(faceTypeColour(s.type, free), free, dpr));
        item->setToolTip(0, type + " face, " + QString::number(f.triangles.size()) + " triangles");
        item->setToolTip(2, "Largest distance of the face's vertices from the fitted surface");
    }
    // Name and residual fit their text; the fit column takes the rest and elides.
    st.list->header()->setStretchLastSection(false);
    st.list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    st.list->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    st.list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    showSelection(shell);
}

void ensureDock(Shell &shell)
{
    auto &st = state(shell);
    if (st.dock)
        return;
    st.dock = shell.designPanelDock("Faces", "designFacesDock");
    auto panel = new QWidget;
    panel->setObjectName("cadFacesPanel");
    auto layout = new QVBoxLayout(panel);
    st.summary = new QLabel;
    st.summary->setObjectName("cadFacesSummary");
    st.summary->setWordWrap(true);
    layout->addWidget(st.summary);
    st.list = new QTreeWidget;
    st.list->setObjectName("cadFacesList");
    st.list->setHeaderLabels({"Face", "Fit", "Residual"});
    st.list->setRootIsDecorated(false);
    st.list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    st.list->setMinimumHeight(220);
    st.list->setAccessibleName("Recognised faces");
    layout->addWidget(st.list, 1);
    auto grid = new QGridLayout;
    const struct { const char *name, *text, *tip; Helper helper; } buttons[] = {
        {"cadFacesSameType", "Same type", "Add the faces of the same surface type and size", Helper::SameType},
        {"cadFacesTangent", "Tangent chain", "Add the faces joined to the selection without a sharp edge", Helper::TangentChain},
        {"cadFacesCoplanar", "Coplanar", "Add the plane faces on the same plane as the selection", Helper::Coplanar},
        {"cadFacesWetted", "Wetted side", "Select the faces that face the fluid cavity", Helper::WettedSide}};
    int k = 0;
    for (const auto &b : buttons) {
        auto button = new QPushButton(b.text);
        button->setObjectName(b.name);
        button->setToolTip(b.tip);
        grid->addWidget(button, k / 2, k % 2);
        ++k;
        const Helper helper = b.helper;
        QObject::connect(button, &QPushButton::clicked, &shell, [&shell, helper] {
            auto &s = state(shell);
            if (s.data)
                selectFaces(shell, helperSelection(*s.data, s.selected, helper));
        });
    }
    layout->addLayout(grid);
    QObject::connect(st.list.data(), &QTreeWidget::itemSelectionChanged, &shell, [&shell] {
        auto &s = state(shell);
        if (s.updating || !s.list)
            return;
        QSet<int> chosen;
        for (auto item : s.list->selectedItems())
            chosen.insert(item->data(0, Qt::UserRole).toInt());
        if (chosen == s.selected)
            return;
        s.selected = chosen;
        showSelection(shell);
        shell.renderDesign();
    });
    if (auto scroll = qobject_cast<QScrollArea *>(st.dock->widget())) {
        scroll->setWidgetResizable(true);
        scroll->setWidget(panel);
    } else {
        st.dock->setWidget(panel);
    }
}
}

Fluid::Id activeReference(const Shell &shell) { return state(shell).reference; }
QSet<int> selectedFaces(const Shell &shell) { return state(shell).selected; }

void selectFaces(Shell &shell, const QSet<int> &faces)
{
    auto &st = state(shell);
    QSet<int> kept;
    if (st.data)
        for (int f : faces)
            if (f >= 0 && f < st.data->faces.size())
                kept.insert(f);
    st.selected = kept;
    showSelection(shell);
    shell.renderDesign();
}

bool pickReferenceFace(Shell &shell, const Fluid::DesignPick &pick, bool toggle)
{
    if (!pick.hit || pick.face > ReferenceFace)
        return false;
    const bool known = std::any_of(shell.design.references.cbegin(), shell.design.references.cend(), [&](const auto &r) { return r.id == pick.feature; });
    if (!known)
        return false;
    if (shell.designSelection != pick.feature) {
        shell.designSelection = pick.feature;
        syncFacesPanel(shell);
    }
    auto &st = state(shell);
    auto chosen = toggle ? st.selected : QSet<int>();
    if (pick.face != ReferenceFace) {
        const int face = faceFromCode(pick.face);
        if (toggle && chosen.contains(face))
            chosen.remove(face);
        else
            chosen.insert(face);
    }
    selectFaces(shell, chosen);
    return true;
}

void syncFacesPanel(Shell &shell)
{
    auto &st = state(shell);
    Fluid::Id want;
    const RefData *data = nullptr;
    for (const auto &r : shell.design.references)
        if (r.id == shell.designSelection && !r.hidden) {
            data = referenceData(shell, r);
            if (data && !data->faces.isEmpty())
                want = r.id;
            else
                data = nullptr;
        }
    if (want == st.reference && data == st.data)
        return;
    st.reference = want;
    st.data = data;
    st.selected.clear();
    if (data) {
        Fluid::Vec3 low = data->mesh.v.value(0), high = low;
        for (const auto &p : data->mesh.v) {
            low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        }
        st.hatch = std::max(Fluid::norm(high - low) / 80, 1e-12);
    }
    if (want.isEmpty()) {
        if (st.dock && st.dock->isVisible())
            st.dock->hide();
        return;
    }
    ensureDock(shell);
    populate(shell);
    st.dock->show();
    st.dock->raise();
}

QColor referenceFaceColour(const Shell &shell, const Fluid::Id &reference, const RefData &data, int face, const Fluid::Vec3 &at)
{
    const auto &st = state(shell);
    if (reference != st.reference || face < 0 || face >= data.faces.size())
        return Metal;
    const auto &f = data.faces[face];
    const bool free = f.freeform || f.surface.type == Fluid::SurfaceType::Freeform;
    QColor c = faceTypeColour(f.surface.type, free);
    // Freeform faces are hatched (stripes across the part) so they never read as exact walls.
    if (free && int(std::floor((at.x + at.y + at.z) / (std::sqrt(3.0) * st.hatch))) % 2)
        c = c.lighter(150);
    if (!st.selected.isEmpty() && !st.selected.contains(face)) {
        // Unselected faces dim toward the metal so the selection stands out.
        const double k = 0.3;
        c = QColor::fromRgbF(float(k * c.redF() + (1 - k) * Metal.redF()), float(k * c.greenF() + (1 - k) * Metal.greenF()),
                             float(k * c.blueF() + (1 - k) * Metal.blueF()));
    }
    return c;
}
}

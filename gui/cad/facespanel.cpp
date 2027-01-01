#include "facespanel.h"
#include "../help/controlhelp.h"
#include "cadshell.h"
#include "bodyconvert.h"
#include "recognise.h"
#include "refplacement.h"
#include "../fluid/designcommandmodel.h"
#include "../shell.h"
#include "../fluid/units.h"
#include "../fluid/vecmath.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <functional>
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
    std::shared_ptr<const RefData> data;     // kept while shown, even after the cache is dropped
    QSet<int> selected;
    double hatch = 1;
    bool updating = false;
    QPointer<QDockWidget> dock;
    QPointer<QTreeWidget> list;
    QPointer<QLabel> summary;
    QPointer<QPushButton> convert, fit;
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
    // Convert needs exact faces; a freeform face offers only Fit as...
    bool exact = !st.selected.isEmpty();
    for (int f : st.selected)
        exact &= f >= 0 && f < st.data->faces.size() && !(st.data->faces[f].freeform || st.data->faces[f].surface.type == Fluid::SurfaceType::Freeform);
    if (st.convert)
        st.convert->setEnabled(exact);
    if (st.fit)
        st.fit->setEnabled(st.selected.size() == 1);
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
    auto actions = new QHBoxLayout;
    st.convert = new QPushButton("Convert...");
    st.convert->setObjectName("cadFacesConvert");
    st.convert->setToolTip("Turn the selected faces into a wall, constraint, pinned edge, plate obstacle, plane or axis");
    st.fit = new QPushButton("Fit as...");
    st.fit->setObjectName("cadFacesFit");
    st.fit->setToolTip("Fit the selected face to a chosen surface type");
    actions->addWidget(st.convert);
    actions->addWidget(st.fit);
    layout->addLayout(actions);
    QObject::connect(st.convert.data(), &QPushButton::clicked, &shell, [&shell] { openFaceCommand(shell, Fluid::CommandKind::ConvertFace); });
    QObject::connect(st.fit.data(), &QPushButton::clicked, &shell, [&shell] { openFaceCommand(shell, Fluid::CommandKind::FitFace); });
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
    std::shared_ptr<const RefData> data;
    for (const auto &r : shell.design.references)
        if (r.id == shell.designSelection && !r.hidden) {
            data = loadedReference(shell, r);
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

namespace {
const Fluid::ReferenceBody *activeBody(const Shell &shell)
{
    const auto id = state(shell).reference;
    for (const auto &r : shell.design.references)
        if (r.id == id)
            return &r;
    return nullptr;
}
QVector<int> sortedSelection(const Shell &shell)
{
    auto v = state(shell).selected.values();
    std::sort(v.begin(), v.end());
    return QVector<int>(v.begin(), v.end());
}
}

bool convertSelectedFaces(Shell &shell, const QMap<QString, QString> &values, QString *why)
{
    const auto *r = activeBody(shell);
    const auto &st = state(shell);
    if (!r || !st.data || st.selected.isEmpty()) {
        if (why)
            *why = "Select faces of a reference first.";
        return false;
    }
    QString placeWhy;
    const auto place = placement(shell.design, *r, &placeWhy);
    if (!place) {
        if (why)
            *why = placeWhy;
        return false;
    }
    Fluid::CommandContext c;
    c.feature = r->id;
    c.sourceFaces = sourceFaces(*st.data, *place, sortedSelection(shell));
    const auto after = Fluid::applyCommand(shell.design, Fluid::CommandKind::ConvertFace, values, c, why);
    if (!after)
        return false;
    const int n = c.sourceFaces.size();
    shell.applyDesignEdit(*after, n == 1 ? QString("Convert face") : QString("Convert %1 faces").arg(n));   // one Undo step
    return true;
}

bool fitSelectedFace(Shell &shell, Fluid::SurfaceType type, QString *why)
{
    const auto *r = activeBody(shell);
    auto &st = state(shell);
    if (!r || !st.data || st.selected.size() != 1) {
        if (why)
            *why = "Select one face to fit.";
        return false;
    }
    const int face = *st.selected.cbegin();
    const auto fitted = fitFaceAs(*st.data, face, type, why);
    if (!fitted || !replaceReferenceFace(shell, *r, face, *fitted, why))
        return false;
    populate(shell);
    shell.renderDesign();
    return true;
}

bool sectionActiveReference(Shell &shell, const QMap<QString, QString> &values, QString *why)
{
    const auto *r = activeBody(shell);
    const auto &st = state(shell);
    if (!r || !st.data) {
        if (why)
            *why = "Select a reference body first.";
        return false;
    }
    QString placeWhy;
    const auto place = placement(shell.design, *r, &placeWhy);
    if (!place) {
        if (why)
            *why = placeWhy;
        return false;
    }
    Fluid::CommandContext c;
    c.feature = r->id;
    const RefData data = *st.data;
    const Placement where = *place;
    c.section = [data, where](const Fluid::PlaneFrame &frame) { return referenceSection(data, where, frame); };
    const auto after = Fluid::applyCommand(shell.design, Fluid::CommandKind::SectionToSketch, values, c, why);
    if (!after)
        return false;
    shell.applyDesignEdit(*after, "Section to sketch");   // one Undo step
    return true;
}

QDialog *openSectionCommand(Shell &shell)
{
    if (!state(shell).data)
        return nullptr;
    auto dialog = new QDialog(&shell);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("cadSectionDialog");
    dialog->setWindowTitle(Fluid::commandLabel(Fluid::CommandKind::SectionToSketch));
    auto form = new QFormLayout(dialog);
    QMap<QString, std::function<QString()>> readers;
    for (const auto &f : Fluid::commandFields(Fluid::CommandKind::SectionToSketch, shell.design, {})) {
        if (f.type == Fluid::CommandField::Choice) {
            auto box = new QComboBox;
            box->setObjectName("cadSectionField_" + f.key);
            box->setProperty(Help::HelpObjectProperty, "cadSectionField");
            box->addItems(f.choices);
            box->setCurrentText(f.value);
            form->addRow(f.label, box);
            readers[f.key] = [box] { return box->currentText(); };
        } else if (f.type == Fluid::CommandField::Check) {
            auto box = new QCheckBox;
            box->setObjectName("cadSectionField_" + f.key);
            box->setProperty(Help::HelpObjectProperty, "cadSectionField");
            box->setChecked(f.value == "true");
            form->addRow(f.label, box);
            readers[f.key] = [box] { return QString(box->isChecked() ? "true" : "false"); };
        } else {
            auto edit = new QLineEdit(f.value);
            edit->setObjectName("cadSectionField_" + f.key);
            edit->setProperty(Help::HelpObjectProperty, "cadSectionField");
            form->addRow(f.label, edit);
            readers[f.key] = [edit] { return edit->text(); };
        }
    }
    auto note = new QLabel("Lengths are in the design's units. The sketch is fitted with lines, arcs and circles within the tolerance.");
    note->setObjectName("cadSectionNote");
    note->setWordWrap(true);
    form->addRow(note);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setObjectName("cadSectionOk");
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, [&shell, dialog, readers, note] {
        QMap<QString, QString> values;
        for (auto it = readers.cbegin(); it != readers.cend(); ++it)
            values[it.key()] = it.value()();
        QString why;
        if (sectionActiveReference(shell, values, &why))
            dialog->accept();
        else
            note->setText(why);   // the dialog stays open with the reason
    });
    dialog->show();
    return dialog;
}

QDialog *openFaceCommand(Shell &shell, Fluid::CommandKind kind)
{
    auto &st = state(shell);
    if (!st.data || st.selected.isEmpty())
        return nullptr;
    auto dialog = new QDialog(&shell);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName(kind == Fluid::CommandKind::ConvertFace ? "cadConvertDialog" : "cadFitDialog");
    dialog->setWindowTitle(Fluid::commandLabel(kind));
    auto form = new QFormLayout(dialog);
    QMap<QString, std::function<QString()>> readers;
    for (const auto &f : Fluid::commandFields(kind, shell.design, {})) {
        if (f.type == Fluid::CommandField::Choice) {
            auto box = new QComboBox;
            box->setObjectName("cadFaceField_" + f.key);
            box->setProperty(Help::HelpObjectProperty, "cadFaceField");
            box->addItems(f.choices);
            box->setCurrentText(f.value);
            form->addRow(f.label, box);
            readers[f.key] = [box] { return box->currentText(); };
        } else {
            auto edit = new QLineEdit(f.value);
            edit->setObjectName("cadFaceField_" + f.key);
            edit->setProperty(Help::HelpObjectProperty, "cadFaceField");
            form->addRow(f.label, edit);
            readers[f.key] = [edit] { return edit->text(); };
        }
    }
    auto note = new QLabel;
    note->setObjectName("cadFaceNote");
    note->setWordWrap(true);
    if (kind == Fluid::CommandKind::FitFace && st.selected.size() == 1) {
        const auto &f = st.data->faces.value(*st.selected.cbegin());
        note->setText(QString("Current fit residual: %1 m").arg(f.residual, 0, 'g', 3));
    }
    form->addRow(note);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setObjectName("cadFaceOk");
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, [&shell, dialog, kind, readers, note] {
        QString why;
        bool ok = false;
        if (kind == Fluid::CommandKind::ConvertFace) {
            QMap<QString, QString> values;
            for (auto it = readers.cbegin(); it != readers.cend(); ++it)
                values[it.key()] = it.value()();
            ok = convertSelectedFaces(shell, values, &why);
        } else {
            const QStringList names{"Plane", "Cylinder", "Sphere", "Cone", "Torus"};
            const Fluid::SurfaceType types[] = {Fluid::SurfaceType::Plane, Fluid::SurfaceType::Cylinder, Fluid::SurfaceType::Sphere,
                                                Fluid::SurfaceType::Cone, Fluid::SurfaceType::Torus};
            const int i = names.indexOf(readers.value("surface")());
            ok = i >= 0 && fitSelectedFace(shell, types[i], &why);
        }
        if (ok)
            dialog->accept();
        else
            note->setText(why);   // the dialog stays open with the reason
    });
    dialog->show();
    return dialog;
}
}

namespace Cad {
bool convertActiveBody(Shell &shell, const QMap<QString, QString> &values, QString *why)
{
    const auto *r = activeBody(shell);
    const auto &st = state(shell);
    if (!r || !st.data) {
        if (why)
            *why = "Select a reference body first.";
        return false;
    }
    Fluid::CommandContext c;
    c.feature = r->id;
    const RefData data = *st.data;
    const Fluid::ReferenceBody body = *r;
    c.convertBody = [data, body](const Fluid::FluidDesign &d, const QMap<QString, QString> &v, QString *reason) {
        return convertBody(d, body, data, v, reason);
    };
    const auto after = Fluid::applyCommand(shell.design, Fluid::CommandKind::ConvertBody, values, c, why);
    if (!after)
        return false;
    shell.applyDesignEdit(*after, "Convert body");   // one Undo step
    return true;
}

QDialog *openConvertBodyCommand(Shell &shell)
{
    const auto *r = activeBody(shell);
    if (!r || !state(shell).data)
        return nullptr;
    auto dialog = new QDialog(&shell);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("cadConvertBodyDialog");
    dialog->setWindowTitle(Fluid::commandLabel(Fluid::CommandKind::ConvertBody) + ": " + r->name);
    auto form = new QFormLayout(dialog);
    QMap<QString, std::function<QString()>> readers;
    QList<QComboBox *> boxes;
    QList<QLineEdit *> edits;
    for (const auto &f : Fluid::commandFields(Fluid::CommandKind::ConvertBody, shell.design, {})) {
        if (f.type == Fluid::CommandField::Choice) {
            auto box = new QComboBox;
            box->setObjectName("cadConvertBodyField_" + f.key);
            box->setProperty(Help::HelpObjectProperty, "cadConvertBodyField");
            box->addItems(f.choices);
            box->setCurrentText(f.value);
            form->addRow(f.label, box);
            readers[f.key] = [box] { return box->currentText(); };
            boxes << box;
        } else {
            auto edit = new QLineEdit(f.value);
            edit->setObjectName("cadConvertBodyField_" + f.key);
            edit->setProperty(Help::HelpObjectProperty, "cadConvertBodyField");
            form->addRow(f.label, edit);
            readers[f.key] = [edit] { return edit->text(); };
            edits << edit;
        }
    }
    // The proposal: class, share of the area, fit, thickness, faces left.
    auto proposal = new QLabel;
    proposal->setObjectName("cadConvertBodyProposal");
    proposal->setWordWrap(true);
    proposal->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(proposal);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto ok = buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName("cadConvertBodyOk");
    ok->setText("Apply");
    form->addRow(buttons);
    const RefData data = *state(shell).data;
    const Fluid::ReferenceBody body = *r;
    const auto values = [readers] {
        QMap<QString, QString> v;
        for (auto it = readers.cbegin(); it != readers.cend(); ++it)
            v[it.key()] = it.value()();
        return v;
    };
    const auto preview = [&shell, data, body, values, proposal, ok] {
        QString why;
        QStringList report;
        const bool done = convertBody(shell.design, body, data, values(), &why, &report).has_value();
        proposal->setText(done ? report.join("\n") : why);
        ok->setEnabled(done);
    };
    for (auto box : boxes)
        QObject::connect(box, &QComboBox::currentIndexChanged, dialog, preview);
    for (auto edit : edits)
        QObject::connect(edit, &QLineEdit::editingFinished, dialog, preview);
    preview();
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, [&shell, dialog, values, proposal] {
        QString why;
        if (convertActiveBody(shell, values(), &why))
            dialog->accept();
        else
            proposal->setText(why);
    });
    dialog->show();
    return dialog;
}
}

namespace Cad {
QDialog *openDeviation(Shell &shell, QString *why)
{
    const auto *r = activeBody(shell);
    if (!r || !state(shell).data) {
        if (why)
            *why = "Select a reference body in the Browser, then Deviation.";
        return nullptr;
    }
    const auto dev = deviation(shell.design, *r, *state(shell).data);
    if (!dev.ok) {
        if (why)
            *why = dev.why;
        return nullptr;
    }
    // Blue at 0, vermillion at the default fit tolerance (0.05 mm) and beyond.
    const double limit = 5e-5;
    setDeviationMap(shell, r->id, dev.perVertex, limit);
    const double unit = Fluid::toSI(Fluid::Quantity::Length, Fluid::effectiveUnits(shell.design.units).length, 1);
    const QString length = Fluid::effectiveUnits(shell.design.units).length;
    auto dialog = new QDialog(&shell);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setObjectName("cadDeviationDialog");
    dialog->setWindowTitle("Deviation: " + r->name);
    auto layout = new QVBoxLayout(dialog);
    auto result = new QLabel(QString("%1 against %2\nDeviation max %3 %4, RMS %5 %4 (colour limit %6 %4)\n"
                                     "Cavity volume %7 %4^3, source %8 %4^3: %9 %")
                                 .arg(r->name, dev.feature)
                                 .arg(dev.max / unit, 0, 'g', 4).arg(length).arg(dev.rms / unit, 0, 'g', 4).arg(limit / unit, 0, 'g', 3)
                                 .arg(dev.convertedVolume / (unit * unit * unit), 0, 'g', 8).arg(dev.sourceVolume / (unit * unit * unit), 0, 'g', 8)
                                 .arg(100 * (dev.convertedVolume - dev.sourceVolume) / dev.sourceVolume, 0, 'g', 3));
    result->setObjectName("cadDeviationResult");
    result->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(result);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto clear = buttons->addButton("Clear colours", QDialogButtonBox::ResetRole);
    clear->setObjectName("cadDeviationClear");
    const Fluid::Id id = r->id;
    QObject::connect(clear, &QPushButton::clicked, dialog, [&shell, id] { setDeviationMap(shell, id, {}, 0); });
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog->show();
    return dialog;
}
}

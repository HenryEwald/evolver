#include "planarcavitypanel.h"
#include "cadshell.h"
#include "importdialog.h"
#include "importjob.h"
#include "planarcavity.h"
#include "../authoring/modeldocument.h"
#include "../fluid/evaluator.h"
#include "../fluid/units.h"
#include "../responsive.h"
#include "../shell.h"
#include "../theme.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QTreeWidget>
#include <cmath>
namespace {
using namespace Fluid;
using namespace Cad;
const QString DesignLengths = "design";
const QList<QPair<QString, QString>> units{{"Millimetres", "mm"}, {"Centimetres", "cm"}, {"Metres", "m"}, {"Micrometres", "um"},
                                          {"Inches", "in"}, {"Feet", "ft"}};
// Exactly the height of its text, so the rows below never overlap it (see tankfamilypanel.cpp).
class StatusLabel : public QLabel {
public:
    void fitHeight() { const int h = heightForWidth(width()); if (h > 0 && (minimumHeight() != h || maximumHeight() != h)) setFixedHeight(h); }
protected:
    void resizeEvent(QResizeEvent *e) override { QLabel::resizeEvent(e); fitHeight(); }
};
class Controller : public QObject {
public:
    Shell &shell;
    ImportJob job;
    bool active = false, fitted = false;
    QString path, unit, tolerance, potential, failure;
    std::function<QString()> choose;          // answers the file dialog in a route
    bool seed = true;
    std::optional<RefData> file;              // file units, unhealed
    CavityMesh mesh;
    QString meshKey;                          // the values `mesh` was made with
    Id selection, designId, reference;
    QStringList ids;
    QSet<int> picked;                         // selected groups
    QPointer<StatusLabel> status;
    QPointer<QLabel> input, size, shape, normals, capacity;
    QPointer<QTreeWidget> table;
    QPointer<QLineEdit> toleranceEdit;
    QPointer<QPushButton> create;
    explicit Controller(Shell &s) : QObject(&s), shell(s)
    {
        setObjectName("planarCavityController");
        connect(&job, &ImportJob::finished, this, [this](const RefData &d) {
            if (!active)
                return;
            file = d;
            if (unit.isEmpty())
                unit = shell.design.units.system == "dimensionless" && shell.design.hasGeometry() ? DesignLengths : ImportDialog::guessUnits(d.report);
            tolerance = defaultTolerance();
            shell.renderDesign();
        });
        connect(&job, &ImportJob::failed, this, [this](const QString &why) {
            if (!active)
                return;
            failure = why;
            shell.renderDesign();
        });
    }
    void start(const QString &source)
    {
        job.cancel();
        active = true;
        fitted = false;
        path = QFileInfo(source).absoluteFilePath();
        unit.clear();
        tolerance.clear();
        failure.clear();
        file.reset();
        mesh = {};
        meshKey.clear();
        picked.clear();
        seed = true;
        potential = !shell.design.acceleration.model.isEmpty() ? "Gravity gradient" : shell.design.gravity.enabled ? "Uniform gravity" : "Zero gravity";
        selection = shell.designSelection;
        designId = shell.design.id;
        reference = Authoring::newAuthorId();
        ids.clear();
        for (int i = 0; i < 2 + MaxCavityPlanes; ++i)
            ids.append(Authoring::newAuthorId());
        // One coordinate unit is read as one metre; the chosen unit scales it later.
        ImportJob::Request request;
        request.path = path;
        request.units = "m";
        request.heal = false;                 // a repair would hide a leak or a turned facet
        request.recognise = false;
        job.start(request);
    }
    void stop()
    {
        active = false;
        job.cancel();
        file.reset();
        mesh = {};
        shell.endDesignPreview();
    }
    bool current()
    {
        if (!active)
            return false;
        if (!shell.sketchEditing.isEmpty() || shell.commandDialog || shell.designSelection != selection || shell.design.id != designId) {
            active = false;
            job.cancel();
            return false;
        }
        return true;
    }
    // The design the walls go into. An empty dimensionless design has no
    // length to import against, so a physical unit makes it a millimetre one.
    FluidDesign base() const
    {
        auto d = shell.design;
        if (d.units.system == "dimensionless" && !d.hasGeometry() && unit != DesignLengths) {
            d.units = Units();
            d.gravity = Gravity();
        }
        return d;
    }
    QString lengthUnit() const { const auto u = effectiveUnits(base().units).length; return u == "1" ? QString() : u; }
    double perUnit() const { return toSI(Quantity::Length, effectiveUnits(base().units).length, 1); }
    QString defaultTolerance() const { return QString::number(lengthUnit().isEmpty() ? 1e-5 : 1e-6 / perUnit(), 'g', 6); }
    void check()
    {
        const auto d = base();
        const QString key = unit + "|" + tolerance + "|" + effectiveUnits(d.units).length + "|" + d.units.system;
        if (!file || key == meshKey)
            return;
        meshKey = key;
        QString why;
        const auto value = Evaluator(d).value(tolerance, &why);
        if (!value) {
            mesh = {};
            mesh.facets = file->mesh.t.size();
            mesh.check = "tolerance";
            mesh.why = "Group tolerance: " + why;
            return;
        }
        mesh = planarCavity(*file, unit == DesignLengths ? 1 : metresPerUnit(unit), *value * perUnit(), perUnit(), lengthUnit());
        for (int g : QSet<int>(picked))
            if (g >= mesh.groups.size())
                picked.remove(g);
    }
    CavityDesign result()
    {
        check();
        if (!failure.isEmpty())
            return {{}, failure, {}, {}, {}, 0};
        if (!file)
            return {{}, "Reading " + QFileInfo(path).fileName() + "...", {}, {}, {}, 0};
        CavityOptions options;
        options.seed = seed;
        options.potential = potential;
        return cavityDesign(base(), mesh, options, reference, ids);
    }
    // The wall that gravity presses the gas against, by name.
    QString loadText(const FluidDesign &d) const
    {
        if (!d.acceleration.model.isEmpty())
            return "The design's gravity gradient acts in the cavity.";
        if (!d.gravity.enabled)
            return "No gravity acts in the cavity.";
        const Evaluator e(d);
        const Vec3 g{e.value(d.gravity.direction.x, nullptr).value_or(0), e.value(d.gravity.direction.y, nullptr).value_or(0), e.value(d.gravity.direction.z, nullptr).value_or(0)};
        if (d.units.system == "dimensionless" && e.value(d.gravity.bond, nullptr).value_or(0) == 0)
            return "The design's Bond number is 0, so gravity has no effect.";
        const CavityGroup *upper = nullptr;
        for (const auto &w : mesh.groups)
            if (!upper || dot(w.inward, g) > dot(upper->inward, g))
                upper = &w;
        return seed && upper ? "Gravity pushes the gas toward the wall " + upper->name + "." : QString("Uniform gravity acts in the cavity.");
    }
    void refresh(bool preview = true)
    {
        const auto r = result();
        const auto &t = Theme::tokens(Theme::current());
        const QString u = lengthUnit(), suffix = u.isEmpty() ? QString() : " " + u;
        const double scale = perUnit();
        const QString times = QString(" ") + QChar(0x00d7) + " ";
        auto shown = [&](double si) { return QString::number(si / scale, 'g', 5); };
        auto say = [&](QLabel *label, const QString &text, int state) {   // 1 passed, 0 plain, -1 failed
            if (!label)
                return;
            label->setText(text);
            label->setStyleSheet(QString("color: %1;").arg((state > 0 ? t.finish : state < 0 ? t.cautionText : t.text).name()));
        };
        const bool read = file.has_value(), ok = read && mesh.ok;
        const QString none = "-", failed = mesh.check;
        say(input, !read ? none : ok ? QString("%1 triangles %2 %3 planes").arg(mesh.facets).arg(QChar(0x2192)).arg(mesh.groups.size()) : QString("%1 triangles").arg(mesh.facets), 0);
        say(size, read && norm(mesh.size) > 0 ? shown(mesh.size.x) + times + shown(mesh.size.y) + times + shown(mesh.size.z) + suffix : none, failed == "scale" ? -1 : 0);
        const bool shapeFailed = failed == "closed" || failed == "manifold" || failed == "convex";
        say(shape, !read || (!mesh.closed && !shapeFailed) ? none
            : QString(mesh.closed ? "Yes" : "No") + " / " + (mesh.convex ? "Yes" : failed == "convex" ? "No" : "not checked"), shapeFailed ? -1 : ok ? 1 : 0);
        say(normals, ok ? QString("Inward") : failed == "normals" ? QString("Inconsistent") : none, ok ? 1 : failed == "normals" ? -1 : 0);
        if (normals)
            normals->setToolTip(ok ? mesh.turned ? "Every facet in the file faces inward." : "The file's facets face outward; the walls face the fluid." : QString());
        say(capacity, ok ? QString::number(mesh.capacity / (scale * scale * scale), 'g', 6) + suffix + (u.isEmpty() ? QString() : QString(QChar(0x00b3))) : none, 0);
        fill();
        QString text = r.why;
        if (r.design) {
            text = "Nothing in the design has changed yet. ";
            if (seed)
                text += "The gas start has radius " + QString::number(r.seedRadius / scale, 'g', 4) + suffix + " at the center of volume. ";
            text += loadText(*r.design);
            if (!r.note.isEmpty())
                text += " " + r.note;
            if (shell.design.units.system != r.design->units.system)
                text += " The empty design changes from dimensionless to millimetres.";
        } else if (read && !text.endsWith('.'))
            text += ". The design is unchanged.";
        if (status) {
            status->setText(text);
            const bool waiting = !read && failure.isEmpty();
            const QColor mark = r.design ? t.finish : waiting ? t.border : t.warning, ink = r.design || waiting ? t.text : t.cautionText;
            status->setStyleSheet(QString("QLabel { border-left: 3px solid %1; background: %2; color: %3; padding: 6px 10px; }")
                .arg(mark.name(), t.raised.name(), ink.name()));
            status->fitHeight();
        }
        if (toleranceEdit)
            toleranceEdit->setProperty("expressionError", failed == "tolerance" ? mesh.why : QString());
        if (create) {
            create->setEnabled(r.design.has_value());
            create->setToolTip(r.design ? QString() : r.why);
        }
        if (!preview)
            return;
        if (!r.design) {
            shell.endDesignPreview();
            return;
        }
        shell.previewDesign(*r.design);
        if (!picked.isEmpty() && shell.viewport) {
            QSet<Id> walls;
            for (int g : std::as_const(picked))
                walls.insert(r.walls.value(g));
            auto scene = shell.viewport->designScene();
            for (auto &x : scene.triangles)
                if (walls.contains(x.feature)) {
                    x.rgba[0] = float(t.selection.redF());
                    x.rgba[1] = float(t.selection.greenF());
                    x.rgba[2] = float(t.selection.blueF());
                    x.rgba[3] = 0.55f;
                }
            shell.viewport->setDesignScene(scene);
        }
        if (!fitted && shell.viewport) {
            fitted = true;
            shell.viewport->fit();
        }
    }
    // Floor, lid and one row for the sides, which opens to each wall. Rows
    // carry their groups, so a selection survives a rebuild of the form.
    void fill()
    {
        if (!table)
            return;
        QString key;
        for (const auto &g : mesh.groups)
            key += g.name + g.direction + QString::number(g.facets) + ";";
        if (table->property("groups").toString() == key)
            return;
        table->setProperty("groups", key);
        const QSignalBlocker quiet(table);
        table->clear();
        auto row = [&](QTreeWidgetItem *parent, const QString &name, int facets, const QString &direction, const QVariantList &groups) {
            auto item = new QTreeWidgetItem(QStringList{name, QString::number(facets), direction});
            item->setData(0, Qt::UserRole, groups);
            if (parent)
                parent->addChild(item);
            else
                table->addTopLevelItem(item);
            bool all = !groups.isEmpty();
            for (const auto &g : groups)
                all = all && picked.contains(g.toInt());
            if (all)
                item->setSelected(true);
            return item;
        };
        for (const QString kind : {"Floor", "Lid", "Sides"}) {
            QVariantList members;
            QStringList directions;
            int facets = 0;
            for (int i = 0; i < mesh.groups.size(); ++i)
                if (mesh.groups[i].kind == kind) {
                    members.append(i);
                    facets += mesh.groups[i].facets;
                    directions.append(mesh.groups[i].direction);
                }
            if (members.isEmpty())
                continue;
            if (members.size() == 1) {
                row(nullptr, mesh.groups[members[0].toInt()].name, facets, directions[0], members);
                continue;
            }
            // Opposite pairs read as one, such as ±X.
            QStringList summary;
            const QString minus = QChar(0x2212);
            for (const auto &d : std::as_const(directions)) {
                const bool pair = directions.contains("+" + d.mid(1)) && directions.contains(minus + d.mid(1)) && d.size() == 2;
                const QString text = pair ? QChar(0x00b1) + d.mid(1) : d;
                if (!summary.contains(text))
                    summary.append(text);
            }
            summary.sort();
            auto parent = row(nullptr, kind, facets, summary.size() > 3 ? QString("%1 directions").arg(members.size()) : summary.join(", "), members);
            for (const auto &g : members)
                row(parent, mesh.groups[g.toInt()].name, mesh.groups[g.toInt()].facets, mesh.groups[g.toInt()].direction, {g});
        }
        sizeTable();
    }
    void sizeTable()
    {
        if (!table)
            return;
        int rows = 0;
        for (QTreeWidgetItemIterator it(table); *it; ++it)
            rows += !(*it)->parent() || (*it)->parent()->isExpanded();
        const int h = table->topLevelItemCount() ? table->visualItemRect(table->topLevelItem(0)).height() : 0;
        table->setFixedHeight(table->header()->sizeHint().height() + std::max(1, std::min(rows, 8)) * std::max(h, table->fontMetrics().height() + 6) + 2 * table->frameWidth() + 2);
    }
    void commit()
    {
        const auto r = result();
        if (!r.design) {
            refresh();
            return;
        }
        ReferenceBody source;
        source.id = reference;
        source.name = QFileInfo(path).fileName();
        source.source = {path, mesh.data.sha256, mesh.data.format, unit == DesignLengths ? QString("m") : unit};
        source.hidden = true;                 // the walls are what is drawn
        auto data = mesh.data;
        data.units = source.source.units;
        QString why;
        const auto after = *r.design;
        const Id chosen = r.gas.isEmpty() ? r.walls.value(0) : r.gas, before = shell.designSelection;
        active = false;                       // the applied design draws itself
        shell.designSelection = chosen;
        if (!commitImport(shell, data, source, &why, &after, "Create cavity")) {
            shell.designSelection = before;
            active = true;
            failure.clear();
            shell.notify("The cavity was not created: " + why);
            shell.renderDesign();
            return;
        }
        file.reset();
        mesh = {};
        meshKey.clear();
        QMetaObject::invokeMethod(this, [this] { shell.layoutDesignOverlays(); }, Qt::QueuedConnection);
    }
    void rebuild() { QMetaObject::invokeMethod(this, [this] { shell.renderDesign(); }, Qt::QueuedConnection); }
    void build(QFormLayout *form)
    {
        check();
        form->setProperty("compactNumericRows", true);
        const auto &t = Theme::tokens(Theme::current());
        auto section = [&](const QString &title) {
            auto label = new QLabel(title);
            auto font = label->font();
            font.setBold(true);
            label->setFont(font);
            label->setStyleSheet(QString("color: %1; padding-top: 4px;").arg(t.mutedText.name()));
            form->addRow(label);
        };
        auto value = [&](const QString &title, const char *name) {
            auto label = new QLabel;
            label->setObjectName(name);
            label->setTextInteractionFlags(Qt::TextSelectableByMouse);
            form->addRow(title, label);
            return label;
        };
        section("Planar cavity");
        auto source = new QLineEdit(QFileInfo(path).fileName());
        source->setObjectName("cavitySource");
        source->setAccessibleName("Source");
        source->setReadOnly(true);
        source->setToolTip(path);
        source->setMinimumWidth(Responsive::FieldMin);
        form->addRow("Source", source);
        auto unitBox = new QComboBox;
        unitBox->setObjectName("cavityUnit");
        unitBox->setAccessibleName("Length unit");
        unitBox->setToolTip("The unit of the numbers in the file. STL files do not record it.");
        const bool bare = shell.design.units.system == "dimensionless";
        if (!bare || !shell.design.hasGeometry())
            for (const auto &x : units)
                unitBox->addItem(x.first, x.second);
        if (bare)
            unitBox->addItem("Design lengths", DesignLengths);
        unitBox->setCurrentIndex(unitBox->findData(unit));
        unitBox->setEnabled(file.has_value());
        form->addRow("Length unit", unitBox);
        connect(unitBox, &QComboBox::activated, this, [this, unitBox] {
            const bool untouched = tolerance == defaultTolerance();
            unit = unitBox->currentData().toString();
            if (untouched)
                tolerance = defaultTolerance();
            fitted = false;
            rebuild();
        });
        toleranceEdit = new QLineEdit(tolerance);
        toleranceEdit->setObjectName("cavityTolerance");
        toleranceEdit->setAccessibleName("Group tolerance");
        toleranceEdit->setToolTip("Facets whose corners lie within this distance of one plane form one wall.");
        toleranceEdit->setMinimumWidth(Responsive::FieldMin);
        toleranceEdit->setEnabled(file.has_value());
        Responsive::alignNumericInput(toleranceEdit);
        form->addRow(lengthUnit().isEmpty() ? QString("Group tolerance") : "Group tolerance (" + lengthUnit() + ")", toleranceEdit);
        connect(toleranceEdit, &QLineEdit::textEdited, this, [this](const QString &text) {
            tolerance = text;
            refresh();
        });
        input = value("Input", "cavityInput");
        size = value("Size", "cavitySize");
        shape = value("Closed / convex", "cavityShape");
        normals = value("Wall normals", "cavityNormals");
        capacity = value("Capacity", "cavityCapacity");
        section("Constraint preview");
        table = new QTreeWidget;
        table->setObjectName("cavityGroups");
        table->setAccessibleName("Wall groups");
        table->setHeaderLabels({"Group", "Facets", "Inward direction"});
        table->setSelectionMode(QAbstractItemView::ExtendedSelection);
        table->setRootIsDecorated(true);
        table->setUniformRowHeights(true);
        table->setMinimumWidth(0);
        table->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        table->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        table->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        table->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        table->header()->setSectionResizeMode(2, QHeaderView::Stretch);
        table->setToolTip("Each group becomes one wall with one constraint that keeps the fluid on its inner side. Select groups here to see them in the view.");
        form->addRow(table);
        sizeTable();                          // an empty table keeps one row
        connect(table, &QTreeWidget::itemSelectionChanged, this, [this] {
            picked.clear();
            for (auto item : table->selectedItems())
                for (const auto &g : item->data(0, Qt::UserRole).toList())
                    picked.insert(g.toInt());
            refresh();
        });
        connect(table, &QTreeWidget::itemExpanded, this, [this] { sizeTable(); });
        connect(table, &QTreeWidget::itemCollapsed, this, [this] { sizeTable(); });
        auto seedBox = new QCheckBox("Preview gas seed");
        seedBox->setObjectName("cavitySeed");
        seedBox->setChecked(seed);
        seedBox->setToolTip("Create cavity adds the previewed gas start. Without it the cavity has walls only.");
        form->addRow(seedBox);
        connect(seedBox, &QCheckBox::clicked, this, [this](bool on) {
            seed = on;
            refresh();
        });
        auto potentialBox = new QComboBox;
        potentialBox->setObjectName("cavityPotential");
        potentialBox->setAccessibleName("Potential");
        potentialBox->addItems(cavityPotentials(shell.design));
        potentialBox->setCurrentText(potential);
        potentialBox->setToolTip("The acceleration of the whole design.");
        form->addRow("Potential", potentialBox);
        connect(potentialBox, &QComboBox::activated, this, [this, potentialBox] {
            potential = potentialBox->currentText();
            refresh();
        });
        status = new StatusLabel;
        status->setObjectName("cavityStatus");
        status->setWordWrap(true);
        status->setTextFormat(Qt::PlainText);
        form->addRow(status);
        auto help = new QLabel("Only closed, convex shells with planar walls are supported. Select groups in the table.");
        help->setObjectName("cavityNote");
        help->setWordWrap(true);
        help->setStyleSheet(QString("color: %1;").arg(t.mutedText.name()));
        form->addRow(help);
        auto buttons = new QWidget;
        auto line = new QHBoxLayout(buttons);
        line->setContentsMargins(0, 0, 0, 0);
        auto cancel = new QPushButton("Cancel");
        cancel->setObjectName("cavityCancel");
        Theme::setRole(cancel, "command");
        create = new QPushButton("Create cavity");
        create->setObjectName("cavityCreate");
        Theme::setRole(create, "primary");
        line->addStretch(1);
        line->addWidget(cancel);
        line->addWidget(create);
        form->addRow(buttons);
        connect(cancel, &QPushButton::clicked, this, [this] {
            stop();
            rebuild();
            QMetaObject::invokeMethod(this, [this] { shell.layoutDesignOverlays(); }, Qt::QueuedConnection);
        });
        connect(create, &QPushButton::clicked, this, [this] { QMetaObject::invokeMethod(this, [this] { commit(); }, Qt::QueuedConnection); });
        refresh(false);
    }
};
Controller *controller(Shell &s, bool create)
{
    auto found = s.findChild<QObject *>("planarCavityController", Qt::FindDirectChildrenOnly);
    return found ? static_cast<Controller *>(found) : create ? new Controller(s) : nullptr;
}
}
namespace Cad {
bool runPlanarCavityAction(Shell &s)
{
    if (!s.browser)
        s.buildDesignWorkspace();
    if (auto c = controller(s, false); c && c->choose) {
        const QString chosen = c->choose();
        return !chosen.isEmpty() && openPlanarCavity(s, chosen);
    }
    const QString start = s.designPath.isEmpty() ? QDir::homePath() : QFileInfo(s.designPath).absolutePath();
    const QString path = QFileDialog::getOpenFileName(&s, "Import planar cavity", start, "Triangle meshes (*.stl *.obj *.ply)");
    return !path.isEmpty() && openPlanarCavity(s, path);
}
void setPlanarCavityChooser(Shell &s, std::function<QString()> choose)
{
    controller(s, true)->choose = std::move(choose);
}
bool openPlanarCavity(Shell &s, const QString &path)
{
    if (!s.browser)
        s.buildDesignWorkspace();
    if (s.commandDialog)
        s.commandDialog->reject();
    controller(s, true)->start(path);
    if (s.propertiesCollapsed)
        s.setPropertiesCollapsed(false);
    s.renderDesign();
    s.propertiesDock->show();
    s.propertiesDock->raise();
    s.layoutDesignOverlays();
    return true;
}
void closePlanarCavity(Shell &s)
{
    if (auto c = controller(s, false); c && c->active)
        c->stop();
}
bool planarCavityFormOpen(Shell &s)
{
    const auto c = controller(s, false);
    return c && c->active;
}
bool buildPlanarCavityForm(Shell &s, QFormLayout *form)
{
    auto c = controller(s, false);
    if (!c || !c->current())
        return false;
    c->build(form);
    return true;
}
void refreshPlanarCavityPreview(Shell &s)
{
    if (auto c = controller(s, false); c && c->active)
        c->refresh();
}
}

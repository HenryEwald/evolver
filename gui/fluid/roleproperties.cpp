#include "theme.h"
#include "../shell.h"
#include "constraintrole.h"
#include "wallrepresentation.h"
#include "evaluator.h"
#include "vaneset.h"
#include "zerovanegen.h"
#include "seedmap.h"
#include "seedvariants.h"
#include "fluidshape.h"
#include "units.h"
#include "placefluid.h"
#include "../theme.h"
#include <QRegularExpression>
#include <QSet>
#include <QApplication>
#include <QClipboard>
#include <QFontDatabase>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QStatusBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

// Properties rows for the surface roles (RD-10, RD-13): the wall representation
// of Wall and Constraint, the Film tension, the Boundary curve fixed flag and
// the Constraint energy and content integrands. Every change is one Design
// edit through applyDesignEdit; the generator reads the same keys.

QStringList Shell::constraintDimKeys()
{
    return {"e1", "e2", "e3", "c1", "c2", "c3", "applies_to"};
}

// Read-only Derived constraints block for a Zero (vane) obstacle (D-206, D-207).
// It shows what zeroVaneLayout derives from the document; nothing here edits
// the design or reads engine state. Expanding is presentation only.
static void addVaneDerivedConstraints(QFormLayout *form, const Fluid::FluidDesign &design, const Fluid::Feature &feature, bool zero)
{
    const auto &tokens = Theme::tokens(Theme::current());
    auto group = new QGroupBox("Derived constraints (read-only)");
    group->setObjectName("designVaneDerived");
    group->setCheckable(true);
    group->setChecked(zero);
    auto outer = new QVBoxLayout(group);
    outer->setContentsMargins(12, 12, 12, 12);
    outer->setSpacing(8);
    auto error = new QLabel;
    error->setObjectName("designVaneError");
    error->setWordWrap(true);
    QPalette invalid = error->palette();
    invalid.setColor(QPalette::WindowText, tokens.error);
    error->setPalette(invalid);
    outer->addWidget(error);
    auto body = new QWidget;
    auto rows = new QVBoxLayout(body);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(8);
    outer->addWidget(body);
    auto window = new QLabel;
    window->setObjectName("designVaneWindow");
    window->setWordWrap(true);
    window->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rows->addWidget(window);
    auto sectors = new QLabel;
    sectors->setObjectName("designVaneSectorCount");
    auto sectorRow = new QWidget;
    auto sectorLayout = new QHBoxLayout(sectorRow);
    sectorLayout->setContentsMargins(0, 0, 0, 0);
    sectorLayout->addWidget(new QLabel("Sectors"));
    sectorLayout->addWidget(sectors);
    rows->addWidget(sectorRow);
    auto constraints = new QWidget;
    constraints->setObjectName("designVaneConstraintList");
    constraints->setProperty("rowCount", 0);
    auto list = new QVBoxLayout(constraints);
    list->setContentsMargins(0, 0, 0, 0);
    list->setSpacing(8);
    rows->addWidget(constraints);
    auto copy = new QPushButton("Copy details"); Theme::setRole(copy, "command", "copy");
    copy->setObjectName("designVaneCopyDerived");
    copy->setFlat(true);
    copy->setEnabled(false);
    rows->addWidget(copy);
    QObject::connect(group, &QGroupBox::toggled, body, &QWidget::setVisible);
    body->setVisible(zero);
    form->addRow(group);
    auto unavailable = [&](const QString &text, const QString &why) {
        window->setText(text);
        sectors->setText(text);
        error->setText(why);
        error->setVisible(!why.isEmpty());
        constraints->hide();
        QPalette muted = window->palette();
        muted.setColor(QPalette::WindowText, tokens.mutedText);
        window->setPalette(muted);
        sectors->setPalette(muted);
    };
    if (!zero) {
        unavailable("None (finite plate)", {});
        return;
    }
    const int copies = int(Fluid::Evaluator(design).value(feature.dims.value("copies", "1"), nullptr).value_or(1));
    if (copies < 2) {
        unavailable("Unavailable", "At least 2 copies required: set Copies to 2 or more for Zero (vane) radial vanes.");
        return;
    }
    const auto layout = Fluid::zeroVaneLayout(design);
    if (layout.set.count < 2 || layout.constraints.planes.isEmpty()) {
        unavailable("Unavailable", layout.errors.join('\n'));
        return;
    }
    const auto &set = layout.set;
    window->setText("Radius r: " + Fluid::shortest(set.window.s0) + " .. " + Fluid::shortest(set.window.s1) +
                    "\nHeight z: " + Fluid::shortest(set.window.t0) + " .. " + Fluid::shortest(set.window.t1) + " (model units)");
    if(!set.profiles.isEmpty())window->setText("Polygonal openings; the bounds below are an envelope.\n"+window->text());
    sectors->setText(QString::number(set.count));
    error->setText(layout.errors.join('\n'));
    error->setVisible(!layout.errors.isEmpty());
    const auto &c = layout.constraints;
    auto describe = [&c](const QString &name) {
        for (const auto &x : c.list)
            if (x.name == name)
                return name + ": " + x.expression + (x.nonnegative ? " >= 0" : " = 0");
        return name;
    };
    QStringList details{window->text()};
    int count = 0;
    auto add = [&](const QString &type, const QString &name) {
        auto title = new QLabel(type);
        auto font = title->font();font.setBold(true);title->setFont(font);
        title->setWordWrap(true);
        list->addWidget(title);
        const QString exact = describe(name);
        const QString shown=!set.profiles.isEmpty()&&c.radial.contains(name)
            ? name+": polygon opening (exact formula in Copy constraints)":exact;
        auto expression = new QLabel(shown);
        expression->setObjectName("designVaneExpression_" + QString::number(count++));
        expression->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        expression->setTextFormat(Qt::PlainText);
        expression->setTextInteractionFlags(Qt::TextSelectableByMouse);
        expression->setWordWrap(true);
        list->addWidget(expression);
        details.append(type + ": " + exact);
    };
    for (int k = 0; k < set.count && k < c.planes.size(); ++k) {
        const QString here = Fluid::vaneLabel(set, k);
        const QString next = Fluid::vaneLabel(set, (k + 1) % set.count);
        add("Seam plane " + here, c.planes[k]);
        add("Window " + here, c.radial.value(k));
        add("Height " + here, c.axial);
        for (const auto &name : c.sectorLocks.value(k))
            add("Sector lock " + here + " to " + next, name);
    }
    constraints->setProperty("rowCount", count);
    copy->setEnabled(true);
    QObject::connect(copy, &QPushButton::clicked, copy, [details] {
        QApplication::clipboard()->setText(details.join('\n'));
    });
}

void Shell::addRoleProperties(QFormLayout *form, const Fluid::Feature &feature, const DesignTextField &text)
{
    const auto selected = feature.id;
    const auto role = feature.role;
    if (role == Fluid::Role::Obstacle) {
        // D-206: Zero (vane) writes thickness=zero; Finite removes the key so
        // existing designs serialize unchanged. half_thickness is kept either way.
        const bool zero = feature.dims.value("thickness") == "zero";
        auto mode = new QComboBox;
        mode->setObjectName("designObstacleThickness");
        mode->addItem("Finite", "finite");
        mode->addItem("Zero (vane)", "zero");
        mode->setMinimumWidth(160);
        mode->setFixedHeight(28);
        mode->setCurrentIndex(mode->findData(feature.dims.value("thickness", "finite")));
        form->addRow("Thickness", mode);
        connect(mode, &QComboBox::activated, this, [this, selected, mode](int index) {
            const QString value = mode->itemData(index).toString();
            auto after = design;
            for (auto &f : after.features) {
                if (f.id != selected) continue;
                if (value == "zero") f.dims["thickness"] = "zero";
                else f.dims.remove("thickness");
            }
            applyDesignEdit(after, "Set obstacle thickness");
        });
        auto thickness = new QLineEdit(feature.dims.value("half_thickness",
            design.units.system == "dimensionless" ? "0.02*L" : "0.0005"));
        thickness->setObjectName("designObstacleHalfThickness");
        auto error = new QLabel;
        error->setWordWrap(true);
        error->setObjectName("designObstacleHalfThicknessError");
        auto row = new QWidget;
        auto layout = new QVBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(thickness);
        layout->addWidget(error);
        form->addRow("Half thickness", row);
        form->setRowVisible(row, !zero);
        auto validate = [this, thickness, error] {
            auto expression = thickness->text();
            if (design.units.system == "dimensionless")
                expression.replace(QRegularExpression("\\bL\\b", QRegularExpression::CaseInsensitiveOption), "(" + design.units.lengthScale + ")");
            QString why;
            const auto value = Fluid::Evaluator(design).value(expression, &why);
            if (value && !(*value > 0)) why = "Half thickness must be positive";
            error->setText(why);
            thickness->setProperty("expressionError", why);
            return why.isEmpty();
        };
        connect(thickness, &QLineEdit::textChanged, this, [validate] { validate(); });
        connect(thickness, &QLineEdit::editingFinished, this, [this, selected, thickness, validate] {
            if (!validate()) return;
            auto after = design;
            for (auto &f : after.features)
                if (f.id == selected) f.dims["half_thickness"] = thickness->text();
            applyDesignEdit(after, "Set obstacle half thickness", designFieldId(selected, "half_thickness"));
        });
        validate();
        auto copies = new QSpinBox;
        copies->setObjectName("designObstacleCopies");
        copies->setRange(1, 36);
        copies->setKeyboardTracking(false);
        copies->setValue(int(Fluid::Evaluator(design).value(feature.dims.value("copies", "1"), nullptr).value_or(1)));
        form->addRow("Copies", copies);
        connect(copies, &QSpinBox::valueChanged, this, [this, selected](int count) {
            auto after = design;
            for (auto &f : after.features)
                if (f.id == selected) f.dims["copies"] = QString::number(count);
            applyDesignEdit(after, "Set obstacle copies");
        });
        auto axis = new QComboBox;
        axis->setObjectName("designObstacleAxis");
        axis->addItems({"Z through origin", "X", "Y"});
        QVector<QPair<QString, QString>> axes = {{"0,0,0", "0,0,1"}, {"0,0,0", "1,0,0"}, {"0,0,0", "0,1,0"}};
        for (const auto &a : design.axes) {
            axis->addItem("Construction axis: " + a.name);
            axes.append({a.point.x + "," + a.point.y + "," + a.point.z,
                         a.direction.x + "," + a.direction.y + "," + a.direction.z});
        }
        const QPair<QString, QString> current{feature.dims.value("copy_axis_point", "0,0,0"), feature.dims.value("copy_axis_dir", "0,0,1")};
        int index = int(axes.indexOf(current));
        if (index < 0) {
            index = int(axes.size());
            axes.append(current);
            axis->addItem("Custom axis");
        }
        axis->setCurrentIndex(index);
        axis->setToolTip("Choose a construction axis from the list; create one with Construct > Axis.");
        form->addRow("Copy axis", axis);
        connect(axis, &QComboBox::activated, this, [this, selected, axes](int index) {
            if (index < 0 || index >= axes.size()) return;
            auto after = design;
            for (auto &f : after.features) {
                if (f.id != selected) continue;
                f.dims["copy_axis_point"] = axes[index].first;
                f.dims["copy_axis_dir"] = axes[index].second;
            }
            applyDesignEdit(after, "Set obstacle copy axis");
        });
        addVaneDerivedConstraints(form, design, feature, zero);
    }
    if (feature.kind == Fluid::FeatureKind::FluidShape)
        addFluidShapeProperties(form, feature);
    const bool tube = role == Fluid::Role::Wall && feature.kind == Fluid::FeatureKind::Extrude && feature.dims.value("tube") == "inside";
    if (tube)
        addTubeWallProperties(form, feature);
    if ((role == Fluid::Role::Wall || role == Fluid::Role::Constraint) && !tube) {
        const QStringList representations = Fluid::wallRepresentationKeys();
        auto combo = new QComboBox;
        combo->setObjectName("designWallRepresentation");
        combo->addItems(Fluid::wallRepresentationLabels(Fluid::isSplineWall(design, feature)));
        combo->setCurrentIndex(qMax(0, representations.indexOf(feature.wallSurface)));
        form->addRow("Wall representation", combo);
        connect(combo, &QComboBox::activated, this, [this, selected, representations](int index) {
            auto after = design;
            for (auto &x : after.features) {
                if (x.id == selected)
                    x.wallSurface = representations.value(index, "auto");
            }
            applyDesignEdit(after, "Set wall representation");
        });
    }
    if (role == Fluid::Role::Gas && feature.kind == Fluid::FeatureKind::Extrude && Fluid::zeroVaneDesign(design))
        addGasStartingShape(form, feature);
    if (role == Fluid::Role::Film) {
        text("Film tension (relative to the ambient tension unit)", "film_tension", feature.dims.value("tension", "1"),
             [selected](auto &d, const auto &v) {
                 for (auto &x : d.features) {
                     if (x.id == selected)
                         x.dims["tension"] = v;
                 }
             },
             true, false);
    }
    if (role == Fluid::Role::BoundaryCurve) {
        auto fixed = new QCheckBox("Fixed (contact vertices and edges)");
        fixed->setObjectName("designBoundaryFixed");
        fixed->setChecked(feature.fixed);
        form->addRow(fixed);
        connect(fixed, &QCheckBox::clicked, this, [this, selected](bool on) {
            auto after = design;
            for (auto &x : after.features) {
                if (x.id == selected)
                    x.fixed = on;
            }
            applyDesignEdit(after, "Set boundary curve fixed");
        });
    }
    if (role != Fluid::Role::Constraint)
        return;
    const QStringList labels{"Energy integrand 1 (e1)", "Energy integrand 2 (e2)", "Energy integrand 3 (e3)",
                             "Content integrand 1 (c1)", "Content integrand 2 (c2)", "Content integrand 3 (c3)"};
    const auto keys = constraintDimKeys();
    for (int i = 0; i < labels.size(); ++i) {
        const auto key = keys[i];
        text(labels[i], key, feature.dims.value(key),
             [selected, key](auto &d, const auto &v) {
                 for (auto &x : d.features) {
                     if (x.id != selected)
                         continue;
                     if (v.isEmpty())
                         x.dims.remove(key);
                     else
                         x.dims[key] = v;
                 }
             },
             false, true);
    }
    QStringList names;
    for (const auto &token : feature.dims.value("applies_to").split(',', Qt::SkipEmptyParts)) {
        const auto target = design.feature(token.trimmed());
        names << (target ? target->name : token.trimmed());
    }
    // Task 62a (I3): a name that matches no liquid, gas or film is refused
    // with the reason under the field; nothing is stored for it.
    auto row = new QWidget;
    auto layout = new QVBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    auto input = new QLineEdit(names.join(", "));
    input->setObjectName("designProperty_applies_to");
    auto error = new QLabel;
    error->setObjectName("designProperty_applies_to_error");
    error->setWordWrap(true);
    layout->addWidget(input);
    layout->addWidget(error);
    form->addRow("Applies to (feature names, empty = every liquid)", row);
    auto validate = [this, input, error] {
        QString why;
        Fluid::resolveAppliesTo(design, input->text(), &why);
        error->setText(why);
        input->setProperty("expressionError", why);
        return why;
    };
    connect(input, &QLineEdit::textChanged, this, [validate] { validate(); });
    validate();
    connect(input, &QLineEdit::editingFinished, this, [this, input, selected] {
        QString why;
        const auto ids = Fluid::resolveAppliesTo(design, input->text(), &why);
        if (!ids) {
            statusBar()->showMessage("Applies to refused: " + why);
            return;
        }
        auto after = design;
        for (auto &x : after.features) {
            if (x.id != selected)
                continue;
            if (ids->isEmpty())
                x.dims.remove("applies_to");
            else
                x.dims["applies_to"] = *ids;
        }
        applyDesignEdit(after, "Edit applies_to", designFieldId(selected, "applies_to"));
    });
}

// D-207: the Gas Extrude's Starting shape: the seed map, its presets and the
// saved sweep variants. Every change is one applyDesignEdit; an invalid map
// candidate stays in the widget until Revert or a valid choice, and is never
// written to the document or generated.
// CC-5 (Task 36): a Tube wall's profile, patches and extent; contact angles
// are the Wall rows every wall shows.
// The representation is always the profile level set, so it has no chooser.
void Shell::addTubeWallProperties(QFormLayout *form, const Fluid::Feature &feature)
{
    const auto selected = feature.id;
    Fluid::Feature probe;
    probe.dims["host"] = feature.id;
    QString why;
    const auto profile = Fluid::fluidShapeHost(design, probe, &why);
    static const QStringList shapes = {"Circle", "Slot", "Ellipse", "Rounded rectangle", "Sectors"};
    auto shape = new QLabel(profile ? shapes.value(int(profile->shape)) : why);
    shape->setObjectName("designTubeProfile");
    shape->setWordWrap(true);
    form->addRow("Profile", shape);
    auto patches = new QLineEdit(profile ? profile->patchNames.join(", ") : feature.dims.value("patch_names"));
    patches->setObjectName("designTubePatches");
    patches->setToolTip("Patch names in profile order, comma separated");
    form->addRow("Patches", patches);
    const int count = profile ? int(profile->patchNames.size()) : -1;
    connect(patches, &QLineEdit::editingFinished, this, [this, selected, patches, count] {
        QStringList names;
        for (const auto &n : patches->text().split(','))
            names << n.trimmed();
        if (count >= 0 && (names.size() != count || names.contains(QString()) || QSet<QString>(names.begin(), names.end()).size() != names.size())) {
            patches->setToolTip(QString("Give %1 distinct names, comma separated").arg(count));
            patches->setStyleSheet("border: 1px solid #e5484d;");
            return;
        }
        auto after = design;
        for (auto &f : after.features)
            if (f.id == selected)
                f.dims["patch_names"] = names.join(", ");
        applyDesignEdit(after, "Rename tube wall patches");
    });
    const bool infinite = feature.dims.value("extent") == "infinite";
    auto extent = new QComboBox;
    extent->setObjectName("designTubeExtent");
    extent->addItems({"Distance", "Through all (infinite)"});
    extent->setCurrentIndex(infinite ? 1 : 0);
    extent->setMinimumWidth(160);
    extent->setFixedHeight(28);
    form->addRow("Extent", extent);
    connect(extent, &QComboBox::activated, this, [this, selected](int index) {
        auto after = design;
        for (auto &f : after.features) {
            if (f.id != selected) continue;
            if (index == 1) f.dims["extent"] = "infinite";
            else { f.dims.remove("extent"); f.dims.remove("display_length"); }
        }
        applyDesignEdit(after, "Set tube wall extent");
    });
    if (infinite) {
        auto length = new QLineEdit(feature.dims.value("display_length"));
        length->setObjectName("designTubeDisplayLength");
        length->setPlaceholderText("4 x profile size");
        form->addRow("Display length", length);
        connect(length, &QLineEdit::editingFinished, this, [this, selected, length] {
            auto after = design;
            for (auto &f : after.features) {
                if (f.id != selected) continue;
                if (length->text().trimmed().isEmpty()) f.dims.remove("display_length");
                else f.dims["display_length"] = length->text().trimmed();
            }
            applyDesignEdit(after, "Set tube wall display length");
        });
    }
    auto representation = new QLabel("Profile level set (contact lines cross segment joins)");
    representation->setObjectName("designTubeRepresentation");
    representation->setWordWrap(true);
    form->addRow("Wall representation", representation);
}

// Task 39: a FluidShape's shape, host and volume mode as choices, and its seed
// volume. The anchor, volume and shape keys are the dimension rows above.
void Shell::addFluidShapeProperties(QFormLayout *form, const Fluid::Feature &feature)
{
    const auto selected = feature.id;
    static const QStringList shapes = {"drop", "plug", "sleeve", "bridge", "blob"};
    auto shape = new QComboBox;
    shape->setObjectName("designShapeKind");
    for (const auto &s : shapes) shape->addItem(QString(s[0].toUpper()) + s.mid(1), s);
    if (feature.dims.value("shape") == "solid")
        shape->addItem("From solid", "solid");
    shape->setCurrentIndex(qMax(0, shape->findData(feature.dims.value("shape", "plug"))));
    form->addRow("Shape", shape);
    connect(shape, &QComboBox::activated, this, [this, selected, shape](int) {
        auto after = design;
        for (auto &f : after.features) if (f.id == selected) f.dims["shape"] = shape->currentData().toString();
        applyDesignEdit(after, "Set starting shape");
    });
    auto host = new QComboBox;
    host->setObjectName("designShapeHost");
    const auto hosts = feature.dims.value("shape") == "solid" ? Fluid::placeFluidHosts(design)
                                                              : Fluid::tubeWallHosts(design);
    for (const auto &id : hosts) host->addItem(design.feature(id)->name, id);
    host->setCurrentIndex(host->findData(feature.dims.value("host")));
    form->addRow("Host", host);
    connect(host, &QComboBox::activated, this, [this, selected, host](int) {
        auto after = design;
        for (auto &f : after.features) if (f.id == selected) f.dims["host"] = host->currentData().toString();
        applyDesignEdit(after, "Set starting shape host");
    });
    if (feature.dims.value("shape") == "solid") {
        auto source = new QComboBox;
        source->setObjectName("designShapeSource");
        for (const auto &id : Fluid::solidSeedSources(design))
            source->addItem(design.feature(id)->name, id);
        source->setCurrentIndex(source->findData(feature.dims.value("source")));
        form->addRow("Source solid", source);
        connect(source, &QComboBox::activated, this, [this, selected, source](int) {
            auto after = design;
            for (auto &f : after.features)
                if (f.id == selected) f.dims["source"] = source->currentData().toString();
            applyDesignEdit(after, "Set seed source");
        });
    }
    auto mode = new QComboBox;
    mode->setObjectName("designShapeVolumeMode");
    mode->addItem("Design units", "physical");
    if (!design.reportScales.isDefault() || feature.dims.value("volume_mode") == "normalized") mode->addItem("V*", "normalized");
    mode->setCurrentIndex(qMax(0, mode->findData(feature.dims.value("volume_mode", "physical"))));
    form->addRow("Volume mode", mode);
    connect(mode, &QComboBox::activated, this, [this, selected, mode](int) {
        auto after = design;
        for (auto &f : after.features) if (f.id != selected) continue; else if (mode->currentData() == "normalized") f.dims["volume_mode"] = "normalized"; else f.dims.remove("volume_mode");
        applyDesignEdit(after, "Set volume mode");
    });
    // The seed volume is the generated starting mesh's, read only (CC-6).
    QString seed = "unavailable";
    QString why;
    const Fluid::Evaluator e(design);
    const auto profile = Fluid::fluidShapeHost(design, feature, &why);
    const double h = e.length(feature.meshLength.isEmpty() ? design.mesh.targetLength : feature.meshLength, &why).value_or(NAN);
    if ((profile || feature.dims.value("shape") == "solid") && h > 0) {
        const auto mesh = Fluid::fluidShapeMesh(design, feature, e, h);
        if (mesh.errors.isEmpty())
            seed = QString::number(Fluid::fromSI(Fluid::Quantity::Volume, Fluid::effectiveUnits(design.units).length, mesh.seedVolume), 'g', 6);
        else
            seed = mesh.errors.join("; ");
    } else if (!why.isEmpty())
        seed = why;
    auto seedLabel = new QLabel(seed);
    seedLabel->setObjectName("designShapeSeedVolume");
    seedLabel->setWordWrap(true);
    form->addRow("Seed volume", seedLabel);
}

void Shell::addGasStartingShape(QFormLayout *form, const Fluid::Feature &gas)
{
    const auto tokens = Theme::tokens(Theme::current());
    const auto layout = Fluid::zeroVaneLayout(design);
    const int count = layout.set.count;
    const Fluid::Id id = gas.id;
    auto group = new QGroupBox("Starting shape");
    group->setObjectName("designGasStartingShape");
    auto column = new QVBoxLayout(group);
    column->setContentsMargins(4, 4, 4, 4);
    column->setSpacing(8);
    form->addRow(group);
    auto summary = new QLabel;
    summary->setObjectName("designSeedSummary");
    summary->setWordWrap(true);
    summary->setMinimumHeight(40);
    const QColor error = tokens.error;
    auto show = [summary, error](bool valid, const QString &text) {
        QPalette palette = summary->palette();
        palette.setColor(QPalette::WindowText, valid ? QColor("#3ecf8e") : error);
        summary->setPalette(palette);
        summary->setText((valid ? "Valid: " : "Invalid: ") + text);
    };
    auto describe = [count](const Fluid::SeedSummary &s) {
        return QString("%1, kept %2 of %3 sectors, %4 %5 crossed").arg(s.name).arg(s.kept).arg(count).arg(s.crossings)
            .arg(s.crossings == 1 ? "window" : "windows");
    };
    const auto saved = count >= 2 ? Fluid::savedSeed(gas, count) : Fluid::SavedSeed{};
    const auto variants = count >= 2 ? Fluid::savedVariants(gas, count) : Fluid::SavedVariants{};
    auto reset = new QPushButton("Reset presets"); Theme::setRole(reset, "caution", "rotate-ccw");
    reset->setObjectName("designSeedResetPresets");
    reset->setFixedHeight(28);
    reset->setToolTip("Remove the saved starting shape and sweep variants; the presets for the current copy count apply.");
    connect(reset, &QPushButton::clicked, this, [this, id] {
        applyDesignEdit(Fluid::withResetPresets(design, id), "Reset starting shape presets");
    });
    if (count < 2) {
        column->addWidget(summary);
        show(false, layout.errors.join('\n'));
        reset->hide();
        column->addWidget(reset);
        return;
    }
    const auto savedState = saved.state.value_or(Fluid::ringState(count));
    const auto set = layout.set;
    auto map = new Fluid::SeedMap;
    map->setSeed(set, savedState);
    column->addWidget(map);
    const auto presets = Fluid::standardSeeds(count);
    auto preset = new QComboBox;
    preset->setObjectName("designSeedPreset");
    preset->setMinimumWidth(160);
    preset->setFixedHeight(28);
    for (const auto &p : presets)
        preset->addItem(p.name);
    preset->addItem("Custom");
    preset->setCurrentText(saved.state ? Fluid::seedPresetName(*saved.state, count) : QString("Custom"));
    column->addWidget(preset);
    column->addWidget(summary);
    auto revert = new QPushButton("Revert"); Theme::setRole(revert, "caution", "rotate-ccw");
    revert->setObjectName("designSeedRevert");
    revert->setFixedHeight(28);
    revert->hide();
    column->addWidget(revert);
    if (!saved.error.isEmpty())
        show(false, saved.error);
    else if (!layout.errors.isEmpty())
        show(false, layout.errors.join('\n'));
    else
        show(true, describe(Fluid::summarizeSeed(savedState, count)));
    connect(preset, &QComboBox::activated, this, [this, id, presets, count](int index) {
        if (index >= 0 && index < presets.size())
            applyDesignEdit(Fluid::withSeedState(design, id, presets[index].state, count), "Set starting shape " + presets[index].name);
    });
    map->edited = [this, id, count, show, revert, preset](const Fluid::SeedState &candidate) {
        const auto s = Fluid::summarizeSeed(candidate, count);
        if (s.valid) {
            applyDesignEdit(Fluid::withSeedState(design, id, candidate, count), "Edit starting shape");
            return;
        }
        // Kept in the widget only; the document and any generation keep the saved shape.
        show(false, s.why);
        preset->setCurrentText("Custom");
        revert->show();
    };
    connect(revert, &QPushButton::clicked, this, [map, set, savedState, show, describe, count, revert, preset] {
        map->setSeed(set, savedState);
        preset->setCurrentText(Fluid::seedPresetName(savedState, count));
        show(true, describe(Fluid::summarizeSeed(savedState, count)));
        revert->hide();
    });

    // Saved sweep variants: Use / Name / Starting shape.
    auto table = new QTableWidget(0, 3);
    table->setObjectName("designSeedVariants");
    table->setHorizontalHeaderLabels({"Use", "Name", "Starting shape"});
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(26);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    table->horizontalHeader()->resizeSection(0, 40);
    table->horizontalHeader()->resizeSection(1, 96);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setMinimumHeight(112);
    table->setMaximumHeight(180);
    const auto list = variants.variants;
    for (int row = 0; row < list.size(); ++row) {
        table->insertRow(row);
        auto use = new QTableWidgetItem;
        use->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        use->setCheckState(list[row].sweep ? Qt::Checked : Qt::Unchecked);
        table->setItem(row, 0, use);
        auto name = new QTableWidgetItem(list[row].name);
        name->setToolTip(list[row].name);
        table->setItem(row, 1, name);
        auto state = new QTableWidgetItem(Fluid::seedStateText(list[row].state));
        state->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        table->setItem(row, 2, state);
    }
    column->addWidget(table);
    connect(table, &QTableWidget::itemChanged, this, [this, id, count, list, table](QTableWidgetItem *item) {
        auto after = list;
        const int row = item->row();
        if (row < 0 || row >= after.size())
            return;
        if (item->column() == 0) {
            after[row].sweep = item->checkState() == Qt::Checked;
            if (after[row].sweep != list[row].sweep)
                applyDesignEdit(Fluid::withSeedVariants(design, id, after, count), "Use sweep variant " + after[row].name);
        } else if (item->column() == 1) {
            const QString problem = Fluid::variantNameProblem(item->text(), list, row);
            if (!problem.isEmpty()) {
                statusBar()->showMessage("Rename refused: " + problem);
                const QSignalBlocker block(table);
                item->setText(list[row].name);
                return;
            }
            after[row].name = item->text();
            if (after[row].name != list[row].name)
                applyDesignEdit(Fluid::withSeedVariants(design, id, after, count), "Rename sweep variant");
        }
    });
    auto buttons = new QHBoxLayout;
    auto add = new QPushButton("Save current"); Theme::setRole(add, "command", "save");
    add->setObjectName("designSeedAddVariant");
    add->setFixedSize(104, 28);
    auto remove = new QPushButton("Remove"); Theme::setRole(remove, "caution", "trash-2");
    remove->setObjectName("designSeedRemoveVariant");
    remove->setFixedSize(104, 28);
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addStretch(1);
    column->addLayout(buttons);
    auto naming = new QWidget;
    auto nameRow = new QHBoxLayout(naming);
    nameRow->setContentsMargins(0, 0, 0, 0);
    nameRow->setSpacing(8);
    auto nameInput = new QLineEdit(Fluid::nextVariantName(list));
    nameInput->setObjectName("designSeedVariantName");
    nameInput->setMinimumSize(160, 28);
    auto saveName = new QPushButton("Save"); Theme::setRole(saveName, "primary", "save");
    saveName->setObjectName("designSeedVariantSave");
    saveName->setFixedHeight(28);
    auto cancelName = new QPushButton("Cancel"); Theme::setRole(cancelName, "command", "");
    cancelName->setObjectName("designSeedVariantCancel");
    cancelName->setFixedHeight(28);
    nameRow->addWidget(nameInput, 1);
    nameRow->addWidget(saveName);
    nameRow->addWidget(cancelName);
    naming->hide();
    column->addWidget(naming);
    auto nameError = new QLabel;
    nameError->setObjectName("designSeedVariantError");
    nameError->setWordWrap(true);
    QPalette invalid = nameError->palette();
    invalid.setColor(QPalette::WindowText, error);
    nameError->setPalette(invalid);
    nameError->hide();
    column->addWidget(nameError);
    connect(add, &QPushButton::clicked, this, [naming, nameInput, list] {
        nameInput->setText(Fluid::nextVariantName(list));
        naming->show();
        nameInput->setFocus();
        nameInput->selectAll();
    });
    connect(cancelName, &QPushButton::clicked, this, [naming, nameError] {
        naming->hide();
        nameError->hide();
    });
    const auto savedOk = saved.state;
    auto save = [this, id, count, list, nameInput, nameError, savedOk] {
        QString problem = Fluid::variantNameProblem(nameInput->text(), list);
        if (problem.isEmpty() && !savedOk)
            problem = "The saved starting shape is invalid; choose a preset first";
        for (const auto &v : list)
            if (problem.isEmpty() && savedOk && v.state.keep == savedOk->keep && v.state.open == savedOk->open)
                problem = "This starting shape is already saved as " + v.name;
        if (!problem.isEmpty()) {
            nameError->setText(problem);
            nameError->show();
            return;
        }
        auto after = list;
        after.append({nameInput->text(), *savedOk, true});
        applyDesignEdit(Fluid::withSeedVariants(design, id, after, count), "Save sweep variant " + nameInput->text());
    };
    connect(saveName, &QPushButton::clicked, this, save);
    connect(nameInput, &QLineEdit::returnPressed, this, save);
    connect(remove, &QPushButton::clicked, this, [this, id, count, list, table] {
        const int row = table->selectionModel()->hasSelection() ? table->currentRow() : -1;
        if (row < 0 || row >= list.size()) {
            statusBar()->showMessage("Select a saved variant to remove");
            return;
        }
        auto after = list;
        after.removeAt(row);
        applyDesignEdit(Fluid::withSeedVariants(design, id, after, count), "Remove sweep variant");
    });
    if (!variants.error.isEmpty()) {
        auto problem = new QLabel(variants.error);
        problem->setObjectName("designSeedVariantsError");
        problem->setWordWrap(true);
        problem->setPalette(invalid);
        column->addWidget(problem);
        table->setEnabled(false);
        add->setEnabled(false);
        remove->setEnabled(false);
    }
    reset->setVisible(!saved.error.isEmpty() || !variants.error.isEmpty());
    column->addWidget(reset);
}

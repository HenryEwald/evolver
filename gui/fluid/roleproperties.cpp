#include "../shell.h"
#include "constraintrole.h"
#include "wallrepresentation.h"
#include "evaluator.h"
#include <QRegularExpression>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QStatusBar>
#include <QSpinBox>
#include <QVBoxLayout>

// Properties rows for the surface roles (RD-10, RD-13): the wall representation
// of Wall and Constraint, the Film tension, the Boundary curve fixed flag and
// the Constraint energy and content integrands. Every change is one Design
// edit through applyDesignEdit; the generator reads the same keys.

QStringList Shell::constraintDimKeys()
{
    return {"e1", "e2", "e3", "c1", "c2", "c3", "applies_to"};
}

void Shell::addRoleProperties(QFormLayout *form, const Fluid::Feature &feature, const DesignTextField &text)
{
    const auto selected = feature.id;
    const auto role = feature.role;
    if (role == Fluid::Role::Obstacle) {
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
    }
    if (role == Fluid::Role::Wall || role == Fluid::Role::Constraint) {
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

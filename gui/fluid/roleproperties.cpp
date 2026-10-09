#include "../shell.h"
#include "constraintrole.h"
#include "wallrepresentation.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QStatusBar>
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

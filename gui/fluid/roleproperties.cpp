#include "../shell.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>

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
        const QStringList representations{"auto", "exact", "boundary", "levelset"};
        auto combo = new QComboBox;
        combo->setObjectName("designWallRepresentation");
        combo->addItems({"Auto", "Exact", "Boundary", "Level-set"});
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
    text("Applies to (feature names, empty = every liquid)", "applies_to", names.join(", "),
         [selected](auto &d, const auto &v) {
             QStringList ids;
             for (const auto &token : v.split(',', Qt::SkipEmptyParts)) {
                 const auto name = token.trimmed();
                 QString id = name;
                 for (const auto &candidate : d.features) {
                     if (candidate.name == name)
                         id = candidate.id;
                 }
                 ids << id;
             }
             for (auto &x : d.features) {
                 if (x.id != selected)
                     continue;
                 if (ids.isEmpty())
                     x.dims.remove("applies_to");
                 else
                     x.dims["applies_to"] = ids.join(",");
             }
         },
         false, true);
}

// gui/tests/test_ribbonmodel.cpp
#include "unit.h"
#include "actions.h"
#include "ribbonmodel.h"
#include "fluid/sketchcontroller.h"
#include <QFile>
#include <QSet>

UNIT_SUITE(ribbonModel)
{
    const QList<RibbonTab> tabs = Ribbon::build(Actions::all());
    QStringList names;
    for (const RibbonTab &tab : tabs)
        names << tab.name;
    u.check(names == QStringList({"DESIGN", "FLUID", "MESH", "STUDY", "RESULTS", "RESEARCH", "SKETCH"}), "tab order");

    QSet<QString> seen;
    bool unique = true;
    bool registered = true;
    bool iconed = true;
    for (const RibbonTab &tab : tabs)
        for (const RibbonGroup &group : tab.groups)
            for (const QString &id : group.actionIds) {
                unique &= !seen.contains(id);
                seen.insert(id);
                const ActionSpec *spec = Actions::find(id);
                registered &= spec != nullptr;
                iconed &= spec && spec->icon.startsWith("ev-");
            }
    u.check(unique, "each action appears once on the ribbon");
    u.check(registered, "every ribbon action is registered");
    u.check(iconed, "every ribbon action names an Evolver icon");

    QStringList designGroups;
    for (const RibbonGroup &group : tabs[0].groups)
        designGroups << group.name;
    u.check(designGroups == QStringList({"CREATE", "INSERT", "MODIFY", "SHAPE", "ASSIGN", "CONSTRUCT", "INSPECT", "STUDY"}), "DESIGN groups in order");
    u.check(tabs[0].groups[0].actionIds.value(0) == "design.sketch_new", "Create sketch leads CREATE");
    u.check(tabs[6].contextual && !tabs[5].contextual && !tabs[0].contextual, "only SKETCH is contextual");
    QStringList researchGroups;for(const auto &group:tabs[5].groups)researchGroups<<group.name;
    u.check(researchGroups==QStringList({"PROJECT","REPLICATION","AGENT","REPORT"}),"RESEARCH task groups");

    bool run = false;
    for (const RibbonGroup &group : tabs[3].groups)
        if (group.name == "RUN")
            run = group.actionIds.contains("evolve.go") && group.actionIds.contains("design.study_stop");
    u.check(run, "STUDY RUN holds Run and Stop");

    // R4 (Task 40): every sketch tool and the curvature constraint is a
    // SKETCH ribbon action on the design.sketch coverage row with a real icon.
    QHash<QString, QString> sketchGroup;
    for (const RibbonGroup &group : tabs[6].groups)
        for (const QString &id : group.actionIds)
            sketchGroup.insert(id, group.name);
    const QStringList createTools = {"select", "line", "rectangle", "circle", "arc", "centre_rectangle", "circle_2point",
                                     "circle_3point", "arc_3point", "arc_tangent", "point", "polygon", "slot", "ellipse", "spline"};
    for (const QString &name : Fluid::sketchToolNames()) {
        const QString id = "design.sketch_tool_" + name;
        const ActionSpec *spec = Actions::find(id);
        QString expected = createTools.contains(name) ? "CREATE" : "MODIFY";
        if (name == "dimension")
            expected = "DIMENSION";
        u.check(spec && spec->coverageRow == "design.sketch", "sketch tool " + name + " is a design.sketch action");
        u.check(sketchGroup.value(id) == expected, "sketch tool " + name + " sits in SKETCH " + expected);
        u.check(spec && QFile::exists(":/icons/evolver/" + spec->icon + ".svg"), "sketch tool " + name + " icon resource exists");
    }
    const ActionSpec *curvature = Actions::find("design.sketch_constraint_curvature");
    u.check(curvature && curvature->coverageRow == "design.sketch", "curvature constraint is a design.sketch action");
    u.check(sketchGroup.value("design.sketch_constraint_curvature") == "CONSTRAINTS", "curvature constraint sits in SKETCH CONSTRAINTS");
    u.check(curvature && QFile::exists(":/icons/evolver/" + curvature->icon + ".svg"), "curvature constraint icon resource exists");

    u.check(Ribbon::collapse({300, 200, 100}, {60, 60, 60}, 700) == QVector<bool>({false, false, false}), "fits: nothing collapses");
    u.check(Ribbon::collapse({300, 200, 100}, {60, 60, 60}, 580) == QVector<bool>({false, false, true}), "rightmost group collapses first");
    u.check(Ribbon::collapse({300, 200, 100}, {60, 60, 60}, 500) == QVector<bool>({false, true, true}), "then the next one left");
    u.check(Ribbon::collapse({300, 200, 100}, {60, 60, 60}, 100) == QVector<bool>({true, true, true}), "everything collapses when nothing fits");
    u.check(Ribbon::collapse({300, 200, 100}, {60, 60, 60}, 500, {0}) == QVector<bool>({true, false, false}), "a listed group collapses first");
    u.check(Ribbon::collapse({300, 200, 100}, {60, 60, 60}, 330, {0}) == QVector<bool>({true, false, true}), "then right to left");
}

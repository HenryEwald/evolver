// gui/ribbonmodel.cpp
#include "ribbonmodel.h"
#include <algorithm>

namespace {
const QList<QPair<QString, QStringList>> &order()
{
    static const QList<QPair<QString, QStringList>> tabs = {
        {"DESIGN", {"CREATE", "INSERT", "MODIFY", "SHAPE", "ASSIGN", "CONSTRUCT", "INSPECT", "STUDY"}},   // D-259: INSERT (CAD import), SHAPE (Modify tools)
        {"FLUID", {"PLACE", "MATERIALS", "ASSIGN", "CONTACT", "LOADS"}},
        {"MESH", {"SIZING", "PREVIEW"}},
        {"STUDY", {"GENERATE", "RUN", "CHECK", "MAP", "MONITOR", "EXPORT"}},
        {"RESULTS", {"REPORT", "STABILITY"}},
        {"RESEARCH", {"PROJECT", "REPLICATION", "AGENT", "REPORT"}},
        {"SKETCH", {"CREATE", "MODIFY", "CONSTRAINTS", "DIMENSION", "FINISH"}},
    };
    return tabs;
}
}

namespace Ribbon {
QList<RibbonTab> build(const QList<ActionSpec> &actions)
{
    QList<RibbonTab> tabs;
    for (const auto &entry : order()) {
        RibbonTab tab;
        tab.name = entry.first;
        tab.contextual = entry.first == "SKETCH";
        for (const QString &groupName : entry.second) {
            QList<const ActionSpec *> members;
            for (const ActionSpec &spec : actions)
                if (spec.ribbonTab == tab.name && spec.ribbonGroup == groupName)
                    members << &spec;
            std::stable_sort(members.begin(), members.end(), [](const ActionSpec *a, const ActionSpec *b) {
                return a->ribbonOrder < b->ribbonOrder;
            });
            if (members.isEmpty())
                continue;
            RibbonGroup group;
            group.name = groupName;
            for (const ActionSpec *spec : members)
                group.actionIds << spec->id;
            tab.groups << group;
        }
        tabs << tab;
    }
    return tabs;
}

QVector<bool> collapse(const QVector<int> &expanded, const QVector<int> &collapsed, int available, const QVector<int> &first)
{
    QVector<bool> result(expanded.size(), false);
    auto width = [&] {
        int total = 0;
        for (int i = 0; i < expanded.size(); ++i)
            total += result[i] ? collapsed.value(i) : expanded[i];
        return total;
    };
    for (int i : first)
        if (i >= 0 && i < result.size() && width() > available)
            result[i] = true;
    for (int i = int(expanded.size()) - 1; i >= 0 && width() > available; --i)
        result[i] = true;
    return result;
}
}

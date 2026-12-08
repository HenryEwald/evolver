// gui/ribbonmodel.h
#pragma once
#include "actions.h"

struct RibbonGroup {
    QString name;
    QStringList actionIds;
};

struct RibbonTab {
    QString name;
    QList<RibbonGroup> groups;
    bool contextual = false;
};

namespace Ribbon {
// D-174: tab order, and group order inside each tab, are fixed here; the
// registry only says which tab and group an action belongs to.
QList<RibbonTab> build(const QList<ActionSpec> &);
// Collapse groups right to left until the row fits `available` pixels.
// D-259: groups listed in `first` (indices) collapse before the right-to-left pass.
QVector<bool> collapse(const QVector<int> &expandedWidths, const QVector<int> &collapsedWidths, int available, const QVector<int> &first = {});
}

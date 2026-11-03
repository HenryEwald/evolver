// gui/fluid/checksmodel.h
// CC-7 (Task 38): the rows the Checks panel and its status chip show, and
// whether Generate may run. Pure; recomputed after every design edit.
#pragma once
#include "designchecks.h"
namespace Fluid {
struct CheckRow {
    DesignCheck check;
    QString featureName;
    bool fixEnabled = false;       // the fix applies to this design (or opens the fillet tool)
};
struct CheckCounts { int errors = 0, warnings = 0, infos = 0; };
// Errors first, then warnings, then info; design order within a severity.
QVector<CheckRow> checkRows(const FluidDesign &);
CheckCounts checkCounts(const QVector<CheckRow> &);
// The chip text: "2 errors · 1 warning", or "No issues".
QString checkChipText(const CheckCounts &);
// A fix the UI owns (move_anchor puts a blob's centre a quarter radius inside its wall,
// pick_host chooses the only Tube wall), else applyCheckFix; fillet_corners
// opens a sketch tool and returns nothing here.
std::optional<FluidDesign> applyRowFix(const FluidDesign &, const DesignCheck &);
// The first error message, which disables Generate; empty when Generate may run.
QString generateBlock(const QVector<CheckRow> &);
}

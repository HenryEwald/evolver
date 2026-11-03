#pragma once
#include <QString>
class QWidget;
class Shell;
// Task 41: STUDY > MAP > Regime map (plan 5.2). Runs Mcp::runRegimeMap
// through a private MCP stack, like the critical-fill panel.
QWidget *regimePanel(Shell &);
bool runRegimeMap(Shell &);          // design.study_run_regime
QString regimeResultsFolder(Shell &); // last finished or stopped output, empty before a run

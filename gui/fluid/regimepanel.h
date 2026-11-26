#pragma once
#include <QString>
class QWidget;
class Shell;
// Task 41: STUDY > MAP > Regime map (plan 5.2). Runs Mcp::runRegimeMap
// through a private MCP stack, like the critical-fill panel.
QWidget *regimePanel(Shell &);
bool runRegimeMap(Shell &);          // design.study_run_regime
QString regimeResultsFolder(Shell &); // last finished or stopped output, empty before a run
// D-241: read-only views of the private stack; neither creates it.
QString regimeWorkRoot(Shell &);     // the stack's project root (workers' runs/mcp-*/transcript.txt), empty before one exists
QString regimeLiveFolder(Shell &);   // the output folder of the running or last run, empty before a run
bool regimeMapRunning(Shell &);

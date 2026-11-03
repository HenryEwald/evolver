// gui/fluid/checkspanel.h
// CC-7 (Task 38): the Checks dock (designChecksPanel) and the status-bar chip
// (designChecksChip). Both redraw from checkRows() after every design render.
#pragma once
class Shell;
namespace Fluid { struct CheckRow; }
// Opens (creating on first use) and raises the Checks dock.
bool showDesignChecks(Shell &);
// Recomputes the rows, the chip and Generate's enablement.
void refreshDesignChecks(Shell &);

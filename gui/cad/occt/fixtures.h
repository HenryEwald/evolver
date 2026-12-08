#pragma once
// D-259 Task 12: the STEP and IGES fixtures of gui/tests/data/cad/ (vessel.step,
// vessel.igs, cylinder.step, plate-with-hole.step), in millimetres.
#include <QString>
namespace Cad {
bool makeFixtures(const QString &directory, QString *why);
// G-CAD1 STEP half: a cup (tank wall) as STEP in millimetres: a solid
// cylinder of radius outer and height along axis from base, less a bore of
// radius inner from depth floor up through the open top.
bool makeCup(const QString &path, const double base[3], const double axis[3], double inner, double outer, double height,
             double floor);
}

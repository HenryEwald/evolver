// gui/tests/test_responsive.cpp
#include "unit.h"
#include "responsive.h"

UNIT_SUITE(responsiveFlow)
{
    u.check(Responsive::flowRows({}, 300, 6).isEmpty(), "no items, no rows");
    u.check(Responsive::flowRows({100, 100, 100}, 312, 6) == QVector<int>({0, 0, 0}), "three fit exactly with spacing");
    u.check(Responsive::flowRows({100, 100, 100}, 311, 6) == QVector<int>({0, 0, 1}), "one pixel short wraps the third");
    u.check(Responsive::flowRows({400}, 300, 6) == QVector<int>({0}), "a lone wide item stays on row 0");
    u.check(Responsive::flowRows({400, 50}, 300, 6) == QVector<int>({0, 1}), "the item after a wide one wraps");
    u.check(Responsive::flowRows({120, 140, 160, 90}, 300, 8) == QVector<int>({0, 0, 1, 1}), "button row wraps by width");
    u.check(Responsive::StackWidth == 360 && Responsive::LabelMax == 150, "stacking constants match D-211");
}

#include "unit.h"
#include "fluid/convexpieces.h"
#include "fluid/containment.h"
#include "fluid/vaneset.h"
#include "fluid/vecmath.h"
#include <QMap>
#include <QSet>
#include <cmath>
using namespace Fluid;
namespace {
// fe/vanetank-zero-thickness.fe: RD 1, HC 0.6, BB 0.5, VW 0.15, UVH 0.35, FILL 0.8, SA 0.9, SB 0.3.
const double Pi = std::acos(-1.0);
const double VTank = 2 * Pi * 0.6 + 4.0 / 3 * Pi * 0.5;
const double SH = (1 - 0.8) * VTank / (4 * (0.81 - 0.09));
PlateObstacle homeworkVane()
{
    const QVector<QPointF> outline{{0, -1.3}, {1.3, -1.3}, {1.3, -0.6}, {0.15, -0.6}, {0.15, 0.95}, {1.3, 0.95}, {1.3, 1.3}, {0, 1.3}};
    PlateObstacle plate;
    plate.origin = {0, 0, 0};
    plate.eu = {1, 0, 0};
    plate.ev = {0, 0, 1};
    plate.n = cross(plate.eu, plate.ev);
    QString error;
    plate.pieces = convexPieces(outline, &error);
    return plate;
}
Containment homeworkTank()
{
    return domedTank({0, 0, 0}, {0, 0, 1}, 1, 1.2, 0.5, 0.5);
}
VaneSet homeworkSet()
{
    QString error;
    auto set = radialVanes(homeworkVane(), {0, 0, 0}, {0, 0, 1}, 4, &error);
    set->window = *vaneWindow(*set, homeworkTank(), &error);
    return *set;
}
QVector<Vec3> diamond(double r, double z)
{
    return {{r, 0, z}, {0, r, z}, {-r, 0, z}, {0, -r, z}};
}
QString key(Vec3 p)
{
    auto c = [](double v) { return QString::number(std::round(v * 1e9) / 1e9 + 0.0, 'f', 9); };
    return c(p.x) + "," + c(p.y) + "," + c(p.z);
}
}
UNIT_SUITE(fluidVaneSet)
{
    u.check(shortest(0.15) == "0.15" && shortest(-0.6) == "-0.6" && shortest(1) == "1", "shortest round-trip text");
    u.check(linearText({0, -1, 0}, 0) == "-y" && linearText({0.5, 0, 0}, -0.25) == "0.5*x-0.25" && linearText({0, 0, 0}, 0) == "0", "linear text");
    QString error;
    const auto set = radialVanes(homeworkVane(), {0, 0, 0}, {0, 0, 1}, 4, &error);
    u.check(set.has_value(), "homework vane accepted: " + error);
    if (!set)
        return;
    u.check(norm(set->e1 - Vec3{1, 0, 0}) < 1e-12 && norm(set->e2 - Vec3{0, 1, 0}) < 1e-12, "copy 0 points along +x");
    u.check(vaneLabel(*set, 0) == "+x" && vaneLabel(*set, 1) == "+y" && vaneLabel(*set, 2) == "-x" && vaneLabel(*set, 3) == "-y", "axis labels");
    const auto window = vaneWindow(*set, homeworkTank(), &error);
    u.check(window.has_value(), "window derived: " + error);
    if (!window)
        return;
    u.near(window->s0, 0.15, 0, "window s0");
    u.near(window->s1, 1, 1e-12, "window s1");
    u.near(window->t0, -0.6, 0, "window t0");
    u.near(window->t1, 0.95, 0, "window t1");
    auto placed = *set;
    placed.window = *window;
    const auto vc = vaneConstraints(placed);
    QStringList listed;
    for (const auto &c : vc.list)
        listed.append(c.name + ":" + c.expression + (c.nonnegative ? ">=" : "="));
    const QStringList expected{"zv_lock_1:y>=", "zv_lock_2:x>=", "zv_lock_3:-x>=", "zv_lock_4:-y>=", "zv_plane_1:y=", "zv_plane_2:x=",
        "zv_win_1:(x-0.15)*(1-x)>=", "zv_win_2:(y-0.15)*(1-y)>=", "zv_win_3:(-x-0.15)*(1+x)>=", "zv_win_4:(-y-0.15)*(1+y)>=",
        "zv_height:(0.95-z)*(z+0.6)>="};
    u.check(listed == expected, "constraints equal the hand file's: " + listed.join(" "));
    u.check(vc.sectorLocks.value(0) == QStringList{"zv_lock_1", "zv_lock_2"} && vc.sectorLocks.value(3) == QStringList{"zv_lock_2", "zv_lock_4"}, "sector locks Q1 and Q4");
    u.check(vc.seam.value(2) == QStringList{"zv_plane_1", "zv_win_3", "zv_height"}, "seam constraints of the -x copy");
    const auto section = sectionPolygon(placed, homeworkTank(), 64, &error);
    u.check(section && section->first() == QPointF(0, -1.1) && section->last() == QPointF(0, 1.1), "section runs pole to pole");
    if (section) {
        const auto vanes = vaneRegion(placed, *section);
        u.check(vanes.size() == 3, "vane region is strip, bottom cap and top cap");
        double area = 0;
        const auto opening = windowRegion(placed, *section);
        for (int i = 0; i < opening.size(); ++i)
            area += opening[i].x() * opening[(i + 1) % opening.size()].y() - opening[(i + 1) % opening.size()].x() * opening[i].y();
        double reference = 0.85 * 1.2;
        for (int i = 0; i < 20000; ++i) {
            const double t = 0.6 + 0.35 * (i + 0.5) / 20000;
            reference += (std::sqrt(1 - std::pow((t - 0.6) / 0.5, 2)) - 0.15) * 0.35 / 20000;
        }
        u.near(area / 2, reference, 2e-3, "opening area");
    }
    u.check(!radialVanes(homeworkVane(), {0, 0, 0}, {0, 0, 1}, 1, &error) && error.contains("at least 2"), "one copy refused");
    u.check(!radialVanes(homeworkVane(), {0, 0, 0}, {0, 1, 0}, 4, &error) && error.contains("contain the copy axis"), "plane without the axis refused");
    auto both = homeworkVane();
    for (auto &piece : both.pieces)
        for (auto &p : piece)
            p.setX(p.x() - 0.5);
    u.check(!radialVanes(both, {0, 0, 0}, {0, 0, 1}, 4, &error) && error.contains("one side"), "outline across the axis refused");
    PlateObstacle notch = homeworkVane();
    notch.pieces.append({{0.5, 0.1}, {0.6, 0.1}, {0.6, 0.2}, {0.5, 0.2}});
    auto notched = radialVanes(notch, {0, 0, 0}, {0, 0, 1}, 4, &error);
    u.check(notched && !vaneWindow(*notched, homeworkTank(), &error) && error.contains("one rectangle"), "opening that is not a rectangle refused");
}

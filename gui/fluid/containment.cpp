#include "containment.h"
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
QString num(double v)
{
    return QString::number(v, 'g', 17);
}
double polyValue(const QVector<double> &c, double s)
{
    double value = 0;
    for (int k = c.size() - 1; k >= 0; --k)
        value = value * s + c[k];
    return value;
}
QString polyText(const QVector<double> &c, const QString &s)
{
    QString text = "(" + num(c.last()) + ")";
    for (int k = c.size() - 2; k >= 0; --k)
        text = "(" + text + "*" + s + "+(" + num(c[k]) + "))";
    return text;
}
int pieceAt(const Containment &c, double s)
{
    int i = 0;
    while (i + 1 < c.pieces.size() && s > c.pieces[i + 1].sFrom)
        ++i;
    return i;
}
QVector<double> dome(double R, double h)
{
    return {R * R, 0, -R * R / (h * h)};
}
}
Containment domedTank(Vec3 c0, Vec3 axis, double R, double L, double lowAspect, double highAspect)
{
    Containment c;
    c.c0 = c0;
    c.axis = unit(axis);
    c.R = R;
    const double half = L / 2;
    const double hl = lowAspect * R;
    const double hh = highAspect * R;
    if (hl > 0)
        c.pieces.append({-half - hl, -half, dome(R, hl), -half});
    else
        c.flatLow = true;
    c.pieces.append({-half, half, {R * R}});
    if (hh > 0)
        c.pieces.append({half, half + hh, dome(R, hh), half});
    else
        c.flatHigh = true;
    return c;
}
double containmentValue(const Containment &c, Vec3 x)
{
    if (!c.planes.isEmpty()) {
        double f = INFINITY;
        for (const auto &plane : c.planes)
            f = std::min(f, dot(x - plane.point, plane.normal) / c.R);
        return f;
    }
    const Vec3 y = x - c.c0;
    const double s = dot(y, c.axis);
    const Vec3 radial = y - c.axis * s;
    const double rho2 = dot(radial, radial);
    const auto &piece = c.pieces[pieceAt(c, s)];
    double f = (polyValue(piece.r2, s - piece.polynomialOrigin) - rho2) / (c.R * c.R);
    if (c.flatLow)
        f = std::min(f, 2 * (s - c.pieces.first().sFrom) / c.R);
    if (c.flatHigh)
        f = std::min(f, 2 * (c.pieces.last().sTo - s) / c.R);
    return f;
}
QString planeFormula(const ContainPlane &p)
{
    // Unit gradient: the constraint value is the distance from the wall.
    return "((" + num(p.normal.x) + ")*x+(" + num(p.normal.y) + ")*y+(" + num(p.normal.z) + ")*z-(" + num(dot(p.point, p.normal)) + ")) = 0";
}
QString containmentFormula(const Containment &c)
{
    if (!c.planes.isEmpty()) {
        QString f;
        for (const auto &plane : c.planes) {
            const QString text = planeFormula(plane).section(" = ", 0, 0);
            f = f.isEmpty() ? text : "minimum(" + f + "," + text + ")";
        }
        return f + " = 0";
    }
    const QString dx = "(x-(" + num(c.c0.x) + "))";
    const QString dy = "(y-(" + num(c.c0.y) + "))";
    const QString dz = "(z-(" + num(c.c0.z) + "))";
    const QString s = "(" + num(c.axis.x) + "*" + dx + "+" + num(c.axis.y) + "*" + dy + "+" + num(c.axis.z) + "*" + dz + ")";
    const QString rho2 = "((" + dx + "-(" + num(c.axis.x) + ")*" + s + ")^2+(" + dy
        + "-(" + num(c.axis.y) + ")*" + s + ")^2+(" + dz + "-(" + num(c.axis.z) + ")*" + s + ")^2)";
    auto piece = [&](int i) {
        const QString at = "(" + s + "-(" + num(c.pieces[i].polynomialOrigin) + "))";
        return "((" + polyText(c.pieces[i].r2, at) + "-" + rho2 + ")/(" + num(c.R * c.R) + "))";
    };
    QString f = piece(0);
    for (int i = 1; i < c.pieces.size(); ++i)
        f = "((" + s + " > (" + num(c.pieces[i].sFrom) + ")) ? " + piece(i) + " : " + f + ")";
    if (c.flatLow)
        f = "minimum(" + f + ",2*(" + s + "-(" + num(c.pieces.first().sFrom) + "))/(" + num(c.R) + "))";
    if (c.flatHigh)
        f = "minimum(" + f + ",2*((" + num(c.pieces.last().sTo) + ")-" + s + ")/(" + num(c.R) + "))";
    return f + " = 0";
}
}

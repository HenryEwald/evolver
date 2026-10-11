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
QVector<double> dome(double R, double h, double join)
{
    // R^2 (1 - ((s - join)/h)^2) with join = sign*half
    return {R * R * (1 - join * join / (h * h)), R * R * 2 * join / (h * h), -R * R / (h * h)};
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
        c.pieces.append({-half - hl, -half, dome(R, hl, -half)});
    else
        c.flatLow = true;
    c.pieces.append({-half, half, {R * R}});
    if (hh > 0)
        c.pieces.append({half, half + hh, dome(R, hh, half)});
    else
        c.flatHigh = true;
    return c;
}
double containmentValue(const Containment &c, Vec3 x)
{
    const Vec3 y = x - c.c0;
    const double s = dot(y, c.axis);
    const double rho2 = dot(y, y) - s * s;
    double f = (polyValue(c.pieces[pieceAt(c, s)].r2, s) - rho2) / (c.R * c.R);
    if (c.flatLow)
        f = std::min(f, 2 * (s - c.pieces.first().sFrom) / c.R);
    if (c.flatHigh)
        f = std::min(f, 2 * (c.pieces.last().sTo - s) / c.R);
    return f;
}
QString containmentFormula(const Containment &c)
{
    const QString dx = "(x-(" + num(c.c0.x) + "))";
    const QString dy = "(y-(" + num(c.c0.y) + "))";
    const QString dz = "(z-(" + num(c.c0.z) + "))";
    const QString s = "(" + num(c.axis.x) + "*" + dx + "+" + num(c.axis.y) + "*" + dy + "+" + num(c.axis.z) + "*" + dz + ")";
    const QString rho2 = "(" + dx + "^2+" + dy + "^2+" + dz + "^2-" + s + "^2)";
    auto piece = [&](int i) {
        return "((" + polyText(c.pieces[i].r2, s) + "-" + rho2 + ")/(" + num(c.R * c.R) + "))";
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

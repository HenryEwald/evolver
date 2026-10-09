// gui/fluid/chebfit.h
#pragma once
#include <QString>
#include <QVector>
#include <functional>
#include <optional>

namespace Fluid {
// R6: a checked polynomial fit of a function on [a, b].
// u = (2 s - a - b) / (b - a); the value is c[0] + c[1] u + ... + c[n] u^n.
struct ChebFit {
    double a = 0;
    double b = 1;
    QVector<double> coeffs;
    double maxRelError = 0;   // max |p - f| / max |f| over the 64 check points
    double evaluate(double s) const;
    QString horner(const QString &variable = "u") const;   // "c0+u*(c1+u*(c2))", %.17g
    QString substitution(const QString &s = "s") const;    // "(2*s-a-b)/(b-a)" with %.17g
};
// 64 Gauss-Legendre nodes and weights on [-1, 1].
void gaussLegendre64(double *nodes, double *weights);
// Chebyshev interpolation at degree + 1 nodes, converted to monomials. The
// lowest degree (up to maxDegree <= 16) whose error at the 64 Gauss-Legendre
// points is <= tolerance (1e-10) is returned; none is returned when no degree
// meets it, when [a, b] is empty, or when f is not finite.
std::optional<ChebFit> chebyshevFit(const std::function<double(double)> &f, double a, double b, int maxDegree = 16, double tolerance = 1e-10);
}

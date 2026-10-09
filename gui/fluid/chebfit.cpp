// gui/fluid/chebfit.cpp
#include "chebfit.h"
#include <cmath>

namespace Fluid {
void gaussLegendre64(double *nodes, double *weights)
{
    const int n = 64;
    for (int i = 0; i < n / 2; ++i) {
        double x = std::cos(M_PI * (i + 0.75) / (n + 0.5));
        double dp = 1;
        for (int iteration = 0; iteration < 100; ++iteration) {
            double p0 = 1;
            double p1 = x;
            for (int k = 2; k <= n; ++k) {
                const double p2 = ((2 * k - 1) * x * p1 - (k - 1) * p0) / k;
                p0 = p1;
                p1 = p2;
            }
            dp = n * (x * p1 - p0) / (x * x - 1);
            const double step = p1 / dp;
            x -= step;
            if (std::fabs(step) < 1e-16)
                break;
        }
        nodes[i] = -x;
        nodes[n - 1 - i] = x;
        weights[i] = 2 / ((1 - x * x) * dp * dp);
        weights[n - 1 - i] = weights[i];
    }
}

double ChebFit::evaluate(double s) const
{
    const double u = (2 * s - a - b) / (b - a);
    double value = 0;
    for (int i = coeffs.size() - 1; i >= 0; --i)
        value = value * u + coeffs[i];
    return value;
}

QString ChebFit::horner(const QString &variable) const
{
    if (coeffs.isEmpty())
        return "0";
    QString text = QString::number(coeffs.last(), 'g', 17);
    for (int i = coeffs.size() - 2; i >= 0; --i)
        text = QString("%1+%2*(%3)").arg(QString::number(coeffs[i], 'g', 17), variable, text);
    return text;
}

QString ChebFit::substitution(const QString &s) const
{
    // u = (2 s - (a + b)) / (b - a), with the constant folded into one signed
    // number so no "--" or "+-" is ever written.
    const double shift = a + b;
    const QString sign = shift < 0 ? "+" : "-";
    return QString("(2*%1%2%3)/(%4)")
        .arg(s, sign, QString::number(std::fabs(shift), 'g', 17), QString::number(b - a, 'g', 17));
}

namespace {
// Monomial coefficients of sum c_k T_k(u), by the recurrence T_{k+1} = 2 u T_k - T_{k-1}.
QVector<double> chebyshevToMonomial(const QVector<double> &c)
{
    const int n = c.size();
    QVector<double> out(n, 0.0);
    QVector<double> previous(n, 0.0);
    QVector<double> current(n, 0.0);
    previous[0] = 1;
    for (int i = 0; i < n; ++i)
        out[i] += c[0] * previous[i];
    if (n == 1)
        return out;
    current[1] = 1;
    for (int i = 0; i < n; ++i)
        out[i] += c[1] * current[i];
    for (int k = 2; k < n; ++k) {
        QVector<double> next(n, 0.0);
        for (int i = 0; i + 1 < n; ++i)
            next[i + 1] += 2 * current[i];
        for (int i = 0; i < n; ++i)
            next[i] -= previous[i];
        for (int i = 0; i < n; ++i)
            out[i] += c[k] * next[i];
        previous = current;
        current = next;
    }
    return out;
}
}

std::optional<ChebFit> chebyshevFit(const std::function<double(double)> &f, double a, double b, int maxDegree, double tolerance)
{
    if (!(b > a) || !std::isfinite(a) || !std::isfinite(b))
        return std::nullopt;
    maxDegree = std::max(0, std::min(maxDegree, 16));
    double nodes[64];
    double weights[64];
    gaussLegendre64(nodes, weights);
    QVector<double> check(64);
    double scale = 0;
    for (int i = 0; i < 64; ++i) {
        const double s = 0.5 * (a + b) + 0.5 * (b - a) * nodes[i];
        check[i] = f(s);
        if (!std::isfinite(check[i]))
            return std::nullopt;
        scale = std::max(scale, std::fabs(check[i]));
    }
    if (scale == 0)
        scale = 1;
    for (int degree = 0; degree <= maxDegree; ++degree) {
        const int count = degree + 1;
        QVector<double> values(count);
        for (int j = 0; j < count; ++j) {
            const double theta = M_PI * (j + 0.5) / count;
            values[j] = f(0.5 * (a + b) + 0.5 * (b - a) * std::cos(theta));
            if (!std::isfinite(values[j]))
                return std::nullopt;
        }
        QVector<double> cheb(count);
        for (int k = 0; k < count; ++k) {
            double sum = 0;
            for (int j = 0; j < count; ++j)
                sum += values[j] * std::cos(M_PI * k * (j + 0.5) / count);
            cheb[k] = sum * (k == 0 ? 1.0 : 2.0) / count;
        }
        ChebFit fit;
        fit.a = a;
        fit.b = b;
        fit.coeffs = chebyshevToMonomial(cheb);
        double worst = 0;
        for (int i = 0; i < 64; ++i) {
            const double s = 0.5 * (a + b) + 0.5 * (b - a) * nodes[i];
            worst = std::max(worst, std::fabs(fit.evaluate(s) - check[i]) / scale);
        }
        fit.maxRelError = worst;
        if (worst <= tolerance)
            return fit;
    }
    return std::nullopt;
}
}

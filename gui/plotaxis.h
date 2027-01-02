#pragma once
// Axis values for the small energy plots: round steps and labels with just
// enough digits to tell two ticks apart (D-310).
#include <QString>
#include <QVector>
#include <cmath>

namespace PlotAxis {

// The round step (1, 2 or 5 times a power of ten) that cuts low..high into at
// most `most` parts. 0 when there is no range to cut.
inline double step(double low, double high, int most)
{
    const double range = high - low;
    if (!(range > 0) || !std::isfinite(range) || most < 1) return 0;
    const double raw = range / most, power = std::pow(10.0, std::floor(std::log10(raw)));
    for (double times : {1.0, 2.0, 5.0, 10.0})
        if (times * power >= raw * (1 - 1e-9)) return times * power;
    return 10 * power;
}

// The multiples of `by` inside low..high.
inline QVector<double> ticks(double low, double high, double by)
{
    QVector<double> at;
    if (!(by > 0)) return at;
    const double slack = by * 1e-6, first = std::ceil((low - slack) / by);
    for (int i = 0; i < 64; ++i) {
        const double value = (first + i) * by;
        if (value > high + slack) break;
        // Beside values far from zero the step can be lost to rounding.
        if (!at.isEmpty() && value <= at.last()) break;
        at.append(std::abs(value) < slack ? 0.0 : value);
    }
    return at;
}

inline QString label(double value, double by)
{
    if (!(by > 0)) return QString::number(value, 'g', 6);
    if (value == 0) return QStringLiteral("0");
    const double size = std::abs(value);
    const int decimals = qMax(0, -int(std::floor(std::log10(by) + 1e-9)));
    if (size < 1e6 && decimals <= 9 && (size >= 1e-3 || decimals <= 4)) return QString::number(value, 'f', decimals);
    const int digits = int(std::floor(std::log10(size))) + 1 - int(std::floor(std::log10(by) + 1e-9));
    return QString::number(value, 'g', qBound(2, digits, 15));
}

} // namespace PlotAxis

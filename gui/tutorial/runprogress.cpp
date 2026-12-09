// Run progress for the running pill (D-259); see runprogress.h.
#include "tutorial/runprogress.h"

#include <QtGlobal>
#include <cmath>

namespace Tutorial {

void RunProgress::reset()
{
    *this = RunProgress();
}

void RunProgress::sample(qint64 ms, quint64 frames, const QJsonObject &progress)
{
    if (progress.isEmpty() || frames == frames_) return;
    frames_ = frames;
    haveFrame_ = true;
    energy_ = progress.value("energy").toString();
    scale_ = progress.value("scale").toString();
    bool okEnergy = false;
    const double e = energy_.toDouble(&okEnergy);
    if (okEnergy && std::isfinite(e)) {
        energies_.append(e);
        while (energies_.size() > EnergySamples) energies_.removeFirst();
    }
    bool a = false, b = false, c = false, d = false, f = false;
    const long loop = progress.value("loop").toString().toLong(&a);
    const long done = progress.value("done").toString().toLong(&b);
    const long count = progress.value("count").toString().toLong(&c);
    const int depth = progress.value("depth").toString().toInt(&d);
    const double fraction = progress.value("fraction").toString().toDouble(&f);
    if (!(a && b && c && d && f) || count <= 0 || done < 0 || done > count || depth < 1
        || !std::isfinite(fraction) || fraction < 0 || fraction > 1) {
        known_ = false;
        window_.clear();
        return;
    }
    // A new outermost loop starts its own estimate.
    if (!known_ || loop != loop_ || fraction < fraction_) window_.clear();
    known_ = true;
    loop_ = loop; done_ = done; count_ = count; depth_ = depth; fraction_ = fraction;
    window_.append({ms, fraction});
    while (window_.size() > 2 && window_.last().ms - window_.at(1).ms >= WindowMs) window_.removeFirst();
}

std::optional<double> RunProgress::rate() const
{
    if (!known_ || window_.size() < 2) return std::nullopt;
    const auto &a = window_.first(), &b = window_.last();
    const qint64 span = b.ms - a.ms;
    if (span < MinSpanMs || b.fraction <= a.fraction) return std::nullopt;
    return (b.fraction - a.fraction) * double(count_) * 1000.0 / double(span);
}

std::optional<double> RunProgress::remainingSeconds() const
{
    const auto r = rate();
    if (!r || *r <= 0) return std::nullopt;
    return (1.0 - fraction_) * double(count_) / *r;
}

QString clockText(qint64 seconds)
{
    if (seconds < 0) seconds = 0;
    const qint64 h = seconds / 3600, m = (seconds / 60) % 60, s = seconds % 60;
    if (h > 0) return QString("%1:%2:%3").arg(h).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
    return QString("%1:%2").arg(m).arg(s, 2, 10, QChar('0'));
}

} // namespace Tutorial

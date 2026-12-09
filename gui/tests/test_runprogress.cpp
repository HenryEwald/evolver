// gui/tests/test_runprogress.cpp: the running pill's progress and estimate (D-259).
#include "unit.h"
#include "tutorial/runprogress.h"

#include <cmath>

namespace {
QJsonObject frame(long loop, long done, long count, const QString &fraction, const QString &energy = "4.5")
{
    return QJsonObject{{"energy", energy}, {"scale", "0.2"}, {"loop", QString::number(loop)},
                       {"done", QString::number(done)}, {"count", QString::number(count)},
                       {"depth", "1"}, {"fraction", fraction}};
}
} // namespace

UNIT_SUITE(runProgress)
{
    using namespace Tutorial;
    RunProgress p;
    u.check(!p.haveFrame() && !p.known() && !p.remainingSeconds(), "nothing before a frame");

    p.sample(0, 1, QJsonObject{{"energy", "5.25"}, {"scale", "0.1"}});
    u.check(p.haveFrame() && !p.known() && p.energy() == "5.25", "a frame outside a counted repeat has energy, no fraction");

    p.sample(100, 2, frame(1, 10, 100, "0.1"));
    u.check(p.known() && p.done() == 10 && p.count() == 100 && p.loop() == 1, "counted repeat is known");
    u.check(!p.rate(), "one point gives no rate");
    p.sample(600, 3, frame(1, 15, 100, "0.15"));
    u.check(!p.rate(), "no rate before the minimum span");
    p.sample(2100, 4, frame(1, 30, 100, "0.3"));
    u.check(p.rate() && std::abs(*p.rate() - 10.0) < 1e-9, "rate is passes per second over the window");
    u.check(p.remainingSeconds() && std::abs(*p.remainingSeconds() - 7.0) < 1e-9, "70 passes left at 10/s is 7 s");

    p.sample(2600, 4, frame(1, 99, 100, "0.99"));
    u.check(p.done() == 30, "the same frame counter adds nothing");

    p.sample(3000, 5, frame(2, 1, 320, "0.003125"));
    u.check(p.loop() == 2 && !p.rate(), "a new loop starts its own estimate");

    p.sample(3100, 6, frame(2, 400, 320, "1.25"));
    u.check(!p.known(), "an inconsistent frame is not shown as progress");

    u.check(p.energies().size() == 6, "energies keep one value per new frame that carried one");

    RunProgress w;
    for (int i = 0; i <= 30; ++i) w.sample(i * 1000, quint64(i + 1), frame(1, i, 100, QString::number(i / 100.0)));
    u.check(w.rate() && std::abs(*w.rate() - 1.0) < 1e-9, "the rate window slides");

    u.check(clockText(42) == "0:42" && clockText(725) == "12:05" && clockText(3729) == "1:02:09" && clockText(-3) == "0:00",
            "clock text");
}

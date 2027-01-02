// gui/tests/test_motion.cpp
// D-252 phase 1: the motion vocabulary (gui/motion.h).
#include "unit.h"
#include "motion.h"
#include <QObject>
#include <QVariantAnimation>
#include <cmath>

namespace {
struct ModeGuard {
    Motion::Mode was = Motion::mode();
    double scale = Motion::scale();
    ~ModeGuard() { Motion::setMode(was); Motion::setScale(scale); }
};
bool near(double a, double b) { return std::abs(a - b) < 1e-12; }
}

UNIT_SUITE(motionCurves)
{
    u.check(near(Motion::easeOutCubic(0), 0) && near(Motion::easeOutCubic(1), 1), "easeOutCubic ends at 0 and 1");
    u.check(near(Motion::easeOutCubic(0.5), 0.875), "easeOutCubic(0.5) is 0.875");
    u.check(near(Motion::easeInOutCubic(0), 0) && near(Motion::easeInOutCubic(1), 1), "easeInOutCubic ends at 0 and 1");
    u.check(near(Motion::easeInOutCubic(0.5), 0.5), "easeInOutCubic(0.5) is 0.5");
    u.check(near(Motion::easeInOutCubic(0.25), 0.0625), "easeInOutCubic(0.25) is 0.0625");
    u.check(near(Motion::easeOutCubic(-1), 0) && near(Motion::easeOutCubic(2), 1), "curves clamp outside [0,1]");
    for (double t : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        u.check(std::abs(Motion::out().valueForProgress(t) - Motion::easeOutCubic(t)) < 1e-9, "Qt OutCubic matches easeOutCubic");
        u.check(std::abs(Motion::inOut().valueForProgress(t) - Motion::easeInOutCubic(t)) < 1e-9, "Qt InOutCubic matches easeInOutCubic");
    }
}

UNIT_SUITE(motionDurations)
{
    using M = Motion::Mode;
    u.check(Motion::base(Motion::Fast) == 120 && Motion::base(Motion::Standard) == 200 &&
            Motion::base(Motion::Emphasis) == 280 && Motion::base(Motion::Camera) == 250 &&
            Motion::base(Motion::Flash) == 700 && Motion::base(Motion::Entrance) == 1000,
        "token table 120/200/280/250/700/1000");
    for (auto t : {Motion::Fast, Motion::Standard, Motion::Emphasis, Motion::Camera, Motion::Flash, Motion::Entrance}) {
        u.check(Motion::durationFor(M::Full, t, false, 1) == Motion::base(t), "Full fade is the token");
        u.check(Motion::durationFor(M::Full, t, true, 1) == Motion::base(t), "Full movement is the token");
        u.check(Motion::durationFor(M::Reduced, t, false, 1) == qMin(120, Motion::base(t)), "Reduced fade is at most Fast");
        u.check(Motion::durationFor(M::Reduced, t, true, 1) == 0, "Reduced movement is instant");
        u.check(Motion::durationFor(M::Off, t, false, 1) == 0 && Motion::durationFor(M::Off, t, true, 1) == 0, "Off is instant");
    }
    u.check(Motion::durationFor(M::Full, Motion::Standard, false, 4) == 800, "scale 4 is slow motion");
    u.check(Motion::durationFor(M::Off, Motion::Standard, false, 4) == 0, "scale never revives Off");
    u.check(Motion::parseScale("4") == 4 && Motion::parseScale("0.5") == 0.5, "scale parses");
    u.check(Motion::parseScale("x") == 1 && Motion::parseScale("-2") == 1 && Motion::parseScale("100") == 1, "bad scale falls back to 1");
    ModeGuard guard;
    Motion::setScale(1);
    Motion::setMode(M::Full);
    u.check(Motion::exitDuration(Motion::Standard) == 140, "exit is x0.7");
    u.check(Motion::slide() == 8 && Motion::loops(), "Full slides 8 px and loops");
    Motion::setMode(M::Reduced);
    u.check(Motion::slide() == 0 && !Motion::loops(), "Reduced has no travel and no loops");
}

UNIT_SUITE(motionModes)
{
    using M = Motion::Mode;
    u.check(Motion::fromClientAreaAnimation(true) == M::Full, "Windows animations on selects Full");
    u.check(Motion::fromClientAreaAnimation(false) == M::Reduced, "Windows animations off selects Reduced");
    u.check(Motion::resolve("system", M::Reduced) == M::Reduced && Motion::resolve("", M::Full) == M::Full, "system follows the platform");
    u.check(Motion::resolve("full", M::Reduced) == M::Full && Motion::resolve("Reduced", M::Full) == M::Reduced &&
            Motion::resolve("off", M::Full) == M::Off, "explicit choices override the platform");
    u.check(Motion::resolve("bogus", M::Off) == M::Off, "unknown values follow the platform");
    for (auto m : {M::Full, M::Reduced, M::Off})
        u.check(Motion::resolve(Motion::settingName(m), M::Full) == m, "setting names round-trip");
}

UNIT_SUITE(motionAnimate)
{
    ModeGuard guard;
    Motion::setScale(1);
    QObject target;
    double value = -1;
    bool done = false;
    // Off: the final value in the same turn, no animation object.
    auto a = Motion::animate(&target, "x", 0.0, 10.0, 0, Motion::out(), [&](const QVariant &v) { value = v.toDouble(); }, [&] { done = true; });
    u.check(!a && value == 10.0 && done, "zero duration applies the final value at once");
    // Running channel, retargeted mid-flight from its current value.
    value = -1;
    auto first = Motion::animate(&target, "x", 0.0, 100.0, 200, QEasingCurve(QEasingCurve::Linear), [&](const QVariant &v) { value = v.toDouble(); });
    u.check(first && Motion::running(&target, "x") == first, "one live animation on the channel");
    first->setCurrentTime(100);
    const double mid = first->currentValue().toDouble();
    u.check(near(mid, 50.0) && near(value, 50.0), "halfway is 50");
    auto second = Motion::animate(&target, "x", 0.0, 20.0, 200, QEasingCurve(QEasingCurve::Linear), [&](const QVariant &v) { value = v.toDouble(); });
    u.check(second && second != first, "a new animation replaces the old one");
    u.check(near(second->startValue().toDouble(), mid), "retarget starts from the current value, not from");
    u.check(near(value, mid), "no jump in the reported value at retarget");
    u.check(Motion::running(&target, "x") == second, "still one animation per channel");
    auto other = Motion::animate(&target, "y", 0.0, 1.0, 200, Motion::out(), {});
    u.check(other && Motion::running(&target, "y") == other && Motion::running(&target, "x") == second, "channels are independent");
    bool finished = false;
    auto third = Motion::animate(&target, "x", 0.0, 7.0, 200, Motion::out(), [&](const QVariant &v) { value = v.toDouble(); }, [&] { finished = true; });
    Q_UNUSED(third);
    Motion::finish(&target, "x");
    u.check(finished && near(value, 7.0) && !Motion::running(&target, "x"), "finish jumps to the end value");
    {
        QObject gone;
        Motion::animate(&gone, "x", 0.0, 1.0, 200, Motion::out(), {});
    }
    u.check(!Motion::running(nullptr, "x"), "a destroyed target leaves no live entry");
}

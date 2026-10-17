#include "unit.h"
#include "fluid/seedmap.h"
#include <cmath>
using namespace Fluid;
namespace {
VaneSet aligned(int count, double turnDegrees = 0)
{
    VaneSet set;
    set.count = count;
    const double a = turnDegrees * std::acos(-1.0) / 180;
    set.e1 = {std::cos(a), std::sin(a), 0};
    set.e2 = {-std::sin(a), std::cos(a), 0};
    return set;
}
QPointF at(const SeedMapLayout &l, double angle, double radius)
{
    return l.centre + QPointF(std::cos(angle), -std::sin(angle)) * radius;
}
}
UNIT_SUITE(fluidSeedMapGeometry)
{
    const double pi = std::acos(-1.0);
    for (const auto &size : {QSize(240, 240), QSize(280, 260), QSize(420, 420)}) {
        const auto l = seedMapLayout(size, 4);
        const double radius = std::min(size.width(), size.height() - 24) / 2.0 - 24;
        u.check(l.centre == QPointF(size.width() / 2.0, (size.height() - 24) / 2.0) && l.radius == radius && std::fabs(l.hole - 0.34 * radius) < 1e-12,
                QString("layout at %1x%2: radius %3").arg(size.width()).arg(size.height()).arg(l.radius));
        u.check(seedMapHit(l, l.centre) == -1 && seedMapHit(l, at(l, 0.3, 0.2 * l.radius)) == -1
                && seedMapHit(l, at(l, 0.3, l.radius + 3)) == -1 && seedMapHit(l, QPointF(1, 1)) == -1,
                "centre, hole, outer margin and corner miss");
    }
    const auto l4 = seedMapLayout({280, 260}, 4);
    // Copy 0 at 3 o'clock; sector k from copy k counter-clockwise (upward) to copy k+1.
    u.check(seedMapToggle(l4, 0).x() > l4.centre.x() && std::fabs(seedMapToggle(l4, 0).y() - l4.centre.y()) < 1e-9
            && seedMapToggle(l4, 1).y() < l4.centre.y(), "copy 0 at 3 o'clock, copy 1 a quarter turn upward");
    const double mid = 0.6 * l4.radius;
    u.check(seedMapHit(l4, at(l4, 1 * pi / 180, mid)) == 0 && seedMapHit(l4, at(l4, 89 * pi / 180, mid)) == 0
            && seedMapHit(l4, at(l4, 91 * pi / 180, mid)) == 1 && seedMapHit(l4, at(l4, 181 * pi / 180, mid)) == 2
            && seedMapHit(l4, at(l4, 359 * pi / 180, mid)) == 3, "four-copy angular boundaries");
    bool toggles = true;
    for (int k = 0; k < 4; ++k)
        toggles &= seedMapHit(l4, seedMapToggle(l4, k)) == 4 + k && seedMapHit(l4, seedMapToggle(l4, k) + QPointF(6, 6)) == 4 + k;
    u.check(toggles, "toggle hit disks win over the sectors they overlap");
    for (int n : {2, 3, 4, 8, 36}) {
        const auto l = seedMapLayout({420, 420}, n);
        bool sectors = true;
        for (int k = 0; k < n; ++k)
            sectors &= seedMapHit(l, at(l, 2 * pi * (k + 0.5) / n, 0.5 * (l.hole + l.radius))) == k;
        u.check(sectors, QString("n=%1 sector mid-angles").arg(n));
    }
    u.check(seedMapLabels(aligned(4)) == QStringList{"+x", "+y", "-x", "-y"}, "homework labels follow e1 toward e2");
    u.check(seedMapLabels(aligned(4, 30)) == QStringList{"Vane 1", "Vane 2", "Vane 3", "Vane 4"}, "rotated frame uses generic labels");
    u.check(seedMapLabels(aligned(3)).value(0) == "+x" && seedMapLabels(aligned(3)).value(1) == "Vane 2", "three copies: only aligned copies get axis labels");

    // Transitions.
    SeedMapModel m;
    m.count = 4;
    m.state = ringState(4);
    QString refusal;
    int callbacks = 0;
    auto run = [&](bool edited) { callbacks += edited; };
    run(m.activate(1, &refusal));
    u.check(callbacks == 1 && !m.state.keep[1] && !m.state.open[1] && !m.state.open[2] && m.state.open[0] && m.state.open[3],
            "removing sector 1 clears both adjacent openings, one edit");
    refusal.clear();
    run(m.activate(4 + 2, &refusal));
    u.check(callbacks == 1 && refusal == "Keep both adjacent sectors first" && !m.state.open[2], "window beside a dropped sector refuses unchanged");
    run(m.activate(4 + 0, &refusal));
    u.check(callbacks == 2 && !m.state.open[0], "window with both neighbours kept toggles open to capped");
    m.state = {{true, false, true, false}, {false, false, false, false}};
    u.check(!summarizeSeed(m.state, 4).valid && summarizeSeed(m.state, 4).why.contains("separate"), "disconnected candidate stays visible as invalid");
    run(m.activate(-1, &refusal));
    u.check(callbacks == 2, "a miss is a no-op");

    // Keyboard parity: arrows walk sectors then windows; Space/Enter equal a click.
    SeedMapModel keys, clicks;
    keys.count = clicks.count = 4;
    keys.state = clicks.state = ringState(4);
    int keyCallbacks = 0;
    keyCallbacks += keys.key(Qt::Key_Right, &refusal);
    u.check(keys.focus == 0 && keyCallbacks == 0, "first arrow focuses sector 0 without an edit");
    for (int i = 0; i < 5; ++i) keyCallbacks += keys.key(Qt::Key_Right, &refusal);
    u.check(keys.focus == 5, "arrows continue from sectors into windows");
    keyCallbacks += keys.key(Qt::Key_Space, &refusal);
    clicks.activate(5, &refusal);
    u.check(keyCallbacks == 1 && keys.state.open == clicks.state.open && keys.state.keep == clicks.state.keep, "Space equals a click on the same window");
    keys.key(Qt::Key_Left, &refusal);
    keys.key(Qt::Key_Left, &refusal);
    keyCallbacks += keys.key(Qt::Key_Return, &refusal);
    clicks.activate(3, &refusal);
    u.check(keyCallbacks == 2 && keys.state.keep == clicks.state.keep && keys.state.open == clicks.state.open, "Enter equals a click on sector 3");
    for (int i = 0; i < 4; ++i) keys.key(Qt::Key_Left, &refusal);
    u.check(keys.focus == 7, "Left wraps from sector 0 to the last window");
    const auto saved = keys.state;
    keyCallbacks += keys.key(Qt::Key_Escape, &refusal);
    u.check(keys.focus == -1 && keys.hover == -1 && keyCallbacks == 2 && keys.state.keep == saved.keep && keys.state.open == saved.open,
            "Escape clears focus and keeps the state, no edit");
    keyCallbacks += keys.key(Qt::Key_Space, &refusal);
    u.check(keyCallbacks == 2, "Space without focus does nothing");
}

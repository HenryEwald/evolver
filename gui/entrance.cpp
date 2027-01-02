#include "entrance.h"
#include "motion.h"

double Entrance::span(double p, double from, double to)
{
    return to <= from ? (p >= to ? 1 : 0) : qBound(0.0, (p - from) / (to - from), 1.0);
}

Entrance::Frame Entrance::at(double p, bool reduced)
{
    Frame f;
    if (p >= 1) return f;
    p = qMax(0.0, p);
    f.finished = false;
    if (reduced) {
        f.sweep = false;
        f.wire = 0;
        f.film = f.axes = f.names = f.notes = p;
        for (int i = 0; i < 3; ++i) f.faces[i] = f.buttons[i] = p;
        return f;
    }
    const auto out = [p](double a, double b) { return Motion::easeOutCubic(span(p, a, b)); };
    const auto inOut = [p](double a, double b) { return Motion::easeInOutCubic(span(p, a, b)); };
    f.wire = inOut(.06, .58);
    f.film = inOut(.26, .88);
    f.scale = .955 + .045 * out(0, .9);
    for (int i = 0; i < 3; ++i) {
        f.faces[i] = out(.26 + .07 * i, .64 + .07 * i);
        f.buttons[i] = out(.74 + .06 * i, .88 + .06 * i);
    }
    f.spin = out(.26, .82);
    f.axes = out(.62, .90);
    f.names = span(p, .62, .86);
    f.controls = out(.52, .92);
    f.notes = span(p, .62, .92);
    return f;
}

Entrance::Frame Entrance::design(double p)
{
    Frame f;
    if (p >= 1) return f;
    p = qMax(0.0, p);
    const auto slowing = [p](double a, double b) { const double left = 1 - span(p, a, b); return 1 - left * left; };
    f.finished = false;
    f.wire = slowing(0, .62);
    f.film = slowing(.14, .92);
    f.notes = span(p, .2, .6);
    return f;
}

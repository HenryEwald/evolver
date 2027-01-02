// D-313: the timing of a model's entrance (gui/entrance.h).
#include "unit.h"
#include "entrance.h"
#include "motion.h"
#include <cmath>

UNIT_SUITE(entranceClock)
{
    FrameClock c;
    u.check(!c.running() && c.progress() == 1, "an idle clock reads finished");
    c.start(100);
    u.check(c.running() && c.progress() == 0, "a started clock reads 0");
    c.advance(5000);
    u.check(c.progress() == 0, "the first frame shows the beginning, however late it is");
    c.advance(5900);
    u.check(std::abs(c.progress() - .34) < 1e-9, "one blocked frame is one short step");
    c.advance(5910);
    u.check(std::abs(c.progress() - .44) < 1e-9, "ordinary frames keep real time");
    c.advance(5800);
    u.check(std::abs(c.progress() - .44) < 1e-9, "time never runs back");
    c.hurry();
    c.advance(5810);
    u.check(std::abs(c.progress() - .84) < 1e-9 && c.running(), "input hurries the rest four times");
    u.check(!c.advance(5820) && c.progress() == 1, "the clock ends finished");
    c.start(0);
    u.check(!c.running() && c.progress() == 1, "no duration: finished at once");
}

UNIT_SUITE(entranceFrames)
{
    const auto fields = [](const Entrance::Frame &f) {
        return QList<double>{f.wire, f.film, f.faces[0], f.faces[1], f.faces[2], f.spin, f.axes, f.names,
                             f.buttons[0], f.buttons[1], f.buttons[2], f.controls, f.notes};
    };
    for (bool reduced : {false, true}) {
        const auto first = Entrance::at(0, reduced), last = Entrance::at(1, reduced);
        bool empty = true, full = last.scale == 1;
        for (double v : fields(first)) empty &= reduced && v == 1 ? true : v == 0;
        for (double v : fields(last)) full &= v == 1 || (reduced && v == 0);
        u.check(empty, reduced ? "Reduced begins empty" : "Full begins empty");
        u.check(full, reduced ? "Reduced ends on the ordinary picture" : "Full ends on the ordinary picture");
        auto before = fields(first);
        bool rising = true;
        for (int i = 1; i <= 200; ++i) {
            const auto now = fields(Entrance::at(i / 200., reduced));
            for (int k = 0; k < now.size(); ++k) rising &= now[k] >= before[k] - 1e-12 && now[k] <= 1;
            before = now;
        }
        u.check(rising, reduced ? "Reduced: nothing ever goes back" : "Full: nothing ever goes back");
    }
    bool ahead = true, still = true;
    for (int i = 0; i <= 100; ++i) {
        const auto f = Entrance::at(i / 100., false), r = Entrance::at(i / 100., true);
        ahead &= f.wire >= f.film - 1e-12;
        still &= r.scale == 1 && r.spin == 1 && (r.finished || !r.sweep);
    }
    bool grows = true, leads = true;
    for (int i = 1; i <= 100; ++i) {
        const auto f = Entrance::design(i / 100.), g = Entrance::design((i - 1) / 100.);
        grows &= f.wire >= g.wire && f.film >= g.film && f.notes >= g.notes;
        leads &= f.wire >= f.film && f.spin == 1 && f.controls == 1 && f.scale == 1;
    }
    u.check(grows && leads && Entrance::design(1).finished && Entrance::design(0).wire == 0, "a design is drawn in lines first, its cube and controls at rest");
    u.check(Entrance::design(.05).wire > .1, "a design starts with its first frame");
    u.check(ahead, "the outline leads the surface");
    u.check(still, "Reduced moves nothing");
    u.check(Motion::base(Motion::Entrance) == 1000 && Motion::durationFor(Motion::Mode::Reduced, Motion::Entrance, false, 1) <= 120 &&
            Motion::durationFor(Motion::Mode::Off, Motion::Entrance, true, 1) == 0, "an entrance lasts 1000 ms, 120 Reduced, 0 Off");
}

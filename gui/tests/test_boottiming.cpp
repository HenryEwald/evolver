#include "unit.h"
#include "boot/boottiming.h"

// D-309: the loading screen's clock and its droplets.
UNIT_SUITE(bootTiming)
{
    using namespace Boot;
    const Pose first = poseAt(0), turned = poseAt(FlipSeconds), twice = poseAt(2 * FlipSeconds);
    u.check(first.f0 == 1 && first.f1 == 0 && first.phi == 0, "starts full and upright");
    u.near(poseAt(2.15).f1, 1, 1e-9, "the lower half is full before the turn");
    u.near(turned.phi, Pi, 1e-9, "one turn in three seconds");
    u.check(turned.f0 == 0 && turned.f1 == 1, "the full half is on top after the turn");
    u.near(twice.phi, 2 * Pi, 1e-9, "a second turn closes the circle");
    u.check(twice.f0 == 1 && twice.f1 == 0, "and the picture repeats");

    // The droplets leave nothing behind, for any window shape.
    const auto covered = [](double melt, double across, double down) {
        double least = 1e9;
        for (int gy = 0; gy <= 40; ++gy) for (int gx = 0; gx <= 60; ++gx) {
            double sum = boostAt(melt);
            for (int i = 0; i < DropCount; ++i) {
                const Drop d = dropAt(i, melt);
                const double dx = (gx / 60.0 - d.x) * across, dy = (gy / 40.0 - d.y) * down;
                sum += d.radius * d.radius / (dx * dx + dy * dy + 1) * 0.6;
            }
            least = std::min(least, clamp((sum - 0.9) * 6));
        }
        return least;
    };
    u.check(covered(MeltDone, 320, 207) == 1 && covered(MeltDone, 700, 207) == 1 && covered(MeltDone, 320, 500) == 1,
            "the whole window shows when the picture ends");
    u.check(covered(0.3, 320, 207) == 0, "and not before the droplets have met");
    u.check(dropAt(0, 0).radius == 0 && boostAt(0) == 0, "no droplet at the start");

    const auto run = [](Timeline &line, double until, double dt, auto step, auto loaded, int outcome = EngineReady) {
        double largestBar = 0, largestTurn = 0, shortest = 1e9, since = line.seconds();
        bool back = false;
        while (line.seconds() < until && !line.finished()) {
            const Frame was = line.current();
            line.advance(dt, step(line.seconds()), loaded(line.seconds()), outcome);
            const Frame &f = line.current();
            back |= f.bar < was.bar - 1e-9 || f.pose.phi < was.pose.phi - 1e-9 || f.melt < was.melt;
            largestBar = std::max(largestBar, f.bar - was.bar);
            largestTurn = std::max(largestTurn, f.pose.phi - was.pose.phi);
            if (f.step != was.step) { shortest = std::min(shortest, line.seconds() - since); since = line.seconds(); }
        }
        return std::array<double, 4>{largestBar, largestTurn, back ? 1.0 : 0.0, shortest};
    };
    // A start that keeps up.
    const auto quickStep = [](double t) { return t < 0.3 ? 0 : t < 0.6 ? 1 : 2; };
    Timeline quick;
    auto most = run(quick, 60, 1 / 60.0, quickStep, [](double t) { return t > 0.9; });
    u.check(quick.finished() && quick.current().step == Ready, "a quick start ends on Engine ready");
    u.near(quick.seconds(), FlipSeconds + HoldSeconds + MeltSeconds * MeltDone, 0.08, "a quick start takes its shortest time");
    u.check(most[2] == 0 && most[0] < 0.03 && most[1] < 0.12, "bar and hourglass only advance, in small steps");
    u.check(most[3] > 0.9, "every caption can be read");
    u.near(quick.current().bar, 1, 1e-9, "the bar ends full");

    // A slow start.
    Timeline slow;
    most = run(slow, 10, 1 / 60.0, [](double) { return 1; }, [](double) { return false; });
    u.check(slow.current().bar < 0.86 && !slow.isLeaving() && slow.current().pose.phi > 2.9 * Pi, "a slow start keeps turning, its bar not full");
    u.check(slow.current().step == WorkerThreads, "captions never run ahead of the work");
    most = run(slow, 60, 1 / 60.0, [](double) { return 2; }, [](double) { return true; }, EngineFailed);
    u.check(slow.finished() && most[2] == 0 && most[0] < 0.03, "and finishes smoothly once loaded");
    u.check(caption(Ready, slow.current().outcome) == "The engine did not start", "a failed engine is not called ready");

    Timeline stalled;
    stalled.advance(5, 2, true);
    u.check(stalled.seconds() <= LongestFrame, "a stall does not make the motion jump");
    Timeline skipped;
    run(skipped, 0.5, 1 / 60.0, quickStep, [](double) { return false; });
    skipped.leave();
    run(skipped, 9, 1 / 60.0, quickStep, [](double) { return false; });
    u.near(skipped.seconds(), 0.5 + SkipSeconds * MeltDone, 0.06, "skip leaves at once");
}

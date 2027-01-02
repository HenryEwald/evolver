#pragma once
// D-313: how a model arrives in the Evolve view. Pure timing, no painting, so
// evolver-gui-unit tests it. The engine's snapshot is shown complete from the
// first frame; these numbers only say how much of the finished picture is
// uncovered yet.
#include <QtGlobal>

// Time that only passes while frames are drawn. A frame that took long (the
// first paint of a large model) advances the clock by one short step, so an
// animation never jumps over its own beginning.
class FrameClock {
public:
    static constexpr double LongestStep = 34;   // ms, two frames at 60 Hz
    static constexpr double HurryRate = 4;
    void start(double milliseconds) { length = milliseconds; passed = 0; rate = 1; last = -1; active = milliseconds > 0; }
    void stop() { active = false; }
    void hurry() { rate = HurryRate; }
    bool running() const { return active; }
    bool hurried() const { return rate > 1; }
    // Call once per painted frame with a monotonic time. True while running.
    bool advance(double now)
    {
        if (!active) return false;
        if (last >= 0) passed += qBound(0.0, now - last, LongestStep) * rate;
        last = now;
        if (passed >= length) active = false;
        return active;
    }
    double progress() const { return !active || length <= 0 ? 1 : qBound(0.0, passed / length, 1.0); }
private:
    double length = 0, passed = 0, rate = 1, last = -1;
    bool active = false;
};

namespace Entrance {
// What is uncovered at a moment: every field runs 0 (absent) to 1 (finished).
struct Frame {
    double wire = 1;        // the drawn outline's front, bottom to top
    double film = 1;        // the finished picture's front
    double scale = 1;       // the model settles to its size
    double faces[3] = {1, 1, 1};   // view cube faces by axis
    double spin = 1;        // the cube turns into the camera's orientation
    double axes = 1, names = 1;
    double buttons[3] = {1, 1, 1};
    double controls = 1;    // viewport control bar
    double notes = 1;       // legend, notice, labels
    bool sweep = true;      // false: one plain fade (Reduced)
    bool finished = true;
};
// progress in [0,1]; reduced fades everything together and moves nothing.
Frame at(double progress, bool reduced);
// D-316: a design drawn in on its page. The page has just arrived, so the front
// moves from the first frame; the cube and the controls are already there.
Frame design(double progress);
// 0 before from, 1 after to, linear between.
double span(double progress, double from, double to);
}

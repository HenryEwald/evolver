#pragma once
// The loading screen's clock (D-309): pure arithmetic, no window and no GL, so
// the unit tests and the verification route drive it with chosen times. The
// curves, lengths and captions are those of the boot-sequence mockup
// (planning/gui/validation/boot-screen/README.md).
#include <QString>
#include <algorithm>
#include <array>
#include <cmath>

namespace Boot {

constexpr double Pi = 3.14159265358979323846;
constexpr double FlipSeconds = 3.0;      // one drain and one turn of the hourglass
constexpr double HoldSeconds = 1.0;      // the last caption, before the window appears
constexpr double MeltSeconds = 2.8;      // droplets of the main window grow and coalesce
constexpr double SkipSeconds = 0.9;      // the same when the user skips
constexpr double MeltDone = 0.87;        // from here the droplets cover everything
constexpr double CaptionSeconds = 1.0;   // the shortest time a caption stays
constexpr double LongestFrame = 0.05;    // a stall continues the motion; it never jumps
constexpr double CanvasWidth = 1280, CanvasHeight = 826;   // the mockup's window

inline double clamp(double x) { return std::clamp(x, 0.0, 1.0); }
inline double ease(double x) { x = clamp(x); return x * x * (3 - 2 * x); }
inline double mix(double a, double b, double t) { return a + (b - a) * t; }

enum Step { StartingEngine, WorkerThreads, LoadingWorkspace, Ready, StepCount };
enum Outcome { EngineReady, EngineFailed, EngineSlow, OutcomeCount };
inline QString caption(int step, int outcome = EngineReady)
{
    switch (step) {
    case StartingEngine: return QStringLiteral("Starting the engine");
    case WorkerThreads: return QStringLiteral("Creating worker threads");
    case LoadingWorkspace: return QStringLiteral("Loading your workspace");
    default: return outcome == EngineFailed ? QStringLiteral("The engine did not start")
                  : outcome == EngineSlow ? QStringLiteral("The engine is still loading") : QStringLiteral("Engine ready");
    }
}

// The hourglass at `t` seconds. f0 and f1 are how full the upper and lower
// halves of the model are; the model itself turns by phi.
struct Pose { double theta = 0, phi = 0, f0 = 1, f1 = 0; };
inline Pose poseAt(double t)
{
    const int turn = int(std::floor(t / FlipSeconds));
    const double part = t / FlipSeconds - turn, drain = ease(part / 0.7);
    Pose pose;
    pose.theta = t * 0.9;
    pose.phi = Pi * (turn + ease((part - 0.72) / 0.28));
    pose.f0 = turn % 2 ? drain : 1 - drain;
    pose.f1 = turn % 2 ? 1 - drain : drain;
    return pose;
}

// The droplets through which the main window appears, `melt` from 0 to 1. Each
// has a place as a share of the window and a radius on a canvas 320 wide. All
// places are covered once their sum and `boost` pass the threshold.
constexpr int DropCount = 14;
struct Drop { double x, y, radius; };
inline Drop dropAt(int i, double melt)
{
    const auto hash = [](int n) { const double x = std::sin(n * 91.7) * 43758.5; return x - std::floor(x); };
    return {(i ? 20 + (i % 5) * 70 + hash(i + 20) * 40 : 160) / 320, (i ? 25 + (i / 5) * 75 + hash(i + 40) * 30 : 83) / 207,
            ease((melt - hash(i) * 0.3) / 0.7) * 62};
}
inline double boostAt(double melt) { return ease((melt - 0.7) / 0.3) * 2; }

// One frame, everything the painter needs.
struct Frame {
    Pose pose;
    int step = StartingEngine;
    double captionMix = 1;               // each caption fades in
    double bar = 0;
    double melt = 0;                     // above 0 the main window shows through
    int outcome = EngineReady;           // what the last caption may claim
};

// Follows the real start-up. Loading ends with a completed turn of the
// hourglass, at the earliest the first one; a slow start keeps it turning.
class Timeline {
public:
    void advance(double seconds, int reachedStep, bool loaded, int outcome = EngineReady)
    {
        now += std::clamp(seconds, 0.0, LongestFrame);
        frame.outcome = outcome;
        if (loaded && end < 0) {
            loadedAt = now;
            end = FlipSeconds * std::ceil((now + FillSeconds) / FlipSeconds);
        }
        const bool ready = end >= 0 && now >= end;
        const int allowed = ready ? int(Ready) : std::min(reachedStep, int(LoadingWorkspace));
        if (frame.step < allowed && (ready || now - shown >= CaptionSeconds)) {
            frame.step = ready ? int(Ready) : frame.step + 1;
            shown = now;
        }
        frame.captionMix = clamp((now - shown) / 0.3);
        // The bar follows the mockup's curve and keeps its last part for the
        // moment when loading has really ended.
        frame.bar = ease(now / FlipSeconds) * (end < 0 ? Waiting : mix(Waiting, 1, ease((now - loadedAt) / FillSeconds)));
        frame.pose = poseAt(now);
        if (leaving < 0 && ready && now >= end + HoldSeconds) leaving = now;
        if (leaving >= 0) frame.melt = clamp((now - leaving) / length);
    }
    // Skip: the main window appears at once and quickly.
    void leave() { if (leaving < 0) { leaving = now; length = SkipSeconds; } }
    bool isLeaving() const { return leaving >= 0; }
    bool finished() const { return frame.melt >= MeltDone; }
    const Frame &current() const { return frame; }
    double seconds() const { return now; }

private:
    static constexpr double Waiting = 0.85, FillSeconds = 0.5;
    Frame frame;
    double now = 0, end = -1, loadedAt = 0, leaving = -1, length = MeltSeconds, shown = 0;
};

} // namespace Boot

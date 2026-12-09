#pragma once
// Run progress for the running pill (D-259). The engine's provisional live
// frames carry an optional `progress` object while an execution runs: the
// energy and scale iterate() last stored and, inside a counted repeat such as
// "g 500", the outermost loop's ordinal, passes done and count, the nest depth
// and the completed fraction of the whole nest. This class only keeps those
// published strings and times them on the GUI clock to estimate the time
// left; it never derives a number the engine did not send (D-003).
#include <QJsonObject>
#include <QList>
#include <QString>
#include <optional>

namespace Tutorial {

class RunProgress
{
public:
    // The rate comes from the newest samples within this window.
    static constexpr qint64 WindowMs = 10000;
    // An estimate needs at least this much time between its samples.
    static constexpr qint64 MinSpanMs = 1000;
    static constexpr int EnergySamples = 60;

    void reset();
    // Called on the GUI clock; `frames` is the engine's live-progress frame
    // counter, so a repeated call with the same frame adds nothing.
    void sample(qint64 ms, quint64 frames, const QJsonObject &progress);

    bool haveFrame() const { return haveFrame_; }
    bool known() const { return known_; }          // a counted repeat is running
    double fraction() const { return fraction_; }  // 0..1 of that repeat nest
    long loop() const { return loop_; }            // 1 for the execution's first counted repeat
    long done() const { return done_; }
    long count() const { return count_; }
    int depth() const { return depth_; }
    QString energy() const { return energy_; }     // the engine's decimal string
    QString scale() const { return scale_; }
    const QList<double> &energies() const { return energies_; }

    // Outer passes per second over the window, once it spans MinSpanMs.
    std::optional<double> rate() const;
    // Seconds left in the current repeat nest at that rate.
    std::optional<double> remainingSeconds() const;

private:
    struct Point { qint64 ms; double fraction; };
    QList<Point> window_;
    QList<double> energies_;
    quint64 frames_ = 0;
    bool haveFrame_ = false, known_ = false;
    double fraction_ = 0;
    long loop_ = 0, done_ = 0, count_ = 0;
    int depth_ = 0;
    QString energy_, scale_;
};

// "0:42", "12:05", "1:02:09".
QString clockText(qint64 seconds);

} // namespace Tutorial

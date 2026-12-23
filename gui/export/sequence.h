#pragma once
// SE-FIT E3 (D-EXP-7): saved-sequence discovery, ordering, gap detection and
// playback, as pure logic. A sequence is a folder of saved meshes (.fe and
// .dmp), one equilibrium per file; the frame index is an equilibrium index,
// never a physical time. Reading a frame (a disposable engine) and drawing it
// are done by the panel; nothing here touches the live engine or document.
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Sequence {

enum class Filter { FeAndDmp, Fe, Dmp };
enum class Order { Key, Name, Modified };   // Key: the last number in the file name
enum class State { Unread, Reading, Ready, Missing, Malformed };

const char *filterLabel(Filter);
const char *orderLabel(Order);
const char *stateLabel(State);

struct Entry {                 // one file as found on disk
    QString name;              // file name, no directory
    QDateTime modified;
    qint64 size = 0;
};

struct Frame {
    QString name;              // file name; for a Missing frame, the expected name
    bool hasKey = false;
    double key = 0;
    QString keyText;           // the digits as written in the name
    QDateTime modified;
    qint64 size = 0;
    State state = State::Unread;
    QString problem;           // why a frame is Missing or Malformed
};

struct Listing {
    QVector<Frame> frames;
    double step = 0;           // inferred key step (Order::Key), 0 when none
    int missing = 0;           // placeholder frames inserted for gaps
    QString note;              // why no gap was inferred, or the inferred rule
};

bool matches(const QString &name, Filter);
// The last run of digits (with an optional sign and decimal part) in the base
// name, e.g. "a15.dmp" -> 15, "state-3-12.dmp" -> 12, "tilt-7.5.fe" -> 7.5.
bool nameKey(const QString &name, double *key, QString *text = nullptr);
// Natural (numeric-aware) file-name comparison, case-insensitive.
bool naturalLess(const QString &a, const QString &b);

// Filters and orders the entries. With Order::Key and at least three keyed
// frames on a regular grid (every difference a whole multiple of the smallest
// one), each skipped key becomes a Missing frame named after its neighbours'
// pattern. At most maxGapFrames placeholders are inserted; beyond that no gap
// is inferred and the note says so. Unkeyed files follow the keyed ones in
// natural name order.
Listing list(const QVector<Entry> &entries, Filter, Order, int maxGapFrames = 256);
QVector<Entry> scan(const QString &directory);   // regular files only, not recursive

// Playback over a listing. Frames are stepped by index; Play advances one
// frame per tick and pauses on reaching a frame that is not Ready (the gap is
// selected so it is visible) or the last frame. There is no clock: a tick is
// one equilibrium, whatever the timer interval.
struct Playback {
    int current = -1;
    bool playing = false;
    QString paused;            // why playback last stopped, empty while playing

    void reset(int frameCount);              // select frame 0 (or none), stopped
    bool step(const QVector<Frame> &, int delta);   // move by delta, clamp; false at an end
    void play(const QVector<Frame> &);
    void pause(const QString &reason = QString());
    bool tick(const QVector<Frame> &);       // one Play step; false when playback paused
    QString position(int frameCount) const;  // "Frame 2 of 4"
};

} // namespace Sequence

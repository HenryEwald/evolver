// SE-FIT E3 (D-EXP-7): saved-sequence ordering, gap placeholders, filters and
// playback pauses, on synthetic directory listings.
#include "unit.h"
#include "export/sequence.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTimeZone>
using namespace Sequence;
namespace {
QVector<Entry> entries(const QStringList &names)
{
    QVector<Entry> out;
    const QDateTime t0 = QDateTime::fromSecsSinceEpoch(1700000000, QTimeZone::UTC);
    int i = 0;
    for (const QString &n : names) out.append({n, t0.addSecs(60 * (names.size() - i++)), 100});
    return out;
}
QStringList names(const Listing &l)
{
    QStringList out;
    for (const Frame &f : l.frames) out << f.name;
    return out;
}
void markReady(QVector<Frame> &frames, const QString &malformed = QString())
{
    for (Frame &f : frames) {
        if (f.state == State::Missing) continue;
        f.state = f.name == malformed ? State::Malformed : State::Ready;
    }
}
} // namespace

UNIT_SUITE(sequenceCore)
{
    double k = 0; QString t;
    u.check(nameKey("a15.dmp", &k, &t) && k == 15 && t == "15", "nameKey a15.dmp = 15");
    u.check(nameKey("state-3-12.dmp", &k) && k == 12, "nameKey state-3-12.dmp = 12 (hyphen separates)");
    u.check(nameKey("tilt-7.5.fe", &k, &t) && k == 7.5 && t == "7.5", "nameKey tilt-7.5.fe = 7.5");
    u.check(nameKey("tilt_-7.5.fe", &k) && k == -7.5, "nameKey tilt_-7.5.fe = -7.5");
    u.check(nameKey("frame_007.fe", &k, &t) && k == 7 && t == "007", "nameKey keeps the written digits");
    u.check(!nameKey("cube.fe", &k), "nameKey: no number");
    u.check(naturalLess("f2.fe", "f10.fe") && !naturalLess("f10.fe", "f2.fe"), "naturalLess f2 < f10");
    u.check(naturalLess("A1.fe", "b1.fe") && naturalLess("f2.fe", "f02.fe"), "naturalLess case-insensitive, fewer zeros first");
    u.check(matches("x.FE", Filter::FeAndDmp) && matches("x.dmp", Filter::Dmp) && !matches("x.dmp", Filter::Fe)
                && !matches("x.fe.bak", Filter::FeAndDmp) && !matches("x.txt", Filter::FeAndDmp),
            "filters by extension, case-insensitive");

    // Known ordered set: frames 1, 2, 4, 5 on disk (3 missing), listed out of
    // order, plus an unkeyed file and a non-sequence file.
    const QVector<Entry> set = entries({"tilt_04.dmp", "tilt_01.dmp", "notes.txt", "tilt_05.dmp", "tilt_02.dmp", "base.fe"});
    Listing l = list(set, Filter::FeAndDmp, Order::Key);
    u.check(names(l) == QStringList({"tilt_01.dmp", "tilt_02.dmp", "tilt_03.dmp", "tilt_04.dmp", "tilt_05.dmp", "base.fe"}),
            "key order with a placeholder named from the neighbours and the unkeyed tail: " + names(l).join(' '));
    u.check(l.missing == 1 && l.step == 1 && l.frames[2].state == State::Missing && l.frames[2].keyText == "03"
                && l.frames[2].problem.contains("tilt_02.dmp") && l.note.contains("1 missing frame"),
            "one missing frame, step 1, problem names the neighbours: " + l.note);
    u.check(!l.frames.last().hasKey && l.frames.last().state == State::Unread, "unkeyed file is unread, no key");

    u.check(names(list(set, Filter::Fe, Order::Key)) == QStringList({"base.fe"}), "FE filter");
    Listing dmp = list(set, Filter::Dmp, Order::Key);
    u.check(dmp.frames.size() == 5 && dmp.missing == 1, "DMP filter keeps the gap");
    Listing byName = list(set, Filter::FeAndDmp, Order::Name);
    u.check(names(byName) == QStringList({"base.fe", "tilt_01.dmp", "tilt_02.dmp", "tilt_04.dmp", "tilt_05.dmp"})
                && byName.missing == 0 && !byName.note.isEmpty(),
            "name order: natural, no placeholders: " + names(byName).join(' '));
    Listing byTime = list(set, Filter::FeAndDmp, Order::Modified);
    u.check(byTime.frames.first().name == "base.fe" && byTime.frames.last().name == "tilt_04.dmp",
            "modified order: oldest first: " + names(byTime).join(' '));

    // Decimal keys and a negative range keep their written form.
    Listing dec = list(entries({"tilt-0.5.fe", "tilt-1.0.fe", "tilt-2.0.fe"}), Filter::Fe, Order::Key);
    u.check(names(dec) == QStringList({"tilt-0.5.fe", "tilt-1.0.fe", "tilt-1.5.fe", "tilt-2.0.fe"}) && dec.step == 0.5,
            "decimal step 0.5: " + names(dec).join(' '));
    Listing neg = list(entries({"a_-2.fe", "a_0.fe", "a_1.fe"}), Filter::Fe, Order::Key);
    u.check(names(neg) == QStringList({"a_-2.fe", "a_-1.fe", "a_0.fe", "a_1.fe"}), "negative keys: " + names(neg).join(' '));

    // No gap inference: irregular spacing, duplicates, too few, too many.
    Listing irregular = list(entries({"s1.fe", "s3.fe", "s4.5.fe"}), Filter::Fe, Order::Key);
    u.check(irregular.missing == 0 && irregular.step == 0 && irregular.note.contains("not evenly spaced"), "irregular: " + irregular.note);
    Listing dup = list(entries({"a1.fe", "b1.fe", "c3.fe"}), Filter::Fe, Order::Key);
    u.check(dup.missing == 0 && dup.note.contains("share"), "duplicate keys: " + dup.note);
    Listing few = list(entries({"a1.fe", "a5.fe"}), Filter::Fe, Order::Key);
    u.check(few.missing == 0 && few.frames.size() == 2 && few.note.contains("Fewer"), "two files: " + few.note);
    Listing many = list(entries({"a1.fe", "a2.fe", "a300.fe"}), Filter::Fe, Order::Key);
    u.check(many.missing == 0 && many.frames.size() == 3 && many.note.contains("297") && many.note.contains("256"),
            "297 gaps exceed 256: " + many.note);
    Listing bounded = list(entries({"a1.fe", "a2.fe", "a300.fe"}), Filter::Fe, Order::Key, 300);
    u.check(bounded.missing == 297 && bounded.frames.size() == 300, "a raised limit inserts them");

    // Playback: play pauses at the missing frame with it selected, and at a
    // malformed frame; stepping enters the gap; the end stops playback.
    markReady(l.frames, "tilt_04.dmp");
    Playback p;
    p.reset(l.frames.size());
    u.check(p.current == 0 && !p.playing && p.position(l.frames.size()) == "Frame 1 of 6", "reset selects frame 1");
    p.play(l.frames);
    const bool t1 = p.tick(l.frames);
    const bool t2 = p.tick(l.frames);
    u.check(t1 && !t2 && p.current == 2 && !p.playing && p.paused.contains("missing") && p.paused.contains("tilt_03.dmp"),
            "play pauses at the gap with it selected: " + p.paused);
    p.play(l.frames);
    u.check(!p.tick(l.frames) && p.current == 3 && p.paused.contains("malformed"), "resume pauses at the malformed frame: " + p.paused);
    p.play(l.frames);
    u.check(p.tick(l.frames) && p.current == 4, "resume moves on to a ready frame");
    u.check(!p.tick(l.frames) && p.current == 5 && p.paused.contains("End"), "reaching the last frame stops playback");
    u.check(!p.step(l.frames, 1) && p.current == 5, "step past the end clamps and reports no move");
    p.reset(l.frames.size());
    u.check(p.step(l.frames, 1) && p.step(l.frames, 1) && p.current == 2 && l.frames[p.current].state == State::Missing,
            "stepping enters the gap");
    u.check(p.step(l.frames, -5) && p.current == 0, "step back clamps at frame 1");
    p.current = 5;
    p.play(l.frames);
    u.check(p.current == 0 && p.playing, "play at the end replays from frame 1");
    p.step(l.frames, 1);
    u.check(!p.playing && p.paused.contains("step"), "a step pauses playback");

    // A frame still being read holds playback on the current frame.
    QVector<Frame> lazy = l.frames;
    lazy[1].state = State::Reading;
    p.reset(lazy.size());
    p.play(lazy);
    u.check(p.tick(lazy) && p.current == 0 && p.playing, "an unread next frame holds playback");
    p.reset(0);
    u.check(p.current == -1 && p.position(0) == "No frames" && !p.step({}, 1), "empty sequence");
    p.play({});
    u.check(!p.playing && !p.paused.isEmpty(), "play with no frames stays paused");

    // scan(): regular files only, not recursive.
    QTemporaryDir dir;
    QDir(dir.path()).mkdir("sub.fe");
    for (const QString n : {"a1.fe", "a2.dmp"}) {
        QFile f(dir.filePath(n));
        f.open(QIODevice::WriteOnly);
        f.write("x");
    }
    QFile nested(dir.filePath("sub.fe/a3.fe"));
    nested.open(QIODevice::WriteOnly);
    const QVector<Entry> found = scan(dir.path());
    u.check(found.size() == 2 && found[0].name == "a1.fe" && found[0].size == 1 && found[0].modified.isValid(),
            QString("scan: 2 regular files, not the folder or its contents (%1)").arg(found.size()));
}

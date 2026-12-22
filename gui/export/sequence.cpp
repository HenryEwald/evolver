// SE-FIT E3 (D-EXP-7): saved-sequence discovery, ordering, gap detection and
// playback. Pure logic: no engine, no document, no widgets.
#include "export/sequence.h"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace Sequence {

const char *filterLabel(Filter f)
{
    switch (f) {
    case Filter::Fe: return "FE only";
    case Filter::Dmp: return "DMP only";
    case Filter::FeAndDmp: break;
    }
    return "FE and DMP";
}

const char *orderLabel(Order o)
{
    switch (o) {
    case Order::Name: return "File name";
    case Order::Modified: return "Modified time";
    case Order::Key: break;
    }
    return "Number in name";
}

const char *stateLabel(State s)
{
    switch (s) {
    case State::Reading: return "Reading";
    case State::Ready: return "Ready";
    case State::Missing: return "Missing";
    case State::Malformed: return "Malformed";
    case State::Unread: break;
    }
    return "Unread";
}

bool matches(const QString &name, Filter f)
{
    const QString ext = QFileInfo(name).suffix().toLower();
    const bool fe = ext == QLatin1String("fe"), dmp = ext == QLatin1String("dmp");
    switch (f) {
    case Filter::Fe: return fe;
    case Filter::Dmp: return dmp;
    case Filter::FeAndDmp: break;
    }
    return fe || dmp;
}

namespace {

// Position of the name key inside the file name: [start, start + length)
// covers the optional sign and the digits. The base name is the name without
// its last suffix, so "tilt-7.5.fe" keys on "tilt-7.5".
struct KeySpan { int start = -1, length = 0; double key = 0; QString text; };

KeySpan keySpan(const QString &name)
{
    KeySpan span;
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    const QString base = dot > 0 ? name.left(dot) : name;
    static const QRegularExpression number(QStringLiteral("\\d+(?:\\.\\d+)?"));
    auto it = number.globalMatch(base);
    QRegularExpressionMatch last;
    while (it.hasNext()) last = it.next();
    if (!last.hasMatch()) return span;
    int start = int(last.capturedStart());
    // A sign belongs to the number only when it does not join two words or
    // numbers: "state-3-12" keys on 12 and "tilt-7.5" on 7.5, while
    // "tilt_-7.5" and "-3" key on -7.5 and -3.
    if (start > 0 && (base[start - 1] == QLatin1Char('-') || base[start - 1] == QLatin1Char('+'))
        && (start == 1 || !base[start - 2].isLetterOrNumber()))
        --start;
    span.start = start;
    span.length = int(last.capturedEnd()) - start;
    span.text = base.mid(start, span.length);
    bool ok = false;
    span.key = span.text.toDouble(&ok);
    if (!ok) return KeySpan();
    return span;
}

int decimals(const QString &text)
{
    const int dot = text.indexOf(QLatin1Char('.'));
    return dot < 0 ? 0 : int(text.size()) - dot - 1;
}

// Width of the zero-padded integer part, or 0 when the text is not padded.
int padWidth(const QString &text)
{
    QString digits = text;
    if (digits.startsWith(QLatin1Char('-')) || digits.startsWith(QLatin1Char('+'))) digits.remove(0, 1);
    const int dot = digits.indexOf(QLatin1Char('.'));
    const QString whole = dot < 0 ? digits : digits.left(dot);
    return whole.size() > 1 && whole.startsWith(QLatin1Char('0')) ? int(whole.size()) : 0;
}

QString keyText(double key, int places, int width)
{
    QString s = QString::number(std::fabs(key), 'f', places);
    if (width > 0) {
        const int dot = s.indexOf(QLatin1Char('.'));
        const int whole = dot < 0 ? int(s.size()) : dot;
        if (whole < width) s.prepend(QString(width - whole, QLatin1Char('0')));
    }
    return key < 0 ? QLatin1Char('-') + s : s;
}

bool byKey(const Frame &a, const Frame &b)
{
    if (a.key != b.key) return a.key < b.key;
    return naturalLess(a.name, b.name);
}

} // namespace

bool nameKey(const QString &name, double *key, QString *text)
{
    const KeySpan span = keySpan(name);
    if (span.start < 0) return false;
    if (key) *key = span.key;
    if (text) *text = span.text;
    return true;
}

// Digit runs compare by value, other runs case-insensitively; ties fall back
// to fewer leading zeros, then a case-sensitive comparison, so the order is
// total and does not depend on the locale.
bool naturalLess(const QString &a, const QString &b)
{
    int i = 0, j = 0, zeros = 0;
    while (i < a.size() && j < b.size()) {
        if (a[i].isDigit() && b[j].isDigit()) {
            int ie = i, je = j;
            while (ie < a.size() && a[ie].isDigit()) ++ie;
            while (je < b.size() && b[je].isDigit()) ++je;
            int is = i, js = j;
            while (is < ie - 1 && a[is] == QLatin1Char('0')) ++is;
            while (js < je - 1 && b[js] == QLatin1Char('0')) ++js;
            const int la = ie - is, lb = je - js;
            if (la != lb) return la < lb;
            for (int k = 0; k < la; ++k)
                if (a[is + k] != b[js + k]) return a[is + k] < b[js + k];
            if (!zeros) zeros = (is - i) - (js - j);
            i = ie; j = je;
            continue;
        }
        const QChar ca = a[i].toCaseFolded(), cb = b[j].toCaseFolded();
        if (ca != cb) return ca < cb;
        ++i; ++j;
    }
    if ((i < a.size()) != (j < b.size())) return j < b.size();
    if (zeros) return zeros < 0;
    return a < b;
}

Listing list(const QVector<Entry> &entries, Filter filter, Order order, int maxGapFrames)
{
    Listing out;
    QVector<Frame> keyed, unkeyed;
    for (const Entry &e : entries) {
        if (!matches(e.name, filter)) continue;
        Frame f;
        f.name = e.name;
        f.modified = e.modified;
        f.size = e.size;
        f.hasKey = nameKey(e.name, &f.key, &f.keyText);
        (f.hasKey ? keyed : unkeyed).append(f);
    }
    auto natural = [](const Frame &a, const Frame &b) { return naturalLess(a.name, b.name); };
    if (order != Order::Key) {
        out.frames = keyed + unkeyed;
        if (order == Order::Name) {
            std::sort(out.frames.begin(), out.frames.end(), natural);
        } else {
            std::sort(out.frames.begin(), out.frames.end(), [](const Frame &a, const Frame &b) {
                if (a.modified != b.modified) return a.modified < b.modified;
                return naturalLess(a.name, b.name);
            });
        }
        out.note = QStringLiteral("Gaps are detected only when frames are ordered by the number in the name.");
        return out;
    }
    std::sort(keyed.begin(), keyed.end(), byKey);
    std::sort(unkeyed.begin(), unkeyed.end(), natural);

    // Gap inference on a regular key grid.
    QVector<Frame> frames = keyed;
    bool duplicate = false;
    double step = 0;
    for (int i = 1; i < keyed.size(); ++i) {
        const double d = keyed[i].key - keyed[i - 1].key;
        if (d <= 0) duplicate = true;
        else if (step == 0 || d < step) step = d;
    }
    if (keyed.size() < 3) {
        out.note = QStringLiteral("Fewer than three numbered files; gaps are not inferred.");
    } else if (duplicate) {
        out.note = QStringLiteral("Two files share a number; gaps are not inferred.");
    } else {
        bool regular = true;
        qint64 gaps = 0;
        for (int i = 1; i < keyed.size() && regular; ++i) {
            const double ratio = (keyed[i].key - keyed[i - 1].key) / step;
            const double whole = std::round(ratio);
            if (std::fabs(ratio - whole) > 1e-6 * std::max(1.0, whole)) regular = false;
            else gaps += qint64(whole) - 1;
        }
        if (!regular) {
            out.note = QStringLiteral("The numbers are not evenly spaced; gaps are not inferred.");
        } else if (gaps > maxGapFrames) {
            out.note = QStringLiteral("%1 skipped numbers exceed the limit of %2; gaps are not inferred.")
                           .arg(gaps).arg(maxGapFrames);
        } else {
            out.step = step;
            frames.clear();
            for (int i = 0; i < keyed.size(); ++i) {
                if (i > 0) {
                    const Frame &lo = keyed[i - 1], &hi = keyed[i];
                    const int n = int(std::round((hi.key - lo.key) / step)) - 1;
                    const KeySpan span = keySpan(lo.name);
                    const int places = std::max(decimals(lo.keyText), decimals(hi.keyText));
                    const int width = std::max(padWidth(lo.keyText), padWidth(hi.keyText));
                    for (int k = 1; k <= n; ++k) {
                        Frame m;
                        m.hasKey = true;
                        m.key = lo.key + k * step;
                        m.keyText = keyText(m.key, places, width);
                        m.name = lo.name.left(span.start) + m.keyText + lo.name.mid(span.start + span.length);
                        m.state = State::Missing;
                        m.problem = QStringLiteral("No file for number %1 between %2 and %3.")
                                        .arg(m.keyText, lo.name, hi.name);
                        frames.append(m);
                        ++out.missing;
                    }
                }
                frames.append(keyed[i]);
            }
            const QString stepText = QString::number(step, 'g', 12);
            out.note = out.missing
                ? QStringLiteral("Numbers step by %1; %2 missing %3.").arg(stepText).arg(out.missing)
                      .arg(out.missing == 1 ? QStringLiteral("frame") : QStringLiteral("frames"))
                : QStringLiteral("Numbers step by %1; no missing frames.").arg(stepText);
        }
    }
    out.frames = frames + unkeyed;
    return out;
}

QVector<Entry> scan(const QString &directory)
{
    QVector<Entry> out;
    const QFileInfoList infos = QDir(directory).entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &fi : infos) {
        if (!fi.isFile()) continue;
        out.append({fi.fileName(), fi.lastModified(), fi.size()});
    }
    return out;
}

void Playback::reset(int frameCount)
{
    current = frameCount > 0 ? 0 : -1;
    playing = false;
    paused.clear();
}

bool Playback::step(const QVector<Frame> &frames, int delta)
{
    if (playing) pause(QStringLiteral("Paused by a step."));
    if (frames.isEmpty()) { current = -1; return false; }
    const int target = std::clamp(current + delta, 0, int(frames.size()) - 1);
    const bool moved = target != current;
    current = target;
    return moved;
}

void Playback::play(const QVector<Frame> &frames)
{
    if (frames.isEmpty()) { pause(QStringLiteral("No frames.")); return; }
    if (current < 0 || current >= frames.size() - 1) current = 0;   // replay from the start
    playing = true;
    paused.clear();
}

void Playback::pause(const QString &reason)
{
    playing = false;
    paused = reason.isEmpty() ? QStringLiteral("Paused.") : reason;
}

// A frame still Unread or Reading holds playback on the current frame (the
// panel is reading it); Missing and Malformed frames stop it with the gap
// selected.
bool Playback::tick(const QVector<Frame> &frames)
{
    if (!playing) return false;
    if (current < 0 || current >= frames.size() - 1) {
        pause(QStringLiteral("End of sequence."));
        return false;
    }
    const Frame &next = frames[current + 1];
    if (next.state == State::Unread || next.state == State::Reading) return true;
    ++current;
    if (next.state != State::Ready) {
        pause(QStringLiteral("Paused at frame %1 (%2): %3")
                  .arg(current + 1).arg(QString::fromLatin1(stateLabel(next.state)).toLower(), next.name));
        return false;
    }
    if (current == frames.size() - 1) {
        pause(QStringLiteral("End of sequence."));
        return false;
    }
    return true;
}

QString Playback::position(int frameCount) const
{
    if (frameCount <= 0 || current < 0) return QStringLiteral("No frames");
    return QStringLiteral("Frame %1 of %2").arg(current + 1).arg(frameCount);
}

} // namespace Sequence

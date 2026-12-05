// Guided tutorials: session controller (see session.h).
#include "tutorial/session.h"

#include <QJsonArray>
#include <QMap>

namespace Tutorial {

namespace {
bool compatibleProblem5Progress(const Lesson &lesson, const QString &savedVersion)
{
    if (lesson.path != ":/tutorials/p5-elliptic/lesson.json") return false;
    // The engine now grades three existing slots. Step IDs, the fixture and
    // the saved byte ranges are identical. Match the LF and CRLF resource hashes.
    const bool previous = savedVersion == "ade553838d557f43178fccc019d57c6a6824569b7d0f7536f6dd1995498f427f"
                          || savedVersion == "34390655760d71b813f69cdafcdab5d00e47d8c288c1752e35115e06e8691549";
    return previous && (lesson.contentVersion == "3f49e9589e9eab859b552f10208acacd25d9e85c7c423e99af0035229e2480cb"
                        || lesson.contentVersion == "1c52c05fd33d03f080a105b6d2979e86678672fbf66aac88071be6c214501f81");
}
} // namespace

Session::Session(Lesson lesson) : lesson_(std::move(lesson)) {}

const Step *Session::currentStep() const
{
    return current_ >= 0 && current_ < lesson_.steps.size() ? &lesson_.steps[current_] : nullptr;
}

const Step *Session::viewedStep() const
{
    return viewed_ >= 0 && viewed_ < lesson_.steps.size() ? &lesson_.steps[viewed_] : nullptr;
}

void Session::enter(int index)
{
    current_ = viewed_ = index;
    hintsShown_ = 0;
    stop_ = 0;
    solutionShown_ = false;
    manualShown_ = false;
    ++token_;
}

void Session::start(int index)
{
    if (lesson_.steps.isEmpty()) return;
    if (index < 0 || index >= lesson_.steps.size()) index = 0;
    state_ = State::Active;
    enter(index);
}

bool Session::continueStep()
{
    const auto *s = currentStep();
    if (state_ != State::Active || reviewing() || !s || s->complete != "continue") return false;
    return event("continue", token_);
}

bool Session::event(const QString &name, quint64 token)
{
    const auto *s = currentStep();
    if (state_ != State::Active || !s || s->complete != name) return false;
    if (token != 0 && token != token_) return false;
    if (name == "tour.finished" && stop_ + 1 < s->stops.size()) return false;   // only from the last stop
    done_ << current_;
    if (current_ + 1 >= lesson_.steps.size()) {
        state_ = State::Finished;
        viewed_ = current_;
        ++token_;
        return true;
    }
    enter(current_ + 1);
    return true;
}

bool Session::review(int index)
{
    if (state_ != State::Active && state_ != State::Finished) return false;
    if (index < 0 || index > current_) return false;
    viewed_ = index;
    return true;
}

void Session::returnToCurrent()
{
    viewed_ = current_;
}

bool Session::pause()
{
    if (state_ != State::Active) return false;
    state_ = State::Paused;
    viewed_ = current_;
    ++token_;   // listeners started before the pause are void
    return true;
}

bool Session::resume()
{
    if (state_ != State::Paused) return false;
    state_ = State::Active;
    ++token_;
    return true;
}

void Session::exit()
{
    state_ = State::Exited;
    ++token_;
}

bool Session::nextHint()
{
    const auto *s = currentStep();
    if (state_ != State::Active || !s || hintsShown_ >= s->hints.size()) return false;
    ++hintsShown_;
    help_[current_].hints = qMax(help_[current_].hints, hintsShown_);
    return true;
}

bool Session::revealSolution()
{
    const auto *s = currentStep();
    if (state_ != State::Active || !s || s->solution.isEmpty() || solutionShown_) return false;
    solutionShown_ = true;
    help_[current_].solution = true;
    return true;
}

bool Session::openManual()
{
    const auto *s = currentStep();
    if (state_ != State::Active || !s || s->manual.isEmpty()) return false;
    manualShown_ = true;
    help_[current_].manual = true;
    return true;
}

void Session::noteRetry()
{
    if (state_ == State::Active && currentStep()) ++help_[current_].retries;
}

bool Session::nextStop()
{
    const auto *s = currentStep();
    if (state_ != State::Active || reviewing() || !s || stop_ + 1 >= s->stops.size()) return false;
    ++stop_;
    return true;
}

bool Session::previousStop()
{
    const auto *s = currentStep();
    if (state_ != State::Active || reviewing() || !s || stop_ <= 0) return false;
    --stop_;
    return true;
}

void Session::noteAttempt()
{
    if (state_ == State::Active && currentStep()) ++help_[current_].attempts;
}

void Session::noteShown()
{
    if (state_ == State::Active && currentStep()) help_[current_].shown = true;
}

Assistance Session::assistance(int index) const
{
    const bool answer = index >= 0 && index < lesson_.steps.size() && lesson_.steps[index].answerStep();
    return classify(help_.value(index), answer);
}

QJsonObject Session::progress() const
{
    QJsonArray done, assistedList;
    QJsonObject help;
    for (int i = 0; i < lesson_.steps.size(); ++i) {
        if (done_.contains(i)) done << lesson_.steps[i].instanceId;
        if (assisted(i)) assistedList << lesson_.steps[i].instanceId;
        // Milestone 5: the detail behind "assisted" (older records have only the list).
        const StepHelp h = help_.value(i);
        if (h.hints || h.manual || h.solution || h.retries || h.legacy || h.attempts || h.shown) {
            QJsonObject detail{{"hints", h.hints}, {"manual", h.manual}, {"solution", h.solution},
                               {"retries", h.retries}, {"legacy", h.legacy}};
            if (h.attempts) detail.insert("attempts", h.attempts);   // format version 2; absent in older records
            if (h.shown) detail.insert("shown", true);
            help.insert(lesson_.steps[i].instanceId, detail);
        }
    }
    const auto *s = currentStep();
    return {{"lesson", lesson_.id},
            {"content_version", lesson_.contentVersion},
            {"step", s ? s->instanceId : QString()},
            {"finished", state_ == State::Finished},
            {"completed", done},
            {"assisted", assistedList},
            {"help", help}};
}

int Session::resumeIndex(const Lesson &lesson, const QJsonObject &p)
{
    if (p.value("lesson").toString() != lesson.id || lesson.id.isEmpty()) return -1;
    const QString version = p.value("content_version").toString();
    if (version != lesson.contentVersion && !compatibleProblem5Progress(lesson, version)) return -1;
    if (p.value("finished").toBool()) return -1;
    return lesson.indexOf(p.value("step").toString());
}

void Session::restore(const QJsonObject &p)
{
    const int index = resumeIndex(lesson_, p);
    if (index < 0) return;
    done_.clear();
    help_.clear();
    for (const auto v : p.value("completed").toArray()) {
        const int i = lesson_.indexOf(v.toString());
        if (i >= 0 && i < index) done_ << i;
    }
    const auto help = p.value("help").toObject();
    for (auto it = help.begin(); it != help.end(); ++it) {
        const int i = lesson_.indexOf(it.key());
        if (i < 0 || i > index) continue;
        const auto h = it.value().toObject();
        help_[i] = StepHelp{h.value("hints").toInt(), h.value("manual").toBool(), h.value("solution").toBool(),
                            h.value("retries").toInt(), h.value("legacy").toBool(), h.value("attempts").toInt(0),
                            h.value("shown").toBool(false)};
    }
    // A record from before milestone 5 says only that a step was assisted.
    for (const auto v : p.value("assisted").toArray()) {
        const int i = lesson_.indexOf(v.toString());
        if (i >= 0 && i <= index && !help_.contains(i)) help_[i].legacy = true;
    }
    start(index);
}

QStringList recapLines(const Session &session)
{
    QStringList lines;
    const auto &steps = session.lesson().steps;
    int independent = 0;
    QMap<int, int> helped;   // Assistance -> count
    for (int i = 0; i < steps.size(); ++i) {
        if (!session.completed(i)) {
            lines << QString("· %1 — not done").arg(steps[i].title);
            continue;
        }
        const Assistance a = session.assistance(i);
        const StepHelp h = session.help(i);
        QString line = QString("✓ %1 — %2").arg(steps[i].title, assistanceText(a));
        if (h.retries > 0) line += h.retries == 1 ? QString(", after one retry") : QString(", after %1 retries").arg(h.retries);
        if (steps[i].quiz.present() && h.attempts > 1) line += QString(", %1 tries").arg(h.attempts);
        lines << line;
        if (a == Assistance::Independent) ++independent;
        else ++helped[int(a)];
    }
    QStringList summary{QString("%1 of %2 steps done independently").arg(independent).arg(steps.size())};
    for (auto it = helped.begin(); it != helped.end(); ++it)
        summary << QString("%1 %2").arg(it.value()).arg(assistanceText(Assistance(it.key())));
    lines << summary.join("; ") + ".";
    return lines;
}

namespace {
QString counted(int n, const QString &one, const QString &many)
{
    static const QStringList words = {"no", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine"};
    return (n < words.size() ? words[n] : QString::number(n)) + " " + (n == 1 ? one : many);
}
} // namespace

QString workspaceRecap(const Session &session)
{
    const auto &steps = session.lesson().steps;
    QStringList order;
    for (const auto &s : steps)
        if (!s.workspace.isEmpty() && !order.contains(s.workspace)) order << s.workspace;
    QStringList parts;
    for (const auto &w : order) {
        int total = 0, done = 0, hints = 0, manual = 0, answers = 0, retries = 0;
        for (int i = 0; i < steps.size(); ++i) {
            if (steps[i].workspace != w) continue;
            ++total;
            if (!session.completed(i)) continue;
            ++done;
            const auto a = session.assistance(i);
            hints += a == Assistance::Hint;
            manual += a == Assistance::Manual;
            answers += a == Assistance::Solution || a == Assistance::Revealed || a == Assistance::Help;
            retries += session.help(i).retries;
        }
        QStringList help;
        if (hints) help << counted(hints, "hint", "hints");
        if (manual) help << counted(manual, "manual page", "manual pages");
        if (answers) help << counted(answers, "answer shown", "answers shown");
        if (retries) help << counted(retries, "retry", "retries");
        parts << QString("%1 %2/%3%4").arg(w).arg(done).arg(total).arg(help.isEmpty() ? QString(" on your own") : ", " + help.join(", "));
    }
    return parts.join(QString::fromUtf8(" \u00B7 "));
}

} // namespace Tutorial

// Guided tutorials: session controller (see session.h).
#include "tutorial/session.h"

#include <QJsonArray>
#include <QMap>

namespace Tutorial {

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
    declined_ = false;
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

int Session::skippable(const std::function<bool(const QString &)> &knows) const
{
    const auto *s = currentStep();
    if (state_ != State::Active || reviewing() || declined_ || !s) return 0;
    auto covers = [this](int index, const QString &id) {
        if (index < 0 || index >= lesson_.steps.size()) return false;
        for (const auto &scope : lesson_.steps[index].skips)
            if (scope.id == id) return true;
        return false;
    };
    for (const auto &scope : s->skips) {
        // Only on the way in: the group itself may teach the skill.
        if (scope.skills.isEmpty() || covers(current_ - 1, scope.id)) continue;
        bool known = true;
        for (const auto &skill : scope.skills) known = known && knows(skill);
        if (!known) continue;
        int count = 1;
        while (covers(current_ + count, scope.id)) ++count;
        return count;
    }
    return 0;
}

bool Session::skip(int count)
{
    if (state_ != State::Active || reviewing() || count < 1 || current_ + count > lesson_.steps.size()) return false;
    for (int i = 0; i < count; ++i) skipped_ << current_ + i;
    const int next = current_ + count;
    if (next < lesson_.steps.size()) {
        enter(next);
        return true;
    }
    enter(int(lesson_.steps.size()) - 1);
    state_ = State::Finished;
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
    QJsonArray done, assistedList, skippedList;
    QJsonObject help;
    for (int i = 0; i < lesson_.steps.size(); ++i) {
        if (done_.contains(i)) done << lesson_.steps[i].instanceId;
        if (skipped(i)) skippedList << lesson_.steps[i].instanceId;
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
    QJsonObject record{{"lesson", lesson_.id},
            {"content_version", lesson_.contentVersion},
            {"step", s ? s->instanceId : QString()},
            {"finished", state_ == State::Finished},
            {"completed", done},
            {"assisted", assistedList},
            {"help", help}};
    if (!skippedList.isEmpty()) record.insert("skipped", skippedList);   // absent in older records
    return record;
}

int Session::resumeIndex(const Lesson &lesson, const QJsonObject &p)
{
    QStringList steps;
    for (const auto &s : lesson.steps) steps << s.instanceId;
    return resumeIndex(lesson.id, lesson.contentVersion, steps, p);
}

int Session::resumeIndex(const QString &lessonId, const QString &contentVersion, const QStringList &stepIds,
                         const QJsonObject &p)
{
    if (p.value("lesson").toString() != lessonId || lessonId.isEmpty()) return -1;
    if (p.value("content_version").toString() != contentVersion) return -1;
    if (p.value("finished").toBool()) return -1;
    return int(stepIds.indexOf(p.value("step").toString()));
}

void Session::restore(const QJsonObject &p)
{
    const int index = resumeIndex(lesson_, p);
    if (index < 0) return;
    done_.clear();
    help_.clear();
    skipped_.clear();
    for (const auto v : p.value("skipped").toArray()) {
        const int i = lesson_.indexOf(v.toString());
        if (i >= 0 && i < index) skipped_ << i;
    }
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
        if (session.skipped(i)) {
            lines << QString("– %1 — skipped, known").arg(steps[i].title);
            continue;
        }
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
    if (session.skippedCount()) summary << QString("%1 skipped, known").arg(session.skippedCount());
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
        int total = 0, done = 0, skipped = 0, hints = 0, manual = 0, answers = 0, retries = 0;
        for (int i = 0; i < steps.size(); ++i) {
            if (steps[i].workspace != w) continue;
            ++total;
            skipped += session.skipped(i);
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
        if (skipped) help << counted(skipped, "skipped", "skipped");
        parts << QString("%1 %2/%3%4").arg(w).arg(done).arg(total).arg(help.isEmpty() ? QString(" on your own") : ", " + help.join(", "));
    }
    return parts.join(QString::fromUtf8(" \u00B7 "));
}

} // namespace Tutorial

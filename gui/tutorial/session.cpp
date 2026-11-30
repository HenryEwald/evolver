// Guided tutorials: session controller (see session.h).
#include "tutorial/session.h"

#include <QJsonArray>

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
    solutionShown_ = false;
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
    assisted_ << current_;
    return true;
}

bool Session::revealSolution()
{
    const auto *s = currentStep();
    if (state_ != State::Active || !s || s->solution.isEmpty() || solutionShown_) return false;
    solutionShown_ = true;
    assisted_ << current_;
    return true;
}

QJsonObject Session::progress() const
{
    QJsonArray done, assisted;
    for (int i = 0; i < lesson_.steps.size(); ++i) {
        if (done_.contains(i)) done << lesson_.steps[i].instanceId;
        if (assisted_.contains(i)) assisted << lesson_.steps[i].instanceId;
    }
    const auto *s = currentStep();
    return {{"lesson", lesson_.id},
            {"content_version", lesson_.contentVersion},
            {"step", s ? s->instanceId : QString()},
            {"finished", state_ == State::Finished},
            {"completed", done},
            {"assisted", assisted}};
}

int Session::resumeIndex(const Lesson &lesson, const QJsonObject &p)
{
    if (p.value("lesson").toString() != lesson.id || lesson.id.isEmpty()) return -1;
    if (p.value("content_version").toString() != lesson.contentVersion) return -1;
    if (p.value("finished").toBool()) return -1;
    return lesson.indexOf(p.value("step").toString());
}

void Session::restore(const QJsonObject &p)
{
    const int index = resumeIndex(lesson_, p);
    if (index < 0) return;
    done_.clear();
    assisted_.clear();
    for (const auto v : p.value("completed").toArray()) {
        const int i = lesson_.indexOf(v.toString());
        if (i >= 0 && i < index) done_ << i;
    }
    for (const auto v : p.value("assisted").toArray()) {
        const int i = lesson_.indexOf(v.toString());
        if (i >= 0 && i <= index) assisted_ << i;
    }
    start(index);
}

} // namespace Tutorial

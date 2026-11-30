#pragma once
// Guided tutorials: the session controller (tutorial-system-plan.md,
// "Session controller"). Pure state: which step is current, which step the
// learner is reviewing, how many hints are shown, and the progress record a
// restart resumes from. The native player feeds it outcome events and redraws
// from it; it never talks to the engine.
//
// Every change of the current step increments `token()`. An observer records
// the token when it starts listening (a command sent, an action connected);
// a late reply carrying an older token cannot complete a different step.
#include "tutorial/lesson.h"
#include <QJsonObject>
#include <QSet>

namespace Tutorial {

class Session
{
public:
    enum class State { Intro, Active, Paused, Finished, Exited };

    explicit Session(Lesson lesson = Lesson{});

    const Lesson &lesson() const { return lesson_; }
    State state() const { return state_; }
    int current() const { return current_; }       // the step that accepts events
    int viewed() const { return viewed_; }         // the step the dock shows
    bool reviewing() const { return state_ == State::Active && viewed_ != current_; }
    const Step *currentStep() const;
    const Step *viewedStep() const;
    quint64 token() const { return token_; }
    int hintsShown() const { return hintsShown_; }
    bool solutionShown() const { return solutionShown_; }
    bool completed(int index) const { return done_.contains(index); }
    bool assisted(int index) const { return assisted_.contains(index); }
    int completedCount() const { return done_.size(); }

    void start(int index = 0);
    // A reading step's Continue. Refused for an action step and while reviewing.
    bool continueStep();
    // An outcome event. Advances only if the session is active, the event is
    // the current step's completion, and `token` (when given) is current.
    bool event(const QString &name, quint64 token = 0);
    // Review: shows an earlier step without changing what accepts events.
    bool review(int index);
    void returnToCurrent();
    bool pause();
    bool resume();
    void exit();
    // Progressive help: one more hint, then the solution. Either marks the
    // step assisted for the recap.
    bool nextHint();
    bool revealSolution();

    // The progress record: lesson id, content version, current step instance
    // and completed instances. `resumeIndex` returns -1 when the record does
    // not match this lesson's content.
    QJsonObject progress() const;
    static int resumeIndex(const Lesson &, const QJsonObject &progress);
    void restore(const QJsonObject &progress);

private:
    void enter(int index);
    Lesson lesson_;
    State state_ = State::Intro;
    int current_ = -1, viewed_ = -1;
    quint64 token_ = 1;
    int hintsShown_ = 0;
    bool solutionShown_ = false;
    QSet<int> done_, assisted_;
};

} // namespace Tutorial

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
#include <QHash>
#include <QSet>
#include <functional>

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
    bool assisted(int index) const { return assistance(index) != Assistance::Independent; }
    // Milestone 5: what help each step used, for the recap.
    StepHelp help(int index) const { return help_.value(index); }
    Assistance assistance(int index) const;
    int completedCount() const { return done_.size(); }
    // D-297 Task 23: steps passed because the learner already knew them. They
    // are not completed.
    bool skipped(int index) const { return skipped_.contains(index); }
    int skippedCount() const { return skipped_.size(); }
    int passedCount() const { return done_.size() + skipped_.size(); }

    void start(int index = 0);
    // A reading step's Continue. Refused for an action step and while reviewing.
    bool continueStep();
    // An outcome event. Advances only if the session is active, the event is
    // the current step's completion, and `token` (when given) is current.
    bool event(const QString &name, quint64 token = 0);
    // How many steps a Skip on the current step would pass, 0 for no offer: a
    // whole group on its first step, else the step alone. `knows` answers for a
    // skill. No offer while reviewing or after declineSkip() on this step.
    int skippable(const std::function<bool(const QString &skill)> &knows) const;
    bool skip(int count);
    void declineSkip() { declined_ = true; }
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
    // Milestone 5: the manual stage between the hints and the solution, and
    // a failed attempt (a wrong prediction) the learner retries.
    bool openManual();
    bool manualShown() const { return manualShown_; }
    void noteRetry();
    // Format version 2 (D-251): the current tour stop (0 for any other step)
    // and quiz attempts. A tour completes with "tour.finished" only on its
    // last stop; an attempt is counted for the recap, not as help.
    int stop() const { return stop_; }
    bool nextStop();
    bool previousStop();
    void noteAttempt();
    void noteShown();   // Show me: counted as help in the recap

    // The progress record: lesson id, content version, current step instance
    // and completed instances. `resumeIndex` returns -1 when the record does
    // not match this lesson's content.
    QJsonObject progress() const;
    static int resumeIndex(const Lesson &, const QJsonObject &progress);
    // The same rule for a caller that kept only these parts of the lesson.
    static int resumeIndex(const QString &lessonId, const QString &contentVersion, const QStringList &stepIds,
                           const QJsonObject &progress);
    void restore(const QJsonObject &progress);

private:
    void enter(int index);
    Lesson lesson_;
    State state_ = State::Intro;
    int current_ = -1, viewed_ = -1;
    quint64 token_ = 1;
    int hintsShown_ = 0, stop_ = 0;
    bool solutionShown_ = false, manualShown_ = false, declined_ = false;
    QSet<int> done_, skipped_;
    QHash<int, StepHelp> help_;
};

// Milestone 5: the closing recap, one line per step ("✓ Title — independently",
// "· Title — not done"), then a summary of how many steps were done
// independently and with each kind of help. A skipped step reads "– Title —
// skipped, known".
QStringList recapLines(const Session &);
// Format version 2: one line by workspace, in the order the lesson visits
// them: "Design 4/4 on your own · Editor 3/3, one hint · Evolve 3/3, one
// retry". Empty when the lesson's steps name no workspace.
QString workspaceRecap(const Session &);

} // namespace Tutorial

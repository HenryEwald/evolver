#pragma once
// Guided tutorials: the native player (tutorial-system-plan.md, milestone 2).
//
// The player owns the Tutorial dock and a transparent overlay over the main
// window. It resolves catalog targets to the production widgets by object
// name, outlines the step's primary target, attaches its annotation tags and
// completes steps from outcome events the shell reports. It sends nothing to
// the engine itself: Start opens a practice model through the host's own open
// route (an explicit learner operation), and every step is completed by the
// learner using the ordinary controls (D-031 single dispatcher).
#include "tutorial/session.h"
#include "tutorial/exercise.h"
#include "tutorial/practice.h"
#include "tutorial/coachplace.h"
#include "tutorial/runprogress.h"
#include <QElapsedTimer>
#include <QJsonObject>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <functional>
#include <memory>
#include <optional>

class QAbstractButton;
class QComboBox;
class QAction;
class QDockWidget;
class QLabel;
class QListWidget;
class QMainWindow;
class QPushButton;
class QCheckBox;
class QTimer;
class QVariantAnimation;
class QRadioButton;
class QWidget;
namespace Ide { class FeEditor; }
namespace Authoring { class DisposableValidation; }
namespace Help { struct Entry; }
namespace Learn { struct Entry; }

namespace Tutorial {

class Coach;
class Card;
class LessonMap;
class Pill;
class ExerciseView;
class TargetWatch;

// For verification routes: pins tutorials/presentation for the route's
// lifetime and restores the learner's own choice when the route ends.
struct PresentationScope {
    explicit PresentationScope(const QString &mode);
    ~PresentationScope();
    QString was;
    bool had = false;
};

// D-297 Task 21: a fresh practice copy, or the model the user has open. Own
// saves a checkpoint first and can put the model back from it afterwards.
enum class RunOn { Practice, Own };

// D-297 Task 22: where the user's Design history stood when a tutorial began
// on their open design. The shell makes it and answers for it.
struct DesignMark {
    quint64 document = 0;   // a new design, or another one opened, gets another number
    int index = 0;          // designUndo.index()
    QByteArray bytes;       // the document as it was, to prove that the position still holds it
};
struct DesignBack {
    bool changed = false;   // the design differs from the mark
    QString why;            // why it cannot be undone; empty when it can
};

class Player : public QObject
{
public:
    struct Host {
        QMainWindow *window = nullptr;
        std::function<QString()> workspace;                  // "Evolve", "Editor", "Design"
        std::function<bool(const QString &)> selectWorkspace;
        std::function<bool()> modelPresent;
        std::function<QString()> loadedModel;                 // absolute path or empty
        std::function<bool(const QString &path)> openModel;   // the shell's own open route
        // Milestone 3: Editor practice documents and the disposable engine
        // that checks them (the Editor's own preview route, never the session).
        std::function<Ide::FeEditor *(const QString &path, QString *why)> openDocument;   // opens or shows it
        std::function<bool(const QString &path)> documentOpen;
        std::function<QString()> engineExecutable;
        // Milestone 4: the practice design and its features. openDesign is
        // the shell's own Open design route (with its unsaved-changes prompt);
        // designPath is the open Design document; featureRect asks the Design
        // view where it draws a visible point of the named feature (window
        // coordinates, null when the feature is absent, hidden or occluded).
        std::function<bool(const QString &path)> openDesign;
        std::function<QString()> designPath;
        std::function<QRect(const QString &feature)> featureRect;
        std::function<bool(const QString &object)> showControl;   // builds and shows a panel made on first use
        std::function<void(QDockWidget *)> revealDock;      // shows (and renders) a closed panel
        // Milestone 5. publishedState is the engine's last state snapshot
        // (protocol v1 values) and stateRevision its revision, read and never
        // requested; problems lists a document's Problems messages in row
        // order and showProblem selects one and goes to it; manualUrl maps a
        // "page.htm#anchor" to the local manual (empty when not installed).
        std::function<QJsonObject()> publishedState;
        std::function<quint64()> stateRevision;
        std::function<QStringList(const QString &path)> problems;
        std::function<bool(const QString &path, int row)> showProblem;
        std::function<QString(const QString &page)> manualUrl;
        // Overlay coach (D-251): the workspace bar's lesson chip.
        std::function<void(const QString &title, int done, int total, bool visible)> lessonChip;
        // Format version 2: the Editor showing a document, if it is open
        // (nothing is opened), and the hotspot region a click at a window
        // position hits on a target ("contact-line", "free-surface", "wall",
        // "none"), answered by the view's own projection and pick.
        std::function<Ide::FeEditor *(const QString &path)> editorFor;
        std::function<QString(const QString &target, const QPoint &windowPos)> regionAt;
        // A value of the open Design document (designvalue.h), for design: criteria.
        std::function<std::optional<QString>(const QString &path)> designValue;
        // D-259: the running execution's live progress (the engine's
        // optional `progress` object on provisional frames) and a counter
        // that moves with each frame that carried one.
        std::function<QJsonObject()> liveProgress;
        std::function<quint64()> liveProgressFrames;
        // D-297 Task 21: the shell's own checkpoint and restore. `done` is
        // called once, in a later turn, with the manifest (or the restore's
        // note) or the reason. modelName describes the live model for the
        // user; modelInstance changes whenever another model is loaded.
        std::function<void(const QString &label, const std::function<void(bool ok, const QString &manifestOrReason)> &done)> saveCheckpoint;
        std::function<void(const QString &manifest, const std::function<void(bool ok, const QString &note)> &done)> restoreCheckpoint;
        std::function<QString()> modelName, modelInstance;
        // D-297 Task 22: the same for the open design, through its own undo
        // history. `settle` first commits text still being typed.
        std::function<bool(DesignMark *mark, QString *why)> markDesign;
        std::function<DesignBack(const DesignMark &mark, bool settle)> designBack;
        std::function<bool(const DesignMark &mark, QString *why)> undoDesignTo;
    };

    explicit Player(Host host, QObject *parent = nullptr);
    ~Player() override;

    // Loads and validates a lesson; on failure the dock lists the diagnostics.
    bool open(const QString &path, QList<Diagnostic> *diagnostics = nullptr);
    // Milestone 5, Validate and preview: opens the lesson for its author. The
    // dock adds Validate again and a step picker; a preview starts at any step
    // with the lesson's practice fixtures and saves no progress.
    bool openForAuthor(const QString &path, QList<Diagnostic> *diagnostics = nullptr);
    bool validateAgain();
    bool preview(int index);
    // D-297 Task 45: plays a tutorial being made, from any step, as a learner
    // sees it. Practice files go to practiceRoot/testing and neither progress
    // nor skills are recorded. False, with the reason, when it cannot start.
    // testEnded names the step the run stopped at.
    bool test(const QString &path, int from, QString *why);
    bool testing() const { return testing_; }
    std::function<void(int step)> testEnded;
    std::function<bool()> focusOther;   // Ctrl+Alt+T with no tutorial open: true when something took the focus
    std::function<void()> starting;   // before a tutorial or Show me where begins
    QPointer<QWidget> testBar;   // stays above the scrim, so that Stop can be clicked
    bool cardOpen() const { return cardOpen_; }   // a lesson is open, started or not
    bool authoring() const { return author_; }
    bool previewing() const { return preview_; }
    // D-297 Task 18: Show me where. A guide of one step that brings the control
    // on screen and rings it; it saves no progress and Done closes it.
    void showWhere(const Help::Entry &control);
    bool guiding() const { return guide_; }
    // Starts (or resumes) the open lesson. With a practice model, a fresh
    // learner-owned copy is opened first; false if the host refused it. On the
    // user's own model no practice model or design is opened: true means the
    // checkpoint was begun, and the first step shows once it is written.
    // Without `on`, a resume goes on as the run began, and a lesson that runs
    // on both starts on a practice copy.
    bool start(bool resume = false, int from = 0, std::optional<RunOn> on = std::nullopt);
    void close();
    // The user's way out. On their own model it first asks whether to put the
    // model back or keep the changes.
    // `next`: the tutorial Learn shows instead of this one.
    void leave(bool toLearn, const QString &next = QString());
    void askRestore(bool toLearn, bool leaving);
    bool onOwnModel() const { return own_ && !onDesign_; }
    bool onOwnDesign() const { return own_ && onDesign_; }
    void designHistoryMoved();   // the last card offers the undo only while it is possible
    bool savingCheckpoint() const { return saving_; }
    bool restoringModel() const { return restoring_; }
    QString ownCheckpoint() const { return ownManifest_; }   // manifest path, kept after the lesson closes

    // Outcome events from the shell.
    void workspaceShown(const QString &name);
    void commandSent(const QString &origin, const QString &command);
    void commandFinished(const QString &outcome);
    // Milestone 4: Detach and Apply outcomes, each matched to this lesson's
    // documents. `designPath` is the Design document Detach generated from and
    // `source` the bytes it opened; `opened` says the Editor shows exactly them.
    void documentDetached(const QString &designPath, const QByteArray &source, bool opened);
    // Apply and open Evolve: begun (a request the learner made), then
    // resolved. `hash` is the hex SHA-256 of the bytes the load read.
    void handoffBegan(const QString &origin, const QString &path);
    void handoffApplied(const QString &origin, const QString &path, const QByteArray &hash);
    void handoffEnded(const QString &message);   // failed, cancelled, superseded or stayed
    // Milestone 5: a new state snapshot was published (a prediction waits
    // for the snapshot after its run).
    void stateChanged();
    // Format version 2: a Design document edit was committed (applyDesignEdit,
    // or the document was replaced). Fires design.valueChanged and clears a
    // try result that read the document before the edit.
    void designChanged();
    // A layout restore (Reset layout, leaving the Editor) must not close a
    // running lesson's dock.
    void keepDockShown();

    // Where learner-owned practice copies go (default: the application's
    // local data folder). The verification route points it at its own folder.
    QString practiceRoot;

    const Session &session() const { return session_; }
    bool active() const;
    bool canResume() const { return resumeIndex_ >= 0; }
    QDockWidget *dock() const { return dock_; }
    // The coach layer over the main window (object name tutorialOverlay).
    Coach *overlay() const { return overlay_; }
    QString practiceCopy() const;
    QString practiceDesignCopy() const;
    QString detachedSource() const { return detachedPath_; }   // the saved Detach output
    QString checkedPractice() const { return checkedPath_; }   // the last passed exercise copy
    QString feedback() const;
    // Milestone 3: the current step's exercise, its practice document and the
    // last check. `checkAnswer` is the learner's explicit Check answer; with
    // engine checks it starts a disposable engine and reports later.
    ExerciseView *exercise() const { return exercise_.get(); }
    QString exerciseDocument() const { return exercisePath_; }
    bool checkAnswer();
    bool checkRunning() const;
    bool exercisePassed() const { return passed_; }
    QString checkResult() const { return checkText_; }
    bool restoreExercise();             // a fresh copy; the current document keeps its text
    bool nextBlank(int direction = 1);

    // Milestone 5: Predict, run, explain. `predict` records the learner's
    // choice (a direction); the next matching run is compared from the
    // published values before and after it.
    bool predict(const QString &direction);
    bool retryPrediction();
    QString prediction() const { return predicted_; }
    bool predictionPassed() const { return predictionPassed_; }
    QString predictionResult() const { return predictionText_; }
    QString predictionBefore() const { return before_; }
    QString predictionAfter() const { return after_; }
    // Diagnose and repair: selects the Problems entry the step names.
    bool showProblem();
    // Independent challenge progress.
    ChallengeProgress challengeProgress() const { return challenge_; }
    QString challengeText() const;
    // The manual stage of progressive help.
    bool openManual();
    std::function<bool(const QString &url)> openUrl;   // default: the desktop's browser
    QString lastManualUrl() const { return manualUrl_; }
    QStringList recap() const;   // the closing recap's lines
    QStringList gainedSkills() const;   // the last card's "You can ..." sentences (D-297 Task 23)

    // Resolution, for the dock and the verification route.
    QWidget *resolve(const QString &targetId, QAction **action = nullptr) const;
    QRect targetRect(const QString &targetId) const;   // window coordinates, null if not visible
    bool targetShown(const QString &targetId) const;   // on screen in the main window or in another one
    // Published and Design values, for criteria and for {value:...} in text.
    ValueSource publishedValues(MissingReason *why = nullptr) const;
    // For the walk routes (D-297 Task 10): an outcome event, whether or not the
    // step waits for it, and a step completed, with the event that did it.
    std::function<void(const QString &event)> eventSeen;
    std::function<void(int step, const QString &event)> stepCompleted;
    void refresh();                                   // re-resolve targets and repaint
    // D-297 Task 5: how to reach the current target; empty while it is on
    // screen or Show target can bring it there.
    QString reachText() const { return reach_; }

    // Overlay coach (D-251): "coach" (default) presents steps in a card
    // beside the target; "panel" shows the Tutorial dock as before. Read
    // from tutorials/presentation when a lesson opens.
    QString presentation() const { return presentation_; }
    void setPresentation(const QString &mode);
    std::function<void(const QString &)> presentationChanged;   // the Window menu's check mark
    Card *card() const { return card_; }
    // The kind a step is presented as (version 1 steps: inferred).
    static QString kindOf(const Step &);
    // The rectangle the coach rings now (the workspace button during a hop),
    // window coordinates; the card's last placement; whether a target change
    // is still settling.
    QRect ringTarget() const { return settledRing_; }
    CardPlacement cardPlacement() const { return placement_; }
    bool settling() const;
    // The rectangles the last settle check was fed, oldest first (for the route).
    QList<QRect> settleTrace() const { return settleTrace_; }
    bool hopping() const;   // the current step is in another workspace
    // The lesson map (a side sheet; the workspace bar's chip and the card's
    // map button toggle it) and the pill shown while paused or running.
    LessonMap *lessonMap() const { return map_; }
    Pill *pill() const { return pill_; }
    void toggleMap();
    bool runningPill() const { return runningPill_; }
    // D-259: the lesson shows its own pill (a coach card is open on an
    // active step, or the pill is up), so the shell's run pill stays hidden.
    bool showsOwnPill() const;
    // A target in a floating panel is ringed by a coach layer in that
    // panel's own window (object name tutorialFloatOverlay).
    Coach *floatingCoach() const;
    // Stop on the running pill: the existing Stop action, triggered as the
    // learner's click (it goes through Shell::dispatch like the toolbar's).
    bool stopRunning();

    // Format version 2 (D-251): the target and tags shown now (a tour's
    // current stop, else the step's own), and the current quiz. checkQuiz
    // reads the learner's answer from the quiz view on screen and counts an
    // attempt; Next after a correct answer completes the step (quiz.passed).
    QString viewedTarget() const;
    QList<Annotation> viewedAnnotations() const;
    bool checkQuizAnswer();
    bool quizPassed() const { return quizPassed_; }
    QString quizResult() const { return quizText_; }
    bool previousStop();
    // Try it yourself (Task 14). checkTry reads the latest published state and
    // the Design document only, on the learner's request; it is refused while
    // a command the learner sent is running. retryTry reopens a fresh copy of
    // the step's checkpoint through the host's open route (the learner's
    // click); showMe pulses the ring and, for a console step, types the
    // step's solution into the console input without sending it.
    bool checkTry();
    bool retryTry();
    bool showMe();
    QList<CriterionResult> tryResults() const { return tryResults_; }
    bool tryChecked() const { return tryChecked_; }
    bool tryPassed() const { return tryPassed_; }
    QString tryNote() const { return tryNote_; }
    QStringList seenOutcomes() const { return seen_; }
    QString checkpointCopy(const QString &name) const;
    // A hotspot quiz's click, at a window position (the coach captures it).
    bool hotspotClick(const QPoint &windowPos);
    QString lastRegion() const { return lastRegion_; }

    // Dock controls (also reachable by keyboard in the dock).
    bool continueStep();
    // D-297 Task 23: "You already know this" on the current step. skipOffer()
    // is the number of steps Skip passes, 0 when nothing is offered.
    int skipOffer() const { return skipOffer_; }
    bool skipKnown();
    bool doAnyway();
    bool showHint();
    bool showSolution();
    bool togglePause();
    bool reviewStep(int index);
    void returnToCurrent();
    void revealTarget();

    // D-258 Task 17: the attached agent. askAgent (set by the shell) opens
    // the Chat tab with the lesson and step as context; while it is set the
    // card and the Lesson panel show Ask agent. agentState is tutorial_state
    // (plan section 4.6) with every quiz answer left out; {active:false}
    // when no lesson runs. noteHelpUsed marks the step "with help", as Show
    // me does. agentGuard is the reason an agent may not operate the control
    // (catalog id and object name) during a running lesson: Continue, the
    // card's main action, Check answer, quiz and prediction choices and the
    // current step's completing target. Empty when it may.
    std::function<void()> askAgent;
    // Set by the shell (D-297 Task 16): opens Learn after the lesson closed.
    std::function<void(const QString &lessonId)> backToLearn;
    QJsonObject agentState() const;
    bool noteHelpUsed(QString *why = nullptr);
    QString agentGuard(const QString &helpId, const QString &objectName) const;

protected:
    bool eventFilter(QObject *, QEvent *) override;

private:
    void build();
    void endTest();
    QString runRoot() const { return testing_ ? practiceRoot + "/testing" : practiceRoot; }
    bool testing_ = false;
    // Overlay coach presentation (playercard.cpp).
    void buildCard();
    void renderCard();
    void runContext();
    QRect currentRingTarget() const;
    void feedCoach(const QRect &primary);
    void settleTick();
    void placeCardNow(bool force = false);
    void moveCard(const QPoint &to);
    bool coachMode() const { return presentation_ != "panel"; }
    void renderPill();
    void updateChip();
    QWidget *resolveFloating(const QString &targetId) const;
    bool needsTargetReveal(const QString &targetId) const;
    void feedFloating(const Step *);
    void stepChanged();
    QString skipText() const;
    const Learn::Entry *nextLesson() const;
    void render();
    void saveProgress();
    void connectTarget();
    void disconnectTarget();
    // D-297: the widget of a control: target anywhere (a hidden one too), or
    // the field of another target.
    QWidget *targetControl(const QString &targetId) const;
    QString targetLabel(const QString &targetId) const;   // empty when it has no name
    void revealControl(const QString &targetId);
    // `tab` is the page of the panel's own tabs to try; below 0 the panel as it is.
    void seekDesignPanel(const QString &targetId, int index, quint64 token, int tab = -1, int firstTab = 0);
    QString howToReach(const QString &targetId) const;
    QString reach_, revealFailed_;    // the line shown; the target Show target could not raise
    bool reachCheck_ = false;         // a check after a window or form appeared is queued
    QString filled(const QString &text) const;
    bool showsValues() const;
    // Every completion goes through here: it records the skills shown (D-297).
    bool completeStep(const QString &event, quint64 token);
    void fire(const QString &event, quint64 token);
    void setFeedback(const QString &text, bool error = false);
    void prepareExercise();
    bool openExercise(bool overwrite, QString *why);
    bool reattachExercise(const QJsonObject &saved);
    void dropExercise();
    void cancelCheck(const QString &why = QString());
    void exerciseEdited();
    void engineChecked(Authoring::DisposableValidation *, quint64 token, quint64 revision);
    void report(const CheckReport &);
    QJsonObject exerciseSnapshot() const;

    Host host_;
    Session session_;
    int resumeIndex_ = -1;
    QList<Diagnostic> diagnostics_;
    QDockWidget *dock_ = nullptr;   // owned by the window
    Coach *overlay_ = nullptr;
    QTimer *timer_ = nullptr;
    // Dock widgets.
    QLabel *title_ = nullptr, *intro_ = nullptr, *progress_ = nullptr, *stepTitle_ = nullptr,
           *stepText_ = nullptr, *contextLabel_ = nullptr, *feedback_ = nullptr, *help_ = nullptr;
    QListWidget *outline_ = nullptr, *notes_ = nullptr;
    QPushButton *startButton_ = nullptr, *resumeButton_ = nullptr, *contextButton_ = nullptr,
                *backButton_ = nullptr, *continueButton_ = nullptr, *pauseButton_ = nullptr,
                *hintButton_ = nullptr, *solutionButton_ = nullptr, *exitButton_ = nullptr,
                *askButton_ = nullptr;   // D-258 Task 17: Ask agent
    QCheckBox *tags_ = nullptr;
    // Milestone 5 dock widgets.
    QWidget *predictBox_ = nullptr, *challengeBox_ = nullptr, *authorBox_ = nullptr;
    QLabel *predictQuestion_ = nullptr, *predictResult_ = nullptr, *challengeLabel_ = nullptr, *authorLabel_ = nullptr;
    QList<QAbstractButton *> predictChoices_;
    QPushButton *predictRecord_ = nullptr, *predictRetry_ = nullptr, *problemButton_ = nullptr, *manualButton_ = nullptr,
                *validateButton_ = nullptr, *previewButton_ = nullptr;
    QComboBox *previewStep_ = nullptr;
    // Milestone 5 state of the current step.
    QString predicted_, before_, after_, predictionText_, manualUrl_;
    quint64 beforeRevision_ = 0, awaitingAfter_ = 0;
    bool predictionPassed_ = false, predictionError_ = false;
    ChallengeProgress challenge_;
    QString challengeNote_;
    bool author_ = false, preview_ = false, guide_ = false;
    // D-297 Task 21.
    bool own_ = false, saving_ = false, restoring_ = false, ownRefused_ = false;
    bool onDesign_ = false;           // Task 22: own_ is the open design, not the open model
    DesignMark designMark_;
    bool askedResume_ = false;        // the start that was refused
    int askedFrom_ = 0;
    int skipOffer_ = 0;               // Task 23
    QString next_;                    // the tutorial Learn opens at after leaving; empty: this one
    QPushButton *anywayButton_ = nullptr;
    QPointer<QPushButton> actNext_;
    quint64 ownToken_ = 0;            // a late answer for an earlier lesson is ignored
    QString ownManifest_, ownLabel_, ownName_, ownInstance_;
    bool startOwn(bool resuming, int from);
    bool begin(bool resuming, int from);
    void startPressed();
    void closeTo(bool toLearn);
    void restoreOwn(bool toLearn);
    void undoOwn(bool toLearn);
    DesignBack designBack(bool settle) const;
    QString startText() const, busyText() const;
    QString tryCheckpoint(const Step &) const;   // empty on the user's own model
    bool present(const Lesson &lesson);
    QString lessonPath_;
    void resetPractice();
    void scrollIntoView(QWidget *);
    void judgeRun();
    QWidget *exerciseBox_ = nullptr;
    QLabel *checkLabel_ = nullptr;
    QPushButton *checkButton_ = nullptr, *nextBlankButton_ = nullptr, *restoreButton_ = nullptr;
    // The current step's exercise.
    std::unique_ptr<ExerciseView> exercise_;
    int exerciseStep_ = -1;
    QString exercisePath_;
    QString exerciseProblem_;          // why the practice document is not attached
    QJsonObject resumeExercise_;       // the saved snapshot a Resume reattaches
    QPointer<Authoring::DisposableValidation> validation_;
    bool passed_ = false, checkError_ = false, lostShown_ = false;
    QStringList passedAnswers_;
    QString checkText_;
    // The current step's listeners; each carries the step token it was made for.
    QList<QMetaObject::Connection> targetConnections_;
    QPointer<QObject> connectedTarget_;
    QPointer<TargetWatch> watch_;     // the field of a target.changed step
    quint64 connectedToken_ = 0;
    bool pending_ = false;
    quint64 pendingToken_ = 0;
    // Milestone 4: the Apply the learner began during the current step, the
    // Detach output the next exercise is built from, and the passed copy an
    // Apply step must load (its path and the SHA-256 of the checked text).
    quint64 handoffToken_ = 0;
    QString detachedPath_, checkedPath_;
    QByteArray checkedSha_;
    QString pendingOrigin_, pendingCommand_;
    QString feedbackText_;
    bool feedbackError_ = false;
    enum class Context { None, Workspace, Model, Document, Target, Review, Known } context_ = Context::None;
    // Overlay coach state.
    QString presentation_ = "coach";
    bool cardOpen_ = false;          // a lesson is open (introduction to finish)
    Card *card_ = nullptr;
    QTimer *settleTimer_ = nullptr;
    QVariantAnimation *cardAnim_ = nullptr;
    QElapsedTimer clock_;
    SettleTracker settle_;
    QRect seenRing_, settledRing_, placedTarget_;
    QList<QRect> settleTrace_;
    QSize placedCard_;
    QString placedKey_, activityKey_, predictChoice_;
    CardPlacement placement_;
    std::function<void()> primaryAction_;
    QList<std::function<void()>> helpActions_;
    QPointer<QLabel> actWaiting_, actResult_, actHelp_, actQuestion_;
    QList<QPointer<QRadioButton>> actChoices_;
    QPointer<QPushButton> actNextBlank_, actProblem_, actRestore_;
    LessonMap *map_ = nullptr;
    Pill *pill_ = nullptr;
    QTimer *runTimer_ = nullptr, *runTick_ = nullptr;
    RunProgress runProgress_;   // D-259: the running pill's progress and estimate
    QString runCommand_;
    qint64 runStart_ = 0;
    bool runningPill_ = false;
    QPointer<QWidget> floatCoach_;   // a Coach
    // Format version 2: the current quiz's result and its views (card, panel).
    bool quizPassed_ = false, quizError_ = false;
    QString quizText_;
    QPointer<QWidget> actQuiz_, dockQuiz_;   // QuizView
    quint64 dockQuizToken_ = 0;
    QWidget *quizBox_ = nullptr;
    QPushButton *quizCheck_ = nullptr;
    QLabel *quizLabel_ = nullptr;
    void renderPanelQuiz(const Step *current);
    QWidget *resolveParameterised(const QString &targetId, bool includeScrolled = false) const;
    QString practiceDocument() const;
    QString lastRegion_;
    // Format version 2: the current try step's last check.
    QList<CriterionResult> tryResults_;
    bool tryChecked_ = false, tryPassed_ = false;
    QString tryNote_;                 // why a check was refused or could not run
    QStringList seen_;                // outcomes seen during this step: "event\tcommand"
    quint64 runToken_ = 0, retryGeneration_ = 0;
    bool retried_ = false;
    QPointer<QWidget> actTry_;        // TryView
    QWidget *tryBox_ = nullptr;
    QLabel *tryLabel_ = nullptr;
    QPushButton *tryCheck_ = nullptr, *tryRetry_ = nullptr;
};

} // namespace Tutorial

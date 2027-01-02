#include <QToolButton>
#include "../atomicwrite.h"
#include "ide/editorworkspace.h"
// Guided tutorials: native player, dock and overlay (see player.h).
#include "theme.h"
#include "../appsettings.h"
#include "tutorial/player.h"
#include "learn/progress.h"
#include "learn/quickguide.h"
#include "tutorial/placement.h"
#include "tutorial/coach.h"
#include "tutorial/card.h"
#include "tutorial/lessonmap.h"
#include "tutorial/quizview.h"
#include "tutorial/tryview.h"
#include "tutorial/targetwatch.h"
#include "help/controlhelp.h"
#include "help/controllocator.h"
#include "tutorial/exerciseview.h"
#include "authoring/validation.h"
#include "tutorial/enginerun.h"
#include "ide/feeditor.h"
#include <Qsci/qsciscintillabase.h>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QButtonGroup>
#include "manualbrowser.h"
#include <QRadioButton>
#include <QShortcut>
#include <QUrl>
#include <QComboBox>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QLineEdit>
#include <QSpinBox>
#include <QDir>
#include <QDockWidget>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

namespace Tutorial {

namespace {
QLabel *wrapped(const QString &name)
{
    auto l = new QLabel;
    l->setObjectName(name);
    l->setWordWrap(true);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    l->setTextFormat(Qt::PlainText);
    return l;
}
} // namespace

Player::Player(Host host, QObject *parent) : QObject(parent), host_(std::move(host))
{
    practiceRoot = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/tutorials";
    build();
}

Player::~Player()
{
    disconnectTarget();
    cancelCheck();
    exercise_.reset();
}

void Player::build()
{
    auto *w = host_.window;
    dock_ = new QDockWidget("Tutorial", w);
    dock_->setObjectName("tutorialDock");
    // Design and the Editor hide the Evolve docks on entry; this one stays.
    dock_->setProperty("workspaceIndependent", true);
    dock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    auto scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto body = new QWidget;
    body->setObjectName("tutorialBody");
    auto v = new QVBoxLayout(body);
    v->setContentsMargins(10, 8, 10, 8);
    v->setSpacing(6);
    title_ = wrapped("tutorialTitle");
    QFont big = title_->font();
    big.setBold(true);
    big.setPointSizeF(big.pointSizeF() * 1.15);
    title_->setFont(big);
    v->addWidget(title_);
    progress_ = wrapped("tutorialProgress");
    v->addWidget(progress_);
    intro_ = wrapped("tutorialIntro");
    v->addWidget(intro_);
    auto startRow = new QHBoxLayout;
    startButton_ = new QPushButton("Start");
    startButton_->setObjectName("tutorialStart");
    resumeButton_ = new QPushButton("Resume");
    resumeButton_->setObjectName("tutorialResume");
    // D-253 roles. Start, Continue, Check answer and Record prediction are
    // primary; render() keeps only one of them filled at a time.
    Theme::setRole(startButton_, "primary", "play");
    Theme::setRole(resumeButton_, "command", "rotate-ccw");
    startRow->addWidget(startButton_);
    startRow->addWidget(resumeButton_);
    startRow->addStretch();
    v->addLayout(startRow);
    // Milestone 5, Validate and preview: the author's controls.
    authorBox_ = new QWidget;
    authorBox_->setObjectName("tutorialAuthor");
    auto av = new QVBoxLayout(authorBox_);
    av->setContentsMargins(0, 0, 0, 0);
    av->setSpacing(4);
    authorLabel_ = wrapped("tutorialAuthorStatus");
    av->addWidget(authorLabel_);
    previewStep_ = new QComboBox;
    previewStep_->setObjectName("tutorialPreviewStep");
    previewStep_->setAccessibleName("Step to preview");
    av->addWidget(previewStep_);
    auto authorRow = new QHBoxLayout;
    previewButton_ = new QPushButton("Preview from this step");
    previewButton_->setObjectName("tutorialPreviewStart");
    validateButton_ = new QPushButton("Validate again");
    validateButton_->setObjectName("tutorialValidate");
    Theme::setRole(previewButton_, "command", "eye");
    Theme::setRole(validateButton_, "command", "check");
    authorRow->addWidget(previewButton_);
    authorRow->addWidget(validateButton_);
    authorRow->addStretch();
    av->addLayout(authorRow);
    v->addWidget(authorBox_);
    stepTitle_ = wrapped("tutorialStepTitle");
    QFont bold = stepTitle_->font();
    bold.setBold(true);
    stepTitle_->setFont(bold);
    v->addWidget(stepTitle_);
    stepText_ = wrapped("tutorialStepText");
    v->addWidget(stepText_);
    contextLabel_ = wrapped("tutorialContext");
    v->addWidget(contextLabel_);
    contextButton_ = new QPushButton;
    contextButton_->setObjectName("tutorialContextButton");
    Theme::setRole(contextButton_, "command", "target");
    v->addWidget(contextButton_, 0, Qt::AlignLeft);
    anywayButton_ = new QPushButton("Do it anyway");
    anywayButton_->setObjectName("tutorialSkipAnyway");
    Theme::setRole(anywayButton_, "command", "play");
    connect(anywayButton_, &QPushButton::clicked, this, [this] { doAnyway(); });
    v->addWidget(anywayButton_, 0, Qt::AlignLeft);
    notes_ = new QListWidget;
    notes_->setObjectName("tutorialNotes");
    notes_->setAccessibleName("Explanations for the highlighted controls");
    notes_->setWordWrap(true);
    notes_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    notes_->setResizeMode(QListView::Adjust);
    v->addWidget(notes_);
    tags_ = new QCheckBox("Show explanation tags");
    tags_->setObjectName("tutorialTagsToggle");
    tags_->setChecked(true);
    v->addWidget(tags_);
    // Milestone 5: Predict, run, explain. The choice is recorded before the
    // run counts; the comparison comes from published state only.
    predictBox_ = new QWidget;
    predictBox_->setObjectName("tutorialPredict");
    auto pv = new QVBoxLayout(predictBox_);
    pv->setContentsMargins(0, 0, 0, 0);
    pv->setSpacing(3);
    predictQuestion_ = wrapped("tutorialPredictQuestion");
    pv->addWidget(predictQuestion_);
    auto group = new QButtonGroup(predictBox_);
    for (const auto &d : directions()) {
        auto r = new QRadioButton("It " + directionText(d));
        r->setObjectName("tutorialPredict_" + d);
        group->addButton(r);
        pv->addWidget(r);
        predictChoices_ << r;
    }
    auto predictRow = new QHBoxLayout;
    predictRecord_ = new QPushButton("Record prediction");
    predictRecord_->setObjectName("tutorialPredictRecord");
    predictRetry_ = new QPushButton("Predict again");
    predictRetry_->setObjectName("tutorialPredictRetry");
    Theme::setRole(predictRecord_, "primary", "check");
    Theme::setRole(predictRetry_, "command", "rotate-ccw");
    predictRow->addWidget(predictRecord_);
    predictRow->addWidget(predictRetry_);
    predictRow->addStretch();
    pv->addLayout(predictRow);
    predictResult_ = wrapped("tutorialPredictResult");
    pv->addWidget(predictResult_);
    v->addWidget(predictBox_);
    // Independent challenge: the operations, ticked as they succeed.
    challengeBox_ = new QWidget;
    challengeBox_->setObjectName("tutorialChallenge");
    auto cv = new QVBoxLayout(challengeBox_);
    cv->setContentsMargins(0, 0, 0, 0);
    challengeLabel_ = wrapped("tutorialChallengeProgress");
    cv->addWidget(challengeLabel_);
    v->addWidget(challengeBox_);
    // Milestone 3: the exercise controls. Check answer is the learner's
    // explicit request; it may start a disposable engine, never the session.
    exerciseBox_ = new QWidget;
    exerciseBox_->setObjectName("tutorialExercise");
    auto ev = new QVBoxLayout(exerciseBox_);
    ev->setContentsMargins(0, 0, 0, 0);
    ev->setSpacing(4);
    auto exRow = new QHBoxLayout;
    checkButton_ = new QPushButton("Check answer");
    checkButton_->setObjectName("tutorialCheck");
    nextBlankButton_ = new QPushButton("Next blank");
    nextBlankButton_->setObjectName("tutorialNextBlank");
    nextBlankButton_->setToolTip("Selects the next blank in the practice copy (F8; Shift+F8 goes back)");
    Theme::setRole(checkButton_, "primary", "check");
    Theme::setRole(nextBlankButton_, "command", "arrow-right");
    exRow->addWidget(checkButton_);
    exRow->addWidget(nextBlankButton_);
    problemButton_ = new QPushButton("Show the problem");
    problemButton_->setObjectName("tutorialShowProblem");
    problemButton_->setToolTip("Selects the Problems entry for the fault and goes to its line");
    Theme::setRole(problemButton_, "help", "triangle-alert");
    exRow->addWidget(problemButton_);
    exRow->addStretch();
    ev->addLayout(exRow);
    checkLabel_ = wrapped("tutorialCheckResult");
    ev->addWidget(checkLabel_);
    restoreButton_ = new QPushButton("Restore the exercise in a fresh copy");
    restoreButton_->setObjectName("tutorialRestore");
    Theme::setRole(restoreButton_, "caution", "rotate-ccw");
    ev->addWidget(restoreButton_, 0, Qt::AlignLeft);
    v->addWidget(exerciseBox_);
    // Format version 2: a quiz in the Lesson panel (the card has its own view).
    quizBox_ = new QWidget;
    quizBox_->setObjectName("tutorialPanelQuiz");
    auto qv = new QVBoxLayout(quizBox_);
    qv->setContentsMargins(0, 0, 0, 0);
    qv->setSpacing(4);
    quizCheck_ = new QPushButton("Check");
    quizCheck_->setObjectName("tutorialQuizCheck");
    quizLabel_ = wrapped("tutorialQuizResult");
    qv->addWidget(quizCheck_, 0, Qt::AlignLeft);
    qv->addWidget(quizLabel_);
    v->addWidget(quizBox_);
    connect(quizCheck_, &QPushButton::clicked, this, [this] { checkQuizAnswer(); });
    // Format version 2: a try step in the Lesson panel.
    tryBox_ = new QWidget;
    tryBox_->setObjectName("tutorialPanelTry");
    auto tv = new QVBoxLayout(tryBox_);
    tv->setContentsMargins(0, 0, 0, 0);
    tryLabel_ = wrapped("tutorialTryResult");
    tv->addWidget(tryLabel_);
    auto tryRow = new QHBoxLayout;
    tryCheck_ = new QPushButton("Check my result");
    tryCheck_->setObjectName("tutorialTryCheck");
    tryRetry_ = new QPushButton("Retry");
    tryRetry_->setObjectName("tutorialTryRetry");
    tryRow->addWidget(tryCheck_);
    tryRow->addWidget(tryRetry_);
    tryRow->addStretch();
    tv->addLayout(tryRow);
    v->addWidget(tryBox_);
    connect(tryCheck_, &QPushButton::clicked, this, [this] { checkTry(); });
    connect(tryRetry_, &QPushButton::clicked, this, [this] { retryTry(); });
    feedback_ = wrapped("tutorialFeedback");
    v->addWidget(feedback_);
    help_ = wrapped("tutorialHelp");
    v->addWidget(help_);
    auto helpRow = new QHBoxLayout;
    hintButton_ = new QPushButton("Hint");
    hintButton_->setObjectName("tutorialHint");
    solutionButton_ = new QPushButton("Show solution");
    solutionButton_->setObjectName("tutorialSolution");
    helpRow->addWidget(hintButton_);
    // Milestone 5: the manual stage between the hints and the solution.
    manualButton_ = new QPushButton("Manual");
    manualButton_->setObjectName("tutorialManual");
    Theme::setRole(hintButton_, "help", "circle-help");
    Theme::setRole(manualButton_, "help", "book-open");
    Theme::setRole(solutionButton_, "help", "eye");
    helpRow->addWidget(manualButton_);
    helpRow->addWidget(solutionButton_);
    // D-258 Task 17: Ask agent opens the Chat tab with the lesson and step.
    askButton_ = new QPushButton("Ask agent");
    askButton_->setObjectName("tutorialAskAgent");
    askButton_->setToolTip("Ask the attached agent about this step in the Agent dock's Chat tab");
    Theme::setRole(askButton_, "help", "circle-help");
    askButton_->hide();
    helpRow->addWidget(askButton_);
    helpRow->addStretch();
    v->addLayout(helpRow);
    auto nav = new QHBoxLayout;
    backButton_ = new QPushButton("Back");
    backButton_->setObjectName("tutorialBack");
    continueButton_ = new QPushButton("Continue");
    continueButton_->setObjectName("tutorialContinue");
    continueButton_->setDefault(true);
    pauseButton_ = new QPushButton("Pause");
    pauseButton_->setObjectName("tutorialPause");
    exitButton_ = new QPushButton("Exit");
    exitButton_->setObjectName("tutorialExit");
    // D-253 footer: Back and Continue at the left, then Pause and Exit.
    Theme::setRole(backButton_, "command", "arrow-left");
    Theme::setRole(continueButton_, "primary");
    Theme::setTrailingIcon(continueButton_, "arrow-right");
    Theme::setRole(pauseButton_, "command", "square");
    Theme::setRole(exitButton_, "caution", "x");
    nav->addWidget(backButton_);
    nav->addWidget(continueButton_);
    nav->addStretch();
    nav->addWidget(pauseButton_);
    nav->addWidget(exitButton_);
    v->addLayout(nav);
    // The outline comes last: the instruction is what the learner reads first.
    outline_ = new QListWidget;
    outline_->setObjectName("tutorialOutline");
    outline_->setAccessibleName("Lesson outline");
    outline_->setMaximumHeight(170);
    outline_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    v->addWidget(outline_);
    v->addStretch();
    scroll->setWidget(body);
    dock_->setWidget(scroll);
    dock_->setMinimumWidth(280);
    w->addDockWidget(Qt::RightDockWidgetArea, dock_);
    dock_->hide();

    connect(startButton_, &QPushButton::clicked, this, [this] { startPressed(); });
    connect(resumeButton_, &QPushButton::clicked, this, [this] { start(true); });
    connect(continueButton_, &QPushButton::clicked, this, [this] {
        if (session_.state() == Session::State::Finished) leave(false);
        else continueStep();
    });
    connect(backButton_, &QPushButton::clicked, this, [this] {
        reviewStep((session_.reviewing() ? session_.viewed() : session_.current()) - 1);
    });
    connect(pauseButton_, &QPushButton::clicked, this, [this] { togglePause(); });
    connect(exitButton_, &QPushButton::clicked, this, [this] { leave(false); });
    connect(hintButton_, &QPushButton::clicked, this, [this] { showHint(); });
    connect(solutionButton_, &QPushButton::clicked, this, [this] { showSolution(); });
    connect(askButton_, &QPushButton::clicked, this, [this] { if (askAgent) askAgent(); });
    connect(outline_, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        reviewStep(outline_->row(item));
    });
    connect(tags_, &QCheckBox::toggled, this, [this] { refresh(); });
    connect(checkButton_, &QPushButton::clicked, this, [this] { checkAnswer(); });
    connect(nextBlankButton_, &QPushButton::clicked, this, [this] { nextBlank(1); });
    connect(restoreButton_, &QPushButton::clicked, this, [this] { restoreExercise(); });
    connect(predictRecord_, &QPushButton::clicked, this, [this] {
        for (int i = 0; i < predictChoices_.size(); ++i)
            if (predictChoices_[i]->isChecked() && predictChoices_[i]->isVisible()) { predict(directions()[i]); return; }
        predictionText_ = "Choose what you expect first.";
        predictionError_ = true;
        render();
    });
    connect(predictRetry_, &QPushButton::clicked, this, [this] { retryPrediction(); });
    connect(problemButton_, &QPushButton::clicked, this, [this] { showProblem(); });
    connect(manualButton_, &QPushButton::clicked, this, [this] { openManual(); });
    connect(validateButton_, &QPushButton::clicked, this, [this] { validateAgain(); });
    connect(previewButton_, &QPushButton::clicked, this, [this] { preview(previewStep_->currentIndex()); });
    // Keyboard: Ctrl+Alt+T moves focus into the Tutorial dock (and back out
    // is the ordinary Tab or a click), so a lesson can be followed without a pointer.
    auto focus = new QShortcut(QKeySequence("Ctrl+Alt+T"), w);
    focus->setObjectName("tutorialFocusShortcut");
    focus->setContext(Qt::ApplicationShortcut);
    connect(focus, &QShortcut::activated, this, [this] {
        // In coach mode the card takes focus: its primary action, else its first control.
        if (coachMode() && card_ && card_->isVisible()) {
            // A question without an answer comes before Check.
            QAbstractButton *first = nullptr;
            bool answered = false;
            for (auto *c : card_->findChildren<QAbstractButton *>(QRegularExpression("^(tutorialQuizChoice_|tutorialCardPredict_)")))
                if (c->isVisible() && c->isEnabled()) { answered |= c->isChecked(); if (!first) first = c; }
            if (first && !answered) { first->setFocus(Qt::ShortcutFocusReason); return; }
            if (auto *p = card_->primaryButton(); p->isVisible() && p->isEnabled()) { p->setFocus(Qt::ShortcutFocusReason); return; }
            for (auto *c : card_->findChildren<QWidget *>())
                if (c->isVisible() && c->isEnabled() && (c->focusPolicy() & Qt::TabFocus)) { c->setFocus(Qt::ShortcutFocusReason); return; }
            card_->setFocus(Qt::ShortcutFocusReason);
            return;
        }
        if (!active() && focusOther && focusOther()) return;
        if (!dock_->isVisible()) return;
        dock_->raise();
        // The next thing to do: a choice to predict, the context action, Continue, Check...
        if (predictBox_->isVisible() && predictRecord_->isVisible())
            for (auto *c : predictChoices_)
                if (c->isVisible() && c->isEnabled()) { c->setFocus(Qt::ShortcutFocusReason); return; }
        for (QWidget *b : std::initializer_list<QWidget *>{contextButton_, continueButton_, checkButton_, predictRetry_, startButton_,
                                                           previewButton_, hintButton_, pauseButton_, exitButton_})
            if (b->isVisible() && b->isEnabled()) { b->setFocus(Qt::ShortcutFocusReason); return; }
        dock_->widget()->setFocus(Qt::ShortcutFocusReason);
    });
    openUrl = [](const QString &url) { return ManualBrowser::open(QUrl(url)); };
    connect(contextButton_, &QPushButton::clicked, this, [this] { runContext(); });

    overlay_ = new Coach(w);
    overlay_->onCutoutClicked = [this](const QPoint &at) { hotspotClick(at); };
    overlay_->onScrimClicked = [this] {
        // A click outside a blocked target: the card pulses once (the coach pulsed the ring).
        if (card_ && card_->isVisible()) card_->raise();
    };
    timer_ = new QTimer(this);
    timer_->setInterval(120);
    connect(timer_, &QTimer::timeout, this, [this] { refresh(); });
    buildCard();
    // Only looked at while the card says how to reach a control.
    qApp->installEventFilter(this);
}

bool Player::eventFilter(QObject *o, QEvent *e)
{
    // A window or form that appears may hold the control the card describes.
    if (e->type() == QEvent::Show && !reach_.isEmpty() && !reachCheck_ && o->isWidgetType()) {
        reachCheck_ = true;
        QTimer::singleShot(0, this, [this] {
            reachCheck_ = false;
            refresh();
        });
    }
    return QObject::eventFilter(o, e);
}

void Player::runContext()
{
    switch (context_) {
    case Context::Workspace:
        if (const auto *s = session_.currentStep()) host_.selectWorkspace(s->workspace);
        break;
    case Context::Model:
        start(true);
        break;
    case Context::Document: {
        QString why;
        dropExercise();
        exerciseProblem_.clear();
        if (!openExercise(false, &why)) exerciseProblem_ = why;
        break;
    }
    case Context::Target:
        revealTarget();
        break;
    case Context::Review:
        returnToCurrent();
        break;
    case Context::Known:
        skipKnown();
        return;
    case Context::None:
        break;
    }
    render();
    refresh();
}

bool Player::openForAuthor(const QString &path, QList<Diagnostic> *diagnostics)
{
    const bool ok = open(path, diagnostics);
    author_ = true;
    previewStep_->clear();
    for (int i = 0; i < session_.lesson().steps.size(); ++i) {
        const auto &st = session_.lesson().steps[i];
        previewStep_->addItem(QString("%1. %2 (%3)").arg(i + 1).arg(st.title, st.instanceId));
    }
    render();
    return ok;
}

bool Player::test(const QString &path, int from, QString *why)
{
    QList<Diagnostic> problems;
    if (!open(path, &problems)) {
        if (why) *why = problems.isEmpty() ? QString("the tutorial cannot be opened") : problems.first().text();
        close();
        return false;
    }
    testing_ = preview_ = true;
    if (start(false, from)) return true;
    if (why) *why = feedbackText_;
    close();
    return false;
}

void Player::endTest()
{
    if (!testing_) return;
    testing_ = preview_ = false;
    const int last = int(session_.lesson().steps.size()) - 1;
    if (testEnded) testEnded(qBound(0, session_.current(), qMax(0, last)));
}

bool Player::validateAgain()
{
    if (!author_ || lessonPath_.isEmpty()) return false;
    const QString path = lessonPath_;
    return openForAuthor(path);
}

bool Player::preview(int index)
{
    if (!author_ || !session_.lesson().valid() || index < 0 || index >= session_.lesson().steps.size()) return false;
    preview_ = true;
    if (!start(false, index)) { preview_ = false; return false; }
    return true;
}

bool Player::open(const QString &path, QList<Diagnostic> *diagnostics)
{
    if (active()) close();
    lessonPath_ = path;
    diagnostics_.clear();
    const auto lesson = load(path, &diagnostics_);
    if (diagnostics) *diagnostics = diagnostics_;
    return present(lesson);
}

void Player::showWhere(const Help::Entry &control)
{
    if (active()) close();
    lessonPath_.clear();
    diagnostics_.clear();
    present(quickLesson(control));
    guide_ = true;
    start();
    // The user asked to be shown, so this may change the workspace and open
    // panels. The window that asked has closed by the next turn.
    QTimer::singleShot(0, this, [this, token = session_.token()] {
        if (guide_ && token == session_.token() && !targetShown(viewedTarget())) revealTarget();
        refresh();
    });
}

bool Player::present(const Lesson &lesson)
{
    endTest();
    author_ = false;
    preview_ = false;
    guide_ = false;
    own_ = onDesign_ = saving_ = restoring_ = ownRefused_ = false;
    ++ownToken_;
    ownManifest_.clear();
    session_ = Session(lesson);
    resumeIndex_ = lesson.valid() ? Session::resumeIndex(lesson, Learn::progress().record(lesson.id)) : -1;
    setFeedback(QString());
    // D-251: the coach card is the default; the dock is the optional Lesson panel.
    presentation_ = appSettings().value("tutorials/presentation", "coach").toString() == "panel"
                        ? "panel" : "coach";
    if (presentationChanged) presentationChanged(presentation_);
    cardOpen_ = true;
    render();
    if (coachMode()) {
        dock_->hide();
        return lesson.valid();
    }
    dock_->show();
    dock_->raise();
    // Sharing the right column, the dock gets at least half its height so the
    // instruction is readable without scrolling.
    if (!dock_->isFloating())
        host_.window->resizeDocks({dock_}, {qMax(dock_->height(), host_.window->height() / 2)}, Qt::Vertical);
    return lesson.valid();
}

QString Player::practiceCopy() const
{
    const auto &l = session_.lesson();
    if (own_ || l.practiceModel.isEmpty()) return QString();
    return QDir::cleanPath(runRoot() + "/" + l.id + "/" + QFileInfo(l.practiceModel).fileName());
}

QString Player::practiceDesignCopy() const
{
    const auto &l = session_.lesson();
    if (own_ || l.practiceDesign.isEmpty()) return QString();
    return QDir::cleanPath(runRoot() + "/" + l.id + "/" + QFileInfo(l.practiceDesign).fileName());
}

namespace {
// A fresh, writable copy of a bundled file in the learner's practice folder.
bool freshCopy(const QString &from, const QString &to)
{
    QDir().mkpath(QFileInfo(to).path());
    QFile::remove(to);
    if (!QFile::copy(from, to)) return false;
    QFile::setPermissions(to, QFile::permissions(to) | QFileDevice::WriteOwner | QFileDevice::WriteUser);
    return true;
}
bool sameFile(const QString &a, const QString &b)
{
    return !a.isEmpty() && !b.isEmpty()
           && QFileInfo(a).absoluteFilePath().compare(QFileInfo(b).absoluteFilePath(), Qt::CaseInsensitive) == 0;
}
bool isApplyStep(const Step *s)
{
    return s && (s->complete == "evolve.appliedDocumentShown" || s->complete == "evolve.appliedPracticeShown");
}
} // namespace

bool Player::start(bool resume, int from, std::optional<RunOn> on)
{
    const auto lesson = session_.lesson();
    if (!lesson.valid() || saving_ || restoring_) return false;
    if (starting) starting();
    const bool resuming = resume && resumeIndex_ >= 0;
    // A resume goes on where the run was, on the user's own model or on a copy.
    const bool ownAllowed = lesson.runsOn.contains("own"), practiceAllowed = lesson.runsOn.contains("practice");
    if (on && !(*on == RunOn::Own ? ownAllowed : practiceAllowed)) return false;   // never the other model unasked
    if (!on) {
        const bool was = resuming && Learn::progress().record(lesson.id).value("runs_on").toString() == "own";
        on = ownAllowed && (was || !practiceAllowed) ? RunOn::Own : RunOn::Practice;
    }
    ownRefused_ = false;
    if (*on == RunOn::Own) return startOwn(resuming, from);
    own_ = onDesign_ = false;
    const QString copy = practiceCopy();
    if (!copy.isEmpty()) {
        const bool live = host_.modelPresent && host_.modelPresent() && host_.loadedModel
                          && QFileInfo(host_.loadedModel()) == QFileInfo(copy);
        // A fresh lesson always starts from a fresh copy; a resume keeps the
        // learner's live practice model when it is still loaded.
        if (!resuming || !live) {
            if (!freshCopy(lesson.practiceModel, copy)) {
                setFeedback("Could not create the practice copy " + QDir::toNativeSeparators(copy) + ".", true);
                render();
                return false;
            }
            if (!host_.openModel || !host_.openModel(copy)) {
                setFeedback("The engine did not take the practice model. Wait until it is ready, then try again.", true);
                render();
                return false;
            }
        }
    }
    return begin(resuming, from);
}

// What both kinds of start share: the lesson's own files, the saved run and the
// first step. Only a practice run opens the practice design.
bool Player::begin(bool resuming, int from)
{
    const auto lesson = session_.lesson();
    // Sample files the learner opens by hand; a resume restores only missing ones.
    for (const auto &file : lesson.practiceFiles) {
        const QString to = QDir::cleanPath(runRoot() + "/" + lesson.id + "/" + file);
        if (resuming && QFileInfo::exists(to)) continue;
        if (!freshCopy(QDir::cleanPath(QFileInfo(lesson.path).path() + "/" + file), to)) {
            setFeedback("Could not create the sample file " + QDir::toNativeSeparators(to) + ".", true);
            render();
            return false;
        }
    }
    // Milestone 4: the practice design opens in Design through the shell's own
    // Open design route, so an unsaved design gets its usual prompt.
    const QString designCopy = practiceDesignCopy();
    if (!designCopy.isEmpty()) {
        const bool open = host_.designPath && sameFile(host_.designPath(), designCopy);
        if (!resuming || !open || !QFileInfo::exists(designCopy)) {
            if (!freshCopy(lesson.practiceDesign, designCopy)) {
                setFeedback("Could not create the practice design " + QDir::toNativeSeparators(designCopy) + ".", true);
                render();
                return false;
            }
            if (!host_.openDesign || !host_.openDesign(designCopy)) {
                setFeedback("The practice design did not open. Your Design document is unchanged.", true);
                render();
                return false;
            }
        }
    }
    const auto saved = Learn::progress().record(lesson.id);
    // The documents earlier steps produced; a resume keeps those still on disk.
    const auto documents = resuming ? saved.value("documents").toObject() : QJsonObject();
    detachedPath_ = documents.value("detached").toString();
    if (!detachedPath_.isEmpty() && !QFileInfo::exists(detachedPath_)) detachedPath_.clear();
    checkedPath_ = documents.value("checked").toString();
    checkedSha_ = documents.value("checkedSha256").toString().toLatin1();
    handoffToken_ = 0;
    dropExercise();
    exercisePath_.clear();
    resumeExercise_ = resuming ? saved.value("exercise").toObject() : QJsonObject();
    session_ = Session(lesson);
    if (resuming) session_.restore(saved);
    if (session_.state() != Session::State::Active) session_.start(qBound(0, from, int(lesson.steps.size()) - 1));
    if (!resumeExercise_.isEmpty()) session_.declineSkip();   // the learner was working on it
    resumeIndex_ = -1;
    setFeedback(QString());
    stepChanged();
    overlay_->show();
    overlay_->raise();
    timer_->start();
    return true;
}

namespace {
QString sentence(QString text)
{
    text = text.trimmed();
    if (!text.isEmpty() && !text.endsWith('.')) text += '.';
    return text;
}
} // namespace

bool Player::startOwn(bool resuming, int from)
{
    askedResume_ = resuming;
    askedFrom_ = from;
    if (session_.lesson().onDesign()) {
        // The Design history is the way back, so nothing has to be saved first.
        QString why;
        own_ = onDesign_ = host_.markDesign && host_.markDesign(&designMark_, &why);
        if (!own_) {
            ownRefused_ = true;
            preview_ = testing_;
            setFeedback("The tutorial did not start on your design: " + sentence(why.isEmpty() ? "Design is not available" : why), true);
            render();
            return false;
        }
        ownInstance_ = host_.modelInstance ? host_.modelInstance() : QString();
        if (begin(resuming, from)) return true;
        own_ = onDesign_ = false;
        return false;
    }
    ownLabel_ = "Before tutorial: " + session_.lesson().title;
    saving_ = true;
    setFeedback(QString());
    auto refused = [this](const QString &why) {
        saving_ = false;
        ownRefused_ = true;
        preview_ = testing_;
        setFeedback("The tutorial did not start, because your model could not be saved: " + sentence(why), true);
        render();
    };
    if (!host_.saveCheckpoint) { refused("checkpoints are not available"); return false; }
    host_.saveCheckpoint(ownLabel_, [this, refused, resuming, from, token = ++ownToken_](bool ok, const QString &text) {
        if (token != ownToken_ || !saving_) return;   // left meanwhile; the checkpoint stays in the list
        if (!ok) { refused(text); return; }
        saving_ = false;
        own_ = true;
        ownManifest_ = text;
        ownName_ = host_.modelName ? host_.modelName() : QString();
        ownInstance_ = host_.modelInstance ? host_.modelInstance() : QString();
        if (!begin(resuming, from)) own_ = false;
    });
    render();
    return true;
}

void Player::startPressed()
{
    // After a refusal on the user's own model, the way on is a practice copy.
    if (ownRefused_ && session_.lesson().runsOn.contains("practice")) start(askedResume_, askedFrom_, RunOn::Practice);
    else if (ownRefused_) start(askedResume_, askedFrom_, RunOn::Own);
    else start(false);
}

QString Player::startText() const
{
    const auto &l = session_.lesson();
    if (!l.runsOn.contains("practice")) return ownRefused_ ? "Try again" : l.onDesign() ? "Start on my open design" : "Start on my open model";
    if (ownRefused_) return "Use a practice copy";
    return !l.practiceDesign.isEmpty() ? "Start with a practice design" : l.practiceModel.isEmpty() ? "Start" : "Start with a practice model";
}

QString Player::busyText() const
{
    return saving_ ? "Saving a checkpoint of your model. The tutorial starts when it is written."
           : restoring_ ? "Putting your model back from its checkpoint." : QString();
}

QString Player::tryCheckpoint(const Step &s) const
{
    return own_ ? QString() : s.tryIt.checkpoint;
}

void Player::closeTo(bool toLearn)
{
    const QString id = next_.isEmpty() ? session_.lesson().id : next_;
    if (testing_) toLearn = false;   // back to the maker, not to Learn
    close();   // it keeps the learner's place
    if (auto back = backToLearn; toLearn && back) back(id);
}

void Player::leave(bool toLearn, const QString &next)
{
    if (restoring_) return;
    next_ = next;
    // An own design that is as it was needs no question.
    if (own_ && active() && !(onDesign_ && !designBack(true).changed)) { askRestore(toLearn, true); return; }
    closeTo(toLearn);
}

void Player::askRestore(bool toLearn, bool leaving)
{
    if (!own_ || restoring_ || host_.window->findChild<QMessageBox *>("coachRestoreDialog")) return;
    const auto back = onDesign_ ? designBack(true) : DesignBack();
    // Redo brings a design's changes back, so the last card's button asks nothing.
    if (onDesign_ && !leaving) { undoOwn(toLearn); return; }
    const bool replaced = host_.modelInstance && host_.modelInstance() != ownInstance_;
    const QString now = host_.modelName ? host_.modelName() : QString();
    auto *box = new QMessageBox(host_.window);
    box->setObjectName("coachRestoreDialog");
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setIcon(QMessageBox::Question);
    box->setTextFormat(Qt::PlainText);
    box->setWindowTitle(leaving ? "Leave the tutorial" : "Put my model back");
    QStringList lines;
    if (onDesign_) {
        box->setText(back.why.isEmpty() ? "Undo the tutorial's changes to your design?" : "Leave the tutorial and keep your design as it is now?");
        lines << (back.why.isEmpty() ? "They are undone all at once. Redo in Design brings them back." : back.why);
        if (replaced) lines << "The model in Evolve stays as it is either way.";
    } else {
        box->setText(leaving ? "Put your model back as it was before the tutorial?" : "Put your model back? The tutorial's changes will be lost.");
        if (leaving) lines << "If you put it back, the tutorial's changes will be lost.";
        if (replaced) lines << "Another model has been loaded since the tutorial began.\nOpen now: " + now + ".\nTo put back: " + ownName_ + ".";
        else lines << "Your model: " + ownName_ + ".";
        lines << "The checkpoint \"" + ownLabel_ + "\" stays in the Checkpoints panel either way.";
    }
    box->setInformativeText(lines.join("\n\n"));
    QPushButton *put = nullptr;
    if (back.why.isEmpty()) {
        put = box->addButton(onDesign_ ? "Undo the tutorial's changes" : "Put my model back", QMessageBox::AcceptRole);
        put->setObjectName("coachRestoreConfirm");
    }
    QPushButton *keep = nullptr;
    if (leaving) {
        keep = box->addButton("Keep the changes", QMessageBox::DestructiveRole);
        keep->setObjectName("coachRestoreKeep");
    }
    auto *cancel = box->addButton("Cancel", QMessageBox::RejectRole);
    cancel->setObjectName("coachRestoreCancel");
    box->setDefaultButton(cancel);
    box->setEscapeButton(cancel);
    connect(box, &QMessageBox::buttonClicked, this, [this, put, keep, toLearn, token = ownToken_](QAbstractButton *b) {
        if (token != ownToken_ || !own_) return;   // another tutorial was opened meanwhile
        if (put && b == put) onDesign_ ? undoOwn(toLearn) : restoreOwn(toLearn);
        else if (keep && b == keep) closeTo(toLearn);
    });
    box->open();
}

DesignBack Player::designBack(bool settle) const
{
    return host_.designBack ? host_.designBack(designMark_, settle) : DesignBack{true, "Design is not available."};
}

void Player::undoOwn(bool toLearn)
{
    QString why;
    if (!host_.undoDesignTo || !host_.undoDesignTo(designMark_, &why)) {
        if (session_.state() == Session::State::Paused) togglePause();
        setFeedback("Your design is unchanged. " + sentence(why), true);
        render();
        refresh();
        return;
    }
    closeTo(toLearn);
    host_.window->statusBar()->showMessage("Your design is back as it was before the tutorial.", 8000);
}

void Player::designHistoryMoved()
{
    if (onOwnDesign() && session_.state() == Session::State::Finished) render();
}

void Player::restoreOwn(bool toLearn)
{
    if (!host_.restoreCheckpoint) return;
    if (session_.state() == Session::State::Paused) togglePause();   // the card tells how it goes
    restoring_ = true;
    setFeedback(QString());
    host_.restoreCheckpoint(ownManifest_, [this, toLearn, token = ++ownToken_](bool ok, const QString &note) {
        if (token != ownToken_ || !restoring_) return;
        restoring_ = false;
        if (!ok) {
            setFeedback("Your model was not put back. " + sentence(note) + " The checkpoint is still in the Checkpoints panel.", true);
            render();
            refresh();
            return;
        }
        closeTo(toLearn);
        host_.window->statusBar()->showMessage("Your model is back as it was before the tutorial.", 8000);
    });
    render();
    refresh();
}

void Player::close()
{
    if (session_.state() == Session::State::Active || session_.state() == Session::State::Paused) saveProgress();
    const bool wasTesting = testing_;
    const int stoppedAt = session_.current(), count = int(session_.lesson().steps.size());
    session_.exit();
    own_ = onDesign_ = saving_ = restoring_ = false;
    ++ownToken_;
    disconnectTarget();
    pending_ = false;
    // The practice document stays open in the Editor: it is the learner's.
    dropExercise();
    timer_->stop();
    settleTimer_->stop();
    overlay_->hide();
    dock_->hide();
    cardOpen_ = false;
    runCommand_.clear();
    runningPill_ = false;
    runTimer_->stop();
    runTick_->stop();
    if (map_) map_->close();
    renderCard();
    if (wasTesting) {
        testing_ = preview_ = false;
        if (testEnded) testEnded(qBound(0, stoppedAt, qMax(0, count - 1)));
    }
}

bool Player::showsOwnPill() const
{
    if (pill_ && pill_->isVisible()) return true;
    return coachMode() && cardOpen_ && session_.state() == Session::State::Active;
}

bool Player::active() const
{
    return session_.state() == Session::State::Active || session_.state() == Session::State::Paused
           || session_.state() == Session::State::Finished;
}

QString Player::feedback() const
{
    return filled(feedbackText_);
}

ValueSource Player::publishedValues(MissingReason *why) const
{
    const QJsonObject state = host_.publishedState ? host_.publishedState() : QJsonObject();
    const ValueSource design = [this](const QString &path) -> std::optional<QString> {
        return host_.designValue ? host_.designValue(path) : std::nullopt;
    };
    // After Retry, the state before the reopened model is published is not a measurement.
    const quint64 generation = host_.stateRevision ? host_.stateRevision() >> 32 : 0;
    if (retryGeneration_ != 0 && generation <= retryGeneration_) {
        if (why) *why = [](const QString &path) {
            return path.startsWith(QLatin1String("design:")) ? designMissing(path)
                                                             : QString("the fresh checkpoint copy has not been published yet");
        };
        return [design](const QString &path) -> std::optional<QString> {
            return path.startsWith(QLatin1String("design:")) ? design(path.mid(7)) : std::nullopt;
        };
    }
    if (why) *why = publishedReason(state);
    return publishedSource(state, design);
}

QString Player::filled(const QString &text) const
{
    if (!hasValues(text)) return text;
    const ValueSource source = publishedValues();
    if (!Qt::mightBeRichText(text)) return fillValues(text, source);
    // A value is never markup.
    return fillValues(text, [&](const QString &path) {
        auto v = source(path);
        if (v) *v = v->toHtmlEscaped();
        return v;
    });
}

bool Player::showsValues() const
{
    const auto *s = session_.viewedStep();
    if (hasValues(feedbackText_)) return true;
    if (!s) return false;
    if (hasValues(s->text) || hasValues(s->success)) return true;
    for (const auto &stop : s->stops)
        if (hasValues(stop.text)) return true;
    return false;
}

void Player::setFeedback(const QString &text, bool error)
{
    feedbackText_ = text;
    feedbackError_ = error;
}

void Player::saveProgress()
{
    const auto &l = session_.lesson();
    if (!l.valid() || preview_ || guide_) return;   // these leave the learner's progress alone
    auto record = session_.progress();
    const auto snapshot = exerciseSnapshot();
    if (!snapshot.isEmpty()) record.insert("exercise", snapshot);
    QJsonObject documents;
    if (!detachedPath_.isEmpty()) documents.insert("detached", detachedPath_);
    if (!checkedPath_.isEmpty()) {
        documents.insert("checked", checkedPath_);
        documents.insert("checkedSha256", QString::fromLatin1(checkedSha_));
    }
    if (!documents.isEmpty()) record.insert("documents", documents);
    if (own_) record.insert("runs_on", "own");   // D-297 Task 21: Resume goes on there
    record.insert("saved_at", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));   // D-297 Task 13
    Learn::progress().save(l.id, record);
}

void Player::stepChanged()
{
    tryChecked_ = tryPassed_ = retried_ = false;
    tryResults_.clear();
    tryNote_.clear();
    seen_.clear();
    retryGeneration_ = 0;
    quizPassed_ = quizError_ = false;
    quizText_.clear();
    pending_ = false;
    handoffToken_ = 0;
    revealFailed_.clear();
    resetPractice();
    // An author's preview and a quick guide show every step.
    skipOffer_ = preview_ || guide_ ? 0 : session_.skippable([](const QString &skill) { return Learn::progress().knows(skill); });
    if (skipOffer_) dropExercise();   // its practice copy opens on Do it anyway
    else prepareExercise();
    saveProgress();
    connectTarget();
    render();
    refresh();
}

bool Player::completeStep(const QString &event, quint64 token)
{
    const int step = session_.current();
    if (!session_.event(event, token)) return false;
    if (stepCompleted) stepCompleted(step, event);
    if (!preview_)
        for (const auto &skill : Learn::earnedSkills(session_, step))
            Learn::progress().learn(skill, session_.lesson().id);
    return true;
}

QString Player::skipText() const
{
    return skipOffer_ == 1 ? QString("You already know this.") : QString("You already know this. Skip passes %1 steps.").arg(skipOffer_);
}

const Learn::Entry *Player::nextLesson() const
{
    if (preview_ || session_.state() != Session::State::Finished) return nullptr;
    return Learn::bundled().after(session_.lesson().id, Learn::progress().finishedIds());
}

bool Player::skipKnown()
{
    if (!skipOffer_ || !session_.skip(skipOffer_)) return false;
    if (session_.state() == Session::State::Finished)
        for (const auto &skill : Learn::earnedSkills(session_, session_.current()))
            Learn::progress().learn(skill, session_.lesson().id);
    setFeedback(QString());
    stepChanged();
    return true;
}

bool Player::doAnyway()
{
    if (!skipOffer_) return false;
    session_.declineSkip();
    skipOffer_ = 0;
    prepareExercise();
    render();
    refresh();
    return true;
}

void Player::fire(const QString &event, quint64 token)
{
    if (eventSeen) eventSeen(event);
    const auto *before = session_.currentStep();
    const QString success = before ? before->success : QString();
    if (!completeStep(event, token)) return;
    setFeedback(success);
    stepChanged();
}

bool Player::continueStep()
{
    if (guide_) { close(); return true; }   // nothing to recap
    const auto *before = session_.currentStep();
    const QString success = before ? before->success : QString();
    // A prediction completes on Continue once a run matched it.
    if (before && before->complete == "prediction.explained") {
        if (session_.state() != Session::State::Active || session_.reviewing() || !predictionPassed_) return false;
        if (!completeStep("prediction.explained", session_.token())) return false;
        setFeedback(success);
        stepChanged();
        return true;
    }
    // An exercise completes on the learner's Continue after a passing check.
    if (before && before->complete == "exercise.passed") {
        if (session_.state() != Session::State::Active || session_.reviewing()) return false;
        if (!passed_ || !exercise_ || !exercise_->alive()) return false;
        if (!completeStep("exercise.passed", session_.token())) return false;
        setFeedback(success);
        stepChanged();
        return true;
    }
    // Format version 2: a tour moves one stop per Next and finishes on its
    // last; a quiz completes on Next after a correct answer.
    if (before && before->complete == "tour.finished") {
        if (session_.state() != Session::State::Active || session_.reviewing()) return false;
        if (session_.nextStop()) {
            render();
            refresh();
            return true;
        }
        if (!completeStep("tour.finished", session_.token())) return false;
        setFeedback(success);
        stepChanged();
        return true;
    }
    if (before && before->complete == "try.passed") {
        if (session_.state() != Session::State::Active || session_.reviewing() || !tryPassed_) return false;
        if (!completeStep("try.passed", session_.token())) return false;
        setFeedback(success);
        stepChanged();
        return true;
    }
    if (before && before->complete == "quiz.passed") {
        if (session_.state() != Session::State::Active || session_.reviewing() || !quizPassed_) return false;
        if (!completeStep("quiz.passed", session_.token())) return false;
        setFeedback(success);
        stepChanged();
        return true;
    }
    if (!before || before->complete != "continue" || session_.reviewing()
        || !completeStep("continue", session_.token())) return false;
    setFeedback(success);
    stepChanged();
    return true;
}

bool Player::previousStop()
{
    if (!session_.previousStop()) return false;
    render();
    refresh();
    return true;
}

QString Player::viewedTarget() const
{
    const auto *s = session_.viewedStep();
    if (!s) return QString();
    // A tour rings its current stop; a review of a tour shows its first.
    if (!s->stops.isEmpty()) return s->stops.value(session_.reviewing() ? 0 : session_.stop()).target;
    // A hotspot quiz rings the target its regions belong to.
    if (s->target.isEmpty() && s->quiz.type == "hotspot") return s->quiz.hotspotTarget;
    return s->target;
}

bool Player::hotspotClick(const QPoint &windowPos)
{
    const auto *s = session_.currentStep();
    if (session_.state() != Session::State::Active || session_.reviewing() || !s || s->quiz.type != "hotspot" || quizPassed_)
        return false;
    // The view answers which region the pixel shows; nothing is selected or sent.
    lastRegion_ = host_.regionAt ? host_.regionAt(s->quiz.hotspotTarget, windowPos) : QString("none");
    const auto r = checkQuiz(s->quiz, {}, QString(), lastRegion_);
    session_.noteAttempt();
    quizPassed_ = r.correct;
    quizError_ = !r.correct;
    quizText_ = r.correct ? "<b>Correct.</b> " + r.feedback.toHtmlEscaped() : r.feedback.toHtmlEscaped();
    saveProgress();
    render();
    refresh();
    return true;
}

QList<Annotation> Player::viewedAnnotations() const
{
    const auto *s = session_.viewedStep();
    if (!s) return {};
    if (!s->stops.isEmpty()) return s->stops.value(session_.reviewing() ? 0 : session_.stop()).annotations;
    return s->annotations;
}

bool Player::checkQuizAnswer()
{
    const auto *s = session_.currentStep();
    if (session_.state() != Session::State::Active || session_.reviewing() || !s || !s->quiz.present() || quizPassed_)
        return false;
    if (s->quiz.type == "hotspot") return false;   // answered by a click on the target
    auto *view = static_cast<QuizView *>((coachMode() ? actQuiz_ : dockQuiz_).data());
    if (!view) return false;
    int focus = -1;
    const auto r = s->quiz.type == "blank" ? checkCardBlanks(s->quiz, view->answers(), &focus)
                                           : checkQuiz(s->quiz, view->chosen(), view->numeric(), QString());
    if (focus >= 0) view->focusBlank(focus);
    session_.noteAttempt();
    quizPassed_ = r.correct;
    quizError_ = !r.correct;
    if (r.correct) {
        quizText_ = "<b>Correct.</b> " + r.feedback.toHtmlEscaped();
        view->setLocked(true);
    } else {
        QString why = r.feedback.toHtmlEscaped();
        if (!why.contains("Try again") && !why.startsWith("Choose") && !why.startsWith("Enter") && !why.contains(" is empty")
            && !why.contains("needs a whole number"))
            why += " Try again.";
        quizText_ = why;
    }
    saveProgress();
    render();
    return true;
}

void Player::renderPanelQuiz(const Step *c)
{
    const bool quiz = c && c->quiz.present() && c->quiz.type != "hotspot" && !coachMode();
    quizBox_->setVisible(quiz);
    if (!quiz) return;
    if (!dockQuiz_ || dockQuizToken_ != session_.token()) {
        delete dockQuiz_;
        auto *view = new QuizView(c->quiz);
        view->onSubmit = [this] { checkQuizAnswer(); };
        static_cast<QVBoxLayout *>(quizBox_->layout())->insertWidget(0, view);
        dockQuiz_ = view;
        dockQuizToken_ = session_.token();
    }
    quizCheck_->setVisible(!quizPassed_);
    quizLabel_->setVisible(!quizText_.isEmpty());
    quizLabel_->setText((quizPassed_ ? QString::fromUtf8("\u2713 ") : QString::fromUtf8("\u26A0 ")) + quizText_);
}

bool Player::showHint()
{
    if (!session_.nextHint()) return false;
    saveProgress();
    render();
    return true;
}

bool Player::showSolution()
{
    if (!session_.revealSolution()) return false;
    saveProgress();
    render();
    return true;
}

bool Player::togglePause()
{
    const bool ok = session_.state() == Session::State::Paused ? session_.resume() : session_.pause();
    if (!ok) return false;
    pending_ = false;
    handoffToken_ = 0;   // an Apply begun before the pause completes nothing
    if (session_.state() == Session::State::Paused && checkRunning())
        cancelCheck("The check stopped when you paused. Check again after you resume.");
    if (session_.state() == Session::State::Active) connectTarget();
    else disconnectTarget();
    saveProgress();
    render();
    refresh();
    return true;
}

bool Player::reviewStep(int index)
{
    if (!session_.review(index)) return false;
    render();
    refresh();
    return true;
}

void Player::returnToCurrent()
{
    session_.returnToCurrent();
    render();
    refresh();
}

void Player::keepDockShown()
{
    if (coachMode()) return;   // the Lesson panel stays hidden while the coach presents
    if (active() && dock_ && !dock_->isVisible()) {
        dock_->show();
        dock_->raise();
    }
}

void Player::workspaceShown(const QString &name)
{
    keepDockShown();
    fire("workspace." + name, session_.token());
    if (active()) {
        render();
        refresh();
    }
}

void Player::commandSent(const QString &origin, const QString &command)
{
    if (restoring_) return;   // putting the model back is no step of the lesson
    // D-251: a command the learner sent during an active step that is still
    // running after 600 ms collapses the card to the running pill.
    if (session_.state() == Session::State::Active) {
        runCommand_ = command;
        runToken_ = session_.token();
        runStart_ = clock_.elapsed();
        runProgress_.reset();
        runTimer_->start();
    }
    const auto *s = session_.currentStep();
    if (session_.state() != Session::State::Active || !s) return;
    const bool predicting = s->predict.present(), challenging = s->challenge.present();
    if (!s->complete.startsWith("engine.") && s->complete != "model.loaded" && !predicting && !challenging) return;
    // The step's prerequisite is confirmed when the learner acts, not assumed.
    if (s->requiresModel && host_.modelPresent && !host_.modelPresent()) return;
    if (predicting) {
        if (predictionPassed_) return;
        const Observed o = classifyCommand(origin, command);
        const bool counts = o.event == s->predict.run || s->predict.run == "engine.commandSucceeded"
                            || (s->predict.run == "engine.runSucceeded" && o.event == "engine.runSucceeded");
        if (!counts) return;
        if (predicted_.isEmpty()) {
            // The run does not count until the prediction is recorded.
            predictionText_ = "That run does not count yet: record your prediction first, then run again.";
            predictionError_ = true;
            render();
            return;
        }
        // The value before the run: the snapshot published now (D-003).
        before_ = host_.publishedState ? stateValue(host_.publishedState(), s->predict.value) : QString();
        beforeRevision_ = host_.stateRevision ? host_.stateRevision() : 0;
        after_.clear();
        awaitingAfter_ = 0;
    }
    pending_ = true;
    pendingToken_ = session_.token();
    pendingOrigin_ = origin;
    pendingCommand_ = command;
}

void Player::commandFinished(const QString &outcome)
{
    // Format version 2: the outcomes a try step's event criteria read. Only a
    // command sent during this step counts (its token), and only a success.
    if (!runCommand_.isEmpty() && outcome == "ok" && runToken_ == session_.token() && session_.state() == Session::State::Active) {
        seen_ << outcomesOf(runCommand_);
        if (eventSeen) {
            // The outcomes of a step that waits for none of them, such as a try step.
            const QString event = classifyCommand(QString(), runCommand_).event;
            eventSeen("engine.commandSucceeded");
            if (event != "engine.commandSucceeded") eventSeen(event);
        }
    }
    if (!runCommand_.isEmpty() || runningPill_) {
        runCommand_.clear();
        runTimer_->stop();
        runTick_->stop();
        if (runningPill_) {
            runningPill_ = false;
            render();   // the card returns on the completion
        }
    }
    if (!pending_) return;
    pending_ = false;
    if (pendingToken_ != session_.token()) return;   // a late reply for another step
    if (outcome != "ok") {
        setFeedback("The engine reported \"" + outcome + "\". This step is still open. "
                    "Read the console message, then try again.", true);
        render();
        return;
    }
    const auto token = pendingToken_;
    const auto *s = session_.currentStep();
    if (s && s->predict.present()) {
        // Compare once the snapshot after this run is published; it normally
        // precedes command_finished, otherwise the next one is awaited.
        awaitingAfter_ = token;
        if (host_.stateRevision && host_.stateRevision() != beforeRevision_) judgeRun();
        else render();
        return;
    }
    if (s && s->challenge.present()) {
        Observed o = classifyCommand(pendingOrigin_, pendingCommand_);
        // "A fresh cube": a load counts only for this lesson's practice copy.
        if (o.event == "model.loaded" && !practiceCopy().isEmpty()) {
            static const QRegularExpression quoted("\"([^\"]+)\"");
            const auto m = quoted.match(pendingCommand_);
            const QString loaded = m.hasMatch() ? m.captured(1) : pendingCommand_.trimmed();
            if (!sameFile(loaded, practiceCopy())) {
                challengeNote_ = "That loaded " + QFileInfo(loaded).fileName() + ", not this lesson's practice copy "
                                 + QFileInfo(practiceCopy()).fileName() + ".";
                o.event = "engine.commandSucceeded";
            }
        }
        const QString note = advanceChallenge(s->challenge, challenge_, o);
        if (!note.isEmpty()) challengeNote_ = note;
        if (challengeDone(s->challenge, challenge_)) { fire("challenge.completed", token); return; }
        saveProgress();
        render();
        return;
    }
    QStringList fired = {"engine.commandSucceeded"};
    if (isStepCommand(pendingOrigin_, pendingCommand_)) fired << "engine.stepSucceeded";
    if (isRunCommand(pendingOrigin_, pendingCommand_)) fired << "engine.runSucceeded";
    if (isLoadCommand(pendingOrigin_, pendingCommand_)) fired << "model.loaded";
    if (classifyCommand(pendingOrigin_, pendingCommand_).event == "engine.refineSucceeded") fired << "engine.refineSucceeded";
    for (const auto &e : fired) fire(e, token);
}

void Player::documentDetached(const QString &designPath, const QByteArray &source, bool opened)
{
    const auto *s = session_.currentStep();
    if (session_.state() != Session::State::Active || !s || s->complete != "design.detachedDocumentOpened") return;
    // Match the document to this lesson's design and to this request; the
    // button alone completes nothing (plan, "Guided action").
    const QString copy = practiceDesignCopy();
    if (!own_ && !sameFile(designPath, copy)) {   // on the user's own design, that design is the lesson's
        setFeedback("Detach opened the source of "
                        + (designPath.isEmpty() ? QString("an unsaved design") : QFileInfo(designPath).fileName())
                        + ", not this lesson's practice design " + QFileInfo(copy).fileName()
                        + ". Open the practice design in Design, then choose Detach again.", true);
        render();
        return;
    }
    if (!opened || source.isEmpty()) {
        setFeedback("Detach did not open the generated source in the Editor. Read the Study panel's message, then try again.", true);
        render();
        return;
    }
    // The bytes Detach opened are kept beside the practice design: the next
    // exercise is built from them, even after a restart.
    const QString folder = QDir::cleanPath(runRoot() + "/" + session_.lesson().id + "/detached");
    QDir().mkpath(folder);
    const QString path = folder + "/" + (own_ && designPath.isEmpty() ? QString("design") : QFileInfo(own_ ? designPath : copy).completeBaseName()) + ".fe";
    QString problem;
    if (!AtomicWrite::replace(path, source, &problem)) {
        setFeedback("Could not keep the detached source in " + QDir::toNativeSeparators(folder) + ".", true);
        render();
        return;
    }
    detachedPath_ = path;
    fire("design.detachedDocumentOpened", session_.token());
}

void Player::handoffBegan(const QString &, const QString &)
{
    const auto *s = session_.currentStep();
    handoffToken_ = session_.state() == Session::State::Active && isApplyStep(s) ? session_.token() : 0;
}

void Player::handoffApplied(const QString &, const QString &path, const QByteArray &hash)
{
    const auto *s = session_.currentStep();
    const quint64 token = handoffToken_;
    handoffToken_ = 0;
    // Only an Apply the learner began during this step, while it is active.
    if (session_.state() != Session::State::Active || !isApplyStep(s) || token == 0 || token != session_.token()) return;
    if (s->complete == "evolve.appliedPracticeShown") {
        const QString name = QFileInfo(checkedPath_).fileName();
        if (!sameFile(path, checkedPath_)) {
            setFeedback("Evolve now runs " + QFileInfo(path).fileName() + ", which is not your practice copy " + name
                            + ". Select " + name + " in the Editor and choose Apply and open Evolve again.", true);
            render();
            return;
        }
        if (hash.isEmpty() || hash.toLower() != checkedSha_.toLower()) {
            setFeedback(name + " changed after your check passed, so this load is not the source you checked. "
                               "Undo the change, or check it again, then Apply.", true);
            render();
            return;
        }
    }
    fire(s->complete, token);
}

void Player::handoffEnded(const QString &message)
{
    const auto *s = session_.currentStep();
    const quint64 token = handoffToken_;
    handoffToken_ = 0;
    if (session_.state() != Session::State::Active || !isApplyStep(s) || token == 0 || token != session_.token()) return;
    setFeedback(message + " This step is still open. Fix the cause, then choose Apply and open Evolve again.", true);
    render();
}

void Player::connectTarget()
{
    const auto *s = session_.currentStep();
    const quint64 token = session_.token();
    const bool active = session_.state() == Session::State::Active && s;
    if (active && s->complete == "target.changed") {
        const QPointer<TargetWatch> before = connectedToken_ == token ? watch_ : nullptr;
        for (const auto &c : std::as_const(targetConnections_)) QObject::disconnect(c);
        targetConnections_.clear();
        connectedTarget_ = nullptr;
        watch_ = nullptr;
        connectedToken_ = token;
        auto changed = [this, token] { fire("target.changed", token); };
        const QString target = s->target;
        auto *field = targetControl(target);
        if (TargetWatch::supports(field)) {
            watch_ = new TargetWatch(field, [this, target] { return targetControl(target); }, changed, this, before);
            connectedTarget_ = field;
        }
        // A tick command also has a menu item and a shortcut.
        if (const auto *e = Help::find(controlTarget(target)))
            for (auto *a : Help::findActions(host_.window, *e))
                if (a->isCheckable()) {
                    targetConnections_ << connect(a, &QAction::triggered, this, changed);
                    if (!connectedTarget_) connectedTarget_ = a;
                }
        // Later: this may run inside the old watch's own signal.
        if (before) before->deleteLater();
        return;
    }
    disconnectTarget();
    if (!active || s->complete != "target.activated") return;
    if (const auto *e = Help::find(controlTarget(s->target))) {
        // The button and every action of the command; the first one to fire
        // moves the lesson on, and the token refuses the rest.
        auto activated = [this, token] { fire("target.activated", token); };
        QList<QAction *> actions = Help::findActions(host_.window, *e);
        auto *control = targetControl(s->target);
        if (auto *t = qobject_cast<QToolButton *>(control); t && t->defaultAction() && !actions.contains(t->defaultAction()))
            actions << t->defaultAction();
        for (auto *a : std::as_const(actions)) {
            targetConnections_ << connect(a, &QAction::triggered, this, activated);
            connectedTarget_ = a;
        }
        if (auto *b = qobject_cast<QAbstractButton *>(control)) {
            targetConnections_ << connect(b, &QAbstractButton::clicked, this, activated);
            connectedTarget_ = b;
        }
        connectedToken_ = token;
        return;
    }
    const auto *info = findTarget(s->target);
    if (!info) return;
    if (auto *a = host_.window->findChild<QAction *>(info->objectName)) {
        targetConnections_ << connect(a, &QAction::triggered, this, [this, token] { fire("target.activated", token); });
        connectedTarget_ = a;
    } else if (auto *b = host_.window->findChild<QAbstractButton *>(info->objectName)) {
        targetConnections_ << connect(b, &QAbstractButton::clicked, this, [this, token] { fire("target.activated", token); });
        connectedTarget_ = b;
    }
    connectedToken_ = token;
}

void Player::disconnectTarget()
{
    for (const auto &c : std::as_const(targetConnections_)) QObject::disconnect(c);
    targetConnections_.clear();
    connectedTarget_ = nullptr;
    if (watch_) watch_->deleteLater();   // this may run inside its signal
    watch_ = nullptr;
}

QWidget *Player::targetControl(const QString &targetId) const
{
    if (const QString id = controlTarget(targetId); !id.isEmpty()) return Help::locate(host_.window, QString(), id).widget;
    if (parameterisedTarget(targetId)) return resolveParameterised(targetId, true);
    const auto *info = findTarget(targetId);
    QWidget *fallback = nullptr;
    if (!info) return nullptr;
    if (auto *c = Coach::namedTarget(host_.window, info->objectName, false, &fallback)) return c;
    return fallback;
}

QString Player::targetLabel(const QString &targetId) const
{
    if (const auto *e = Help::find(controlTarget(targetId))) return e->title;
    const auto *info = findTarget(targetId);
    return info ? info->label : QString();
}

QString Player::practiceDocument() const
{
    // The lesson's practice document: the current exercise copy, else the
    // last checked one (a later step may point at a line of it).
    if (!exercisePath_.isEmpty() && QFileInfo::exists(exercisePath_)) return exercisePath_;
    return checkedPath_;
}

QWidget *Player::resolveParameterised(const QString &targetId, bool includeScrolled) const
{
    const QString key = targetParameter(targetId);
    auto *w = host_.window;
    auto shown = [&](QWidget *c) {
        return c && c->isVisible() && c->window() == w && (includeScrolled || !c->visibleRegion().isEmpty());
    };
    if (targetId.startsWith(QLatin1String("design.parameter:"))) {
        // The Properties field of the selected design parameter (designpanel.cpp).
        for (auto *c : w->findChildren<QWidget *>("designParameter_" + key))
            if (shown(c)) return c;
        return nullptr;
    }
    if (targetId.startsWith(QLatin1String("evolve.inspector:"))) {
        // A row by its caption ("Total energy"), a published parameter's field
        // ("aa") or a row object name ("stateEnergy").
        auto *dock = w->findChild<QDockWidget *>("inspector");
        QWidget *root = dock ? static_cast<QWidget *>(dock) : w;
        for (auto *c : root->findChildren<QWidget *>()) {
            if (shown(c) && Coach::inspectorTarget(c,key)) return c;
        }
        return nullptr;
    }
    if (targetId.startsWith(QLatin1String("editor.line:"))) {
        auto *editor = host_.editorFor ? host_.editorFor(practiceDocument()) : nullptr;
        return editor && shown(editor->viewport()) ? editor->viewport() : nullptr;
    }
    return nullptr;
}

QWidget *Player::resolve(const QString &targetId, QAction **actionOut) const
{
    if (actionOut) *actionOut = nullptr;
    if (parameterisedTarget(targetId)) return resolveParameterised(targetId);
    if (!controlTarget(targetId).isEmpty()) {
        auto *c = targetControl(targetId);
        if (c && c->isVisible() && c->window() == host_.window) return c;
        // A narrow ribbon folds a group into one button: that is where the command is then.
        if (auto *tool = qobject_cast<QToolButton *>(c); tool && tool->defaultAction())
            for (auto *b : host_.window->findChildren<QToolButton *>(QRegularExpression("^ribbonCollapsed_")))
                if (b->isVisible() && b->menu() && b->menu()->actions().contains(tool->defaultAction())) return b;
        return nullptr;
    }
    if (!blankTarget(targetId).isEmpty())
        return exercise_ && exercise_->alive() && exercise_->viewport() && exercise_->viewport()->isVisible()
                   ? exercise_->viewport() : nullptr;
    const auto *info = findTarget(targetId);
    if (!info) return nullptr;
    auto *w = host_.window;
    // isVisible() also holds for a control in a covered dock tab, and a panel
    // rebuild can leave a twin for a moment: prefer one that is exposed.
    QWidget *fallback = nullptr;
    if (auto *c=Coach::namedTarget(w,info->objectName,true,&fallback)) return c;
    if (fallback) return fallback;
    for (auto *a : w->findChildren<QAction *>(info->objectName)) {
        if (actionOut) *actionOut = a;
        for (auto *o : a->associatedObjects()) {
            if (auto *bar = qobject_cast<QToolBar *>(o)) {
                if (auto *b = bar->widgetForAction(a); b && b->isVisible() && b->window() == w) return b;
            } else if (auto *ow = qobject_cast<QWidget *>(o); ow && !qobject_cast<QMenu *>(ow)
                       && ow->isVisible() && ow->window() == w
                       && (ow->objectName() == info->objectName || qobject_cast<QToolBar *>(ow->parentWidget()))) {
                // The second case is an own button in a toolbar, as Stop has (D-310).
                return ow;
            }
        }
    }
    return nullptr;
}

bool Player::needsTargetReveal(const QString &targetId) const
{
    // A blank can scroll away while the learner fills another slot in the
    // same document. Keep Check answer available in that document.
    return !targetId.isEmpty() && (blankTarget(targetId).isEmpty() || !resolve(targetId));
}

QRect Player::targetRect(const QString &targetId) const
{
    if (const QString feature = featureTarget(targetId); !feature.isEmpty()) {
        // The Design view projects a visible point of the feature and checks
        // that its own pick hits the same feature there, so a pin follows the
        // camera, the window and the design and withdraws when it is hidden.
        const QRect r = host_.featureRect ? host_.featureRect(feature) : QRect();
        return r.isValid() && host_.window->rect().intersects(r) ? r : QRect();
    }
    if (const QString blank = blankTarget(targetId); !blank.isEmpty()) {
        // A tracked text range: recomputed from the document on every
        // refresh, so it follows edits, scrolling, wrapping and zoom.
        auto *vp = resolve(targetId);
        if (!vp) return QRect();
        const QRect r = exercise_->rect(exercise_->exercise().indexOf(blank));
        const QRect shown = r.intersected(vp->visibleRegion().boundingRect());
        if (shown.isEmpty()) return QRect();
        return QRect(vp->mapTo(host_.window, shown.topLeft()), shown.size());
    }
    if (targetId.startsWith(QLatin1String("editor.line:"))) {
        // Line N of the practice document, recomputed on every refresh so it
        // follows scrolling, wrapping and zoom (as a blank's range does).
        auto *vp = resolve(targetId);
        auto *editor = vp ? dynamic_cast<Ide::FeEditor *>(vp->parentWidget()) : nullptr;
        if (!editor) return QRect();
        const long line = targetParameter(targetId).toLong() - 1;
        if (line >= editor->SendScintilla(QsciScintillaBase::SCI_GETLINECOUNT)) return QRect();
        const long pos = editor->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMLINE, (unsigned long)line);
        const int y = int(editor->SendScintilla(QsciScintillaBase::SCI_POINTYFROMPOSITION, 0UL, pos));
        const int h = int(editor->SendScintilla(QsciScintillaBase::SCI_TEXTHEIGHT, (unsigned long)line));
        const QRect box = QRect(0, y, vp->width(), h).intersected(vp->visibleRegion().boundingRect());
        if (box.isEmpty()) return QRect();
        return QRect(vp->mapTo(host_.window, box.topLeft()), box.size());
    }
    auto *c = resolve(targetId);
    if (!c) return QRect();
    const QRect visible = c->visibleRegion().boundingRect();
    if (visible.isEmpty()) return QRect();
    // The visible region leaves out opaque children, so a dock filled by its panel
    // would shrink to its title bar and the card would cover the panel.
    if (qobject_cast<QDockWidget *>(c)) return QRect(c->mapTo(host_.window, QPoint()), c->size()).intersected(host_.window->rect());
    return QRect(c->mapTo(host_.window, visible.topLeft()), visible.size());
}

void Player::revealTarget()
{
    const auto *s = session_.viewedStep();
    if (!s || viewedTarget().isEmpty()) return;
    // Annotation targets in a closed or tabbed panel come forward first, so
    // the primary target's panel is the one left on top.
    for (const auto &a : s->annotations) {
        if (a.target == s->target || !targetRect(a.target).isNull()) continue;
        if (!controlTarget(a.target).isEmpty()) {
            for (QWidget *p = targetControl(a.target); p; p = p->parentWidget())
                if (auto *d = qobject_cast<QDockWidget *>(p)) { d->show(); d->raise(); break; }
            continue;
        }
        const auto *info = findTarget(a.target);
        if (!info || !info->dock.isEmpty()) continue;
        for (auto *c : host_.window->findChildren<QWidget *>(info->objectName))
            for (QWidget *p = c; p; p = p->parentWidget())
                if (auto *d = qobject_cast<QDockWidget *>(p)) { d->show(); d->raise(); break; }
    }
    if (!s->workspace.isEmpty() && host_.workspace && host_.workspace() != s->workspace)
        host_.selectWorkspace(s->workspace);
    if (const QString blank = blankTarget(s->target); !blank.isEmpty()) {
        if (exercise_ && exercise_->alive() && host_.openDocument) {
            host_.openDocument(exercisePath_, nullptr);   // brings its tab forward
            exercise_->select(exercise_->exercise().indexOf(blank));
        }
        return;
    }
    if (const QString t = viewedTarget(); !controlTarget(t).isEmpty()) {
        revealControl(t);
        return;
    }
    // Format version 2: a target with a parameter is raised with its panel
    // (Properties may share a tabbed column with another panel).
    if (const QString t = viewedTarget(); parameterisedTarget(t)) {
        const QString key = targetParameter(t);
        const QString name = t.startsWith(QLatin1String("design.parameter:")) ? "designParameter_" + key
                             : t.startsWith(QLatin1String("evolve.inspector:")) ? QString("inspector") : QString();
        if (t.startsWith(QLatin1String("editor.line:"))) {
            if (host_.openDocument && !practiceDocument().isEmpty()) host_.openDocument(practiceDocument(), nullptr);
            // Scroll the line into view, a third from the top; the caret and
            // the text stay as the learner left them.
            if (auto *editor = host_.editorFor ? host_.editorFor(practiceDocument()) : nullptr) {
                using SB = QsciScintillaBase;
                const long line = qMax(0L, targetParameter(t).toLong() - 1);
                const long shown = editor->SendScintilla(SB::SCI_VISIBLEFROMDOCLINE, (unsigned long)line);
                const long rows = editor->SendScintilla(SB::SCI_LINESONSCREEN);
                editor->SendScintilla(SB::SCI_SETFIRSTVISIBLELINE, (unsigned long)qMax(0L, shown - rows / 3));
            }
            return;
        }
        for (auto *c : host_.window->findChildren<QWidget *>(name))
            for (QWidget *p = c; p; p = p->parentWidget())
                if (auto *d = qobject_cast<QDockWidget *>(p)) {
                    if (host_.revealDock) host_.revealDock(d);
                    else { d->show(); d->raise(); }
                    break;
                }
        // Only an explicit Show target may open a collapsed section.
        if (t.startsWith(QLatin1String("evolve.inspector:")))
            if (auto *dock=host_.window->findChild<QDockWidget *>("inspector"))
                for (auto *field:dock->findChildren<QWidget *>()) {
                    if (!Coach::inspectorTarget(field,key)) continue;
                    for (auto *p=field->parentWidget(); p && p!=dock; p=p->parentWidget())
                        for (auto *toggle:p->findChildren<QToolButton *>(QString(),Qt::FindDirectChildrenOnly))
                            if (toggle->property("inspectorSection").toBool()) toggle->setChecked(true);
                    break;
                }
        // The dock can rebuild its rows when raised. Scroll the current row
        // into view after that update, if the learner is still on this target.
        QTimer::singleShot(0, this, [this, t, token = session_.token()] {
            if (token != session_.token() || t != viewedTarget()) return;
            if (auto *c = resolveParameterised(t, true)) scrollIntoView(c);
            refresh();
        });
        return;
    }
    const auto *info = findTarget(viewedTarget());
    if (!info) return;
    QWidget *c = host_.window->findChild<QWidget *>(info->objectName);
    if (info->objectName == "ideProjectTree" || info->objectName == "ideBottom")
        for (auto *parent = c; parent; parent = parent->parentWidget())
            if (auto *workspace = dynamic_cast<Ide::EditorWorkspace *>(parent)) {
                workspace->revealPanel(info->objectName);
                break;
            }
    // A control its panel builds only while shown: open that panel.
    if (!info->dock.isEmpty() && (!c || !c->isVisible() || c->visibleRegion().isEmpty()))
        if (auto *d = host_.window->findChild<QDockWidget *>(info->dock)) {
            if (host_.revealDock) host_.revealDock(d);
            else { d->show(); d->raise(); }
            // Showing a panel can switch the ribbon task, which raises another
            // tab of the same group; bring this one forward again once it settles.
            QPointer<QDockWidget> dock(d);
            const QString name = info->objectName;
            QTimer::singleShot(0, this, [this, dock, name] {
                if (!dock) return;
                dock->raise();
                if (host_.revealDock) host_.revealDock(dock);
                // The panel is rebuilt: scroll the fresh control into view.
                QTimer::singleShot(0, this, [this, dock, name] {
                    if (!dock) return;
                    if (auto *c = dock->findChild<QWidget *>(name)) scrollIntoView(c);
                    refresh();
                });
            });
            return;
        }
    if (!c)
        if (auto *a = host_.window->findChild<QAction *>(info->objectName))
            for (auto *o : a->associatedObjects())
                if (auto *bar = qobject_cast<QToolBar *>(o)) { c = bar; break; }
    for (QWidget *p = c; p; p = p->parentWidget()) {
        if (auto *d = qobject_cast<QDockWidget *>(p)) {
            if (host_.revealDock) host_.revealDock(d);
            else { d->show(); d->raise(); }
            break;   // the dock may rebuild its contents; `p` is not used again
        }
        if (auto *bar = qobject_cast<QToolBar *>(p)) bar->show();
    }
    if (c && info->dock.isEmpty()) scrollIntoView(c);
}

void Player::revealControl(const QString &targetId)
{
    const auto *e = Help::find(controlTarget(targetId));
    if (e && host_.showControl) host_.showControl(e->object);
    QWidget *c = targetControl(targetId);
    if (!c) {
        if (e && Help::locate(host_.window, QString(), e->id).menuOnly) revealFailed_ = targetId;   // no panel has it
        else if (e && (e->workspace == "design" || e->workspace == "research")) seekDesignPanel(targetId, 0, session_.token());
        else revealFailed_ = targetId;
        return;
    }
    QPointer<QDockWidget> dock;
    for (QWidget *p = c; p && !dock; p = p->parentWidget()) {
        if (auto *bar = qobject_cast<QToolBar *>(p)) bar->show();
        dock = qobject_cast<QDockWidget *>(p);
    }
    auto raise = [this, dock] {
        if (!dock) return;
        if (host_.revealDock) host_.revealDock(dock);
        else { dock->show(); dock->raise(); }
    };
    raise();
    // Showing a panel can rebuild it, and can switch the ribbon task, which
    // raises another panel: look the control up again after each step.
    QTimer::singleShot(0, this, [this, targetId, raise, token = session_.token()] {
        if (token != session_.token() || targetId != viewedTarget()) return;
        raise();
        QWidget *c = targetControl(targetId);
        for (QWidget *p = c; p && !p->isWindow(); p = p->parentWidget()) {
            QWidget *parent = p->parentWidget();
            if (auto *stack = qobject_cast<QStackedWidget *>(parent)) {
                if (auto *tabs = qobject_cast<QTabWidget *>(stack->parentWidget())) {
                    tabs->setCurrentWidget(p);
                } else if (p->objectName().startsWith("ribbonPage_")) {
                    if (auto *bar = host_.window->findChild<QTabBar *>("designRibbonTabs"))
                        for (int i = 0; i < bar->count(); ++i)
                            if (bar->tabText(i) == p->objectName().mid(11)) bar->setCurrentIndex(i);
                }
            }
            // A collapsed Inspector section opens, as for an Inspector row.
            if (parent)
                for (auto *toggle : parent->findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly))
                    if (toggle != c && toggle->property("inspectorSection").toBool()) toggle->setChecked(true);
        }
        QTimer::singleShot(0, this, [this, targetId, token] {
            if (token != session_.token() || targetId != viewedTarget()) return;
            if (auto *c = targetControl(targetId)) scrollIntoView(c);
            if (!targetShown(targetId)) revealFailed_ = targetId;
            refresh();
        });
    });
}

void Player::seekDesignPanel(const QString &targetId, int index, quint64 token, int tab, int firstTab)
{
    // A Design panel builds its controls when first shown, and the catalog
    // does not name the panel: open each unopened one until the control exists.
    // Results builds each of its tabs when first shown, so those are tried too.
    static const QStringList panels = {"designFluidDock", "designMeshDock", "designStudyDock", "designResultsDock",
                                       "designResearchDock"};
    if (index >= panels.size()) {
        revealFailed_ = targetId;   // no panel holds it: say how to reach it
        refresh();
        return;
    }
    QPointer<QDockWidget> dock = host_.window->findChild<QDockWidget *>(panels[index]);
    if (!dock) {
        seekDesignPanel(targetId, index + 1, token);
        return;
    }
    const bool hidden = dock->isHidden();
    if (host_.revealDock) host_.revealDock(dock);
    else { dock->show(); dock->raise(); }
    auto *pages = dock->findChild<QTabWidget *>();
    if (tab >= 0 && pages) pages->setCurrentIndex(tab);
    // The panel renders on the turn after its tab becomes the visible one.
    QTimer::singleShot(60, this, [this, targetId, index, token, dock, hidden, tab, firstTab] {
        if (token != session_.token() || targetId != viewedTarget()) return;
        if (targetControl(targetId)) {
            revealControl(targetId);
            return;
        }
        if (auto *pages = dock ? dock->findChild<QTabWidget *>() : nullptr) {
            const int first = tab < 0 ? pages->currentIndex() : firstTab;
            if (tab + 1 < pages->count()) {
                seekDesignPanel(targetId, index, token, tab + 1, first);
                return;
            }
            pages->setCurrentIndex(first);
        }
        if (dock && hidden) dock->hide();
        seekDesignPanel(targetId, index + 1, token);
    });
}

bool Player::targetShown(const QString &targetId) const
{
    return !targetRect(targetId).isNull() || (coachMode() && resolveFloating(targetId));
}

QString Player::howToReach(const QString &targetId) const
{
    const auto *e = Help::find(controlTarget(targetId));
    if (!e || targetShown(targetId)) return QString();
    const auto at = Help::locate(host_.window, QString(), e->id);
    if (revealFailed_ != targetId && !at.menuOnly) {
        // Show target can still raise a control in the main window or in a
        // panel, and a Design control whose panel is not built yet.
        const QWidget *window = at.widget ? at.widget->window() : nullptr;
        if (!window ? e->workspace == "design" || e->workspace == "research" || e->object.startsWith("stability")
                    : window == host_.window || window->isVisible() || qobject_cast<const QDockWidget *>(window))
            return QString();
    }
    // A built but closed dialog has a name; the workspace alone says nothing new.
    return (at.where.contains(" > ") ? at.where + ". " : QString()) + e->how;
}

void Player::scrollIntoView(QWidget *c)
{
    // A control below the fold of a panel's scroll area has an empty visible
    // region; Show target brings it into view in every enclosing scroll area.
    for (QWidget *p = c->parentWidget(); p; p = p->parentWidget())
        if (auto *area = qobject_cast<QScrollArea *>(p)) {
            if (area->widget() && area->widget()->isAncestorOf(c)) area->ensureWidgetVisible(c, 8, 8);
        }
}

void Player::refresh()
{
    // D-251: the running pill hides the ring and the scrim, as Pause does.
    const bool show = session_.state() == Session::State::Active && !(coachMode() && runningPill_);
    if (!show) {
        overlay_->hide();
        if (floatCoach_) floatCoach_->hide();
        return;
    }
    if (const auto *c = session_.currentStep()) {
        // A panel can be built or rebuilt after the step began.
        if (c->complete == "target.changed" && !(watch_ && watch_->pending())) {
            auto *field = targetControl(c->target);
            if (!connectedTarget_ || (TargetWatch::supports(field) && (!watch_ || watch_->field() != field))) connectTarget();
        } else if (c->complete == "target.activated") {
            auto *button = controlTarget(c->target).isEmpty() ? nullptr : qobject_cast<QAbstractButton *>(targetControl(c->target));
            if (!connectedTarget_ || (button && button != connectedTarget_)) connectTarget();
        }
    }
    const auto *s = session_.viewedStep();
    const QString viewed = viewedTarget();
    QRect primary = !viewed.isEmpty() ? targetRect(viewed) : QRect();
    QList<Coach::Note> notes;
    QList<Coach::Ring> rings;
    if (!primary.isNull()) rings << Coach::Ring{primary, 0, true};
    int n = 0;
    for (const auto &a : viewedAnnotations()) {
        ++n;
        const QRect r = targetRect(a.target);
        if (r.isNull()) continue;
        notes << Coach::Note{r, n, a.label, a.text, a.placement};
        if (r != primary) rings << Coach::Ring{r, n, false};
    }
    QRect dockRect;
    if (dock_ && dock_->isVisible() && !dock_->isFloating())
        dockRect = QRect(dock_->mapTo(host_.window, QPoint(0, 0)), dock_->size());
    const auto controls = notes.isEmpty() ? QList<QRect>() : Coach::controlRects(host_.window,dock_);
    overlay_->setTagContext(tags_->isChecked(), dockRect, controls);
    feedFloating(s);
    // A hotspot quiz takes the clicks on its target until it is answered.
    const auto *cur = session_.currentStep();
    overlay_->setCapture(cur && !session_.reviewing() && cur->quiz.type == "hotspot" && !quizPassed_ && !skipOffer_);
    if (coachMode()) {
        // The coach rings the settled target (the workspace button during a
        // hop) and dims the rest; feedCoach settles it and places the card.
        feedCoach(primary);
        rings.clear();
        if (!settledRing_.isNull()) rings << Coach::Ring{settledRing_, 0, true};
        for (const auto &note : notes)
            if (note.target != primary) rings << Coach::Ring{note.target, note.number, false};
        const QString kind = s ? kindOf(*s) : QString();
        const double dim = kind == "read" || kind == "tour" || kind == "quiz" || session_.reviewing() ? 0.55 : 0.30;
        // A step's own scrim (version 2), else Dim; a tour blocks by default.
        const QString scrim = s && !s->scrim.isEmpty() ? s->scrim : kind == "tour" ? QString("block") : QString("dim");
        const auto policy = hopping() ? Coach::ScrimPolicy::Dim
                            : scrim == "block" ? Coach::ScrimPolicy::Block
                            : scrim == "none" ? Coach::ScrimPolicy::None : Coach::ScrimPolicy::Dim;
        overlay_->setScene(rings, notes, policy, dim);
    } else {
        overlay_->setScene(rings, notes, Coach::ScrimPolicy::None);
    }
    if (!overlay_->isVisible()) overlay_->show();
    const auto siblings = host_.window->children();
    if (!siblings.isEmpty() && siblings.last() != overlay_ && siblings.last() != card_ && siblings.last() != testBar) overlay_->raise();
    if (card_ && card_->isVisible()) card_->raise();
    if (testBar) testBar->raise();
    // The dock's context line depends on what is visible now.
    const Context before = context_;
    if (before != Context::Review) {
        const auto *c = session_.currentStep();
        Context next = Context::None;
        if (c && !c->workspace.isEmpty() && host_.workspace && host_.workspace() != c->workspace) next = Context::Workspace;
        else if (c && c->requiresModel && host_.modelPresent && !host_.modelPresent()) next = Context::Model;
        else if (c && c->exercise.present() && (!exercise_ || !exercise_->alive())) next = Context::Document;
        QString reach;
        if (c && next == Context::None) {
            const QString t = viewedTarget();
            const bool shown = !primary.isNull() || targetShown(t);
            if (shown) revealFailed_.clear();
            else if ((reach = howToReach(t)).isEmpty() && needsTargetReveal(t)) next = Context::Target;
        }
        if (next != before || reach != reach_) render();
    }
}

void Player::render()
{
    const auto &lesson = session_.lesson();
    const auto state = session_.state();
    const bool intro = state == Session::State::Intro;
    const bool running = state == Session::State::Active || state == Session::State::Paused;
    const bool finished = state == Session::State::Finished;

    // Introduction, or the reasons a lesson could not open.
    if (!lesson.valid()) {
        title_->setText("This lesson could not open");
        QStringList lines;
        for (int i = 0; i < diagnostics_.size() && i < 30; ++i) lines << "• " + diagnostics_[i].text();
        if (diagnostics_.size() > 30) lines << QString("… and %1 more").arg(diagnostics_.size() - 30);
        intro_->setText(lines.join("\n"));
    } else if (intro) {
        title_->setText(lesson.title);
        QStringList parts;
        if (!lesson.summary.isEmpty()) parts << lesson.summary;
        if (!lesson.objective.isEmpty()) parts << "You will learn: " + lesson.objective;
        if (!lesson.requires_.isEmpty()) parts << "Before you start: " + lesson.requires_;
        if (!lesson.result.isEmpty()) parts << "Expected result: " + lesson.result;
        parts << QString("%1 steps.").arg(lesson.steps.size());
        intro_->setText(parts.join("\n\n"));
    } else if (finished) {
        title_->setText((preview_ && !testing_ ? "Preview complete: " : "Lesson complete: ") + lesson.title);
        // Milestone 5: which steps were done independently and with what help.
        const QString byWorkspace = workspaceRecap(session_);
        QString text = "What you did:\n" + recapLines(session_).join("\n") + (byWorkspace.isEmpty() ? QString() : "\n" + byWorkspace);
        if (const auto skills = gainedSkills(); !skills.isEmpty()) text += "\n\nSkills from this tutorial:\n" + skills.join("\n");
        if (const auto *next = nextLesson()) text += "\n\nNext tutorial: " + next->title;
        intro_->setText(text);
    } else {
        title_->setText((preview_ && !testing_ ? "Preview: " : QString()) + lesson.title);
    }
    intro_->setVisible(!lesson.valid() || intro || finished);
    // Milestone 5: the author's Validate and preview controls.
    authorBox_->setVisible(author_);
    if (author_) {
        authorLabel_->setText(lesson.valid()
                                  ? QString("Valid: %1 steps from %2 files. Preview starts at the chosen step with the lesson's "
                                            "practice fixtures and saves no progress.").arg(lesson.steps.size()).arg(lesson.files.size())
                                  : QString("%1 problems. Fix them, save the file and choose Validate again.").arg(diagnostics_.size()));
        previewStep_->setVisible(lesson.valid());
        previewButton_->setVisible(lesson.valid());
        previewButton_->setEnabled(lesson.valid() && !running);
    }
    startButton_->setVisible(lesson.valid() && intro);
    startButton_->setText(saving_ ? "Saving a checkpoint" : startText());
    startButton_->setEnabled(!saving_);
    resumeButton_->setVisible(lesson.valid() && intro && resumeIndex_ >= 0 && !saving_ && !ownRefused_);
    if (resumeIndex_ >= 0 && resumeIndex_ < lesson.steps.size())
        resumeButton_->setText(QString("Resume at step %1").arg(resumeIndex_ + 1));

    const int total = lesson.steps.size();
    progress_->setVisible(running || finished);
    progress_->setText(QString("Step %1 of %2 · %3 completed%4")
                           .arg(qMin(session_.current() + 1, total)).arg(total).arg(session_.completedCount())
                           .arg(state == Session::State::Paused ? " · paused" : ""));
    outline_->setVisible(running || finished);
    outline_->clear();
    for (int i = 0; i < total; ++i) {
        const QString mark = session_.completed(i) ? "✓ " : session_.skipped(i) ? "– " : i == session_.current() && running ? "▸ " : "   ";
        auto *item = new QListWidgetItem(mark + QString::number(i + 1) + ". " + lesson.steps[i].title);
        if (i > session_.current() || intro) item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
        if (i == session_.viewed()) {
            QFont f = item->font();
            f.setBold(true);
            item->setFont(f);
        }
        outline_->addItem(item);
    }

    const auto *s = running ? session_.viewedStep() : nullptr;
    stepTitle_->setVisible(s);
    stepText_->setVisible(s);
    notes_->setVisible(s && !s->annotations.isEmpty());
    tags_->setVisible(s && !s->annotations.isEmpty());
    notes_->clear();
    if (s) {
        stepTitle_->setText(s->title);
        stepText_->setText(filled(s->text));
        int n = 0;
        for (const auto &a : s->annotations)
            notes_->addItem(QString("%1. %2%3").arg(++n).arg(a.label, a.text.isEmpty() ? QString() : " — " + a.text));
        // As tall as its rows (wrapped), up to a limit; no empty band below.
        int h = 2 * notes_->frameWidth() + 4;
        for (int i = 0; i < notes_->count(); ++i) h += qMax(notes_->sizeHintForRow(i), notes_->fontMetrics().height() + 4);
        notes_->setFixedHeight(qMin(h, 160));
    }

    // Context: review, workspace, model, hidden target.
    context_ = Context::None;
    reach_.clear();
    const auto *c = session_.currentStep();
    if (running && session_.reviewing()) {
        context_ = Context::Review;
        contextLabel_->setText("You are reviewing an earlier step. Its action is not replayed.");
        contextButton_->setText("Return to the current step");
    } else if (state == Session::State::Active && c) {
        if (skipOffer_) {
            context_ = Context::Known;
            contextLabel_->setText(skipText());
            contextButton_->setText("Skip");
        } else if (!c->workspace.isEmpty() && host_.workspace && host_.workspace() != c->workspace) {
            context_ = Context::Workspace;
            contextLabel_->setText("This step is in the " + c->workspace + " workspace.");
            contextButton_->setText("Open " + c->workspace);
        } else if (c->requiresModel && host_.modelPresent && !host_.modelPresent()) {
            context_ = Context::Model;
            contextLabel_->setText(practiceCopy().isEmpty()
                                  ? "This step needs a loaded model. Open one with File > Open model."
                                  : "This step needs a loaded model. The practice model is not loaded.");
            contextButton_->setText("Open the practice model");
        } else if (c->exercise.present() && (!exercise_ || !exercise_->alive())) {
            context_ = Context::Document;
            contextLabel_->setText(exerciseProblem_.isEmpty()
                                       ? QString("The practice copy for this exercise is not open in the Editor.")
                                       : exerciseProblem_);
            contextButton_->setText("Open a fresh practice copy");
        } else if (const QString t = viewedTarget(); !(reach_ = howToReach(t)).isEmpty()) {
            // Nothing to show: the step stays usable and says how to reach the control.
            contextLabel_->setText("How to reach it: " + reach_);
        } else if (needsTargetReveal(t) && !targetShown(t)) {
            context_ = Context::Target;
            const QString label = targetLabel(t);
            contextLabel_->setText(!featureTarget(t).isEmpty()
                                       ? "The feature " + featureTarget(t) + " is not visible in the Design view. "
                                         "Turn the view, show the feature, or open the practice design."
                                       : "The control for this step, " + (label.isEmpty() ? t : label) + ", is not visible.");
            contextButton_->setText("Show target");
        }
    }
    contextLabel_->setVisible(context_ != Context::None || !reach_.isEmpty());
    contextButton_->setVisible(context_ != Context::None
                               && !(context_ == Context::Model && practiceCopy().isEmpty()));

    anywayButton_->setVisible(context_ == Context::Known);

    // Before the start it says why the start was refused.
    const QString busy = busyText();
    feedback_->setVisible(!busy.isEmpty() || (!feedbackText_.isEmpty() && (running || finished || intro)));
    feedback_->setText(!busy.isEmpty() ? busy : feedbackText_.isEmpty() ? QString() : (feedbackError_ ? "⚠ " : "✓ ") + filled(feedbackText_));
    feedback_->setStyleSheet(feedbackError_ ? "color: palette(link-visited);" : QString());

    QStringList help;
    if (s && !session_.reviewing()) {
        for (int i = 0; i < session_.hintsShown() && i < s->hints.size(); ++i)
            help << QString("Hint %1: %2").arg(i + 1).arg(s->hints[i]);
        if (session_.manualShown())
            help << "Manual: " + s->manual + (manualUrl_.isEmpty() ? QString(" (not installed)") : QString(" (opened)"));
        if (session_.solutionShown()) help << "Solution: " + s->solution;
    }
    help_->setVisible(!help.isEmpty());
    help_->setText(help.join("\n"));
    const bool current = state == Session::State::Active && !session_.reviewing() && c;
    hintButton_->setVisible(current && !c->hints.isEmpty());
    hintButton_->setEnabled(current && session_.hintsShown() < c->hints.size());
    hintButton_->setText(current && session_.hintsShown() > 0 ? "Another hint" : "Hint");
    // Progressive help: hints, then the manual, then the solution.
    manualButton_->setVisible(current && !c->manual.isEmpty() && (c->hints.isEmpty() || session_.hintsShown() > 0));
    if (current && !c->manual.isEmpty())
        manualButton_->setText("Manual: " + (c->manualLabel.isEmpty() ? c->manual.section('#', 0, 0) : c->manualLabel));
    solutionButton_->setText(current && c->answerStep() ? "Reveal answer" : "Show solution");
    solutionButton_->setVisible(current && !c->solution.isEmpty());
    solutionButton_->setEnabled(current && !session_.solutionShown());
    askButton_->setVisible(bool(askAgent) && (state == Session::State::Active || state == Session::State::Paused));

    const bool exerciseStep = current && c->exercise.present();
    const bool attached = exerciseStep && exercise_ && exercise_->alive();
    exerciseBox_->setVisible(exerciseStep);
    checkButton_->setEnabled(attached && !checkRunning());
    checkButton_->setText(checkRunning() ? "Checking..." : "Check answer");
    nextBlankButton_->setEnabled(attached);
    const bool repairing = exerciseStep && c->exercise.repair.present();
    nextBlankButton_->setVisible(!repairing);
    problemButton_->setVisible(repairing);
    problemButton_->setEnabled(attached);
    if (!checkRunning()) checkButton_->setText(repairing ? "Check repair" : "Check answer");
    // Predict, run, explain.
    const bool predicting = current && c->predict.present();
    predictBox_->setVisible(predicting);
    if (predicting) {
        predictQuestion_->setText(c->predict.question);
        for (int i = 0; i < predictChoices_.size(); ++i) {
            predictChoices_[i]->setVisible(c->predict.choices.contains(directions()[i]));
            predictChoices_[i]->setEnabled(predicted_.isEmpty() && !predictionPassed_);
        }
        predictRecord_->setVisible(predicted_.isEmpty() && !predictionPassed_);
        predictRetry_->setVisible(!predicted_.isEmpty() && !predictionPassed_);
    predictRetry_->setText(c->predict.retry == "fresh" && !practiceCopy().isEmpty() ? "Predict again from a fresh copy" : "Predict again");
        predictResult_->setVisible(!predictionText_.isEmpty());
        predictResult_->setText(predictionText_.isEmpty() ? QString()
                                : (predictionPassed_ ? "✓ " : predictionError_ ? "⚠ " : "• ") + predictionText_);
    }
    // Independent challenge.
    challengeBox_->setVisible(current && c->challenge.present());
    if (current && c->challenge.present()) challengeLabel_->setText(challengeText());
    restoreButton_->setVisible(attached && exercise_->anyLost());
    checkLabel_->setVisible(exerciseStep && !checkText_.isEmpty());
    checkLabel_->setText(checkText_.isEmpty() ? QString() : (checkError_ ? "⚠ " : passed_ ? "✓ " : "• ") + checkText_);
    checkLabel_->setStyleSheet(checkError_ ? "color: palette(link-visited);" : QString());

    backButton_->setVisible(running);
    backButton_->setEnabled(running && (session_.reviewing() ? session_.viewed() : session_.current()) > 0);
    continueButton_->setVisible((current && c->complete == "continue") || finished || (attached && passed_)
                                || (predicting && predictionPassed_) || (current && c->complete == "tour.finished")
                                || (current && c->complete == "quiz.passed" && quizPassed_));
    renderPanelQuiz(current ? c : nullptr);
    const bool trying = current && c->tryIt.present() && !coachMode();
    tryBox_->setVisible(trying);
    if (trying) {
        QStringList lines{c->tryIt.goal};
        for (int i = 0; i < c->tryIt.criteria.size(); ++i) {
            const auto *r = i < tryResults_.size() ? &tryResults_[i] : nullptr;
            const QString mark = !r ? QString::fromUtf8("\u25CB") : r->state == CriterionResult::Pass ? QString::fromUtf8("\u2713")
                                 : r->state == CriterionResult::Fail ? QString::fromUtf8("\u2717") : QString("?");
            lines << mark + " " + c->tryIt.criteria[i].label + (r && !r->measured.isEmpty() ? QString::fromUtf8(" \u2014 ") + r->measured : QString())
                         + (r && r->state != CriterionResult::Pass && !r->message.isEmpty() ? ": " + r->message : QString());
        }
        if (!tryNote_.isEmpty()) lines << tryNote_;
        tryLabel_->setText(lines.join("\n"));
        tryCheck_->setVisible(!tryPassed_);
        tryRetry_->setVisible(tryChecked_ && !tryPassed_);
        tryRetry_->setText(tryCheckpoint(*c).isEmpty() ? "Check again" : "Retry from " + tryCheckpoint(*c));
        continueButton_->setVisible(tryPassed_);
    }
    if (current && !c->stops.isEmpty())
        stepText_->setText(QString("%1\n\nStop %2 of %3: %4. %5").arg(filled(c->text)).arg(session_.stop() + 1).arg(c->stops.size())
                               .arg(c->stops[session_.stop()].title, filled(c->stops[session_.stop()].text)));
    continueButton_->setText(finished ? "Close" : "Continue");
    continueButton_->setEnabled(!restoring_);
    exitButton_->setEnabled(!restoring_);
    pauseButton_->setVisible(running);
    pauseButton_->setText(state == Session::State::Paused ? "Resume" : "Pause");
    exitButton_->setVisible(!finished);
    exitButton_->setText(running ? "Exit" : "Close");
    if (context_ == Context::Known)   // the step's own controls come with Do it anyway
        for (QWidget *w : std::initializer_list<QWidget *>{continueButton_, exerciseBox_, predictBox_, challengeBox_, tryBox_, quizBox_,
                                                           hintButton_, manualButton_, solutionButton_})
            w->hide();
    // One filled action at a time (D-253): once Continue shows, Check answer
    // steps back to a command.
    const QString checkRole = !continueButton_->isHidden() && exerciseStep ? "command" : "primary";
    if (checkButton_->property("role").toString() != checkRole) Theme::setRole(checkButton_, checkRole, "check");
    const QString pauseIcon = state == Session::State::Paused ? "play" : "square";
    if (pauseButton_->property("themeIcon").toString() != pauseIcon) Theme::themed(pauseButton_, pauseIcon);
    // An action step says what completes it.
    if (current && c->complete != "continue") {
        const auto *e = findEvent(c->complete);
        progress_->setText(progress_->text() + (e ? "\nCompletes when: " + e->description : QString()));
    }
    renderCard();
}

// ---- Milestone 3: Editor exercises --------------------------------------

namespace {
QString sha256(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

// The first blank in document order.
int firstBlank(const QList<BlankRange> &ranges)
{
    int best = -1;
    for (int i = 0; i < ranges.size(); ++i)
        if (!ranges[i].lost && (best < 0 || ranges[i].begin < ranges[best].begin)) best = i;
    return best;
}
} // namespace

void Player::prepareExercise()
{
    const auto *s = session_.currentStep();
    const int index = session_.current();
    if (session_.state() != Session::State::Active || !s || !s->exercise.present()) {
        // Leaving an exercise step: its decorations go, the document stays.
        if (exerciseStep_ >= 0 && exerciseStep_ != index) dropExercise();
        return;
    }
    if (exerciseStep_ == index && exercise_ && exercise_->alive()) return;
    dropExercise();
    exerciseProblem_.clear();
    if (!resumeExercise_.isEmpty() && resumeExercise_.value("step").toString() == s->instanceId) {
        const auto saved = resumeExercise_;
        resumeExercise_ = QJsonObject();
        reattachExercise(saved);   // on failure the dock offers a fresh copy
        return;
    }
    resumeExercise_ = QJsonObject();
    QString why;
    if (!openExercise(true, &why)) exerciseProblem_ = why;
}

// Instantiates the step's template as a learner-owned practice copy and opens
// it in the real Editor. `overwrite`: a fresh lesson reuses the plain name
// unless that file is open; otherwise a new name keeps the earlier text.
bool Player::openExercise(bool overwrite, QString *why)
{
    const auto *s = session_.currentStep();
    if (!s || !s->exercise.present()) return false;
    // Milestone 4: a detached exercise starts from the source Detach opened.
    const QString templatePath = s->exercise.fromDetached ? detachedPath_ : s->exercise.document;
    if (templatePath.isEmpty()) {
        if (why) *why = "This exercise starts from the source that Detach opened, and that source is not available. "
                        "Exit the lesson and start it again.";
        return false;
    }
    QFile f(templatePath);
    if (!f.open(QIODevice::ReadOnly)) {
        if (why) *why = "Could not read the exercise template " + QDir::toNativeSeparators(templatePath) + ".";
        return false;
    }
    QByteArray templ = f.readAll();
    templ.replace("\r\n", "\n");
    QByteArray edited, source;
    QList<BlankRange> ranges;
    QString err;
    if (!applyEdits(templ, s->exercise.edits, &edited, &err)) {
        if (why) *why = "The exercise cannot be placed in this source: " + err + ".";
        return false;
    }
    if (!instantiate(edited, s->exercise, &source, &ranges, &err)) {
        if (why) *why = "The exercise template is invalid: " + err + ".";
        return false;
    }
    const QString folder = QDir::cleanPath(runRoot() + "/" + session_.lesson().id);
    QDir().mkpath(folder);
    // A detached exercise's copy is named after the design, beside it.
    const QFileInfo base(s->exercise.fromDetached
                             ? folder + "/" + QFileInfo(templatePath).completeBaseName() + "-practice.fe"
                             : s->exercise.document);
    auto taken = [&](const QString &p) { return host_.documentOpen && host_.documentOpen(p); };
    QString path = folder + "/" + base.fileName();
    if ((!overwrite && QFileInfo::exists(path)) || taken(path))
        for (int k = 2;; ++k) {
            path = QString("%1/%2-%3.%4").arg(folder, base.completeBaseName()).arg(k).arg(base.suffix());
            if (!QFileInfo::exists(path) && !taken(path)) break;
        }
    QString problem;
    if (!AtomicWrite::replace(path, source, &problem)) {
        if (why) *why = "Could not write the practice copy " + QDir::toNativeSeparators(path) + ".";
        return false;
    }
    Ide::FeEditor *editor = host_.openDocument ? host_.openDocument(path, &err) : nullptr;
    if (!editor) {
        if (why) *why = "The Editor did not open the practice copy" + (err.isEmpty() ? QString(".") : ": " + err);
        return false;
    }
    if (editor->text().toUtf8() != source) {
        if (why) *why = "The practice copy opened with different text, so its blanks cannot be placed.";
        return false;
    }
    exercise_ = std::make_unique<ExerciseView>(editor, s->exercise, ranges);
    exercise_->changed = [this] { exerciseEdited(); };
    exerciseStep_ = session_.current();
    exercisePath_ = QFileInfo(path).absoluteFilePath();
    passed_ = false;
    checkText_.clear();
    checkError_ = false;
    exerciseProblem_.clear();
    if (host_.workspace && host_.workspace() != "Editor" && host_.selectWorkspace) host_.selectWorkspace("Editor");
    exercise_->select(firstBlank(ranges));
    return true;
}

// Resume: the saved ranges are used only when the document's text is exactly
// the text they were saved against.
bool Player::reattachExercise(const QJsonObject &saved)
{
    const auto *s = session_.currentStep();
    if (!s) return false;
    const QString path = saved.value("path").toString();
    const QString name = QFileInfo(path).fileName();
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        exerciseProblem_ = "The saved practice copy is no longer there. Open a fresh practice copy to continue.";
        return false;
    }
    QString err;
    Ide::FeEditor *editor = host_.openDocument ? host_.openDocument(path, &err) : nullptr;
    if (!editor) {
        exerciseProblem_ = "The Editor did not open the saved practice copy " + name + ".";
        return false;
    }
    QList<BlankRange> ranges;
    const auto list = saved.value("ranges").toArray();
    const qint64 length = editor->text().toUtf8().size();
    for (const auto item : list) {
        const auto a = item.toArray();
        BlankRange r{qint64(a.at(0).toDouble()), qint64(a.at(1).toDouble()), a.at(2).toBool()};
        if (r.begin < 0 || r.end < r.begin || r.end > length) { ranges.clear(); break; }
        ranges << r;
    }
    if (sha256(editor->text().toUtf8()) != saved.value("sha256").toString() || ranges.size() != s->exercise.blanks.size()) {
        exerciseProblem_ = name + " changed since the lesson was saved, so its blanks cannot be placed. "
                                  "Open a fresh practice copy; " + name + " keeps its text.";
        return false;
    }
    exercise_ = std::make_unique<ExerciseView>(editor, s->exercise, ranges);
    exercise_->changed = [this] { exerciseEdited(); };
    exerciseStep_ = session_.current();
    exercisePath_ = QFileInfo(path).absoluteFilePath();
    passed_ = false;
    checkText_.clear();
    if (host_.workspace && host_.workspace() != "Editor" && host_.selectWorkspace) host_.selectWorkspace("Editor");
    exercise_->select(firstBlank(ranges));
    return true;
}

void Player::dropExercise()
{
    cancelCheck();
    exercise_.reset();
    exerciseStep_ = -1;
    passed_ = false;
    passedAnswers_.clear();
    checkText_.clear();
    checkError_ = false;
}

QJsonObject Player::exerciseSnapshot() const
{
    if (!exercise_ || !exercise_->alive() || exerciseStep_ < 0 || exerciseStep_ >= session_.lesson().steps.size())
        return QJsonObject();
    QJsonArray ranges;
    for (const auto &r : exercise_->ranges()) ranges.append(QJsonArray{double(r.begin), double(r.end), r.lost});
    return {{"step", session_.lesson().steps[exerciseStep_].instanceId},
            {"path", exercisePath_},
            {"sha256", sha256(exercise_->text())},
            {"ranges", ranges}};
}

bool Player::checkRunning() const
{
    return !validation_.isNull();
}

void Player::cancelCheck(const QString &why)
{
    if (!validation_) return;
    delete validation_.data();   // stops its engine
    validation_ = nullptr;
    if (!why.isEmpty()) {
        checkText_ = why;
        checkError_ = true;
    }
}

bool Player::checkAnswer()
{
    const auto *s = session_.currentStep();
    if (session_.state() != Session::State::Active || session_.reviewing() || !s || !s->exercise.present()
        || !exercise_ || !exercise_->alive() || checkRunning())
        return false;
    const auto local = checkLocal(exercise_->exercise(), exercise_->answers(), exercise_->ranges());
    if (local.outcome != CheckReport::Outcome::NeedsEngine) {
        report(local);
        return true;
    }
    // The engine stage: the learner's current text in a disposable engine, in
    // the practice copy's folder, as the Editor's own preview runs it.
    const QString exe = host_.engineExecutable ? host_.engineExecutable() : QString();
    if (exe.isEmpty()) {
        CheckReport r;
        r.outcome = CheckReport::Outcome::CouldNotCheck;
        r.message = "Could not check: no engine executable is available for the disposable check. Your text is unchanged.";
        report(r);
        return true;
    }
    auto *v = new Authoring::DisposableValidation(this);
    v->runCommands = true;   // the Problem 5 copy has two blanks in its read section
    validation_ = v;
    const quint64 token = session_.token(), revision = exercise_->revision();
    QPointer<Authoring::DisposableValidation> self(v);
    v->completed = [this, self, token, revision](const Authoring::ValidationResult &) {
        // Not inside the validation's own call stack: it is deleted there.
        QTimer::singleShot(0, this, [this, self, token, revision] {
            if (self) engineChecked(self.data(), token, revision);
        });
    };
    passed_ = false;
    checkText_ = "Checking in a disposable engine. The live session is not touched.";
    checkError_ = false;
    render();
    v->startDatafile(exercise_->text(), exe, QFileInfo(exercisePath_).absolutePath());
    return true;
}

void Player::engineChecked(Authoring::DisposableValidation *v, quint64 token, quint64 revision)
{
    if (!v || v != validation_.data()) return;   // cancelled or replaced
    const auto result = v->result();
    validation_ = nullptr;
    v->deleteLater();
    // A late reply for another step, a pause or a closed document completes nothing.
    if (token != session_.token() || !exercise_ || !exercise_->alive()) return;
    if (exercise_->revision() != revision) {
        CheckReport r;
        r.outcome = CheckReport::Outcome::CouldNotCheck;
        r.message = "Could not check: the practice copy changed during the check. Check again.";
        report(r);
        return;
    }
    report(checkEngine(exercise_->exercise(), engineRun(result)));
}

void Player::report(const CheckReport &r)
{
    using O = CheckReport::Outcome;
    passed_ = r.outcome == O::Correct;
    checkError_ = r.outcome == O::CouldNotCheck;
    if (passed_) {
        const auto &e = exercise_->exercise();
        QStringList parts = {"Correct."};
        if (!e.explanation.isEmpty()) parts << e.explanation;
        if (!e.repair.explanation.isEmpty()) parts << e.repair.explanation;
        for (const auto &b : e.blanks)
            if (!b.explanation.isEmpty()) parts << b.explanation;
        checkText_ = parts.join(' ');
        passedAnswers_ = exercise_->answers();
        // Milestone 4: a later Apply step must load exactly this text.
        checkedPath_ = exercisePath_;
        checkedSha_ = sha256(exercise_->text()).toLatin1();
    } else if (r.outcome == O::TryAgain) {
        checkText_ = "Try again. " + r.message;
    } else if (r.outcome == O::CouldNotCheck) {
        checkText_ = r.message.startsWith("Could not check") ? r.message : "Could not check. " + r.message;
    } else {
        checkText_ = r.message;
    }
    if (r.focus >= 0 && exercise_) exercise_->select(r.focus);
    saveProgress();
    render();
    refresh();
}

void Player::exerciseEdited()
{
    if (!exercise_) return;
    bool changed = false;
    if (checkRunning()) {
        cancelCheck("You edited the practice copy during the check, so it stopped. Check again.");
        changed = true;
    } else if (passed_ && (exercise_->exercise().needsEngine() || exercise_->answers() != passedAnswers_)) {
        // An edit can change what the engine makes of the source, so a passed
        // engine check does not survive it; a local check survives edits
        // outside its blanks.
        passed_ = false;
        checkText_ = "You changed a checked answer. Check it again before you continue.";
        checkError_ = false;
        changed = true;
    }
    if (exercise_->anyLost() != lostShown_) changed = true;
    lostShown_ = exercise_->anyLost();
    if (changed) render();
}

bool Player::restoreExercise()
{
    const auto *s = session_.currentStep();
    if (session_.state() != Session::State::Active || !s || !s->exercise.present()) return false;
    const QString before = QFileInfo(exercisePath_).fileName();
    dropExercise();
    QString why;
    if (!openExercise(false, &why)) {
        exerciseProblem_ = why;
        render();
        refresh();
        return false;
    }
    checkText_ = "A fresh copy is open as " + QFileInfo(exercisePath_).fileName() + "."
                 + (before.isEmpty() ? QString() : " " + before + " keeps your text.");
    checkError_ = false;
    saveProgress();
    render();
    refresh();
    return true;
}

bool Player::nextBlank(int direction)
{
    if (!exercise_ || !exercise_->alive()) return false;
    return exercise_->move(direction) >= 0;
}

// ---- Milestone 5: independent practice and progressive help --------------

void Player::resetPractice()
{
    predicted_.clear();
    before_.clear();
    after_.clear();
    predictionText_.clear();
    predictionPassed_ = predictionError_ = false;
    beforeRevision_ = awaitingAfter_ = 0;
    challenge_ = ChallengeProgress{};
    challengeNote_.clear();
    manualUrl_.clear();
    for (auto *b : predictChoices_) {
        b->setAutoExclusive(false);
        b->setChecked(false);
        b->setAutoExclusive(true);
    }
}

bool Player::predict(const QString &direction)
{
    const auto *s = session_.currentStep();
    if (session_.state() != Session::State::Active || session_.reviewing() || !s || !s->predict.present()
        || !s->predict.choices.contains(direction) || predictionPassed_)
        return false;
    predicted_ = direction;
    const int i = directions().indexOf(direction);
    if (i >= 0 && i < predictChoices_.size()) predictChoices_[i]->setChecked(true);
    predictionText_ = "Recorded: you expect " + s->predict.label.toLower() + " " + directionText(direction)
                      + ". Now run it; the dock compares the values the engine publishes before and after.";
    predictionError_ = false;
    saveProgress();
    render();
    return true;
}

bool Player::retryPrediction()
{
    const auto *s = session_.currentStep();
    if (session_.state() != Session::State::Active || !s || !s->predict.present() || predictionPassed_ || predicted_.isEmpty())
        return false;
    // The run changed the model: start again from a fresh practice copy, through
    // the same open route as Start (the learner's explicit Predict again).
    const QString copy = practiceCopy();
    const bool fresh = s->predict.retry == "fresh" && !copy.isEmpty();
    if (fresh && (!freshCopy(session_.lesson().practiceModel, copy) || !host_.openModel || !host_.openModel(copy))) {
        predictionText_ = "Could not reopen a fresh practice copy. Wait until the engine is ready, then choose Predict again.";
        predictionError_ = true;
        render();
        return false;
    }
    predicted_.clear();
    awaitingAfter_ = 0;
    for (auto *b : predictChoices_) {
        b->setAutoExclusive(false);
        b->setChecked(false);
        b->setAutoExclusive(true);
    }
    predictionText_ = fresh ? "A fresh practice copy is loaded. Choose again, record it, then run again."
                            : "Choose again, record it, then run again.";
    predictionError_ = false;
    render();
    return true;
}

QString Player::checkpointCopy(const QString &name) const
{
    const QString fixture = session_.lesson().checkpoints.value(name);
    if (fixture.isEmpty()) return QString();
    return QDir::cleanPath(runRoot() + "/" + session_.lesson().id + "/checkpoints/" + QFileInfo(fixture).fileName());
}

bool Player::checkTry()
{
    const auto *s = session_.currentStep();
    if (session_.state() != Session::State::Active || session_.reviewing() || !s || !s->tryIt.present()) return false;
    tryNote_.clear();
    // Only values the learner's own actions produced, and only once they are published.
    if (!runCommand_.isEmpty()) {
        tryNote_ = "A command is still running. Check your result when it has finished.";
        render();
        return false;
    }
    MissingReason why;
    const ValueSource source = publishedValues(&why);
    tryResults_.clear();
    bool all = true;
    for (const auto &c : s->tryIt.criteria) {
        tryResults_ << evaluate(c, source, seen_, why);
        all &= tryResults_.last().state == CriterionResult::Pass;
    }
    tryChecked_ = true;
    tryPassed_ = all;
    if (!all) session_.noteAttempt();
    saveProgress();
    render();
    return true;
}

bool Player::retryTry()
{
    const auto *s = session_.currentStep();
    if (session_.state() != Session::State::Active || session_.reviewing() || !s || !s->tryIt.present() || tryPassed_) return false;
    if (!tryCheckpoint(*s).isEmpty()) {
        // A fresh learner-owned copy of the checkpoint, through the open route
        // Start uses: the learner's explicit Retry.
        const QString copy = checkpointCopy(s->tryIt.checkpoint);
        if (!freshCopy(session_.lesson().checkpoints.value(s->tryIt.checkpoint), copy) || !host_.openModel || !host_.openModel(copy)) {
            tryNote_ = "Could not reopen a fresh copy of the " + s->tryIt.checkpoint + " checkpoint. Wait until the engine is ready, then retry.";
            render();
            return false;
        }
        retryGeneration_ = host_.stateRevision ? host_.stateRevision() >> 32 : 0;
        tryNote_ = "A fresh copy of the " + s->tryIt.checkpoint + " checkpoint is loaded.";
    } else {
        tryNote_.clear();
    }
    session_.noteRetry();
    retried_ = true;
    tryChecked_ = tryPassed_ = false;
    tryResults_.clear();
    seen_.clear();
    saveProgress();
    render();
    refresh();
    return true;
}

bool Player::showMe()
{
    const auto *s = session_.currentStep();
    if (session_.state() != Session::State::Active || session_.reviewing() || !s) return false;
    revealTarget();
    overlay_->pulse();
    const QString t = viewedTarget();
    if ((t == "evolve.consoleInput" || t == "evolve.console") && !s->solution.isEmpty()) {
        // Typed into the console input, not sent: the learner presses Enter.
        if (auto *in = host_.window->findChild<QLineEdit *>("consoleInput")) {
            in->setText(s->solution.section('\n', 0, 0).trimmed());
            in->setFocus(Qt::OtherFocusReason);
        }
    }
    session_.noteShown();   // Show me is help in the recap
    saveProgress();
    render();
    return true;
}

void Player::designChanged()
{
    designHistoryMoved();
    if (session_.state() != Session::State::Active) return;
    // A try result that read the Design document is stale after an edit.
    if (tryChecked_ && session_.currentStep() && session_.currentStep()->kind == "try") {
        tryChecked_ = tryPassed_ = false;
        tryResults_.clear();
    }
    fire("design.valueChanged", session_.token());
    if (active()) render();
}

void Player::stateChanged()
{
    if (awaitingAfter_ != 0 && host_.stateRevision && host_.stateRevision() != beforeRevision_) judgeRun();
    if (active() && showsValues()) render();
}

void Player::judgeRun()
{
    const auto *s = session_.currentStep();
    const quint64 token = awaitingAfter_;
    awaitingAfter_ = 0;
    if (!s || !s->predict.present() || token != session_.token() || session_.state() != Session::State::Active) return;
    after_ = host_.publishedState ? stateValue(host_.publishedState(), s->predict.value) : QString();
    const auto r = judgePrediction(s->predict, predicted_, before_, after_);
    predictionText_ = r.message;
    predictionPassed_ = r.outcome == PredictionResult::Outcome::Correct;
    predictionError_ = r.outcome != PredictionResult::Outcome::Correct;
    if (r.outcome == PredictionResult::Outcome::Wrong) session_.noteRetry();
    saveProgress();
    render();
    refresh();
}

bool Player::showProblem()
{
    const auto *s = session_.currentStep();
    if (session_.state() != Session::State::Active || !s || !s->exercise.repair.present() || !exercise_ || !exercise_->alive())
        return false;
    const QRegularExpression re(s->exercise.repair.problem, QRegularExpression::CaseInsensitiveOption);
    const QStringList rows = host_.problems ? host_.problems(exercisePath_) : QStringList();
    for (int i = 0; i < rows.size(); ++i)
        if (re.match(rows[i]).hasMatch()) {
            const bool shown = host_.showProblem && host_.showProblem(exercisePath_, i);
            checkText_ = shown ? "Problems: " + rows[i] : "Problems lists \"" + rows[i] + "\", but it could not be selected.";
            checkError_ = !shown;
            render();
            return shown;
        }
    checkText_ = rows.isEmpty() ? QString("Problems lists nothing for this copy yet. The Editor checks it a moment after it opens; try again.")
                                : QString("Problems does not list the fault this step is about. Your edits may have changed it; choose Check repair.");
    checkError_ = false;
    render();
    return false;
}

QString Player::challengeText() const
{
    const auto *s = session_.currentStep();
    if (!s || !s->challenge.present()) return QString();
    QStringList lines;
    const auto &ops = s->challenge.operations;
    for (int i = 0; i < ops.size(); ++i) {
        QString line = (i < challenge_.done ? "✓ " : i == challenge_.done ? "▸ " : "· ") + ops[i].label;
        if (i == challenge_.done && ops[i].iterations > 0 && challenge_.iterations > 0)
            line += QString(" (%1 of %2)").arg(challenge_.iterations).arg(ops[i].iterations);
        lines << line;
    }
    if (!challengeNote_.isEmpty()) lines << challengeNote_;
    return lines.join('\n');
}

bool Player::openManual()
{
    const auto *s = session_.currentStep();
    if (!s || s->manual.isEmpty() || !session_.openManual()) return false;
    manualUrl_ = host_.manualUrl ? host_.manualUrl(s->manual) : QString();
    if (manualUrl_.isEmpty()) {
        setFeedback("The manual page " + s->manual + " is not installed with this build.", true);
    } else if (!openUrl || !openUrl(manualUrl_)) {
        setFeedback("Could not open " + manualUrl_ + ".", true);
    }
    saveProgress();
    render();
    return !manualUrl_.isEmpty();
}

QStringList Player::gainedSkills() const
{
    QStringList lines;
    if (preview_) return lines;
    for (const auto &skill : Learn::shownSkills(session_))
        if (const QString text = Learn::bundled().skillText(skill); !text.isEmpty()) lines << text;
    return lines;
}

QStringList Player::recap() const
{
    return recapLines(session_);
}

QJsonObject Player::agentState() const
{
    const auto *s = session_.currentStep();
    if (!active() || !s) return {{"active", false}};
    static const char *states[] = {"intro", "active", "paused", "finished", "exited"};
    const int i = session_.current();
    const StepHelp h = session_.help(i);
    QJsonObject step{{"id", s->instanceId}, {"number", i + 1}, {"title", s->title}, {"kind", kindOf(*s)},
                     {"workspace", s->workspace}, {"target", viewedTarget()}, {"complete", s->complete},
                     {"attempts", h.attempts + h.retries}, {"hints_shown", session_.hintsShown()},
                     {"with_help", session_.assisted(i) || h.shown}};
    QString text = s->text;
    if (!s->stops.isEmpty()) {
        const auto &stop = s->stops.value(session_.stop());
        step["stop"] = QJsonObject{{"number", session_.stop() + 1}, {"of", s->stops.size()}, {"title", stop.title}};
        text = stop.text.isEmpty() ? text : stop.text;
    }
    step["text"] = filled(text);
    if (!s->agentHints.isEmpty()) step["agent_hints"] = QJsonArray::fromStringList(s->agentHints);
    if (!tryCheckpoint(*s).isEmpty()) step["checkpoint"] = s->tryIt.checkpoint;
    // The quiz as the learner sees it: never which answer is correct, the
    // numeric answer, the per-choice feedback or the explanation.
    if (s->quiz.present()) {
        QJsonObject quiz{{"type", s->quiz.type}, {"prompt", s->quiz.question}};
        QJsonArray options;
        for (const auto &c : s->quiz.choices) options.append(c.text);
        for (const auto &r : s->quiz.regions) options.append(r.id);
        if (!options.isEmpty()) quiz["options"] = options;
        if (!s->quiz.units.isEmpty()) quiz["units"] = s->quiz.units;
        if (s->quiz.type == "blank") quiz["text"] = s->quiz.text;
        step["quiz"] = quiz;
    }
    const QString event = seen_.isEmpty() ? QString() : seen_.last().section('\t', 0, 0);
    const bool passed = quizPassed_ || tryPassed_ || passed_ || predictionPassed_;
    QString said = card_ && card_->isVisible() ? card_->feedbackText() : feedback();
    step["last_outcome"] = QJsonObject{{"event", event}, {"feedback", said}, {"passed", passed}};
    QJsonArray checkpoints;
    if (!own_)
        for (auto it = session_.lesson().checkpoints.cbegin(); it != session_.lesson().checkpoints.cend(); ++it)
            checkpoints.append(it.key());
    return {{"active", true}, {"lesson", QJsonObject{{"id", session_.lesson().id}, {"title", session_.lesson().title}}},
            {"state", states[int(session_.state())]}, {"steps", session_.lesson().steps.size()},
            {"done", session_.completedCount()}, {"skipped", session_.skippedCount()}, {"reviewing", session_.reviewing()},
            {"step", step}, {"checkpoints", checkpoints}};
}

bool Player::noteHelpUsed(QString *why)
{
    if (session_.state() != Session::State::Active || !session_.currentStep()) {
        if (why) *why = "no lesson step is running";
        return false;
    }
    session_.noteShown();   // as Show me (D-251): "with help" in the recap
    saveProgress();
    render();
    return true;
}

QString Player::agentGuard(const QString &helpId, const QString &objectName) const
{
    const auto *s = session_.currentStep();
    if (!s || (session_.state() != Session::State::Active && session_.state() != Session::State::Paused)) return {};
    // The learner's own controls that move the lesson on (D-246).
    static const QStringList moving = {"tutorialContinue", "tutorialCardPrimary", "tutorialCheck", "tutorialQuizCheck",
                                       "tutorialTryCheck", "tutorialPredictRecord", "coachSkip"};
    const QString object = objectName.isEmpty() ? helpId.section('.', 1) : objectName;
    if (moving.contains(object) || object.startsWith("tutorialQuizChoice") || object.startsWith("tutorialPredict_"))
        return "the lesson's own control: the learner presses it";
    // The step's completing target and the tour stop now ringed.
    for (const QString &target : {s->target, viewedTarget()}) {
        if (target.isEmpty()) continue;
        if (helpId == target || (!helpId.isEmpty() && helpId == controlTarget(target)))
            return "the current lesson step's target: the learner operates it";
        if (const auto *e = Help::find(controlTarget(target)); e && !object.isEmpty() && e->object == object)
            return "the current lesson step's target: the learner operates it";
        if (const auto *t = findTarget(target); t && !object.isEmpty() && t->objectName == object)
            return "the current lesson step's target: the learner operates it";
    }
    return {};
}

} // namespace Tutorial

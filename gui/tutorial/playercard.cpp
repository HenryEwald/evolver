// Guided tutorials, overlay coach (overlay-coach-plan.md, D-251): the
// player's card presentation. The card shows the same session state as the
// Lesson panel (the dock) and calls the same Player methods its buttons do;
// it sends nothing to the engine. A workspace change is the learner's own
// click: the coach rings the workspace button and offers "Go to W".
#include "tutorial/player.h"
#include "../appsettings.h"
#include "tutorial/card.h"
#include "learn/index.h"
#include "tutorial/coach.h"
#include "tutorial/lessonmap.h"
#include "tutorial/quizview.h"
#include "tutorial/tryview.h"
#include "tutorial/exerciseview.h"
#include "help/controllocator.h"
#include "ide/feeditor.h"

#include <QButtonGroup>
#include <QDockWidget>
#include <QEasingCurve>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QListWidget>
#include <QMainWindow>
#include <QPushButton>
#include <QRegularExpression>
#include <QAction>
#include <QRadioButton>
#include <QSettings>
#include <QTextDocument>
#include <QTime>
#include <QTimer>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include <cmath>

namespace Tutorial {

namespace {
QString rich(const QString &text)
{
    if (Qt::mightBeRichText(text)) return text;
    return text.toHtmlEscaped().replace("\n", "<br>");
}
QLabel *cardLabel(const char *name)
{
    auto *l = new QLabel;
    l->setObjectName(name);
    l->setWordWrap(true);
    l->setTextFormat(Qt::RichText);
    return l;
}
QPushButton *cardButton(const char *name, const QString &text)
{
    auto *b = new QPushButton(text);
    b->setObjectName(name);
    return b;
}
} // namespace

PresentationScope::PresentationScope(const QString &mode)
{
    auto settings=appSettings();
    had = settings.contains("tutorials/presentation");
    was = settings.value("tutorials/presentation").toString();
    settings.setValue("tutorials/presentation", mode);
}

PresentationScope::~PresentationScope()
{
    auto settings=appSettings();
    if (had) settings.setValue("tutorials/presentation", was);
    else settings.remove("tutorials/presentation");
}

QString Player::kindOf(const Step &s)
{
    // The loader names every step's kind; version 1 steps get it inferred.
    return s.kind.isEmpty() ? inferKind(s) : s.kind;
}

void Player::setPresentation(const QString &mode)
{
    const QString m = mode == "panel" ? "panel" : "coach";
    appSettings().setValue("tutorials/presentation", m);
    if (m == presentation_) return;
    presentation_ = m;
    if (presentationChanged) presentationChanged(m);
    if (cardOpen_) {
        if (coachMode()) dock_->hide();
        else {
            dock_->show();
            dock_->raise();
        }
    }
    seenRing_ = settledRing_ = QRect();
    placedKey_.clear();
    activityKey_.clear();
    render();
    refresh();
}

bool Player::settling() const
{
    return settleTimer_ && settleTimer_->isActive();
}

bool Player::hopping() const
{
    const auto *c = session_.currentStep();
    return session_.state() == Session::State::Active && !session_.reviewing() && c && !c->workspace.isEmpty()
           && host_.workspace && host_.workspace() != c->workspace;
}

void Player::buildCard()
{
    card_ = new Card(host_.window);
    card_->onPrimary = [this] {
        if (auto action = primaryAction_) action();
    };
    card_->onHelp = [this](int i) {
        if (i >= 0 && i < helpActions_.size() && helpActions_[i]) {
            auto action = helpActions_[i];
            action();
        }
    };
    card_->onBack = [this] {
        // A tour's Back moves one stop first.
        if (!session_.reviewing() && session_.stop() > 0) { previousStop(); return; }
        reviewStep((session_.reviewing() ? session_.viewed() : session_.current()) - 1);
    };
    card_->onPause = [this] {
        if (session_.state() == Session::State::Active || session_.state() == Session::State::Paused) togglePause();
    };
    card_->onRestore = [this] { askRestore(false, false); };
    card_->onSkip = [this] { skipKnown(); };
    card_->onMap = [this] { toggleMap(); };
    card_->onLink = [this](const QString &url) {
        if (auto open = openUrl) open(url);
    };
    card_->onAskAgent = [this] {
        if (auto ask = askAgent) ask();
    };
    card_->onLeave = [this](bool toLearn) {
        leave(toLearn);
    };
    map_ = new LessonMap(host_.window);
    map_->onRow = [this](int index) {
        if (index == session_.current()) returnToCurrent();
        else reviewStep(index);
    };
    map_->onClosed = [this] {
        if (card_->isVisible()) card_->primaryButton()->setFocus(Qt::OtherFocusReason);
    };
    pill_ = new Pill(host_.window);
    pill_->onAction = [this] {
        if (runningPill_) stopRunning();
        else if (session_.state() == Session::State::Paused) togglePause();
    };
    runTimer_ = new QTimer(this);
    runTimer_->setSingleShot(true);
    runTimer_->setInterval(600);
    connect(runTimer_, &QTimer::timeout, this, [this] {
        if (runCommand_.isEmpty() || session_.state() != Session::State::Active) return;
        runningPill_ = true;
        runTick_->start();
        render();
    });
    runTick_ = new QTimer(this);
    runTick_->setInterval(250);   // D-259: the progress ring moves smoothly
    connect(runTick_, &QTimer::timeout, this, [this] { renderPill(); });
    settleTimer_ = new QTimer(this);
    settleTimer_->setInterval(16);
    connect(settleTimer_, &QTimer::timeout, this, [this] { settleTick(); });
    cardAnim_ = new QVariantAnimation(this);
    cardAnim_->setDuration(180);
    cardAnim_->setEasingCurve(QEasingCurve::OutCubic);
    connect(cardAnim_, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { card_->move(v.toPoint()); });
    clock_.start();
}

QRect Player::currentRingTarget() const
{
    if (session_.state() != Session::State::Active) return QRect();
    if (hopping()) return targetRect("workspace." + session_.currentStep()->workspace.toLower());
    const QString t = viewedTarget();
    return !t.isEmpty() ? targetRect(t) : QRect();
}

void Player::feedCoach(const QRect &primary)
{
    const QRect ring = hopping() ? currentRingTarget() : primary;
    if (ring == seenRing_ && !settleTimer_->isActive()) {
        // Unchanged: small layout updates never move the card (keepPlacement).
        if (ring == settledRing_) placeCardNow();
        return;
    }
    if (ring != seenRing_) {
        // A new rectangle: it must hold still for two frames (300 ms at most)
        // before the ring and the card move.
        seenRing_ = ring;
        settle_.reset(clock_.elapsed());
        settle_.feed(ring, clock_.elapsed());
        settleTrace_ = {ring};
        settleTimer_->start();
    }
}

void Player::settleTick()
{
    const QRect ring = currentRingTarget();
    if (ring != seenRing_) seenRing_ = ring;
    settleTrace_ << ring;
    if (!settle_.feed(ring, clock_.elapsed())) return;
    settleTimer_->stop();
    settledRing_ = ring;
    refresh();
    placeCardNow();
}

void Player::moveCard(const QPoint &to)
{
    cardAnim_->stop();
    if (!card_->isVisible() || Coach::reduceMotion() || card_->pos() == to) {
        card_->move(to);
        return;
    }
    cardAnim_->setStartValue(card_->pos());
    cardAnim_->setEndValue(to);
    cardAnim_->start();
}

void Player::placeCardNow(bool force)
{
    if (!card_ || !card_->isVisible()) return;
    card_->fitHeight(host_.window->height() - 24);   // the same 12 px margin placeCard keeps
    card_->adjustSize();
    const QSize size(card_->width(), card_->hasHeightForWidth() ? card_->heightForWidth(card_->width()) : card_->sizeHint().height());
    if (card_->height() != size.height()) card_->resize(size);
    const QString workspace = host_.workspace ? host_.workspace() : QString();
    // A card the learner dragged stays put until the lesson moves to another workspace.
    if (!card_->draggedFor().isEmpty()) {
        if (card_->draggedFor() == workspace) return;
        card_->clearDrag();
        force = true;
    }
    card_->setDragKey(workspace);
    const bool active = session_.state() == Session::State::Active;
    const QString key = QString("%1|%2|%3").arg(int(session_.state())).arg(session_.viewed()).arg(hopping());
    // A new step is placed against its target as it is now, so the card is
    // at its final place in the first frame when the target holds still; the
    // settle check places it again only if the target moved meanwhile.
    const QRect target = !active ? QRect() : key != placedKey_ ? currentRingTarget() : settledRing_;
    if (!force && key == placedKey_ && keepPlacement(placedTarget_, placedCard_, target, size)) return;
    CardRequest q;
    q.bounds = host_.window->rect().adjusted(12, 12, -12, -12);
    q.target = target;
    q.card = size;
    q.placement = "auto";
    placement_ = placeCard(q);
    placedKey_ = key;
    placedTarget_ = target;
    placedCard_ = size;
    moveCard(placement_.rect.topLeft());
}

Coach *Player::floatingCoach() const
{
    return static_cast<Coach *>(floatCoach_.data());
}

QWidget *Player::resolveFloating(const QString &targetId) const
{
    if (!controlTarget(targetId).isEmpty()) {
        // A floating panel or a dialog.
        auto *c = targetControl(targetId);
        return Help::exposed(c) && c->window() != host_.window ? c : nullptr;
    }
    const auto *info = findTarget(targetId);
    if (!info) return nullptr;
    for (auto *c : host_.window->findChildren<QWidget *>(info->objectName)) {
        auto *dock = qobject_cast<QDockWidget *>(c->window());
        if (!c->isVisible() || !dock || !dock->isFloating() || c->visibleRegion().isEmpty()) continue;
        return c;
    }
    return nullptr;
}

void Player::feedFloating(const Step *s)
{
    const QString t = s ? viewedTarget() : QString();
    QWidget *c = coachMode() && session_.state() == Session::State::Active && !t.isEmpty() && targetRect(t).isNull()
                     ? resolveFloating(t) : nullptr;
    if (!c) {
        if (floatCoach_) floatCoach_->hide();
        return;
    }
    QWidget *window = c->window();
    if (!floatCoach_ || floatCoach_->parentWidget() != window) {
        delete floatCoach_;
        floatCoach_ = new Coach(window);
        floatCoach_->setObjectName("tutorialFloatOverlay");
    }
    const QRect visible = c->visibleRegion().boundingRect();
    const QRect r(c->mapTo(window, visible.topLeft()), visible.size());
    auto *layer = floatingCoach();
    layer->setScene({Coach::Ring{r, 0, true}}, {}, Coach::ScrimPolicy::None);
    layer->show();
    layer->raise();
}

void Player::toggleMap()
{
    if (!map_ || !cardOpen_ || !session_.lesson().valid()) return;
    if (map_->isOpen()) { map_->close(); return; }
    renderCard();   // fresh rows
    int top = 0;
    if (auto *bar = host_.window->findChild<QWidget *>("workspaceBar"); bar && bar->isVisible())
        top = bar->mapTo(host_.window, QPoint(0, bar->height())).y();
    map_->open(top);
}

bool Player::stopRunning()
{
    QAction *action = nullptr;
    resolve("evolve.stop", &action);
    if (!action) action = host_.window->findChild<QAction *>("stopAction");
    if (!action || !action->isEnabled()) return false;
    action->trigger();   // the learner's click on the pill's Stop
    return true;
}

void Player::updateChip()
{
    if (!host_.lessonChip) return;
    const auto &l = session_.lesson();
    const bool show = cardOpen_ && !guide_ && l.valid() && session_.state() != Session::State::Exited;
    host_.lessonChip(l.title, session_.passedCount(), int(l.steps.size()), show);
}

void Player::renderPill()
{
    if (!pill_) return;
    const bool show = coachMode() && cardOpen_
                      && (runningPill_ || session_.state() == Session::State::Paused);
    if (!show) {
        pill_->hide();
        return;
    }
    if (runningPill_) {
        const qint64 s = (clock_.elapsed() - runStart_) / 1000;
        const QString word = runCommand_.trimmed().section(QRegularExpression("[\\s;(]"), 0, 0);
        pill_->present(QString("Running %1 \u00B7 %2:%3").arg(word).arg(s / 60).arg(s % 60, 2, 10, QChar('0')),
                       "Stop", true);
        // D-259: the published progress of the run, timed on the GUI clock.
        if (host_.liveProgress && host_.liveProgressFrames)
            runProgress_.sample(clock_.elapsed(), host_.liveProgressFrames(), host_.liveProgress());
        pill_->setDetail(Pill::detailFor(runProgress_, runCommand_));
    } else {
        pill_->setDetail(std::nullopt);
        pill_->present(QString("Paused \u00B7 Step %1 of %2").arg(session_.current() + 1).arg(session_.lesson().steps.size()),
                       "Resume", false);
    }
}

void Player::renderCard()
{
    if (!card_) return;
    updateChip();
    renderPill();
    if (map_) {
        QList<LessonMap::Row> rows;
        const auto &steps = session_.lesson().steps;
        bool seenWorkspace = false;
        for (int i = 0; i < steps.size(); ++i) {
            LessonMap::Row r;
            r.index = i;
            r.kind = kindOf(steps[i]);
            r.title = steps[i].title;
            if (!steps[i].workspace.isEmpty()) {
                r.workspace = steps[i].workspace;
                seenWorkspace = true;
            } else {
                r.workspace = seenWorkspace ? "Finish" : "Start";
            }
            r.current = i == session_.current();
            const StepHelp h = session_.help(i);
            if (r.current && session_.state() == Session::State::Active) r.state = "current";
            else if (session_.completed(i)) r.state = h.retries > 0 ? "retried" : session_.assisted(i) ? "with help" : "done";
            else if (session_.skipped(i)) r.state = "skipped";
            r.reachable = session_.state() != Session::State::Intro && i <= session_.current();
            rows << r;
        }
        map_->setRows(session_.lesson().title, rows);
    }
    const auto &lesson = session_.lesson();
    const auto state = session_.state();
    const bool show = coachMode() && cardOpen_ && state != Session::State::Exited;
    // Paused, or a learner's command is running: the pill replaces the card.
    if (!show || state == Session::State::Paused || runningPill_) {
        cardAnim_->stop();
        card_->hide();
        return;
    }
    primaryAction_ = nullptr;
    helpActions_.clear();
    QStringList help;
    QString restore;   // the last card's way back on the user's own model or design
    const int total = lesson.steps.size();
    const bool running = state == Session::State::Active || state == Session::State::Paused;
    const Step *s = running ? session_.viewedStep() : nullptr;
    const Step *c = session_.currentStep();
    const bool current = state == Session::State::Active && !session_.reviewing() && c;
    const QString kind = s ? kindOf(*s) : QString();
    card_->setAskAgent(bool(askAgent) && running);   // D-258 Task 17

    // The activity widgets are built per step and updated in place, so a
    // choice or focus survives a redraw.
    const QString key = QString("%1|%2|%3|%4|%5|%6").arg(int(state)).arg(session_.viewed()).arg(int(context_)).arg(kind)
                            .arg(lesson.id).arg(session_.token());
    const bool rebuild = key != activityKey_;
    if (rebuild) {
        activityKey_ = key;
        actWaiting_ = actResult_ = actHelp_ = actQuestion_ = nullptr;
        actChoices_.clear();
        actNextBlank_ = actProblem_ = actRestore_ = nullptr;
        actQuiz_ = nullptr;
        actTry_ = nullptr;
        actNext_ = nullptr;
        predictChoice_.clear();
    }
    QWidget *activity = rebuild ? new QWidget : card_->activity();
    QVBoxLayout *layout = nullptr;
    if (rebuild) {
        activity->setObjectName("tutorialCardActivity");
        layout = new QVBoxLayout(activity);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(6);
    }
    Card::Feedback fbState = Card::Feedback::None;
    QString fbText;
    // Before the start it says why the start was refused.
    if (!feedbackText_.isEmpty() && state != Session::State::Exited) {
        fbState = feedbackError_ ? Card::Feedback::TryAgain : Card::Feedback::Correct;
        fbText = rich(filled(feedbackText_));
    }

    if (!lesson.valid()) {
        card_->setStep(0, 0, QString(), 0);
        card_->setStepLabel("Lesson");
        card_->setTitle("This lesson could not open");
        QStringList lines;
        for (int i = 0; i < diagnostics_.size() && i < 8; ++i) lines << diagnostics_[i].text().toHtmlEscaped();
        if (diagnostics_.size() > 8) lines << QString("… and %1 more").arg(diagnostics_.size() - 8);
        card_->setText(lines.join("<br>"));
        card_->setPrimary("Close", true);
        primaryAction_ = [this] { close(); };
        card_->setBack(false, false);
    } else if (state == Session::State::Intro) {
        card_->setStep(0, total, QString(), 0);
        card_->setStepLabel(QString("Lesson · %1 steps").arg(total));
        card_->setTitle(lesson.title);
        QStringList parts;
        if (!lesson.summary.isEmpty()) parts << rich(lesson.summary);
        if (!lesson.objective.isEmpty()) parts << "<b>You will learn:</b> " + rich(lesson.objective);
        if (!lesson.requires_.isEmpty()) parts << "<b>Before you start:</b> " + rich(lesson.requires_);
        if (!lesson.result.isEmpty()) parts << "<b>Expected result:</b> " + rich(lesson.result);
        card_->setText(parts.join("<br><br>"));
        card_->setPrimary(startButton_->text(), true);
        primaryAction_ = [this] { startPressed(); };
        if (ownRefused_ && lesson.runsOn.contains("practice")) {
            help << "Try again";
            helpActions_ << [this] { start(askedResume_, askedFrom_, RunOn::Own); };
        } else if (resumeIndex_ >= 0 && !ownRefused_) {
            help << QString("Resume at step %1").arg(resumeIndex_ + 1);
            helpActions_ << [this] { start(true); };
        }
        card_->setBack(false, false);
    } else if (state == Session::State::Finished) {
        card_->setStep(total, total, "recap", 1);
        card_->setStepLabel(preview_ && !testing_ ? "Preview complete" : "Lesson complete");
        card_->setTitle(lesson.title);
        QStringList lines;
        for (const auto &l : recapLines(session_)) lines << l.toHtmlEscaped();
        if (const QString byWorkspace = workspaceRecap(session_); !byWorkspace.isEmpty()) lines << "<b>" + byWorkspace.toHtmlEscaped() + "</b>";
        const auto back = onDesign_ ? designBack(false) : DesignBack();
        if (onDesign_) lines << "<br>" + (!back.changed ? QString("Your design is as it was before the tutorial.") : back.why.isEmpty()
                                          ? QString("Undo the tutorial's changes takes them back all at once. Redo in Design brings them back.") : back.why.toHtmlEscaped());
        else if (own_) lines << "<br>Your model from before the tutorial is in the checkpoint \"" + ownLabel_.toHtmlEscaped() + "\".";
        if (const auto skills = gainedSkills(); !skills.isEmpty())
            lines << "<br><b>Skills from this tutorial</b>" << skills.join("\n").toHtmlEscaped().split('\n');
        card_->setText(lines.join("<br>"));
        const auto *next = nextLesson();
        if (rebuild) {
            // What comes next: Learn, at the next tutorial or at this one.
            actNext_ = cardButton("coachNextLesson", QString());
            connect(actNext_, &QPushButton::clicked, this, [this] {
                if (const auto *e = nextLesson()) leave(true, e->id);
            });
            layout->addWidget(actNext_, 0, Qt::AlignLeft);
            auto *learn = cardButton("coachBackToLearn", "Back to Learn");
            connect(learn, &QPushButton::clicked, this, [this] { leave(true); });
            layout->addWidget(learn, 0, Qt::AlignLeft);
        }
        if (actNext_) {
            actNext_->setText(next ? "Next: " + QString(next->title).replace('&', "&&") : QString());
            actNext_->setVisible(next);
        }
        if (own_) restore = !onDesign_ ? "Put my model back" : back.changed && back.why.isEmpty() ? "Undo the tutorial's changes" : "";
        card_->setPrimary(own_ && (!onDesign_ || back.changed) ? "Keep the changes" : "Finish", true);
        primaryAction_ = [this] { close(); };
        card_->setBack(false, false);
    } else if (s) {
        // A tour's stops fill its step's share of the progress bar.
        const double share = current && !s->stops.isEmpty() ? double(session_.stop()) / s->stops.size() : 0;
        card_->setStep(session_.viewed() + 1, total, kind, (session_.passedCount() + share) / qMax(1, total));
        if (guide_) card_->setStepLabel("Quick guide");
        card_->setTitle(s->title);
        card_->setText(rich(filled(s->text)));
        card_->setBack(true, (session_.reviewing() ? session_.viewed() : session_.current()) > 0 || (current && session_.stop() > 0));
        if (guide_) card_->setBack(false, false);
        switch (context_) {
        case Context::Review:
            fbState = Card::Feedback::Info;
            fbText = "You are reviewing an earlier step. Its action is not replayed.";
            card_->setPrimary("Return to the current step", true);
            primaryAction_ = [this] { returnToCurrent(); };
            break;
        case Context::Workspace:
            card_->setText(rich(c->workspace == "Evolve" || c->workspace == "Editor" || c->workspace == "Design"
                                    ? "This step is in " + c->workspace + ". Switch with the ringed button, or here."
                                    : filled(s->text)));
            card_->setPrimary("Go to " + c->workspace, true);
            // The learner's click; the lesson never switches workspace by itself.
            primaryAction_ = [this] {
                if (const auto *step = session_.currentStep()) host_.selectWorkspace(step->workspace);
            };
            break;
        case Context::Known:
            fbState = Card::Feedback::Info;
            fbText = skipText();
            card_->setPrimary("Do it anyway", true);
            primaryAction_ = [this] { doAnyway(); };
            break;
        case Context::Model:
        case Context::Document:
        case Context::Target:
            fbState = Card::Feedback::Info;
            fbText = rich(contextLabel_->text());
            card_->setPrimary(contextButton_->text(), !(context_ == Context::Model && practiceCopy().isEmpty()));
            primaryAction_ = [this] { runContext(); };
            break;
        case Context::None:
            break;
        }
        if (context_ == Context::None) {
            const bool attached = exercise_ && exercise_->alive();
            if (kind == "read" || kind == "recap") {   // both complete on continue
                card_->setPrimary(guide_ ? "Done" : session_.viewed() + 1 == total ? "Finish" : "Next", current);
                primaryAction_ = [this] { continueStep(); };
            } else if (kind == "action") {
                if (rebuild) {
                    actWaiting_ = cardLabel("tutorialCardWaiting");
                    layout->addWidget(actWaiting_);
                }
                const QString label = targetLabel(s->target);
                const auto *e = findEvent(s->complete);
                if (actWaiting_)
                    actWaiting_->setText(QString::fromUtf8("⏳ ") + "Waiting for "
                                         + (!label.isEmpty() ? label : e ? e->description : s->complete).toHtmlEscaped());
                card_->setPrimary("Next", false);
            } else if (kind == "blank" || kind == "repair") {
                if (rebuild) {
                    actResult_ = cardLabel("tutorialCardCheckResult");
                    layout->addWidget(actResult_);
                    auto *row = new QHBoxLayout;
                    if (kind == "blank") {
                        actNextBlank_ = cardButton("tutorialCardNextBlank", "Next blank");
                        actNextBlank_->setToolTip("Selects the next blank in the practice copy (F8; Shift+F8 goes back)");
                        connect(actNextBlank_, &QPushButton::clicked, this, [this] { nextBlank(1); });
                        row->addWidget(actNextBlank_);
                    } else {
                        actProblem_ = cardButton("tutorialCardShowProblem", "Show the problem");
                        connect(actProblem_, &QPushButton::clicked, this, [this] { showProblem(); });
                        row->addWidget(actProblem_);
                    }
                    actRestore_ = cardButton("tutorialCardRestore", "Restore in a fresh copy");
                    connect(actRestore_, &QPushButton::clicked, this, [this] { restoreExercise(); });
                    row->addWidget(actRestore_);
                    row->addStretch();
                    layout->addLayout(row);
                }
                if (actResult_) {
                    actResult_->setVisible(!checkText_.isEmpty());
                    actResult_->setText((checkError_ ? QString::fromUtf8("⚠ ") : passed_ ? QString::fromUtf8("✓ ") : "• ")
                                        + rich(checkText_));
                }
                if (actNextBlank_) actNextBlank_->setEnabled(attached);
                if (actProblem_) actProblem_->setEnabled(attached);
                if (actRestore_) actRestore_->setVisible(attached && exercise_->anyLost());
                if (passed_ && attached) {
                    card_->setPrimary("Next", current);
                    primaryAction_ = [this] { continueStep(); };
                } else {
                    card_->setPrimary(checkRunning() ? "Checking..." : kind == "repair" ? "Check repair" : "Check answer",
                                      current && attached && !checkRunning());
                    primaryAction_ = [this] { checkAnswer(); };
                }
            } else if (kind == "predict") {
                if (rebuild) {
                    actQuestion_ = cardLabel("tutorialCardPredictQuestion");
                    layout->addWidget(actQuestion_);
                    auto *group = new QButtonGroup(activity);
                    for (const auto &d : directions()) {
                        if (!s->predict.choices.contains(d)) continue;
                        auto *r = new QRadioButton("It " + directionText(d));
                        r->setObjectName("tutorialCardPredict_" + d);
                        group->addButton(r);
                        layout->addWidget(r);
                        actChoices_ << r;
                        connect(r, &QRadioButton::toggled, this, [this, d](bool on) {
                            if (on) predictChoice_ = d;
                        });
                    }
                    actResult_ = cardLabel("tutorialCardPredictResult");
                    layout->addWidget(actResult_);
                }
                if (actQuestion_) actQuestion_->setText(rich(s->predict.question));
                for (auto &r : actChoices_)
                    if (r) r->setEnabled(predicted_.isEmpty() && !predictionPassed_);
                if (actResult_) {
                    actResult_->setVisible(!predictionText_.isEmpty());
                    actResult_->setText((predictionPassed_ ? QString::fromUtf8("✓ ") : predictionError_ ? QString::fromUtf8("⚠ ") : "• ")
                                        + rich(predictionText_));
                }
                if (predictionPassed_) {
                    card_->setPrimary("Next", current);
                    primaryAction_ = [this] { continueStep(); };
                } else if (predicted_.isEmpty()) {
                    card_->setPrimary("Record prediction", current);
                    primaryAction_ = [this] {
                        if (!predictChoice_.isEmpty()) { predict(predictChoice_); return; }
                        predictionText_ = "Choose what you expect first.";
                        predictionError_ = true;
                        render();
                    };
                } else {
                    card_->setPrimary("Run to compare", false);
                    help << (s->predict.retry == "fresh" && !practiceCopy().isEmpty() ? "Predict again (fresh copy)"
                                                                                           : "Predict again");
                    helpActions_ << [this] { retryPrediction(); };
                }
            } else if (kind == "tour") {
                // Dots above the stop's own heading; the step's title stays on top.
                const int stop = current ? session_.stop() : 0, stops = s->stops.size();
                if (rebuild) {
                    actWaiting_ = cardLabel("tutorialCardDots");
                    layout->addWidget(actWaiting_);
                    actQuestion_ = cardLabel("tutorialCardStop");
                    layout->addWidget(actQuestion_);
                }
                QString dots;
                for (int i = 0; i < stops; ++i) dots += i <= stop ? QString::fromUtf8("\u25CF ") : QString::fromUtf8("\u25CB ");
                if (actWaiting_) {
                    actWaiting_->setText(dots.trimmed());
                    actWaiting_->setAccessibleName(QString("Stop %1 of %2").arg(stop + 1).arg(stops));
                }
                if (actQuestion_ && stop < stops)
                    actQuestion_->setText("<b>" + s->stops[stop].title.toHtmlEscaped() + "</b><br>" + rich(filled(s->stops[stop].text)));
                card_->setPrimary(stop + 1 < stops ? "Next" : "Finish tour", current);
                primaryAction_ = [this] { continueStep(); };
            } else if (kind == "quiz" && s->quiz.type != "hotspot") {
                if (rebuild || !actQuiz_) {
                    auto *view = new QuizView(s->quiz);
                    view->onSubmit = [this] {
                        if (quizPassed_) continueStep();
                        else checkQuizAnswer();
                    };
                    if (activity && activity->layout()) activity->layout()->addWidget(view);
                    actQuiz_ = view;
                }
                if (auto *view = static_cast<QuizView *>(actQuiz_.data())) view->setLocked(quizPassed_ || !current);
                if (!quizText_.isEmpty()) {
                    fbState = quizPassed_ ? Card::Feedback::Correct : Card::Feedback::TryAgain;
                    fbText = quizText_;
                }
                if (quizPassed_) {
                    card_->setPrimary("Next", current);
                    primaryAction_ = [this] { continueStep(); };
                } else {
                    card_->setPrimary("Check", current);
                    primaryAction_ = [this] { checkQuizAnswer(); };
                }
            } else if (kind == "quiz" && s->quiz.type == "hotspot") {
                // The coach captures clicks on the ringed target; the view says
                // which region was hit. Nothing is selected or sent.
                if (rebuild) {
                    actQuestion_ = cardLabel("tutorialCardHotspot");
                    layout->addWidget(actQuestion_);
                }
                const auto *info = findTarget(s->quiz.hotspotTarget);
                if (actQuestion_)
                    actQuestion_->setText("<b>" + s->quiz.question.toHtmlEscaped() + "</b><br>Click in the ringed "
                                          + (info ? info->label : s->quiz.hotspotTarget).toHtmlEscaped() + ".");
                if (!quizText_.isEmpty()) {
                    fbState = quizPassed_ ? Card::Feedback::Correct : Card::Feedback::TryAgain;
                    fbText = quizText_;
                }
                card_->setPrimary(quizPassed_ ? "Next" : "Click your answer", current && quizPassed_);
                primaryAction_ = [this] { continueStep(); };
            } else if (kind == "try") {
                if (rebuild || !actTry_) {
                    auto *view = new TryView(s->tryIt);
                    if (activity && activity->layout()) activity->layout()->addWidget(view);
                    actTry_ = view;
                }
                if (auto *view = static_cast<TryView *>(actTry_.data())) view->setResults(tryResults_);
                bool couldNot = false;
                for (const auto &r : tryResults_) couldNot |= r.state == CriterionResult::CouldNotCheck;
                if (tryChecked_ && tryPassed_) {
                    fbState = Card::Feedback::Correct;
                    fbText = "<b>Pass.</b> " + rich(s->success.isEmpty() ? QString("Every criterion is met.") : filled(s->success));
                } else if (tryChecked_) {
                    fbState = couldNot ? Card::Feedback::CouldNotCheck : Card::Feedback::TryAgain;
                    fbText = couldNot ? QString("<b>Could not check.</b> A value is not available yet.") : QString("<b>Not yet.</b>");
                }
                if (!tryNote_.isEmpty()) {
                    if (fbState == Card::Feedback::None) fbState = Card::Feedback::Info;
                    fbText += (fbText.isEmpty() ? QString() : QString(" ")) + rich(tryNote_);
                }
                if (tryChecked_ && tryPassed_) {
                    card_->setPrimary("Next", current);
                    primaryAction_ = [this] { continueStep(); };
                } else if (tryChecked_ && !tryCheckpoint(*s).isEmpty()) {
                    card_->setPrimary("Retry from " + s->tryIt.checkpoint, current);
                    primaryAction_ = [this] { retryTry(); };
                } else {
                    card_->setPrimary(tryChecked_ ? "Check again" : "Check my result", current);
                    primaryAction_ = [this] { checkTry(); };
                }
            } else if (kind == "challenge") {
                if (rebuild) {
                    actWaiting_ = cardLabel("tutorialCardChallenge");
                    layout->addWidget(actWaiting_);
                }
                if (actWaiting_) actWaiting_->setText(rich(challengeText()));
                card_->setPrimary("Next", false);
            }
        }
        // Progressive help: hints, then the manual, then the solution.
        if (current && context_ != Context::Known) {
            if (!s->hints.isEmpty() && session_.hintsShown() < s->hints.size()) {
                help << (session_.hintsShown() > 0 ? "Another hint" : "Hint");
                helpActions_ << [this] { showHint(); };
            }
            if (!s->manual.isEmpty() && (s->hints.isEmpty() || session_.hintsShown() > 0)) {
                help << "Manual";
                helpActions_ << [this] { openManual(); };
            }
            if (kind == "try" && !tryPassed_) {
                // Show me rings the right control (and types a console command, unsent).
                help << "Show me";
                helpActions_ << [this] { showMe(); };
                if (tryChecked_ && !tryCheckpoint(*s).isEmpty()) {
                    help << "Check again";
                    helpActions_ << [this] { checkTry(); };
                }
            } else if (!s->solution.isEmpty() && !session_.solutionShown()) {
                help << (s->answerStep() ? "Reveal answer" : "Show solution");
                helpActions_ << [this] { showSolution(); };
            }
            while (help.size() > 3) {
                help.removeAt(help.size() - 2);   // keep the solution as the last resort
                helpActions_.removeAt(helpActions_.size() - 2);
            }
            QStringList shown;
            for (int i = 0; i < session_.hintsShown() && i < s->hints.size(); ++i)
                shown << QString("<b>Hint %1:</b> %2").arg(i + 1).arg(rich(s->hints[i]));
            if (session_.manualShown())
                shown << "<b>Manual:</b> " + rich(s->manual) + (manualUrl_.isEmpty() ? " (not installed)" : " (opened)");
            if (session_.solutionShown()) shown << "<b>Solution:</b> " + rich(s->solution);
            if (!actHelp_ && activity && activity->layout()) {
                actHelp_ = cardLabel("tutorialCardHelpText");
                activity->layout()->addWidget(actHelp_);
            }
            if (actHelp_) {
                actHelp_->setVisible(!shown.isEmpty());
                actHelp_->setText(shown.join("<br>"));
            }
        } else if (actHelp_) {
            actHelp_->hide();
        }
    }
    if (const QString busy = busyText(); !busy.isEmpty()) {
        fbState = Card::Feedback::Info;
        fbText = busy;
        card_->setPrimary(saving_ ? "Saving a checkpoint" : "Putting your model back", false);
        card_->setBack(false, false);
        help.clear();
        helpActions_.clear();
    }
    card_->setSkip(s && context_ == Context::Known);
    card_->setRestore(restoring_ ? QString() : restore);
    card_->setReach(reach_.isEmpty() ? QString() : "<b>How to reach it:</b> " + rich(reach_));
    card_->setHelp(help);
    card_->setFeedback(fbState, fbText);
    card_->setPaused(state == Session::State::Paused);
    if (rebuild) card_->setActivity(activity->layout()->count() ? activity : (delete activity, nullptr));
    const bool wasHidden = !card_->isVisible();
    card_->show();
    card_->raise();
    placeCardNow(wasHidden);
}

} // namespace Tutorial

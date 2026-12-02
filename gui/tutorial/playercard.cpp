// Guided tutorials, overlay coach (overlay-coach-plan.md, D-251): the
// player's card presentation. The card shows the same session state as the
// Lesson panel (the dock) and calls the same Player methods its buttons do;
// it sends nothing to the engine. A workspace change is the learner's own
// click: the coach rings the workspace button and offers "Go to W".
#include "tutorial/player.h"
#include "tutorial/card.h"
#include "tutorial/coach.h"
#include "tutorial/exerciseview.h"
#include "ide/feeditor.h"

#include <QButtonGroup>
#include <QDockWidget>
#include <QEasingCurve>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMainWindow>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QTextDocument>
#include <QTimer>
#include <QVariantAnimation>
#include <QVBoxLayout>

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
    QSettings settings("SurfaceEvolver", "evolver-gui");
    had = settings.contains("tutorials/presentation");
    was = settings.value("tutorials/presentation").toString();
    settings.setValue("tutorials/presentation", mode);
}

PresentationScope::~PresentationScope()
{
    QSettings settings("SurfaceEvolver", "evolver-gui");
    if (had) settings.setValue("tutorials/presentation", was);
    else settings.remove("tutorials/presentation");
}

QString Player::kindOf(const Step &s)
{
    // Version 1 steps (Task 5 of overlay-coach-tasks.md): the kind follows
    // from the fields the step declares.
    if (s.exercise.present()) return s.exercise.repair.present() ? "repair" : "blank";
    if (s.predict.present()) return "predict";
    if (s.challenge.present()) return "challenge";
    if (s.complete == "continue") return "read";
    return "action";
}

void Player::setPresentation(const QString &mode)
{
    const QString m = mode == "panel" ? "panel" : "coach";
    QSettings("SurfaceEvolver", "evolver-gui").setValue("tutorials/presentation", m);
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
    card_->onBack = [this] { reviewStep((session_.reviewing() ? session_.viewed() : session_.current()) - 1); };
    card_->onPause = [this] {
        if (session_.state() == Session::State::Active || session_.state() == Session::State::Paused) togglePause();
    };
    card_->onMap = [this] {
        // The lesson map arrives with Task 6; until then the Lesson panel's outline is the map.
        setPresentation("panel");
    };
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
    const auto *s = session_.viewedStep();
    return s && !s->target.isEmpty() ? targetRect(s->target) : QRect();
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
        settleTimer_->start();
    }
}

void Player::settleTick()
{
    const QRect ring = currentRingTarget();
    if (ring != seenRing_) seenRing_ = ring;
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
    card_->adjustSize();
    const QSize size(card_->width(), card_->sizeHint().height());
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
    const QRect target = active ? settledRing_ : QRect();
    const QString key = QString("%1|%2|%3").arg(int(session_.state())).arg(session_.viewed()).arg(hopping());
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

void Player::renderCard()
{
    if (!card_) return;
    const auto &lesson = session_.lesson();
    const auto state = session_.state();
    const bool show = coachMode() && cardOpen_ && state != Session::State::Exited;
    if (!show) {
        cardAnim_->stop();
        card_->hide();
        return;
    }
    primaryAction_ = nullptr;
    helpActions_.clear();
    QStringList help;
    const int total = lesson.steps.size();
    const bool running = state == Session::State::Active || state == Session::State::Paused;
    const Step *s = running ? session_.viewedStep() : nullptr;
    const Step *c = session_.currentStep();
    const bool current = state == Session::State::Active && !session_.reviewing() && c;
    const QString kind = s ? kindOf(*s) : QString();

    // The activity widgets are built per step and updated in place, so a
    // choice or focus survives a redraw.
    const QString key = QString("%1|%2|%3|%4|%5").arg(int(state)).arg(session_.viewed()).arg(int(context_)).arg(kind)
                            .arg(lesson.id);
    const bool rebuild = key != activityKey_;
    if (rebuild) {
        activityKey_ = key;
        actWaiting_ = actResult_ = actHelp_ = actQuestion_ = nullptr;
        actChoices_.clear();
        actNextBlank_ = actProblem_ = actRestore_ = nullptr;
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
    if (!feedbackText_.isEmpty() && (running || state == Session::State::Finished)) {
        fbState = feedbackError_ ? Card::Feedback::TryAgain : Card::Feedback::Correct;
        fbText = rich(feedbackText_);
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
        primaryAction_ = [this] { start(false); };
        if (resumeIndex_ >= 0) {
            help << QString("Resume at step %1").arg(resumeIndex_ + 1);
            helpActions_ << [this] { start(true); };
        }
        card_->setBack(false, false);
    } else if (state == Session::State::Finished) {
        card_->setStep(total, total, "recap", 1);
        card_->setStepLabel(preview_ ? "Preview complete" : "Lesson complete");
        card_->setTitle(lesson.title);
        QStringList lines;
        for (const auto &l : recapLines(session_)) lines << l.toHtmlEscaped();
        card_->setText(lines.join("<br>"));
        card_->setPrimary("Finish", true);
        primaryAction_ = [this] { close(); };
        card_->setBack(false, false);
    } else if (state == Session::State::Paused) {
        card_->setStep(session_.current() + 1, total, kind, double(session_.completedCount()) / qMax(1, total));
        card_->setStepLabel(QString("Paused · step %1 of %2").arg(session_.current() + 1).arg(total));
        card_->setTitle(s ? s->title : QString());
        card_->setText("The lesson is paused. Nothing you do now completes a step.");
        card_->setPrimary("Resume", true);
        primaryAction_ = [this] { togglePause(); };
        card_->setBack(false, false);
    } else if (s) {
        card_->setStep(session_.viewed() + 1, total, kind, double(session_.completedCount()) / qMax(1, total));
        card_->setTitle(s->title);
        card_->setText(rich(s->text));
        card_->setBack(true, (session_.reviewing() ? session_.viewed() : session_.current()) > 0);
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
                                    : s->text));
            card_->setPrimary("Go to " + c->workspace, true);
            // The learner's click; the lesson never switches workspace by itself.
            primaryAction_ = [this] {
                if (const auto *step = session_.currentStep()) host_.selectWorkspace(step->workspace);
            };
            break;
        case Context::Model:
        case Context::Document:
        case Context::Target:
            fbState = Card::Feedback::Info;
            fbText = rich(contextLabel_->text());
            card_->setPrimary(contextButton_->text(), !(context_ == Context::Model && lesson.practiceModel.isEmpty()));
            primaryAction_ = [this] { runContext(); };
            break;
        case Context::None:
            break;
        }
        if (context_ == Context::None) {
            const bool attached = exercise_ && exercise_->alive();
            if (kind == "read") {
                card_->setPrimary(session_.viewed() + 1 == total ? "Finish" : "Next", current);
                primaryAction_ = [this] { continueStep(); };
            } else if (kind == "action") {
                if (rebuild) {
                    actWaiting_ = cardLabel("tutorialCardWaiting");
                    layout->addWidget(actWaiting_);
                }
                const auto *info = findTarget(s->target);
                const auto *e = findEvent(s->complete);
                if (actWaiting_)
                    actWaiting_->setText(QString::fromUtf8("⏳ ") + "Waiting for "
                                         + (info ? info->label : e ? e->description : s->complete).toHtmlEscaped());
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
                    help << (s->predict.retry == "fresh" && !lesson.practiceModel.isEmpty() ? "Predict again (fresh copy)"
                                                                                           : "Predict again");
                    helpActions_ << [this] { retryPrediction(); };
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
        if (current) {
            if (!s->hints.isEmpty() && session_.hintsShown() < s->hints.size()) {
                help << (session_.hintsShown() > 0 ? "Another hint" : "Hint");
                helpActions_ << [this] { showHint(); };
            }
            if (!s->manual.isEmpty() && (s->hints.isEmpty() || session_.hintsShown() > 0)) {
                help << "Manual";
                helpActions_ << [this] { openManual(); };
            }
            if (!s->solution.isEmpty() && !session_.solutionShown()) {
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

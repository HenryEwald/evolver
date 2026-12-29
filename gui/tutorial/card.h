#pragma once
// Guided tutorials, overlay coach: the floating card that presents a step
// beside its target (overlay-coach-plan.md section 1, "The coach card";
// D-251). It follows #coach in overlay-coach-mockup.html: a progress bar
// along the top, an accent "STEP n OF m · KIND" label with the lesson map
// and Pause buttons, a short title, one or two sentences, the step's own
// activity controls, a feedback strip, and a footer with Back, up to three
// help links and the primary action.
//
// The card only presents. Its callbacks are the same Player methods the
// Lesson panel's buttons call; it sends nothing to the engine. Colours come
// from the widget palette and its Highlight (the accent), so light, dark
// and high-contrast themes all work.
#include <QFrame>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <functional>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QScrollArea;
class QPushButton;
class QToolButton;
class QVBoxLayout;
class QHBoxLayout;

namespace Tutorial {

class Card : public QFrame
{
public:
    enum class Feedback { None, Correct, TryAgain, CouldNotCheck, Info };

    explicit Card(QWidget *window);
    // D-297 Task 45: the maker's card. Title and text are fields that report
    // what is typed ("title" or "text"); the buttons of a run are not there.
    // setTitle and setText then take plain text. Its object names say makerCard.
    Card(QWidget *window, std::function<void(const QString &field, const QString &text)> edited);
    QLineEdit *titleEdit() const { return titleEdit_; }
    QPlainTextEdit *textEdit() const { return textEdit_; }

    // progress is 0-1000; step "STEP 4 OF 12 · TRY IT" is built from the parts.
    void setStep(int number, int total, const QString &kind, double progress);
    void setStepLabel(const QString &text);   // a free label (introduction, recap)
    void setTitle(const QString &);
    void setText(const QString &);            // rich text
    // D-297 Task 5: how to reach a control that is not on screen; empty hides it.
    void setReach(const QString &);           // rich text
    // The step's activity controls; the card owns the widget and deletes the
    // previous one. nullptr clears the slot.
    void setActivity(QWidget *);
    QWidget *activity() const { return activity_; }
    void setFeedback(Feedback, const QString &text);
    Feedback feedbackState() const { return feedback_; }
    QString feedbackText() const;
    void setPrimary(const QString &text, bool enabled);
    void setBack(bool visible, bool enabled);
    void setRestore(const QString &text);   // D-297 Task 21: Put my model back, or Undo the tutorial's changes; empty hides it
    void setSkip(bool visible);   // D-297 Task 23: beside Do it anyway on a known step
    void setHelp(const QStringList &labels);   // up to three link buttons
    // 360 dp by default, clamped to 300-420.
    void setCardWidth(int dp);
    // The tallest the card may be (the window's height less a margin). A
    // body taller than that scrolls between the fixed header and footer.
    void fitHeight(int limit);

    std::function<void()> onPrimary, onBack, onMap, onPause;
    std::function<void()> onRestore;    // D-297 Task 21
    std::function<void()> onSkip;       // D-297 Task 23
    std::function<void()> onAskAgent;   // D-258 Task 17
    std::function<void(bool toLearn)> onLeave;   // D-297 Task 16
    std::function<void(const QString &url)> onLink;   // D-275 Task 30: a link in the step text
    void setAskAgent(bool visible);
    QToolButton *askButton() const { return ask_; }
    std::function<void(int)> onHelp;

    // A card the learner dragged stays where it was put for that target
    // until the target moves to another workspace (the player clears it).
    void setDragKey(const QString &key) { dragKey_ = key; }
    QString draggedFor() const { return dragged_ ? dragKey_ : QString(); }
    QPoint draggedPos() const { return draggedPos_; }
    void clearDrag() { dragged_ = false; }

    QPushButton *primaryButton() const { return primary_; }
    QPushButton *backButton() const { return back_; }
    QLabel *titleLabel() const { return title_; }
    QLabel *textLabel() const { return text_; }
    QLabel *reachLabel() const { return reach_; }
    QLabel *stepLabel() const { return step_; }
    QProgressBar *progressBar() const { return progress_; }
    QToolButton *mapButton() const { return map_; }
    QToolButton *pauseButton() const { return pause_; }
    void setPaused(bool);

    static QString kindLabel(const QString &kind);   // "TRY IT", "QUIZ", ...
    static QString kindIcon(const QString &kind);

protected:
    bool eventFilter(QObject *, QEvent *) override;
    void changeEvent(QEvent *) override;

private:
    void restyle();
    QLineEdit *titleEdit_ = nullptr;
    QPlainTextEdit *textEdit_ = nullptr;
    QProgressBar *progress_ = nullptr;
    QLabel *icon_ = nullptr, *step_ = nullptr, *title_ = nullptr, *text_ = nullptr, *reach_ = nullptr, *feedbackLabel_ = nullptr;
    QToolButton *map_ = nullptr, *pause_ = nullptr, *ask_ = nullptr, *leave_ = nullptr;
    QWidget *header_ = nullptr, *body_ = nullptr, *foot_ = nullptr;
    QScrollArea *scroll_ = nullptr;
    int limit_ = 0;
    QVBoxLayout *slot_ = nullptr;
    QPointer<QWidget> activity_;
    QPushButton *back_ = nullptr, *restore_ = nullptr, *skip_ = nullptr, *primary_ = nullptr;
    QList<QPushButton *> help_;
    Feedback feedback_ = Feedback::None;
    bool styling_ = false;
    // Dragging by the header.
    bool pressing_ = false, dragged_ = false;
    QPoint pressOffset_, draggedPos_;
    QString dragKey_;
};

} // namespace Tutorial

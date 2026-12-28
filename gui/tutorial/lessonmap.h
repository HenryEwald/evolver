#pragma once
// Guided tutorials, overlay coach (overlay-coach-plan.md section 1, "One
// lesson across three workspaces"; D-251): the lesson map, a side sheet
// that replaces the dock outline, and the pill the card collapses to while
// the lesson is paused or a learner's command runs. Both follow #map and
// #pill in overlay-coach-mockup.html. They only present and call back into
// the player; nothing here talks to the engine.
#include "tutorial/runprogress.h"
#include <QFrame>
#include <QList>
#include <QString>
#include <functional>
#include <optional>

class QLabel;
class QPushButton;
class QToolButton;
class QVBoxLayout;
class QVariantAnimation;

namespace Tutorial {

class LessonMap : public QFrame
{
public:
    struct Row {
        int index = 0;
        QString workspace;     // "Evolve", "Editor", "Design"; "Start" or "Finish" for steps with none
        QString kind, title;
        QString state;         // "done", "with help", "retried", "skipped", "current" or empty
        bool current = false, reachable = true;
    };
    explicit LessonMap(QWidget *window);
    void setRows(const QString &lessonTitle, const QList<Row> &rows);
    // Slides in from the right below `top` (window coordinates) in 180 ms,
    // or at once with reduced motion.
    void open(int top);
    void close();
    bool isOpen() const { return open_; }
    QList<Row> rows() const { return rows_; }
    std::function<void(int)> onRow;      // a row: review that step
    std::function<void()> onClosed;

    static constexpr int Width = 320;

protected:
    bool eventFilter(QObject *, QEvent *) override;
    void keyPressEvent(QKeyEvent *) override;

private:
    void place();
    QWidget *window_;
    QLabel *title_ = nullptr;
    QVBoxLayout *list_ = nullptr;
    QList<Row> rows_;
    bool open_ = false;
    int top_ = 0;
    QVariantAnimation *slide_ = nullptr;
};

// The pill in the window's lower right corner, 18 px from the edges:
// "Paused · Step 4 of 12" with Resume, or "Running fluid_solve · 0:42" with Stop.
// D-259: while a counted repeat runs, a green stroke fills the pill's border
// clockwise from the top centre in proportion to the published fraction, and
// the pill expands upward into the run's details (estimate, progress, live
// energy and scale) when the learner clicks it or its arrow.
class Pill : public QFrame
{
public:
    struct Detail {
        bool ring = false;            // a published fraction is known
        double fraction = 0;          // 0..1
        QString percent;              // "43%" beside the text, or empty
        QString command;              // the command as sent
        QString etaHead, etaSub;      // "About 0:56 left", "Done around 2:14 PM"
        QString progressHead, progressSub;
        QString energy, scale;        // the engine's strings, or a dash
        QString note;
        QList<double> energies;       // the live energy trend
    };
    // `name` is the object name and style selector: "tutorialPill" for the
    // lesson's pill, "runPill" for the shell's pill outside lessons.
    explicit Pill(QWidget *window, const char *name = "tutorialPill");
    // The details of a running command from its published progress.
    static Detail detailFor(const RunProgress &progress, const QString &command);
    void present(const QString &text, const QString &action, bool stop);
    // A running command's details; std::nullopt (the paused pill) hides the
    // ring and the arrow and collapses the pill.
    void setDetail(const std::optional<Detail> &detail);
    void setExpanded(bool expanded);
    bool expanded() const { return expanded_; }
    bool ringShown() const { return detail_ && detail_->ring; }
    double ringFraction() const { return ringShown() ? detail_->fraction : 0.0; }
    QString text() const;
    QString detailText() const;       // every detail label, for checks
    QPushButton *actionButton() const { return action_; }
    QToolButton *expandButton() const { return expand_; }
    std::function<void()> onAction;

    static constexpr int ExpandedWidth = 420;

protected:
    bool eventFilter(QObject *, QEvent *) override;
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;

private:
    void place();
    void fill();
    QWidget *head_ = nullptr;
    QWidget *window_;
    QLabel *text_ = nullptr, *percent_ = nullptr;
    QPushButton *action_ = nullptr;
    QToolButton *expand_ = nullptr;
    QWidget *details_ = nullptr;
    QLabel *etaHead_ = nullptr, *etaSub_ = nullptr, *progressHead_ = nullptr, *progressSub_ = nullptr;
    QLabel *command_ = nullptr, *energy_ = nullptr, *scale_ = nullptr, *note_ = nullptr;
    QWidget *trend_ = nullptr;
    std::optional<Detail> detail_;
    bool expanded_ = false;
};

} // namespace Tutorial

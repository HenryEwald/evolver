#pragma once
// Guided tutorials, overlay coach (overlay-coach-plan.md section 1, "One
// lesson across three workspaces"; D-251): the lesson map, a side sheet
// that replaces the dock outline, and the pill the card collapses to while
// the lesson is paused or a learner's command runs. Both follow #map and
// #pill in overlay-coach-mockup.html. They only present and call back into
// the player; nothing here talks to the engine.
#include <QFrame>
#include <QList>
#include <QString>
#include <functional>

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
        QString state;         // "done", "with help", "retried", "current" or empty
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
class Pill : public QFrame
{
public:
    explicit Pill(QWidget *window);
    void present(const QString &text, const QString &action, bool stop);
    QString text() const;
    QPushButton *actionButton() const { return action_; }
    std::function<void()> onAction;

protected:
    bool eventFilter(QObject *, QEvent *) override;

private:
    void place();
    QWidget *window_;
    QLabel *text_ = nullptr;
    QPushButton *action_ = nullptr;
};

} // namespace Tutorial

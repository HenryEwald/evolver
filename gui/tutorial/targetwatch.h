#pragma once
// D-297 Task 4: tells when the learner commits a new value in one control
// (event target.changed). A change made by code never counts.
#include <QObject>
#include <QPointer>
#include <QString>
#include <QWidget>
#include <functional>

class QLineEdit;

namespace Tutorial {

class TargetWatch : public QObject {
public:
    // Whether the control is one the watch understands: a list, a checkable
    // button, a number or text field, or a slider.
    static bool supports(QWidget *);
    // The value a learner sees: "on" or "off" for a button, the text otherwise.
    static QString shownValue(QWidget *);

    // `current` finds the control again after a panel rebuild replaced it.
    // `before` is the watch of the replaced control: a value the learner is
    // still typing is carried over by the rebuild, and keeps its base.
    TargetWatch(QWidget *field, std::function<QWidget *()> current, std::function<void()> changed,
                QObject *parent, const TargetWatch *before = nullptr);
    QWidget *field() const { return field_; }
    // A commit is being judged: the watch must outlive the rebuild it caused.
    bool pending() const { return pending_; }

protected:
    bool eventFilter(QObject *, QEvent *) override;

private:
    void watchText(QLineEdit *);
    void judge(int afterMs);

    QPointer<QWidget> field_;
    std::function<QWidget *()> current_;
    std::function<void()> changed_;
    QString base_;           // the value at step start, or the last one code set
    bool moved_ = false;     // the list or button changed since then
    bool committing_ = false, sliding_ = false, pending_ = false;
};

} // namespace Tutorial

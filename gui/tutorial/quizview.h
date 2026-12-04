#pragma once
// Guided tutorials, overlay coach: a quiz in the card (overlay-coach-plan.md
// section 2, "Quiz"; D-251). Single choices are radio buttons styled as the
// mockup's choice rows, multi choices check boxes, a numeric answer a line
// edit with its units and tolerance. The view only collects the answer; the
// player checks it with checkQuiz (activity.h).
#include "tutorial/activity.h"
#include <QList>
#include <QPointer>
#include <QWidget>
#include <functional>

class QAbstractButton;
class QLineEdit;

namespace Tutorial {

class QuizView : public QWidget
{
public:
    QuizView(const QuizDef &, QWidget *parent = nullptr);
    QList<int> chosen() const;
    QString numeric() const;
    QStringList answers() const;   // blank: one per quiz blank, in definition order
    void focusBlank(int index);
    void setLocked(bool);   // after a correct answer
    void focusAnswer();
    std::function<void()> onChanged;   // the learner changed the answer
    std::function<void()> onSubmit;    // Return in the numeric field

private:
    QuizDef quiz_;
    QList<QAbstractButton *> choices_;
    QLineEdit *number_ = nullptr;
    QList<QLineEdit *> blanks_;   // by quiz blank index
};

} // namespace Tutorial

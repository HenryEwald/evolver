#pragma once
// D-297 Task 40: the maker's form for the selected step. StepForm has the
// fields every kind shares; a kind with more of its own derives from it.
#include "learn/draft.h"

#include <QHash>
#include <QWidget>
#include <functional>
#include <optional>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;
class QStringListModel;
class QToolButton;
class QVBoxLayout;
namespace Ide { class FeEditor; }

namespace Learn {

// A line to type part of a control's name in and choose it from a list.
class ControlField : public QWidget
{
public:
    ControlField(const QString &name, const QString &label, QWidget *parent = nullptr);
    void setTarget(const QString &target);
    void choose(const QString &target);            // as if it was chosen from the list
    void setWorkspace(const QString &workspace);   // offers its controls and those of every workspace; empty for all
    QLineEdit *edit() const { return edit_; }
    std::function<void(const QString &)> chosen;   // a target, or empty
    // Pick on screen: starts it and calls back with the target, empty when cancelled.
    using PickStart = std::function<void(std::function<void(const QString &)>)>;
    void setPick(const PickStart &start);          // the button is not there without one

private:
    void commit(const QString &text);
    void say(const QString &text);
    QString target_, workspace_;
    QLineEdit *edit_ = nullptr;
    QLabel *note_ = nullptr;
    QToolButton *pick_ = nullptr;
    PickStart start_;
    QStringListModel *model_ = nullptr;
};

// Up to three (or `most`) short texts, for a list field of the step. The next line appears
// when the one before it has text.
class HintLines : public QWidget
{
public:
    HintLines(const QString &name, const QString &label, int most = 3);
    void setLines(const QStringList &lines);
    QList<QLineEdit *> edits;
    std::function<void(int, const QString &)> typed;
    std::function<void()> left;   // the focus left a line: empty ones can go
};

// What the rows of a form use of it, by the names of the form's own functions.
struct FormAccess {
    std::function<QJsonObject()> step;
    std::function<void(const QString &path, const QJsonValue &value)> set;
    std::function<void(const QString &text, const std::function<void()> &change)> together;
    std::function<void(QWidget *)> watch;
};

// What a datafile exercise needs of the program: the Editor for the author's
// working copies, and an engine of their own to load them. The maker keeps one.
struct ExerciseDesk {
    std::function<Ide::FeEditor *(const QString &path, QString *why)> open;   // opens it in the Editor and shows it
    std::function<Ide::FeEditor *(const QString &path)> shown;                // null when it is not open
    std::function<void(const QString &path)> save;
    std::function<QStringList(const QString &path)> problems;                 // the errors the Problems list has for it
    std::function<QString()> engineExecutable;
    std::function<QString()> chooseFile;
    QString folder;                    // for the working copies
    QHash<QString, QString> copies;    // a step's working copy, by step id
    // Exercise steps whose last check did not pass: what it ran on, and why.
    QHash<QString, QPair<QByteArray, QString>> failed;
};

// What a goal can measure in Design, and the outcomes seen since Test or Record
// started. The maker keeps one.
struct GoalSource {
    std::function<QStringList()> designPaths;   // without "design:", as they are now
    std::function<std::optional<QString>(const QString &path)> designValue;
    QStringList seen;                           // "event\tcommand"
    bool watching = false;
    QHash<QString, QString> recorded;           // the command a written pattern came from, by pattern
};

class StepForm : public QWidget
{
public:
    // The form for `kind`. `keys` filters the events of each field: the maker
    // keeps Undo, Redo, Save and the wheel for itself.
    // `published` gives the engine's last state, for the values a step can name.
    using Published = std::function<QJsonObject()>;
    static StepForm *make(const QString &kind, Draft &draft, QObject *keys, const ControlField::PickStart &pick = {}, const Published &published = {}, ExerciseDesk *desk = nullptr, GoalSource *goals = nullptr);
    QString kind() const { return kind_; }
    void read(int step);   // reads the step from the draft; -1 lets go of it
    void focusField(const QString &field);   // a step field, as in a diagnostic

protected:
    StepForm(const QString &kind, Draft &draft, QObject *keys);
    // What the kind adds after the text, and how it is read from the step.
    virtual void addOwn() {}
    virtual void readOwn(const QJsonObject &) {}
    virtual QWidget *ownField(const QString &) { return nullptr; }
    virtual void controlChanged() {}   // the control or workspace changed, in the same undo step

    FormAccess access();
    QJsonObject step() const { return draft_.step(step_); }
    void set(const QString &path, const QJsonValue &value);
    void setText(const QString &path, const QString &text);   // empty removes it
    QLabel *field(const QString &label, QWidget *control);
    QLabel *field(const QString &label, QWidget *control, QVBoxLayout *column);
    void watch(QWidget *root);         // passes the events of the fields in it to `keys`, and orders the Tab key
    void showControl(bool on);         // off for a question that has its own place
    void together(const QString &text, const std::function<void()> &change);   // one undo step
    void setWorkspace(const QString &workspace) { set("workspace", workspace.isEmpty() ? QJsonValue(QJsonValue::Undefined) : QJsonValue(workspace)); }

    ControlField::PickStart pick_;     // for each ControlField
    Published published_;
    ExerciseDesk *desk_ = nullptr;
    GoalSource *goals_ = nullptr;
    Draft &draft_;
    int step_ = -1;
    bool filling_ = false;
    QVBoxLayout *column_ = nullptr;

private:
    void build();
    void setControl(const QString &target);
    void typeLine(const QString &key, int line, const QString &text);
    void tidyLines(const QString &key);
    void setManual(const QString &page);
    void setCard(const QString &key, const QJsonValue &value);

    const QString kind_;
    QObject *keys_;
    QString shownId_;
    QLineEdit *title_ = nullptr, *manual_ = nullptr;
    QComboBox *workspace_ = nullptr, *skill_ = nullptr, *scrim_ = nullptr;
    ControlField *control_ = nullptr;
    QLabel *controlLabel_ = nullptr, *recorded_ = nullptr;
    QPlainTextEdit *text_ = nullptr, *solution_ = nullptr, *success_ = nullptr;
    HintLines *hints_ = nullptr, *agentHints_ = nullptr;
    QToolButton *advanced_ = nullptr;
    QWidget *advancedPage_ = nullptr;
    QSpinBox *width_ = nullptr;
};

StepForm *makeQuizForm(Draft &draft, QObject *keys);      // makerquiz.cpp
StepForm *makePredictForm(Draft &draft, QObject *keys);   // makerpredict.cpp
StepForm *makeExerciseForm(const QString &kind, Draft &draft, QObject *keys);   // makerexercise.cpp: blank and repair

StepForm *makeTryForm(Draft &draft, QObject *keys);       // makertry.cpp
StepForm *makeChallengeForm(Draft &draft, QObject *keys);

} // namespace Learn

#pragma once
// D-297 Tasks 42 and 43: rows and fields that several of the maker's step forms
// share: a number, the wrong answers to expect, and the blanks of a list.
#include "learn/makerfields.h"
#include "learn/makerstep.h"
#include "learn/stepchoices.h"

#include <QCheckBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QPushButton>
#include <QToolButton>

namespace Learn {

// A number, written as in a datafile. Text that is not one yet, such as "-", is
// kept while the cursor is there and writes nothing.
class NumberField : public QLineEdit
{
public:
    explicit NumberField(const QString &name);
    QJsonValue value() const;                 // undefined when it is no number
    void setValue(const QJsonValue &v);
    std::function<void(const QJsonValue &)> typed;

protected:
    void focusOutEvent(QFocusEvent *e) override;
};

QPlainTextEdit *whyLines(const QString &name);   // for a Why not
QToolButton *removeButton(const QString &name, const QString &text, const QString &what);
QLabel *bold(const QString &text);
QPushButton *addButton(const QString &name, const QString &text, QVBoxLayout *column);

// Drops the rows past `count` and makes those that are missing.
template <class Row, class Make> void fitRows(QVBoxLayout *column, QList<Row> &rows, qsizetype count, Make make)
{
    while (rows.size() > count) {
        auto box = rows.takeLast().box;
        column->removeWidget(box);
        box->hide();
        box->deleteLater();   // its own click may have led here
    }
    while (rows.size() < count) make();
}

// A list of values, read again each time it is about to be used.
class ValueBox : public QComboBox
{
public:
    explicit ValueBox(const QString &name);
    void show(QList<ValueChoice> list, const QString &path);   // `path` is chosen, and added when it is not in the list
    std::function<void()> refresh;
    void showPopup() override;

protected:
    void focusInEvent(QFocusEvent *e) override;
};

// Wrong answers the author expects, each with its Why not. `base` is the path of the list.
class WrongAnswers : public QWidget
{
public:
    WrongAnswers(const QString &base, bool number, const FormAccess &form);
    void read(const QJsonArray &list);
    QWidget *at(const QString &rest) const;   // the field of "[1].text"

private:
    struct Row {
        QWidget *box;
        QLineEdit *answer;
        QPlainTextEdit *why;
    };
    void addRow();

    const QString base_;
    const bool number_;
    const FormAccess form_;
    QVBoxLayout *column_;
    QPushButton *add_;
    QList<Row> rows_;
};

// The blanks of a sentence or a datafile: name, right answers and wrong ones.
class BlankRows : public QWidget
{
public:
    // The fields are named after `prefix`: makerGapName, makerBlankName. With
    // `judge` a blank can be left to the engine instead of a list of answers.
    BlankRows(const QString &prefix, const QString &base, const FormAccess &form, bool judge);
    void read(const QJsonArray &blanks);
    qsizetype count() const { return rows_.size(); }
    QWidget *at(const QString &rest) const;   // the field of "[1].check.accept"; null when there is no such row
    void focusAnswer(int row);
    static QStringList answersOf(const QJsonObject &blank);

    std::function<QString(int, const QJsonObject &)> title;
    std::function<void(int)> remove;
    std::function<void(int, bool)> judged;    // true: by the engine

private:
    struct Row {
        QWidget *box;
        QLabel *id;
        QLineEdit *name;
        QComboBox *judge;
        QWidget *local;
        HintLines *answers;
        QCheckBox *capitals;
        WrongAnswers *wrong;
    };
    void addRow();
    void setAnswer(int row, int line, const QString &text);
    QJsonObject blank(int row) const;

    const QString prefix_, base_;
    const FormAccess form_;
    const bool judge_;
    QVBoxLayout *column_;
    QList<Row> rows_;
};

} // namespace Learn

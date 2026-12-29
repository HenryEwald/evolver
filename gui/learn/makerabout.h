#pragma once
// D-297 Task 39: the maker's About tab: what Learn says about the tutorial.
#include "learn/draft.h"

#include <QWidget>
#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QToolButton;
class QVBoxLayout;

namespace Learn {

// Minutes for a learner to finish the draft, from its steps; 0 without steps.
int suggestedMinutes(const Draft &draft);

// Chosen items, each with a Remove button, and a list to add another from.
class PickList : public QWidget
{
public:
    PickList(const QString &name, const QString &addText, QWidget *parent = nullptr);
    void setChoices(const QList<QPair<QString, QString>> &choices);   // id and text
    void setChosen(const QStringList &ids);
    std::function<void(const QStringList &)> changed;

private:
    void fill();
    QString text(const QString &id) const;
    QString name_, addText_;
    QList<QPair<QString, QString>> choices_;
    QStringList chosen_;
    QVBoxLayout *rows_ = nullptr;
    QComboBox *add_ = nullptr;
};

class MakerAbout : public QWidget
{
public:
    explicit MakerAbout(Draft &draft, QWidget *parent = nullptr);
    void refresh();                    // reads the draft
    void focusField(const QString &field);   // a lesson field, as in a diagnostic
    std::function<void()> choosePractice;

protected:
    void changeEvent(QEvent *) override;

private:
    void set(const QString &path, const QJsonValue &value);
    void setText(const QString &path, const QString &text);   // empty removes it
    void setCategory(const QString &category);
    void clearPractice();
    void setRunsOn();
    void drawLevels();

    Draft &draft_;
    bool filling_ = false;
    QLineEdit *title_ = nullptr;
    QPlainTextEdit *summary_ = nullptr, *objective_ = nullptr;
    QComboBox *category_ = nullptr, *group_ = nullptr;
    QToolButton *levels_[3] = {};
    QLabel *levelNote_ = nullptr, *practice_ = nullptr;
    QSpinBox *minutes_ = nullptr;
    QPushButton *suggest_ = nullptr, *clearPractice_ = nullptr;
    PickList *skills_ = nullptr, *before_ = nullptr;
    QCheckBox *runsPractice_ = nullptr, *runsOwn_ = nullptr;
};

} // namespace Learn

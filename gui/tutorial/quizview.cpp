// Guided tutorials, overlay coach: quiz view (see quizview.h).
#include "tutorial/quizview.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QDoubleValidator>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QRadioButton>
#include <QVBoxLayout>

namespace Tutorial {

namespace {
// A choice is a whole row, as in the mockup: a click anywhere on it counts,
// not only on the indicator and the label text.
template <class Base> class RowButton : public Base
{
public:
    using Base::Base;

protected:
    bool hitButton(const QPoint &pos) const override { return this->rect().contains(pos); }
};
} // namespace

QuizView::QuizView(const QuizDef &q, QWidget *parent) : QWidget(parent), quiz_(q)
{
    setObjectName("tutorialQuiz");
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(6);
    auto *question = new QLabel(q.question);
    question->setObjectName("tutorialQuizQuestion");
    question->setWordWrap(true);
    QFont f = question->font();
    f.setBold(true);
    question->setFont(f);
    v->addWidget(question);
    const QColor accent = qApp->palette().color(QPalette::Highlight);
    // Choice rows as in the mockup: a bordered row, the accent on the checked one.
    const QString row = QString("QAbstractButton { padding: 6px 8px; border: 1px solid palette(mid); border-radius: 9px; }"
                                "QAbstractButton:checked { border: 1px solid rgb(%1,%2,%3); }")
                            .arg(accent.red()).arg(accent.green()).arg(accent.blue());
    if (q.type == "single" || q.type == "multi") {
        auto *group = q.type == "single" ? new QButtonGroup(this) : nullptr;
        for (int i = 0; i < q.choices.size(); ++i) {
            QAbstractButton *b = q.type == "single" ? static_cast<QAbstractButton *>(new RowButton<QRadioButton>(q.choices[i].text))
                                                    : static_cast<QAbstractButton *>(new RowButton<QCheckBox>(q.choices[i].text));
            b->setObjectName(QString("tutorialQuizChoice_%1").arg(i));
            b->setStyleSheet(row);
            if (group) group->addButton(b, i);
            connect(b, &QAbstractButton::toggled, this, [this] {
                if (onChanged) onChanged();
            });
            v->addWidget(b);
            choices_ << b;
        }
    } else if (q.type == "numeric") {
        auto *h = new QHBoxLayout;
        number_ = new QLineEdit;
        number_->setObjectName("tutorialQuizNumber");
        number_->setAccessibleName(q.question);
        number_->setPlaceholderText("A number");
        h->addWidget(number_, 1);
        QString after = q.units;
        after += QString::fromUtf8("  ± ") + QString::number(q.tolerance, 'g', 6);
        auto *units = new QLabel(after.trimmed());
        units->setObjectName("tutorialQuizUnits");
        units->setProperty("mutedText", true);
        h->addWidget(units);
        v->addLayout(h);
        connect(number_, &QLineEdit::textEdited, this, [this] {
            if (onChanged) onChanged();
        });
        connect(number_, &QLineEdit::returnPressed, this, [this] {
            if (onSubmit) onSubmit();
        });
    }
}

QList<int> QuizView::chosen() const
{
    QList<int> out;
    for (int i = 0; i < choices_.size(); ++i)
        if (choices_[i]->isChecked()) out << i;
    return out;
}

QString QuizView::numeric() const
{
    return number_ ? number_->text() : QString();
}

void QuizView::setLocked(bool locked)
{
    for (auto *b : choices_) b->setEnabled(!locked);
    if (number_) number_->setReadOnly(locked);
}

void QuizView::focusAnswer()
{
    if (number_) { number_->setFocus(Qt::OtherFocusReason); return; }
    for (auto *b : choices_)
        if (b->isEnabled()) { b->setFocus(Qt::OtherFocusReason); return; }
}

} // namespace Tutorial

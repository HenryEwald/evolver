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
#include <QStyle>
#include <QStyleOptionButton>
#include <type_traits>
#include <QVBoxLayout>

namespace Tutorial {

namespace {
// A choice is a whole row, as in the mockup: a click anywhere on it counts,
// not only on the indicator and the label text.
//
// FIX: a QRadioButton or QCheckBox keeps its text on one line, so a long
// choice was cut off at the card's fixed width. The text is a word-wrapped
// label laid out beside the indicator instead; the button keeps the text as
// its accessible name and still takes every click.
template <class Base> class RowButton : public Base
{
public:
    explicit RowButton(const QString &text)
    {
        this->setAccessibleName(text);
        auto *row = new QHBoxLayout(this);
        label_ = new QLabel(text);
        label_->setObjectName("tutorialQuizChoiceText");
        label_->setTextFormat(Qt::PlainText);
        label_->setWordWrap(true);
        label_->setAttribute(Qt::WA_TransparentForMouseEvents);
        row->addWidget(label_);
        placeLabel();
    }
    QString choiceText() const { return label_->text(); }
    QSize sizeHint() const override { return this->layout()->totalSizeHint().expandedTo(Base::sizeHint()); }
    QSize minimumSizeHint() const override { return this->layout()->totalMinimumSize(); }

protected:
    bool hitButton(const QPoint &pos) const override { return this->rect().contains(pos); }
    void changeEvent(QEvent *e) override
    {
        Base::changeEvent(e);
        if (e->type() == QEvent::StyleChange || e->type() == QEvent::FontChange) placeLabel();
    }
    void showEvent(QShowEvent *e) override
    {
        placeLabel();
        Base::showEvent(e);
    }

private:
    // The label starts where the style would draw the button's own text.
    void placeLabel()
    {
        QStyleOptionButton option;
        this->initStyleOption(&option);
        const auto element = std::is_same<Base, QRadioButton>::value ? QStyle::SE_RadioButtonContents : QStyle::SE_CheckBoxContents;
        const QRect contents = this->style()->subElementRect(element, &option, this);
        const int left = contents.isValid() ? contents.left() : 24;
        this->layout()->setContentsMargins(qMax(left, 16), 7, 9, 7);
    }
    QLabel *label_ = nullptr;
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
    } else if (q.type == "blank") {
        // The sentence or formula with an inline field in each slot.
        QStringList parts;
        splitCardText(q, &parts, nullptr);
        for (int i = 0; i < q.blanks.size(); ++i) blanks_ << nullptr;
        auto *line = new QHBoxLayout;
        line->setSpacing(4);
        for (int k = 0; k < parts.size(); ++k) {
            if (k % 2 == 0) {
                if (!parts[k].isEmpty()) line->addWidget(new QLabel(parts[k]));
                continue;
            }
            for (int i = 0; i < q.blanks.size(); ++i) {
                if (q.blanks[i].id != parts[k]) continue;
                auto *field = new QLineEdit;
                field->setObjectName("tutorialCardBlank_" + q.blanks[i].id);
                field->setAccessibleName(q.blanks[i].label);
                field->setPlaceholderText(QString::fromUtf8("\u2026"));
                field->setMaximumWidth(120);
                connect(field, &QLineEdit::textEdited, this, [this] {
                    if (onChanged) onChanged();
                });
                connect(field, &QLineEdit::returnPressed, this, [this] {
                    if (onSubmit) onSubmit();
                });
                line->addWidget(field);
                blanks_[i] = field;
            }
        }
        line->addStretch(1);
        v->addLayout(line);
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

QStringList QuizView::answers() const
{
    QStringList out;
    for (auto *b : blanks_) out << (b ? b->text() : QString());
    return out;
}

void QuizView::focusBlank(int index)
{
    if (index >= 0 && index < blanks_.size() && blanks_[index]) {
        blanks_[index]->setFocus(Qt::OtherFocusReason);
        blanks_[index]->selectAll();
    }
}

void QuizView::setLocked(bool locked)
{
    for (auto *b : blanks_)
        if (b) b->setReadOnly(locked);
    for (auto *b : choices_) b->setEnabled(!locked);
    if (number_) number_->setReadOnly(locked);
}

void QuizView::focusAnswer()
{
    for (auto *b : blanks_)
        if (b) { b->setFocus(Qt::OtherFocusReason); return; }
    if (number_) { number_->setFocus(Qt::OtherFocusReason); return; }
    for (auto *b : choices_)
        if (b->isEnabled()) { b->setFocus(Qt::OtherFocusReason); return; }
}

} // namespace Tutorial

// D-297 Task 42: the maker's form for a predict step: a value, what the learner
// can expect of it, and why each result comes about.
#include "learn/makerstep.h"

#include "learn/makerfields.h"
#include "learn/stepchoices.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QFocusEvent>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QSpinBox>

namespace Learn {

namespace {

// Its list is read again each time it is about to be used.
class ValueBox : public QComboBox
{
public:
    std::function<void()> refresh;
    void showPopup() override
    {
        refresh();
        view()->setMinimumWidth(view()->sizeHintForColumn(0) + 24);
        QComboBox::showPopup();
    }

protected:
    void focusInEvent(QFocusEvent *e) override
    {
        refresh();
        QComboBox::focusInEvent(e);
    }
};

class PredictForm : public StepForm
{
public:
    PredictForm(Draft &draft, QObject *keys) : StepForm("predict", draft, keys) {}

protected:
    void addOwn() override
    {
        value_ = new ValueBox;
        value_->setObjectName("makerPredictValue");
        value_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        value_->setMinimumContentsLength(12);
        value_->setFocusPolicy(Qt::StrongFocus);
        value_->refresh = [this] { listValues(); };
        connect(value_, &QComboBox::activated, this, [this](int i) { setValue(value_->itemData(i).toString()); });
        field("Value", value_);
        column_->addWidget(note("What the model that is open in Evolve has now."));

        name_ = new QLineEdit;
        name_->setObjectName("makerPredictName");
        connect(name_, &QLineEdit::textEdited, this, [this](const QString &t) { setText("predict.label", t); });
        field("Its name on the card", name_);

        question_ = lines("makerPredictQuestion", "After ten iterations, the total energy...");
        connect(question_, &QPlainTextEdit::textChanged, this, [this] { set("predict.question", question_->toPlainText()); });
        field("Question", question_);

        run_ = combo("makerPredictRun");
        run_->addItem("Run", "engine.runSucceeded");
        run_->addItem("Step", "engine.stepSucceeded");
        run_->addItem("Any command", "engine.commandSucceeded");
        connect(run_, &QComboBox::activated, this, [this](int i) { set("predict.run", run_->itemData(i).toString()); });
        field("What the learner does", run_);

        auto heading = new QLabel("Choices");
        heading->setContentsMargins(0, 8, 0, 0);
        column_->addWidget(heading);
        for (const auto &d : Tutorial::directions()) {
            auto box = new QCheckBox("It " + Tutorial::directionText(d));
            box->setObjectName("makerPredictChoice");
            box->setProperty("direction", d);
            connect(box, &QCheckBox::clicked, this, [this] { setChoices(); });
            column_->addWidget(box);
            choices_ << box;
        }
        for (const auto &d : Tutorial::directions()) {
            auto why = lines("makerPredictWhy", "Shown when the run gives this result");
            connect(why, &QPlainTextEdit::textChanged, this, [this, d, why] { setText("predict.explain." + d, why->toPlainText()); });
            field("Why it " + Tutorial::directionText(d), why);
            whys_ << why;
        }

        discussion_ = lines("makerPredictDiscussion", "What to think about before another try");
        connect(discussion_, &QPlainTextEdit::textChanged, this, [this] { set("predict.discussion", discussion_->toPlainText()); });
        field("After a wrong prediction", discussion_);

        retry_ = combo("makerPredictRetry");
        retry_->addItem("On a fresh practice copy", "fresh");
        retry_->addItem("On the model as it is", "same");
        connect(retry_, &QComboBox::activated, this, [this](int i) { set("predict.retry", retry_->itemData(i).toString()); });
        field("Another try starts", retry_);

        digits_ = new QSpinBox;
        digits_->setObjectName("makerPredictDigits");
        digits_->setRange(0, 15);
        digits_->setFocusPolicy(Qt::StrongFocus);
        connect(digits_, &QSpinBox::valueChanged, this, [this](int n) { setDigits(n); });
        field("Digits compared", digits_);
        column_->addWidget(note("A change in later digits counts as the same."));
    }

    void readOwn(const QJsonObject &o) override
    {
        const auto p = o.value("predict").toObject();
        listValues();
        fill(name_, p.value("label").toString());
        name_->setPlaceholderText(valueLabel(path()));
        fill(question_, p.value("question").toString());
        const auto chosen = offered();
        for (auto box : std::as_const(choices_)) box->setChecked(chosen.contains(box->property("direction").toString()));
        for (int i = 0; i < whys_.size(); ++i) fill(whys_[i], p.value("explain").toObject().value(Tutorial::directions()[i]).toString());
        fill(discussion_, p.value("discussion").toString());
        run_->setCurrentIndex(run_->findData(p.value("run").toString("engine.runSucceeded")));
        retry_->setCurrentIndex(retry_->findData(p.value("retry").toString("fresh")));
        // An older way to say it; a number of digits replaces it.
        const double tolerance = p.value("tolerance").toDouble();
        digits_->setSpecialValueText(tolerance > 0 ? QString("Within %1").arg(tolerance) : QString("All"));
        digits_->setValue(p.value("digits").toInt());
    }

    QWidget *ownField(const QString &name) override
    {
        if (!name.startsWith("predict")) return nullptr;
        const QString part = name.section('.', 1, 1).section('[', 0, 0);
        if (part == "label") return name_;
        if (part == "question") return question_;
        if (part == "choices") return choices_[0];
        if (part == "explain") return whys_[qMax(0, int(Tutorial::directions().indexOf(name.section('.', 2))))];
        if (part == "discussion") return discussion_;
        if (part == "run") return run_;
        if (part == "retry") return retry_;
        if (part == "digits" || part == "tolerance") return digits_;
        return value_;
    }

private:
    QJsonObject predict() const { return step().value("predict").toObject(); }
    QString path() const { return predict().value("value").toString("total_energy"); }

    QStringList offered() const
    {
        if (!predict().contains("choices")) return Tutorial::directions();
        QStringList list;
        for (const auto c : predict().value("choices").toArray()) list << c.toString();
        return list;
    }

    void listValues()
    {
        if (step_ < 0) return;
        auto list = publishedChoices(published_ ? published_() : QJsonObject());
        bool there = false;
        for (const auto &v : std::as_const(list)) there |= v.path == path();
        if (!there) list << ValueChoice{path(), valueLabel(path()), {}};   // of a model that is not open
        while (value_->count() > list.size()) value_->removeItem(value_->count() - 1);
        for (int i = 0; i < list.size(); ++i) {
            const auto &v = list[i];
            const QString text = v.label + (v.value.isEmpty() ? QString(" (no value now)") : ": " + QString::number(v.value.toDouble(), 'g', 6));
            if (i >= value_->count()) value_->addItem({});
            value_->setItemText(i, text);
            value_->setItemData(i, v.path);
            value_->setItemData(i, v.path, Qt::ToolTipRole);
        }
        value_->setCurrentIndex(value_->findData(path()));
    }

    void setValue(const QString &to)
    {
        const QString from = path();
        if (to == from) return;
        const QString label = predict().value("label").toString();
        together("Choose value", [&] {
            set("predict.value", to);
            // The name follows until the author gives one.
            if (label.isEmpty() || label == valueLabel(from)) set("predict.label", valueLabel(to));
        });
    }

    void setChoices()
    {
        // In the order the file has them, with a new one at the end.
        const auto before = offered();
        QStringList list;
        for (const auto &d : before)
            for (auto box : std::as_const(choices_))
                if (box->isChecked() && box->property("direction").toString() == d) list << d;
        for (auto box : std::as_const(choices_))
            if (const QString d = box->property("direction").toString(); box->isChecked() && !list.contains(d)) list << d;
        set("predict.choices", QJsonArray::fromStringList(list));
    }

    void setDigits(int n)
    {
        const QJsonValue value = n ? QJsonValue(n) : QJsonValue(QJsonValue::Undefined);
        if (!predict().contains("tolerance")) return set("predict.digits", value);
        together("Edit step", [&] {
            set("predict.tolerance", QJsonValue(QJsonValue::Undefined));
            set("predict.digits", value);
        });
    }

    ValueBox *value_ = nullptr;
    QLineEdit *name_ = nullptr;
    QPlainTextEdit *question_ = nullptr, *discussion_ = nullptr;
    QComboBox *run_ = nullptr, *retry_ = nullptr;
    QList<QCheckBox *> choices_;
    QList<QPlainTextEdit *> whys_;
    QSpinBox *digits_ = nullptr;
};

} // namespace

StepForm *makePredictForm(Draft &draft, QObject *keys) { return new PredictForm(draft, keys); }

} // namespace Learn

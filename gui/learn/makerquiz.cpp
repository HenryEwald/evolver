// D-297 Task 42: the maker's form for a quiz step. Each type of question has
// its own page between the question and the explanation.
#include "learn/makerstep.h"

#include "learn/learncard.h"
#include "learn/makerfields.h"
#include "learn/stepchoices.h"
#include "theme.h"
#include "tutorial/exercise.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDoubleValidator>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLocale>
#include <QPushButton>
#include <QRadioButton>
#include <QToolButton>

namespace Learn {

namespace {

const QJsonValue none(QJsonValue::Undefined);
using Write = std::function<void(const QString &path, const QJsonValue &value)>;

// A number, written as in a datafile. Text that is not one yet, such as "-", is
// kept while the cursor is there and writes nothing.
class NumberField : public QLineEdit
{
public:
    explicit NumberField(const QString &name)
    {
        setObjectName(name);
        auto number = new QDoubleValidator(this);
        QLocale plain = QLocale::c();
        plain.setNumberOptions(QLocale::RejectGroupSeparator);
        number->setLocale(plain);
        setValidator(number);
        connect(this, &QLineEdit::textEdited, this, [this] { if (typed) typed(value()); });
    }
    QJsonValue value() const
    {
        bool ok = false;
        const double x = text().trimmed().toDouble(&ok);
        return ok ? QJsonValue(x) : none;
    }
    void setValue(const QJsonValue &v)
    {
        const auto now = value();
        if (v.isDouble() ? now == v : now.isUndefined() && hasFocus()) return;
        fill(this, v.isDouble() ? QLocale::c().toString(v.toDouble(), 'g', QLocale::FloatingPointShortest) : v.toString());
    }
    std::function<void(const QJsonValue &)> typed;

protected:
    void focusOutEvent(QFocusEvent *e) override
    {
        QLineEdit::focusOutEvent(e);
        if (value().isUndefined()) clear();
    }
};

QPlainTextEdit *whyLines(const QString &name)
{
    auto e = lines(name, "Shown when the learner gives this answer");
    e->setFixedHeight(e->fontMetrics().lineSpacing() * 2 + 14);
    return e;
}

QToolButton *removeButton(const QString &name, const QString &text, const QString &what)
{
    auto b = new QToolButton;
    b->setObjectName(name);
    b->setAutoRaise(true);
    b->setToolTip(text);
    b->setAccessibleName(text + ", " + what);
    Theme::themed(b, "trash-2");
    return b;
}

QLabel *bold(const QString &text)
{
    auto label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setStyleSheet("font-weight: bold;");
    return label;
}

QPushButton *addButton(const QString &name, const QString &text, QVBoxLayout *column)
{
    auto b = new EnterButton(text);
    b->setObjectName(name);
    Theme::setRole(b, "command", "plus");
    auto line = new QHBoxLayout;
    line->addWidget(b);
    line->addStretch();
    column->addLayout(line);
    return b;
}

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

// Wrong answers the author expects, each with its Why not.
class WrongAnswers : public QWidget
{
public:
    WrongAnswers(const QString &base, bool number, const Write &write, const std::function<void(QWidget *)> &watch)
        : base_(base), number_(number), write_(write), watch_(watch)
    {
        auto column = plainColumn(this);
        column->addWidget(new QLabel("Wrong answers to expect"));
        auto list = new QWidget;
        column_ = plainColumn(list);
        column_->setSpacing(10);
        column->addWidget(list);
        add_ = addButton("makerWrongAdd", "Add wrong answer", column);
        connect(add_, &QPushButton::clicked, this, [this] {
            const auto i = rows_.size();
            write_(QString("%1[%2]").arg(base_).arg(i), number_ ? QJsonObject{{"text", ""}} : QJsonObject{{"answer", ""}, {"text", ""}});
            if (i < rows_.size()) rows_[i].answer->setFocus();
        });
    }

    void read(const QJsonArray &list)
    {
        fitRows(column_, rows_, list.size(), [this] { addRow(); });
        for (int i = 0; i < list.size(); ++i) {
            const auto o = list[i].toObject();
            if (number_) static_cast<NumberField *>(rows_[i].answer)->setValue(o.value("value"));
            else fill(rows_[i].answer, o.value("answer").toVariant().toString());
            fill(rows_[i].why, o.value("text").toString());
        }
    }

    QWidget *at(const QString &rest) const   // "[1].text"
    {
        const int i = rest.section('[', 1).section(']', 0, 0).toInt();
        if (!rest.contains('[') || i >= rows_.size()) return add_;
        return rest.endsWith(".text") ? static_cast<QWidget *>(rows_[i].why) : rows_[i].answer;
    }

private:
    struct Row {
        QWidget *box;
        QLineEdit *answer;
        QPlainTextEdit *why;
    };

    void addRow()
    {
        const int i = int(rows_.size());
        const QString path = QString("%1[%2]").arg(base_).arg(i), name = QString("wrong answer %1").arg(i + 1);
        Row row;
        row.box = new QWidget;
        auto column = plainColumn(row.box);
        auto head = new QHBoxLayout;
        head->setSpacing(4);
        if (number_) {
            auto number = new NumberField("makerWrongAnswer");
            number->typed = [this, path](const QJsonValue &v) { write_(path + ".value", v); };
            row.answer = number;
        } else {
            row.answer = new QLineEdit;
            row.answer->setObjectName("makerWrongAnswer");
            connect(row.answer, &QLineEdit::textEdited, this, [this, path](const QString &t) { write_(path + ".answer", t); });
        }
        row.answer->setPlaceholderText("A wrong answer");
        row.answer->setAccessibleName("W" + name.mid(1));
        head->addWidget(row.answer, 1);
        auto remove = removeButton("makerWrongRemove", "Remove the wrong answer", name);
        connect(remove, &QToolButton::clicked, this, [this, path] {
            add_->setFocus();
            write_(rows_.size() == 1 ? base_ : path, none);
        });
        head->addWidget(remove);
        column->addLayout(head);
        column->addWidget(new QLabel("Why not"));
        row.why = whyLines("makerWrongWhy");
        row.why->setAccessibleName("Why not, " + name);
        connect(row.why, &QPlainTextEdit::textChanged, this, [this, path, e = row.why] { write_(path + ".text", e->toPlainText()); });
        column->addWidget(row.why);
        column_->addWidget(row.box);
        rows_ << row;
        watch_(row.box);
    }

    const QString base_;
    const bool number_;
    Write write_;
    std::function<void(QWidget *)> watch_;
    QVBoxLayout *column_;
    QPushButton *add_;
    QList<Row> rows_;
};

class QuizForm : public StepForm
{
public:
    QuizForm(Draft &draft, QObject *keys) : StepForm("quiz", draft, keys) {}

protected:
    void addOwn() override
    {
        type_ = combo("makerQuizType");
        for (const auto &k : quizKinds()) type_->addItem(k.text, k.type);
        connect(type_, &QComboBox::activated, this, [this](int i) { setType(type_->itemData(i).toString()); });
        field("Kind of question", type_);
        question_ = lines("makerQuizQuestion", "What the learner has to answer");
        connect(question_, &QPlainTextEdit::textChanged, this, [this] { set("quiz.question", question_->toPlainText()); });
        field("Question", question_);
        auto holder = new QWidget;
        holder_ = plainColumn(holder);
        column_->addWidget(holder);
        explanation_ = lines("makerQuizExplanation", "Shown when the answer is right");
        connect(explanation_, &QPlainTextEdit::textChanged, this, [this] { setText("quiz.explanation", explanation_->toPlainText()); });
        field("Explanation", explanation_);
    }

    void readOwn(const QJsonObject &o) override
    {
        const auto q = o.value("quiz").toObject();
        const QString type = q.value("type").toString();
        // The regions are the page's rows, also those this form does not offer.
        QString page = type;
        places_ = quizPlaces();
        if (type == "hotspot")
            for (const auto r : q.value("regions").toArray()) {
                const QString id = r.toObject().value("id").toString();
                bool known = id.isEmpty();
                for (const auto &p : std::as_const(places_)) known |= p.type == id;
                if (!known) { places_ << QuizKind{id, id}; page += " " + id; }
            }
        if (page != shown_) build(type);
        shown_ = page;
        type_->setCurrentIndex(type_->findData(type));
        fill(question_, q.value("question").toString());
        fill(explanation_, q.value("explanation").toString());
        showControl(type != "hotspot" || !o.value("target").toString().isEmpty());
        if (type == "single" || type == "multi") readChoices(q.value("choices").toArray());
        else if (type == "numeric") {
            answer_->setValue(q.value("answer"));
            tolerance_->setValue(q.value("tolerance"));
            fill(units_, q.value("units").toString());
            wrong_->read(q.value("feedback").toArray());
        } else if (type == "hotspot") readPlaces(q.value("regions").toArray());
        else if (type == "blank") readGaps(q);
    }

    QWidget *ownField(const QString &name) override
    {
        if (!name.startsWith("quiz")) return nullptr;
        const QString part = name.section('.', 1).section('[', 0, 0);
        const int i = name.section('[', 1).section(']', 0, 0).toInt();
        const bool item = name.contains('[');
        if (part == "question") return question_;
        if (part == "explanation") return explanation_;
        if (part == "choices" && !choices_.isEmpty()) {
            const auto &row = choices_[item && i < choices_.size() ? i : 0];
            return !item ? static_cast<QWidget *>(row.right) : name.endsWith(".feedback") ? static_cast<QWidget *>(row.why) : row.text;
        }
        if (answer_ && part == "answer") return answer_;
        if (answer_ && part == "tolerance") return tolerance_;
        if (answer_ && part == "units") return units_;
        if (answer_ && part == "feedback") return wrong_->at(name.section('.', 1).mid(8));
        if (place_ && part == "regions") return place_;
        if (gapText_ && part == "text") return gapText_;
        if (gapText_ && part == "blanks") {
            if (!item || i >= gaps_.size()) return gapAdd_;
            const QString rest = name.section(']', 1);
            if (rest.startsWith(".feedback")) return gaps_[i].wrong->at(rest.mid(9));
            return rest.startsWith(".check") ? static_cast<QWidget *>(gaps_[i].answers) : gaps_[i].name;
        }
        return type_;
    }

private:
    QJsonObject quiz() const { return step().value("quiz").toObject(); }
    Write writer() { return [this](const QString &path, const QJsonValue &value) { set(path, value); }; }
    WrongAnswers *wrongAnswers(const QString &base, bool number)
    {
        return new WrongAnswers(base, number, writer(), [this](QWidget *w) { watch(w); });
    }

    void setType(const QString &type)
    {
        const QString was = quiz().value("type").toString();
        if (type == was) return;
        together("Change question", [&] {
            set("quiz", quizAs(quiz(), type));
            if (type == "hotspot") {   // the click is in the view, on a model
                set("target", none);
                set("tag", none);
                set("workspace", "Evolve");
                set("requires", "model");
            } else if (was == "hotspot") {
                set("requires", none);
            }
        });
    }

    void build(const QString &type)
    {
        if (page_) {
            holder_->removeWidget(page_);
            page_->hide();
            page_->deleteLater();
        }
        choices_.clear();
        whys_.clear();
        gaps_.clear();
        group_ = nullptr;
        answer_ = tolerance_ = nullptr;
        units_ = nullptr;
        place_ = nullptr;
        gapText_ = nullptr;
        page_ = new QWidget;
        page_->setObjectName("makerQuizPage");
        auto column = plainColumn(page_);
        const auto heading = [&](const QString &text) {
            auto label = new QLabel(text);
            label->setContentsMargins(0, 8, 0, 0);
            column->addWidget(label);
        };
        const auto rowList = [&] {
            auto list = new QWidget;
            rows_ = plainColumn(list);
            rows_->setSpacing(10);
            column->addWidget(list);
        };
        if (type == "single" || type == "multi") {
            heading(type == "single" ? "Choices, one of them right" : "Choices, one or more of them right");
            if (type == "single") group_ = new QButtonGroup(page_);
            rowList();
            choiceAdd_ = addButton("makerChoiceAdd", "Add choice", column);
            connect(choiceAdd_, &QPushButton::clicked, this, [this] {
                const auto i = choices_.size();
                set(QString("quiz.choices[%1]").arg(i), QJsonObject{{"text", ""}});
                if (i < choices_.size()) choices_[i].text->setFocus();
            });
        } else if (type == "numeric") {
            answer_ = new NumberField("makerQuizAnswer");
            answer_->typed = [this](const QJsonValue &v) { set("quiz.answer", v); };
            field("Right answer", answer_, column);
            tolerance_ = new NumberField("makerQuizTolerance");
            tolerance_->setPlaceholderText("How far off is still right, such as 0.01");
            tolerance_->typed = [this](const QJsonValue &v) { set("quiz.tolerance", v); };
            field("Tolerance", tolerance_, column);
            units_ = new QLineEdit;
            units_->setObjectName("makerQuizUnits");
            units_->setPlaceholderText("Shown after the number, if it has any");
            connect(units_, &QLineEdit::textEdited, this, [this](const QString &t) { setText("quiz.units", t); });
            field("Units", units_, column);
            wrong_ = wrongAnswers("quiz.feedback", true);
            wrong_->setContentsMargins(0, 8, 0, 0);
            column->addWidget(wrong_);
        } else if (type == "hotspot") {
            place_ = combo("makerPlaceRight");
            place_->setPlaceholderText("Choose");
            for (const auto &p : std::as_const(places_)) place_->addItem(p.text, p.type);
            connect(place_, &QComboBox::activated, this, [this](int i) { setPlace(place_->itemData(i).toString()); });
            field("Right place", place_, column);
            column->addWidget(note("The learner clicks the model in the Evolve view."));
            for (const auto &p : std::as_const(places_)) {
                auto box = new QWidget;
                auto inside = plainColumn(box);
                inside->setContentsMargins(0, 8, 0, 0);
                auto why = lines("makerPlaceWhy", "Shown when the learner clicks here");
                connect(why, &QPlainTextEdit::textChanged, this, [this, id = p.type, why] { setPlaceWhy(id, why->toPlainText()); });
                field("Why not: " + p.text.toLower(), why, inside);
                column->addWidget(box);
                whys_ << why;
            }
        } else if (type == "blank") {
            gapText_ = lines("makerGapText", "A sentence or formula. Add gap puts a gap at the cursor.");
            connect(gapText_, &QPlainTextEdit::textChanged, this, [this] { set("quiz.text", gapsStored(gapText_->toPlainText(), gapIds())); });
            field("Sentence", gapText_, column);
            gapAdd_ = addButton("makerGapAdd", "Add gap", column);
            connect(gapAdd_, &QPushButton::clicked, this, [this] { addGap(); });
            rowList();
        }
        holder_->addWidget(page_);
        watch(page_);
    }

    // ---- Choices

    struct Choice {
        QWidget *box;
        QAbstractButton *right;
        QLineEdit *text;
        QWidget *whyBox;
        QPlainTextEdit *why;
    };

    void readChoices(const QJsonArray &list)
    {
        fitRows(rows_, choices_, list.size(), [this] { addChoice(); });
        if (group_) group_->setExclusive(false);   // the file may have none, or several
        for (int i = 0; i < list.size(); ++i) {
            const auto c = list[i].toObject();
            const bool right = c.value("correct").toBool();
            choices_[i].right->setChecked(right);
            fill(choices_[i].text, c.value("text").toString());
            fill(choices_[i].why, c.value("feedback").toString());
            choices_[i].whyBox->setVisible(!right);
        }
        if (group_) group_->setExclusive(true);
    }

    void addChoice()
    {
        const int i = int(choices_.size());
        const QString path = QString("quiz.choices[%1]").arg(i), name = QString("Choice %1").arg(i + 1);
        Choice row;
        row.box = new QWidget;
        auto column = plainColumn(row.box);
        auto head = new QHBoxLayout;
        head->setSpacing(6);
        head->addWidget(bold(name));
        head->addStretch();
        row.right = group_ ? static_cast<QAbstractButton *>(new QRadioButton("Right answer")) : new QCheckBox("Right answer");
        row.right->setObjectName("makerChoiceRight");
        row.right->setAccessibleName(name + " is a right answer");
        if (group_) group_->addButton(row.right);
        connect(row.right, &QAbstractButton::clicked, this, [this, i](bool on) { setRight(i, on); });
        head->addWidget(row.right);
        auto remove = removeButton("makerChoiceRemove", "Remove the choice", name.toLower());
        connect(remove, &QToolButton::clicked, this, [this, path] {
            choiceAdd_->setFocus();
            set(path, none);
        });
        head->addWidget(remove);
        column->addLayout(head);
        row.text = new QLineEdit;
        row.text->setObjectName("makerChoiceText");
        row.text->setAccessibleName(name);
        row.text->setPlaceholderText("What the learner can choose");
        connect(row.text, &QLineEdit::textEdited, this, [this, path](const QString &t) { set(path + ".text", t); });
        column->addWidget(row.text);
        row.whyBox = new QWidget;
        row.why = whyLines("makerChoiceWhy");
        row.why->setAccessibleName("Why not, " + name.toLower());
        connect(row.why, &QPlainTextEdit::textChanged, this, [this, path, e = row.why] { setText(path + ".feedback", e->toPlainText()); });
        field("Why not", row.why, plainColumn(row.whyBox));
        column->addWidget(row.whyBox);
        rows_->addWidget(row.box);
        choices_ << row;
        watch(row.box);
    }

    void setRight(int at, bool on)
    {
        auto list = quiz().value("choices").toArray();
        for (int i = 0; i < list.size(); ++i) {
            auto c = list[i].toObject();
            const bool right = i == at ? on : !group_ && c.value("correct").toBool();
            if (right) c.insert("correct", true);
            else c.remove("correct");
            list[i] = c;
        }
        set("quiz.choices", list);
    }

    // ---- Places

    void readPlaces(const QJsonArray &regions)
    {
        QString right;
        for (const auto r : regions)
            if (r.toObject().value("correct").toBool()) right = r.toObject().value("id").toString();
        place_->setCurrentIndex(place_->findData(right));
        for (int i = 0; i < whys_.size(); ++i) {
            QString why;
            for (const auto r : regions)
                if (r.toObject().value("id").toString() == places_[i].type) why = r.toObject().value("feedback").toString();
            fill(whys_[i], why);
            whys_[i]->parentWidget()->setVisible(places_[i].type != right);
        }
    }

    void setPlace(const QString &id)
    {
        auto regions = quiz().value("regions").toArray();
        bool found = false;
        for (int i = 0; i < regions.size(); ++i) {
            auto r = regions[i].toObject();
            const bool right = !found && r.value("id").toString() == id;
            found |= right;
            if (right) r.insert("correct", true);
            else r.remove("correct");
            regions[i] = r;
        }
        if (!found) regions << QJsonObject{{"id", id}, {"correct", true}};
        set("quiz.regions", regions);
    }

    void setPlaceWhy(const QString &id, const QString &why)
    {
        const auto regions = quiz().value("regions").toArray();
        for (int i = 0; i < regions.size(); ++i)
            if (regions[i].toObject().value("id").toString() == id) return setText(QString("quiz.regions[%1].feedback").arg(i), why);
        if (!why.isEmpty()) set(QString("quiz.regions[%1]").arg(regions.size()), QJsonObject{{"id", id}, {"feedback", why}});
    }

    // ---- Gaps

    struct Gap {
        QWidget *box;
        QLabel *id;
        QLineEdit *name;
        HintLines *answers;
        QCheckBox *capitals;
        WrongAnswers *wrong;
    };

    QStringList gapIds() const
    {
        QStringList ids;
        for (const auto b : quiz().value("blanks").toArray())
            if (const QString id = b.toObject().value("id").toString(); !id.isEmpty()) ids << id;
        return ids;
    }

    static QStringList answersOf(const QJsonObject &blank)
    {
        QStringList list;
        for (const auto a : blank.value("check").toObject().value("accept").toArray()) list << a.toVariant().toString();
        return list;
    }

    void readGaps(const QJsonObject &q)
    {
        fill(gapText_, gapsShown(q.value("text").toString(), gapIds()));
        const auto list = q.value("blanks").toArray();
        fitRows(rows_, gaps_, list.size(), [this] { addGapRow(); });
        for (int i = 0; i < list.size(); ++i) {
            const auto b = list[i].toObject(), check = b.value("check").toObject();
            gaps_[i].id->setText("{" + b.value("id").toString() + "}");
            fill(gaps_[i].name, b.value("label").toString());
            gaps_[i].answers->setLines(answersOf(b));
            gaps_[i].capitals->setChecked(check.value("case").toString() != "insensitive");
            gaps_[i].capitals->setVisible(check.value("type").toString() != "integer");
            gaps_[i].wrong->read(b.value("feedback").toArray());
        }
    }

    void addGap()
    {
        const auto ids = gapIds();
        int n = 1;
        while (ids.contains("gap" + QString::number(n))) ++n;
        const QString id = "gap" + QString::number(n);
        QString shown = gapText_->toPlainText();
        shown.insert(gapText_->textCursor().position(), "{" + id + "}");
        const auto i = gaps_.size();
        together("Add gap", [&] {
            set(QString("quiz.blanks[%1]").arg(i), QJsonObject{{"id", id}, {"label", QString("Gap %1").arg(n)},
                {"check", QJsonObject{{"type", "token"}, {"accept", QJsonArray()}, {"case", "insensitive"}}}});
            set("quiz.text", gapsStored(shown, ids + QStringList{id}));
        });
        if (i < gaps_.size()) gaps_[i].answers->edits[0]->setFocus();
    }

    void addGapRow()
    {
        const int i = int(gaps_.size());
        const QString path = QString("quiz.blanks[%1]").arg(i);
        Gap row;
        row.box = new QWidget;
        auto column = plainColumn(row.box);
        auto head = new QHBoxLayout;
        head->setSpacing(2);
        row.id = bold({});
        head->addWidget(row.id);
        head->addStretch();
        auto remove = removeButton("makerGapRemove", "Remove the gap", QString("gap %1").arg(i + 1));
        connect(remove, &QToolButton::clicked, this, [this, i, path] {
            const QString id = quiz().value("blanks").toArray().at(i).toObject().value("id").toString();
            QString text = quiz().value("text").toString();
            text.remove("{{blank:" + id + "}}");
            gapAdd_->setFocus();
            together("Remove gap", [&] {
                set(path, none);
                set("quiz.text", text);
            });
        });
        head->addWidget(remove);
        column->addLayout(head);
        row.name = new QLineEdit;
        row.name->setObjectName("makerGapName");
        connect(row.name, &QLineEdit::textEdited, this, [this, path](const QString &t) { set(path + ".label", t); });
        field("Name in messages", row.name, column);
        row.answers = new HintLines("makerGapAnswer", "Right answer", 6);
        row.answers->edits[0]->setPlaceholderText("Any of these is right");
        row.answers->typed = [this, i](int line, const QString &t) { setAnswer(i, line, t); };
        row.answers->left = [this, i, path] {
            QStringList kept;
            const auto all = answersOf(quiz().value("blanks").toArray().at(i).toObject());
            for (const auto &a : all) if (!a.trimmed().isEmpty()) kept << a;
            if (kept != all) set(path + ".check.accept", QJsonArray::fromStringList(kept));
        };
        field("Right answers", row.answers, column);
        row.capitals = new QCheckBox("Capital letters must match");
        row.capitals->setObjectName("makerGapCapitals");
        connect(row.capitals, &QCheckBox::clicked, this, [this, path](bool on) { set(path + ".check.case", on ? none : QJsonValue("insensitive")); });
        column->addWidget(row.capitals);
        row.wrong = wrongAnswers(path + ".feedback", false);
        column->addWidget(row.wrong);
        rows_->addWidget(row.box);
        gaps_ << row;
        watch(row.box);
    }

    // Whole numbers are compared as numbers, so that 03 is 3; the rest as text.
    void setAnswer(int gap, int line, const QString &text)
    {
        const QString path = QString("quiz.blanks[%1].check").arg(gap), item = QString("%1.accept[%2]").arg(path).arg(line);
        const auto blank = quiz().value("blanks").toArray().at(gap).toObject();
        auto answers = answersOf(blank);
        while (answers.size() <= line) answers << QString();
        answers[line] = text;
        bool whole = true;
        int given = 0;
        for (const auto &a : std::as_const(answers)) {
            if (a.trimmed().isEmpty()) continue;
            ++given;
            bool ok = false;
            a.trimmed().toLongLong(&ok);
            whole &= ok;
        }
        const QString type = given && whole ? "integer" : "token";
        if (type == blank.value("check").toObject().value("type").toString()) return set(item, text);
        together("Edit step", [&] {
            set(item, text);
            set(path + ".type", type);
        });
    }

    QComboBox *type_ = nullptr, *place_ = nullptr;
    QPlainTextEdit *question_ = nullptr, *explanation_ = nullptr, *gapText_ = nullptr;
    QVBoxLayout *holder_ = nullptr, *rows_ = nullptr;
    QWidget *page_ = nullptr;
    QString shown_ = "-";
    QButtonGroup *group_ = nullptr;
    QPushButton *choiceAdd_ = nullptr, *gapAdd_ = nullptr;
    NumberField *answer_ = nullptr, *tolerance_ = nullptr;
    QLineEdit *units_ = nullptr;
    WrongAnswers *wrong_ = nullptr;
    QList<QuizKind> places_;
    QList<Choice> choices_;
    QList<QPlainTextEdit *> whys_;
    QList<Gap> gaps_;
};

} // namespace

StepForm *makeQuizForm(Draft &draft, QObject *keys) { return new QuizForm(draft, keys); }

} // namespace Learn

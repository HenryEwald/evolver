// D-297 Task 42: the maker's form for a quiz step. Each type of question has
// its own page between the question and the explanation.
#include "learn/makerstep.h"

#include "learn/learncard.h"
#include "learn/makerrows.h"
#include "learn/stepchoices.h"
#include "theme.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QRadioButton>

namespace Learn {

namespace {

const QJsonValue none(QJsonValue::Undefined);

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
            auto w = gaps_->at(name.mid(11));
            return w ? w : gapAdd_;
        }
        return type_;
    }

private:
    QJsonObject quiz() const { return step().value("quiz").toObject(); }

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
        gaps_ = nullptr;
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
            wrong_ = new WrongAnswers("quiz.feedback", true, access());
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
            gaps_ = new BlankRows("makerGap", "quiz.blanks", access(), false);
            gaps_->title = [](int, const QJsonObject &b) { return "{" + b.value("id").toString() + "}"; };
            gaps_->remove = [this](int i) { removeGap(i); };
            column->addWidget(gaps_);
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

    QStringList gapIds() const
    {
        QStringList ids;
        for (const auto b : quiz().value("blanks").toArray())
            if (const QString id = b.toObject().value("id").toString(); !id.isEmpty()) ids << id;
        return ids;
    }

    void readGaps(const QJsonObject &q)
    {
        fill(gapText_, gapsShown(q.value("text").toString(), gapIds()));
        gaps_->read(q.value("blanks").toArray());
    }

    void addGap()
    {
        const auto ids = gapIds();
        int n = 1;
        while (ids.contains("gap" + QString::number(n))) ++n;
        const QString id = "gap" + QString::number(n);
        QString shown = gapText_->toPlainText();
        shown.insert(gapText_->textCursor().position(), "{" + id + "}");
        const auto i = gaps_->count();
        together("Add gap", [&] {
            set(QString("quiz.blanks[%1]").arg(i), QJsonObject{{"id", id}, {"label", QString("Gap %1").arg(n)},
                {"check", QJsonObject{{"type", "token"}, {"accept", QJsonArray()}, {"case", "insensitive"}}}});
            set("quiz.text", gapsStored(shown, ids + QStringList{id}));
        });
        gaps_->focusAnswer(int(i));
    }

    void removeGap(int i)
    {
        const QString id = quiz().value("blanks").toArray().at(i).toObject().value("id").toString();
        QString text = quiz().value("text").toString();
        text.remove("{{blank:" + id + "}}");
        gapAdd_->setFocus();
        together("Remove gap", [&] {
            set(QString("quiz.blanks[%1]").arg(i), none);
            set("quiz.text", text);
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
    BlankRows *gaps_ = nullptr;
};

} // namespace

StepForm *makeQuizForm(Draft &draft, QObject *keys) { return new QuizForm(draft, keys); }

} // namespace Learn

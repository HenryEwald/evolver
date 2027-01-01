// D-297 Task 44: the maker's forms for a try step (a goal and what is measured)
// and a challenge (operations in order).
#include "learn/makerrows.h"

#include "theme.h"
#include "tutorial/activity.h"

#include <QHBoxLayout>
#include <QRegularExpression>
#include <QSpinBox>

namespace Learn {

namespace {

const QJsonValue none(QJsonValue::Undefined);

QHBoxLayout *header(QVBoxLayout *column, QLabel *title)
{
    auto head = new QHBoxLayout;
    head->setSpacing(2);
    head->addWidget(title);
    head->addStretch();
    column->addLayout(head);
    return head;
}

int rowOf(const QString &field) { return field.contains('[') ? field.section('[', 1).section(']', 0, 0).toInt() : -1; }

class TryForm : public StepForm
{
public:
    TryForm(Draft &draft, QObject *keys) : StepForm("try", draft, keys) {}

protected:
    void addOwn() override
    {
        goal_ = lines("makerTryGoal", "What the learner has to reach");
        connect(goal_, &QPlainTextEdit::textChanged, this, [this] { set("try.goal", goal_->toPlainText()); });
        field("Goal", goal_);
        auto heading = new QLabel("What is measured");
        heading->setContentsMargins(0, 8, 0, 0);
        column_->addWidget(heading);
        auto list = new QWidget;
        list_ = plainColumn(list);
        list_->setSpacing(10);
        column_->addWidget(list);
        addValue_ = addButton("makerTryAdd", "Add value", column_);
        connect(addValue_, &QPushButton::clicked, this, [this] { add({{"label", ""}, {"value", ""}}); });
        addOutcome_ = addButton("makerTryAddOutcome", "Add outcome", column_);
        connect(addOutcome_, &QPushButton::clicked, this, [this] { add({{"label", ""}, {"event", ""}}); });
        noOutcome_ = note("An outcome is something that finished, such as a run. Those seen since you started Test or Record can be added.");
        column_->addWidget(noOutcome_);
    }

    void readOwn(const QJsonObject &o) override
    {
        fill(goal_, o.value("try").toObject().value("goal").toString());
        const auto all = criteria();
        fitRows(list_, rows_, all.size(), [this] { addRow(); });
        for (int i = 0; i < all.size(); ++i) readRow(i);
        const bool seen = goals_ && !outcomeChoices(goals_->seen).isEmpty();
        addOutcome_->setEnabled(seen);
        noOutcome_->setVisible(!seen);
    }

    QWidget *ownField(const QString &name) override
    {
        if (!name.startsWith("try")) return nullptr;
        if (name.startsWith("try.goal")) return goal_;
        const int i = rowOf(name);
        if (i < 0 || i >= rows_.size()) return addValue_;
        const auto &row = rows_[i];
        const QString key = name.section("].", 1);
        const auto c = criterion(i);
        if (key == "label") return row.name;
        if (key == "wrong") return row.why;
        if (key == "tolerance") return row.toleranceLine->isHidden() ? row.number : row.tolerance;
        if (key == "text") return row.text;
        if (key == "equals" || key == "below" || key == "above") return row.number;
        if (key == "command") return row.pattern;
        if (c.contains("event")) return row.outcome;
        // The loader names the whole row when the number is what is missing.
        return key.isEmpty() && !c.value("value").toString().isEmpty() ? static_cast<QWidget *>(row.number) : row.value;
    }

private:
    struct Row {
        QWidget *box;
        QLabel *title;
        QWidget *measured;         // all fields of a value
        ValueBox *value;
        QComboBox *relation;
        NumberField *number;
        QLineEdit *text;
        QWidget *toleranceLine;
        NumberField *tolerance;
        QPushButton *now;
        QLabel *said;
        QComboBox *outcome;
        QWidget *patternPage;      // FIX-500: the pattern of a command, and whether it finds the recorded one
        QLineEdit *pattern;
        QLabel *found;
        QLineEdit *name;
        QPlainTextEdit *why;
    };

    QJsonArray criteria() const { return step().value("try").toObject().value("criteria").toArray(); }
    QJsonObject criterion(int i) const { return criteria().at(i).toObject(); }
    static QString at(int i) { return QString("try.criteria[%1]").arg(i); }

    // near, below, above or text: which field the criterion compares with.
    static QString relationOf(const QJsonObject &c)
    {
        for (const char *key : {"text", "above", "below"}) if (c.contains(key)) return key;
        return "near";
    }
    static QString numberKey(const QString &relation) { return relation == "near" ? "equals" : relation; }

    void add(const QJsonObject &c)
    {
        const int i = int(rows_.size());
        set(at(i), c);
        if (i >= rows_.size()) return;
        (c.contains("event") ? rows_[i].outcome : rows_[i].value)->setFocus();
    }

    Tutorial::ValueSource source() const
    {
        return Tutorial::publishedSource(published_ ? published_() : QJsonObject(), goals_ ? goals_->designValue : Tutorial::ValueSource());
    }

    // What the value or expression is now, as the check on the card would read it.
    std::optional<QString> current(const QString &path) const
    {
        if (path.isEmpty()) return std::nullopt;
        const auto from = source();
        if (const auto v = from(path)) return v;
        const auto x = Tutorial::evaluateExpression(path, from, nullptr);
        return x ? std::optional<QString>(QString::number(*x, 'g', 17)) : std::nullopt;
    }

    void listValues(int i)
    {
        if (step_ < 0 || i >= rows_.size()) return;
        const QString path = criterion(i).value("value").toString();
        const auto read = goals_ ? goals_->designValue : Tutorial::ValueSource();
        auto list = goalChoices(published_ ? published_() : QJsonObject(), read && goals_->designPaths ? goals_->designPaths() : QStringList(), read);
        const auto from = source();
        for (auto &v : list) v.value = from(v.path).value_or(QString());   // a volume can be out of date
        rows_[i].value->show(list, path);
    }

    void listOutcomes(int i)
    {
        const auto c = criterion(i);
        const QString event = c.value("event").toString(), command = c.value("command").toString();
        auto box = rows_[i].outcome;
        box->clear();
        const auto put = [&](const QString &label, const QString &e, const QString &p) {
            box->addItem(label, QStringList{e, p});
            box->setItemData(box->count() - 1, label, Qt::ToolTipRole);
        };
        for (const auto &o : outcomeChoices(goals_ ? goals_->seen : QStringList())) put(o.label, o.event, o.command);
        int now = box->findData(QStringList{event, command});
        if (now < 0) {
            put(event.isEmpty() ? QString("Choose an outcome") : outcomeLabel(event, command), event, command);
            now = box->count() - 1;
        }
        box->setCurrentIndex(now);
    }

    void readRow(int i)
    {
        const auto c = criterion(i);
        const auto &row = rows_[i];
        const bool event = c.contains("event");
        row.measured->setVisible(!event);
        row.outcome->setVisible(event);
        row.title->setText(QString(event ? "Outcome %1" : "Value %1").arg(i + 1));
        const QString relation = relationOf(c), path = c.value("value").toString();
        const QString command = c.value("command").toString();
        row.patternPage->setVisible(event && (!command.isEmpty() || c.value("event").toString() == "engine.commandSucceeded"));
        if (event) {
            listOutcomes(i);
            fill(row.pattern, command);
            if (command.isEmpty()) row.found->setText("Any command passes.");
            else row.found->setText(tryPattern(command, recordedFor(c.value("event").toString(), command)).text);
        } else {
            listValues(i);
            row.relation->setCurrentIndex(row.relation->findData(relation));
            row.number->setVisible(relation != "text");
            row.text->setVisible(relation == "text");
            row.toleranceLine->setVisible(relation == "near");
            row.number->setValue(c.value(numberKey(relation)));
            fill(row.text, c.value("text").toString());
            row.tolerance->setValue(c.value("tolerance"));
            say(i, hint(c, path, relation));
        }
        fill(row.name, c.value("label").toString());
        fill(row.why, c.value("wrong").toString(oldWrong().value(c.value("label").toString()).toString()));
    }

    // The command a pattern came from: the one it was made or changed from, else one seen that it finds.
    QString recordedFor(const QString &event, const QString &pattern) const
    {
        const QString own = commandOf(pattern);
        if (!own.isEmpty() || !goals_) return own;
        if (goals_->recorded.contains(pattern)) return goals_->recorded.value(pattern);
        for (const auto &s : goals_->seen)
            if (s.section('\t', 0, 0) == event && tryPattern(pattern, s.section('\t', 1)).matches) return s.section('\t', 1);
        return {};
    }

    void writePattern(int i, const QString &to)
    {
        auto c = criterion(i);
        const QString recorded = recordedFor(c.value("event").toString(), c.value("command").toString());
        const auto t = tryPattern(to, recorded);
        if (!t.usable) {
            rows_[i].found->setText("Not used. " + t.text);   // the last usable pattern stays in the step
            return;
        }
        if (goals_ && !recorded.isEmpty()) goals_->recorded.insert(to, recorded);
        rows_[i].found->setText(t.text);
        c.insert("command", to);
        if (c != criterion(i)) change(i, c);
    }

    void say(int i, const QString &text)
    {
        rows_[i].said->setText(text);
        rows_[i].said->setVisible(!text.isEmpty());
    }

    QString hint(const QJsonObject &c, const QString &path, const QString &relation) const
    {
        if (c.contains("above") && c.contains("below")) return "It also has to be below " + QString::number(c.value("below").toDouble()) + ".";
        const auto n = c.value(numberKey(relation));
        if (!n.isDouble()) return {};
        if (relation == "near" && c.value("tolerance").isDouble() && c.value("tolerance").toDouble() == suggestedTolerance(path, n.toDouble()))
            return isCount(path) ? "The tolerance is a suggestion: 0, as this is a count." : "The tolerance is a suggestion: about 1% of the number. Change it to what the goal needs.";
        const auto v = current(path);
        if ((relation == "below" || relation == "above") && v && rounded(path, v->toDouble()) == n.toDouble())
            return QString("This is the value now. Leave some room, so that a good result is %1 it.").arg(relation);
        return {};
    }

    static double rounded(const QString &path, double x) { return isCount(path) ? x : QString::number(x, 'g', 6).toDouble(); }

    // An older place for the Why not of each criterion, by its name.
    QJsonObject oldWrong() const { return step().value("try").toObject().value("wrong").toObject(); }

    void setName(int i, const QString &to)
    {
        auto t = step().value("try").toObject();
        auto old = oldWrong();
        const QString from = criterion(i).value("label").toString();
        if (!old.contains(from)) return set(at(i) + ".label", to);
        auto all = criteria();
        auto c = criterion(i);
        if (!c.contains("wrong")) c.insert("wrong", old.value(from));
        c.insert("label", to);
        all[i] = c;
        old.remove(from);
        t.insert("criteria", all);
        t.insert("wrong", old);
        if (old.isEmpty()) t.remove("wrong");
        set("try", t);
    }

    static QString ownName(const QJsonObject &c)
    {
        return c.contains("event") ? outcomeLabel(c.value("event").toString(), c.value("command").toString()) : valueLabel(c.value("value").toString());
    }

    // The name follows the choice until the author gives one. Two rows cannot share a name.
    void change(int i, const QJsonObject &to)
    {
        const auto before = criterion(i);
        auto c = to;
        const QString label = before.value("label").toString(), was = ownName(before);
        const bool own = !label.isEmpty() && !QRegularExpression("^" + QRegularExpression::escape(was) + "( \\(\\d+\\))?$").match(label).hasMatch();
        if (!own && ownName(c) != was) {
            QStringList taken;
            const auto all = criteria();
            for (int k = 0; k < all.size(); ++k) if (k != i) taken << all[k].toObject().value("label").toString();
            QString name = ownName(c);
            for (int n = 2; taken.contains(name); ++n) name = QString("%1 (%2)").arg(ownName(c)).arg(n);
            c.insert("label", name);
        }
        set(at(i), c);
    }

    void chooseValue(int i, const QString &path)
    {
        auto c = criterion(i);
        if (path.isEmpty() || path == c.value("value").toString()) return;
        c.insert("value", path);
        // The number was for another value.
        for (const char *key : {"equals", "tolerance", "below", "above", "text"}) c.remove(key);
        const QString before = relationOf(criterion(i));
        const auto v = current(path);
        bool number = false;
        if (v) v->toDouble(&number);
        if (v ? !number : before == "text") c.insert("text", v.value_or(QString()));
        else if (before == "below" || before == "above") c.insert(before, "");
        change(i, c);
    }

    void chooseRelation(int i, const QString &to)
    {
        auto c = criterion(i);
        const QString from = relationOf(c);
        if (to == from) return;
        const auto was = c.value(numberKey(from));
        for (const char *key : {"equals", "tolerance", "below", "above", "text"}) c.remove(key);
        if (to == "text") c.insert("text", was.isDouble() ? QString::number(was.toDouble()) : QString());
        else if (was.isDouble()) c.insert(numberKey(to), was);
        else if (to != "near") c.insert(to, "");   // an empty number still says which way
        set(at(i), c);
    }

    void useCurrent(int i)
    {
        auto c = criterion(i);
        const QString path = c.value("value").toString(), relation = relationOf(c);
        const auto v = current(path);
        if (!v) return say(i, path.isEmpty() ? "Choose a value first." : "It has no value now. Open the model or the design and run it, then try again.");
        bool number = false;
        const double x = v->toDouble(&number);
        if (relation == "text") {
            c.insert("text", *v);
        } else if (!number) {
            return say(i, "It is \"" + *v + "\" now, which is not a number. Choose \"is exactly\".");
        } else {
            const double n = rounded(path, x);
            c.insert(numberKey(relation), n);
            if (relation == "near") c.insert("tolerance", suggestedTolerance(path, n));
        }
        set(at(i), c);
    }

    void addRow()
    {
        const int i = int(rows_.size());
        const QString path = at(i), what = QString("measure %1").arg(i + 1);
        Row row;
        row.box = new QWidget;
        auto column = plainColumn(row.box);
        row.title = bold({});
        auto head = header(column, row.title);
        auto remove = removeButton("makerTryRemove", "Remove it", what);
        connect(remove, &QToolButton::clicked, this, [this, path] {
            addValue_->setFocus();
            set(criteria().size() == 1 ? QString("try.criteria") : path, none);
        });
        head->addWidget(remove);

        row.outcome = combo("makerTryOutcome");
        row.outcome->setAccessibleName("Outcome, " + what);
        connect(row.outcome, &QComboBox::activated, this, [this, i, box = row.outcome](int k) {
            const auto to = box->itemData(k).toStringList();
            auto c = criterion(i);
            if (to.size() != 2 || to[0].isEmpty()) return;
            c.insert("event", to[0]);
            if (to[1].isEmpty()) c.remove("command");
            else c.insert("command", to[1]);
            if (c != criterion(i)) change(i, c);
        });
        column->addWidget(row.outcome);

        row.patternPage = new QWidget;
        auto pattern = plainColumn(row.patternPage);
        row.pattern = new QLineEdit;
        row.pattern->setObjectName("makerTryPattern");
        row.pattern->setAccessibleName("Pattern of the command, " + what);
        row.pattern->setToolTip("A regular expression. Write .* for a part the learner may choose.");
        connect(row.pattern, &QLineEdit::textEdited, this, [this, i](const QString &t) { writePattern(i, t); });
        field("Pattern of the command (.* is any text)", row.pattern, pattern);
        row.found = note({});
        row.found->setObjectName("makerTryFound");
        pattern->addWidget(row.found);
        column->addWidget(row.patternPage);

        row.measured = new QWidget;
        auto page = plainColumn(row.measured);
        row.value = new ValueBox("makerTryValue");
        row.value->setAccessibleName("Value, " + what);
        row.value->refresh = [this, i] { listValues(i); };
        connect(row.value, &QComboBox::activated, this, [this, i, box = row.value](int k) { chooseValue(i, box->itemData(k).toString()); });
        page->addWidget(row.value);
        auto line = new QHBoxLayout;
        line->setSpacing(4);
        row.relation = combo("makerTryRelation");
        row.relation->setMinimumContentsLength(8);
        row.relation->setAccessibleName("Compared, " + what);
        row.relation->addItem("is near", "near");
        row.relation->addItem("is below", "below");
        row.relation->addItem("is above", "above");
        row.relation->addItem("is exactly", "text");
        connect(row.relation, &QComboBox::activated, this, [this, i, box = row.relation](int k) { chooseRelation(i, box->itemData(k).toString()); });
        line->addWidget(row.relation);
        row.number = new NumberField("makerTryNumber");
        row.number->setAccessibleName("Number, " + what);
        row.number->setPlaceholderText("Number");
        row.number->typed = [this, i, path](const QJsonValue &v) {
            const QString relation = relationOf(criterion(i));
            set(path + "." + numberKey(relation), v.isUndefined() && relation != "near" ? QJsonValue("") : v);
        };
        line->addWidget(row.number, 1);
        row.text = new QLineEdit;
        row.text->setObjectName("makerTryText");
        row.text->setAccessibleName("Text, " + what);
        row.text->setPlaceholderText("Text, such as minimum");
        connect(row.text, &QLineEdit::textEdited, this, [this, path](const QString &t) { set(path + ".text", t); });
        line->addWidget(row.text, 1);
        page->addLayout(line);
        row.toleranceLine = new QWidget;
        auto within = new QHBoxLayout(row.toleranceLine);
        within->setContentsMargins(0, 0, 0, 0);
        within->setSpacing(4);
        within->addWidget(new QLabel("Tolerance"));
        row.tolerance = new NumberField("makerTryTolerance");
        row.tolerance->setAccessibleName("Tolerance, " + what);
        row.tolerance->setPlaceholderText("How far off still passes");
        row.tolerance->typed = [this, path](const QJsonValue &v) { set(path + ".tolerance", v); };
        within->addWidget(row.tolerance, 1);
        page->addWidget(row.toleranceLine);
        row.now = addButton("makerTryNow", "Use the current value", page);
        row.now->setAccessibleName("Use the current value, " + what);
        Theme::setRole(row.now, "command", "target");
        connect(row.now, &QPushButton::clicked, this, [this, i] { useCurrent(i); });
        row.said = note({});
        row.said->setObjectName("makerTrySaid");
        page->addWidget(row.said);
        column->addWidget(row.measured);

        row.name = new QLineEdit;
        row.name->setObjectName("makerTryName");
        row.name->setAccessibleName("Name on the card, " + what);
        connect(row.name, &QLineEdit::textEdited, this, [this, i](const QString &t) { setName(i, t); });
        field("Its name on the card", row.name, column);
        row.why = whyLines("makerTryWhy");
        row.why->setAccessibleName("Why not, " + what);
        row.why->setPlaceholderText("Shown when it does not pass. {value} is what was measured.");
        connect(row.why, &QPlainTextEdit::textChanged, this, [this, path, e = row.why] { setText(path + ".wrong", e->toPlainText()); });
        field("Why not", row.why, column);
        list_->addWidget(row.box);
        rows_ << row;
        watch(row.box);
    }

    QPlainTextEdit *goal_ = nullptr;
    QVBoxLayout *list_ = nullptr;
    QPushButton *addValue_ = nullptr, *addOutcome_ = nullptr;
    QLabel *noOutcome_ = nullptr;
    QList<Row> rows_;
};

class ChallengeForm : public StepForm
{
public:
    ChallengeForm(Draft &draft, QObject *keys) : StepForm("challenge", draft, keys) {}

protected:
    void addOwn() override
    {
        auto heading = new QLabel("Operations, in order");
        heading->setContentsMargins(0, 8, 0, 0);
        column_->addWidget(heading);
        column_->addWidget(note("The card lists them and ticks each one off. It points at no control."));
        auto list = new QWidget;
        list_ = plainColumn(list);
        list_->setSpacing(10);
        column_->addWidget(list);
        add_ = addButton("makerOperationAdd", "Add operation", column_);
        connect(add_, &QPushButton::clicked, this, [this] {
            const int i = int(rows_.size());
            set(at(i), QJsonObject{{"event", i ? "engine.runSucceeded" : "model.loaded"}});
            if (i < rows_.size()) rows_[i].event->setFocus();
        });
    }

    void readOwn(const QJsonObject &) override
    {
        const auto all = operations();
        fitRows(list_, rows_, all.size(), [this] { addRow(); });
        for (int i = 0; i < all.size(); ++i) {
            const auto o = operation(i);
            const auto &row = rows_[i];
            const QString event = o.value("event").toString();
            row.event->setCurrentIndex(row.event->findData(event));
            row.countLine->setVisible(counts(event));
            row.count->setValue(o.value("iterations").toInt());
            fill(row.name, o.value("label").toString());
            row.name->setPlaceholderText(Tutorial::challengeLabel(event, o.value("iterations").toInt()));
            row.up->setEnabled(i > 0);
            row.down->setEnabled(i < all.size() - 1);
        }
    }

    QWidget *ownField(const QString &name) override
    {
        if (!name.startsWith("challenge")) return nullptr;
        const int i = rowOf(name);
        if (i < 0 || i >= rows_.size()) return add_;
        return name.endsWith(".iterations") && !rows_[i].countLine->isHidden() ? static_cast<QWidget *>(rows_[i].count)
               : name.endsWith(".label") ? static_cast<QWidget *>(rows_[i].name) : rows_[i].event;
    }

private:
    struct Row {
        QWidget *box;
        QToolButton *up, *down;
        QComboBox *event;
        QWidget *countLine;
        QSpinBox *count;
        QLineEdit *name;
    };

    static QString at(int i) { return QString("challenge.operations[%1]").arg(i); }
    static bool counts(const QString &event) { return event == "engine.stepSucceeded" || event == "engine.runSucceeded"; }
    QJsonArray operations() const { return step().value("challenge").toObject().value("operations").toArray(); }
    // A file may name an operation by its event alone.
    QJsonObject operation(int i) const
    {
        const auto v = operations().at(i);
        return v.isString() ? QJsonObject{{"event", v}} : v.toObject();
    }

    void change(int i, const QString &key, const QJsonValue &value)
    {
        if (operations().at(i).isObject()) return set(at(i) + "." + key, value);
        auto o = operation(i);
        if (!value.isUndefined()) o.insert(key, value);
        set(at(i), o);
    }

    void swap(int from, int to)
    {
        auto list = operations();
        if (to < 0 || to >= list.size()) return;
        const auto moved = list.takeAt(from);
        list.insert(to, moved);
        set("challenge.operations", list);
        // The focus goes with the operation, also when its own button is now off.
        const auto &row = rows_[to];
        auto button = to < from ? row.up : row.down;
        if (!button->isEnabled()) button = to < from ? row.down : row.up;
        button->setFocus();
    }

    void addRow()
    {
        const int i = int(rows_.size());
        const QString what = QString("operation %1").arg(i + 1);
        Row row;
        row.box = new QWidget;
        auto column = plainColumn(row.box);
        auto head = header(column, bold("O" + what.mid(1)));
        const auto tool = [&](const QString &name, const QString &text, const QString &icon, auto run) {
            auto b = removeButton(name, text, what);
            Theme::themed(b, icon);
            connect(b, &QToolButton::clicked, this, run);
            head->addWidget(b);
            return b;
        };
        row.up = tool("makerOperationUp", "Move the operation up", "chevron-up", [this, i] { swap(i, i - 1); });
        row.down = tool("makerOperationDown", "Move the operation down", "chevron-down", [this, i] { swap(i, i + 1); });
        tool("makerOperationRemove", "Remove the operation", "trash-2", [this, i] {
            add_->setFocus();
            set(operations().size() == 1 ? QString("challenge.operations") : at(i), none);
        });
        row.event = combo("makerOperation");
        row.event->setAccessibleName("O" + what.mid(1));
        for (const auto &[label, event] : {std::pair<const char *, const char *>{"Load a model", "model.loaded"}, {"Refine the mesh", "engine.refineSucceeded"},
                 {"Step", "engine.stepSucceeded"}, {"Run", "engine.runSucceeded"}, {"Any other command", "engine.commandSucceeded"}})
            row.event->addItem(label, event);
        connect(row.event, &QComboBox::activated, this, [this, i, box = row.event](int k) {
            auto o = operation(i);
            const QString event = box->itemData(k).toString();
            if (event == o.value("event").toString()) return;
            o.insert("event", event);
            if (!counts(event)) o.remove("iterations");
            set(at(i), o);
        });
        column->addWidget(row.event);
        row.countLine = new QWidget;
        auto line = new QHBoxLayout(row.countLine);
        line->setContentsMargins(0, 0, 0, 0);
        line->setSpacing(4);
        line->addWidget(new QLabel("Iterations in all"));
        row.count = new QSpinBox;
        row.count->setObjectName("makerOperationCount");
        row.count->setAccessibleName("Iterations in all, " + what);
        row.count->setRange(0, 1000000);
        row.count->setSpecialValueText("Any number");
        row.count->setFocusPolicy(Qt::StrongFocus);
        connect(row.count, &QSpinBox::valueChanged, this, [this, i](int n) { change(i, "iterations", n ? QJsonValue(n) : none); });
        line->addWidget(row.count, 1);
        column->addWidget(row.countLine);
        row.name = new QLineEdit;
        row.name->setObjectName("makerOperationName");
        row.name->setAccessibleName("Name on the card, " + what);
        connect(row.name, &QLineEdit::textEdited, this, [this, i](const QString &t) { change(i, "label", t.isEmpty() ? none : QJsonValue(t)); });
        field("Its name on the card", row.name, column);
        list_->addWidget(row.box);
        rows_ << row;
        watch(row.box);
    }

    QVBoxLayout *list_ = nullptr;
    QPushButton *add_ = nullptr;
    QList<Row> rows_;
};

} // namespace

StepForm *makeTryForm(Draft &draft, QObject *keys) { return new TryForm(draft, keys); }
StepForm *makeChallengeForm(Draft &draft, QObject *keys) { return new ChallengeForm(draft, keys); }

} // namespace Learn

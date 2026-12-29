// D-297 Task 40: the maker's step forms (see makerstep.h).
#include "learn/makerstep.h"

#include "learn/index.h"
#include "learn/learncard.h"
#include "learn/makerfields.h"
#include "learn/stepchoices.h"
#include "theme.h"

#include <QAbstractItemView>
#include <QCompleter>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStringListModel>
#include <QToolButton>
#include <QVBoxLayout>

namespace Learn {

namespace {

// Chooses the item with `id`, adding one for a value this build does not offer.
void choose(QComboBox *box, const QString &id)
{
    if (!id.isEmpty() && box->findData(id) < 0) box->addItem(id, id);
    box->setCurrentIndex(qMax(0, box->findData(id)));
}

// Hints may be one string, and an older name is "hint".
QStringList linesOf(const QJsonObject &step, const QString &key)
{
    const auto v = step.contains(key) || key != "hints" ? step.value(key) : step.value("hint");
    if (v.isString()) return {v.toString()};
    QStringList list;
    for (const auto item : v.toArray()) list << item.toString();
    return list;
}

// "Done when" for a step the learner does.
class ActionForm : public StepForm
{
public:
    using StepForm::StepForm;

protected:
    void addOwn() override
    {
        done_ = combo("makerStepDone");
        done_->setPlaceholderText("Choose");
        connect(done_, &QComboBox::activated, this, [this](int i) { set("complete", done_->itemData(i).toString()); });
        field("Done when", done_);
        note_ = note({});
        column_->addWidget(note_);
    }
    void readOwn(const QJsonObject &o) override
    {
        const auto choices = offered();
        const QString now = o.value("complete").toString();
        QStringList ids, shown;
        for (const auto &c : choices) ids << c.event;
        if (!now.isEmpty() && !ids.contains(now)) ids << now;   // Check says what is wrong with it
        for (int i = 0; i < done_->count(); ++i) shown << done_->itemData(i).toString();
        if (ids != shown) {
            done_->clear();
            for (const auto &id : std::as_const(ids)) done_->addItem(doneText(id), id);
            done_->view()->setMinimumWidth(done_->view()->sizeHintForColumn(0) + 24);
        }
        done_->setCurrentIndex(done_->findData(now));
        note_->setText(now.isEmpty() ? QString("Choose a control to add what can be done with it.") : doneText(now));
    }
    QWidget *ownField(const QString &name) override { return name == "complete" ? done_ : nullptr; }
    void controlChanged() override
    {
        QStringList ids;
        for (const auto &c : offered()) ids << c.event;
        const QString now = step().value("complete").toString();
        if (ids.contains(now)) return;
        // Using the control is what most steps ask for.
        const QString use = ids.contains("target.activated") ? "target.activated" : ids.contains("target.changed") ? "target.changed" : "";
        setText("complete", use);
    }

private:
    QList<DoneChoice> offered() const
    {
        DoneContext c;
        c.target = step().value("target").toString();
        c.workspace = step().value("workspace").toString();
        c.practiceDesign = draft_.lesson().value("practice").toObject().contains("design");
        for (int i = 0; i < step_; ++i) c.afterExercise |= draft_.step(i).contains("exercise");
        return doneChoices(c);
    }
    QComboBox *done_ = nullptr;
    QLabel *note_ = nullptr;
};

class TourForm : public StepForm
{
public:
    using StepForm::StepForm;

protected:
    void addOwn() override
    {
        auto list = new QWidget;
        rows_ = plainColumn(list);
        rows_->setSpacing(10);
        auto label = new QLabel("Stops");
        label->setContentsMargins(0, 8, 0, 0);
        column_->addWidget(label);
        column_->addWidget(list);
        add_ = new EnterButton("Add stop");
        add_->setObjectName("makerStopAdd");
        Theme::setRole(add_, "command", "plus");
        connect(add_, &QPushButton::clicked, this, [this] {
            const int n = int(stops().size());
            set(QString("stops[%1]").arg(n), QJsonObject{{"target", ""}, {"title", ""}, {"text", ""}});
            if (n < rowList_.size()) rowList_[n].control->edit()->setFocus();
        });
        auto line = new QHBoxLayout;
        line->addWidget(add_);
        line->addStretch();
        column_->addLayout(line);
    }

    void readOwn(const QJsonObject &o) override
    {
        const auto list = stops();
        while (rowList_.size() > list.size()) {
            auto row = rowList_.takeLast();
            rows_->removeWidget(row.box);
            row.box->hide();
            row.box->deleteLater();   // its own click may have led here
        }
        while (rowList_.size() < list.size()) addRow();
        for (int i = 0; i < list.size(); ++i) {
            const auto stop = list.at(i).toObject();
            const auto &row = rowList_[i];
            row.control->setWorkspace(o.value("workspace").toString());
            row.control->setTarget(stop.value("target").toString());
            fill(row.title, stop.value("title").toString());
            fill(row.text, stop.value("text").toString());
            row.up->setEnabled(i > 0);
            row.down->setEnabled(i < list.size() - 1);
        }
    }

    QWidget *ownField(const QString &name) override
    {
        if (!name.startsWith("stops")) return nullptr;
        const int i = name.section('[', 1).section(']', 0, 0).toInt();
        if (!name.contains('[') || i >= rowList_.size()) return add_;
        const QString part = name.section('.', 1, 1);
        if (part == "title") return rowList_[i].title;
        if (part == "text") return rowList_[i].text;
        return rowList_[i].control->edit();
    }

private:
    struct Row {
        QWidget *box;
        ControlField *control;
        QLineEdit *title;
        QPlainTextEdit *text;
        QToolButton *up, *down;
    };
    QJsonArray stops() const { return step().value("stops").toArray(); }

    void addRow()
    {
        const int i = int(rowList_.size());
        const QString path = QString("stops[%1].").arg(i), name = QString("Stop %1").arg(i + 1);
        Row row;
        row.box = new QWidget;
        auto column = plainColumn(row.box);
        auto head = new QHBoxLayout;
        head->setSpacing(2);
        auto label = new QLabel(name);
        label->setStyleSheet("font-weight: bold;");
        head->addWidget(label);
        head->addStretch();
        const auto tool = [&](const QString &object, const QString &text, const QString &icon, auto run) {
            auto b = new QToolButton;
            b->setObjectName(object);
            b->setAutoRaise(true);
            b->setToolTip(text);
            b->setAccessibleName(text + ", " + name.toLower());
            Theme::themed(b, icon);
            connect(b, &QToolButton::clicked, this, run);
            head->addWidget(b);
            return b;
        };
        row.up = tool("makerStopUp", "Move the stop up", "chevron-up", [this, i] { swap(i, i - 1); });
        row.down = tool("makerStopDown", "Move the stop down", "chevron-down", [this, i] { swap(i, i + 1); });
        tool("makerStopRemove", "Remove the stop", "trash-2", [this, i] {
            add_->setFocus();
            set(QString("stops[%1]").arg(i), QJsonValue(QJsonValue::Undefined));
        });
        column->addLayout(head);
        row.control = new ControlField("makerStopControl", name + ", control");
        row.control->chosen = [this, i, path](const QString &target) {
            together("Choose control", [&] {
                set(path + "target", target);
                if (target.isEmpty()) return;
                if (step().value("workspace").toString().isEmpty()) setWorkspace(controlWorkspace(target));
                if (stops().at(i).toObject().value("title").toString().trimmed().isEmpty())
                    set(path + "title", controlLabel(target).section(" (", 0, 0));
            });
        };
        row.control->setPick(pick_);
        field("Control", row.control, column);
        row.title = new QLineEdit;
        row.title->setObjectName("makerStopTitle");
        row.title->setAccessibleName(name + ", title");
        connect(row.title, &QLineEdit::textEdited, this, [this, path](const QString &t) { set(path + "title", t); });
        field("Title", row.title, column);
        row.text = lines("makerStopText", "What to notice here");
        row.text->setAccessibleName(name + ", text");
        connect(row.text, &QPlainTextEdit::textChanged, this, [this, path, e = row.text] { set(path + "text", e->toPlainText()); });
        field("Text", row.text, column);
        rows_->addWidget(row.box);
        watch(row.box);
        rowList_ << row;
    }

    void swap(int from, int to)
    {
        auto list = stops();
        if (to < 0 || to >= list.size()) return;
        const auto moved = list.takeAt(from);
        list.insert(to, moved);
        set("stops", list);
        // The focus goes with the stop, also when its own button is now off.
        const auto &row = rowList_[to];
        auto button = to < from ? row.up : row.down;
        if (!button->isEnabled()) button = to < from ? row.down : row.up;
        button->setFocus();
    }

    QVBoxLayout *rows_ = nullptr;
    QPushButton *add_ = nullptr;
    QList<Row> rowList_;
};

} // namespace

// ---- Fields ------------------------------------------------------------------

ControlField::ControlField(const QString &name, const QString &label, QWidget *parent) : QWidget(parent)
{
    auto column = plainColumn(this);
    edit_ = new QLineEdit;
    edit_->setObjectName(name);
    edit_->setAccessibleName(label);
    edit_->setPlaceholderText("Type part of a control's name");
    edit_->setClearButtonEnabled(true);
    auto line = new QHBoxLayout;
    line->setSpacing(4);
    line->addWidget(edit_, 1);
    pick_ = new QToolButton;
    pick_->setObjectName(QString(name).replace("Control", "Pick"));
    pick_->setToolTip("Pick on screen");
    pick_->setAccessibleName("Pick on screen, " + label.toLower());
    pick_->setAutoRaise(true);
    Theme::themed(pick_, "mouse-pointer-click");
    pick_->hide();
    connect(pick_, &QToolButton::clicked, this, [this] {
        say("Click a control. The wheel or Up takes what is around it, Down goes back. Hold Ctrl to scroll or to change the workspace. Esc cancels.");
        start_([field = QPointer<ControlField>(this)](const QString &target) {
            if (!field) return;
            field->note_->hide();
            if (!target.isEmpty()) field->choose(target);
        });
    });
    line->addWidget(pick_);
    column->addLayout(line);
    note_ = note({});
    note_->setObjectName(name + "Unknown");
    note_->hide();
    column->addWidget(note_);
    setFocusProxy(edit_);

    model_ = new QStringListModel(this);
    auto completer = new QCompleter(model_, this);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    completer->setMaxVisibleItems(12);
    edit_->setCompleter(completer);
    // Queued: the completer writes the line after it has sent this.
    connect(completer, qOverload<const QString &>(&QCompleter::activated), this, [this](const QString &t) { commit(t); }, Qt::QueuedConnection);
    connect(edit_, &QLineEdit::textEdited, this, [this](const QString &t) {
        note_->hide();
        if (t.isEmpty()) commit(t);
    });
    connect(edit_, &QLineEdit::editingFinished, this, [this, completer] {
        if (!completer->popup()->isVisible()) commit(edit_->text());
    });
    workspace_ = "-";
    setWorkspace({});
}

void ControlField::setWorkspace(const QString &workspace)
{
    if (workspace == workspace_) return;
    workspace_ = workspace;
    QStringList labels;
    for (const auto &c : controlChoices())
        if (workspace.isEmpty() || c.workspace.isEmpty() || c.workspace == workspace) labels << c.label;
    model_->setStringList(labels);
}

void ControlField::say(const QString &text)
{
    note_->setText(text);
    note_->show();
}

void ControlField::setPick(const PickStart &start)
{
    start_ = start;
    pick_->setVisible(bool(start_));
}

void ControlField::choose(const QString &target)
{
    const QString in = controlWorkspace(target);
    if (!workspace_.isEmpty() && !in.isEmpty() && in != workspace_)
        return say(QString("%1 is not in %2, the workspace of this step.").arg(controlLabel(target), workspace_));
    edit_->setModified(false);
    if (target != target_ && chosen) chosen(target);
    setTarget(target);
}

void ControlField::setTarget(const QString &target)
{
    // A name half typed stays while another field changes.
    if (target == target_ && edit_->isModified() && edit_->hasFocus()) return;
    target_ = target;
    const QString label = target.isEmpty() ? QString() : controlLabel(target);
    if (edit_->text() != label) {
        edit_->setText(label);
        edit_->setCursorPosition(0);
    }
    edit_->setModified(false);
    edit_->setToolTip(label);
    note_->hide();
}

void ControlField::commit(const QString &text)
{
    if (!edit_->isModified() && text == edit_->text() && text == (target_.isEmpty() ? QString() : controlLabel(target_))) return;
    const QString target = controlTyped(text);
    if (target.isEmpty() && !text.trimmed().isEmpty()) return say("No control has this name. Choose one from the list.");
    edit_->setModified(false);
    if (target != target_ && chosen) chosen(target);
    setTarget(target);
}

HintLines::HintLines(const QString &name, const QString &label, int most)
{
    auto column = plainColumn(this);
    for (int i = 0; i < most; ++i) {
        auto e = new QLineEdit;
        e->setObjectName(name);
        e->setAccessibleName(QString("%1 %2").arg(label).arg(i + 1));
        connect(e, &QLineEdit::textEdited, this, [this, i](const QString &t) { if (typed) typed(i, t); });
        connect(e, &QLineEdit::editingFinished, this, [this] { if (left) left(); });
        column->addWidget(e);
        edits << e;
    }
    setFocusProxy(edits[0]);
}

void HintLines::setLines(const QStringList &lines)
{
    for (int i = 0; i < edits.size(); ++i) {
        fill(edits[i], lines.value(i));
        edits[i]->setVisible(i <= lines.size());
    }
}

// ---- The shared form ---------------------------------------------------------

StepForm *StepForm::make(const QString &kind, Draft &draft, QObject *keys, const ControlField::PickStart &pick, const Published &published, ExerciseDesk *desk, GoalSource *goals)
{
    StepForm *form = nullptr;
    if (kind == "action") form = new ActionForm(kind, draft, keys);
    else if (kind == "tour") form = new TourForm(kind, draft, keys);
    else if (kind == "quiz") form = makeQuizForm(draft, keys);
    else if (kind == "predict") form = makePredictForm(draft, keys);
    else if (kind == "try") form = makeTryForm(draft, keys);
    else if (kind == "challenge") form = makeChallengeForm(draft, keys);
    else if ((kind == "blank" || kind == "repair") && desk) form = makeExerciseForm(kind, draft, keys);
    else form = new StepForm(kind, draft, keys);
    form->pick_ = pick;
    form->published_ = published;
    form->desk_ = desk;
    form->goals_ = goals;
    form->build();
    return form;
}

StepForm::StepForm(const QString &kind, Draft &draft, QObject *keys) : draft_(draft), kind_(kind), keys_(keys)
{
    setObjectName("makerStepForm");
}

QLabel *StepForm::field(const QString &text, QWidget *control) { return field(text, control, column_); }

QLabel *StepForm::field(const QString &text, QWidget *control, QVBoxLayout *column)
{
    auto label = new QLabel(text);
    label->setContentsMargins(0, column->count() && column == column_ ? 8 : 0, 0, 0);
    label->setBuddy(control);
    if (control->accessibleName().isEmpty()) control->setAccessibleName(text);
    column->addWidget(label);
    column->addWidget(control);
    return label;
}

void StepForm::build()
{
    column_ = new QVBoxLayout(this);
    column_->setContentsMargins(10, 8, 10, 10);
    column_->setSpacing(4);

    title_ = new QLineEdit;
    title_->setObjectName("makerStepTitle");
    title_->setPlaceholderText("A few words for the card and the list of steps");
    connect(title_, &QLineEdit::textEdited, this, [this](const QString &t) { set("title", t); });
    field("Title", title_);

    text_ = lines("makerStepText", kind_ == "action" ? "What to do, and why" : "What the learner reads on the card");
    text_->setFixedHeight(text_->fontMetrics().lineSpacing() * 5 + 14);
    connect(text_, &QPlainTextEdit::textChanged, this, [this] { set("text", text_->toPlainText()); });
    field("Text", text_);
    recorded_ = note("Edit this text: Record wrote it from the control's help.");
    recorded_->setObjectName("makerStepRecorded");
    column_->addWidget(recorded_);

    workspace_ = combo("makerStepWorkspace");
    workspace_->addItem("Any workspace", QString());
    for (const auto &w : Tutorial::workspaceNames()) workspace_->addItem(w, w);
    // The loader allows these kinds one workspace only.
    workspace_->setEnabled(kind_ != "blank" && kind_ != "repair" && kind_ != "predict");
    connect(workspace_, &QComboBox::activated, this, [this](int i) {
        if (workspace_->itemData(i).toString() == step().value("workspace").toString()) return;
        together("Change workspace", [&] {
            setWorkspace(workspace_->itemData(i).toString());
            controlChanged();
        });
    });
    field("Workspace", workspace_);

    // A tour's stops have their own, and a challenge hides its controls.
    if (kind_ != "tour" && kind_ != "challenge") {
        control_ = new ControlField("makerStepControl", "Control");
        control_->chosen = [this](const QString &target) { setControl(target); };
        control_->setPick(pick_);
        controlLabel_ = field("Control", control_);
    }

    addOwn();

    hints_ = new HintLines("makerStepHint", "Hint");
    hints_->typed = [this](int i, const QString &t) { typeLine("hints", i, t); };
    hints_->left = [this] { tidyLines("hints"); };
    hints_->edits[0]->setPlaceholderText("Where to look");
    field("Hints", hints_);

    solution_ = lines("makerStepSolution", "Shown when the learner asks for it");
    connect(solution_, &QPlainTextEdit::textChanged, this, [this] { setText("solution", solution_->toPlainText()); });
    field("Solution", solution_);

    success_ = lines("makerStepSuccess", "Shown when the step is done");
    connect(success_, &QPlainTextEdit::textChanged, this, [this] {
        // An older name of the field is "feedback"; typing moves it over.
        if (filling_) return;
        const QString t = success_->toPlainText();
        if (!step().contains("feedback")) return setText("success", t);
        together("Edit step", [&] {
            set("feedback", QJsonValue(QJsonValue::Undefined));
            setText("success", t);
        });
    });
    field("Note after success", success_);

    manual_ = new QLineEdit;
    manual_->setObjectName("makerStepManual");
    manual_->setPlaceholderText("commands.htm#refine");
    connect(manual_, &QLineEdit::textEdited, this, [this](const QString &t) { setManual(t.trimmed()); });
    field("Manual page", manual_);

    skill_ = combo("makerStepSkill");
    skill_->addItem("No skill", QString());
    for (const auto &id : bundled().skillIds()) {
        skill_->addItem(bundled().skillText(id), id);
        skill_->setItemData(skill_->count() - 1, bundled().skillText(id), Qt::ToolTipRole);
    }
    connect(skill_, &QComboBox::activated, this, [this](int i) { setText("skill", skill_->itemData(i).toString()); });
    field("Skill it shows", skill_);

    advanced_ = new QToolButton;
    advanced_->setObjectName("makerStepAdvanced");
    advanced_->setText("Advanced");
    advanced_->setCheckable(true);
    advanced_->setAutoRaise(true);
    advanced_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    Theme::themed(advanced_, "chevrons-right");
    column_->addSpacing(8);
    column_->addWidget(advanced_, 0, Qt::AlignLeft);
    advancedPage_ = new QWidget;
    auto more = plainColumn(advancedPage_);
    width_ = new QSpinBox;
    width_->setObjectName("makerCardWidth");
    width_->setRange(299, 420);   // the loader takes 300 to 420; the first value stands for none
    width_->setSpecialValueText("Automatic");
    width_->setFocusPolicy(Qt::StrongFocus);
    connect(width_, &QSpinBox::valueChanged, this, [this](int n) { setCard("width", n > 299 ? QJsonValue(n) : QJsonValue(QJsonValue::Undefined)); });
    field("Card width", width_, more);
    scrim_ = combo("makerDimming");
    scrim_->addItem("Automatic", QString());
    scrim_->addItem("Dim everything else", "dim");
    scrim_->addItem("Dim and block everything else", "block");
    scrim_->addItem("No dimming", "none");
    connect(scrim_, &QComboBox::activated, this, [this](int i) { setText("scrim", scrim_->itemData(i).toString()); });
    field("Dimming", scrim_, more);
    agentHints_ = new HintLines("makerAgentHint", "Hint for an agent");
    agentHints_->typed = [this](int i, const QString &t) { typeLine("agent_hints", i, t); };
    agentHints_->left = [this] { tidyLines("agent_hints"); };
    field("Hints for an attached agent", agentHints_, more);
    more->addWidget(note("An agent gives these to the learner. They are not shown on the card."));
    advancedPage_->hide();
    connect(advanced_, &QToolButton::toggled, this, [this](bool on) {
        advancedPage_->setVisible(on);
        Theme::themed(advanced_, on ? "chevrons-down" : "chevrons-right");
    });
    column_->addWidget(advancedPage_);
    column_->addStretch(1);
    watch(this);
}

void StepForm::watch(QWidget *root)
{
    for (auto w : root->findChildren<QWidget *>())
        if (qobject_cast<QLineEdit *>(w) || qobject_cast<QPlainTextEdit *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QSpinBox *>(w))
            w->installEventFilter(keys_);
    orderTabs();
}

// Tab goes down the page. Qt puts a field made later at the end instead.
void StepForm::orderTabs()
{
    QWidget *last = nullptr;
    const std::function<void(QLayout *)> walk = [&](QLayout *layout) {
        for (int i = 0; i < layout->count(); ++i) {
            auto item = layout->itemAt(i);
            if (item->layout()) walk(item->layout());
            auto w = item->widget();
            if (!w) continue;
            if (w->focusPolicy() & Qt::TabFocus && !w->focusProxy()) {
                if (last) setTabOrder(last, w);
                last = w;
            } else if (w->layout()) {
                walk(w->layout());
            }
        }
    };
    walk(column_);
}

void StepForm::showControl(bool on)
{
    controlLabel_->setVisible(on);
    control_->setVisible(on);
    workspace_->setEnabled(on);
}

void StepForm::set(const QString &path, const QJsonValue &value)
{
    if (!filling_) draft_.setField(step_, path, value);
}

FormAccess StepForm::access()
{
    return {[this] { return step(); }, [this](const QString &path, const QJsonValue &value) { set(path, value); },
            [this](const QString &text, const std::function<void()> &change) { together(text, change); }, [this](QWidget *w) { watch(w); }};
}

void StepForm::setText(const QString &path, const QString &text)
{
    set(path, text.isEmpty() ? QJsonValue(QJsonValue::Undefined) : QJsonValue(text));
}

void StepForm::together(const QString &text, const std::function<void()> &change)
{
    if (filling_ || step_ < 0) return;   // an empty one would still count as a change
    auto undo = draft_.undoStack();
    undo->beginMacro(text);
    change();
    undo->endMacro();
}

void StepForm::setControl(const QString &target)
{
    together("Choose control", [&] {
        setText("target", target);
        // A tag needs the control it names.
        if (target.isEmpty()) set("tag", QJsonValue(QJsonValue::Undefined));
        if (const QString w = controlWorkspace(target); !w.isEmpty() && workspace_->isEnabled()) setWorkspace(w);
        controlChanged();
    });
}

void StepForm::typeLine(const QString &key, int line, const QString &text)
{
    if (filling_) return;
    if (!step().value(key).isArray()) {   // one string, or the older name
        const auto list = linesOf(step(), key);
        if (list.isEmpty()) return set(key + "[0]", text);
        return together("Edit step", [&] {
            if (key == "hints") set("hint", QJsonValue(QJsonValue::Undefined));
            set(key, QJsonArray::fromStringList(list));
            set(QString("%1[%2]").arg(key).arg(line), text);
        });
    }
    set(QString("%1[%2]").arg(key).arg(line), text);
}

void StepForm::tidyLines(const QString &key)
{
    const auto list = linesOf(step(), key);
    QStringList kept;
    for (const auto &l : list) if (!l.trimmed().isEmpty()) kept << l;
    if (filling_ || kept == list) return;
    set(key, kept.isEmpty() ? QJsonValue(QJsonValue::Undefined) : QJsonValue(QJsonArray::fromStringList(kept)));
}

void StepForm::setManual(const QString &page)
{
    if (page.isEmpty() || !step().value("manual").isObject()) return setText("manual", page);
    set("manual.page", page);
}

void StepForm::setCard(const QString &key, const QJsonValue &value)
{
    auto card = step().value("card").toObject();
    if (!value.isUndefined() || card.size() > 1) return set("card." + key, value);
    if (card.contains(key)) set("card", QJsonValue(QJsonValue::Undefined));
}

void StepForm::read(int step)
{
    step_ = step;
    if (step < 0) return;
    const auto o = this->step();
    filling_ = true;
    fill(title_, o.value("title").toString());
    fill(text_, o.value("text").toString());
    recorded_->setVisible(o.value("recorded").toBool());
    choose(workspace_, o.value("workspace").toString());
    if (control_) control_->setTarget(o.value("target").toString());
    readOwn(o);
    hints_->setLines(linesOf(o, "hints"));
    fill(solution_, o.value("solution").toString());
    fill(success_, o.value(o.value("success").toString().isEmpty() ? "feedback" : "success").toString());
    const auto manual = o.value("manual");
    fill(manual_, manual.isObject() ? manual.toObject().value("page").toString() : manual.toString());
    choose(skill_, o.value("skill").toString());
    width_->setValue(o.value("card").toObject().value("width").toInt(299));
    choose(scrim_, o.value("scrim").toString());
    agentHints_->setLines(linesOf(o, "agent_hints"));
    filling_ = false;
    if (const QString id = draft_.stepId(step); id != shownId_) {
        shownId_ = id;
        for (auto p = parentWidget(); p; p = p->parentWidget())
            if (auto scroll = qobject_cast<QScrollArea *>(p)) { scroll->verticalScrollBar()->setValue(0); break; }
    }
}

void StepForm::focusField(const QString &field)
{
    const QString name = field.section('[', 0, 0).section('.', 0, 0);
    if (name == "card" || name == "scrim" || name == "agent_hints") advanced_->setChecked(true);
    const QHash<QString, QWidget *> fields{{"title", title_}, {"text", text_}, {"workspace", workspace_}, {"target", control_}, {"hints", hints_},
        {"hint", hints_}, {"solution", solution_}, {"success", success_}, {"feedback", success_}, {"manual", manual_}, {"skill", skill_},
        {"card", width_}, {"scrim", scrim_}, {"agent_hints", agentHints_}};
    QWidget *w = ownField(field);
    if (!w) w = fields.value(name);
    (w && w->isEnabled() ? w : title_)->setFocus();
}

} // namespace Learn

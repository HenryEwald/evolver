// D-297 Task 39: the maker's About tab (see makerabout.h).
#include "learn/makerabout.h"

#include "learn/index.h"
#include "learn/levelbadge.h"
#include "theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

namespace Learn {

namespace {

QStringList strings(const QJsonValue &v)
{
    QStringList list;
    for (const auto item : v.toArray()) list << item.toString();
    return list;
}

// An empty list is left out of the file.
QJsonValue list(const QStringList &ids)
{
    return ids.isEmpty() ? QJsonValue(QJsonValue::Undefined) : QJsonValue(QJsonArray::fromStringList(ids));
}

QLabel *note(const QString &text)
{
    auto label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setProperty("mutedNote", true);
    return label;
}

QPlainTextEdit *lines(const QString &name, const QString &placeholder)
{
    auto edit = new QPlainTextEdit;
    edit->setObjectName(name);
    edit->setPlaceholderText(placeholder);
    edit->setTabChangesFocus(true);
    edit->setFixedHeight(edit->fontMetrics().lineSpacing() * 3 + 14);
    return edit;
}

// A longer name must not widen the dock.
QComboBox *combo(const QString &name)
{
    auto box = new QComboBox;
    box->setObjectName(name);
    box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    box->setMinimumContentsLength(12);
    box->setFocusPolicy(Qt::StrongFocus);
    return box;
}

const QList<QPair<QString, QString>> categories{{"tool", "Tools"}, {"problem", "Problems"}, {"fix", "Fix something"}};

} // namespace

int suggestedMinutes(const Draft &draft)
{
    // Reading takes half a minute; what the learner works out takes longer.
    static const QHash<QString, double> perKind{{"read", 0.5}, {"recap", 0.5}, {"tour", 1}, {"action", 1}, {"quiz", 1}, {"predict", 2},
                                                {"try", 2}, {"challenge", 3}, {"blank", 3}, {"repair", 3}};
    double total = 0;
    for (int i = 0; i < draft.stepCount(); ++i) total += perKind.value(draft.step(i).value("kind").toString(), 1);
    return qMin(int(std::ceil(total)), Tutorial::MaxLessonMinutes);
}

PickList::PickList(const QString &name, const QString &addText, QWidget *parent) : QWidget(parent), name_(name), addText_(addText)
{
    auto column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(4);
    rows_ = new QVBoxLayout;
    rows_->setSpacing(2);
    column->addLayout(rows_);
    add_ = combo(name);
    add_->setAccessibleName(addText);
    column->addWidget(add_);
    connect(add_, &QComboBox::activated, this, [this](int i) {
        const QString id = add_->itemData(i).toString();
        if (id.isEmpty() || !changed) return;
        changed(chosen_ + QStringList{id});
    });
}

QString PickList::text(const QString &id) const
{
    for (const auto &c : choices_) if (c.first == id) return c.second;
    return id;
}

void PickList::setChoices(const QList<QPair<QString, QString>> &choices)
{
    choices_ = choices;
    fill();
}

void PickList::setChosen(const QStringList &ids)
{
    if (ids == chosen_) return;
    chosen_ = ids;
    fill();
}

void PickList::fill()
{
    const auto focused = window()->focusWidget();
    const bool hadFocus = focused && isAncestorOf(focused);
    while (auto item = rows_->takeAt(0)) {
        item->widget()->hide();
        item->widget()->deleteLater();   // its own click may have led here
        delete item;
    }
    for (const auto &id : std::as_const(chosen_)) {
        auto line = new QWidget;
        auto row = new QHBoxLayout(line);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(4);
        auto label = new QLabel(text(id));
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        row->addWidget(label, 1);
        auto remove = new QToolButton;
        remove->setObjectName(name_ + "Remove");
        remove->setAutoRaise(true);
        remove->setToolTip("Remove");
        remove->setAccessibleName("Remove " + text(id));
        Theme::themed(remove, "x");
        connect(remove, &QToolButton::clicked, this, [this, id] {
            QStringList rest = chosen_;
            rest.removeAll(id);
            if (changed) changed(rest);
        });
        row->addWidget(remove, 0, Qt::AlignTop);
        rows_->addWidget(line);
    }
    add_->clear();
    add_->addItem(addText_);
    for (const auto &c : std::as_const(choices_))
        if (!chosen_.contains(c.first)) {
            add_->addItem(c.second, c.first);
            add_->setItemData(add_->count() - 1, c.second, Qt::ToolTipRole);
        }
    add_->setEnabled(add_->count() > 1);
    if (hadFocus) add_->setFocus();
}

MakerAbout::MakerAbout(Draft &draft, QWidget *parent) : QWidget(parent), draft_(draft)
{
    setObjectName("makerAbout");
    auto column = new QVBoxLayout(this);
    column->setContentsMargins(10, 10, 10, 10);
    column->setSpacing(4);
    const auto field = [&](const QString &text, QWidget *control) {
        auto label = new QLabel(text);
        label->setContentsMargins(0, column->count() ? 8 : 0, 0, 0);
        label->setBuddy(control);
        if (control->accessibleName().isEmpty()) control->setAccessibleName(text);
        column->addWidget(label);
        column->addWidget(control);
    };

    title_ = new QLineEdit;
    title_->setObjectName("makerTitle");
    title_->setPlaceholderText("Name the task, such as \"Measure a drop's height\"");
    connect(title_, &QLineEdit::textEdited, this, [this](const QString &t) { set("title", t); });
    field("Title", title_);

    summary_ = lines("makerSummary", "One sentence for the card in Learn");
    connect(summary_, &QPlainTextEdit::textChanged, this, [this] { setText("summary", summary_->toPlainText()); });
    field("Summary", summary_);

    category_ = combo("makerCategory");
    category_->setPlaceholderText("Choose");
    for (const auto &c : categories) category_->addItem(c.second, c.first);
    connect(category_, &QComboBox::activated, this, [this](int i) { setCategory(category_->itemData(i).toString()); });
    field("Category", category_);

    group_ = combo("makerGroup");
    group_->setPlaceholderText("Choose");
    connect(group_, &QComboBox::activated, this, [this](int i) { setText("group", group_->itemText(i)); });
    field("Group", group_);

    auto levels = new QWidget;
    auto levelRow = new QHBoxLayout(levels);
    levelRow->setContentsMargins(0, 0, 0, 0);
    levelRow->setSpacing(4);
    for (int n = 1; n <= 3; ++n) {
        auto b = levels_[n - 1] = new QToolButton;
        b->setObjectName("makerLevel_" + QString::number(n));
        b->setText(levelWord(n));
        b->setToolTip(levelMeaning(n));
        b->setCheckable(true);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        Theme::setRole(b, "segment");
        connect(b, &QToolButton::clicked, this, [this, n] {
            set("level", Tutorial::levelNames().value(n - 1));
            refresh();   // a click on the chosen one must not turn it off
        });
        levelRow->addWidget(b);
    }
    levelRow->addStretch();
    field("Level", levels);
    levelNote_ = note({});
    column->addWidget(levelNote_);

    auto time = new QWidget;
    auto timeRow = new QHBoxLayout(time);
    timeRow->setContentsMargins(0, 0, 0, 0);
    timeRow->setSpacing(8);
    minutes_ = new QSpinBox;
    minutes_->setObjectName("makerMinutes");
    minutes_->setRange(0, Tutorial::MaxLessonMinutes);
    minutes_->setSpecialValueText("Not set");
    minutes_->setFocusPolicy(Qt::StrongFocus);
    minutes_->setAccessibleName("Minutes");
    connect(minutes_, &QSpinBox::valueChanged, this, [this](int n) { set("minutes", n ? QJsonValue(n) : QJsonValue(QJsonValue::Undefined)); });
    timeRow->addWidget(minutes_);
    suggest_ = new QPushButton;
    suggest_->setObjectName("makerMinutesSuggest");
    Theme::setRole(suggest_, "command");
    connect(suggest_, &QPushButton::clicked, this, [this] { set("minutes", suggestedMinutes(draft_)); });
    timeRow->addWidget(suggest_);
    timeRow->addStretch();
    field("Minutes", time);

    objective_ = lines("makerObjective", "What the learner can do afterwards");
    connect(objective_, &QPlainTextEdit::textChanged, this, [this] { setText("objective", objective_->toPlainText()); });
    field("You will", objective_);
    skills_ = new PickList("makerSkill", "Add a skill it teaches");
    QList<QPair<QString, QString>> choices;
    for (const auto &id : bundled().skillIds()) choices.append({id, bundled().skillText(id)});
    skills_->setChoices(choices);
    skills_->changed = [this](const QStringList &ids) { set("skills", list(ids)); };
    column->addWidget(skills_);

    before_ = new PickList("makerBefore", "Add a tutorial to do first");
    choices.clear();
    for (const auto &e : bundled().entries()) choices.append({e.id, e.title});
    std::sort(choices.begin(), choices.end(), [](const auto &a, const auto &b) { return a.second.localeAwareCompare(b.second) < 0; });
    before_->setChoices(choices);
    before_->changed = [this](const QStringList &ids) { set("prerequisites", list(ids)); };
    field("Before this", before_);

    auto runs = new QWidget;
    auto runsColumn = new QVBoxLayout(runs);
    runsColumn->setContentsMargins(0, 0, 0, 0);
    runsColumn->setSpacing(4);
    runsPractice_ = new QCheckBox("A practice copy");
    runsPractice_->setObjectName("makerRunsPractice");
    runsOwn_ = new QCheckBox("The learner's open model or design");
    runsOwn_->setObjectName("makerRunsOwn");
    for (auto box : {runsPractice_, runsOwn_}) {
        connect(box, &QCheckBox::clicked, this, [this] { setRunsOn(); });
        runsColumn->addWidget(box);
    }
    field("Runs on", runs);

    auto file = new QWidget;
    auto fileColumn = new QVBoxLayout(file);
    fileColumn->setContentsMargins(0, 0, 0, 0);
    fileColumn->setSpacing(4);
    practice_ = note({});
    practice_->setObjectName("makerPracticeFile");
    fileColumn->addWidget(practice_);
    auto fileRow = new QHBoxLayout;
    fileRow->setSpacing(6);
    auto choose = new QPushButton("Choose file...");
    choose->setObjectName("makerPracticeChoose");
    Theme::setRole(choose, "command", "folder-open");
    connect(choose, &QPushButton::clicked, this, [this] { if (choosePractice) choosePractice(); });
    fileRow->addWidget(choose);
    clearPractice_ = new QPushButton("Use no file");
    clearPractice_->setObjectName("makerPracticeClear");
    Theme::setRole(clearPractice_, "command", "x");
    connect(clearPractice_, &QPushButton::clicked, this, [this] { clearPractice(); });
    fileRow->addWidget(clearPractice_);
    fileRow->addStretch();
    fileColumn->addLayout(fileRow);
    field("Practice file", file);
    column->addWidget(note("The file is copied into the tutorial. A datafile (.fe) opens in Evolve and a design (.evfd) in Design."));
    column->addStretch(1);
    drawLevels();
}

void MakerAbout::set(const QString &path, const QJsonValue &value)
{
    if (!filling_) draft_.setLessonField(path, value);
}

void MakerAbout::setText(const QString &path, const QString &text)
{
    set(path, text.isEmpty() ? QJsonValue(QJsonValue::Undefined) : QJsonValue(text));
}

void MakerAbout::setCategory(const QString &category)
{
    if (filling_ || draft_.lesson().value("category").toString() == category) return;
    // A group belongs to one category, and only a fix guide answers an error.
    auto undo = draft_.undoStack();
    undo->beginMacro("Change category");
    draft_.setLessonField("category", category);
    if (!bundled().allGroups(category).contains(draft_.lesson().value("group").toString()))
        draft_.setLessonField("group", QJsonValue(QJsonValue::Undefined));
    if (category != "fix") draft_.setLessonField("offer_on", QJsonValue(QJsonValue::Undefined));
    undo->endMacro();
}

void MakerAbout::setRunsOn()
{
    QStringList on;
    if (runsPractice_->isChecked()) on << "practice";
    if (runsOwn_->isChecked()) on << "own";
    if (on.isEmpty()) return refresh();   // it must run on something
    set("runs_on", QJsonArray::fromStringList(on));
}

void MakerAbout::clearPractice()
{
    auto practice = draft_.lesson().value("practice").toObject();
    practice.remove("model");
    practice.remove("design");
    set("practice", practice.isEmpty() ? QJsonValue(QJsonValue::Undefined) : QJsonValue(practice));
}

void MakerAbout::drawLevels()
{
    for (int n = 1; n <= 3; ++n) {
        levels_[n - 1]->setIcon(levelIcon(n));
        levels_[n - 1]->setIconSize(LevelIcon);
    }
}

void MakerAbout::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && levels_[2]) drawLevels();
}

void MakerAbout::refresh()
{
    const auto &lesson = draft_.lesson();
    filling_ = true;
    // A field that already says it keeps its cursor.
    const auto line = [](QLineEdit *e, const QString &t) { if (e->text() != t) e->setText(t); };
    const auto text = [](QPlainTextEdit *e, const QString &t) { if (e->toPlainText() != t) e->setPlainText(t); };
    line(title_, lesson.value("title").toString());
    text(summary_, lesson.value("summary").toString());
    text(objective_, lesson.value("objective").toString());

    const QString category = lesson.value("category").toString(), group = lesson.value("group").toString();
    category_->setCurrentIndex(category_->findData(category));
    QStringList groups = bundled().allGroups(category);
    if (!group.isEmpty() && !groups.contains(group)) groups << group;
    QStringList shown;
    for (int i = 0; i < group_->count(); ++i) shown << group_->itemText(i);
    if (shown != groups) {
        group_->clear();
        group_->addItems(groups);
    }
    group_->setCurrentIndex(int(groups.indexOf(group)));
    group_->setEnabled(!groups.isEmpty());

    const int level = levelNumber(lesson.value("level").toString());
    for (int n = 1; n <= 3; ++n) levels_[n - 1]->setChecked(n == level);
    levelNote_->setText(level ? levelMeaning(level) : QString("Choose how much the learner needs to know."));

    minutes_->setValue(lesson.value("minutes").toInt());
    const int suggested = suggestedMinutes(draft_);
    suggest_->setText(QString("Use %1, from the steps").arg(suggested));
    suggest_->setVisible(suggested > 0 && suggested != minutes_->value());

    skills_->setChosen(strings(lesson.value("skills")));
    before_->setChosen(strings(lesson.value("prerequisites")));
    const auto on = lesson.contains("runs_on") ? strings(lesson.value("runs_on")) : QStringList{"practice"};
    runsPractice_->setChecked(on.contains("practice"));
    runsOwn_->setChecked(on.contains("own"));

    QStringList files;
    for (const auto &key : {"model", "design"})
        if (const QString f = lesson.value("practice").toObject().value(key).toString(); !f.isEmpty()) files << f;
    practice_->setText(files.isEmpty() ? QString("No file. The tutorial starts with what is open.") : files.join(", "));
    clearPractice_->setVisible(!files.isEmpty());
    filling_ = false;
}

void MakerAbout::focusField(const QString &field)
{
    const QString name = field.section('[', 0, 0).section('.', 0, 0);
    const QHash<QString, QWidget *> fields{{"title", title_}, {"summary", summary_}, {"objective", objective_}, {"category", category_},
        {"group", group_}, {"level", levels_[0]}, {"minutes", minutes_}, {"skills", skills_->findChild<QComboBox *>()},
        {"prerequisites", before_->findChild<QComboBox *>()}, {"runs_on", runsPractice_},
        {"practice", findChild<QPushButton *>("makerPracticeChoose")}};
    if (auto w = fields.value(name)) w->setFocus();
}

} // namespace Learn

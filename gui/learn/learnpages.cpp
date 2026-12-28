#include "learn/learnpages.h"
#include "help/controlhelp.h"
#include "learn/learncard.h"
#include "learn/levelbadge.h"
#include "learn/progress.h"
#include "responsive.h"
#include "theme.h"

#include <QButtonGroup>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace Learn {

namespace {

QString counted(int n, const QString &one) { return n == 1 ? "1 " + one : QString("%1 %2s").arg(n).arg(one); }

struct Way { QString page, icon, title, text, unit; };
const QList<Way> &ways()
{
    static const QList<Way> list = {
        {"tools", "wrench", "Learn a tool", "Every workspace, grouped by task.", "tutorial"},
        {"problems", "droplet", "Solve a type of problem", "Drops, bridges, tubes, tanks, films and foams.", "tutorial"},
        {"topics", "route", "Study a topic", "Ordered tutorials, from basic to advanced.", "topic"},
        {"fix", "triangle-alert", "Fix something that went wrong", "Short guides that start from the symptom.", "guide"}};
    return list;
}

int countOn(const QString &page)
{
    const auto &index = bundled();
    if (page == "topics")
        return int(std::count_if(index.topics().begin(), index.topics().end(), [](const Topic &t) { return !t.lessons.isEmpty(); }));
    const QString category = page == "tools" ? "tool" : page == "problems" ? "problem" : "fix";
    return int(std::count_if(index.entries().begin(), index.entries().end(), [&](const Entry &e) { return e.category == category; }));
}

QLabel *heading(const QString &text)
{
    auto label = new QLabel(text);
    QFont f = label->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 1.15);
    label->setFont(f);
    label->setContentsMargins(0, 10, 0, 0);
    return label;
}

// A way in, with the number of things behind it at the right.
class WayCard : public Card
{
public:
    explicit WayCard(const Way &way) : Card(way.icon, way.title, way.text)
    {
        setObjectName("learnWay_" + way.page);
        setProperty(Help::HelpObjectProperty, "learnWay");
        const int n = countOn(way.page);
        const QString count = n ? counted(n, way.unit) : "No " + way.unit + "s yet";
        auto label = muted(count);
        label->setObjectName("learnWayCount");
        head_->addWidget(label);
        setAccessibleDescription(way.text + " " + count + ".");
        recolour();
    }
};

} // namespace

HomePage::HomePage(QWidget *parent) : QWidget(parent)
{
    setObjectName("learnHome");
    column_ = new QVBoxLayout(this);
    column_->setContentsMargins(0, 0, 8, 8);
    column_->setSpacing(6);

    continue_ = new QWidget;
    continue_->setObjectName("learnContinueArea");
    auto area = new QVBoxLayout(continue_);
    area->setContentsMargins(0, 0, 0, 0);
    area->setSpacing(6);
    area->addWidget(heading("Continue"));
    auto panel = new Panel;
    auto row = new QHBoxLayout(panel);
    row->setContentsMargins(12, 10, 12, 10);
    row->setSpacing(14);
    auto text = new QVBoxLayout;
    text->setSpacing(5);
    auto first = new QHBoxLayout;
    first->setSpacing(10);
    continueTitle_ = new QLabel;
    continueTitle_->setTextFormat(Qt::PlainText);
    continueTitle_->setWordWrap(true);
    QFont bold = continueTitle_->font();
    bold.setBold(true);
    continueTitle_->setFont(bold);
    first->addWidget(continueTitle_, 1);
    continueLevel_ = new LevelBadge;
    first->addWidget(continueLevel_);
    text->addLayout(first);
    continueBar_ = new QProgressBar;
    continueBar_->setObjectName("learnContinueBar");
    continueBar_->setTextVisible(false);
    continueBar_->setFixedHeight(6);
    text->addWidget(continueBar_);
    continueNote_ = new QLabel;
    continueNote_->setObjectName("learnContinueNote");
    text->addWidget(continueNote_);
    row->addLayout(text, 1);
    auto go = new EnterButton("Continue");
    go->setObjectName("learnContinue");
    Theme::setRole(go, "primary", "play");
    connect(go, &QPushButton::clicked, this, [this] { if (chosen) chosen(continueId_); });
    row->addWidget(go);
    area->addWidget(panel);
    column_->addWidget(continue_);

    for (const auto &topic : bundled().topics()) {
        if (topic.id != "start") continue;
        column_->addWidget(heading(topic.title));
        int minutes = 0;
        for (const auto &id : topic.lessons) minutes += bundled().find(id)->minutes;
        auto note = new QLabel(QString("%1 %2, about %3 min.")
                                   .arg(topic.summary, counted(int(topic.lessons.size()), "tutorial")).arg(minutes));
        note->setWordWrap(true);
        column_->addWidget(note);
        auto grid = new CardGrid;
        for (const auto &id : topic.lessons) addCard(grid, *bundled().find(id));
        column_->addLayout(grid);
    }

    column_->addWidget(heading("What do you want to do?"));
    auto grid = new CardGrid;
    for (const auto &way : ways()) {
        auto card = new WayCard(way);
        connect(card, &QAbstractButton::clicked, this, [this, page = way.page] { if (showPage) showPage(page); });
        grid->addWidget(card);
    }
    column_->addLayout(grid);

    next_ = new QWidget;
    next_->setObjectName("learnNext");
    auto after = new QVBoxLayout(next_);
    after->setContentsMargins(0, 0, 0, 0);
    after->setSpacing(6);
    after->addWidget(heading("Next for you"));
    nextGrid_ = new CardGrid;
    after->addLayout(nextGrid_);
    column_->addWidget(next_);
    column_->addStretch();
    refresh();
}

void HomePage::addCard(CardGrid *grid, const Entry &entry)
{
    auto card = new LessonCard(entry);
    connect(card, &QAbstractButton::clicked, this, [this, id = entry.id] { if (chosen) chosen(id); });
    grid->addWidget(card);
}

void HomePage::refresh()
{
    const auto &index = bundled();
    const Entry *open = latestUnfinished(index, progress());
    continueId_ = open ? open->id : QString();
    if (open) {
        const int step = resumeStep(*open, progress());
        continueTitle_->setText(open->title);
        continueLevel_->setLevel(open->level);
        continueLevel_->setVisible(continueLevel_->level() > 0);
        continueBar_->setRange(0, open->steps);
        continueBar_->setValue(step);
        QString note = QString("Step %1 of %2").arg(step + 1).arg(open->steps);
        if (open->minutes > 0)
            note += QString::fromUtf8(" · about %1 min left").arg((open->minutes * (open->steps - step) + open->steps - 1) / open->steps);
        continueNote_->setText(note);
        continueBar_->setAccessibleName(open->title + ", " + note);
        findChild<QPushButton *>("learnContinue")->setAccessibleName("Continue " + open->title);
    }
    continue_->setVisible(open);

    // Nothing to follow yet for a new user: Start here says where to begin.
    const auto finished = progress().finishedIds();
    const Entry *last = latestFinished(index, progress());
    const Entry *next = open || !finished.isEmpty() ? index.after(last ? last->id : QString(), finished) : nullptr;
    // What Continue already offers is not next; what follows it is.
    if (next && next == open) next = index.after(next->id, finished);
    const QString id = next ? next->id : QString();
    if (id != nextId_) {
        while (auto item = nextGrid_->takeAt(0)) {
            item->widget()->hide();
            item->widget()->deleteLater();   // its own click may have led here
            delete item;
        }
        if (next) addCard(nextGrid_, *next);
        nextId_ = id;
    }
    next_->setVisible(next);
    for (auto child : findChildren<QAbstractButton *>())
        if (auto card = dynamic_cast<LessonCard *>(child)) card->refresh();
}

CatalogPage::CatalogPage(const QString &category, QWidget *parent) : QWidget(parent)
{
    const bool tools = category == "tool";
    setObjectName(tools ? "learnTools" : "learnProblems");
    auto column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(6);
    filters_ = new FlowLayout(nullptr, 18);
    if (tools) workspace_ = addFilter("learnFilterWorkspace", "Workspace", {"", "Evolve", "Design", "Editor"},
                                      {"All", "Evolve", "Design", "Editor"});
    level_ = addFilter("learnFilterLevel", "Level", {"0", "1", "2", "3"}, {"Any level", levelWord(1), levelWord(2), levelWord(3)});
    for (auto b : level_->buttons())
        if (const int n = b->property("value").toInt()) b->setToolTip(levelMeaning(n));
    column->addLayout(filters_);
    if (tools) {
        auto row = new QHBoxLayout;
        row->setSpacing(6);
        auto line = new QLabel("Every button and field also has a quick guide.");
        line->setProperty("mutedNote", true);
        row->addWidget(line);
        auto find = new EnterButton("Find a control");
        find->setObjectName("learnFindControl");
        Theme::setRole(find, "help", "search");
        connect(find, &QPushButton::clicked, this, [this] { if (findControl) findControl(); });
        row->addWidget(find);
        row->addStretch();
        column->addLayout(row);
    }

    auto list = new QWidget;
    auto body = new QVBoxLayout(list);
    body->setContentsMargins(0, 0, 8, 8);
    body->setSpacing(6);
    const auto &index = bundled();
    QStringList groups = index.groups(category);
    for (const auto &e : index.entries())
        if (e.category == category && e.group.isEmpty() && !groups.contains(QString())) groups << QString();
    for (const auto &group : groups) {
        Section section{new QWidget, new QLabel, {}};
        section.box->setObjectName("learnSection");
        section.box->setProperty("group", group);
        auto part = new QVBoxLayout(section.box);
        part->setContentsMargins(0, 0, 0, 0);
        part->setSpacing(6);
        auto head = new QHBoxLayout;
        head->setSpacing(8);
        head->addWidget(heading(group.isEmpty() ? QString("Other") : group));
        section.count->setObjectName("learnSectionCount");
        section.count->setProperty("mutedNote", true);
        section.count->setContentsMargins(0, 10, 0, 0);
        head->addWidget(section.count);
        head->addStretch();
        part->addLayout(head);
        auto grid = new CardGrid(tools ? CardGrid::MinCard : CardGrid::WideCard);
        for (const auto &e : index.entries()) {
            if (e.category != category || e.group != group) continue;
            auto card = new LessonCard(e, nullptr, tools ? Card::IconSize : Card::DrawingSize);
            connect(card, &QAbstractButton::clicked, this, [this, id = e.id] { if (chosen) chosen(id); });
            grid->addWidget(card);
            section.cards << qMakePair(&e, card);
        }
        part->addLayout(grid);
        body->addWidget(section.box);
        sections_ << section;
    }
    none_ = new QWidget;
    none_->setObjectName("learnFilterNone");
    auto empty = new QHBoxLayout(none_);
    empty->setContentsMargins(0, 14, 0, 0);
    empty->setSpacing(10);
    empty->addWidget(new QLabel("Nothing matches these filters."));
    auto clear = new EnterButton("Clear");
    clear->setObjectName("learnFilterClear");
    clear->setAccessibleName("Clear the filters");
    Theme::setRole(clear, "command", "x");
    connect(clear, &QPushButton::clicked, this, [this] { clearFilters(); });
    empty->addWidget(clear);
    empty->addStretch();
    body->addWidget(none_);
    body->addStretch();
    auto scroll = new QScrollArea;
    scroll->setObjectName(objectName() + "Scroll");
    Responsive::makeVerticalScroll(scroll);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setWidget(list);
    column->addWidget(scroll, 1);
    recolour();
    applyFilters();
}

QButtonGroup *CatalogPage::addFilter(const QString &name, const QString &label, const QStringList &values, const QStringList &texts)
{
    auto box = new QWidget;
    box->setObjectName(name);
    box->setAccessibleName(label);
    auto row = new QHBoxLayout(box);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(2);
    auto group = new QButtonGroup(box);   // exclusive: the arrow keys move the choice
    for (int i = 0; i < values.size(); ++i) {
        auto button = new QToolButton;
        button->setObjectName(name + "_" + values[i]);
        button->setProperty(Help::HelpObjectProperty, name);
        button->setProperty("value", values[i]);
        button->setText(texts[i]);
        button->setAccessibleName(label + ": " + texts[i]);
        button->setCheckable(true);
        button->setChecked(i == 0);
        button->setFocusPolicy(Qt::StrongFocus);
        Theme::setRole(button, "segment");
        group->addButton(button);
        row->addWidget(button);
    }
    connect(group, &QButtonGroup::buttonToggled, this, [this](QAbstractButton *, bool on) { if (on) applyFilters(); });
    filters_->addWidget(box);
    return group;
}

void CatalogPage::applyFilters()
{
    if (!none_) return;
    const QString workspace = workspace_ ? workspace_->checkedButton()->property("value").toString() : QString();
    const int level = level_->checkedButton()->property("value").toInt();
    int total = 0;
    for (const auto &section : std::as_const(sections_)) {
        int shown = 0;
        for (const auto &[entry, card] : section.cards) {
            const bool match = (workspace.isEmpty() || entry->workspace == workspace) && (!level || levelNumber(entry->level) == level);
            card->setVisible(match);
            shown += match;
        }
        section.count->setText(QString::number(shown));
        section.count->setAccessibleName(counted(shown, "tutorial"));
        section.box->setVisible(shown);
        total += shown;
    }
    none_->setVisible(!total);
}

void CatalogPage::clearFilters()
{
    // Clear hides itself, so the focus goes to the first filter.
    (workspace_ ? workspace_ : level_)->buttons().first()->setFocus();
    for (auto group : {workspace_, level_})
        if (group) group->buttons().first()->setChecked(true);
}

void CatalogPage::recolour()
{
    for (auto b : level_->buttons())
        if (const int n = b->property("value").toInt()) {
            b->setIcon(levelIcon(n));
            b->setIconSize(LevelIcon);
            static_cast<QToolButton *>(b)->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        }
}

void CatalogPage::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && none_) recolour();
}

void CatalogPage::refresh()
{
    for (const auto &section : std::as_const(sections_))
        for (const auto &[entry, card] : section.cards) card->refresh();
}

} // namespace Learn

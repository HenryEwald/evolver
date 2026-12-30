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
#include <QLocale>
#include <QProgressBar>
#include <QScrollArea>
#include <QTimer>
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

} // namespace

int countOn(const QString &page)
{
    const auto &index = bundled();
    if (page == "topics")
        return int(std::count_if(index.topics().begin(), index.topics().end(), [](const Topic &t) { return !t.lessons.isEmpty(); }));
    const QString category = page == "tools" ? "tool" : page == "problems" ? "problem" : "fix";
    return int(std::count_if(index.entries().begin(), index.entries().end(), [&](const Entry &e) { return e.category == category; }));
}

namespace {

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

// The category's groups in page order, with an empty one for entries without a group.
QStringList sectionsOf(const Index &index, const QString &category)
{
    QStringList groups = index.groups(category);
    for (const auto &e : index.entries())
        if (e.category == category && e.group.isEmpty() && !groups.contains(QString())) groups << QString();
    return groups;
}

QVBoxLayout *pageColumn(QWidget *page, const QString &name)
{
    page->setObjectName(name);
    auto column = new QVBoxLayout(page);
    column->setContentsMargins(0, 0, 8, 8);
    column->setSpacing(6);
    return column;
}

QLabel *mutedNote(const QString &text)
{
    auto label = new QLabel(text);
    label->setProperty("mutedNote", true);
    label->setWordWrap(true);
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
    continueNote_->setProperty("mutedNote", true);
    text->addWidget(continueNote_);
    row->addLayout(text, 1);
    auto go = new EnterButton("Continue");
    go->setObjectName("learnContinue");
    Theme::setRole(go, "primary", "play");
    connect(go, &QPushButton::clicked, this, [this] { if (resume) resume(QString(continueId_)); });
    row->addWidget(go);
    area->addWidget(panel);
    column_->addWidget(continue_);

    for (const auto &topic : bundled().topics()) {
        if (topic.id != "start") continue;
        column_->addWidget(heading(topic.title));
        int minutes = 0;
        for (const auto &id : topic.lessons) minutes += bundled().find(id)->minutes;
        auto note = mutedNote(QString("%1 %2, about %3 min.")
                                  .arg(topic.summary, counted(int(topic.lessons.size()), "tutorial")).arg(minutes));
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
    for (const auto &group : sectionsOf(index, category)) {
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

TopicsPage::TopicsPage(const Index &index, QWidget *parent) : QWidget(parent)
{
    auto column = pageColumn(this, "learnTopics");
    for (const auto &topic : index.topics()) {
        if (topic.lessons.isEmpty()) continue;
        Path path{&topic, new QLabel, 0, {}};
        auto box = new QWidget;
        box->setObjectName("learnTopic_" + topic.id);
        auto part = new QVBoxLayout(box);
        part->setContentsMargins(0, 0, 0, 0);
        part->setSpacing(4);
        auto head = new QHBoxLayout;
        head->setSpacing(10);
        head->addWidget(heading(topic.title));
        path.done->setObjectName("learnTopicDone");
        path.done->setProperty("mutedNote", true);
        path.done->setContentsMargins(0, 10, 0, 0);
        head->addWidget(path.done);
        head->addStretch();
        part->addLayout(head);
        part->addWidget(mutedNote(topic.summary));
        auto row = new QHBoxLayout;
        row->setSpacing(0);
        for (const auto &id : topic.lessons) {
            const Entry &entry = *index.find(id);
            path.minutes += entry.minutes;
            auto step = new PathStep(entry, int(path.steps.size()) + 1, int(topic.lessons.size()));
            connect(step, &QAbstractButton::clicked, this, [this, id] { if (chosen) chosen(id); });
            row->addWidget(step, 1);
            path.steps << step;
        }
        row->addStretch();
        part->addLayout(row);
        column->addWidget(box);
        paths_ << path;
    }
    column->addStretch(1);   // more than 0: the steps have stretches of their own
    refresh();
}

void TopicsPage::refresh()
{
    const auto finished = progress().finishedIds();
    for (const auto &path : std::as_const(paths_)) {
        int done = 0;
        bool next = true, joined = false;   // the first unfinished one is next
        for (auto step : path.steps) {
            const bool ticked = finished.contains(step->lessonId());
            step->refresh(ticked ? PathStep::Mark::Finished : next ? PathStep::Mark::Next : PathStep::Mark::Open, joined);
            next &= ticked;
            joined = ticked;
            done += ticked;
        }
        path.done->setText(QString::fromUtf8("%1 of %2 done · about %3 min").arg(done).arg(path.steps.size()).arg(path.minutes));
    }
}

FixPage::FixPage(const Index &index, QWidget *parent) : QWidget(parent)
{
    auto column = pageColumn(this, "learnFix");
    const auto groups = sectionsOf(index, "fix");
    auto intro = new QLabel(groups.isEmpty() ? "There are no guides yet."
                                             : "Start a guide on a practice copy, or on the model you have open, which is saved as a checkpoint first. A Design guide can undo its changes to your design.");
    intro->setObjectName("learnFixIntro");
    intro->setWordWrap(true);
    column->addWidget(intro);
    for (const auto &group : groups) {
        auto title = heading(group.isEmpty() ? QString("Other") : group);
        title->setObjectName("learnFixGroup");
        column->addWidget(title);
        for (const auto &e : index.entries()) {
            if (e.category != "fix" || e.group != group) continue;
            auto row = new LessonRow(e, e.minutes > 0 ? QStringList{QString("%1 min").arg(e.minutes)} : QStringList());
            connect(row, &QAbstractButton::clicked, this, [this, id = e.id] { if (chosen) chosen(id); });
            column->addWidget(row);
            rows_ << row;
        }
    }
    column->addStretch();
}

void FixPage::refresh()
{
    for (auto row : std::as_const(rows_)) row->refresh();
}

MinePage::MinePage(QWidget *parent) : QWidget(parent)
{
    auto column = pageColumn(this, "learnMine");
    none_ = new QLabel("You have no tutorials of your own yet.");
    none_->setObjectName("learnMineNone");
    none_->setContentsMargins(0, 14, 0, 0);
    column->addWidget(none_);
    auto row = new QHBoxLayout;
    row->setContentsMargins(0, 8, 0, 0);
    row->setSpacing(8);
    make_ = new EnterButton("Make one");
    make_->setObjectName("learnMineMake");
    Theme::setRole(make_, "primary", "plus");
    connect(make_, &QPushButton::clicked, this, [this] { if (make) make(); });
    row->addWidget(make_);
    import_ = new EnterButton("Import...");
    import_->setObjectName("learnMineImport");
    Theme::setRole(import_, "command", "download");
    connect(import_, &QPushButton::clicked, this, [this] { if (importFile) importFile(); });
    row->addWidget(import_);
    ask_ = new EnterButton("Ask the agent");
    ask_->setObjectName("learnMineAsk");
    Theme::setRole(ask_, "command", "bot");
    connect(ask_, &QPushButton::clicked, this, [this] { if (askAgent) askAgent(); });
    row->addWidget(ask_);
    row->addStretch();
    column->addLayout(row);
    list_ = new QWidget;
    auto rows = new QVBoxLayout(list_);
    rows->setContentsMargins(0, 8, 0, 0);
    rows->setSpacing(6);
    column->addWidget(list_);
    column->addStretch();
    poll_ = new QTimer(this);   // an agent attaches and leaves without a signal
    poll_->setInterval(500);
    connect(poll_, &QTimer::timeout, this, [this] { showAgent(); });
    list_->hide();
    make_->hide();
    import_->hide();
    ask_->hide();
}

void MinePage::refresh()
{
    entries_ = libraryEntries(folder ? folder() : QString(), bundled());
    unfinished_ = unfinished ? unfinished() : QList<Library::Unfinished>();
    kept_ = kept ? kept() : QList<Autosave::Left>();
    // Rows are kept while they say the same, so a progress change leaves the focus alone.
    QStringList shown;
    for (const auto &e : std::as_const(entries_))
        shown << e.id << e.path << e.title << e.summary << e.level << facts(e) << e.contentVersion << e.stepIds << QString();
    for (const auto &u : std::as_const(unfinished_)) shown << u.entry.path << u.entry.title << u.reason << QString();
    for (const auto &k : std::as_const(kept_)) shown << k.file << k.savedAt.toString(Qt::ISODateWithMs) << QString();
    if (shown != shown_) {
        shown_ = shown;
        build();
    }
    for (auto row : std::as_const(rows_)) row->refresh();
    const bool empty = entries_.isEmpty() && unfinished_.isEmpty() && kept_.isEmpty();
    none_->setVisible(empty);
    list_->setVisible(!empty);
    make_->setVisible(bool(make));
    import_->setVisible(bool(importFile));
    showAgent();
}

void MinePage::build()
{
    rows_.clear();
    while (auto item = list_->layout()->takeAt(0)) {
        item->widget()->hide();
        item->widget()->deleteLater();   // its own click may have led here
        delete item;
    }
    // A line of text with buttons, for what cannot be started.
    const auto note = [this](const QString &name, const QString &title, const QString &text) {
        auto line = new Panel;
        line->setObjectName(name);
        auto side = new QHBoxLayout(line);
        side->setContentsMargins(12, 8, 8, 8);
        side->setSpacing(6);
        auto words = new QVBoxLayout;
        words->setSpacing(2);
        auto head = new QLabel(title), below = new QLabel(text);
        below->setProperty("mutedNote", true);
        for (auto label : {head, below}) {
            label->setTextFormat(Qt::PlainText);
            label->setWordWrap(true);
            words->addWidget(label);
        }
        side->addLayout(words, 1);
        list_->layout()->addWidget(line);
        return side;
    };
    const auto button = [this](QHBoxLayout *side, const QString &name, const QString &text, const QString &role, const QString &icon,
                               const QString &title, std::function<void()> run) {
        auto b = new EnterButton(text);
        b->setObjectName(name);
        b->setAccessibleName(text + " " + title);
        Theme::setRole(b, role, icon);
        connect(b, &QPushButton::clicked, this, run);
        side->addWidget(b);
    };
    const auto named = [](const QString &title) { return title.trimmed().isEmpty() ? QString("Untitled") : title; };
    for (const auto &k : std::as_const(kept_)) {
        const QString title = named(k.title);
        auto side = note("learnMineKept", "Unsaved draft: " + title,
                         "Kept from " + QLocale().toString(k.savedAt.toLocalTime(), QLocale::ShortFormat) + ", when the program stopped.");
        button(side, "learnMineRecover", "Open", "primary", "pencil", title, [this, file = k.file] { if (recover) recover(QString(file)); });
        button(side, "learnMineDiscard", "Discard", "caution", "trash-2", title, [this, file = k.file] { if (discardKept) discardKept(QString(file)); });
    }
    for (int i = 0; i < unfinished_.size(); ++i) {
        const QString title = named(unfinished_[i].entry.title);
        auto side = note("learnMineUnfinished", title, "Not finished: " + unfinished_[i].reason);
        if (edit) button(side, "learnMineEdit", "Edit", "command", "pencil", title, [this, i] { edit(Entry(unfinished_[i].entry)); });
        if (remove) button(side, "learnMineDelete", "Delete", "caution", "trash-2", title, [this, i] { remove(Entry(unfinished_[i].entry)); });
    }
    for (int i = 0; i < entries_.size(); ++i) {
        const Entry &e = entries_[i];
        auto line = new QWidget;
        auto side = new QHBoxLayout(line);
        side->setContentsMargins(0, 0, 0, 0);
        side->setSpacing(6);
        auto row = new LessonRow(e, facts(e) + QStringList{counted(e.steps, "step")});
        connect(row, &QAbstractButton::clicked, this, [this, i] { if (chosen) chosen(entries_[i]); });
        side->addWidget(row, 1);
        rows_ << row;
        struct Action { QString name, text, role, icon; const std::function<void(const Entry &)> &run; };
        for (const auto &a : {Action{"learnMineEdit", "Edit", "command", "pencil", edit}, Action{"learnMineShare", "Share", "command", "upload", share},
                              Action{"learnMineDelete", "Delete", "caution", "trash-2", remove}}) {
            if (!a.run) continue;
            auto button = new EnterButton(a.text);
            button->setObjectName(a.name);
            button->setAccessibleName(a.text + " " + e.title);
            Theme::setRole(button, a.role, a.icon);
            connect(button, &QPushButton::clicked, this, [this, run = a.run, i] { run(Entry(entries_[i])); });
            side->addWidget(button);
        }
        list_->layout()->addWidget(line);
    }
}

void MinePage::showAgent() { ask_->setVisible(!none_->isHidden() && askAgent && agentAttached && agentAttached()); }

void MinePage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    showAgent();
    poll_->start();
}

void MinePage::hideEvent(QHideEvent *event)
{
    poll_->stop();
    QWidget::hideEvent(event);
}

} // namespace Learn

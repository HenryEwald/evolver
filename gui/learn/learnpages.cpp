#include "learn/learnpages.h"
#include "help/controlhelp.h"
#include "learn/learncard.h"
#include "learn/levelbadge.h"
#include "learn/progress.h"
#include "theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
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

QLabel *HomePage::heading(const QString &text)
{
    auto label = new QLabel(text);
    QFont f = label->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 1.15);
    label->setFont(f);
    label->setContentsMargins(0, 10, 0, 0);
    return label;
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

} // namespace Learn

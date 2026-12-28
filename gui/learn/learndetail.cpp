#include "learn/learndetail.h"
#include "help/controlhelp.h"
#include "learn/learncard.h"
#include "learn/levelbadge.h"
#include "learn/progress.h"
#include "responsive.h"
#include "theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QRadioButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace Learn {

// A tutorial to do first: its title, and how far the user is with it.
class BeforeRow : public Card
{
public:
    explicit BeforeRow(const Entry &entry) : Card(static_cast<QWidget *>(nullptr)), entry_(entry)
    {
        setObjectName("learnBefore_" + entry.id);
        setProperty(Help::HelpObjectProperty, "learnBefore");
        setAccessibleName(entry.title);
        setToolTip(entry.summary);
        auto row = new QHBoxLayout(this);
        row->setContentsMargins(10, 6, 10, 6);
        row->setSpacing(10);
        auto title = new QLabel(entry.title);
        title->setTextFormat(Qt::PlainText);
        title->setWordWrap(true);
        row->addWidget(title, 1);
        state_ = muted({});
        state_->setObjectName("learnBeforeState");
        row->addWidget(state_);
        recolour();
        refresh();
    }
    void refresh()
    {
        const QString text = progressText(entry_);
        state_->setText(text.isEmpty() ? QString("Not started") : text);
        setAccessibleDescription(state_->text());
    }

private:
    Entry entry_;
    QLabel *state_ = nullptr;
};

namespace {

QLabel *wrapped(const QString &text, const QString &name = {})
{
    auto label = new QLabel(text);
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

QLabel *heading(const QString &text)
{
    auto label = wrapped(text);
    label->setStyleSheet("font-weight: bold;");
    label->setContentsMargins(0, 8, 0, 0);
    return label;
}

QLabel *list(const QStringList &items, const QString &tag, const QString &name)
{
    QString html = "<" + tag + " style=\"margin:0; -qt-list-indent:0;\">";
    for (const auto &item : items) html += "<li style=\"margin:0 0 3px 22px;\">" + item.toHtmlEscaped() + "</li>";
    auto label = wrapped(html + "</" + tag + ">", name);
    label->setTextFormat(Qt::RichText);
    return label;
}

// topics.json says "You can find ..."; under "You will" it reads "Find ...".
QString outcome(QString skill)
{
    const QString start = "You can ";
    if (skill.startsWith(start)) skill.remove(0, start.size());
    if (!skill.isEmpty()) skill[0] = skill[0].toUpper();
    return skill;
}

} // namespace

DetailPane::DetailPane(QWidget *parent) : QWidget(parent)
{
    setObjectName("learnDetail");
    auto column = new QVBoxLayout(this);
    column->setContentsMargins(12, 8, 12, 12);
    column->setSpacing(8);
    back_ = new EnterButton("Close");
    back_->setObjectName("learnDetailBack");
    Theme::setRole(back_, "command", "arrow-left");
    connect(back_, &QPushButton::clicked, this, [this] { if (back) back(); });
    column->addWidget(back_, 0, Qt::AlignLeft);
    scroll_ = new QScrollArea;
    scroll_->setObjectName("learnDetailScroll");
    Responsive::makeVerticalScroll(scroll_);
    scroll_->setAccessibleName("About this tutorial");   // it keeps the focus, for the arrow keys
    column->addWidget(scroll_, 1);
    auto foot = new QHBoxLayout;
    foot->setSpacing(8);
    resume_ = new EnterButton("Resume");
    resume_->setObjectName("learnResume");
    connect(resume_, &QPushButton::clicked, this, [this] { if (start) start(Entry(entry_), true); });
    foot->addWidget(resume_);
    start_ = new EnterButton("Start");
    start_->setObjectName("learnStart");
    connect(start_, &QPushButton::clicked, this, [this] { if (start) start(Entry(entry_), false); });
    foot->addWidget(start_);
    foot->addStretch();
    column->addLayout(foot);
}

void DetailPane::setBack(const QString &text) { back_->setText(text); }

QWidget *DetailPane::mainButton() const { return resume_->isHidden() ? start_ : resume_; }

void DetailPane::setEntry(const Entry &entry)
{
    entry_ = entry;
    before_.clear();
    auto contents = new QWidget;
    contents->setObjectName("learnDetailContents");
    auto column = new QVBoxLayout(contents);
    column->setContentsMargins(0, 0, 8, 8);
    column->setSpacing(6);

    auto title = wrapped(entry.title, "learnDetailTitle");
    QFont f = title->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 1.3);
    title->setFont(f);
    column->addWidget(title);
    auto line = new QHBoxLayout;
    line->setSpacing(10);
    if (levelNumber(entry.level)) line->addWidget(new LevelBadge(entry.level));
    auto about = new QLabel(facts(entry).join(QString::fromUtf8(" · ")));
    about->setObjectName("learnDetailFacts");
    about->setProperty("mutedNote", true);
    line->addWidget(about);
    line->addStretch();
    state_ = new QLabel;
    state_->setObjectName("learnDetailState");
    line->addWidget(state_);
    column->addLayout(line);
    if (!entry.summary.isEmpty()) column->addWidget(wrapped(entry.summary, "learnDetailSummary"));

    QStringList outcomes;
    for (const auto &skill : entry.skills)
        if (const QString text = outcome(bundled().skillText(skill)); !text.isEmpty()) outcomes << text;
    if (!outcomes.isEmpty()) {
        column->addWidget(heading("You will"));
        column->addWidget(list(outcomes, "ul", "learnDetailSkills"));
    }

    for (const auto &id : entry.prerequisites) {
        const Entry *e = bundled().find(id);
        if (!e) continue;
        if (before_.isEmpty()) column->addWidget(heading("Before this"));
        auto row = new BeforeRow(*e);
        connect(row, &QAbstractButton::clicked, this, [this, id] { if (chosen) chosen(QString(id)); });
        column->addWidget(row);
        before_ << row;
    }

    if (entry.runsOn.size() > 1) {
        column->addWidget(heading("Work on"));
        auto box = new QWidget;
        box->setObjectName("learnRunsOn");
        box->setAccessibleName("Work on");
        auto choices = new QVBoxLayout(box);
        choices->setContentsMargins(0, 0, 0, 0);
        choices->setSpacing(4);
        auto practice = new QRadioButton("A practice copy");
        practice->setObjectName("learnRunsOnPractice");
        practice->setChecked(true);
        choices->addWidget(practice);
        auto own = new QRadioButton("My open model");
        own->setObjectName("learnRunsOnOwn");
        own->setEnabled(false);   // Task 21 makes it work
        choices->addWidget(own);
        auto note = wrapped("Your files stay as they are. Working on your open model is not available yet.");
        note->setProperty("mutedNote", true);
        choices->addWidget(note);
        column->addWidget(box);
    }

    if (!entry.stepTitles.isEmpty()) {
        column->addWidget(heading("Steps"));
        column->addWidget(list(entry.stepTitles, "ol", "learnDetailSteps"));
    }
    column->addStretch(1);

    // The old contents may hold the row whose click led here.
    if (auto old = scroll_->takeWidget()) {
        old->hide();
        old->deleteLater();
    }
    scroll_->setWidget(contents);
    contents->setAutoFillBackground(false);   // setWidget turns it on; the panel shows through
    scroll_->viewport()->setAutoFillBackground(false);
    contents->show();
    refresh();
}

void DetailPane::refresh()
{
    if (!state_) return;
    const int step = resumeStep(entry_, progress());
    state_->setText(progressText(entry_));
    for (const auto &row : std::as_const(before_)) if (row) row->refresh();
    resume_->setVisible(step >= 0);
    resume_->setText(QString("Resume at step %1").arg(step + 1));
    start_->setText(step >= 0 ? "Start over" : state_->text().isEmpty() ? "Start" : "Start again");
    // One main button at a time.
    Theme::setRole(resume_, "primary", "play");
    if (step >= 0) Theme::setRole(start_, "command", "rotate-ccw");
    else Theme::setRole(start_, "primary", "play");
}

void DetailPane::paintEvent(QPaintEvent *)
{
    const auto &t = Theme::tokens(Theme::current());
    QPainter g(this);
    g.setRenderHint(QPainter::Antialiasing);
    g.setPen(t.border);
    g.setBrush(t.panel);
    g.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
}

} // namespace Learn

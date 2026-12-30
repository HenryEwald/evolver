#include "learn/learndetail.h"
#include "learn/taborder.h"
#include "help/controlhelp.h"
#include "help/helpcard.h"
#include "learn/learncard.h"
#include "learn/levelbadge.h"
#include "learn/progress.h"
#include "responsive.h"
#include "theme.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QVBoxLayout>

namespace Learn {

// A tutorial to do first, or one that teaches a control: its title, and how far
// the user is with it.
class BeforeRow : public Card
{
public:
    explicit BeforeRow(const Entry &entry, const QString &kind = "learnBefore")
        : Card(static_cast<QWidget *>(nullptr)), entry_(entry)
    {
        setObjectName(kind + "_" + entry.id);
        setProperty(Help::HelpObjectProperty, kind);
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

QLabel *title(const QString &text, const QString &name)
{
    auto label = wrapped(text, name);
    QFont f = label->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 1.3);
    label->setFont(f);
    return label;
}

QLabel *richList(const QStringList &items, const QString &tag, const QString &name)
{
    QString html = "<" + tag + " style=\"margin:0; -qt-list-indent:0;\">";
    for (const auto &item : items) html += "<li style=\"margin:0 0 3px 22px;\">" + item + "</li>";
    auto label = wrapped(html + "</" + tag + ">", name);
    label->setTextFormat(Qt::RichText);
    return label;
}

QLabel *list(QStringList items, const QString &tag, const QString &name)
{
    for (auto &item : items) item = item.toHtmlEscaped();
    return richList(items, tag, name);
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

SidePane::SidePane(const QString &name, const QString &backName, const QString &label, QWidget *parent) : QWidget(parent)
{
    setObjectName(name);
    auto column = new QVBoxLayout(this);
    column->setContentsMargins(12, 8, 12, 12);
    column->setSpacing(8);
    back_ = new EnterButton("Close");
    back_->setObjectName(backName);
    back_->setProperty(Help::HelpObjectProperty, "learnDetailBack");
    Theme::setRole(back_, "command", "arrow-left");
    connect(back_, &QPushButton::clicked, this, [this] { if (back) back(); });
    column->addWidget(back_, 0, Qt::AlignLeft);
    scroll_ = new QScrollArea;
    scroll_->setObjectName(name + "Scroll");
    Responsive::makeVerticalScroll(scroll_);
    scroll_->setAccessibleName(label);   // it keeps the focus, for the arrow keys
    Theme::frameFocus(scroll_);
    column->addWidget(scroll_, 1);
    foot_ = new QHBoxLayout;
    foot_->setSpacing(8);
    column->addLayout(foot_);
}

void SidePane::setBack(const QString &text) { back_->setText(text); }

void SidePane::setContents(QWidget *contents)
{
    // The old contents may hold the row whose click led here.
    if (auto old = scroll_->takeWidget()) {
        old->hide();
        old->deleteLater();
    }
    scroll_->setWidget(contents);
    contents->setAutoFillBackground(false);   // setWidget turns it on; the panel shows through
    scroll_->viewport()->setAutoFillBackground(false);
    contents->show();
    orderTabs(contents->layout(), scroll_);
}

DetailPane::DetailPane(QWidget *parent) : SidePane("learnDetail", "learnDetailBack", "About this tutorial", parent)
{
    resume_ = new EnterButton("Resume");
    resume_->setObjectName("learnResume");
    connect(resume_, &QPushButton::clicked, this, [this] { if (start) start(Entry(entry_), true, runsOn()); });
    foot_->addWidget(resume_);
    start_ = new EnterButton("Start");
    start_->setObjectName("learnStart");
    connect(start_, &QPushButton::clicked, this, [this] { if (start) start(Entry(entry_), false, runsOn()); });
    foot_->addWidget(start_);
    foot_->addStretch();
}

QString DetailPane::runsOn() const { return !own_ ? QString() : own_->isChecked() ? "own" : "practice"; }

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

    if (entry.category == "problem" && entry.icon.startsWith("ev-")) {
        auto picture = new Picture(entry.icon);
        picture->setObjectName("learnDetailPicture");
        column->addWidget(picture);
    }
    column->addWidget(title(entry.title, "learnDetailTitle"));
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
    if (outcomes.isEmpty() && entry.origin != Origin::Bundled && !entry.objective.isEmpty()) outcomes << entry.objective;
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
        practice_ = new QRadioButton("A practice copy");
        practice_->setObjectName("learnRunsOnPractice");
        choices->addWidget(practice_);
        own_ = new QRadioButton(entry.onDesign ? "My open design" : "My open model");
        own_->setObjectName("learnRunsOnOwn");
        choices->addWidget(own_);
        // An unfinished run goes on where it was, unless the user chooses otherwise.
        const bool there = resumeStep(entry_, progress()) >= 0 && progress().record(entry_.id).value("runs_on").toString() == "own";
        (there ? own_ : practice_)->setChecked(true);
        auto note = wrapped(entry.onDesign
                                ? "On your open design you can undo the tutorial's changes at the end, all at once. "
                                  "A practice copy does not change your files, but it takes the place of the design in the window."
                                : "On your open model the tutorial saves a checkpoint first, and you can put your model back from it. "
                                  "A practice copy does not change your files, but it takes the place of the model in the window.");
        note->setProperty("mutedNote", true);
        choices->addWidget(note);
        column->addWidget(box);
    }

    if (!entry.stepTitles.isEmpty()) {
        column->addWidget(heading("Steps"));
        column->addWidget(list(entry.stepTitles, "ol", "learnDetailSteps"));
    }
    if (copy && entry.origin == Origin::Bundled) {
        auto button = new EnterButton("Copy to my tutorials");
        button->setObjectName("learnCopy");
        button->setToolTip("Make your own version and open it in the tutorial maker");
        Theme::setRole(button, "command", "copy");
        connect(button, &QPushButton::clicked, this, [this] { if (copy) copy(Entry(entry_)); });
        column->addSpacing(8);
        column->addWidget(button, 0, Qt::AlignLeft);
    }
    column->addStretch(1);

    setContents(contents);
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

void SidePane::paintEvent(QPaintEvent *)
{
    const auto &t = Theme::tokens(Theme::current());
    QPainter g(this);
    g.setRenderHint(QPainter::Antialiasing);
    g.setPen(t.border);
    g.setBrush(t.panel);
    g.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
}

namespace {
// Places to break a long command without spaces. They would spoil a copy, so
// `changed` tells the caller to make the text not selectable.
QString breakable(const QString &command, bool *changed)
{
    static const QRegularExpression longWord("\\S{28,}"), stop("([,;(=])");
    auto words = longWord.globalMatch(command);
    QString out;
    int from = 0;
    while (words.hasNext()) {
        const auto m = words.next();
        out += command.mid(from, m.capturedStart() - from) + m.captured().replace(stop, QString("\\1") + QChar(0x200B));
        from = m.capturedEnd();
    }
    out += command.mid(from);
    *changed = out != command;
    return out;
}
} // namespace

GuidePane::GuidePane(QWidget *parent) : SidePane("learnGuide", "learnGuideBack", "Quick guide", parent)
{
    show_ = new EnterButton("Show me where");
    show_->setObjectName("learnGuideShow");
    Theme::setRole(show_, "primary", "target");
    connect(show_, &QPushButton::clicked, this, [this] { if (showWhere) showWhere(QString(guide_.id)); });
    foot_->addWidget(show_);
    manual_ = new EnterButton("Open manual");
    manual_->setObjectName("learnGuideManual");
    Theme::setRole(manual_, "help", "book-open");
    connect(manual_, &QPushButton::clicked, this, [this] { if (openManual) openManual(manualUrl_); });
    foot_->addWidget(manual_);
    foot_->addStretch();
}

QWidget *GuidePane::mainButton() const { return show_; }

void GuidePane::setGuide(const QuickGuide &guide, const QString &manualUrl)
{
    guide_ = guide;
    manualUrl_ = manualUrl;
    manual_->setVisible(!manualUrl.isEmpty());
    tutorials_.clear();
    related_ = nullptr;
    auto contents = new QWidget;
    contents->setObjectName("learnGuideContents");
    auto column = new QVBoxLayout(contents);
    column->setContentsMargins(0, 0, 8, 8);
    column->setSpacing(6);
    auto kind = wrapped("Quick guide");
    kind->setProperty("mutedNote", true);
    column->addWidget(kind);
    column->addWidget(title(guide.title, "learnGuideTitle"));

    for (const auto &section : guide.sections()) {
        column->addWidget(heading(section.heading));
        QStringList lines;
        bool broken = false;
        for (const auto &line : section.lines)
            lines << (section.heading == "Command" ? "<code>" + breakable(line, &broken).toHtmlEscaped() + "</code>"
                                                   : Help::HelpCard::richText(line));
        // "Where it is" becomes learnGuideText_where, by its first word.
        const QString name = "learnGuideText_" + section.heading.section(' ', 0, 0).toLower();
        const bool listed = lines.size() > 1;
        auto text = listed ? richList(lines, section.numbered ? "ol" : "ul", name) : wrapped(lines.value(0), name);
        text->setTextFormat(Qt::RichText);
        text->setTextInteractionFlags(broken ? Qt::NoTextInteraction : Qt::TextSelectableByMouse);
        column->addWidget(text);
    }

    if (!guide.related.isEmpty()) {
        column->addWidget(heading("Related controls"));
        related_ = wrapped({}, "learnGuideRelated");
        related_->setTextFormat(Qt::RichText);
        related_->setTextInteractionFlags(Qt::TextBrowserInteraction);
        related_->setAccessibleName("Related controls");
        Theme::frameFocus(related_);
        connect(related_, &QLabel::linkActivated, this, [this](const QString &id) { if (related) related(QString(id)); });
        column->addWidget(related_);
        drawRelated();
    }

    for (const auto &link : guide.tutorials) {
        const Entry *e = bundled().find(link.id);
        if (!e) continue;
        if (tutorials_.isEmpty()) column->addWidget(heading("Tutorials that use it"));
        auto row = new BeforeRow(*e, "learnCard");
        connect(row, &QAbstractButton::clicked, this, [this, id = link.id] { if (chosen) chosen(QString(id)); });
        column->addWidget(row);
        tutorials_ << row;
    }
    column->addStretch(1);
    setContents(contents);
}

// A label keeps the link colour it was made with, so a new theme draws it again.
void GuidePane::drawRelated()
{
    if (!related_) return;
    QStringList links;
    for (const auto &link : guide_.related)
        links << QString("<a style=\"color:%1\" href=\"%2\">%3</a>")
                     .arg(palette().color(QPalette::Link).name(), link.id.toHtmlEscaped(), link.title.toHtmlEscaped());
    related_->setText(links.join(QString::fromUtf8(" · ")));
}

void GuidePane::changeEvent(QEvent *event)
{
    SidePane::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) drawRelated();
}

void GuidePane::refresh()
{
    for (const auto &row : std::as_const(tutorials_)) if (row) row->refresh();
}

} // namespace Learn

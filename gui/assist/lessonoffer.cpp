#include "assist/lessonoffer.h"

#include "assist/chatqueue.h"
#include "learn/draft.h"
#include "learn/learnwindow.h"
#include "learn/levelbadge.h"
#include "learn/library.h"
#include "learn/progress.h"
#include "shell.h"
#include "theme.h"
#include "tutorial/player.h"

#include <QDateTime>
#include <QDir>
#include <QDockWidget>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace Assist {
namespace {

using State = Tutorial::Session::State;

QLabel *label(const QString &name, const QString &text, bool muted = false)
{
    auto *l = new QLabel(text);
    l->setObjectName(name);
    l->setTextFormat(Qt::PlainText);   // an agent wrote it
    l->setWordWrap(true);
    if (muted) l->setProperty("mutedNote", true);
    return l;
}

void leastHeight(QWidget *w, int height)
{
    if (w && w->minimumHeight() != height) w->setMinimumHeight(height);
}

// In a short dock the card takes its room from the transcript, whose least
// height is otherwise 8 lines (chatpanel.cpp), and not from the dock's
// wrapped labels and chips, which a layout may otherwise squeeze to one line.
void makeRoom(Shell &shell, bool card)
{
    if (auto *view = shell.findChild<QTextBrowser *>("agentChatTranscript"))
        leastHeight(view, (card ? 4 : 8) * view->fontMetrics().lineSpacing() + 12);
    if (auto *dock = shell.findChild<QDockWidget *>("agentDock"))
        for (auto *text : dock->findChildren<QLabel *>()) {
            const bool ours = text->property("lessonRoom").toBool();   // no other least height is touched
            if (!text->wordWrap() || (!ours && (!card || text->minimumHeight() > 0))) continue;
            text->setProperty("lessonRoom", card);
            leastHeight(text, card ? qMax(0, text->heightForWidth(text->width())) : 0);
        }
    if (auto *chips = shell.findChild<QWidget *>("agentChatContext"))
        leastHeight(chips, card ? qMax(0, chips->layout()->heightForWidth(chips->width())) : 0);
}

// What a crash left behind; other windows may use the newer ones.
void removeOld(const QString &folder)
{
    const auto limit = QDateTime::currentDateTime().addDays(-7);
    for (const auto &dir : QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks))
        if (dir.lastModified() < limit) QDir(dir.absoluteFilePath()).removeRecursively();
}

}  // namespace

LessonOffer &LessonOffer::of(Shell &shell)
{
    if (auto *found = shell.findChild<QObject *>("agentLessonOffer", Qt::FindDirectChildrenOnly)) return *static_cast<LessonOffer *>(found);
    return *new LessonOffer(shell);
}

LessonOffer::LessonOffer(Shell &shell) : QObject(&shell), shell_(shell), chat_(shell.chat)
{
    setObjectName("agentLessonOffer");
    if (chat_) chat_->sessionEnded = [this] { endSession(); };
    timer_.setInterval(300);   // follows the player, which has no signal for this
    connect(&timer_, &QTimer::timeout, this, [this] { refresh(); });
}

LessonOffer::~LessonOffer()
{
    if (chat_) chat_->sessionEnded = nullptr;
    if (offer_ && !offer_->saved) Learn::progress().reset(offer_->entry.id);
}

bool LessonOffer::open() const
{
    return offer_ && shell_.tutorial && shell_.tutorial->cardOpen() && !shell_.tutorial->testing()
        && shell_.tutorial->session().lesson().id == offer_->entry.id;
}

QString LessonOffer::offer(Learn::Draft &draft, const QStringList &basedOn, const QString &note, QString *why)
{
    const auto fail = [&](const QString &reason) { *why = reason; return QString(); };
    if (!shell_.tutorial) return fail("Learn is not available");
    if (open() && !offer_->saved && shell_.tutorial->session().state() != State::Finished)
        return fail("the user is in the tutorial you offered before; wait until they finish or leave it");

    const QString root = shell_.tutorial->practiceRoot, folder = root + "/offers";
    const Learn::Library library(root + "/library");
    // Never the id of a tutorial with a record: it would look started already.
    const QString title = draft.lesson().value("title").toString();
    QString id = library.uniqueId(title);
    for (int n = 2; !Learn::progress().record(id).isEmpty(); ++n) id = library.uniqueId(title + " " + QString::number(n));
    draft.setId(id);

    if (!QDir().mkpath(folder)) return fail("the tutorial could not be written");
    removeOld(folder);
    auto files = std::make_unique<QTemporaryDir>(folder + "/XXXXXX");
    if (!files->isValid()) return fail("the tutorial could not be written");
    const Learn::Library own(files->path());
    QString reason;
    if (!own.save(draft, &reason)) return fail("the tutorial could not be written: " + reason);
    QStringList problems;
    const auto entries = own.list(&problems);
    if (entries.size() != 1) return fail("the tutorial does not load: " + problems.join("; "));

    drop();
    Offer o;
    o.id = QString("offer-%1").arg(++next_);
    o.note = note;
    o.basedOn = basedOn;
    o.entry = entries.first();
    o.entry.origin = Learn::Origin::Agent;
    o.draftPath = o.entry.path;
    folders_.push_back(std::move(files));
    offer_ = o;
    timer_.start();
    refresh();
    if (auto *dock = shell_.findChild<QDockWidget *>("agentDock")) {
        dock->show();
        dock->raise();
        if (auto *tabs = shell_.findChild<QTabWidget *>("agentTabs"))
            if (auto *panel = shell_.findChild<QWidget *>("agentChat")) tabs->setCurrentWidget(panel);
    }
    return o.id;
}

QJsonObject LessonOffer::state() const
{
    if (!offer_) return {};
    const auto &e = offer_->entry;
    QJsonObject o{{"id", offer_->id}, {"lesson", e.id}, {"title", e.title}, {"saved", offer_->saved}};
    QString now = "offered";
    int step = -1;
    const auto live = open() ? shell_.tutorial->session().state() : State::Exited;
    if (live == State::Finished) now = "finished";
    else if (live == State::Active || live == State::Paused) {
        now = "started";
        step = shell_.tutorial->session().current();
    } else {
        const auto &progress = Learn::progress();
        const auto kept = progress.state(e.id);
        if (kept == Learn::Progress::State::Finished) now = "finished";
        else if (kept == Learn::Progress::State::Started) {
            now = "started";
            step = Learn::resumeStep(e, progress);
        }
    }
    o["state"] = now;
    if (step >= 0) o["step"] = step + 1;
    return o;
}

QString LessonOffer::guard(const QString &object) const
{
    static const QStringList starts{"agentLessonStart", "agentLessonPractice", "agentLessonOwn", "learnStart", "learnResume",
                                    "learnContinue", "tutorialStart", "tutorialResume"};
    if (object == "agentLessonSave") return "only the user saves a tutorial";
    // Before the first step the card's main button is Start.
    const bool intro = object == "tutorialCardPrimary" && shell_.tutorial && shell_.tutorial->cardOpen()
                    && shell_.tutorial->session().state() == State::Intro;
    return starts.contains(object) || intro ? QString("only the user starts a tutorial") : QString();
}

void LessonOffer::start()
{
    if (!offer_) return;
    const auto *own = card_ ? card_->findChild<QRadioButton *>("agentLessonOwn") : nullptr;
    const auto entry = offer_->entry;
    const bool resume = Learn::resumeStep(entry, Learn::progress()) >= 0;   // it goes on where the run began
    const QString runsOn = !own || resume ? QString() : own->isChecked() ? "own" : "practice";
    message_.clear();
    QString why;
    // A refused start says why on the tutorial's own card; a file that does not load, here.
    if (!Learn::startTutorial(shell_, entry, resume, runsOn, &why) && !why.isEmpty()) message_ = "It could not be opened: " + why;
    refresh();
}

bool LessonOffer::save(QString *why)
{
    if (!offer_ || offer_->saved) return false;
    Learn::Draft draft;
    QString reason;
    const Learn::Library library(shell_.tutorial->practiceRoot + "/library");
    const bool ok = draft.fromLesson(offer_->draftPath, &reason) && library.add(&draft, &reason);
    if (ok) {
        offer_->saved = true;
        // Its progress goes on under the same id, unless another tutorial took that meanwhile.
        const QString id = draft.lesson().value("id").toString();
        if (id == offer_->entry.id)
            for (const auto &e : library.list())
                if (e.id == id) offer_->entry.path = e.path;
        message_ = "Saved. It is in Learn, under My tutorials.";
        if (shell_.learnWindow && shell_.learnWindow->isVisible()) shell_.learnWindow->refreshPages();
    } else {
        message_ = "It could not be saved: " + reason;
        if (why) *why = reason;
    }
    refresh();
    return ok;
}

void LessonOffer::endSession()
{
    if (!offer_) return;
    offer_->ended = true;
    refresh();
}

void LessonOffer::drop()
{
    if (offer_ && !offer_->saved) Learn::progress().reset(offer_->entry.id);
    offer_.reset();
    message_.clear();
    timer_.stop();
}

QWidget *LessonOffer::card()
{
    if (!card_) {
        auto *frame = new QFrame;
        frame->setObjectName("agentLessonCard");
        frame->setAccessibleName("Tutorial made for you");
        auto *box = new QVBoxLayout(frame);
        box->setContentsMargins(0, 0, 0, 0);
        frame->hide();
        card_ = frame;
        shown_.clear();
        refresh();
    }
    return card_;
}

void LessonOffer::refresh()
{
    if (offer_ && offer_->ended && (offer_->saved || !open())) drop();
    if (!card_) return;
    if (!offer_) {
        shown_.clear();
        card_->hide();
        makeRoom(shell_, false);
        return;
    }
    if (shown_ != offer_->id) {
        shown_ = offer_->id;
        rebuild();
    }
    const auto &t = Theme::tokens(Theme::current());
    const QString style = QString("QFrame#agentLessonCard{background:%1;border:1px solid %2;border-radius:6px}").arg(t.panel.name(), t.agentAccent.name());
    if (card_->styleSheet() != style) card_->setStyleSheet(style);

    const auto now = state();
    const QString state = now.value("state").toString();
    const int step = now.value("step").toInt();
    const bool running = open() && shell_.tutorial->session().state() != State::Finished;
    auto *start = card_->findChild<QPushButton *>("agentLessonStart"), *save = card_->findChild<QPushButton *>("agentLessonSave");
    start->setText(state == "finished" ? "Start again" : state == "started" && step > 0 ? "Resume" : "Start");
    start->setEnabled(!running);
    start->setToolTip(running ? "The tutorial is open" : "Open the tutorial at its first step, or where you left it");
    save->setText(offer_->saved ? "Saved" : "Save");
    save->setEnabled(!offer_->saved);
    for (const char *name : {"agentLessonPractice", "agentLessonOwn"})
        if (auto *choice = card_->findChild<QRadioButton *>(name)) choice->setEnabled(!running && step == 0);
    QStringList lines;
    if (state == "finished") lines << "Finished.";
    else if (state == "started") lines << (step > 0 ? QString("Step %1 of %2.").arg(step).arg(offer_->entry.steps) : QString("Started."));
    if (!message_.isEmpty()) lines << message_;
    if (offer_->ended && !offer_->saved) lines << "The agent's session has ended. Save the tutorial to keep it.";
    auto *status = card_->findChild<QLabel *>("agentLessonStatus");
    status->setText(lines.join(' '));
    status->setVisible(!lines.isEmpty());
    card_->show();
    // As tall as the text, up to a limit; the buttons below stay in view.
    auto *scroll = card_->findChild<QScrollArea *>("agentLessonScroll");
    auto *text = scroll->widget();
    const int width = qMax(100, (card_->parentWidget() ? card_->parentWidget()->width() : card_->width()) - 18);
    const int height = qMin(DetailsHeight, text->layout()->totalHeightForWidth(width));
    if (scroll->height() != height || scroll->minimumHeight() != height) scroll->setFixedHeight(height);
    // Added up here, as the layout's own sum is old until its next pass.
    const auto *outer = scroll->parentWidget()->layout();
    const auto margins = outer->contentsMargins();
    int whole = margins.top() + height + outer->spacing() + start->sizeHint().height() + margins.bottom() + 2;
    if (!lines.isEmpty()) whole += status->heightForWidth(width) + outer->spacing();
    leastHeight(card_, whole);
    makeRoom(shell_, true);
}

void LessonOffer::rebuild()
{
    auto *box = static_cast<QVBoxLayout *>(card_->layout());
    while (auto *item = box->takeAt(0)) {
        if (auto *old = item->widget()) {   // its names must not be found again
            old->hide();
            old->setParent(nullptr);
            old->deleteLater();
        }
        delete item;
    }
    const auto &e = offer_->entry;
    auto *body = new QWidget;
    auto *outer = new QVBoxLayout(body);
    outer->setContentsMargins(8, 6, 8, 6);
    outer->setSpacing(4);
    auto *scroll = new QScrollArea;
    scroll->setObjectName("agentLessonScroll");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *details = new QWidget;
    auto *column = new QVBoxLayout(details);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(4);
    column->addWidget(label("agentLessonMade", "Made for you", true));
    auto *title = label("agentLessonTitle", e.title.size() > TitleLimit ? e.title.left(TitleLimit - 1) + QChar(0x2026) : e.title);
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    column->addWidget(title);
    auto *line = new QHBoxLayout;
    line->setSpacing(10);
    if (!e.level.isEmpty()) line->addWidget(new Learn::LevelBadge(e.level));
    QStringList facts{e.steps == 1 ? QString("1 step") : QString("%1 steps").arg(e.steps)};
    if (e.minutes > 0) facts << QString("%1 min").arg(e.minutes);
    line->addWidget(label("agentLessonFacts", facts.join(QString::fromUtf8(" · ")), true), 1);
    column->addLayout(line);
    if (!offer_->note.isEmpty()) column->addWidget(label("agentLessonNote", offer_->note));

    const bool own = e.runsOn.contains("own"), both = own && e.runsOn.contains("practice");
    const QString mine = e.onDesign ? "your open design; you can undo the changes at the end"
                                    : "your open model; a checkpoint is saved first";
    column->addWidget(label("agentLessonWorksOn", both ? QString("Works on:")
                                                       : "Works on: " + (own ? mine : QString("a practice copy, which takes the place of the open %1; your files stay as they are")
                                                                                        .arg(e.onDesign ? "design" : "model"))));
    if (both) {
        auto *practice = new QRadioButton("A practice copy");
        practice->setObjectName("agentLessonPractice");
        practice->setChecked(true);
        auto *open = new QRadioButton(e.onDesign ? "My open design" : "My open model");
        open->setObjectName("agentLessonOwn");
        open->setToolTip(e.onDesign ? "You can undo the tutorial's changes at the end" : "The tutorial saves a checkpoint first");
        column->addWidget(practice);
        column->addWidget(open);
    }
    QStringList links;
    for (const auto &id : offer_->basedOn)
        if (const auto *from = Learn::bundled().find(id))
            links << QString("<a href=\"evolver-learn:%1\">%2</a>").arg(from->id, from->title.toHtmlEscaped());
    if (!links.isEmpty()) {
        auto *based = new QLabel("Based on: " + links.join(", "));
        based->setObjectName("agentLessonBasedOn");
        based->setTextFormat(Qt::RichText);
        based->setWordWrap(true);
        based->setTextInteractionFlags(Qt::TextBrowserInteraction);
        connect(based, &QLabel::linkActivated, this, [this](const QString &url) { shell_.openLearnLink(url); });
        column->addWidget(based);
    }
    scroll->setWidget(details);
    details->setAutoFillBackground(false);   // setWidget turns it on
    scroll->viewport()->setAutoFillBackground(false);
    outer->addWidget(scroll);
    outer->addWidget(label("agentLessonStatus", {}));
    auto *row = new QHBoxLayout;
    auto *save = new QPushButton("Save"), *start = new QPushButton("Start");
    save->setObjectName("agentLessonSave");
    save->setToolTip("Keep this tutorial in Learn, under My tutorials");
    start->setObjectName("agentLessonStart");
    Theme::setRole(save, "command", "square");
    Theme::setRole(start, "primary");
    connect(save, &QPushButton::clicked, this, [this] { this->save(); });
    connect(start, &QPushButton::clicked, this, [this] { this->start(); });
    row->addStretch(1);
    row->addWidget(save);
    row->addWidget(start);
    outer->addLayout(row);
    box->addWidget(body);
}

}  // namespace Assist

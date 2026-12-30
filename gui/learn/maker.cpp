// D-297 Task 39: the tutorial maker (see maker.h).
#include "learn/maker.h"
#include "learn/taborder.h"

#include "docktitle.h"
#include "learn/learncard.h"
#include "learn/makerabout.h"
#include "learn/makerstep.h"
#include "learn/picker.h"
#include "responsive.h"
#include "theme.h"
#include "tutorial/practice.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace Learn {

namespace {

constexpr int FieldRole = Qt::UserRole, StepRole = Qt::UserRole + 1;

// A title that gives way to the dock's width.
class ElidedLabel : public QLabel
{
public:
    using QLabel::QLabel;
    QSize minimumSizeHint() const override { return {40, QLabel::minimumSizeHint().height()}; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter g(this);
        g.setPen(palette().color(foregroundRole()));
        g.drawText(rect(), Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(text(), Qt::ElideRight, width()));
    }
};

QListWidget *plainList(const QString &name, const QString &label)
{
    auto list = new QListWidget;
    list->setObjectName(name);
    list->setAccessibleName(label);
    list->setFrameShape(QFrame::NoFrame);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    Theme::frameFocus(list);
    return list;
}

} // namespace

const QList<KindInfo> &kindInfos()
{
    static const QList<KindInfo> list{
        {"read", "Read", "Explain", "Text beside a control", "book-open"},
        {"tour", "Tour", "Explain", "Several stops, one after another", "map"},
        {"recap", "Recap", "Explain", "What was learned, and what is next", "graduation-cap"},
        {"action", "Do it", "Practise", "The learner uses one control", "mouse-pointer-click"},
        {"try", "Try it", "Practise", "A goal, measured from the engine's values", "target"},
        {"challenge", "Challenge", "Practise", "Several operations without help", "route"},
        {"quiz", "Quiz", "Ask", "A choice, a number, a sentence or a click in the view", "circle-help"},
        {"predict", "Predict", "Ask", "Guess, run, then compare", "eye"},
        {"blank", "Fill in", "Datafile", "Gaps in a datafile, checked by the engine", "pen-line"},
        {"repair", "Repair", "Datafile", "Find and fix a planted fault", "wrench"}};
    return list;
}

const KindInfo &kindInfo(const QString &id)
{
    for (const auto &k : kindInfos()) if (k.id == id) return k;
    return kindInfos().first();
}

MakerDock::MakerDock(const QString &root, QWidget *window)
    : QDockWidget("Tutorial maker", window), library_(root + "/library"), autosave_(root)
{
    setObjectName("makerDock");
    // Design and the Editor hide the Evolve docks on entry; this one stays.
    setProperty("workspaceIndependent", true);
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    keep_ = new QTimer(this);
    keep_->setSingleShot(true);
    keep_->setInterval(1000);
    connect(keep_, &QTimer::timeout, this, [this] {
        QString why;
        if (unsaved() && !autosave_.write(draft_, savedId_, &why)) say("This draft could not be kept for a crash: " + why, true);
    });
    recheck_ = new QTimer(this);
    recheck_->setSingleShot(true);
    recheck_->setInterval(300);
    connect(recheck_, &QTimer::timeout, this, [this] { refreshCheck(); });
    build();
    DockTitle::install(this);
    connect(draft_.undoStack(), &QUndoStack::indexChanged, this, [this] {
        refresh();
        recheck_->start();
        say({});
        if (unsaved()) keep_->start();
        else autosave_.remove();   // back at what is saved
    });
    refresh();
}

// The undo stack clears itself as it goes, and would refresh what is gone by then.
MakerDock::~MakerDock() { disconnect(draft_.undoStack(), nullptr, this, nullptr); }

void MakerDock::build()
{
    auto body = new QWidget;
    auto column = new QVBoxLayout(body);
    column->setContentsMargins(0, 6, 0, 0);
    column->setSpacing(6);
    title_ = new ElidedLabel;
    title_->setObjectName("makerName");
    title_->setTextFormat(Qt::PlainText);
    title_->setStyleSheet("font-weight: bold;");
    auto titleRow = new QHBoxLayout;
    titleRow->setContentsMargins(10, 0, 10, 0);
    titleRow->addWidget(title_);
    column->addLayout(titleRow);

    auto bar = new QHBoxLayout;
    bar->setContentsMargins(10, 0, 10, 0);
    bar->setSpacing(4);
    const auto tool = [this](const QString &name, const QString &text, const QString &icon) {
        auto b = new QToolButton;
        b->setObjectName(name);
        b->setAutoRaise(true);
        b->setAccessibleName(text);
        b->setToolTip(text);
        Theme::themed(b, icon);
        return b;
    };
    undo_ = tool("makerUndo", "Undo (Ctrl+Z)", "undo-2");
    connect(undo_, &QToolButton::clicked, this, [this] { draft_.undoStack()->undo(); });
    redo_ = tool("makerRedo", "Redo (Ctrl+Y)", "redo-2");
    connect(redo_, &QToolButton::clicked, this, [this] { draft_.undoStack()->redo(); });
    bar->addWidget(undo_);
    bar->addWidget(redo_);
    test_ = new EnterButton("Test");
    test_->setObjectName("makerTest");
    Theme::setRole(test_, "command", "play");
    test_->setToolTip("Play the tutorial from the start");
    connect(test_, &QPushButton::clicked, this, [this] { if (test) test(0); });
    bar->addWidget(test_);
    testHere_ = tool("makerTestHere", "Test from the selected step", "step-forward");
    connect(testHere_, &QToolButton::clicked, this, [this] { if (test && step_ >= 0) test(step_); });
    bar->addWidget(testHere_);
    record_ = new EnterButton("Record");
    record_->setObjectName("makerRecord");
    record_->setToolTip("Make steps from what you do in the app");
    Theme::setRole(record_, "command", "circle-dot");
    connect(record_, &QPushButton::clicked, this, [this] { if (record) record(); });
    bar->addWidget(record_);
    bar->addStretch();
    share_ = tool("makerShare", "Save, then share as one file", "upload");
    connect(share_, &QToolButton::clicked, this, [this] {
        if ((unsaved() || savedId_.isEmpty()) && !save()) return;
        refreshCheck();
        if (!errors_) return share();
        showTab("check");
        say("The tutorial can be shared when nothing under Check is marked Error.", true);
    });
    bar->addWidget(share_);
    save_ = new EnterButton("Save");
    save_->setObjectName("makerSave");
    save_->setToolTip("Save in My tutorials (Ctrl+S)");
    Theme::setRole(save_, "primary", "save");
    connect(save_, &QPushButton::clicked, this, [this] { save(); });
    bar->addWidget(save_);
    column->addLayout(bar);

    message_ = new QLabel;
    message_->setObjectName("makerMessage");
    message_->setTextFormat(Qt::PlainText);
    message_->setWordWrap(true);
    message_->setContentsMargins(10, 0, 10, 0);
    message_->hide();
    column->addWidget(message_);

    tabs_ = new QTabWidget;
    tabs_->setObjectName("makerTabs");
    tabs_->setDocumentMode(true);
    tabs_->addTab(buildSteps(), "Steps");
    about_ = new MakerAbout(draft_);
    about_->choosePractice = [this] { choosePractice(); };
    auto scroll = new QScrollArea;
    scroll->setObjectName("makerAboutScroll");
    Responsive::makeVerticalScroll(scroll);
    scroll->setFocusPolicy(Qt::NoFocus);   // its fields take the focus, and it follows them
    scroll->setWidget(about_);
    tabs_->addTab(scroll, "About");
    checks_ = plainList("makerChecks", "Problems found");
    checks_->setWordWrap(true);
    connect(checks_, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
        const int step = item->data(StepRole).toInt();
        const QString field = item->data(FieldRole).toString();
        if (step >= 0) {
            showTab("steps");
            selectStep(step);
            if (field.isEmpty()) steps_->setFocus();
            else form_->focusField(field);
        } else if (item->flags() & Qt::ItemIsSelectable) {
            if (field == "modules") return showTab("steps");
            showTab("about");
            about_->focusField(field);
        }
    });
    tabs_->addTab(checks_, "Check");
    // The app may have changed since the last edit: a model loaded, a panel opened.
    connect(tabs_, &QTabWidget::currentChanged, this, [this](int tab) { if (tab == 2) refreshCheck(); });
    column->addWidget(tabs_, 1);
    recorded_ = plainList("makerRecordList", "Recorded steps");
    recorded_->setWordWrap(true);
    recorded_->setFocusPolicy(Qt::NoFocus);
    recorded_->hide();
    column->addWidget(recorded_, 1);
    setWidget(body);
    setMinimumWidth(300);
    // The fields would take Undo, Redo and Save for themselves, and a wheel
    // turned over a list or number would change it while the page scrolls.
    for (auto w : body->findChildren<QWidget *>())
        if (qobject_cast<QLineEdit *>(w) || qobject_cast<QPlainTextEdit *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QSpinBox *>(w)
            || w == steps_)
            w->installEventFilter(this);
}

QWidget *MakerDock::buildSteps()
{
    auto page = new QWidget;
    auto column = new QVBoxLayout(page);
    column->setContentsMargins(6, 6, 6, 8);
    column->setSpacing(6);
    none_ = new QLabel("No steps yet. Add a step to begin.");
    none_->setObjectName("makerNoSteps");
    none_->setProperty("mutedNote", true);
    none_->setContentsMargins(6, 6, 6, 0);
    column->addWidget(none_);
    steps_ = plainList("makerSteps", "Steps");
    steps_->setDragDropMode(QAbstractItemView::InternalMove);
    steps_->setTextElideMode(Qt::ElideRight);
    connect(steps_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (filling_ || row < 0) return;
        step_ = row;
        refresh();
    });
    // A drop has moved the row; the draft follows once the list has finished.
    connect(steps_->model(), &QAbstractItemModel::rowsMoved, this, [this](const QModelIndex &, int from, int, const QModelIndex &, int row) {
        QTimer::singleShot(0, this, [this, from, to = row > from ? row - 1 : row] {
            step_ = from;
            moveStep(to);
            refresh();
        });
    });
    column->addWidget(steps_, 1);

    auto row = new QHBoxLayout;
    row->setSpacing(2);
    auto add = new QPushButton("Add step");
    add->setObjectName("makerAdd");
    Theme::setRole(add, "command", "plus");
    auto menu = new QMenu(add);
    menu->setObjectName("makerAddMenu");
    QString group;
    for (const auto &k : kindInfos()) {
        if (k.group != group) menu->addSection(group = k.group);
        auto a = menu->addAction(k.name + "\t" + k.use);
        a->setObjectName("makerAdd_" + k.id);
        a->setToolTip(k.use);
        Theme::themed(a, k.icon);
        connect(a, &QAction::triggered, this, [this, id = k.id] { addStep(id); });
    }
    add->setMenu(menu);
    row->addWidget(add);
    row->addStretch();
    const auto tool = [&](const QString &name, const QString &text, const QString &icon, auto run) {
        auto b = new QToolButton;
        b->setObjectName(name);
        b->setAutoRaise(true);
        b->setAccessibleName(text);
        b->setToolTip(text);
        Theme::themed(b, icon);
        connect(b, &QToolButton::clicked, this, run);
        row->addWidget(b);
        return b;
    };
    up_ = tool("makerStepUp", "Move up (Alt+Up)", "chevron-up", [this] { moveStep(step_ - 1); });
    down_ = tool("makerStepDown", "Move down (Alt+Down)", "chevron-down", [this] { moveStep(step_ + 1); });
    duplicate_ = tool("makerStepDuplicate", "Duplicate the step", "copy", [this] {
        const int made = draft_.duplicateStep(step_);
        if (made >= 0) selectStep(made);
    });
    delete_ = tool("makerStepDelete", "Delete the step (Delete)", "trash-2", [this] { removeStep(); });
    column->addLayout(row);

    // The selected step's form is below the list, and has most of the room.
    auto split = new QSplitter(Qt::Vertical);
    split->setObjectName("makerStepsSplit");
    split->setChildrenCollapsible(false);
    split->addWidget(page);
    formScroll_ = new QScrollArea;
    formScroll_->setObjectName("makerFormScroll");
    Responsive::makeVerticalScroll(formScroll_);
    formScroll_->setFocusPolicy(Qt::NoFocus);
    formScroll_->hide();
    split->addWidget(formScroll_);
    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 2);
    split->setSizes({250, 500});
    return split;
}

// ---- Steps -------------------------------------------------------------------

void MakerDock::addStep(const QString &kind)
{
    const int made = draft_.addStep(kind, step_ < 0 ? -1 : step_ + 1);
    if (made < 0) return;
    selectStep(made);
    form_->focusField("title");
}

void MakerDock::moveStep(int to)
{
    if (step_ < 0 || to < 0 || to >= draft_.stepCount()) return;
    const int at = draft_.moveStep(step_, to);
    if (at >= 0) selectStep(at);
}

void MakerDock::removeStep()
{
    if (step_ >= 0) draft_.removeStep(step_);
}

void MakerDock::selectStep(int step)
{
    step_ = step;
    refresh();
}

void MakerDock::showTab(const QString &id) { tabs_->setCurrentIndex(id == "about" ? 1 : id == "check" ? 2 : 0); }
QString MakerDock::shownTab() const { return QStringList{"steps", "about", "check"}.value(tabs_->currentIndex()); }

void MakerDock::takeFocus()
{
    raise();
    // From the form, back to the list: Add step is the next Tab after it.
    if (form_ && tabs_->currentIndex() == 0 && window()->focusWidget() && form_->isAncestorOf(window()->focusWidget())) return steps_->setFocus(Qt::ShortcutFocusReason);
    if (tabs_->currentIndex() == 1) about_->focusField("title");
    else if (tabs_->currentIndex() == 2) checks_->setFocus(Qt::ShortcutFocusReason);
    else if (form_) form_->focusField("title");
    else if (auto add = findChild<QWidget *>("makerAdd")) add->setFocus(Qt::ShortcutFocusReason);
}

// ---- What is shown -----------------------------------------------------------

QString MakerDock::name() const
{
    const QString title = draft_.lesson().value("title").toString().trimmed();
    return title.isEmpty() ? QString("Untitled") : title;
}

void MakerDock::refresh()
{
    const int count = draft_.stepCount();
    step_ = qBound(count ? 0 : -1, step_, count - 1);
    title_->setText(name() + (unsaved() ? " *" : ""));
    title_->setToolTip(name());
    title_->setAccessibleName(name() + (unsaved() ? ", not saved" : ""));
    undo_->setEnabled(!recording_ && draft_.undoStack()->canUndo());
    redo_->setEnabled(!recording_ && draft_.undoStack()->canRedo());
    test_->setVisible(bool(test));
    testHere_->setVisible(bool(test));
    testHere_->setEnabled(step_ >= 0);
    record_->setVisible(bool(record));
    record_->setEnabled(!recording_);
    share_->setVisible(bool(share));
    share_->setEnabled(!recording_ && count);

    filling_ = true;
    while (steps_->count() > count) delete steps_->takeItem(steps_->count() - 1);
    while (steps_->count() < count) steps_->addItem(QString());
    for (int i = 0; i < count; ++i) {
        const auto step = draft_.step(i);
        const auto &kind = kindInfo(step.value("kind").toString());
        const QString title = step.value("title").toString().trimmed();
        auto item = steps_->item(i);
        item->setText(QString("%1. %2").arg(i + 1).arg(title.isEmpty() ? "Untitled" : title) + (step.value("recorded").toBool() ? " (edit this text)" : ""));
        item->setIcon(Theme::icon(kind.icon));
        item->setToolTip(kind.name + ": " + (title.isEmpty() ? "Untitled" : title));
        item->setData(Qt::AccessibleTextRole, kind.name + ", " + item->text());
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);   // a drop goes between rows
    }
    steps_->setCurrentRow(step_);
    filling_ = false;
    none_->setVisible(!count);
    up_->setEnabled(step_ > 0);
    down_->setEnabled(step_ >= 0 && step_ < count - 1);
    duplicate_->setEnabled(step_ >= 0);
    delete_->setEnabled(step_ >= 0);
    refreshForm();
    about_->refresh();
}

// The form of the selected step. It is kept while the kind stays the same.
void MakerDock::refreshForm()
{
    const QString kind = step_ < 0 ? QString() : draft_.step(step_).value("kind").toString();
    if (form_ && (step_ < 0 || form_->kind() != kind)) {
        const bool focused = window()->focusWidget() && form_->isAncestorOf(window()->focusWidget());
        form_->read(-1);   // what it still sends goes nowhere
        if (focused) steps_->setFocus();
        formScroll_->takeWidget();
        form_->hide();
        form_->deleteLater();   // a key in one of its fields may have led here
        form_ = nullptr;
    }
    if (step_ >= 0) {
        if (!form_) {
            form_ = StepForm::make(kind, draft_, this, picker ? ControlField::PickStart([this](std::function<void(const QString &)> then) {
                picker->start([then](const Picked &p) { then(p.target); });
            }) : ControlField::PickStart(), published, &desk, &goals);
            formScroll_->setWidget(form_);
            orderTabs(form_->layout(), delete_);   // the form comes after the buttons of the list
            form_->show();
            if (isVisible()) fitWidth();
        }
        form_->read(step_);
    }
    formScroll_->setVisible(step_ >= 0);
}

void MakerDock::setRecording(bool on)
{
    recording_ = on;
    tabs_->setVisible(!on);
    recorded_->setVisible(on);
    refresh();
}

void MakerDock::watchOutcomes(bool on)
{
    goals.watching = on;
    if (on) goals.seen.clear();
    refreshForm();
}

void MakerDock::commandDone(const QString &command)
{
    if (!goals.watching || command.trimmed().isEmpty()) return;
    goals.seen << Tutorial::outcomesOf(command);
    refreshForm();
}

// No page scrolls sideways, whatever the font and scale.
void MakerDock::fitWidth()
{
    const int page = qMax(about_->minimumSizeHint().width(), form_ ? form_->minimumSizeHint().width() : 0);
    setMinimumWidth(qMax(300, page + style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 4));
}

void MakerDock::refreshCheck()
{
    recheck_->stop();
    AdviceApp known = app;
    known.failed = [this](const QString &id) {
        const auto it = desk.failed.constFind(id);
        const bool current = it != desk.failed.constEnd() && it->first == exerciseKey(draft_, draft_.stepIndex(id));
        return current ? it->second : QString();
    };
    const auto problems = advise(draft_, known);
    const int row = checks_->currentRow();
    const auto &tokens = Theme::tokens(Theme::current());
    checks_->clear();
    errors_ = 0;
    for (const auto &p : problems) {
        errors_ += p.blocks;
        const int step = p.step.isEmpty() ? -1 : draft_.stepIndex(p.step);
        const QString where = step >= 0 ? QString("Step %1").arg(step + 1) : QString("Tutorial");
        auto item = new QListWidgetItem(Theme::icon("triangle-alert"), where + (p.blocks ? ". Error: " : ". Advice: ") + p.text);
        item->setForeground(p.blocks ? QColor("#e5484d") : tokens.warning);
        item->setData(StepRole, step);
        item->setData(FieldRole, p.field);
        checks_->addItem(item);
    }
    if (problems.isEmpty()) {
        auto item = new QListWidgetItem(Theme::icon("check"), "No problems found.");
        item->setFlags(Qt::ItemIsEnabled);
        item->setData(StepRole, -1);
        checks_->addItem(item);
    }
    checks_->setCurrentRow(qMin(row, checks_->count() - 1));
    tabs_->setTabText(2, problems.isEmpty() ? QString("Check") : QString("Check (%1)").arg(problems.size()));
}

void MakerDock::say(const QString &text, bool problem)
{
    message_->setText(text);
    message_->setProperty("mutedNote", !problem);
    message_->style()->unpolish(message_);
    message_->style()->polish(message_);
    message_->setVisible(!text.isEmpty());
}

void MakerDock::changeEvent(QEvent *event)
{
    QDockWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && about_) {   // the rows' icons are drawn in the text colour
        refresh();
        recheck_->start();
    }
}

// ---- Keys --------------------------------------------------------------------

bool MakerDock::shortcut(QEvent *event)
{
    if (event->type() != QEvent::ShortcutOverride && event->type() != QEvent::KeyPress) return false;
    auto key = static_cast<QKeyEvent *>(event);
    const bool undo = key->matches(QKeySequence::Undo), redo = key->matches(QKeySequence::Redo), save = key->matches(QKeySequence::Save);
    if (!undo && !redo && !save) return false;
    event->accept();   // a ShortcutOverride: the key comes here, not to the design or the model
    if (event->type() == QEvent::ShortcutOverride) return true;
    if (undo) draft_.undoStack()->undo();
    else if (redo) draft_.undoStack()->redo();
    else this->save();
    return true;
}

bool MakerDock::event(QEvent *event) { return shortcut(event) || QDockWidget::event(event); }

bool MakerDock::eventFilter(QObject *watched, QEvent *event)
{
    if (shortcut(event)) return true;
    auto widget = qobject_cast<QWidget *>(watched);
    if (event->type() == QEvent::Wheel && widget && !widget->hasFocus()
        && (qobject_cast<QComboBox *>(widget) || qobject_cast<QSpinBox *>(widget))) {
        event->ignore();
        return true;
    }
    if (watched == steps_ && event->type() == QEvent::KeyPress) {
        auto key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Delete) { removeStep(); return true; }
        if (key->modifiers() & Qt::AltModifier && (key->key() == Qt::Key_Up || key->key() == Qt::Key_Down)) {
            moveStep(step_ + (key->key() == Qt::Key_Up ? -1 : 1));
            return true;
        }
    }
    return QDockWidget::eventFilter(watched, event);
}

// ---- Practice file -----------------------------------------------------------

void MakerDock::choosePractice()
{
    const QString path = chooseFile ? chooseFile()
                                    : QFileDialog::getOpenFileName(this, "Choose the practice file", {}, "Models and designs (*.fe *.evfd)");
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return say(QDir::toNativeSeparators(path) + " could not be read: " + file.errorString(), true);
    const QByteArray bytes = file.readAll();
    const QFileInfo info(path);
    const QString key = info.suffix().compare("evfd", Qt::CaseInsensitive) ? "model" : "design", other = key == "model" ? "design" : "model";
    const auto practice = draft_.lesson().value("practice").toObject();
    // Another file of the same name may belong to a step.
    QString name = info.fileName();
    for (int n = 2; draft_.files().contains(name) && draft_.files().value(name) != bytes && name != practice.value(key).toString(); ++n)
        name = info.completeBaseName() + "-" + QString::number(n) + "." + info.suffix();
    auto undo = draft_.undoStack();
    undo->beginMacro("Choose practice file");
    draft_.addFile(name, bytes);
    draft_.setLessonField("practice." + key, name);
    // One file is replaced by another; a tutorial that has both keeps the other.
    if (!practice.contains(key)) draft_.setLessonField("practice." + other, QJsonValue(QJsonValue::Undefined));
    undo->endMacro();
}

// ---- Ways in, saving and closing ---------------------------------------------

bool MakerDock::unsaved() { return !draft_.undoStack()->isClean(); }

QByteArray MakerDock::revision()
{
    if (!unsaved()) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(draft_.toJson());
    for (auto it = draft_.files().cbegin(); it != draft_.files().cend(); ++it) {
        hash.addData(it.key().toUtf8());
        hash.addData(*it);
    }
    return hash.result().toHex();
}

void MakerDock::dropKept()
{
    keep_->stop();
    autosave_.remove();
}

void MakerDock::opened(const QString &savedId, bool toSteps)
{
    savedId_ = savedId;
    goals.seen.clear();
    desk.copies.clear();   // another tutorial may have the same step ids
    desk.failed.clear();
    step_ = draft_.stepCount() ? 0 : -1;
    keep_->stop();
    autosave_.remove();   // what the last draft left; whenSafe has asked about it
    if (unsaved()) keep_->start();
    say({});
    refresh();
    refreshCheck();
    showTab(toSteps ? "steps" : "about");
    const bool first = !isVisible();
    show();
    raise();
    fitWidth();
    if (auto window = qobject_cast<QMainWindow *>(parentWidget()); window && first && !isFloating())
        window->resizeDocks({this}, {DefaultWidth}, Qt::Horizontal);
    if (toSteps) steps_->setFocus();
    else about_->focusField("title");
}

// Runs `then` when nothing would be lost: at once, or after Save or Discard.
void MakerDock::whenSafe(const QString &what, std::function<void()> then)
{
    if (stopRecord) stopRecord();
    if (!unsaved()) return then();
    if (asking_) { asking_->raise(); return; }
    show();
    raise();
    auto box = asking_ = new QMessageBox(QMessageBox::Question, "Tutorial maker", "Save the changes to \"" + name() + "\"?", QMessageBox::NoButton, this);
    box->setObjectName("makerUnsaved");
    box->setTextFormat(Qt::PlainText);
    box->setInformativeText(what);
    box->setAttribute(Qt::WA_DeleteOnClose);
    auto save = box->addButton("Save", QMessageBox::AcceptRole);
    save->setObjectName("makerUnsavedSave");
    auto discard = box->addButton("Discard", QMessageBox::DestructiveRole);
    discard->setObjectName("makerUnsavedDiscard");
    auto cancel = box->addButton("Cancel", QMessageBox::RejectRole);
    cancel->setObjectName("makerUnsavedCancel");
    Theme::setRole(save, "primary");
    Theme::setRole(discard, "caution");
    Theme::setRole(cancel, "command");
    box->setDefaultButton(save);
    box->setEscapeButton(cancel);
    connect(box, &QMessageBox::finished, this, [this, box, save, discard, then] {
        const auto pressed = box->clickedButton();
        asking_.clear();
        if (pressed == discard || (pressed == save && this->save())) then();
    });
    box->open();
}

void MakerDock::make()
{
    whenSafe("A new tutorial takes its place in the maker.", [this] {
        Draft empty;
        QString why;
        // Through the reader, so that the undo history starts here.
        const bool ok = draft_.fromLesson(":/new/lesson.json", &why, [&](const QString &, QByteArray *bytes) { *bytes = empty.toJson(); return true; });
        opened({}, false);
        if (!ok) say(why, true);
    });
}

void MakerDock::edit(const QString &lessonPath)
{
    whenSafe("Another tutorial takes its place in the maker.", [this, lessonPath] {
        QString why;
        if (!draft_.fromLesson(lessonPath, &why)) {
            show();
            raise();
            return say("The tutorial could not be opened: " + why, true);
        }
        // Library::save writes the folder named by the id. One made by hand
        // under another name is saved as a new tutorial instead.
        const QString folder = QFileInfo(lessonPath).dir().dirName();
        opened(draft_.lesson().value("id").toString() == folder ? folder : QString(), true);
    });
}

void MakerDock::copy(const QString &lessonPath)
{
    whenSafe("The copy takes its place in the maker.", [this, lessonPath] {
        QString why;
        Draft made;
        bool ok = made.fromLesson(lessonPath, &why);
        if (ok) {
            made.setLessonField("title", made.lesson().value("title").toString() + " (my version)");
            ok = library_.add(&made, &why);
        }
        const QString id = made.lesson().value("id").toString();
        if (!ok || !draft_.fromLesson(library_.folder() + "/" + id + "/lesson.json", &why)) {
            show();
            raise();
            return say("The tutorial could not be copied: " + why, true);
        }
        opened(id, true);
        say("Copied to My tutorials.");
        if (saved) saved();
    });
}

void MakerDock::recover(const QString &keptFile)
{
    whenSafe("The kept draft takes its place in the maker.", [this, keptFile] {
        QString why, id;
        if (!Autosave::read(keptFile, &draft_, &id, &why)) {
            show();
            raise();
            return say("The kept draft could not be opened: " + why, true);
        }
        // The tutorial it changed may be gone, or saved from another window since.
        if (!QFileInfo::exists(library_.folder() + "/" + id + "/lesson.json")) id.clear();
        opened(id, true);
        // It is this window's now. Until it is kept again the old file stays.
        keep_->stop();
        if (autosave_.write(draft_, savedId_, &why)) Autosave::discard(keptFile);
        say("This is the draft that was open when the program stopped. Save it to keep it.");
        if (saved) saved();
    });
}

bool MakerDock::save()
{
    const QString id = savedId_.isEmpty() ? library_.uniqueId(draft_.lesson().value("title").toString()) : savedId_;
    draft_.setId(id);
    QString why;
    if (!library_.save(draft_, &why)) {
        say("The tutorial was not saved: " + why, true);
        return false;
    }
    savedId_ = id;
    draft_.undoStack()->setClean();
    dropKept();
    refresh();
    refreshCheck();
    const int problems = errors_;
    say(problems ? QString("Saved in My tutorials. It cannot be started until the %1 marked Error under Check %2 fixed.")
                       .arg(problems == 1 ? QString("problem") : QString::number(problems) + " problems", problems == 1 ? "is" : "are")
                 : QString("Saved in My tutorials."));
    if (saved) saved();
    return true;
}

void MakerDock::removed(const QString &id)
{
    if (id.isEmpty() || id != savedId_) return;
    if (stopRecord) stopRecord();
    savedId_.clear();
    if (unsaved()) return say("This tutorial was deleted from My tutorials. Save keeps it as a new one.");
    Draft empty;
    draft_.fromLesson(":/new/lesson.json", nullptr, [&](const QString &, QByteArray *bytes) { *bytes = empty.toJson(); return true; });
    dropKept();
    hide();
}

void MakerDock::closeEvent(QCloseEvent *event)
{
    if (picker) picker->cancel();
    if (stopRecord) stopRecord();
    if (closing_ || !unsaved()) return QDockWidget::closeEvent(event);
    event->ignore();
    whenSafe("The maker is closing.", [this] {
        if (unsaved()) {   // Discard: the next way in starts from an empty draft
            Draft empty;
            draft_.fromLesson(":/new/lesson.json", nullptr, [&](const QString &, QByteArray *bytes) { *bytes = empty.toJson(); return true; });
            savedId_.clear();
        }
        dropKept();
        closing_ = true;
        close();
        closing_ = false;
    });
}

} // namespace Learn

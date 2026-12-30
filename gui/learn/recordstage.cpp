#include "learn/recordstage.h"

#include "help/controlhelp.h"
#include "learn/learnwindow.h"
#include "learn/maker.h"
#include "learn/picker.h"
#include "shell.h"
#include "theme.h"
#include "tutorial/lesson.h"
#include "tutorial/player.h"
#include "tutorial/targetwatch.h"

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QShortcutEvent>
#include <QSlider>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

namespace Learn {

namespace {

constexpr int StillMs = 500;   // for work a control puts off to a later turn of the event loop

bool isField(QWidget *w)
{
    return qobject_cast<QLineEdit *>(w) || qobject_cast<QAbstractSpinBox *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QSlider *>(w);
}

// The control a widget is part of: a list's pop-up belongs to the list, and
// the text of a number field to that field. Null for anything else.
QWidget *controlOf(QWidget *w)
{
    for (int up = 0; w && up < 6; ++up) {
        auto parent = w->parentWidget();
        if (qobject_cast<QLineEdit *>(w) && (qobject_cast<QAbstractSpinBox *>(parent) || qobject_cast<QComboBox *>(parent))) return parent;
        if (isField(w) || qobject_cast<QAbstractButton *>(w) || qobject_cast<QMenu *>(w)) return w;
        if (w->isWindow() && !qobject_cast<QComboBox *>(parent)) return nullptr;
        w = parent;
    }
    return nullptr;
}

} // namespace

RecordStage::RecordStage(Shell &shell, MakerDock &maker) : QObject(&maker), shell_(shell), maker_(maker)
{
    maker_.record = [this] { start(); };
    maker_.stopRecord = [this] { stop(); };
    shell_.tutorial->starting = [this] { stop(); };
}

// ---- Start, pause and stop ---------------------------------------------------

void RecordStage::start()
{
    if (recording_) return;
    if (shell_.tutorial->active()) return maker_.say("Close the tutorial that is running, then record.", true);
    recorder_ = {};
    seen_.clear();
    connections_ = new QObject(this);
    recording_ = true;
    paused_ = false;
    nextTurn(nullptr, true);
    maker_.say({});
    maker_.watchOutcomes(true);
    maker_.setRecording(true);

    bar_ = new QToolBar("Recording", &shell_);
    bar_->setObjectName("makerRecordBar");
    bar_->setMovable(false);
    bar_->toggleViewAction()->setEnabled(false);
    label_ = new QLabel;
    label_->setObjectName("makerRecordLabel");
    label_->setStyleSheet("padding: 0 10px;");
    bar_->addWidget(label_);
    const auto button = [this](const QString &name, const QString &text, const QString &tip) {
        auto b = new QToolButton;
        b->setObjectName(name);
        b->setText(text);
        b->setToolTip(tip);
        b->setAccessibleName(text + " recording");
        b->setProperty("onAccent", true);
        bar_->addWidget(b);
        return b;
    };
    pause_ = button("makerRecordPause", "Pause", "Do something that is not part of the tutorial");
    connect(pause_, &QToolButton::clicked, this, [this] { pause(!paused_); });
    connect(button("makerRecordStop", "Stop", "Stop and put the steps in the tutorial"), &QToolButton::clicked, this, [this] { stop(); });
    colourBar();
    shell_.addToolBarBreak(Qt::TopToolBarArea);
    shell_.addToolBar(Qt::TopToolBarArea, bar_);
    show();
    qApp->installEventFilter(this);
}

void RecordStage::pause(bool on)
{
    if (!recording_ || on == paused_) return;
    paused_ = on;
    // What was half typed before the pause is not taken up after it.
    seen_.clear();
    connections_->deleteLater();
    connections_ = new QObject(this);
    nextTurn(nullptr, true);
    show();
}

void RecordStage::stop()
{
    if (!recording_) return;
    recording_ = false;
    qApp->removeEventFilter(this);
    seen_.clear();
    connections_->deleteLater();   // one of its own signals may have led here
    connections_ = nullptr;
    shell_.removeToolBar(bar_);
    bar_->setObjectName({});
    bar_->deleteLater();
    bar_ = nullptr;
    label_ = nullptr;
    pause_ = nullptr;
    maker_.watchOutcomes(false);
    maker_.setRecording(false);

    const auto steps = recorder_.steps();
    int failed = 0;
    for (const auto &line : recorder_.lines()) failed += !line.step;
    const QString left = failed ? QString(" %1 that failed %2 left out.").arg(failed).arg(failed == 1 ? "was" : "were") : QString();
    if (steps.isEmpty()) return maker_.say("No step was recorded." + left);
    auto &draft = maker_.draft();
    const int first = maker_.step() < 0 ? draft.stepCount() : maker_.step() + 1;
    draft.undoStack()->beginMacro("Record steps");
    for (int i = 0; i < steps.size(); ++i) {
        const int at = draft.addStep("action", first + i);
        for (const auto key : {"title", "text", "workspace", "target", "complete", "recorded"})   // editing the text would drop "recorded"
            if (steps[i].contains(key)) draft.setField(at, key, steps[i].value(key));
    }
    draft.undoStack()->endMacro();
    maker_.showTab("steps");
    maker_.selectStep(first);
    maker_.say((steps.size() == 1 ? QString("Recorded 1 step.") : QString("Recorded %1 steps.").arg(steps.size())) + left + " Edit the text of each.");
}

void RecordStage::show()
{
    if (!recording_) return;
    const int n = recorder_.count();
    label_->setText(QString("%1: %2 %3").arg(paused_ ? "Paused" : "Recording").arg(n).arg(n == 1 ? "step" : "steps"));
    pause_->setText(paused_ ? "Continue" : "Pause");
    pause_->setAccessibleName(pause_->text() + " recording");
    auto list = maker_.recordList();
    list->clear();
    int number = 0;
    for (const auto &line : recorder_.lines()) {
        auto item = new QListWidgetItem(line.step ? QString("%1. %2").arg(++number).arg(line.text) : line.text + ". Not a step.");
        if (!line.step) item->setIcon(Theme::icon("triangle-alert"));
        list->addItem(item);
    }
    list->scrollToBottom();
}

void RecordStage::add(const RecordEvent &event)
{
    recorder_.add(event);
    show();
}

// ---- One press after another -------------------------------------------------

bool RecordStage::own(QWidget *w) const
{
    for (auto p = w; p; p = p->parentWidget())
        if (p == &maker_ || p == bar_ || p == shell_.learnWindow || p->objectName() == "makerCard") return true;
    return false;
}

bool RecordStage::live() const
{
    return recording_ && !paused_ && !own_ && (handling_ || quiet_.elapsed() < StillMs);
}

QString RecordStage::workspaceName() const
{
    return shell_.workspace() == Shell::Workspace::Editor ? "Editor" : shell_.workspace() == Shell::Workspace::Design ? "Design" : "Evolve";
}

QString RecordStage::targetFor(QWidget *w) const
{
    if (qobject_cast<QMenu *>(w)) return {};
    if (const QString target = maker_.picker->targetOf(w); !target.isEmpty()) return target;
    QWidget *row = nullptr;
    const QString key = maker_.picker->rowOf(w, &row);
    return key.isEmpty() || row != w ? QString() : "evolve.inspector:" + key;
}

void RecordStage::nextTurn(QWidget *control, bool own)
{
    ++turn_;
    control_ = control;
    own_ = own;
    handling_ = true;
    // The next turn of the event loop comes when the press has been handled.
    QTimer::singleShot(0, this, [this, turn = turn_] {
        if (turn != turn_) return;
        handling_ = false;
        quiet_.start();
    });
}

void RecordStage::gesture(QWidget *widget, bool locate)
{
    const bool mine = own(widget);
    auto control = mine ? nullptr : controlOf(widget);
    nextTurn(control, mine);
    mark(control, locate);
}

void RecordStage::mark(QWidget *control, bool locate)
{
    if (!control) return;
    const auto seen = attach(control);
    if (!seen) return;
    if (locate) seen->target = targetFor(control);
    seen->turn = turn_;
    seen->fresh = true;
    seen->workspace = workspaceName();
}

RecordStage::SeenPtr RecordStage::attach(QWidget *control)
{
    if (const auto it = seen_.constFind(control); it != seen_.constEnd()) return *it;
    auto line = qobject_cast<QLineEdit *>(control);
    if (line && line->echoMode() != QLineEdit::Normal) return {};   // a password or key
    auto seen = std::make_shared<Seen>();
    seen->turn = turn_;
    seen->target = targetFor(control);
    seen->workspace = workspaceName();
    seen_.insert(control, seen);
    connect(control, &QObject::destroyed, connections_, [this, control] { seen_.remove(control); });
    if (auto menu = qobject_cast<QMenu *>(control)) attachMenu(menu);
    else if (Tutorial::TargetWatch::supports(control)) watchField(control, seen);
    else if (auto button = qobject_cast<QAbstractButton *>(control))
        connect(button, &QAbstractButton::clicked, connections_, [this, seen] { use(seen, {}); });
    return seen;
}

void RecordStage::watchField(QWidget *control, const SeenPtr &seen)
{
    const QPointer<QWidget> field = control;
    // A commit may rebuild the panel, with a new field of the same name.
    const auto current = [this, field, name = control->objectName()]() -> QWidget * {
        if (field) return field;
        return name.isEmpty() ? nullptr : shell_.findChild<QWidget *>(name);
    };
    seen->watch = new Tutorial::TargetWatch(control, current, [this, seen, field, current] {
        if (auto w = current()) use(seen, Tutorial::TargetWatch::shownValue(w));
        // The next change is measured from this one.
        QTimer::singleShot(0, this, [this, seen, field] {
            if (seen->watch) seen->watch->deleteLater();
            if (field && seen_.value(field) == seen) watchField(field, seen);
        });
    }, connections_);
}

void RecordStage::attachMenu(QMenu *menu)
{
    connect(menu, &QMenu::triggered, connections_, [this, menu](QAction *action) {
        if (!menu->actions().contains(action)) return;   // a menu further out says it too
        const auto seen = seen_.value(menu);
        if (!seen) return;
        seen->target = maker_.picker->targetOf(action);
        use(seen, action->isCheckable() ? action->isChecked() ? "on" : "off" : "");
    });
}

void RecordStage::use(const SeenPtr &seen, const QString &value)
{
    if (!recording_ || paused_ || !seen->fresh) return;   // code pressed it, not the author
    seen->fresh = false;
    const auto *e = Help::find(Tutorial::controlTarget(seen->target));
    if (e && (e->object.startsWith("learn") || e->object.startsWith("tutorial"))) return;
    RecordEvent v;
    v.kind = RecordEvent::Use;
    v.turn = seen->turn;
    v.workspace = seen->workspace;
    v.target = seen->target;
    v.value = value;
    add(v);
}

void RecordStage::colourBar()
{
    if (!bar_) return;
    const auto accent = qApp->palette().color(QPalette::Highlight);
    const auto css = QString("QToolBar { background: %1; } QLabel, QToolButton { color: %2; font-weight: bold; }").arg(accent.name(), Theme::readableOn(accent).name());
    if (bar_->styleSheet() != css) bar_->setStyleSheet(css);
}

bool RecordStage::eventFilter(QObject *object, QEvent *event)
{
    if (recording_ && object == bar_) {
        if (event->type() == QEvent::PaletteChange) colourBar();
        // A layout restored on leaving a workspace puts the bar at the end of a ribbon's row.
        if (event->type() == QEvent::Resize || event->type() == QEvent::Move)
            QMetaObject::invokeMethod(this, [this] { if (bar_ && !shell_.toolBarBreak(bar_)) shell_.insertToolBarBreak(bar_); }, Qt::QueuedConnection);
    }
    if (!recording_ || paused_) return false;
    const auto type = event->type();
    if (type == QEvent::Shortcut) {
        auto shortcut = static_cast<QShortcutEvent *>(event);
        if (auto button = qobject_cast<QAbstractButton *>(object)) gesture(button, true);
        else nextTurn(nullptr, false);
        auto action = qobject_cast<QAction *>(object);
        if (!action || !action->isEnabled() || shortcut->isAmbiguous()) return false;
        auto seen = std::make_shared<Seen>();
        seen->turn = turn_;
        seen->fresh = true;
        seen->workspace = workspaceName();
        seen->target = maker_.picker->targetOf(action);
        use(seen, action->isCheckable() ? action->isChecked() ? "off" : "on" : "");   // it is triggered after this
        return false;
    }
    if (!object->isWidgetType()) return false;
    auto widget = static_cast<QWidget *>(object);
    switch (type) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::KeyPress: {
        // An event a child did not want goes on to its parents.
        const auto time = static_cast<QInputEvent *>(event)->timestamp();
        if (time && time == lastTime_ && type == lastType_) break;
        lastTime_ = time;
        lastType_ = type;
        gesture(widget, type == QEvent::MouseButtonPress);
        const int key = type == QEvent::KeyPress ? static_cast<QKeyEvent *>(event)->key() : 0;
        if ((key == Qt::Key_Return || key == Qt::Key_Enter) && !own_ && qobject_cast<QDialog *>(widget->window()))
            for (auto b : widget->window()->findChildren<QPushButton *>())
                if (b->isDefault() && b->isEnabled() && b != control_)
                    if (const auto seen = attach(b)) {
                        seen->turn = turn_;
                        seen->fresh = true;
                        seen->workspace = workspaceName();
                    }
        break;
    }
    case QEvent::FocusOut:   // commits what was typed
        if (auto control = controlOf(widget); control && isField(control) && !own(control)) {
            if (!handling_) gesture(control, false);   // before the press that took the focus
            else if (!own_) {   // Tab, or a press that moves the focus itself, as a change of workspace does
                if (!control_) control_ = control;
                if (control == control_ || !seen_.value(control_)) mark(control, false);
            }
        }
        break;
    case QEvent::FocusIn:    // the value before it is changed
        if (auto control = controlOf(widget); control && isField(control) && !own(control)) attach(control);
        break;
    case QEvent::Show:
        if (auto menu = qobject_cast<QMenu *>(widget); menu && !own(menu)) attach(menu);
        break;
    default:
        break;
    }
    return false;
}

// ---- What Shell saw ----------------------------------------------------------

int RecordStage::actionStarts(const QString &id, const QString &title, const QString &origin)
{
    if (!live() || Recorder::ignored(origin)) return 0;
    RecordEvent v;
    v.kind = RecordEvent::Action;
    v.turn = turn_;
    v.workspace = workspaceName();
    if (const auto *e = Help::findByObject(id)) v.target = Tutorial::findTarget(e->id) ? e->id : "control:" + e->id;
    v.text = title;
    v.origin = origin;
    add(v);
    return turn_;
}

void RecordStage::actionRefused(int turn, const QString &title)
{
    if (!recording_ || !turn) return;
    RecordEvent v;
    v.kind = RecordEvent::Refused;
    v.turn = turn;
    v.text = title;
    add(v);
}

void RecordStage::commandSent(const QString &origin, const QString &command)
{
    if (!recording_) return;
    RecordEvent v;
    v.kind = RecordEvent::Command;
    v.turn = turn_;
    v.workspace = workspaceName();
    v.text = command;
    v.origin = live() ? origin : QString("System");   // so that its end is not taken for another's
    add(v);
}

void RecordStage::commandFinished(const QString &outcome)
{
    if (!recording_) return;
    RecordEvent v;
    v.kind = RecordEvent::Finished;
    v.text = outcome;
    add(v);
}

void RecordStage::designEdited(const QString &what)
{
    if (!live()) return;
    RecordEvent v;
    v.kind = RecordEvent::Edit;
    v.turn = turn_;
    v.workspace = "Design";
    v.text = what;
    if (control_ && Tutorial::TargetWatch::supports(control_))
        if (const auto seen = seen_.value(control_)) v.target = seen->target;
    add(v);
}

void RecordStage::workspaceShown(const QString &from, const QString &to)
{
    if (!live()) return;
    RecordEvent v;
    v.kind = RecordEvent::Workspace;
    v.turn = turn_;
    v.workspace = from;
    v.text = to;
    add(v);
}

} // namespace Learn

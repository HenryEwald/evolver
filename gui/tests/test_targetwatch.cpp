// When a tutorial step that waits for a new value counts one (target.changed).
// The focus events are sent by hand: on a real desktop the window system
// decides when, or whether, they come (FIX-478).
#include "unit.h"
#include "tutorial/targetwatch.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QEventLoop>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <utility>

using namespace Tutorial;

namespace {

void focus(QWidget *w, bool in, Qt::FocusReason reason = Qt::OtherFocusReason)
{
    QFocusEvent e(in ? QEvent::FocusIn : QEvent::FocusOut, reason);
    QCoreApplication::sendEvent(w, &e);
}

void key(QWidget *w, int code, const QString &text = QString())
{
    for (const auto type : {QEvent::KeyPress, QEvent::KeyRelease}) {
        QKeyEvent e(type, code, Qt::NoModifier, text);
        QCoreApplication::sendEvent(w, &e);
    }
}

struct Counted {
    QWidget *field;
    int count = 0;
    TargetWatch watch;
    explicit Counted(QWidget *w) : field(w), watch(w, [w] { return w; }, [this] { ++count; }, nullptr) {}
    // How often it counted since the last call.
    int after(int ms = 90)
    {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
        return std::exchange(count, 0);
    }
};

} // namespace

UNIT_SUITE(tutorialTargetWatch)
{
    // As RenamePreview::showPlan: the dialog fills its field without signals
    // after the step has started, and its closing takes the focus away.
    {
        QDialog dialog;
        auto *name = new QLineEdit(&dialog);
        Counted seen(name);
        { const QSignalBlocker quiet(name); name->setText("angle"); }
        focus(name, true);
        focus(name, false);
        u.check(seen.after() == 0, "a name the dialog filled in does not count when the field loses the focus");
        focus(name, true);
        key(name, Qt::Key_Return, "\r");
        u.check(seen.after() == 0, "nor when Enter is pressed on it");
        { const QSignalBlocker quiet(name); name->setText("beta"); }
        focus(name, true);
        focus(name, false, Qt::ActiveWindowFocusReason);
        u.check(seen.after() == 0, "nor when another window comes to the front, after the dialog was filled again");

        focus(name, true);
        name->selectAll();
        for (const QChar c : QString("theta")) key(name, c.toUpper().unicode(), c);
        focus(name, true);
        u.check(seen.after() == 0, "a name half typed does not count yet");
        focus(name, false, Qt::TabFocusReason);
        u.check(seen.after() == 1, "a typed name counts, also when the focus came twice");
    }
    {
        QDialog dialog;
        QSpinBox spin(&dialog);
        spin.setMaximum(100);
        Counted seen(&spin);
        { const QSignalBlocker quiet(&spin); spin.setValue(10); }
        focus(&spin, true);
        focus(&spin, false);
        u.check(seen.after() == 0, "a number set by code without signals does not count");
        focus(&spin, true);
        { const QSignalBlocker quiet(&spin); spin.stepUp(); }   // stands for an arrow
        focus(&spin, false, Qt::PopupFocusReason);
        focus(&spin, true, Qt::PopupFocusReason);
        focus(&spin, false, Qt::TabFocusReason);
        focus(&spin, true, Qt::BacktabFocusReason);   // back before it is judged
        u.check(seen.after() >= 1, "an arrow's change counts, whatever the focus does meanwhile");
    }
    {
        QDialog dialog;
        QComboBox combo(&dialog);
        combo.setEditable(true);
        Counted seen(&combo);
        { const QSignalBlocker quiet(combo.lineEdit()); combo.lineEdit()->setText("minimum"); }
        focus(combo.lineEdit(), true);
        focus(combo.lineEdit(), false);
        u.check(seen.after() == 0, "nor does a text that code set in an editable list");
    }
}

#include "tutorial/targetwatch.h"
#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QButtonGroup>
#include <QComboBox>
#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>

namespace Tutorial {

namespace {

// QAbstractSpinBox::lineEdit() is protected.
QLineEdit *lineOf(QWidget *w)
{
    if (auto *line = qobject_cast<QLineEdit *>(w)) return line;
    if (auto *combo = qobject_cast<QComboBox *>(w)) return combo->lineEdit();
    if (qobject_cast<QAbstractSpinBox *>(w)) return w->findChild<QLineEdit *>(QString(), Qt::FindDirectChildrenOnly);
    return nullptr;
}

QString valueOf(QWidget *w)
{
    if (auto *slider = qobject_cast<QSlider *>(w)) return QString::number(slider->value());
    auto *line = lineOf(w);
    return line ? line->text() : QString();
}

// "5" and "5.0" are the same number.
bool same(const QString &a, const QString &b)
{
    bool aNumber = false, bNumber = false;
    const double x = a.toDouble(&aNumber), y = b.toDouble(&bNumber);
    return aNumber && bNumber ? x == y : a.trimmed() == b.trimmed();
}

bool focused(QWidget *w)
{
    const QWidget *f = w->window()->focusWidget();
    return f && (f == w || w->isAncestorOf(f));
}

} // namespace

bool TargetWatch::supports(QWidget *w)
{
    if (auto *b = qobject_cast<QAbstractButton *>(w)) return b->isCheckable();
    return qobject_cast<QComboBox *>(w) || qobject_cast<QSlider *>(w) || lineOf(w);
}

QString TargetWatch::shownValue(QWidget *w)
{
    if (auto *b = qobject_cast<QAbstractButton *>(w)) return b->isChecked() ? "on" : "off";
    if (auto *combo = qobject_cast<QComboBox *>(w)) return combo->currentText();
    return valueOf(w);
}

TargetWatch::TargetWatch(QWidget *field, std::function<QWidget *()> current, std::function<void()> changed,
                         QObject *parent, const TargetWatch *before)
    : QObject(parent), field_(field), current_(std::move(current)), changed_(std::move(changed)), base_(valueOf(field))
{
    if (auto *line = lineOf(field); line && line->isModified() && before) base_ = before->base_;
    if (auto *b = qobject_cast<QAbstractButton *>(field)) {
        connect(b, &QAbstractButton::toggled, this, [this] { moved_ = true; });
        // A click on the chosen one of several exclusive buttons changes nothing.
        connect(b, &QAbstractButton::clicked, this, [this, b] {
            const bool exclusive = b->autoExclusive() || (b->group() && b->group()->exclusive());
            if (b->isCheckable() && (moved_ || !exclusive)) changed_();
        });
    } else if (auto *combo = qobject_cast<QComboBox *>(field)) {
        connect(combo, &QComboBox::currentIndexChanged, this, [this] { moved_ = true; });
        connect(combo, &QComboBox::activated, this, [this] { if (moved_) changed_(); });
        if (combo->lineEdit()) watchText(combo->lineEdit());
    } else if (auto *slider = qobject_cast<QSlider *>(field)) {
        connect(slider, &QSlider::sliderReleased, this, [this] { judge(0); });
        // The keyboard, the wheel and a click on the groove release nothing.
        // The signal comes before the value changes.
        connect(slider, &QSlider::actionTriggered, this, [this, slider] {
            if (slider->isSliderDown()) return;
            sliding_ = true;
            judge(0);
        });
        connect(slider, &QSlider::valueChanged, this, [this, slider] {
            if (!sliding_ && !slider->isSliderDown() && !focused(slider)) base_ = valueOf(slider);
        });
    } else if (auto *line = lineOf(field)) {
        watchText(line);
    }
}

void TargetWatch::watchText(QLineEdit *line)
{
    field_->installEventFilter(this);
    if (line != field_) line->installEventFilter(this);
    // setText clears isModified; typing sets it. A spin box's own arrows also
    // set the text, but only while the learner has the focus there.
    auto byCode = [this, line] {
        if (field_ && !line->isModified() && (line == field_ || !focused(field_))) base_ = valueOf(field_);
    };
    connect(line, &QLineEdit::textChanged, this, byCode);
    // A spin box blocks its line edit's signals while it sets the text.
    if (auto *whole = qobject_cast<QSpinBox *>(field_.data())) connect(whole, &QSpinBox::textChanged, this, byCode);
    if (auto *real = qobject_cast<QDoubleSpinBox *>(field_.data())) connect(real, &QDoubleSpinBox::textChanged, this, byCode);
    // A panel rebuild takes the focus from a half-typed field, which emits
    // editingFinished too: only Enter or leaving a visible field commits.
    auto finished = [this] {
        if (!committing_) return;
        committing_ = false;
        judge(50);
    };
    if (auto *spin = qobject_cast<QAbstractSpinBox *>(field_.data())) connect(spin, &QAbstractSpinBox::editingFinished, this, finished);
    else connect(line, &QLineEdit::editingFinished, this, finished);
}

bool TargetWatch::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(e)->key();
        committing_ = key == Qt::Key_Return || key == Qt::Key_Enter;
    } else if (e->type() == QEvent::FocusOut) {
        auto *w = qobject_cast<QWidget *>(o);
        // During a commit by Enter the rebuild's own FocusOut keeps the flag.
        if (w && w->isVisibleTo(w->window())) committing_ = true;
    } else if (e->type() == QEvent::FocusIn) {
        committing_ = false;
        // A value that code set with the signals blocked, as a dialog does that
        // fills its fields before it opens, is seen only here (FIX-478). Typed
        // text and a value still being judged keep the base.
        auto *line = lineOf(field_);
        if (line && !line->isModified() && !pending_) base_ = valueOf(field_);
    }
    return QObject::eventFilter(o, e);
}

// Later, so that a value the application refused has been put back.
void TargetWatch::judge(int afterMs)
{
    pending_ = true;
    QTimer::singleShot(afterMs, this, [this] {
        pending_ = sliding_ = false;
        QWidget *w = current_ ? current_() : nullptr;
        if (!w) w = field_;
        if (w && !same(valueOf(w), base_)) changed_();
    });
}

} // namespace Tutorial

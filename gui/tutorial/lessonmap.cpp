// Guided tutorials, overlay coach: the lesson map and the pill (see lessonmap.h).
#include "tutorial/lessonmap.h"
#include "tutorial/card.h"
#include "tutorial/coach.h"

#include <QApplication>
#include <QEasingCurve>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>
#include <QVariantAnimation>
#include <QVBoxLayout>

namespace Tutorial {

namespace {
QString rgba(const QColor &c)
{
    return QString("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}
QColor faded(QColor c, double a)
{
    c.setAlphaF(a);
    return c;
}
QString sheetStyle(const char *name, int radius)
{
    const QPalette p = qApp->palette();
    const QColor window = p.color(QPalette::Window);
    const QColor back = window.lightness() < 128 ? window.darker(115) : window.lighter(103);
    return QString("QFrame#%1 { background: %2; border: 1px solid %3; border-radius: %4px; }")
        .arg(name, rgba(back), rgba(faded(p.color(QPalette::Highlight), 0.55)))
        .arg(radius);
}
} // namespace

LessonMap::LessonMap(QWidget *window) : QFrame(window), window_(window)
{
    setObjectName("tutorialLessonMap");
    setAccessibleName("Lesson map");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(sheetStyle("tutorialLessonMap", 0));
    setFixedWidth(Width);
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    auto *head = new QHBoxLayout;
    head->setContentsMargins(16, 12, 10, 12);
    title_ = new QLabel;
    title_->setObjectName("tutorialMapTitle");
    QFont f = title_->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF() * 1.2);
    title_->setFont(f);
    title_->setWordWrap(true);
    head->addWidget(title_, 1);
    auto *close = new QToolButton;
    close->setObjectName("tutorialMapClose");
    close->setText(QString::fromUtf8("✕"));
    close->setToolTip("Close the lesson map (Esc)");
    close->setAccessibleName("Close the lesson map");
    close->setAutoRaise(true);
    connect(close, &QToolButton::clicked, this, [this] { this->close(); });
    head->addWidget(close);
    v->addLayout(head);
    auto *scroll = new QScrollArea;
    scroll->setObjectName("tutorialMapScroll");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *body = new QWidget;
    list_ = new QVBoxLayout(body);
    list_->setContentsMargins(0, 0, 0, 12);
    list_->setSpacing(0);
    scroll->setWidget(body);
    v->addWidget(scroll, 1);
    slide_ = new QVariantAnimation(this);
    slide_->setDuration(180);
    slide_->setEasingCurve(QEasingCurve::OutCubic);
    connect(slide_, &QVariantAnimation::valueChanged, this, [this](const QVariant &x) { move(x.toInt(), top_); });
    connect(slide_, &QVariantAnimation::finished, this, [this] {
        if (!open_) hide();
    });
    window->installEventFilter(this);
    hide();
}

void LessonMap::setRows(const QString &lessonTitle, const QList<Row> &rows)
{
    title_->setText(lessonTitle);
    rows_ = rows;
    while (auto *item = list_->takeAt(0)) {
        if (auto *w = item->widget()) w->deleteLater();
        delete item;
    }
    QString group;
    for (const auto &r : rows) {
        if (r.workspace != group) {
            group = r.workspace;
            auto *g = new QLabel(group.toUpper());
            g->setObjectName("tutorialMapGroup_" + group);
            g->setProperty("mutedText", true);
            g->setContentsMargins(16, 10, 16, 2);
            list_->addWidget(g);
        }
        const QString state = r.state.isEmpty() ? QString() : "  ·  " + r.state;
        auto *b = new QPushButton(QString("%1  %2  %3%4").arg(r.index + 1, 2).arg(Card::kindIcon(r.kind), r.title, state));
        b->setObjectName(QString("tutorialMapRow_%1").arg(r.index));
        b->setFlat(true);
        b->setCheckable(true);
        b->setChecked(r.current);
        b->setEnabled(r.reachable);
        b->setAccessibleName(QString("Step %1, %2%3").arg(r.index + 1).arg(r.title, state));
        b->setStyleSheet("text-align: left; padding: 6px 16px;");
        const int index = r.index;
        connect(b, &QPushButton::clicked, this, [this, index] {
            close();
            if (onRow) onRow(index);
        });
        list_->addWidget(b);
    }
    list_->addStretch(1);
}

void LessonMap::place()
{
    const int h = qMax(120, window_->height() - top_);
    resize(Width, h);
    if (slide_->state() != QAbstractAnimation::Running) move(open_ ? window_->width() - Width : window_->width(), top_);
}

void LessonMap::open(int top)
{
    top_ = top;
    open_ = true;
    place();
    show();
    raise();
    slide_->stop();
    if (Coach::reduceMotion()) move(window_->width() - Width, top_);
    else {
        slide_->setStartValue(window_->width());
        slide_->setEndValue(window_->width() - Width);
        slide_->start();
    }
    // The current row takes focus, so Up, Down and Enter work at once.
    for (auto *b : findChildren<QPushButton *>())
        if (b->isChecked()) { b->setFocus(Qt::OtherFocusReason); break; }
}

void LessonMap::close()
{
    if (!open_) return;
    open_ = false;
    slide_->stop();
    if (Coach::reduceMotion() || !isVisible()) hide();
    else {
        slide_->setStartValue(x());
        slide_->setEndValue(window_->width());
        slide_->start();
    }
    if (onClosed) onClosed();
}

void LessonMap::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape) {
        close();
        e->accept();
        return;
    }
    QFrame::keyPressEvent(e);
}

bool LessonMap::eventFilter(QObject *o, QEvent *e)
{
    if (o == window_ && e->type() == QEvent::Resize && isVisible()) place();
    return QFrame::eventFilter(o, e);
}

Pill::Pill(QWidget *window) : QFrame(window), window_(window)
{
    setObjectName("tutorialPill");
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet(sheetStyle("tutorialPill", 18));
    auto *h = new QHBoxLayout(this);
    h->setContentsMargins(16, 6, 8, 6);
    h->setSpacing(12);
    text_ = new QLabel;
    text_->setObjectName("tutorialPillText");
    h->addWidget(text_);
    action_ = new QPushButton;
    action_->setObjectName("tutorialPillAction");
    h->addWidget(action_);
    connect(action_, &QPushButton::clicked, this, [this] {
        if (onAction) onAction();
    });
    window->installEventFilter(this);
    hide();
}

void Pill::present(const QString &text, const QString &action, bool stop)
{
    text_->setText(text);
    action_->setText(action);
    action_->setAccessibleName(action);
    setAccessibleName(text);
    const QColor accent = qApp->palette().color(QPalette::Highlight);
    action_->setStyleSheet(stop ? QString()
                                : QString("QPushButton { color: white; font-weight: bold; border: none; border-radius: 12px;"
                                          " padding: 5px 14px; background: %1; }").arg(rgba(accent)));
    adjustSize();
    place();
    show();
    raise();
}

QString Pill::text() const
{
    return isVisible() ? text_->text() : QString();
}

void Pill::place()
{
    move(window_->width() - width() - 18, window_->height() - height() - 18);
}

bool Pill::eventFilter(QObject *o, QEvent *e)
{
    if (o == window_ && e->type() == QEvent::Resize && isVisible()) place();
    return QFrame::eventFilter(o, e);
}

} // namespace Tutorial

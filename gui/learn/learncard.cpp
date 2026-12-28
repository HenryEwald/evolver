#include "learn/learncard.h"
#include "help/controlhelp.h"
#include "learn/levelbadge.h"
#include "learn/progress.h"
#include "theme.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

namespace Learn {

namespace {
void drawPanel(QPainter &g, const QRect &rect, const QColor &border, qreal pen, const QColor &fill)
{
    g.setPen(QPen(border, pen));
    g.setBrush(fill);
    g.drawRoundedRect(QRectF(rect).adjusted(pen / 2, pen / 2, -pen / 2, -pen / 2), 6, 6);
}

bool isEnter(const QKeyEvent *e) { return e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter; }
}

Card::Card(const QString &icon, const QString &title, const QString &text, QWidget *parent, int iconSize)
    : QAbstractButton(parent), iconName_(icon)
{
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    setAccessibleName(title);
    setAccessibleDescription(text);
    QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);

    column_ = new QVBoxLayout(this);
    column_->setContentsMargins(12, 10, 12, 10);
    column_->setSpacing(4);
    head_ = new QHBoxLayout;
    head_->setSpacing(6);
    icon_ = new QLabel;
    icon_->setFixedSize(iconSize, iconSize);
    head_->addWidget(icon_, 0, Qt::AlignTop);
    head_->addStretch();
    column_->addLayout(head_);
    auto name = new QLabel(title);
    name->setTextFormat(Qt::PlainText);
    name->setWordWrap(true);
    QFont f = name->font();
    f.setBold(true);
    name->setFont(f);
    column_->addWidget(name);
    auto line = muted(text);
    line->setWordWrap(true);
    column_->addWidget(line);
    column_->addStretch();
    recolour();
}

QSize Card::sizeHint() const { return column_->sizeHint(); }
QSize Card::minimumSizeHint() const { return column_->minimumSize(); }

QLabel *Card::muted(const QString &text)
{
    auto label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    muted_ << label;
    return label;
}

void Card::recolour()
{
    const int size = icon_->width();
    icon_->setPixmap(size > IconSize ? Theme::drawing(iconName_, size, devicePixelRatioF())
                                     : Theme::icon(iconName_).pixmap(QSize(size, size), devicePixelRatioF()));
    // A palette on the label would lose to the application's style sheet.
    const QString rule = "color: " + Theme::tokens(Theme::current()).mutedText.name() + ";";
    for (auto label : std::as_const(muted_))
        if (label->styleSheet() != rule) label->setStyleSheet(rule);
}

void Card::changeEvent(QEvent *event)
{
    QAbstractButton::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && icon_) recolour();
}

void Card::keyPressEvent(QKeyEvent *event)
{
    if (isEnter(event)) {
        if (!event->isAutoRepeat()) click();
        event->accept();
        return;
    }
    QAbstractButton::keyPressEvent(event);
}

void Card::paintEvent(QPaintEvent *)
{
    const auto &t = Theme::tokens(Theme::current());
    QPainter g(this);
    g.setRenderHint(QPainter::Antialiasing);
    const bool focus = hasFocus();
    drawPanel(g, rect(), focus || underMouse() ? t.accent : t.border, focus ? 2 : 1,
              isDown() ? t.hover : underMouse() ? t.raised : t.panel);
}

void Panel::paintEvent(QPaintEvent *)
{
    const auto &t = Theme::tokens(Theme::current());
    QPainter g(this);
    g.setRenderHint(QPainter::Antialiasing);
    drawPanel(g, rect(), t.border, 1, t.panel);
}

QStringList facts(const Entry &e)
{
    QStringList list;
    if (!e.workspace.isEmpty()) list << e.workspace;
    if (e.minutes > 0) list << QString("%1 min").arg(e.minutes);
    return list;
}

LessonCard::LessonCard(const Entry &entry, QWidget *parent, int iconSize)
    : Card(entry.icon.isEmpty() ? QString("graduation-cap") : entry.icon, entry.title, entry.summary, parent, iconSize), entry_(entry)
{
    setObjectName("learnCard_" + entry.id);
    setProperty(Help::HelpObjectProperty, "learnCard");
    state_ = new QLabel;
    state_->setObjectName("learnCardState");
    state_->setTextFormat(Qt::PlainText);
    head_->addWidget(state_, 0, Qt::AlignTop);
    auto row = new QHBoxLayout;
    row->setContentsMargins(0, 4, 0, 0);
    if (levelNumber(entry.level)) row->addWidget(new LevelBadge(entry.level));
    row->addStretch();
    row->addWidget(muted(facts(entry).join(QString::fromUtf8(" · "))));
    column_->addLayout(row);
    recolour();
    refresh();
}

QString LessonCard::stateText() const { return state_->text(); }

void LessonCard::refresh()
{
    const int step = resumeStep(entry_, progress());
    const QString text = step >= 0 ? QString("Step %1 of %2").arg(step + 1).arg(entry_.steps)
                         : progress().state(entry_.id) == Progress::State::Finished ? QString("Finished") : QString();
    state_->setText(text);
    QStringList said = {entry_.summary};
    if (const int level = levelNumber(entry_.level)) said << levelWord(level);
    said << facts(entry_);
    if (!text.isEmpty()) said << text;
    setAccessibleDescription(said.join(". "));
}

CardGrid::CardGrid(int minCard) : minCard_(minCard) { setContentsMargins(0, 0, 0, 0); }

CardGrid::~CardGrid() { qDeleteAll(items_); }

int CardGrid::columnsFor(int width, int minCard) { return qBound(2, (width + Gap) / (minCard + Gap), 4); }

QLayoutItem *CardGrid::takeAt(int index)
{
    return index >= 0 && index < items_.size() ? items_.takeAt(index) : nullptr;
}

void CardGrid::setGeometry(const QRect &rect)
{
    QLayout::setGeometry(rect);
    arrange(rect, true);
}

QSize CardGrid::minimumSize() const
{
    QSize one;
    for (const auto *item : items_) one = one.expandedTo(item->minimumSize());
    return QSize(2 * one.width() + Gap, one.height());
}

int CardGrid::arrange(const QRect &rect, bool apply) const
{
    QList<QLayoutItem *> shown;
    for (auto *item : items_)
        if (!item->isEmpty()) shown << item;
    if (shown.isEmpty()) return 0;
    const int columns = columnsFor(rect.width(), minCard_), width = (rect.width() - (columns - 1) * Gap) / columns;
    int y = rect.y();
    for (int first = 0; first < shown.size(); first += columns) {
        const int last = qMin(first + columns, int(shown.size()));
        int height = 0;
        for (int i = first; i < last; ++i)
            height = qMax(height, shown[i]->hasHeightForWidth() ? shown[i]->heightForWidth(width) : shown[i]->sizeHint().height());
        if (apply)
            for (int i = first; i < last; ++i)
                shown[i]->setGeometry(QRect(rect.x() + (i - first) * (width + Gap), y, width, height));
        y += height + Gap;
    }
    return y - Gap - rect.y();
}

EnterButton::EnterButton(const QString &text, QWidget *parent) : QPushButton(text, parent) { setAutoDefault(false); }

void EnterButton::keyPressEvent(QKeyEvent *event)
{
    if (isEnter(event)) {
        if (!event->isAutoRepeat()) click();
        event->accept();
        return;
    }
    QPushButton::keyPressEvent(event);
}

} // namespace Learn

#include "learn/learncard.h"
#include "help/controlhelp.h"
#include "learn/levelbadge.h"
#include "learn/progress.h"
#include "theme.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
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

Card::Card(QWidget *parent) : QAbstractButton(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
}

Card::Card(const QString &icon, const QString &title, const QString &text, QWidget *parent, int iconSize) : Card(parent)
{
    iconName_ = icon;
    setAccessibleName(title);
    setAccessibleDescription(text);
    if (iconSize > IconSize) {
        auto outer = new QVBoxLayout(this);
        outer->setContentsMargins(2, 2, 2, 0);   // inside the border, also the wider one of the focus
        outer->setSpacing(0);
        outer->addWidget(new Picture(icon, true));
        column_ = new QVBoxLayout;
        outer->addLayout(column_, 1);
    } else {
        column_ = new QVBoxLayout(this);
        head_ = new QHBoxLayout;
        head_->setSpacing(6);
        icon_ = new QLabel;
        icon_->setFixedSize(iconSize, iconSize);
        head_->addWidget(icon_, 0, Qt::AlignTop);
        head_->addStretch();
        column_->addLayout(head_);
    }
    column_->setContentsMargins(12, 10, 12, 10);
    column_->setSpacing(4);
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

QSize Card::sizeHint() const { return layout()->sizeHint(); }
QSize Card::minimumSizeHint() const { return layout()->minimumSize(); }

QLabel *Card::muted(const QString &text)
{
    auto label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    muted_ << label;
    return label;
}

void Card::recolour()
{
    if (icon_) {
        icon_->setPixmap(Theme::icon(iconName_).pixmap(icon_->size(), devicePixelRatioF()));
    }
    // A palette on the label would lose to the application's style sheet.
    const QString rule = "color: " + Theme::tokens(Theme::current()).mutedText.name() + ";";
    for (auto label : std::as_const(muted_))
        if (label->styleSheet() != rule) label->setStyleSheet(rule);
}

void Card::changeEvent(QEvent *event)
{
    QAbstractButton::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && layout()) recolour();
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

Picture::Picture(const QString &icon, bool top, QWidget *parent) : QLabel(parent), icon_(icon), top_(top)
{
    setAlignment(Qt::AlignCenter);
    setFixedHeight(Card::DrawingSize + 20);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    redraw();
}

void Picture::redraw() { setPixmap(Theme::drawing(icon_, Card::DrawingSize, devicePixelRatioF())); }

void Picture::changeEvent(QEvent *event)
{
    QLabel::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) redraw();
}

void Picture::paintEvent(QPaintEvent *event)
{
    const auto &t = Theme::tokens(Theme::current());
    {
        QPainter g(this);
        g.setRenderHint(QPainter::Antialiasing);
        QLinearGradient sky(0, 0, 0, height());
        sky.setColorAt(0, t.viewportTop);
        sky.setColorAt(1, t.viewportBottom);
        QPainterPath path;
        path.addRoundedRect(QRectF(0, 0, width(), height() + (top_ ? 8 : 0)), 5, 5);
        g.setClipRect(rect());
        g.fillPath(path, sky);
        if (top_) g.fillRect(QRect(0, height() - 1, width(), 1), t.border);
    }
    QLabel::paintEvent(event);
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

QString progressText(const Entry &e)
{
    const int step = resumeStep(e, progress());
    if (step >= 0) return QString("Step %1 of %2").arg(step + 1).arg(e.steps);
    return progress().state(e.id) == Progress::State::Finished ? QString("Finished") : QString();
}

LessonCard::LessonCard(const Entry &entry, QWidget *parent, int iconSize)
    : Card(entry.icon.isEmpty() ? QString("graduation-cap") : entry.icon, entry.title, entry.summary, parent, iconSize), entry_(entry)
{
    setObjectName("learnCard_" + entry.id);
    setProperty(Help::HelpObjectProperty, "learnCard");
    state_ = new QLabel;
    state_->setObjectName("learnCardState");
    state_->setTextFormat(Qt::PlainText);
    if (head_) head_->addWidget(state_, 0, Qt::AlignTop);
    auto row = new QHBoxLayout;
    row->setContentsMargins(0, 4, 0, 0);
    if (levelNumber(entry.level)) row->addWidget(new LevelBadge(entry.level));
    row->addStretch();
    if (!head_) row->addWidget(state_);
    row->addWidget(muted(facts(entry).join(QString::fromUtf8(" · "))));
    column_->addLayout(row);
    recolour();
    refresh();
}

QString LessonCard::stateText() const { return state_->text(); }

void LessonCard::refresh()
{
    const QString text = progressText(entry_);
    state_->setText(text);
    state_->setVisible(!text.isEmpty());
    QStringList said = {entry_.summary};
    if (const int level = levelNumber(entry_.level)) said << levelWord(level);
    said << facts(entry_);
    if (!text.isEmpty()) said << text;
    setAccessibleDescription(said.join(". "));
}

LessonRow::LessonRow(const Entry &entry, const QStringList &facts, QWidget *parent) : Card(parent), entry_(entry), facts_(facts)
{
    setObjectName("learnCard_" + entry.id);
    setProperty(Help::HelpObjectProperty, "learnCard");
    setAccessibleName(entry.title);
    auto row = new QHBoxLayout(this);
    row->setContentsMargins(12, 8, 12, 8);
    row->setSpacing(12);
    auto text = new QVBoxLayout;
    text->setSpacing(2);
    auto title = new QLabel(entry.title);
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    QFont f = title->font();
    f.setBold(true);
    title->setFont(f);
    text->addWidget(title);
    auto line = muted(entry.summary);
    line->setWordWrap(true);
    text->addWidget(line);
    row->addLayout(text, 1);
    state_ = new QLabel;
    state_->setObjectName("learnCardState");
    state_->setTextFormat(Qt::PlainText);
    row->addWidget(state_);
    auto about = new QVBoxLayout;
    about->setSpacing(2);
    about->addStrut(150);   // so the levels of a list stand under each other
    if (levelNumber(entry.level)) about->addWidget(new LevelBadge(entry.level), 0, Qt::AlignLeft);
    about->addWidget(muted(facts.join(QString::fromUtf8(" · "))));
    row->addLayout(about);
    recolour();
    refresh();
}

QString LessonRow::stateText() const { return state_->text(); }

void LessonRow::refresh()
{
    const QString text = progressText(entry_);
    state_->setText(text);
    state_->setVisible(!text.isEmpty());
    QStringList said = {entry_.summary};
    if (const int level = levelNumber(entry_.level)) said << levelWord(level);
    said << facts_;
    if (!text.isEmpty()) said << text;
    setAccessibleDescription(said.join(". "));
}

PathStep::PathStep(const Entry &entry, int number, int count, QWidget *parent)
    : Card(parent), entry_(entry), number_(number), count_(count)
{
    setObjectName("learnCard_" + entry.id);
    setProperty(Help::HelpObjectProperty, "learnCard");
    setAccessibleName(entry.title);
    setToolTip(entry.summary);
    setMaximumWidth(240);
    auto column = new QVBoxLayout(this);
    column->setContentsMargins(Left, Top + Marker + 6, 8, 6);
    column->setSpacing(3);
    title_ = new QLabel(entry.title);
    title_->setTextFormat(Qt::PlainText);
    title_->setWordWrap(true);
    column->addWidget(title_);
    state_ = muted({});
    state_->setObjectName("learnCardState");
    column->addWidget(state_);
    column->addStretch();
    auto row = new QHBoxLayout;
    row->setSpacing(6);
    if (levelNumber(entry.level)) {
        auto level = new LevelBadge(entry.level);
        level->setCompact(true);
        row->addWidget(level);
    }
    if (entry.minutes > 0) row->addWidget(muted(QString("%1 min").arg(entry.minutes)));
    row->addStretch();
    column->addLayout(row);
    recolour();
    refresh(Mark::Open, false);
}

QString PathStep::stateText() const { return state_->text(); }

void PathStep::refresh(Mark mark, bool joined)
{
    mark_ = mark;
    joined_ = joined;
    QString text = progressText(entry_);
    if (text.isEmpty() && mark == Mark::Next) text = "Next";
    state_->setText(text);
    // A font set after the first show would lose to the application's style sheet.
    title_->setStyleSheet(mark == Mark::Next ? "font-weight: bold;" : "font-weight: normal;");
    QStringList said = {QString("Tutorial %1 of %2").arg(number_).arg(count_), entry_.summary};
    if (const int level = levelNumber(entry_.level)) said << levelWord(level);
    said << facts(entry_);
    if (mark == Mark::Next && text != "Next") said << "Next";
    if (!text.isEmpty()) said << text;
    setAccessibleDescription(said.join(". "));
    update();
}

void PathStep::paintEvent(QPaintEvent *)
{
    const auto &t = Theme::tokens(Theme::current());
    QPainter g(this);
    g.setRenderHint(QPainter::Antialiasing);
    if (hasFocus() || underMouse())
        drawPanel(g, rect(), hasFocus() ? t.accent : t.border, hasFocus() ? 2 : 1, isDown() ? t.hover : t.raised);
    const QRect circle(Left, Top, Marker, Marker);
    const int y = circle.center().y();
    const bool finished = mark_ == Mark::Finished;
    if (number_ > 1) g.fillRect(QRect(QPoint(0, y), QPoint(circle.left() - 1, y + 1)), joined_ ? t.finish : t.border);
    if (number_ < count_) g.fillRect(QRect(QPoint(circle.right() + 1, y), QPoint(width() - 1, y + 1)), finished ? t.finish : t.border);
    const QColor fill = finished ? t.finish : mark_ == Mark::Next ? t.accent : t.panel;
    g.setPen(QPen(mark_ == Mark::Open ? t.border : fill, 2));
    g.setBrush(fill);
    g.drawEllipse(QRectF(circle).adjusted(1, 1, -1, -1));
    if (finished) {
        const int in = 5;
        g.drawPixmap(circle.adjusted(in, in, -in, -in),
                     Theme::icon("check", Theme::readableOn(fill)).pixmap(QSize(Marker - 2 * in, Marker - 2 * in), devicePixelRatioF()));
    } else {
        QFont f = font();
        f.setBold(mark_ == Mark::Next);
        g.setFont(f);
        g.setPen(mark_ == Mark::Next ? Theme::readableOn(fill) : t.mutedText);
        g.drawText(circle, Qt::AlignCenter, QString::number(number_));
    }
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

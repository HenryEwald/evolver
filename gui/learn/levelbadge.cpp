#include "learn/levelbadge.h"
#include "theme.h"
#include "tutorial/lesson.h"

#include <QPainter>
#include <QStyle>

namespace Learn {

namespace {
constexpr int BarsWidth = 15, BarsHeight = 14, Gap = 5;
const QRectF bars[] = {{0.5, 9, 4, 4.5}, {5.5, 5.5, 4, 8}, {10.5, 1, 4, 12.5}};
}

int levelNumber(const QString &level) { return int(Tutorial::levelNames().indexOf(level)) + 1; }

QString levelWord(int number)
{
    return QStringList{"", "Basic", "Intermediate", "Advanced"}.value(number);
}

QString levelMeaning(int number)
{
    return QStringList{"", "No earlier knowledge needed.", "You can run a model and read its energy.",
                       "You know the theory, or can read a datafile."}.value(number);
}

LevelBadge::LevelBadge(const QString &level, QWidget *parent) : QLabel(parent)
{
    setObjectName("levelBadge");
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setLevel(level);
}

void LevelBadge::setLevel(const QString &level)
{
    level_ = levelNumber(level);
    refresh();
}

void LevelBadge::setCompact(bool compact)
{
    compact_ = compact;
    refresh();
}

void LevelBadge::refresh()
{
    const QString word = levelWord(level_), meaning = levelMeaning(level_);
    setAccessibleName(word);
    setAccessibleDescription(meaning);
    setToolTip(compact_ && level_ ? word + ": " + meaning : meaning);
    updateGeometry();
    update();
}

QSize LevelBadge::sizeHint() const
{
    if (!level_) return QSize(0, 0);
    if (compact_) return QSize(BarsWidth, BarsHeight);
    const auto metrics = fontMetrics();
    return QSize(BarsWidth + Gap + metrics.horizontalAdvance(levelWord(level_)) + 1, qMax(BarsHeight, metrics.height()));
}

void LevelBadge::paintEvent(QPaintEvent *)
{
    if (!level_) return;
    // Read here, so a live theme switch needs no call.
    const auto &t = Theme::tokens(Theme::current());
    const QColor ink = level_ == 1 ? t.level1 : level_ == 2 ? t.level2 : t.level3;
    QPainter g(this);
    g.setRenderHint(QPainter::Antialiasing);
    const QRect place = QStyle::visualRect(layoutDirection(), rect(),
                                           QRect(0, (height() - BarsHeight) / 2, BarsWidth, BarsHeight));
    QColor hollow = ink;
    hollow.setAlphaF(0.6f);
    for (int i = 0; i < 3; ++i) {
        const QRectF bar = bars[i].translated(place.topLeft());
        const bool filled = i < level_;
        g.setPen(filled ? QPen(Qt::NoPen) : QPen(hollow, 1));
        g.setBrush(filled ? QBrush(ink) : QBrush(Qt::NoBrush));
        if (filled) g.drawRoundedRect(bar, 1, 1);
        else g.drawRoundedRect(bar.adjusted(0.5, 0.5, -0.5, -0.5), 0.6, 0.6);
    }
    if (compact_) return;
    g.setPen(ink);
    const QRect word = QStyle::visualRect(layoutDirection(), rect(), rect().adjusted(BarsWidth + Gap, 0, 0, 0));
    g.drawText(word, int(QStyle::visualAlignment(layoutDirection(), Qt::AlignLeft) | Qt::AlignVCenter), levelWord(level_));
}

} // namespace Learn

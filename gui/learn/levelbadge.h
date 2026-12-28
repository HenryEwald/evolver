#pragma once
// D-297 Task 11: a lesson's level as rising bars and a word. The word is
// always there: drawn, or in the tooltip and accessible name when compact.
#include <QIcon>
#include <QLabel>

namespace Learn {

// 1, 2 or 3 for a lesson's `level` ("basic", "intermediate", "advanced"); 0 for none.
int levelNumber(const QString &level);
QString levelWord(int number);      // "Basic"
QString levelMeaning(int number);   // "No earlier knowledge needed."

// The bars alone, in the current theme's colour, for a button's icon.
// LevelIcon leaves room at the right, because a button puts its text close.
constexpr QSize LevelBars(15, 14), LevelIcon(19, 14);
QIcon levelIcon(int number);

// A QLabel for its accessible role; it draws itself and has no text(). With no
// level (a lesson without one) it is empty and takes no room.
class LevelBadge : public QLabel {
public:
    explicit LevelBadge(const QString &level = {}, QWidget *parent = nullptr);
    void setLevel(const QString &level);
    int level() const { return level_; }
    void setCompact(bool compact);      // bars only
    bool isCompact() const { return compact_; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    void refresh();
    int level_ = 0;
    bool compact_ = false;
};

} // namespace Learn

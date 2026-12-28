#pragma once
// D-297 Task 13: the cards of the Learn window, and the grid that holds them.
#include "learn/index.h"

#include <QAbstractButton>
#include <QLayout>
#include <QLabel>
#include <QPushButton>

class QHBoxLayout;
class QVBoxLayout;

namespace Learn {

// A button drawn as a panel that shows an icon, a title and a line of text.
// Enter works like Space and a click, also inside a dialog.
class Card : public QAbstractButton
{
public:
    static constexpr int IconSize = 20, DrawingSize = 56;
    Card(const QString &icon, const QString &title, const QString &text, QWidget *parent = nullptr, int iconSize = IconSize);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    explicit Card(QWidget *parent);   // no contents: the subclass makes the layout
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void changeEvent(QEvent *) override;
    // Adds a label that keeps the muted text colour in both themes.
    QLabel *muted(const QString &text);
    void recolour();

    QHBoxLayout *head_ = nullptr;     // the icon, then what a subclass adds at the right; none under a drawing
    QVBoxLayout *column_ = nullptr;   // head, title, text, then a stretch

private:
    QString iconName_;
    QLabel *icon_ = nullptr;
    QList<QLabel *> muted_;
};

// The drawing of a problem's shape on the viewport's background.
class Picture : public QLabel
{
public:
    // `top`: only the upper corners are round, for the head of a card.
    explicit Picture(const QString &icon, bool top = false, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *) override;
    void changeEvent(QEvent *) override;

private:
    void redraw();
    QString icon_;
    bool top_;
};

// The same surface without the button, for a panel that holds controls.
class Panel : public QWidget
{
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *) override;
};

// A tutorial: `learnCard_<id>`. refresh() reads its state from progress().
class LessonCard : public Card
{
public:
    // With DrawingSize the entry's icon is a drawing of the problem's shape.
    explicit LessonCard(const Entry &entry, QWidget *parent = nullptr, int iconSize = IconSize);
    void refresh();
    QString lessonId() const { return entry_.id; }
    QString stateText() const;   // "", "Step 3 of 7" or "Finished"

private:
    Entry entry_;
    QLabel *state_ = nullptr;
};

// "Evolve", "8 min": the parts that a tutorial has.
QStringList facts(const Entry &);

// "", "Step 3 of 7" or "Finished", from progress().
QString progressText(const Entry &);

// A tutorial as a full-width row, for lists that are read by title:
// `learnCard_<id>`. The level and `facts` stand at the right.
class LessonRow : public Card
{
public:
    LessonRow(const Entry &entry, const QStringList &facts, QWidget *parent = nullptr);
    void refresh();
    QString lessonId() const { return entry_.id; }
    QString stateText() const;

private:
    Entry entry_;
    QStringList facts_;
    QLabel *state_ = nullptr;
};

// One tutorial of a topic's path: a numbered marker joined to its neighbours,
// ticked when finished and filled when it is the next one. `learnCard_<id>`.
class PathStep : public Card
{
public:
    enum class Mark { Open, Next, Finished };
    PathStep(const Entry &entry, int number, int count, QWidget *parent = nullptr);
    // `joined`: the step before it is finished, so the line from it is green.
    void refresh(Mark mark, bool joined);
    QString lessonId() const { return entry_.id; }
    QString stateText() const;   // progressText, or "Next"
    Mark mark() const { return mark_; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    static constexpr int Marker = 24, Left = 6, Top = 6;
    Entry entry_;
    int number_, count_;
    Mark mark_ = Mark::Open;
    bool joined_ = false;
    QLabel *title_ = nullptr, *state_ = nullptr;
};

// Equal columns, from two to four, as many as fit at `minCard` pixels each.
// Every card of a row is as tall as the tallest one.
class CardGrid : public QLayout
{
public:
    explicit CardGrid(int minCard = MinCard);
    ~CardGrid() override;
    static constexpr int MinCard = 250, WideCard = 300, Gap = 10;
    static int columnsFor(int width, int minCard = MinCard);
    void addItem(QLayoutItem *item) override { items_ << item; invalidate(); }
    int count() const override { return int(items_.size()); }
    QLayoutItem *itemAt(int index) const override { return items_.value(index); }
    QLayoutItem *takeAt(int index) override;
    Qt::Orientations expandingDirections() const override { return Qt::Horizontal; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return arrange(QRect(0, 0, width, 0), false); }
    void setGeometry(const QRect &rect) override;
    QSize sizeHint() const override { return minimumSize(); }
    QSize minimumSize() const override;

private:
    int arrange(const QRect &rect, bool apply) const;
    QList<QLayoutItem *> items_;
    int minCard_;
};

// A push button that Enter works on without being a dialog's default button,
// so Enter in the search field never presses it.
class EnterButton : public QPushButton
{
public:
    explicit EnterButton(const QString &text, QWidget *parent = nullptr);

protected:
    void keyPressEvent(QKeyEvent *) override;
};

} // namespace Learn

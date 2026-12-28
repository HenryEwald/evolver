#pragma once
// D-297 Task 13: the contents of the Learn window's pages.
#include "learn/index.h"

#include <QWidget>
#include <functional>

class QButtonGroup;
class QLabel;
class QProgressBar;
class QVBoxLayout;

namespace Learn {

class CardGrid;

// Continue, Start here, four ways in and Next for you.
class HomePage : public QWidget
{
public:
    explicit HomePage(QWidget *parent = nullptr);
    void refresh();   // reads progress(); the window calls it when that changes and when it opens

    std::function<void(const QString &lessonId)> chosen;   // a card, or Continue
    std::function<void(const QString &page)> showPage;     // a way in

private:
    void addCard(CardGrid *grid, const Entry &entry);

    QVBoxLayout *column_ = nullptr;
    QWidget *continue_ = nullptr, *next_ = nullptr;
    QLabel *continueTitle_ = nullptr, *continueNote_ = nullptr;
    class LevelBadge *continueLevel_ = nullptr;
    QProgressBar *continueBar_ = nullptr;
    CardGrid *nextGrid_ = nullptr;
    QString continueId_, nextId_;
};

// Tools or Problems: the category's tutorials in sections by group, filtered by
// level and, for Tools, by workspace. The filters last as long as the window.
class CatalogPage : public QWidget
{
public:
    explicit CatalogPage(const QString &category, QWidget *parent = nullptr);
    void refresh();   // as HomePage::refresh

    std::function<void(const QString &lessonId)> chosen;
    std::function<void()> findControl;   // the way to the quick guides

protected:
    void changeEvent(QEvent *event) override;

private:
    struct Section { QWidget *box; QLabel *count; QList<QPair<const Entry *, class LessonCard *>> cards; };
    QButtonGroup *addFilter(const QString &name, const QString &label, const QStringList &values, const QStringList &texts);
    void applyFilters();
    void clearFilters();
    void recolour();

    QLayout *filters_ = nullptr;
    QButtonGroup *workspace_ = nullptr, *level_ = nullptr;   // workspace_ is null on Problems
    QList<Section> sections_;
    QWidget *none_ = nullptr;
};

} // namespace Learn

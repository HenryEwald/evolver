#pragma once
// D-297 Task 13: the contents of the Learn window's pages.
#include "learn/index.h"

#include <QWidget>
#include <functional>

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
    QLabel *heading(const QString &text);
    void addCard(CardGrid *grid, const Entry &entry);

    QVBoxLayout *column_ = nullptr;
    QWidget *continue_ = nullptr, *next_ = nullptr;
    QLabel *continueTitle_ = nullptr, *continueNote_ = nullptr;
    class LevelBadge *continueLevel_ = nullptr;
    QProgressBar *continueBar_ = nullptr;
    CardGrid *nextGrid_ = nullptr;
    QString continueId_, nextId_;
};

} // namespace Learn

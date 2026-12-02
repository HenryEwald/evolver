#pragma once
// Guided tutorials, milestone 5: the author catalog (Help > Tutorials >
// Author catalog). Lists the target ids with their control names and owning
// workspace, the outcome events and the checker types, straight from the
// loader's catalog (lesson.cpp), the same source the shipped schema is
// generated from.
#include <QDialog>

class QLineEdit;
class QTableWidget;
class QTabWidget;

namespace Tutorial {

class CatalogView : public QDialog
{
public:
    explicit CatalogView(QWidget *parent = nullptr);
    QTableWidget *targetsTable() const { return targets_; }
    QTableWidget *eventsTable() const { return events_; }
    QTableWidget *checkersTable() const { return checkers_; }
    QTabWidget *tabs() const { return tabs_; }
    void filter(const QString &text);

private:
    QTabWidget *tabs_ = nullptr;
    QLineEdit *search_ = nullptr;
    QTableWidget *targets_ = nullptr, *events_ = nullptr, *checkers_ = nullptr;
};

} // namespace Tutorial

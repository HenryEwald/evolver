#pragma once
// Editor workspace Task 21 (D-238, IDE-7): the rename and renumber preview.
// It lists every edit per file as old → new before anything changes; Apply
// hands the plan back to the workspace, which applies it as one undo step
// per open document. F2 opens it.
#include "ide/ferename.h"

#include <QDialog>
#include <functional>

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace Ide {

class RenamePreview : public QDialog {
public:
    explicit RenamePreview(QWidget *parent=nullptr);
    // `title` says what changes; with `editable` the name field recomputes the plan.
    void showPlan(const QString &title,const QString &initial,bool editable);
    QLineEdit *nameEdit() const { return name; }
    QTreeWidget *list() const { return view; }
    QPushButton *applyButton() const { return apply; }
    const RenamePlan &plan() const { return current; }
    std::function<RenamePlan(const QString &newName)> planFor;
    std::function<QString(const QString &path)> textOf;     // the file's text, for the row previews
    std::function<void(const RenamePlan &)> applied;
private:
    QLabel *heading=nullptr, *refusal=nullptr;
    QLineEdit *name=nullptr;
    QTreeWidget *view=nullptr;
    QPushButton *apply=nullptr;
    RenamePlan current;
    void recompute();
};

}

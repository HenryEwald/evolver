#pragma once
// Editor workspace Task 18 (D-238, mockup card K): the References tab of the
// bottom panel. It shows one ReferenceResult grouped by role; activating a
// row moves the caret to it. Groups without rows stay collapsed.
#include "ide/idenavigation.h"

#include <QWidget>
#include <functional>

class QLabel;
class QTreeWidget;

namespace Ide {

class ReferencesPanel : public QWidget {
public:
    explicit ReferencesPanel(QWidget *parent=nullptr);
    // `lineText` gives a row its source text when the result has no detail.
    void setResult(const ReferenceResult &,const QString &path,const std::function<QString(int)> &lineText);
    void clearResult();
    const ReferenceResult &result() const { return current; }
    QTreeWidget *tree() const { return view; }
    std::function<void(const QString &path,int line,int column)> activatedAt;
private:
    QLabel *heading=nullptr;
    QTreeWidget *view=nullptr;
    ReferenceResult current; QString file;
};

}

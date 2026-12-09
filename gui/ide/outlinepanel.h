#pragma once
// Editor workspace (D-238, plan 5.1, mockup legend 4): the Outline panel.
// It shows the OutlineNode tree of the current document's index; a click
// moves the caret and the caret selects the row that holds it.
#include "ide/outlinemodel.h"
#include "theme.h"

#include <QSet>
#include <QTreeView>
#include <functional>
#include <optional>

class QStandardItem;
class QStandardItemModel;

namespace Ide {

class OutlinePanel : public QTreeView {
public:
    explicit OutlinePanel(QWidget *parent=nullptr);
    void setOutline(const QVector<OutlineNode> &, Theme::Scheme);
    void clearOutline();
    void selectLine(int line);                  // caret -> row, without moving the caret
    std::function<void(int line,int column)> activatedAt;
private:
    QStandardItemModel *model=nullptr;
    QVector<OutlineNode> nodes;
    std::optional<Theme::Scheme> shownScheme;  // of the rows in the model (D-261)
    QSet<QString> expandedKeys, collapsedKeys;  // the user's choices, kept across refreshes
    bool rebuilding=false;
    void addNode(QStandardItem *parent,const OutlineNode &,const QString &key,Theme::Scheme,int depth);
};

}

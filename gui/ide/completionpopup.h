#pragma once
// Editor workspace (D-238, plan 5.4, mockup cards A and B): the completion
// list. It is a child of the editor's viewport, so it never takes the focus
// from the editor: the editor's key filter hands it the navigation keys.
#include "ide/fecompletion.h"

#include <QFrame>
#include <functional>

class QKeyEvent;
class QLabel;
class QListWidget;

namespace Ide {

class CompletionPopup : public QFrame {
public:
    explicit CompletionPopup(QWidget *viewport);
    // `element` colours the attr tags (vertex, edge, face, body).
    void showItems(const QVector<CompletionItem> &,const QString &element,QPoint topLeft,bool dark);
    bool handleKey(QKeyEvent *);                 // true: consumed (Up, Down, PgUp, PgDn, Enter, Tab, Esc)
    int currentRow() const;
    const QVector<CompletionItem> &items() const { return shown; }
    std::function<void(const CompletionItem &)> accepted;
    std::function<QString(const CompletionItem &)> documentation;   // rich text for the pane
private:
    QListWidget *list=nullptr;
    QLabel *doc=nullptr;
    QVector<CompletionItem> shown;
    void refreshDoc();
};

}

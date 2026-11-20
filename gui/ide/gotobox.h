#pragma once
// Editor workspace Task 19 (D-238, plan 5.2, mockup card H): the Go to
// anything box. A popup over the top of the workspace with one line of input
// and the ranked rows of goToResults. Ctrl+P opens it empty, Ctrl+Shift+O and
// Ctrl+T with "@", Ctrl+G with ":".
#include "ide/fegoto.h"

#include <QFrame>
#include <functional>

class QLabel;
class QLineEdit;
class QListWidget;

namespace Ide {

class GoToBox : public QFrame {
public:
    explicit GoToBox(QWidget *parent);
    // `projectScope` makes "@" search every indexed project file (Ctrl+T).
    void open(const QString &prefix,bool projectScope,bool dark);
    QLineEdit *input() const { return edit; }
    QListWidget *list() const { return view; }
    const QVector<GoToCandidate> &rows() const { return shown; }
    bool projectScope() const { return project; }
    std::function<GoToSources(bool projectScope)> sources;
    std::function<void(const GoToCandidate &)> chosen;
    void refresh();
    void reload() { cache=sources?sources(project):GoToSources(); refresh(); }   // new project index results
protected:
    bool eventFilter(QObject *,QEvent *) override;
private:
    QLineEdit *edit=nullptr;
    QListWidget *view=nullptr;
    QLabel *hint=nullptr;
    QVector<GoToCandidate> shown;
    GoToSources cache; bool project=false; bool dark=true;
    void accept();
};

}

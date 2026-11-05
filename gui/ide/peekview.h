#pragma once
// Editor workspace Task 18 (D-238, plan 5.2 Alt+F12): the peek. An inline,
// read-only FeEditor 8 lines high under the caret line, showing a definition
// without leaving the place. Esc closes it; Enter or a double-click goes there.
#include <QFrame>
#include <functional>

class QLabel;

namespace Ide {

class FeEditor;

class PeekView : public QFrame {
public:
    explicit PeekView(QWidget *viewport,bool script);
    // Shows `text` around `line` (0-based) below viewport y `top`.
    void showAt(const QString &title,const QString &text,int line,int top,bool dark);
    FeEditor *editor() const { return view; }
    int targetLine() const { return line; }
    std::function<void(int line)> goTo;
protected:
    bool eventFilter(QObject *,QEvent *) override;
private:
    QLabel *header=nullptr;
    FeEditor *view=nullptr;
    int line=0;
};

}

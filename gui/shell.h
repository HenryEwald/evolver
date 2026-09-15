#pragma once
#include <QMainWindow>
class QDockWidget;
class QLineEdit;
class QPlainTextEdit;
class Viewport;
class Engine;
class QCloseEvent;

class Shell : public QMainWindow
{
public:
    Shell();
    void resetLayout();
    void attachEngine(Engine *);
    Engine *engine=nullptr;
protected:
    void closeEvent(QCloseEvent *) override;
public:
    QDockWidget *modelDock, *inspectorDock, *consoleDock;
    QLineEdit *input;
    QPlainTextEdit *transcript;
    Viewport *viewport;
private:
    bool closingEngine=false;
    QByteArray initialLayout;
};
int verifyShell(Shell &shell, const QString &directory);

int verifyBridge(Shell &,Engine &,const QString &);

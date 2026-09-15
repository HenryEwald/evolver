#pragma once
#include <QMainWindow>
class QDockWidget;
class QLineEdit;
class QPlainTextEdit;
class Viewport;

class Shell : public QMainWindow
{
public:
    Shell();
    void resetLayout();
    QDockWidget *modelDock, *inspectorDock, *consoleDock;
    QLineEdit *input;
    QPlainTextEdit *transcript;
    Viewport *viewport;
private:
    QByteArray initialLayout;
};
int verifyShell(Shell &shell, const QString &directory);

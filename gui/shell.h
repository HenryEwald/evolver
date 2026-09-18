#pragma once
#include <QMainWindow>
#include <QMap>
#include <QString>
#include <functional>
class QDockWidget;
class QFormLayout;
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
    // Rebuilds the inspector from the engine's last published snapshot. Engine
    // values are shown exactly as published; unapplied edits stay marked
    // pending so a display value is never mistaken for an applied one.
    void renderState();
    Engine *engine=nullptr;
    std::function<void()> restartRequested;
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
    QFormLayout *inspectorForm=nullptr;
    QMap<QString,QString> publishedParameters,pendingEdits;
};
int verifyShell(Shell &shell, const QString &directory);

int verifyBridge(Shell &,Engine &,const QString &);
int verifyState(Shell &,Engine &,const QString &);
int verifyGeometry(Shell &,Engine &,const QString &);
int verifyWorkerCrash(Shell &,Engine &,const QString &);
int verifyStartupFailure(Shell &,Engine &,const QString &);

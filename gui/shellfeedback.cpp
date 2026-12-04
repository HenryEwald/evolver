// gui/shellfeedback.cpp
// D-252 phase 3: the shell's feedback surfaces (feedback.h). Notices replace
// transient status-bar text, the busy line follows the engine's busy and idle
// transitions from every origin, and a failed command opens the error banner.
// None of them sends anything or delays Shell::dispatch.
#include "shell.h"
#include "engine.h"
#include "feedback.h"
#include "viewport.h"
#include "workspacebar.h"
#include <QAbstractScrollArea>
#include <QDockWidget>
#include <QJsonObject>
#include <QLineEdit>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QStatusBar>
#include <QToolButton>
#include <QVBoxLayout>

void Shell::statusLine(const QString &text,int timeout)
{
    statusBar()->showMessage(text,timeout);
}

void Shell::notify(const QString &text,int timeout,int kind,const QString &action,std::function<void()> run)
{
    // The status bar keeps the message as before, so currentMessage() and
    // its timeout are unchanged for every caller and route.
    statusBar()->showMessage(text,timeout);
    if(text.isEmpty()) return;
    const auto k=Feedback::Kind(qBound(0,kind,5));
    if(k==Feedback::Kind::Status || !notices) return;
    Notice n;
    n.kind=k; n.text=text; n.action=action; n.run=std::move(run);
    notices->post(n);
}

void Shell::buildFeedback()
{
    if(notices) return;
    notices=new NoticeHost(this,viewport);
    statusBar()->addPermanentWidget(notices->historyButton(statusBar()));
    if(workspaceBar) busyLine=new BusyLine(workspaceBar);
    // The banner sits in the header under the workspace bar, so it pushes the
    // work area down and never covers the viewport.
    if(auto header=menuWidget(); header && header->layout()) {
        errorBanner=new ErrorBanner(header);
        header->layout()->addWidget(errorBanner);
        errorBanner->editInConsole=[this](const QString &command) {
            if(!input) return;
            input->setText(command);
            input->setFocus(Qt::OtherFocusReason);
            input->selectAll();
        };
    }
    if(transcript) consoleJump=new ConsoleJump(transcript);
    if(inspectorDock && inspectorDock->widget()) inspectorSkeleton=new SkeletonRows(inspectorDock->widget());
}

void Shell::refreshFeedback()
{
    const bool live=engine && !engine->failed && !engine->finished;
    const bool working=live && engine->busy() && engine->inputContext().isEmpty();
    if(busyLine) busyLine->setBusy(working);
    // D-252 S7: Stop names the published count only when the engine
    // publishes one (optional solver keys); otherwise it reads Stop and the
    // busy line is the only progress shown.
    if(stopAction) {
        const auto count=working?Feedback::runCount(engine->stateValues.value("solver").toObject()):Feedback::RunCount();
        const auto label=Feedback::stopLabel(count);
        if(stopAction->text()!=label) stopAction->setText(label);
    }
    if(inspectorSkeleton) inspectorSkeleton->pending(elementQueryInFlight && !bindingQueryInFlight);
}

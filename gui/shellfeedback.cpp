// gui/shellfeedback.cpp
// D-252 phase 3: the shell's feedback surfaces (feedback.h). Notices replace
// transient status-bar text, the busy line follows the engine's busy and idle
// transitions from every origin, and a failed command opens the error banner.
// None of them sends anything or delays Shell::dispatch.
#include "shell.h"
#include "commandhistory.h"
#include "refreshprobe.h"
#include "engine.h"
#include "feedback.h"
#include "motionstyle.h"
#include "viewport.h"
#include "workspacebar.h"
#include "tutorial/lessonmap.h"
#include "tutorial/player.h"
#include "tutorial/runprogress.h"
#include <QAction>
#include <QRegularExpression>
#include <QTimer>
#include <QAbstractScrollArea>
#include <QDockWidget>
#include <QJsonObject>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QStatusBar>
#include <QToolButton>
#include <QVBoxLayout>

// D-259: the run pill outside lessons. It reuses the lesson's Pill (ring,
// details, Stop) and reads the same optional live progress; Stop is the
// ordinary stopAction.
class RunPillHost : public QObject
{
public:
    explicit RunPillHost(QMainWindow *window) : QObject(window)
    {
        pill=new Tutorial::Pill(window,"runPill");
        timer.setInterval(250);
    }
    Tutorial::Pill *pill=nullptr;
    QTimer timer;
    Tutorial::RunProgress progress;
};

QFrame *Shell::runPillWidget() const
{
    return runPill?runPill->pill:nullptr;
}

void Shell::refreshRunPill()
{
    if(!runPill) return;
    auto &r=*runPill;
    const bool live=engine && !engine->failed && !engine->finished;
    const bool working=live && engine->busy() && engine->inputContext().isEmpty();
    if(!working || !historyRunTimer.isValid()) {
        r.timer.stop();
        r.pill->setDetail(std::nullopt); r.pill->setExpanded(false); r.pill->hide();
        return;
    }
    if(!r.timer.isActive()) {
        r.progress.reset();
        r.timer.start();
    }
    const auto elapsed=historyRunTimer.elapsed();
    // Shown after 600 ms, like the lesson's pill (D-251), and never beside it.
    if(!Feedback::overlaysEnabled() || (tutorial && tutorial->showsOwnPill()) || elapsed<600) {
        r.pill->hide();
        return;
    }
    r.progress.sample(elapsed,engine->liveProgressFrames,engine->liveProgress);
    const auto command=historyPending.isEmpty()?QString():historyRecords.at(historyPending.first()).command;
    const QString word=command.trimmed().section(QRegularExpression("[\\s;(]"),0,0);
    r.pill->setDetail(Tutorial::Pill::detailFor(r.progress,command));
    r.pill->present(QString("Running %1 · %2").arg(word.isEmpty()?QString("command"):word,
                    Tutorial::clockText(elapsed/1000)),"Stop",true);
}

void Shell::statusLine(const QString &text,int timeout)
{
    statusBar()->showMessage(text,timeout);
}

void Shell::notify(const QString &text,int timeout,int kind,const QString &action,std::function<void()> run)
{
    // The status bar keeps the message as before, so currentMessage() and
    // its timeout are unchanged for every caller and route. A notice's detail
    // lines (after a newline) stay in the card; the status bar shows the headline.
    statusBar()->showMessage(text.section('\n',0,0),timeout);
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
    // D-252: buttons locked for a short run keep their look (MotionStyle).
    MotionStyle::setEngineProbe([self=QPointer<Shell>(this)] {
        const auto e=self?self->engine:nullptr;
        return e && !e->failed && !e->finished && (e->busy() || !e->ready);
    });
    notices=new NoticeHost(this,viewport);
    statusBar()->addPermanentWidget(notices->historyButton(statusBar()));
    if(workspaceBar) busyLine=new BusyLine(workspaceBar);
    runPill=new RunPillHost(this);
    connect(&runPill->timer,&QTimer::timeout,this,[this] { refreshRunPill(); });
    runPill->pill->onAction=[this] { if(stopAction && stopAction->isEnabled()) stopAction->trigger(); };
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
    REFRESH_PROBE("Shell::refreshFeedback");
    const bool live=engine && !engine->failed && !engine->finished;
    const bool working=live && engine->busy() && engine->inputContext().isEmpty();
    if(busyLine) busyLine->setBusy(working);
    refreshRunPill();
    // D-252 S7: Stop names the published count only when the engine
    // publishes one (optional solver keys); otherwise it reads Stop and the
    // busy line is the only progress shown.
    if(stopAction) {
        const auto count=working?Feedback::runCount(engine->stateValues.value("solver").toObject()):Feedback::RunCount();
        const auto label=Feedback::stopLabel(count);
        if(stopAction->text()!=label) stopAction->setText(label);
    }
    if(inspectorSkeleton) inspectorSkeleton->pending(elementQueryInFlight);
}

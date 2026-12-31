// 21ae: Session close, exit, help and working directory.  In the real window
// against the real engine: File > Close model and each typed quit spelling
// (q, x, quit, exit, bye) leave the engine at the same NO_MODEL boundary with
// the same published state; Help > Command help prints for three topics (and
// for the overview) the same text a typed `help <topic>` prints; File >
// Working directory changes the directory with chdir and shows the directory
// the engine publishes, which a second engine given the typed commands
// publishes too, and which relative file names then resolve in.  The last
// step is File > Exit: it asks before an unsaved document is lost, then ends
// the engine with exit code 0 and leaves no process.
#include "actions.h"
#include "commandhistory.h"
#include "engine.h"
#include "shell.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "verify_historyoutput.h"

#include <QAction>
#include <QFileDialog>
#include <QMessageBox>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QStatusBar>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

QString normalized(QString text)
{
    text.replace("\r\n","\n");
    return text;
}

bool processGone(qint64 pid)
{
#ifdef Q_OS_WIN
    HANDLE process=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,static_cast<DWORD>(pid));
    if(!process) return true;
    const bool ended=WaitForSingleObject(process,0)==WAIT_OBJECT_0;
    CloseHandle(process);
    return ended;
#else
    return QProcess::execute("kill",{"-0",QString::number(pid)})!=0;
#endif
}

} // namespace

int verifySession(Shell &shell,Engine &,const QString &executable,const QString &directory)
{
    // The window closes at the end of this gate (File > Exit); the checks
    // are written after that, so the application must not quit with it.
    qApp->setQuitOnLastWindowClosed(false);
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile file(QDir(directory).filePath(name));
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };
    auto wait=[&](auto condition,int timeout=60000) {
        QElapsedTimer elapsed; elapsed.start();
        while(!condition() && elapsed.elapsed()<timeout) QTest::qWait(20);
        return condition();
    };
    auto engine=[&]() -> Engine & { return *shell.engine; };
    auto idle=[&] { return engine().ready && !engine().busy() && engine().inputContext().isEmpty(); };
    // A loaded model is followed by the shell's own `autodisplay on` (D-030);
    // the session is settled when that display has been published.
    auto settled=[&] {
        return wait([&] { return idle() && engine().haveState &&
            (!engine().stateValues.value("model_present").toBool() || engine().haveGeometry); }) &&
            wait([&] { QTest::qWait(150); return idle(); });
    };
    auto atNoModel=[&] {
        return wait([&] { return engine().inputContext()=="file_name" &&
                              engine().stateName=="NO_MODEL" &&
                              !engine().stateValues.value("model_present").toBool(); });
    };
    // The text the engine printed on standard output for one dispatched
    // line: everything it printed from the dispatch until it is idle again
    // and has printed nothing more for half a second.
    auto printed=[&](const std::function<bool()> &send) {
        const auto first=shell.historyRecords.size();
        const auto before=engine().stdoutBytes.size();
        if(!send()) return QString("<not sent>");
        wait([&] { return idle(); });
        qsizetype last=-1;
        wait([&] { const auto now=engine().stdoutBytes.size();
                   const bool quiet=now==last; last=now; QTest::qWait(250); return quiet && idle(); });
        return normalized(QString::fromUtf8(withoutHistoryDumps(shell,engine().stdoutBytes.mid(before),first)));
    };
    const QDir root(engine().workingDirectory());
    const QString model=QFileInfo(root.filePath("fe/cube.fe")).absoluteFilePath();
    const QString docRoot=Actions::documentationRoot();
    const QString evidence=QFileInfo(directory).absoluteFilePath();

    check(wait([&] { return engine().ready && engine().haveState; }),
          "the real engine reaches a ready boundary in the real window");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),
          "the real window is exposed");
    settled();

    // ---- controls and manual links -----------------------------------------
    auto closeModel=shell.findChild<QAction *>("action_session.quit");
    auto exitAction=shell.findChild<QAction *>("exitAction");
    auto directoryAction=shell.findChild<QAction *>("workingDirectoryAction");
    auto helpAction=shell.findChild<QAction *>("commandHelpAction");
    check(closeModel && closeModel->text()=="Close model",
          "File > Close model is the registry row session.quit");
    check(exitAction && directoryAction && helpAction,
          "File > Exit, File > Working directory and Help > Command help exist");
    auto anchorExists=[&](const QString &url) {
        const QUrl parsed(url);
        QFile page(parsed.toLocalFile());
        return parsed.isLocalFile() && page.open(QIODevice::ReadOnly) &&
               QString::fromLatin1(page.readAll()).contains("name=\""+parsed.fragment()+"\"");
    };
    for(const auto &id : {"session.quit","session.help","session.chdir"}) {
        const auto spec=Actions::find(id);
        const auto url=spec?Actions::manualUrl(*spec,docRoot):QString();
        check(spec && anchorExists(url),QString(id)+": manual doc/"+spec->manualFile+"#"+
              spec->manualAnchor+" exists with that anchor");
    }
    {
        const auto quit=Actions::find("session.quit");
        check(quit && quit->commandTemplate=="quit" && quit->letter=="q",
              "Close model sends the word quit, which a datafile cannot redefine (the letter q it can)");
    }

    // ---- Close model and the typed spellings -------------------------------
    struct Closed { QJsonObject values; QString state,prompt,sent; };
    QMap<QString,Closed> closed;
    auto reopen=[&] {
        if(engine().inputContext()!="file_name") return false;
        shell.openModel(model);
        return wait([&] { return engine().stateValues.value("model_present").toBool(); }) && settled();
    };
    auto closeWith=[&](const QString &spelling) {
        const auto records=shell.historyRecords.size();
        if(spelling=="Close model") closeModel->trigger();
        else shell.dispatch(spelling,"Console");
        const bool reached=atNoModel();
        Closed c{engine().stateValues,engine().stateName,engine().promptFor(),
                 shell.historyRecords.size()>records?shell.historyRecords.last().command:QString()};
        closed.insert(spelling,c);
        save("state-"+QString(spelling).replace(' ','-').toLower()+".json",
             QJsonDocument(c.values).toJson());
        return reached;
    };
    check(closeModel && closeModel->isEnabled(),"Close model is available with a model loaded");
    check(closeWith("Close model"),"Close model: the engine reaches NO_MODEL at its file-name prompt ("+
          engine().promptFor().trimmed()+")");
    check(closed["Close model"].sent=="quit","Close model sent exactly `quit` through the dispatcher");
    check(shell.loadedModelPath.isEmpty() && shell.modelOrigin==Shell::ModelOrigin::None,
          "the window no longer names a simulation model after Close model");
    shell.refreshActionAvailability();
    check(closeModel && !closeModel->isEnabled(),
          "Close model is unavailable at NO_MODEL: "+
          Actions::availability(*Actions::find("session.quit"),engine().stateValues,true).explanation);
    for(const auto &spelling : {"q","x","quit","exit","bye"}) {
        check(reopen(),QString("Open reloads fe/cube.fe at the file-name prompt before typing ")+spelling);
        check(closeWith(spelling),QString("typed ")+spelling+": the engine reaches NO_MODEL");
        const auto &a=closed["Close model"],&b=closed[spelling];
        check(a.state==b.state && a.prompt==b.prompt && a.values==b.values,
              QString("typed ")+spelling+" and Close model leave the same boundary ("+b.state+
              "), prompt and published state ("+QString::number(b.values.size())+" fields, "
              "working_directory "+b.values.value("working_directory").toString()+")");
    }
    auto answer=[&](QMessageBox::StandardButton choice) {
        QTimer::singleShot(0,&shell,[choice] {
            if(auto box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                box->button(choice)->click();
        });
    };
    check(reopen() && shell.dispatch("go 2","Console") && settled() &&
          shell.unsavedDocuments().contains("the Evolve surface"),"evolution dirties the live model");
    answer(QMessageBox::Cancel);
    closeModel->trigger();
    check(idle() && engine().stateValues.value("model_present").toBool(),"Cancel keeps the evolved model");
    const auto firstDump=QDir(evidence).filePath("first.dmp");
    check(shell.saveSnapshot(firstDump) && settled() && !shell.unsavedDocuments().contains("the Evolve surface"),
          "a completed snapshot covers the current engine state");
    check(shell.dispatch("go 1","Console") && settled() && shell.unsavedDocuments().contains("the Evolve surface"),
          "evolution after a snapshot needs a new save");
    bool cancelPicker=true;
    const auto savedSurface=QDir(evidence).filePath("before-close.dmp");
    QTimer picker;
    QObject::connect(&picker,&QTimer::timeout,&shell,[&] {
        if(auto dialog=qobject_cast<QFileDialog *>(QApplication::activeModalWidget())) {
            picker.stop();
            if(cancelPicker) { dialog->reject(); return; }
            dialog->setDirectory(evidence);
            if(auto field=dialog->findChild<QLineEdit *>("fileNameEdit"))
                field->setText(QFileInfo(savedSurface).fileName());
            static_cast<QDialog *>(dialog)->accept();
        }
    });
    picker.start(50);
    answer(QMessageBox::Save);
    closeModel->trigger();
    picker.stop();
    check(idle() && shell.unsavedDocuments().contains("the Evolve surface"),"Cancel in Save As keeps the model unsaved");
    cancelPicker=false;
    picker.start(50);
    answer(QMessageBox::Save);
    closeModel->trigger();
    picker.stop();
    check(atNoModel() && QFileInfo(savedSurface).size()>0,"Save writes a dump before Close model");
    shell.confirmDiscard=[](const QString &) { return true; };
    // A redefined letter q runs its definition; Close model still closes.
    check(reopen(),"Open reloads fe/cube.fe for the redefinition check");
    printed([&] { return shell.dispatch("q :::= { print 7717 }","Console"); });
    const auto ranDefinition=printed([&] { return shell.dispatch("q","Console"); });
    check(ranDefinition.contains("7717") && engine().stateValues.value("model_present").toBool(),
          "with q redefined, a typed q runs the definition and keeps the model");
    check(closeWith("Close model") && closed["Close model"].values.value("model_present")==false,
          "with q redefined, Close model (quit) still releases the model");
    check(reopen(),"Open reloads fe/cube.fe after Close model");
    check(engine().stateValues.value("redefined_letters").toArray().isEmpty(),
          "the reload cleared the redefinition");

    // ---- Command help ------------------------------------------------------
    helpAction->trigger();
    auto help=shell.commandHelpDialog;
    check(help && help->isVisible(),"Help > Command help opens the help dialog");
    if(!help) { log<<"RESULT FAIL "<<count<<" checks\n"; return 1; }
    help->move(shell.pos()+QPoint(40,40));
    auto scope=help->findChild<QComboBox *>("helpScope");
    auto topic=help->findChild<QLineEdit *>("helpTopic");
    auto show=help->findChild<QPushButton *>("helpShow");
    auto text=help->findChild<QPlainTextEdit *>("helpText");
    auto anchor=help->findChild<QLabel *>("helpAnchor");
    auto command=help->findChild<QLabel *>("helpCommand");
    auto manual=help->findChild<QPushButton *>("helpManual");
    auto showHelp=[&](const QString &value,bool overview) {
        scope->setCurrentIndex(overview?1:0);
        if(!overview) topic->setText(value);
        QTest::qWait(50);
        const auto own=printed([&] {
            if(!show->isEnabled()) return false;
            QTest::mouseClick(show,Qt::LeftButton); return true; });
        return qMakePair(normalized(text->toPlainText()),own);
    };
    const QStringList topics={"chdir","quit","refine"};
    for(const auto &name : topics) {
        const auto shown=showHelp(name,false);
        const auto typed=printed([&] { return shell.dispatch("help "+name,"Console"); });
        save("help-"+name+"-dialog.txt",shown.first.toUtf8());
        save("help-"+name+"-typed.txt",typed.toUtf8());
        check(command->text()=="help "+name,"help "+name+": the dialog previews and sends `help "+name+"`");
        check(!shown.first.isEmpty() && shown.first==shown.second,
              "help "+name+": the dialog shows exactly what the engine printed for its request ("+
              QString::number(shown.first.count('\n'))+" lines)");
        check(shown.first==typed && shown.first.contains("-- "+name+" --"),
              "help "+name+": the same text as a typed `help "+name+"` (help-"+name+"-*.txt)");
        const auto url=manual->property("manualUrl").toString();
        check(anchor->text()=="doc/commands.htm#"+name && anchorExists(url) &&
              QUrl(url).fragment()==name,
              "help "+name+": shown next to the manual anchor doc/commands.htm#"+name+" (it exists)");
    }
    {
        const auto shown=showHelp(QString(),true);
        const auto typed=printed([&] { return shell.dispatch("h","Console"); });
        save("help-overview-dialog.txt",shown.first.toUtf8());
        save("help-overview-typed-h.txt",typed.toUtf8());
        check(command->text()=="help" && !shown.first.isEmpty() && shown.first==typed &&
              shown.first.contains("H,h,? This help screen."),
              "the overview sends bare `help` and shows the same text as a typed h");
        const auto typedHelp=printed([&] { return shell.dispatch("help","Console"); });
        const auto typedQuestion=printed([&] { return shell.dispatch("?","Console"); });
        const auto typedH=printed([&] { return shell.dispatch("H","Console"); });
        check(typedHelp==typed && typedQuestion==typed && typedH==typed,
              "help, ?, H and h print the same overview");
        check(anchor->text()=="doc/commands.htm#help" && anchorExists(manual->property("manualUrl").toString()),
              "the overview is shown next to doc/commands.htm#help");
    }
    {
        scope->setCurrentIndex(0);
        topic->setText("zzqq");
        QTest::qWait(50);
        check(anchor->text().startsWith("No manual anchor is named zzqq") &&
              QUrl(manual->property("manualUrl").toString()).fragment()=="help",
              "a topic with no manual anchor says so and links the help entry instead");
        topic->setText("chdir; g 5");
        QTest::qWait(50);
        check(!show->isEnabled() && command->text().contains("Topic:"),
              "a topic that is not one name is refused before sending ("+command->text()+")");
        topic->setText("chdir");
    }
    help->grab().save(QDir(directory).filePath("help-dialog.png"));
    help->hide();

    // ---- Working directory -------------------------------------------------
    const QString target=QDir(evidence).filePath("wd-target");
    const QString unicode=QDir(evidence).filePath(QString::fromUtf8("wd-\xc3\xbc"));
    QDir().mkpath(QDir(target).filePath("sub"));
    QDir().mkpath(unicode);
    {
        QFile probe(QDir(target).filePath("wdprobe.cmd"));
        probe.open(QIODevice::WriteOnly|QIODevice::Truncate);
        probe.write("print \"WDPROBE target\"\n");
    }
    directoryAction->trigger();
    auto wd=shell.workingDirectoryDialog;
    check(wd && wd->isVisible(),"File > Working directory opens its dialog");
    if(!wd) { log<<"RESULT FAIL "<<count<<" checks\n"; return 1; }
    wd->move(shell.pos()+QPoint(40,40));
    auto published=wd->findChild<QLabel *>("wdPublished");
    auto wdTarget=wd->findChild<QLineEdit *>("wdTarget");
    auto change=wd->findChild<QPushButton *>("wdChange");
    auto wdCommand=wd->findChild<QLabel *>("wdCommand");
    auto wdStatus=wd->findChild<QLabel *>("wdStatus");
    auto wdManual=wd->findChild<QPushButton *>("wdManual");
    check(QFileInfo(engine().stateValues.value("working_directory").toString())==QFileInfo(root.absolutePath()) &&
          published->text()==QDir::toNativeSeparators(engine().stateValues.value("working_directory").toString()),
          "the dialog shows the directory the engine publishes ("+published->text()+")");
    check(wdManual && anchorExists(wdManual->property("manualUrl").toString()) &&
          QUrl(wdManual->property("manualUrl").toString()).fragment()=="chdir",
          "the dialog's Manual button opens doc/commands.htm#chdir");
    const auto whereamiGui=printed([&] { return shell.dispatch("whereami","Console"); });
    check(whereamiGui.trimmed().isEmpty(),
          "whereami at the main prompt prints no directory (it is a breakpoint stack trace)");
    auto changeTo=[&](const QString &value) {
        wdTarget->setText(value);
        QTest::qWait(50);
        if(!change->isEnabled()) return false;
        QTest::mouseClick(change,Qt::LeftButton);
        return wait([&] { return idle(); }) && wait([&] { QTest::qWait(100); return idle(); });
    };
    auto publishedIs=[&](const QString &path) {
        return QFileInfo(engine().stateValues.value("working_directory").toString())==QFileInfo(path);
    };
    const auto directoryRow=shell.historyRecords.size();
    const bool sentTarget=changeTo(QDir::toNativeSeparators(target));
    check(sentTarget,"Change directory sends chdir from the control");
    const auto directoryCommand=shell.historyRecords.value(directoryRow);
    check(wdCommand->text()=="chdir "+Actions::quoteString(target) &&
          directoryCommand.command=="chdir "+Actions::quoteString(target) &&
          directoryCommand.outcome=="ok","it sent `"+directoryCommand.command+"`");
    check(publishedIs(target) && QFileInfo(published->text())==QFileInfo(target) &&
          wdStatus->text().startsWith("The engine now works in"),
          "the engine publishes the new directory and the dialog shows it ("+published->text()+")");
    const auto guiRead=printed([&] { return shell.dispatch("read \"wdprobe.cmd\"","Console"); });
    check(guiRead.contains("WDPROBE target"),"a relative read now resolves in that directory");
    bool ok=changeTo("sub") && publishedIs(QDir(target).filePath("sub")) &&
            QFileInfo(published->text())==QFileInfo(QDir(target).filePath("sub"));
    check(ok,"a relative name is taken from the engine's directory: sub becomes "+published->text());
    ok=changeTo("..") && publishedIs(target) && QFileInfo(published->text())==QFileInfo(target);
    check(ok,"and .. returns to "+published->text());
    wdTarget->setText(QDir(target).filePath("no-such-dir"));
    QTest::qWait(50);
    check(!change->isEnabled() && wdCommand->text().contains("There is no directory at that path."),
          "a directory that does not exist is refused before sending");
    ok=changeTo(QDir::toNativeSeparators(unicode)) && publishedIs(unicode) &&
       QFileInfo(published->text())==QFileInfo(unicode);
    check(ok,
          "a non-ASCII directory works: chdir takes UTF-8 under the bridge ("+published->text()+")");
    ok=changeTo(QDir::toNativeSeparators(target)) && publishedIs(target);
    check(ok,
          "back to the ASCII target for the second-engine comparison");
    wd->grab().save(QDir(directory).filePath("working-directory-dialog.png"));

    // A second, separate bridge engine given the typed commands publishes the
    // same directory, and the plain CLI resolves the same relative read.
    {
        Engine second(&shell);
        second.launch(executable,model,root.absolutePath());
        const bool up=wait([&] { return second.ready && second.haveState; });
        const bool sent=up && second.submit("chdir "+Actions::quoteString(target));
        wait([&] { return second.ready && !second.busy(); });
        QTest::qWait(300);
        check(up && sent && QFileInfo(second.stateValues.value("working_directory").toString())==
                            QFileInfo(engine().stateValues.value("working_directory").toString()),
              "a second engine given the typed chdir publishes the same directory ("+
              second.stateValues.value("working_directory").toString()+")");
        second.stop();
        wait([&] { return second.finished; },10000);
    }
    {
        QProcess process;
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                   QDir::toNativeSeparators(root.filePath("doc")));
        process.setProcessEnvironment(env);
        process.setWorkingDirectory(root.absolutePath());
        process.start(root.filePath("bin/evolver.exe"),{"-p1",model});
        process.waitForStarted(10000);
        process.write(("whereami\nchdir "+Actions::quoteString(target)+"\nread \"wdprobe.cmd\"\nq\nq\n").toUtf8());
        process.closeWriteChannel();
        process.waitForFinished(60000);
        const auto out=QString::fromUtf8(process.readAllStandardOutput());
        save("cli-chdir.out",out.toUtf8());
        check(out.contains("WDPROBE target") && process.exitCode()==0,
              "the plain CLI with the typed chdir reads the same relative file (cli-chdir.out)");
        check(!out.contains(QDir::toNativeSeparators(root.absolutePath())) &&
              !out.contains(root.absolutePath()),
              "and its whereami prints no directory either");
    }
    wd->hide();

    // At NO_MODEL the directory is still published and shown.
    closeModel->trigger();
    atNoModel();
    check(publishedIs(target) && QFileInfo(published->text())==QFileInfo(target),
          "at NO_MODEL the directory is still published and shown");
    check(!change->isEnabled() || !Actions::availability(*Actions::find("session.chdir"),
                                                         engine().stateValues,true).usable(),
          "chdir is unavailable at the file-name prompt, which takes only a datafile name");
    check(reopen(),"Open reloads fe/cube.fe (absolute path) after the directory change");
    save("transcript.txt",shell.transcript->toPlainText().toUtf8());

    // ---- Architecture E1: engine replacement is one operation ---------------
    // A replaced engine is detached in one step; work queued against it ends
    // once or does nothing, even when the next process publishes the same
    // generation and revision numbers.
    {
        settled();
        auto traceSince=[&](qsizetype from) {
            return shell.lifecycleTrace.mid(qMax<qsizetype>(0,from));
        };
        const auto tag=[&](quint64 session) { return QString::number(session)+" "; };
        auto at=[&](const QStringList &trace,const QString &prefix) {
            for(int i=0;i<trace.size();++i) if(trace.at(i).startsWith(prefix)) return i;
            return -1;
        };
        auto mark=shell.lifecycleTrace.size();
        printed([&] { return shell.dispatch("g 2","Console"); });
        auto trace=traceSince(mark);
        const auto current=tag(shell.engineSession);
        const int started=at(trace,current+"started"),done=at(trace,current+"finished ok");
        check(started>=0 && done>started && at(trace.mid(started),current+"state ")>=0,
              "a normal run is traced as started, a published state and finished ok: "+trace.join(" | "));
        int replaced=0; QStringList numerical;
        shell.agentEngineReplaced=[&] { ++replaced; };
        shell.agentNumericalState=[&](QJsonObject state,QString error) {
            numerical<<(error.isEmpty()?state.value("state").toString()+"/"+
                        QString::number(state.size()):"error "+error);
        };
        // Replace an engine that is busy with a long run and has a selection
        // query and a display request waiting behind it.
        const auto oldSession=shell.engineSession;
        QPointer<Engine> first(shell.engine);
        const auto rows=shell.historyRecords.size();
        Shell::Receipt accepted;
        int deliveries=0;
        bool matched=false;
        auto interruptedRun=[&](Shell::Receipt receipt,const CommandHistory::Record &row) {
            ++deliveries;
            matched=receipt.session==oldSession && receipt.request==accepted.request &&
                receipt.row==accepted.row && receipt.group==accepted.group && row.id==rows &&
                row.outcome=="interrupted" && shell.historyRecords.at(row.id).outcome==row.outcome;
        };
        check(shell.dispatch("g 100000","Console",&accepted,interruptedRun) &&
              accepted.row==rows && accepted.group==rows && accepted.session==oldSession &&
              accepted.request==engine().requestId() && wait([&] { return engine().busy(); },10000),
              "a long run is executing on the engine about to be replaced");
        shell.requestElementPage(1,0);
        shell.restartRequested();
        check(shell.engine!=first.data() && shell.engineSession==oldSession+1 && replaced==1,
              "restart attaches a new engine with the next local session and notifies the attached workspace once");
        check(first && !first->stateChanged && !first->commandFinished && !first->status &&
              !first->numericalStateReceived && !first->printed && !first->geometryChanged,
              "every observer of the replaced engine is detached before it is deleted");
        int interrupted=0;
        for(auto i=rows;i<shell.historyRecords.size();++i) interrupted+=shell.historyRecords.at(i).outcome=="interrupted";
        check(shell.historyRecords.size()>rows && shell.historyRecords.at(rows).outcome=="interrupted" && interrupted==1 &&
              shell.elementQueue.isEmpty() && !shell.elementQueryInFlight,
              "the interrupted run is recorded once and the queued query is dropped ("+
              shell.historyRecords.value(rows).outcome+")");
        check(wait([&] { return first.isNull(); },10000),"the replaced engine is deleted");
        check(settled() && engine().stateValues.value("model_present").toBool(),
              "the new engine loads the model and settles");
        check(deliveries==1 && matched,"the old session receipt settles exactly once after replacement");
        const auto secondGeneration=engine().stateGeneration,secondRevision=engine().stateRevision;
        const auto secondSession=shell.engineSession;
        // Same again from an idle engine: the third process starts from the
        // same numbers as the second.
        mark=shell.lifecycleTrace.size();
        shell.requestElementPage(1,0);
        shell.restartRequested();
        check(settled() && engine().stateGeneration==secondGeneration && engine().stateRevision==secondRevision,
              "the replacement publishes the same generation and revision ("+QString::number(secondGeneration)+"/"+
              QString::number(secondRevision)+") as the engine before it");
        trace=traceSince(mark);
        const int attached=at(trace,tag(shell.engineSession)+"attach");
        bool stale=false;
        for(int i=attached+1;attached>=0 && i<trace.size();++i) stale|=trace.at(i).startsWith(tag(secondSession));
        check(attached>=0 && !stale,"no event of the replaced session is delivered after the next attach: "+
              trace.join(" | "));
        check(replaced==2,"the attached workspace was notified exactly once per replacement");
        check(engine().queryNumericalState() && wait([&] { return !numerical.isEmpty(); },10000) &&
              !numerical.first().startsWith("error"),
              "a numerical query on the replacement reaches the attached workspace ("+numerical.value(0)+")");
        shell.agentEngineReplaced=nullptr; shell.agentNumericalState=nullptr;
        save("lifecycle-trace.txt",shell.lifecycleTrace.join('\n').toUtf8());

        const auto attempt=shell.historyRecords.size();
        int chunks=0;
        engine().controlSent=[&](const QJsonObject &frame) {
            if(frame.value("message_type")=="submit_input" && ++chunks==1)
                engine().terminateOwnedProcess("test disconnect after the first chunk");
        };
        Shell::Receipt partial;
        const bool submitted=shell.dispatch("print 1"+QString(20000,' '),"Console",&partial);
        engine().controlSent=nullptr;
        check(!submitted && partial.row==-1 && chunks==1 && engine().failed &&
              shell.historyRecords.size()==attempt+1 &&
              shell.historyRecords.at(attempt).outcome=="interrupted",
              "a partial send is interrupted once with no acceptance or pending row");
        shell.restartRequested();
        check(settled() && shell.historyRecords.value(attempt).outcome=="interrupted",
              "restarting after the partial send preserves its interruption");
    }

    // ---- File > Exit ---------------------------------------------------------
    QStringList asked; bool discard=false;
    shell.confirmDiscard=[&](const QString &what) { asked<<what; return discard; };
    const auto unsavedPath=QDir(evidence).filePath("unsaved.cmd");
    {
        QFile file(unsavedPath);
        file.open(QIODevice::WriteOnly|QIODevice::Truncate);
        file.write("print 1\n");
    }
    shell.buildEditorWorkspace();                           // D-238: the Editor owns source documents
    shell.editorWorkspace->openFile(unsavedPath);
    if(auto edit=shell.editorWorkspace->currentEditor()) edit->append("print 2\n");
    const int tab=shell.editorWorkspace->currentIndex();
    answer(QMessageBox::Cancel);
    check(!shell.editorWorkspace->closeDocument(tab),"Editor Cancel preserves the tab");
    answer(QMessageBox::Save);
    check(shell.editorWorkspace->closeDocument(tab) && shell.editorWorkspace->openFile(unsavedPath) &&
          shell.editorWorkspace->currentEditor()->text().contains("print 2"),"Editor Save persists changes before close");
    if(auto edit=shell.editorWorkspace->currentEditor()) edit->append("print 4\n");
    check(shell.unsavedDocuments().join(',').contains("unsaved.cmd"),
          "an edited source tab is an unsaved document");
    exitAction->trigger();
    QTest::qWait(300);
    check(asked.size()==1 && asked.value(0).contains("unsaved.cmd") && shell.isVisible() &&
          !engine().finished && idle(),
          "Exit asks before the unsaved document is lost; declining keeps the window and the engine");
    int observedCode=-1; qint64 observedPid=0;
    shell.exitObserved=[&](int code,qint64 pid) { observedCode=code; observedPid=pid; };
    const auto pid=engine().childProcessId();
    const auto records=shell.historyRecords.size();
    // I5 / FIX-092: consent covers the documents as they were. An edit made
    // while the engine drains is asked about again before the close, and
    // refusing keeps the window, the edit and a usable session.
    bool lateEdited=false;
    shell.confirmDiscard=[&](const QString &what) {
        asked<<what;
        if(asked.size()==2) {
            QTimer::singleShot(0,&shell,[&] {
                if(auto edit=shell.editorWorkspace->currentEditor()) { edit->append("print 3\n"); lateEdited=true; }
            });
            return true;
        }
        return discard;
    };
    discard=false;
    exitAction->trigger();
    check(wait([&] { return asked.size()==3; },30000) && lateEdited,
          "an edit made after consent is asked about again before the window closes");
    check(asked.value(2).contains("changed after you agreed"),"the second question names the late change: "+asked.value(2));
    QTest::qWait(300);
    check(shell.isVisible() && !shell.exitPending && !shell.exitConfirmed &&
          !(shell.exitTimer && shell.exitTimer->isActive()) && shell.centralWidget()->isEnabled() &&
          shell.editorWorkspace->currentEditor() &&
          shell.editorWorkspace->currentEditor()->text().contains("print 3"),
          "declining keeps the window usable, keeps the later edit and disarms the exit pump");
    check(shell.transcript->toPlainText().contains("Exit cancelled: the documents changed during Exit were kept"),
          "the cancellation is reported in the transcript");
    discard=true;
    exitAction->trigger();
    const bool closedWindow=wait([&] { return !shell.isVisible(); },30000);
    check(asked.size()==4 && closedWindow,"after consent Exit closes the window when the engine has ended");
    QStringList sent;
    for(auto i=records;i<shell.historyRecords.size();++i)
        sent<<shell.historyRecords.at(i).command+" ("+shell.historyRecords.at(i).origin+")";
    check(sent==QStringList({"quit (Exit)","quit (Exit)"}),
          "Exit sent the engine's own quit at the main prompt and at the file-name prompt: "+sent.join(", "));
    check(engine().finished && !engine().failed && engine().hasExited() && engine().exitCode()==0 &&
          observedCode==0 && observedPid==pid,
          "the engine ended itself with exit code 0 (observed "+QString::number(observedCode)+
          ", process "+QString::number(pid)+")");
    check(wait([&] { return processGone(pid); },5000),"no engine process is left (process "+
          QString::number(pid)+" is gone)");
    check(shell.statusBar()->currentMessage().startsWith("STOPPED"),
          "the status reads "+shell.statusBar()->currentMessage());
    save("exit-transcript.txt",shell.transcript->toPlainText().toUtf8());
    save("engine-stdout.txt",engine().stdoutBytes);
    save("engine-stderr.txt",engine().stderrBytes);

    log<<"RESULT "<<(passed?"PASS ":"FAIL ")<<count<<" checks\n";
    log.flush();
    return passed?0:1;
}

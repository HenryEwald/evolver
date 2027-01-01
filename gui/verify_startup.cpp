// 21ad: Startup options.  In the real window, each composable engine option is
// set with the Startup options dialog's named controls, the engine is
// restarted from the dialog, and a fixed script runs on fe/cube.fe.  The plain
// CLI is run with the same option list and the same input, and both must print
// the same lines (energies digit for digit at -p1) and end the same way.  -x
// and -w must stop at the same first error or warning.  A workspace saved with
// a composed profile and loaded again restarts the engine with that profile,
// the dialog shows it, and the same script gives the same transcript.
#include "engine.h"
#include "shell.h"
#include "settings/settingsstore.h"
#include "settings/settingswindow.h"
#include "startup.h"
#include "verify_historyoutput.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStatusBar>
#include <QTextStream>
#include <QTimer>
#include <QUrl>
#include <QtTest/QTest>

namespace {

// Output lines without the prompts the two front ends print differently: the
// CLI prints `Enter command: ` and the -Z pause text on standard output, the
// bridge publishes them as prompts.  What follows a prompt on its line stays.
QStringList lines(const QByteArray &bytes,bool maskAddresses=false)
{
    static const QRegularExpression prompt(
        "^((Enter command|more>|Enter new datafile name \\(none to continue, q to quit\\)): ?)+");
    static const QRegularExpression address("\\b(0x)?[0-9a-fA-F]{8,16}\\b");
    QStringList out;
    for(auto line : QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line.remove(prompt);
        if(line.trimmed()=="Hit ENTER to continue.") continue;
        if(maskAddresses) line.replace(address,"ADDR");
        if(line.trimmed().isEmpty()) continue;
        out<<line.trimmed();
    }
    return out;
}

struct Run { QByteArray out,err; int code=-1; bool exited=false; };

} // namespace

int verifyStartupOptions(Shell &shell,Engine &,const QString &,const QString &directory)
{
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
    auto ready=[&] { return wait([&] { return engine().finished ||
        (engine().ready && !engine().busy() && engine().inputContext().isEmpty()); }); };
    const QDir root(shell.engine->workingDirectory().isEmpty()?QDir::currentPath():
                    shell.engine->workingDirectory());
    const QString model=QFileInfo(root.filePath("fe/cube.fe")).absoluteFilePath();
    const QString cli=root.filePath("bin/evolver.exe");
    check(wait([&] { return engine().ready && engine().haveState; }),
          "the real engine reaches a ready boundary in the real window");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),
          "the real window is exposed");
    check(QFileInfo(cli).isFile(),"the plain CLI bin/evolver.exe is present");

    // Command files for -f, in the evidence directory (ASCII path: the plain
    // CLI opens files through the ANSI codepage).
    const QString scripts=QDir(QFileInfo(directory).absoluteFilePath()).filePath("scripts");
    QDir().mkpath(scripts);
    auto script=[&](const QString &name,const QByteArray &text) {
        QFile file(QDir(scripts).filePath(name));
        const bool ok=file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(text)==text.size();
        return ok?QDir::fromNativeSeparators(QFileInfo(file).absoluteFilePath()):QString();
    };
    const auto evolve=script("evolve.cmd",
        "g 5\nr\ng 5\nprintf \"STARTUP %.17g\\n\",total_energy\n");
    const auto error=script("error.cmd",
        "g 2\nrefine edge[100]\ng 2\nprintf \"AFTER %.17g\\n\",total_energy\n");
    const auto warning=script("warning.cmd",
        "g 2\ntorus_filled on\ng 2\nprintf \"AFTER %.17g\\n\",total_energy\n");
    check(!evolve.isEmpty() && !error.isEmpty() && !warning.isEmpty(),
          "command files evolve.cmd, error.cmd (ERROR 1200 on line 2) and warning.cmd "
          "(WARNING 2042 on line 2) written");

    auto waiting=[&] { return SettingsWindow::pendingRestartKeys(shell.settingsStore,shell.startupRunningValues()); };
    check(engine().options==QStringList{engineThreadOption()} && waiting().isEmpty(),
          "a new window with a default-thread engine and default settings has no change waiting for a restart ("+
          waiting().join(", ")+")");

    // ---- the dialog: reached from the toolbar and the Files dock ------------
    auto action=shell.findChild<QAction *>("startupOptionsAction");
    check(action!=nullptr,"the workspace toolbar has a Startup options action");
    if(action) action->trigger();
    auto dialog=shell.startupDialog;
    check(dialog && dialog->isVisible(),"Startup options opens the engine restart dialog");
    if(!dialog) { log<<"RESULT FAIL "<<count<<" checks\n"; return 1; }
    dialog->move(shell.pos()+QPoint(40,40));    // stays off the user's desktop
    QTest::qWait(200);
    check(dialog->current->text().contains("Running engine options: "+engineThreadOption()) &&
          dialog->current->text().contains("engine process id"),
          "the dialog shows the running engine's options and process id");
    auto filesButton=shell.filesDock?shell.filesDock->findChild<QPushButton *>("filesStartupOptions"):nullptr;
    check(filesButton!=nullptr,"the Files dock's launch profile has a Startup options button");
    if(filesButton) { dialog->hide(); QTest::mouseClick(filesButton,Qt::LeftButton); QTest::qWait(50); }
    check(dialog->isVisible(),"the Files dock button opens the same dialog");
    dialog->grab().save(QDir(directory).filePath("startup-dialog.png"));

    // Every control has a Manual button whose local page and anchor exist.
    const auto general=[&] {
        QFile file(root.filePath("doc/general.htm"));
        return file.open(QIODevice::ReadOnly)?QString::fromLatin1(file.readAll()):QString();
    }();
    const QStringList controls={"startupCommandFile","startupExitOnError","startupExitOnWarning",
        "startupEcho","startupPreserveIds","startupThreads","startupParserDebug",
        "startupMemoryDebug","startupErrorToken","startupLexFlag","startupPause"};
    for(const auto &name : controls) {
        auto manual=dialog->findChild<QPushButton *>(name+"Manual");
        auto effect=dialog->findChild<QLabel *>(name+"Effect");
        const QUrl url(manual?manual->property("manualUrl").toString():QString());
        check(manual && manual->isEnabled() && url.isLocalFile() &&
              QFileInfo(url.toLocalFile()).fileName()=="general.htm" &&
              QFileInfo(url.toLocalFile()).isFile() &&
              general.contains("name=\""+url.fragment()+"\"") &&
              effect && !effect->text().isEmpty(),
              name+": Manual opens doc/general.htm#"+url.fragment()+
              " (anchor exists) and the measured effect is stated");
    }
    for(int i=0;i<dialog->quantities->count();++i) {
        dialog->quantities->setCurrentIndex(i);
        auto manual=dialog->findChild<QPushButton *>("startupQuantitiesManual");
        const QUrl url(manual?manual->property("manualUrl").toString():QString());
        check(manual && url.isLocalFile() && general.contains("name=\""+url.fragment()+"\""),
              "named quantities choice '"+dialog->quantities->currentText()+"' ("+
              (dialog->quantities->currentData().toString().isEmpty()?QString("no option"):
               dialog->quantities->currentData().toString())+
              "): Manual opens doc/general.htm#"+url.fragment());
    }
    check(dialog->pause->isEnabled() && dialog->lexFlag->isEnabled() &&
          dialog->errorToken->isEnabled() && dialog->parserDebug->isEnabled() &&
          dialog->memoryDebug->isEnabled(),
          "every developer flag is composable: each was measured to behave the same "
          "under the bridge as in the CLI (-Z's pause arrives as a console prompt)");

    // Parse and compose round trip, including -w implying -x and kept options.
    {
        const QStringList recorded={"-p1","-i","-q","-w","-e","-d","-m","-E","-l","-Z","-Q",
                                    "-f",evolve};
        const auto profile=StartupProfile::parse(recorded);
        check(profile.exitOnError && profile.exitOnWarning && profile.kept==QStringList{"-Q"} &&
              profile.commandFile==evolve && profile.threads==1 && profile.quantities=="-q",
              "parse reads options as src/tmain.c does: -w sets -x too, -f takes the next "
              "argument, -Q (no control) is kept");
        check(profile.options()==recorded,"compose gives back the recorded list exactly");
        check(StartupProfile::parse({"-f"+evolve,"-a-"}).commandFile==evolve &&
              StartupProfile::parse({"-a-"}).quantities=="-a-",
              "-ffile (attached) and -a- are read like the engine reads them");
    }
    dialog->load({"-p1"});
    dialog->commandFile->setText(QDir::toNativeSeparators(root.filePath("no-such-file.cmd")));
    check(!dialog->restartButton->isEnabled() && dialog->status->text().contains("does not exist"),
          "a missing command file is refused before any restart, with the reason");
    dialog->commandFile->clear();

    // ---- one case: compose, restart from the dialog, run, compare with the CLI
    int caseNumber=0;
    auto runCase=[&](const QString &name,const std::function<void()> &set,
                     const QStringList &expected,const QStringList &inputs,
                     bool expectExit,bool maskAddresses=false) -> Run {
        ++caseNumber;
        dialog->load({"-p1"});
        set();
        const auto options=dialog->composed();
        check(options==expected,name+": the controls compose "+expected.join(' ')+
              " (got "+options.join(' ')+")");
        check(dialog->preview->text().contains("Engine options: "+expected.join(' ')),
              name+": the preview shows the composed list and the plain CLI equivalent");
        Engine *before=shell.engine;
        QTest::mouseClick(dialog->restartButton,Qt::LeftButton);
        const bool started=wait([&] { return shell.engine!=before; },5000);
        check(started && engine().options==expected,
              name+": Restart starts a new isolated engine with exactly those options");
        Run gui;
        // Wait for the startup boundary: ready, a prompt, or the process end.
        wait([&] { return engine().finished || engine().failed ||
            !engine().inputContext().isEmpty() || (engine().ready && engine().haveState); });
        QStringList sent;     // what this window sent, in order, for the CLI
        bool displaySent=false;
        auto settleDisplay=[&] {
            // The shell asks for a display once a model is present (D-030).
            // That `autodisplay on` is part of the input the CLI must get.
            if(displaySent || engine().finished) return;
            if(engine().ready && engine().stateValues.value("model_present").toBool()) {
                wait([&] { return engine().finished || engine().haveGeometry; },20000);
                sent<<"autodisplay on"; displaySent=true;
                ready();
            }
        };
        for(const auto &input : inputs) {
            if(engine().finished) break;
            if(engine().inputContext().isEmpty()) { settleDisplay(); ready(); }
            if(engine().finished) break;
            const auto target=shell.currentPrompt();
            if(!(target.context.isEmpty()?shell.dispatch(input,"21ad startup gate"):
                 shell.dispatchAnswer(input,"21ad startup gate",target))) {
                check(false,name+": dispatch "+input); break;
            }
            sent<<input;
            wait([&] { return engine().finished || !engine().inputContext().isEmpty() ||
                (engine().ready && !engine().busy()); });
            if(engine().inputContext().isEmpty()) ready();
        }
        if(!engine().finished && engine().inputContext().isEmpty()) settleDisplay();
        if(expectExit) wait([&] { return engine().finished; },20000);
        else {
            ready();
            QTest::qWait(300);
        }
        gui.exited=engine().finished && engine().hasExited();
        gui.code=engine().exitCode();
        QTest::qWait(200);
        gui.out=engine().stdoutBytes; gui.err=engine().stderrBytes;

        QProcess process;
        auto env=QProcessEnvironment::systemEnvironment();
        env.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                   QDir::toNativeSeparators(root.filePath("doc")));
        process.setProcessEnvironment(env);
        process.setWorkingDirectory(root.absolutePath());
        process.start(cli,QStringList(options)<<model);
        process.waitForStarted(10000);
        process.write((sent.join('\n')+(sent.isEmpty()?"":"\n")).toUtf8());
        process.closeWriteChannel();
        const bool done=process.waitForFinished(60000);
        Run plain; plain.out=process.readAllStandardOutput(); plain.err=process.readAllStandardError();
        plain.code=process.exitCode(); plain.exited=done;
        const auto tag=QString("case%1").arg(caseNumber,2,10,QChar('0'));
        save(tag+"-gui.out",gui.out); save(tag+"-gui.err",gui.err);
        save(tag+"-cli.out",plain.out); save(tag+"-cli.err",plain.err);
        gui.out=withoutHistoryDumps(shell,gui.out);
        save(tag+"-input.txt",("options: "+options.join(' ')+"\n"+sent.join('\n')+"\n").toUtf8());
        const auto go=lines(gui.out,maskAddresses);
        auto co=lines(plain.out,maskAddresses);
        if(options.contains("-Z")) {
            // The bridge exposes the pause through an input prompt event.
            check(co.removeOne("Pausing due to -Z option. Hit ENTER to continue."),
                  name+": the CLI prints its interactive pause prompt");
        }
        const auto ge=lines(gui.err,maskAddresses),ce=lines(plain.err,maskAddresses);
        check(!go.isEmpty() && go==co,name+": GUI engine and plain CLI print the same "+
              QString::number(go.size())+" standard output lines ("+tag+"-*.out)");
        check(ge==ce,name+": the same "+QString::number(ge.size())+" standard error lines"+
              (maskAddresses?QString(" (heap addresses masked)"):QString()));
        if(expectExit)
            check(gui.exited && plain.exited && gui.code==plain.code && gui.code!=0,
                  name+": both processes end themselves with exit code "+
                  QString::number(plain.code)+" (GUI engine "+QString::number(gui.code)+")");
        else
            check(!engine().finished && plain.exited && plain.code==0,
                  name+": the GUI engine is still running and the CLI finishes normally");
        return gui;
    };
    auto energy=[&](const Run &run,const QString &mark) {
        for(const auto &line : lines(run.out)) if(line.startsWith(mark)) return line;
        return QString();
    };
    const QStringList evolveInput={"g 5","r","g 5","printf \"STARTUP %.17g\\n\",total_energy"};

    auto base=runCase("no options beyond -p1",[] {},{"-p1"},evolveInput,false);
    const auto baseEnergy=energy(base,"STARTUP");
    // The step search tries the scale limit itself (FIX-262), so the fourth step after r ends at scale 0.400695,
    // nearer the minimum at 0.398 than the former 0.400918, and at a lower energy. The last step differs with it.
    // One residual scale in every pass (FIX-518 to 521) changed the path again: the former value was 4.9074906159670109.
    check(baseEnergy=="STARTUP 4.907498402414987",
          "baseline: g 5; r; g 5 gives "+baseEnergy);

    auto fromFile=runCase("-f command file",[&] { dialog->commandFile->setText(evolve); },
        {"-p1","-f",evolve},{},false);
    check(energy(fromFile,"STARTUP")==baseEnergy,
          "-f: the file's commands run before the console and print the same energy digit "
          "for digit ("+energy(fromFile,"STARTUP")+")");

    runCase("-x with an error in the command file",[&] {
        dialog->exitOnError->click(); dialog->commandFile->setText(error); },
        {"-p1","-x","-f",error},{},true);
    check(engine().exitCode()==1200 && QString::fromUtf8(engine().stderrBytes).contains("ERROR 1200"),
          "-x: both stop at the same first error, ERROR 1200 on line 2 of error.cmd");
    check(shell.statusBar()->currentMessage().startsWith("ENDED: the startup option -x"),
          "-x: the window reports why the engine ended ("+shell.statusBar()->currentMessage()+")");
    runCase("-x with an error typed in the console",[&] { dialog->exitOnError->setChecked(true); },
        {"-p1","-x"},{"g 2","refine edge[100]","g 2"},true);

    runCase("-w with a warning in the command file",[&] {
        dialog->exitOnWarning->click(); dialog->commandFile->setText(warning); },
        {"-p1","-w","-f",warning},{},true);
    check(engine().exitCode()==2042 && QString::fromUtf8(engine().stderrBytes).contains("WARNING 2042"),
          "-w: both stop at the same first warning, WARNING 2042 on line 2 of warning.cmd");
    check(dialog->exitOnError->isChecked() && !dialog->exitOnError->isEnabled(),
          "-w checks and locks -x, because the engine sets exit_after_error with it");
    auto xWarning=runCase("-x does not stop at a warning",[&] {
        dialog->exitOnError->setChecked(true); dialog->commandFile->setText(warning); },
        {"-p1","-x","-f",warning},{},false);
    check(energy(xWarning,"AFTER")=="AFTER 5.1124931277273999",
          "-x alone runs past WARNING 2042 to the end of the file in both ("+energy(xWarning,"AFTER")+")");

    auto echoed=runCase("-e echo",[&] { dialog->echo->setChecked(true); },
        {"-p1","-e"},evolveInput,false);
    check(lines(echoed.out).contains("g 5") && lines(echoed.out).contains("autodisplay on") &&
          energy(echoed,"STARTUP")==baseEnergy,
          "-e: every input line, including the window's autodisplay on, is echoed; energy unchanged");

    const QStringList quantityInput={"show_all_quantities on","Q","g 5",
                                     "printf \"STARTUP %.17g\\n\",total_energy"};
    auto all=runCase("-q convert to named quantities",[&] {
        dialog->quantities->setCurrentIndex(dialog->quantities->findData("-q")); },
        {"-p1","-q"},quantityInput,false);
    check(lines(all.out).contains("Converting to all named quantities...Done.") &&
          lines(all.out).join('\n').contains("body_1_vol") &&
          lines(all.out).join('\n').contains("default_area"),
          "-q: show_all_quantities on; Q lists default_area and body_1_vol in both "
          "(`list quantities` is SYNTAX ERROR 1899 in both, so Q is the listing)");
    auto plainQ=runCase("default quantities",[] {},{"-p1"},quantityInput,false);
    check(!lines(plainQ.out).join('\n').contains("body_1_vol"),
          "without -q the same Q lists no converted quantity");
    runCase("-a auto convert (the default made explicit)",[&] {
        dialog->quantities->setCurrentIndex(dialog->quantities->findData("-a")); },
        {"-p1","-a"},{"lagrange 1","print 5"},false);
    auto never=runCase("-a- never auto convert",[&] {
        dialog->quantities->setCurrentIndex(dialog->quantities->findData("-a-")); },
        {"-p1","-a-"},{"lagrange 1","print 5"},false);
    check(QString::fromUtf8(never.err).contains("ERROR 1797"),
          "-a-: lagrange 1 is ERROR 1797 (no automatic conversion) in both");

    runCase("-i keep datafile element numbers",[&] { dialog->preserveIds->setChecked(true); },
        {"-p1","-i"},{"list vertex where id < 4"},false);
    runCase("-d parser trace",[&] { dialog->parserDebug->setChecked(true); },
        {"-p1","-d"},{"print 5"},false);
    runCase("-m memory debugging",[&] { dialog->memoryDebug->setChecked(true); },
        {"-p1","-m"},{"g 2"},false,true);
    auto token=runCase("-E generated error token",[&] { dialog->errorToken->setChecked(true); },
        {"-p1","-E"},{"","print 5"},false);
    check(QString::fromUtf8(token.err).contains("SYNTAX ERROR 1106") &&
          QString::fromUtf8(token.err).contains("ERROR 1325"),
          "-E: the datafile load fails at the generated token in both");
    auto lex=runCase("-l lexer flag",[&] { dialog->lexFlag->setChecked(true); },
        {"-p1","-l"},evolveInput,false);
    check(lines(lex.out)==lines(base.out),
          "-l: the transcript equals the one without -l (just_lex_flag is never read)");

    // -Z: the pause arrives as a console prompt with the engine's process id
    // on show, and the reply continues the startup.
    {
        dialog->load({"-p1"});
        dialog->pause->setChecked(true);
        Engine *before=shell.engine;
        QTest::mouseClick(dialog->restartButton,Qt::LeftButton);
        wait([&] { return shell.engine!=before; },5000);
        const bool prompted=wait([&] { return engine().inputContext()=="other" &&
                             engine().promptFor().contains("Hit ENTER to continue."); });
        check(prompted,"-Z: the engine's pause is published as a console prompt ("+
              engine().promptFor().trimmed()+", input context "+engine().inputContext()+")");
        QTest::qWait(1200);
        auto profile=shell.filesDock?shell.filesDock->findChild<QLabel *>("filesLaunchProfile"):nullptr;
        check(profile && profile->toolTip().contains("Engine process id: "+
                                                   QString::number(engine().childProcessId())),
              "-Z: the Files dock shows the process id a debugger attaches to");
    }
    auto paused=runCase("-Z pause for a debugger",[&] { dialog->pause->setChecked(true); },
        {"-p1","-Z"},QStringList{""}+evolveInput,false);
    check(energy(paused,"STARTUP")==baseEnergy,
          "-Z: after the reply the session runs as without -Z ("+energy(paused,"STARTUP")+")");

    // ---- workspace: save a composed profile, reopen it ----------------------
    const QStringList profileOptions={"-p1","-q","-x","-e","-f",evolve};
    auto first=runCase("workspace profile -q -x -e -f",[&] {
        dialog->quantities->setCurrentIndex(dialog->quantities->findData("-q"));
        dialog->exitOnError->setChecked(true); dialog->echo->setChecked(true);
        dialog->commandFile->setText(evolve); },
        profileOptions,{"show_all_quantities on","Q"},false);
    const auto workspace=QDir(QFileInfo(directory).absoluteFilePath()).filePath("startup.evw");
    QFile::remove(workspace);
    check(shell.saveWorkspace(workspace),"the workspace is saved with the composed profile");
    QFile saved(workspace);
    const auto savedText=saved.open(QIODevice::ReadOnly)?QString::fromUtf8(saved.readAll()):QString();
    check(savedText.contains("\"-q\"") && savedText.contains("\"-x\"") && savedText.contains("\"-f\""),
          "the workspace file records the option list");
    dialog->load({"-p1"});
    {
        Engine *before=shell.engine;
        QTest::mouseClick(dialog->restartButton,Qt::LeftButton);
        wait([&] { return shell.engine!=before; },5000);
        ready();
        check(engine().options==QStringList{"-p1"},"the engine is restarted with a different profile (-p1)");
    }
    Engine *before=shell.engine;
    check(shell.loadWorkspace(workspace),"the workspace loads");
    check(wait([&] { return shell.engine!=before; },5000) && engine().options==profileOptions,
          "loading it restarts the engine with the recorded profile "+engine().options.join(' '));
    check(waiting().isEmpty(),"the loaded profile is not a change waiting for a restart ("+waiting().join(", ")+")");
    wait([&] { return engine().ready && engine().haveGeometry; });
    wait([&] { return shell.pendingWorkspace.isEmpty(); });
    ready();
    shell.showStartupOptions();
    check(dialog->commandFile->text()==QDir::toNativeSeparators(evolve) &&
          dialog->exitOnError->isChecked() && dialog->echo->isChecked() &&
          dialog->quantities->currentData().toString()=="-q" && dialog->threads->value()==1 &&
          !dialog->exitOnWarning->isChecked() && !dialog->pause->isChecked(),
          "the reopened dialog shows the restored profile in its controls");
    for(const auto &input : QStringList{"show_all_quantities on","Q"}) {
        ready(); shell.dispatch(input,"21ad startup gate");
        wait([&] { return engine().ready && !engine().busy(); });
    }
    ready(); QTest::qWait(300);
    // The workspace restores its recorded camera in the viewport only, so -e
    // echoes no view_matrix assignment and the transcript is the first one.
    const auto again=lines(withoutHistoryDumps(shell,engine().stdoutBytes));
    save("workspace-reopened.out",engine().stdoutBytes);
    check(again==lines(first.out),"the same restart and script give the same transcript ("+
          QString::number(again.size())+" lines, no camera assignments echoed)");
    check(lines(engine().stderrBytes)==lines(first.err),"and the same standard error");

    // Restart engine after -x ended it keeps the profile.
    runCase("-x ends the engine for Restart engine",[&] {
        dialog->exitOnError->setChecked(true); dialog->commandFile->setText(error); },
        {"-p1","-x","-f",error},{},true);
    auto restart=shell.findChild<QAction *>("restartEngineAction");
    before=shell.engine;
    if(restart) restart->trigger();
    check(wait([&] { return shell.engine!=before; },5000) &&
          engine().options==QStringList({"-p1","-x","-f",error}),
          "Restart engine after -x ended the engine starts it again with the same profile");
    wait([&] { return engine().finished; },20000);

    // FIX-330: Restart engine applies the values that wait in Settings.
    const QString threadsKey="engineStartup/threads",fileKey="engineStartup/commandFile";
    auto store=shell.settingsStore;
    shell.showSettingsWindow("startup");
    auto settings=shell.settingsWindow;
    settings->move(shell.pos()+QPoint(40,40));    // stays off the user's desktop
    auto restartNow=settings->findChild<QPushButton *>("settingsRestartNow");
    check(restartNow!=nullptr,"Settings has a Restart engine button");
    // Answers the question about a running engine and returns whether it came.
    auto restartWith=[&](auto press) {
        bool asked=false;
        QTimer answer; answer.setInterval(50);
        QObject::connect(&answer,&QTimer::timeout,[&] {
            for(auto *top : QApplication::topLevelWidgets())
                if(auto *box=qobject_cast<QMessageBox *>(top); box && box->isVisible() && box->button(QMessageBox::Yes)) {
                    asked=true; box->button(QMessageBox::Yes)->click();
                }
        });
        answer.start();
        before=shell.engine;
        press();
        wait([&] { return shell.engine!=before; },2000);
        return asked;
    };
    store->setValue(threadsKey,2);
    check(settings->restartBannerShown() && waiting()==QStringList{threadsKey},"2 threads wait for a restart");
    bool asked=restartWith([&] { if(restartNow) restartNow->click(); });
    check(!asked && shell.engine!=before && engine().options==QStringList({"-p2","-x","-f",error}),
          "Settings > Restart engine starts an ended engine with -p2 and its other options ("+
          engine().options.join(' ')+")");
    check(waiting().isEmpty() && !settings->restartBannerShown(),"then no change waits and the banner is hidden");
    wait([&] { return engine().finished; },20000);

    dialog->load({"-p1"});
    QTest::mouseClick(dialog->restartButton,Qt::LeftButton);
    wait([&] { return engine().options==QStringList{"-p1"}; },5000);
    ready();
    auto threadCount=[&] {
        wait([&] { return engine().ready && engine().haveState; },20000);
        return engine().stateValues.value("capabilities").toObject().value("thread_count").toVariant().toInt();
    };
    check(threadCount()==1,"the -p1 engine reports 1 thread");
    store->setValue(threadsKey,2);
    asked=restartWith([&] { if(restartNow) restartNow->click(); });
    check(asked && shell.engine!=before && engine().options==QStringList{"-p2"},
          "Settings > Restart engine asks, then replaces a running engine with -p2 ("+engine().options.join(' ')+")");
    ready();
    check(threadCount()==2,"and that engine reports 2 threads ("+QString::number(threadCount())+")");
    store->setValue(fileKey,"no such file.cmd");
    asked=restartWith([&] { if(restart) restart->trigger(); });
    check(!asked && shell.engine==before && dialog->isVisible() && dialog->status->text().contains("does not exist"),
          "a missing command file keeps the engine and opens Startup options with the reason ("+dialog->status->text()+")");
    dialog->hide();
    store->setValue(fileKey,QDir::toNativeSeparators(evolve));
    store->setValue(threadsKey,1);
    asked=restartWith([&] { if(restart) restart->trigger(); });
    check(asked && shell.engine!=before && engine().options==QStringList({"-p1","-f",evolve}) && waiting().isEmpty(),
          "the toolbar's Restart engine applies the waiting thread count and command file ("+
          engine().options.join(' ')+")");
    ready();
    settings->hide();

    dialog->load({"-p1"});
    before=shell.engine;
    QTest::mouseClick(dialog->restartButton,Qt::LeftButton);
    wait([&] { return shell.engine!=before; },5000);
    check(ready() && engine().options==QStringList{"-p1"},"the gate leaves a -p1 engine running");
    dialog->hide();

    log<<"RESULT "<<(passed?"PASS ":"FAIL ")<<count<<" checks\n";
    log.flush();
    return passed?0:1;
}

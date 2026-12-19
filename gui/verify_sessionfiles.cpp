// 21af: real Files controls, independent typed engine and fresh CLI replay.
#include "actions.h"
#include "commandhistory.h"
#include "engine.h"
#include "shell.h"
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QTemporaryDir>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

namespace {
QByteArray read(const QString &path)
{
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
QString normalized(QByteArray bytes)
{
    QString text=QString::fromUtf8(bytes).replace("\r\n","\n");
    // logfile includes the prompt in CLI sessions, but the bridge publishes it.
    text.remove(QRegularExpression("Enter command: *"));
    // Separate processes retain different amounts of allocator storage
    // after loading files and saving History states. Keep the memory line
    // and compare all model counts, commands, diagnostics and solver output.
    text.replace(QRegularExpression("^Total data memory: [0-9]+ KB, or [0-9]+ MB\\.$",
                                    QRegularExpression::MultilineOption),"Total data memory: <process>");
    return text;
}
QStringList energies(const QByteArray &bytes)
{
    QStringList values;
    const QRegularExpression rx("energy:\\s*([-+0-9.eE]+)");
    auto matches=rx.globalMatch(QString::fromUtf8(bytes));
    while(matches.hasNext()) values<<matches.next().captured(1);
    return values;
}
}

int verifySessionFiles(Shell &shell,Engine &active,const QString &executable,const QString &directory)
{
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile f(QDir(directory).filePath(name));
        return f.open(QIODevice::WriteOnly|QIODevice::Truncate) && f.write(bytes)==bytes.size();
    };
    auto wait=[&](auto condition,int timeout=30000) {
        QElapsedTimer timer; timer.start();
        while(!condition() && timer.elapsed()<timeout) QTest::qWait(20);
        return condition();
    };
    auto idle=[](Engine &e) { return e.ready && !e.busy() && e.inputContext().isEmpty(); };
    auto settle=[&](Engine &e) { return wait([&] { return idle(e); }) &&
        wait([&] { QTest::qWait(150); return idle(e); }); };
    auto typed=[&](Engine &e,const QString &text) { return e.submit(text) && settle(e); };
    const QDir root(active.workingDirectory());
    const QString model=root.filePath("fe/cube.fe");
    check(settle(active),"real engine ready in the real window");
    check(shell.isVisible() && shell.windowHandle() && shell.windowHandle()->isExposed(),"real window exposed off desktop");
    QTemporaryDir sandbox;
    check(sandbox.isValid(),"temporary directory for all engine side effects");
    const QDir temp(sandbox.path());
    auto write=[&](const QString &name,const QByteArray &bytes) {
        QFile f(temp.filePath(name)); return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size();
    };
    auto cube=read(model); const auto section=cube.indexOf("\nread");
    check(section>0 && write("loaded.fe",cube.left(section)+"\nread\nprint \"21af read section\"\n"),"datafile fixture has a marked read section");
    check(write("inner.cmd","print \"21af nested\"\n") && write("outer.cmd","read \"inner.cmd\"\n"),"nested read fixtures written");
    Engine second(nullptr); second.options=active.options;
    second.launch(executable,model,root.absolutePath());
    check(settle(second) && typed(second,"autodisplay on"),"independent real engine for typed equivalence");
    shell.filesDock->show(); shell.filesDock->raise(); QTest::qWait(100);
    auto click=[&](const QString &name) {
        auto button=shell.filesDock->findChild<QPushButton *>(name);
        if(!button || !button->isEnabled()) return false;
        auto scroll=shell.filesDock->findChild<QScrollArea *>();
        if(scroll) scroll->ensureWidgetVisible(button);
        QTest::qWait(20); QTest::mouseClick(button,Qt::LeftButton); return settle(active);
    };
    auto anchor=[&](const QString &url) {
        QUrl u(url); const auto bytes=read(u.toLocalFile());
        return u.isLocalFile() && bytes.contains(("name=\""+u.fragment()+"\"").toUtf8());
    };
    for(const auto &id : {"session.read","startup.load",
                         "session.logfile","session.logfile_off","session.keylogfile","session.keylogfile_off"}) {
        const auto *spec=Actions::find(id);
        check(spec && anchor(Actions::manualUrl(*spec,Actions::documentationRoot())),QString(id)+": reachable manual anchor");
    }
    auto scope=shell.filesDock->findChild<QComboBox *>("filesReadScope");
    auto path=shell.filesDock->findChild<QLineEdit *>("filesReadPath");
    check(scope && scope->count()==4 && path,"Files has all four named file scopes");
    if(!scope || !path) return 1;
    // A load replaces the fixture; addload doubles it without running its read section.
    for(const auto &id : {"read","load","permload","addload"}) {
        scope->setCurrentIndex(scope->findData(id));
        path->setText(temp.filePath(QString(id)=="read"?"outer.cmd":"loaded.fe"));
        QString error;
        const auto command=Actions::preview(Actions::fileReadAction(id),{{"path",path->text()}},&error);
        auto preview=shell.filesDock->findChild<QLabel *>("filesReadPreview");
        auto manual=shell.filesDock->findChild<QPushButton *>("filesReadManual");
        check(preview && preview->text()==command && manual && anchor(manual->property("manualUrl").toString()),QString(id)+": preview and manual follow scope");
        if(QString(id)=="permload") {
            const auto before=active.stateValues;
            check(!shell.filesDock->findChild<QPushButton *>("filesReadRun")->isEnabled() &&
                  active.stateValues.value("capabilities").toObject().value("permload").isBool() &&
                  !active.stateValues.value("capabilities").toObject().value("permload").toBool() &&
                  shell.filesDock->findChild<QLabel *>("filesReadNote")->text().contains(
                      active.stateValues.value("capabilities").toObject().value("permload_reason").toString()),
                  "permload control unavailable with the engine's published capability reason");
            const auto errors=second.stderrBytes.size();
            check(typed(second,command) && second.stderrBytes.mid(errors).contains("3364") &&
                  before.value("counts")==second.stateValues.value("counts") &&
                  before.value("total_energy")==second.stateValues.value("total_energy"),
                  "typed permload refuses with 3364, loading nothing and changing no energy or counts");
            const auto permanent=second.stderrBytes.size();
            check(typed(second,"probe_perm ::= { "+command+" }; probe_perm") &&
                  second.stderrBytes.mid(permanent).contains("3364"),"permanent-defined permload is also engine error 3364");
            QProcess refusal;
            refusal.setWorkingDirectory(root.absolutePath());
            refusal.start(root.filePath("bin/evolver.exe"),{"-p1",model});
            refusal.waitForStarted(5000);
            refusal.write((command+"\nprobe_perm ::= { "+command+" }\nprobe_perm\nq\nq\n").toUtf8());
            refusal.closeWriteChannel();
            const bool ended=wait([&] { return refusal.state()==QProcess::NotRunning; });
            if(!ended) { refusal.kill(); refusal.waitForFinished(5000); }
            const auto refusedErrors=refusal.readAllStandardError();
            save("cli-permload-stderr.txt",refusedErrors); save("cli-permload.txt",refusal.readAllStandardOutput());
            check(ended && refusedErrors.count("3364")==2,"plain CLI refuses bare and permanent-defined permload with the same 3364");
            save("permload-state.json",QJsonDocument(active.stateValues).toJson());
            continue;
        }
        const auto before=active.stdoutBytes.size();
        check(click("filesReadRun") && shell.historyRecords.value(shell.lastAppliedRow).command==command,QString(id)+": form dispatches exact preview through History");
        check(typed(second,command),QString(id)+": typed command finishes in independent engine");
        const auto a=active.stateValues,b=second.stateValues;
        check(a.value("counts")==b.value("counts") && a.value("total_energy")==b.value("total_energy"),
              QString(id)+": element counts and energy equal typed engine, energy "+a.value("total_energy").toString());
        save(QString(id)+"-state.json",QJsonDocument(a).toJson());
        if(QString(id)=="read")
            check(active.stdoutBytes.mid(before).contains("21af nested"),"read keeps the interpreter's relative nested-file resolution");
        else if(QString(id)=="addload") {
            check(!active.stdoutBytes.mid(before).contains("21af read section"),"addload skips the incoming read section");
            check(shell.modelOrigin==Shell::ModelOrigin::Program && shell.modelLoadBytes.isEmpty(),"combined model is not presented as a single saved generator");
        } else check(active.stdoutBytes.mid(before).contains("21af read section"),QString(id)+": new read section runs");
    }
    check(shell.openModel(model) && settle(active) && typed(second,"load "+Actions::quoteString(model)),"both engines reset to cube before logging");
    const auto start=active.stdoutBytes.size();
    for(const auto &kind : {QString("transcript"),QString("keystrokes")}) {
        const QString id=kind=="transcript"?"session.logfile":"session.keylogfile";
        auto name=shell.filesDock->findChild<QLineEdit *>("filesLogPath_"+kind);
        auto manual=shell.filesDock->findChild<QPushButton *>("filesLogManual_"+kind);
        check(name && manual && anchor(manual->property("manualUrl").toString()),kind+": named file and manual controls");
        if(!name) return 1;
        name->setText(temp.filePath("gui-"+kind+".log"));
        check(click("filesLogStart_"+kind),kind+": Start control finishes");
        check(typed(second,QString(Actions::find(id)->commandTemplate).replace("{path}",Actions::quoteString(temp.filePath("typed-"+kind+".log")))),kind+": typed Start finishes");
        const auto record=active.stateValues.value("session_logs").toObject().value(kind).toObject();
        auto state=shell.filesDock->findChild<QLabel *>("filesLogState_"+kind);
        check(record.value("active").toBool() && record.value("path").toString()==QDir::fromNativeSeparators(name->text()) && state && state->text().startsWith("Active:"),kind+": visible state follows published active flag and path");
    }
    const auto history=shell.historyRecords.size();
    check(shell.dispatch("g 5; r; g 5","Console") && settle(active) && typed(second,"g 5; r; g 5"),"both logged engines run g 5; r; g 5");
    const auto energy=active.stateValues.value("total_energy").toString();
    check(energy==second.stateValues.value("total_energy").toString(),"logged engines final energy equal: "+energy);
    check(shell.historyRecords.size()==history+1,"rendering log state sends no extra commands");
    for(const auto &kind : {QString("transcript"),QString("keystrokes")}) {
        const QString id=kind=="transcript"?"session.logfile":"session.keylogfile";
        check(click("filesLogStop_"+kind) && typed(second,Actions::find(id+"_off")->commandTemplate),kind+": Stop control and typed Stop finish");
        auto state=shell.filesDock->findChild<QLabel *>("filesLogState_"+kind);
        check(!active.stateValues.value("session_logs").toObject().value(kind).toObject().value("active").toBool() && state && state->text()=="Stopped",kind+": published and visible state stopped");
        save("gui-"+kind+".log",read(temp.filePath("gui-"+kind+".log")));
        save("typed-"+kind+".log",read(temp.filePath("typed-"+kind+".log")));
    }
    auto guiLog=normalized(read(temp.filePath("gui-transcript.log")));
    auto typedLog=normalized(read(temp.filePath("typed-transcript.log")));
    guiLog.replace("gui-keystrokes.log","KEYLOG"); typedLog.replace("typed-keystrokes.log","KEYLOG");
    check(!guiLog.isEmpty() && guiLog==typedLog,"transcript log equals independent typed session (log path and process memory normalized)");
    const auto keys=read(temp.filePath("gui-keystrokes.log"));
    check(!keys.isEmpty() && keys==read(temp.filePath("typed-keystrokes.log")),"keystroke logs equal byte for byte");
    QProcess cli;
    cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1","-f",temp.filePath("gui-keystrokes.log"),model});
    check(cli.waitForStarted(5000),"fresh CLI starts with the keystroke log as command file");
    cli.write("q\nq\n"); cli.closeWriteChannel();
    const bool exited=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!exited) { cli.kill(); cli.waitForFinished(5000); }
    const auto replay=cli.readAllStandardOutput(); save("cli-replay.txt",replay);
    save("cli-replay-stderr.txt",cli.readAllStandardError());
    const auto expected=energies(active.stdoutBytes.mid(start));
    check(exited && cli.exitCode()==0 && expected.size()==10 && expected==energies(replay),"fresh CLI replays all ten energies digit for digit");
    // A successful protocol outcome is not evidence that fopen succeeded.
    for(const auto &kind : {QString("transcript"),QString("keystrokes")}) {
        const QString id=kind=="transcript"?"session.logfile":"session.keylogfile";
        auto name=shell.filesDock->findChild<QLineEdit *>("filesLogPath_"+kind);
        name->setText(temp.absolutePath()); // fopen of an existing directory fails; path validation permits it.
        check(click("filesLogStart_"+kind) && !active.stateValues.value("session_logs").toObject().value(kind).toObject().value("active").toBool(),kind+": failed open remains stopped despite command outcome ok");
        check(typed(active,QString(Actions::find(id)->commandTemplate).replace("{path}",Actions::quoteString(temp.filePath("typed-control-"+kind+".log")))) &&
              shell.filesDock->findChild<QLabel *>("filesLogState_"+kind)->text().startsWith("Active:"),kind+": typed start updates the same visible state");
        check(click("filesLogStop_"+kind),kind+": control stops a log started from typed input");
    }
    // Append behaviour and Unicode paths use the bridge, not ANSI CLI filenames.
    const QString unicode=temp.filePath(QString::fromUtf8("log é space.txt"));
    check(write(QString::fromUtf8("log é space.txt"),"sentinel\n") &&
          typed(active,"logfile "+Actions::quoteString(unicode)) &&
          typed(active,"print 2104") && typed(active,"logfile off") && read(unicode).startsWith("sentinel\n"),"Unicode spaced path appends without replacing existing bytes");
    auto legacyName=shell.filesDock->findChild<QLineEdit *>("filesLegacyLogPath");
    auto legacyManual=shell.filesDock->findChild<QPushButton *>("filesLegacyLogManual");
    check(legacyName && legacyManual && anchor(legacyManual->property("manualUrl").toString()),"F has its own named control and single.htm#F manual link");
    if(legacyName) {
        legacyName->setText(temp.filePath("gui-F.log"));
        check(click("filesLegacyLogToggle") && active.stateValues.value("session_logs").toObject().value("legacy_commands_active").toBool(),"F control answers only its planned filename prompt and publishes active");
        check(second.submit("'F'") && wait([&] { return second.promptFor().contains("Name of log file:"); }) &&
              second.submit(temp.filePath("typed-F.log")) && settle(second),"typed F session answers the same engine prompt");
        check(typed(active,"g 1") && typed(second,"g 1"),"F logs a parsed evolution command in both engines");
        check(click("filesLegacyLogToggle") && typed(second,"'F'"),"F control and typed F stop the separate parsed-command logs");
        const auto f=read(temp.filePath("gui-F.log"));
        save("gui-F.log",f); save("typed-F.log",read(temp.filePath("typed-F.log")));
        check(!f.isEmpty() && f==read(temp.filePath("typed-F.log")) && !f.contains("energy:"),"F logs match byte for byte and contain commands without output");
        const auto before=shell.historyRecords.size();
        check(click("filesLegacyLogToggle") && shell.historyRecords.size()==before &&
              read(temp.filePath("gui-F.log"))==f,"F control refuses an existing filename before the engine can replace it");
    }
    check(shell.dispatch("quit","Console") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    check(active.stateValues.contains("session_logs") &&
          !shell.filesDock->findChild<QPushButton *>("filesLogStart_transcript")->isEnabled(),"log state published without model; controls disabled at file-name prompt");
    shell.openModel(model); settle(active);
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    shell.grab().save(QDir(directory).filePath("window.png"));
    second.stop(); wait([&] { return second.finished; },5000);
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<" ("<<count<<" checks)\n";
    return passed?0:1;
}

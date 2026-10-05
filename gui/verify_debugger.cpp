// 21ax: Program dock breakpoints, the Debug prompt answers, abort, exprint
// and alice versus an independent engine and a fresh CLI.
#include "actions.h"
#include "engine.h"
#include "programs.h"
#include "shell.h"
#include "viewport.h"
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QTextStream>
#include <QRegularExpression>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

using namespace Authoring;

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}
int verifyDebugger(Shell &shell,Engine &active,const QString &executable,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok;
    };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile f(out.filePath(name)); return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size();
    };
    auto wait=[&](auto condition,int limit=60000) {
        QElapsedTimer t; t.start();
        while(!condition() && t.elapsed()<limit) QTest::qWait(20);
        return condition();
    };
    auto settle=[&](Engine &e) {
        return wait([&] { return e.ready && !e.busy() && e.inputContext().isEmpty(); }) &&
               (QTest::qWait(120),e.ready && !e.busy());
    };
    auto typed=[&](Engine &e,const QString &text) { return e.submit(text) && settle(e); };
    auto atDebug=[&](Engine &e) {
        return wait([&] { return !e.inputContext().isEmpty() && e.promptFor().startsWith("Debug"); });
    };
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real Qt window exposed off desktop");
    check(shell.viewport->isValid(),"real GPU context");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    const QDir root(active.workingDirectory());
    Engine second(nullptr); second.options=active.options;
    second.launch(executable,root.filePath("fe/cube.fe"),root.absolutePath());
    check(settle(second),"independent engine at identical thread count");
    check(active.options==second.options && active.options.contains("-p1"),"both engines run -p1");
    QStringList script,segments;
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    auto breakpoints=[&](Engine &e) { return e.stateValues.value("breakpoints").toArray(); };
    auto manualReachable=[&](const QString &id) {
        const auto *spec=Actions::find(id);
        const QUrl url(Actions::manualUrl(*spec,Actions::documentationRoot()));
        return read(url.toLocalFile()).contains(("name=\""+url.fragment()+"\"").toUtf8());
    };
    auto click=[&](QPushButton *b) { if(b) { QTest::mouseClick(b,Qt::LeftButton); QTest::qWait(60); } return b!=nullptr; };
    auto findForm=[&](const QString &id) -> ActionForm * {
        for(auto child:shell.children()) if(child->objectName()=="actionForm_"+id)
            if(auto found=dynamic_cast<ActionForm *>(child); found && found->isVisible()) return found;
        return nullptr;
    };
    // Output of both engines since the given offsets, compared and saved.
    // An error names the line of the engine's own input stream ("source file
    // stdin, line N"); each engine counts its own input, so N is masked.
    auto mask=[](const QByteArray &bytes) {
        static const QRegularExpression where("\\(source file stdin, line [0-9]+\\)");
        return QString::fromUtf8(bytes).replace(where,"(source file stdin, line <n>)").toUtf8();
    };
    auto same=[&](const QString &name,qsizetype a,qsizetype b,qsizetype ea,qsizetype eb) {
        const auto ga=active.stdoutBytes.mid(a),gb=second.stdoutBytes.mid(b);
        save(name+"-gui-out.txt",ga); save(name+"-typed-out.txt",gb);
        save(name+"-gui-err.txt",active.stderrBytes.mid(ea)); save(name+"-typed-err.txt",second.stderrBytes.mid(eb));
        check(ga==gb && mask(active.stderrBytes.mid(ea))==mask(second.stderrBytes.mid(eb)),name+": identical stdout and stderr");
        segments<<name;
        return ga;
    };
    struct Mark { qsizetype a,b,ea,eb; };
    auto mark=[&]() { return Mark{active.stdoutBytes.size(),second.stdoutBytes.size(),active.stderrBytes.size(),second.stderrBytes.size()}; };

    shell.setAuthorMode(true);
    auto *panel=shell.programPanel;
    check(panel && shell.programDock && panel->breakpointButton && panel->debugStep && panel->debugContinue &&
          panel->debugAbort && panel->debugWhereami && panel->exprintButton && panel->debugCall && panel->debugStatus,
          "Program dock carries the Debugging controls");
    shell.programDock->show(); shell.programDock->raise(); QTest::qWait(100);
    const QString text=
        "// 21ax breakpoint fixture\n"
        "pp := {\n"
        "  printf \"first %g\\n\", total_energy;\n"
        "  g 2;\n"
        "  printf \"second %g\\n\", total_energy;\n"
        "  g 1;\n"
        "  printf \"third\\n\";\n"
        "}\n"
        "qq := { printf \"outer\\n\"; pp; printf \"outer done\\n\"; }\n";
    panel->sourceView->setPlainText(text); QTest::qWait(400);
    click(panel->applyTextButton);
    check(!panel->textPending(),"program text applied as blocks");
    const auto &doc=[&]() -> const ProgramDocument & { return panel->editor.program(); };
    // The blocks the gate selects.
    AuthorId ppId,qqId,secondId;
    std::function<void(const QVector<Statement> &)> walk=[&](const QVector<Statement> &list) {
        for(const auto &st : list) {
            const auto *v=doc().variable(st.variable);
            if(st.kind==Statement::Kind::Command && v && v->name=="pp") ppId=st.authorId;
            if(st.kind==Statement::Kind::Command && v && v->name=="qq") qqId=st.authorId;
            if(st.kind==Statement::Kind::Printf && st.format.startsWith("second")) secondId=st.authorId;
            walk(st.body);
        }
    };
    walk(doc().statements);
    check(!ppId.isEmpty() && !qqId.isEmpty() && !secondId.isEmpty(),"pp, qq and pp's second printf are blocks");
    // Before any Run, a breakpoint has no file line.
    panel->selectBlock(secondId); click(panel->breakpointButton);
    check(panel->debugStatus->text().contains("Run the program first") && !findForm("debug.breakpoint"),"breakpoint before Run is refused with its reason");
    // Run in the simulation; the independent engine reads the same file.
    check(click(panel->run) && wait([&] { return !panel->runPending(); }) && settle(active),"Run in simulation completes");
    const QString runFile=panel->runPath;
    check(!runFile.isEmpty() && QFileInfo::exists(runFile),"Run wrote its command file");
    save("program.cmd",read(runFile));
    check(typed(second,"read "+Actions::quoteString(runFile)),"independent engine reads the same file");
    script<<"read "+Actions::quoteString(out.filePath("program.cmd"));
    int expected=0;
    {
        const auto lines=read(runFile).split('\n');
        for(int i=0;i<lines.size();++i) if(lines[i].contains("printf \"second")) { expected=i+1; break; }
    }
    check(expected>0,"second printf found on file line "+QString::number(expected));
    const QString setCommand=QString("breakpoint pp %1").arg(expected);
    auto formFrom=[&](QPushButton *button,const QString &id,const QString &command) {
        panel->selectBlock(secondId); click(button);
        auto form=findForm(id);
        check(form && form->command()==command && manualReachable(id),id+": form from the selected block previews "+command);
        if(!form) return false;
        const auto m=mark();
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<command;
        const bool ok=settle(active) && typed(second,command);
        same(id,m.a,m.b,m.ea,m.eb);
        return ok;
    };
    check(formFrom(panel->breakpointButton,"debug.breakpoint",setCommand),"breakpoint control and typed complete");
    check(breakpoints(active).size()==1 && breakpoints(active)==breakpoints(second) &&
          breakpoints(active).at(0).toObject().value("active").toBool() &&
          breakpoints(active).at(0).toObject().value("line").toString()==QString::number(expected),"both engines publish the live breakpoint");
    panel->refresh();
    check(panel->debugStatus->text().contains("pp line "+QString::number(expected)),"dock shows the published breakpoint");
    // Hit it: Call procedure qq with exec, as typed.
    auto callQq=[&](const QString &name) {
        panel->selectBlock(qqId); click(panel->debugCall);
        auto form=findForm("program.exec");
        check(form && form->command()=="exec \"qq\"",name+": Call procedure previews exec \"qq\"");
        if(form) QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<"exec \"qq\"";
        check(second.submit("exec \"qq\""),name+": typed exec in the independent engine");
        check(atDebug(active) && atDebug(second),name+": both engines stop at the Debug prompt");
        check(active.promptFor()==second.promptFor() &&
              active.promptFor().startsWith(QString("Debug (\"pp\" line %1)").arg(expected)),name+": same place: "+active.promptFor().trimmed());
    };
    {
        const auto m=mark();
        callQq("hit");
        panel->refresh();
        check(panel->debugStatus->text().contains("Stopped at Debug"),"dock shows where the engine stopped");
        same("hit",m.a,m.b,m.ea,m.eb);
    }
    // Step to the next line.
    {
        const auto m=mark();
        click(panel->debugStep); script<<"n";
        check(second.submit("n") && atDebug(active) && atDebug(second),"step: both stop again");
        check(active.promptFor()==second.promptFor() && active.promptFor().startsWith(QString("Debug (\"pp\" line %1)").arg(expected+1)),"step: next line "+active.promptFor().trimmed());
        const QRegularExpression finalLine("(^|\\n)second [^\\n]+\\n");
        check(wait([&] { return QString::fromUtf8(active.stdoutBytes.mid(m.a)).contains(finalLine) &&
                               QString::fromUtf8(second.stdoutBytes.mid(m.b)).contains(finalLine); }),
              "step: both stdout pipes received the final printed line");
        same("step",m.a,m.b,m.ea,m.eb);
    }
    // Continue to the end of the command.
    {
        const auto m=mark();
        click(panel->debugContinue); script<<"q";
        check(second.submit("q") && settle(active) && settle(second),"continue: both commands finish");
        check(wait([&] { return (active.stdoutBytes.mid(m.a).contains("outer done\n") || active.stdoutBytes.mid(m.a).contains("outer done\r\n")) &&
                               (second.stdoutBytes.mid(m.b).contains("outer done\n") || second.stdoutBytes.mid(m.b).contains("outer done\r\n")); }),
              "continue: both stdout pipes received outer done");
        const auto printed=same("continue",m.a,m.b,m.ea,m.eb);
        check(printed.contains("third") && printed.contains("outer done"),"continue runs the rest of the command");
    }
    // Abort at the breakpoint ends the whole command.
    {
        const auto m=mark();
        callQq("abort");
        click(panel->debugAbort); script<<"abort";
        check(second.submit("abort") && settle(active) && settle(second),"abort: both return to the main prompt");
        const auto printed=same("abort",m.a,m.b,m.ea,m.eb);
        check(!printed.contains("outer done") && active.stderrBytes.mid(m.ea).contains("3234"),"abort ends the command (3234), outer done not printed");
    }
    // Debug prompt answers are refused anywhere else.
    for(const auto &id : QStringList{"debug.step","debug.continue","debug.abort"})
        check(!shell.runAction(id,{},"Main prompt"),id+": refused at the main prompt");
    // whereami is unavailable: a throwaway CLI shows the crash at a breakpoint.
    check(!shell.runAction("debug.whereami",{},"Unavailable") &&
          Actions::availability(*Actions::find("debug.whereami"),active.stateValues,true).explanation.contains("crashes") &&
          manualReachable("debug.whereami"),"whereami refused with the published reason");
    {
        QProcess crash; crash.setWorkingDirectory(root.absolutePath());
        crash.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
        check(crash.waitForStarted(5000),"whereami: throwaway CLI starts");
        crash.write(("read "+Actions::quoteString(out.filePath("program.cmd"))+"\n"+setCommand+"\nqq\nwhereami\nq\nprint 12345\nq\nq\n").toUtf8());
        crash.closeWriteChannel();
        const bool done=wait([&] { return crash.state()==QProcess::NotRunning; },30000);
        if(!done) { crash.kill(); crash.waitForFinished(5000); }
        const auto shown=crash.readAllStandardOutput();
        save("whereami-crash-cli.txt",shown);
        check(done && shown.contains("Debug (") && (crash.exitStatus()==QProcess::CrashExit || crash.exitCode()!=0) && !shown.contains("12345"),
              "whereami at a breakpoint terminates the engine abnormally");
    }
    // exprint shows the definition text.
    {
        panel->selectBlock(ppId); click(panel->exprintButton);
        auto form=findForm("debug.exprint");
        check(form && form->command()=="exprint pp" && manualReachable("debug.exprint"),"exprint: form from the selected procedure");
        const auto m=mark();
        if(form) QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<"exprint pp";
        check(settle(active) && typed(second,"exprint pp"),"exprint control and typed complete");
        const auto printed=same("exprint",m.a,m.b,m.ea,m.eb);
        check(printed.contains("printf \"second %g\\n\", total_energy;"),"exprint prints the original text");
    }
    // Unset one is unavailable: the grammar has only unset breakpoints.
    {
        panel->selectBlock(secondId); click(panel->unsetBreakpointButton);
        auto form=findForm("debug.unset_breakpoint");
        check(form && !shell.runAction("debug.unset_breakpoint",{{"procedure","pp"},{"line",QString::number(expected)}},"Unavailable") &&
              Actions::availability(*Actions::find("debug.unset_breakpoint"),active.stateValues,true).explanation.contains("2333"),
              "unset one breakpoint refused with the published reason");
        if(form) form->close();
        const auto e=second.stderrBytes.size();
        check(typed(second,QString("unset breakpoint pp %1").arg(expected)) && second.stderrBytes.mid(e).contains("2333") &&
              breakpoints(second).size()==1,"typed unset breakpoint name line: syntax error 2333, breakpoint kept");
    }
    {
        const auto m=mark();
        click(panel->unsetAllBreakpoints); script<<"unset breakpoints";
        check(settle(active) && typed(second,"unset breakpoints"),"unset all control and typed");
        same("unset-all",m.a,m.b,m.ea,m.eb);
        check(breakpoints(active).isEmpty() && breakpoints(second).isEmpty(),"no breakpoints published after unset all");
    }
    // Reading the program again redefines pp: the engine keeps the entry, the
    // published flag shows it no longer stops.
    check(formFrom(panel->breakpointButton,"debug.breakpoint",setCommand),"breakpoint set before a second Run");
    check(click(panel->run) && wait([&] { return !panel->runPending(); }) && settle(active) && typed(second,"read "+Actions::quoteString(runFile)),"second Run in both");
    script<<"read "+Actions::quoteString(out.filePath("program.cmd"));
    check(breakpoints(active).size()==1 && !breakpoints(active).at(0).toObject().value("active").toBool() &&
          breakpoints(active)==breakpoints(second),"after the second Run the breakpoint is published inactive");
    check(panel->debugStatus->text().contains("inactive"),"dock marks the redefined breakpoint inactive");
    {
        const auto m=mark();
        check(both("exec \"qq\""),"qq runs through without stopping");
        same("after-rerun",m.a,m.b,m.ea,m.eb);
    }
    check(both("unset breakpoints"),"clean up breakpoints");
    // alice on the cube, with its three prompts answered by the form.
    {
        auto *spec=Actions::find("debug.alice");
        auto form=shell.openActionForm("debug.alice");
        check(form && manualReachable("debug.alice"),"alice form with manual");
        if(form) {
            form->setValue("center","0.5 0.5 0.5"); form->setValue("vector","0 0 1"); form->setValue("size","0.25");
            check(form->command()=="alice" && form->findChild<QLabel *>("commandPreview")->text().contains("Prompt replies in order"),"alice: exact command and ordered replies");
        }
        const auto m=mark();
        if(form) QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        check(settle(active) && shell.promptPlan.isEmpty(),"alice control completes");
        script<<"alice"<<"0.5 0.5 0.5"<<"0 0 1"<<"0.25";
        bool ok=second.submit("alice");
        for(const auto &reply : QList<QPair<QString,QString>>{{"Enter center","0.5 0.5 0.5"},{"Enter vector","0 0 1"},{"Enter characteristic size","0.25"}})
            ok=ok && wait([&] { return !second.inputContext().isEmpty(); }) && second.promptFor().contains(reply.first) && second.submit(reply.second);
        check(ok && settle(second),"alice typed with the same replies");
        const auto printed=same("alice",m.a,m.b,m.ea,m.eb);
        check(!printed.trimmed().isEmpty(),"alice prints its integral");
        (void)spec;
    }
    // phase and on/off are aliases of demonstrated controls.
    check(Actions::find("output.quiet")->parameters.value(0).choices==QStringList({"on","off"}),"on/off are the state choices of the demonstrated toggle forms");
    check(both("load "+Actions::quoteString(root.filePath("fe/knotty.fe"))),"string model");
    check(!Actions::availability(*Actions::find("debug.alice"),active.stateValues,true).usable(),"alice refused outside soap films");
    check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"cube for screenshot");
    check(both("showq"),"publish real surface for visual evidence");
    QTest::qWait(100);
    check(panel->debugStatus->text().startsWith("No breakpoints published"),"dock follows the published state after unset and load");
    shell.programDock->raise();
    if(auto scroll=qobject_cast<QScrollArea *>(shell.programDock->widget())) scroll->ensureWidgetVisible(panel->debugStatus);
    QTest::qWait(200);
    check(shell.grab().save(out.filePath("debugger-window.png")),"debugging controls screenshot saved");
    check(!second.hasExited(),"independent engine survived every command");

    script<<"q"<<"q";
    check(save("replay.cmd",script.join('\n').toUtf8()+"\n"),"CLI replay saved");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh CLI at identical p1");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; },180000);
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto cliOut=cli.readAllStandardOutput(),cliErr=cli.readAllStandardError();
    save("cli-stdout.txt",cliOut); save("cli-stderr.txt",cliErr);
    check(ended && cli.exitCode()==0,"fresh CLI replay successful");
    for(const auto &name : segments) {
        bool all=true; int lines=0;
        for(const auto &file : {name+"-gui-out.txt",name+"-gui-err.txt"})
            for(const auto &line : read(out.filePath(file)).split('\n')) {
                const auto t=line.trimmed();
                // The engines name the Run's private file; the CLI the copy.
                if(t.isEmpty() || t.contains("source file")) continue;
                ++lines; all &= cliOut.contains(t) || cliErr.contains(t);
            }
        check(all,name+": every printed line ("+QString::number(lines)+") also printed by fresh CLI");
    }
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"NO_MODEL reached");
    check(!active.stateValues.contains("breakpoints"),"NO_MODEL has no invented breakpoints");
    check(typed(active,root.filePath("fe/cube.fe")),"reopen usable");
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

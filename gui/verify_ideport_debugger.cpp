// 21ax: breakpoints, the Debug prompt answers, abort, exprint and alice
// versus an independent engine and a fresh CLI.
// D-238 Task 34 (ide-port-debugger): the Program dock's controls became the
// Editor's: Run script reads the fixture, F9 sets and clears the
// breakpoint, the procedure runs from the Editor, and the Console tab's
// debug bar answers the Debug prompt.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include "verify_ideport.h"
#include "verify_historyoutput.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QTextStream>
#include <QToolButton>
#include <QRegularExpression>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}
int verifyIdePortDebugger(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    check(active.options==second.options && active.options.contains(engineThreadOption()),"both engines run the default thread count");
    QStringList script,segments;
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    auto breakpoints=[&](Engine &e) { return e.stateValues.value("breakpoints").toArray(); };
    auto manualReachable=[&](const QString &id) {
        const auto *spec=Actions::find(id);
        const QUrl url(Actions::manualUrl(*spec,Actions::documentationRoot()));
        return read(url.toLocalFile()).contains(("name=\""+url.fragment()+"\"").toUtf8());
    };
    // Output of both engines since the given offsets, compared and saved.
    // The diagnostic and the caller trace can both name the engine's own
    // stdin line. Preserve source-file positions, and mask stdin positions.
    auto mask=[](const QByteArray &bytes) {
        static const QRegularExpression where("(source file stdin, line )[0-9]+",
                                             QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression trace("(File stdin, [^:\\r\\n]+:)[0-9]+");
        return QString::fromUtf8(bytes).replace(where,"\\1<n>").replace(trace,"\\1<n>").toUtf8();
    };
    auto same=[&](const QString &name,qsizetype a,qsizetype b,qsizetype ea,qsizetype eb) {
        const auto ga=active.stdoutBytes.mid(a),gb=second.stdoutBytes.mid(b);
        save(name+"-gui-out.txt",ga); save(name+"-typed-out.txt",gb);
        save(name+"-gui-err.txt",active.stderrBytes.mid(ea)); save(name+"-typed-err.txt",second.stderrBytes.mid(eb));
        check(mask(withoutHistoryDumps(shell,ga))==mask(QByteArray(gb).replace("\r\n","\n")) && mask(active.stderrBytes.mid(ea))==mask(second.stderrBytes.mid(eb)),
              name+": matching command output apart from History dumps and stdin line numbers");
        segments<<name;
        return ga;
    };
    struct Mark { qsizetype a,b,ea,eb; };
    auto mark=[&]() { return Mark{active.stdoutBytes.size(),second.stdoutBytes.size(),active.stderrBytes.size(),second.stderrBytes.size()}; };

    // The fixture is a script file the Editor opens; its Run script is the
    // engine's own `read`, which the independent engine is sent as typed.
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
    const QString runFile=out.filePath("program.cmd");
    check(save("program.cmd",text.toUtf8()),"breakpoint fixture saved");
    QString why;
    const int doc=IdePort::open(shell,runFile,&why);
    auto *ws=shell.editorWorkspace;
    Ide::FeEditor *ed=ws?ws->editorAt(doc):nullptr;
    check(doc>=0 && ed && ed->styler()->isScript(),"the Editor opens the fixture as a script "+why);
    if(!ed) { log<<"checks "<<count<<"\nRESULT FAIL\n"; return 1; }
    auto debugButton=[&](const char *name) { return ws->findChild<QToolButton *>(name); };
    check(debugButton("ideDebugStep") && debugButton("ideDebugContinue") && debugButton("ideDebugAbort") &&
          debugButton("ideDebugWhereami"),"the Console tab carries the Debug prompt answers");
    int secondLine=-1,ppLine=-1,qqLine=-1;     // 0-based editor lines
    for(int i=0;i<ed->lines();++i) {
        if(ed->lineText(i).contains("printf \"second")) secondLine=i;
        if(ed->lineText(i).startsWith("pp :=")) ppLine=i;
        if(ed->lineText(i).startsWith("qq :=")) qqLine=i;
    }
    check(secondLine>0 && ppLine>=0 && qqLine>0,"pp, qq and pp's second printf are lines of the fixture");
    // Before any Run, a breakpoint is refused with its reason.
    {
        QString reason;
        check(!ws->toggleBreakpoint(doc,secondLine,&reason) && !reason.isEmpty() && breakpoints(active).isEmpty(),
              "breakpoint before Run script is refused with its reason: "+reason);
    }
    // Run script in the simulation; the independent engine reads the same file.
    check(IdePort::runScript(shell,runFile,60000,nullptr,&why) && settle(active),"Run script completes "+why);
    check(typed(second,"read "+Actions::quoteString(runFile)),"independent engine reads the same file");
    script<<"read "+Actions::quoteString(runFile);
    const int expected=secondLine+1;
    const QString setCommand=QString("breakpoint pp %1").arg(expected);
    // F9 on the second printf sends the breakpoint; the independent engine is typed the same.
    auto toggle=[&](const QString &name,const QString &command) {
        QString target; int fileLine=0; QString reason;
        check(ws->breakpointTarget(doc,secondLine,&target,&fileLine,&reason) && target=="pp" && fileLine==expected,
              name+": F9 targets pp line "+QString::number(fileLine)+" "+reason);
        const auto m=mark();
        ed->setFocus(); ed->setCursorPosition(secondLine,2);
        QTest::keyClick(ed,Qt::Key_F9);
        script<<command;
        const bool ok=wait([&] { return breakpoints(active).size()!=breakpoints(second).size(); },10000) &&
                      settle(active) && typed(second,command);
        same(name,m.a,m.b,m.ea,m.eb);
        return ok;
    };
    check(toggle("debug.breakpoint",setCommand),"F9 and typed breakpoint complete");
    check(breakpoints(active).size()==1 && breakpoints(active)==breakpoints(second) &&
          breakpoints(active).at(0).toObject().value("active").toBool() &&
          breakpoints(active).at(0).toObject().value("line").toString()==QString::number(expected),"both engines publish the live breakpoint");
    QTest::qWait(100);
    check(ed->hasBreakpoint(secondLine),"the Editor marks the published breakpoint");
    // Hit it: run procedure qq from the Editor, typed qq in the other engine.
    auto callQq=[&](const QString &name) {
        QString reason;
        check(ws->runProcedure(doc,"qq",&reason),name+": the Editor runs qq "+reason);
        script<<"qq";
        check(second.submit("qq"),name+": typed qq in the independent engine");
        check(atDebug(active) && atDebug(second),name+": both engines stop at the Debug prompt");
        check(active.promptFor()==second.promptFor() &&
              active.promptFor().startsWith(QString("Debug (\"pp\" line %1)").arg(expected)),name+": same place: "+active.promptFor().trimmed());
    };
    {
        const auto m=mark();
        callQq("hit");
        QTest::qWait(150);
        check(ws->atDebugPrompt() && debugButton("ideDebugStep")->isVisible() && debugButton("ideDebugStep")->isEnabled(),
              "the Editor shows the Debug prompt answers where the engine stopped");
        same("hit",m.a,m.b,m.ea,m.eb);
    }
    {
        const auto m=mark();
        check(manualReachable("debug.whereami") && debugButton("ideDebugWhereami")->isVisible() &&
              debugButton("ideDebugWhereami")->isEnabled(),"Where am I is available at a Debug prompt");
        debugButton("ideDebugWhereami")->click(); script<<"whereami";
        check(second.submit("whereami") &&
              wait([&] { return active.stdoutBytes.mid(m.a).contains("   command") &&
                                second.stdoutBytes.mid(m.b).contains("   command"); }) &&
              atDebug(active) && atDebug(second),"whereami prints each stack and stays at the Debug prompt");
        const auto trace=same("whereami",m.a,m.b,m.ea,m.eb);
        check(trace.contains("   pp") && trace.contains("   qq"),
              "whereami names the stopped procedure and its caller");
    }
    // Step to the next line.
    {
        const auto m=mark();
        debugButton("ideDebugStep")->click(); script<<"n";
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
        QTest::qWait(100);
        debugButton("ideDebugContinue")->click(); script<<"q";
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
        QTest::qWait(100);
        debugButton("ideDebugAbort")->click(); script<<"abort";
        check(second.submit("abort") && settle(active) && settle(second),"abort: both return to the main prompt");
        const auto printed=same("abort",m.a,m.b,m.ea,m.eb);
        check(!printed.contains("outer done") && active.stderrBytes.mid(m.ea).contains("3234"),"abort ends the command (3234), outer done not printed");
    }
    // Debug prompt answers are refused anywhere else.
    for(const auto &id : QStringList{"debug.step","debug.continue","debug.abort","debug.whereami"})
        check(!shell.runAction(id,{},"Main prompt"),id+": refused at the main prompt");
    // exprint shows the definition text.
    {
        const auto m=mark();
        check(manualReachable("debug.exprint") && both("exprint pp"),"exprint typed in both");
        const auto printed=same("exprint",m.a,m.b,m.ea,m.eb);
        check(printed.contains("printf \"second %g\\n\", total_energy;"),"exprint prints the original text");
    }
    // Unset one is unavailable: the grammar has only unset breakpoints.
    {
        check(!shell.runAction("debug.unset_breakpoint",{{"procedure","pp"},{"line",QString::number(expected)}},"Unavailable") &&
              Actions::availability(*Actions::find("debug.unset_breakpoint"),active.stateValues,true).explanation.contains("2333"),
              "unset one breakpoint refused with the published reason");
        const auto e=second.stderrBytes.size();
        check(typed(second,QString("unset breakpoint pp %1").arg(expected)) && second.stderrBytes.mid(e).contains("2333") &&
              breakpoints(second).size()==1,"typed unset breakpoint name line: syntax error 2333, breakpoint kept");
    }
    // F9 again on a set breakpoint sends `unset breakpoints` (the only form).
    check(toggle("unset-all","unset breakpoints"),"F9 again and typed unset all");
    check(breakpoints(active).isEmpty() && breakpoints(second).isEmpty(),"no breakpoints published after unset all");
    // Reading the program again redefines pp: the engine keeps the entry, the
    // published flag shows it no longer stops.
    check(toggle("debug.breakpoint-again",setCommand),"breakpoint set before a second Run script");
    check(IdePort::runScript(shell,runFile,60000,nullptr,&why) && settle(active) && typed(second,"read "+Actions::quoteString(runFile)),
          "second Run script in both "+why);
    script<<"read "+Actions::quoteString(runFile);
    check(breakpoints(active).size()==1 && !breakpoints(active).at(0).toObject().value("active").toBool() &&
          breakpoints(active)==breakpoints(second),"after the second Run the breakpoint is published inactive");
    QTest::qWait(100);
    check(ed->markersAtLine(secondLine) & (1u<<Ide::FeEditor::BreakpointInactiveMark),"the Editor marks the redefined breakpoint inactive");
    {
        const auto m=mark();
        check(both("exec \"qq\""),"qq runs through without stopping");
        same("after-rerun",m.a,m.b,m.ea,m.eb);
    }
    check(both("unset breakpoints"),"clean up breakpoints");
    // alice on the cube, with its three prompts answered by the form.
    {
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
    }
    // phase and on/off are aliases of demonstrated controls.
    check(Actions::find("output.quiet")->parameters.value(0).choices==QStringList({"on","off"}),"on/off are the state choices of the demonstrated toggle forms");
    check(both("load "+Actions::quoteString(root.filePath("fe/knotty.fe"))),"string model");
    check(!Actions::availability(*Actions::find("debug.alice"),active.stateValues,true).usable(),"alice refused outside soap films");
    check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"cube for screenshot");
    check(both("showq"),"publish real surface for visual evidence");
    QTest::qWait(150);
    check(!ed->hasBreakpoint(secondLine) && !(ed->markersAtLine(secondLine) & (1u<<Ide::FeEditor::BreakpointInactiveMark)),
          "the Editor follows the published state after unset and load");
    check(shell.grab().save(out.filePath("debugger-window.png")),"debugging controls screenshot saved");
    IdePort::leave(shell);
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
    const auto comparableOut=mask(cliOut),comparableErr=mask(cliErr);
    save("cli-stdout.txt",cliOut); save("cli-stderr.txt",cliErr);
    check(ended && cli.exitCode()==0,"fresh CLI replay successful");
    for(const auto &name : segments) {
        bool all=true; int lines=0;
        for(const auto &file : {name+"-gui-out.txt",name+"-gui-err.txt"})
            for(const auto &line : mask(file.endsWith("-out.txt")?withoutHistoryDumps(shell,read(out.filePath(file))):read(out.filePath(file))).split('\n')) {
                const auto t=line.trimmed();
                if(t.isEmpty()) continue;
                ++lines; all &= comparableOut.contains(t) || comparableErr.contains(t);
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

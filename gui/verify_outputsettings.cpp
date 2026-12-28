// 21aw: console output switches and string execution versus an independent
// engine and a fresh CLI. Transcript channels stay separate (protocol v1).
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QTextStream>
#include <QRegularExpression>
#include <QPlainTextEdit>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}
int verifyOutputSettings(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real Qt window exposed off desktop");
    check(shell.viewport->isValid(),"real GPU context");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    const QDir root(active.workingDirectory());
    Engine second(nullptr); second.options=active.options;
    second.launch(executable,root.filePath("fe/cube.fe"),root.absolutePath());
    check(settle(second),"independent engine at identical thread count");
    check(active.options==second.options && active.options.contains(engineThreadOption()),"both engines run the default thread count");
    shell.analysisDock->show(); shell.analysisDock->raise(); QTest::qWait(100);
    QStringList script,segments;
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    // The shell asks its own engine for a display once a model exists
    // (Shell::requestDisplay sends "autodisplay on"). That is one more line
    // of engine input, so error messages there cite a later "stdin, line N".
    // The independent engine and the CLI replay get the same line.
    if(shell.transcript->toPlainText().contains("> autodisplay on")) { script<<"autodisplay on"; check(typed(second,"autodisplay on"),"independent engine gets the shell's display request"); }
    auto output=[&](Engine &e) { return e.stateValues.value("output_settings").toObject(); };
    auto manualReachable=[&](const QString &id) {
        const auto *spec=Actions::find(id);
        const QUrl url(Actions::manualUrl(*spec,Actions::documentationRoot()));
        return read(url.toLocalFile()).contains(("name=\""+url.fragment()+"\"").toUtf8());
    };
    // Equal stdout and stderr since the given offsets, saved as evidence.
    // verbose prints a memory report of the process: its heap address, heap
    // size and allocated blocks. These differ between processes (the GUI's
    // engine has also served element pages and snapshots), so those three
    // values are masked; every other byte is compared.
    auto mask=[](QByteArray bytes) {
        static const QRegularExpression heap("Heap top: [0-9A-Fa-f]+");
        static const QRegularExpression size("Heap size: [0-9.]+ MB");
        static const QRegularExpression blocks("blocks in use: +[0-9]+ +memory in use: +[0-9]+");
        static const QRegularExpression freed("blocks free: +[0-9]+ +memory free: +[0-9]+");
        return QString::fromUtf8(bytes).replace(heap,"Heap top: <address>").replace(size,"Heap size: <size>")
            .replace(blocks,"blocks in use: <n> memory in use: <n>").replace(freed,"blocks free: <n> memory free: <n>").toUtf8();
    };
    auto same=[&](const QString &name,qsizetype a,qsizetype b,qsizetype ea,qsizetype eb) {
        const auto ga=mask(active.stdoutBytes.mid(a)),gb=mask(second.stdoutBytes.mid(b));
        const auto ra=active.stderrBytes.mid(ea),rb=second.stderrBytes.mid(eb);
        save(name+"-gui-out.txt",ga); save(name+"-typed-out.txt",gb);
        save(name+"-gui-err.txt",ra); save(name+"-typed-err.txt",rb);
        check(ga==gb && ra==rb,name+": identical stdout and stderr transcripts");
        segments<<name;
        return ga;
    };
    // The dock control's production form, its exact preview and the same
    // command typed in the independent engine.
    auto formRun=[&](const QString &name,const QString &id,const QMap<QString,QString> &values,const QString &command) {
        auto b=shell.findChild<QPushButton *>("outputControl_"+id);
        check(b && b->isVisible() && b->isEnabled() && manualReachable(id),name+": enabled dock control with reachable manual");
        if(!b || !b->isEnabled()) return QByteArray();
        if(auto scroll=shell.analysisDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(b);
        QTest::mouseClick(b,Qt::LeftButton); QTest::qWait(40);
        ActionForm *form=nullptr;
        for(auto child:shell.children()) if(child->objectName()=="actionForm_"+id)
            if(auto found=dynamic_cast<ActionForm *>(child); found && found->isVisible()) form=found;
        check(form!=nullptr,name+": production form opens");
        if(!form) return QByteArray();
        for(auto i=values.begin();i!=values.end();++i) form->setValue(i.key(),i.value());
        check(form->command()==command,name+": exact preview "+command);
        const auto a=active.stdoutBytes.size(),b2=second.stdoutBytes.size();
        const auto ea=active.stderrBytes.size(),eb=second.stderrBytes.size();
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<command;
        const bool ok=settle(active) && typed(second,command);
        check(ok,name+": control and typed complete");
        return same(name,a,b2,ea,eb);
    };
    // The fixed script whose transcript each setting must leave identical.
    auto fixedScript=[&](const QString &name,const QStringList &lines) {
        const auto a=active.stdoutBytes.size(),b=second.stdoutBytes.size();
        const auto ea=active.stderrBytes.size(),eb=second.stderrBytes.size();
        bool ok=true;
        for(const auto &line : lines) ok &= both(line);
        check(ok,name+": fixed script runs in both");
        return same(name,a,b,ea,eb);
    };
    const QString cube=root.filePath("fe/cube.fe");
    const QStringList standard={"g 3","print total_energy","list vertex where id < 3","Q"};
    struct Case { QString word; QStringList lines; };
    const QList<Case> cases={
        {"quiet",standard},{"quietgo",standard},{"verbose",{"g 3","r","g 2"}},
        {"quietload",{"load "+Actions::quoteString(cube),"print total_energy"}},
        {"show_all_quantities",{"convert_to_quantities","Q"}},
        {"break_after_warning",{"r","g 10","hessian_normal off","{ hessian; print 12345 }","hessian_normal on","print 54321"}}};
    QMap<QString,QByteArray> transcripts;
    for(const auto &c : cases) {
        for(const auto &state : QStringList{"on","off"}) {
            const auto name=c.word+"-"+state;
            // load resets quiet, quietgo and verbose (lexinit.c), so the
            // model is loaded before the switch, not after it.
            check(both("load "+Actions::quoteString(cube)) && both("autodisplay off"),name+": fresh cube in both");
            formRun(name,"output."+c.word,{{"state",state}},c.word+" "+state);
            check(output(active).value(c.word).toBool()==(state=="on") && output(active)==output(second),name+": owner flag published in both");
            check(shell.findChild<QLabel *>("outputState_"+c.word)->text()==state,name+": panel shows published state");
            transcripts.insert(name,fixedScript(name+"-script",c.lines));
        }
    }
    // What each switch did to the fixed script, measured, not assumed.
    check(transcripts.value("quiet-on").size()<transcripts.value("quiet-off").size(),"quiet on prints less than off");
    check(!transcripts.value("quietgo-on").contains("energy:") && transcripts.value("quietgo-off").contains("energy:"),"quietgo on suppresses the g lines");
    check(transcripts.value("verbose-on")!=transcripts.value("verbose-off"),"verbose changes the transcript");
    check(transcripts.value("show_all_quantities-on")!=transcripts.value("show_all_quantities-off"),"show_all_quantities changes the Q listing");
    check(!transcripts.value("break_after_warning-on").contains("12345") && transcripts.value("break_after_warning-off").contains("12345") &&
          transcripts.value("break_after_warning-on").contains("54321"),"break_after_warning on stops the warned command only");
    log<<"NOTE quietload transcript "<<(transcripts.value("quietload-on")==transcripts.value("quietload-off")?"unchanged":"changed")<<" for cube.fe\n";
    // Accumulated warnings, then exec and its string builder.
    check(both("load "+Actions::quoteString(cube)) && both("autodisplay off") && both("r") && both("g 10") && both("hessian_normal off") && both("hessian") && both("hessian_normal on"),"warnings accumulated in both");
    check(output(active).value("warning_messages_new")==output(second).value("warning_messages_new"),"published new-warning count equal");
    const auto warnings=formRun("warning-messages","output.warning_messages",{},"print warning_messages");
    check(warnings.contains("WARNING"),"warning_messages prints the accumulated warnings");
    check(both("eproc := { printf \"procedure energy %.17g\\n\", total_energy }"),"procedure defined in both");
    const auto ran=formRun("exec","program.exec",{{"command","eproc"}},"exec \"eproc\"");
    check(ran.contains("procedure energy"),"exec runs the same procedure");
    const auto built=formRun("exec-sprintf","program.exec_sprintf",{{"format","printf \"built %%.17g\\n\", %s"},{"arguments","\"total_energy*2\""}},
                             "exec sprintf \"printf \\\"built %%.17g\\\\n\\\", %s\",\"total_energy*2\"");
    check(built.contains("built "),"exec sprintf builds and runs the command");
    // subcommand opens a nested prompt; both answer it and leave with q.
    {
        auto b=shell.findChild<QPushButton *>("outputControl_program.subcommand");
        check(b && b->isEnabled() && manualReachable("program.subcommand"),"subcommand: enabled control with manual");
        if(b) QTest::mouseClick(b,Qt::LeftButton);
        QTest::qWait(40);
        ActionForm *form=nullptr;
        for(auto child:shell.children()) if(child->objectName()=="actionForm_program.subcommand")
            if(auto found=dynamic_cast<ActionForm *>(child); found && found->isVisible()) form=found;
        check(form && form->command()=="subcommand","subcommand: exact preview");
        const auto a=active.stdoutBytes.size(),b2=second.stdoutBytes.size();
        const auto ea=active.stderrBytes.size(),eb=second.stderrBytes.size();
        if(form) QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        check(second.submit("subcommand"),"subcommand typed");
        script<<"subcommand"<<"print 2+3"<<"q";
        check(wait([&] { return active.inputContext()!="" && active.promptFor().contains("Subcommand"); }) &&
              wait([&] { return second.inputContext()!="" && second.promptFor().contains("Subcommand"); }),"both engines at the Subcommand prompt");
        check(active.submit("print 2+3") && second.submit("print 2+3") &&
              wait([&] { return !active.inputContext().isEmpty() && !second.inputContext().isEmpty(); }),"subcommand answers a command");
        check(active.submit("q") && second.submit("q") && settle(active) && settle(second),"q leaves the subcommand prompt");
        same("subcommand",a,b2,ea,eb);
        check(active.stdoutBytes.mid(a).contains("5"),"subcommand printed its result");
    }
    const auto revision=active.stateRevision;
    shell.renderAnalysis(); shell.renderAnalysis(); QTest::qWait(150);
    check(active.stateRevision==revision,"refresh inert");
    check(both("showq"),"publish real surface for visual evidence");
    shell.analysisDock->raise();
    if(auto scroll=shell.analysisDock->findChild<QScrollArea *>())
        scroll->ensureWidgetVisible(shell.findChild<QPushButton *>("outputControl_program.subcommand"));
    QTest::qWait(200);
    check(shell.grab().save(out.filePath("output-settings-window.png")),"output controls screenshot saved");
    check(!second.hasExited(),"independent engine survived every command");

    script<<"q"<<"q";
    check(save("replay.cmd",script.join('\n').toUtf8()+"\n"),"CLI replay saved");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{engineThreadOption(),cube});
    check(cli.waitForStarted(5000),"fresh CLI at the same thread count");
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
                if(t.isEmpty()) continue;
                // verbose's memory report describes the process: the engine
                // and the CLI are different executables, so it is skipped.
                if(t.startsWith("Heap top: ") || t.startsWith("Heap size: ") || t.startsWith("blocks in use: ") || t.startsWith("blocks free: ")) continue;
                ++lines; all &= cliOut.contains(t) || cliErr.contains(t);
            }
        check(all,name+": every printed line ("+QString::number(lines)+") also printed by fresh CLI");
    }
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"NO_MODEL reached");
    check(!active.stateValues.contains("output_settings"),"NO_MODEL has no invented output settings");
    check(typed(active,cube),"reopen usable");
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

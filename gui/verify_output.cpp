// 21z: output and flow control blocks (program.io, program.flow) in real
// engines.  Checks that errprintf, binary_printf, output redirection,
// eprint, abort and quit import as typed blocks, are built with dock widgets
// and manual links, and run like handwritten text: standard output and
// standard error stay separate (D-009), redirected files get the same bytes,
// abort ends the program as measured and quit ends the model.  Every side
// effect lands in a temporary directory.  The author refuses what the CLI
// refuses, with the CLI's error.
#include "authoring/expression.h"
#include "authoring/programsource.h"
#include "engine.h"
#include "expressions.h"
#include "programs.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>
#include <functional>

using namespace Authoring;

namespace {

// Output lines without prompts, echoes of `source` or the heap report.
QStringList lines(const QByteArray &bytes,const QByteArray &source={})
{
    QStringList echoed;
    for(const auto &line: QString::fromUtf8(source).replace("\r\n","\n").split('\n'))
        if(!line.trimmed().isEmpty()) echoed<<line.trimmed();
    QStringList out;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        if(line.startsWith("Enter command:") || line.startsWith("more>") || line.trimmed().isEmpty()) continue;
        if(echoed.contains(line.trimmed())) continue;
        out<<line.trimmed();
    }
    return out;
}

QStringList marked(const QStringList &all)
{
    QStringList out;
    for(const auto &line: all) if(line.startsWith("21z") || line.contains("ERROR")) out<<line;
    return out;
}

void walk(const QVector<Statement> &list,const std::function<void(const Statement &)> &visit)
{
    for(const auto &s: list) {
        visit(s);
        walk(s.init,visit); walk(s.step,visit); walk(s.body,visit); walk(s.elseBody,visit);
    }
}

bool hasCode(const QList<Diagnostic> &list,const QString &code)
{
    for(const auto &d: list) if(d.code==code && d.severity==Diagnostic::Error) return true;
    return false;
}

} // namespace

int verifyOutput(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    auto click=[&](QPushButton *button) { QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(10); };
    const QDir root(active.workingDirectory().isEmpty()?QDir::currentPath():active.workingDirectory());
    check(wait([&] { return active.ready && active.haveState; }),"active real engine reaches a ready boundary");

    // Every file a program writes goes to a temporary directory.
    QTemporaryDir sandbox;
    check(sandbox.isValid(),"temporary directory for side effects");
    const QString dir=QDir::fromNativeSeparators(sandbox.path());
    auto sandboxFiles=[&] {
        QMap<QString,QByteArray> files;
        for(const auto &info: QDir(dir).entryInfoList(QDir::Files,QDir::Name)) {
            QFile f(info.absoluteFilePath());
            if(info.suffix()!="cmd" && f.open(QIODevice::ReadOnly)) files.insert(info.fileName(),f.readAll());
        }
        return files;
    };
    auto clearSandbox=[&] {
        for(const auto &info: QDir(dir).entryInfoList(QDir::Files))
            if(info.suffix()!="cmd") QFile::remove(info.absoluteFilePath());
    };
    auto withDir=[&](QByteArray text) { return text.replace("DIR",dir.toUtf8()); };

    // ---- 1. the handwritten fixture imports as typed blocks ----------------------------------
    const QByteArray handwritten=withDir(
        "// 21z output and flow fixture: every file goes to DIR\n"
        "procedure report_21z(real vv) {\n"
        "    printf \"21z report %g\\n\", vv;\n"
        "    errprintf \"21z warning %g\\n\", vv * 2;\n"
        "}\n"
        "report_21z(3)\n"
        "print \"21z plain\"\n"
        "printf \"21z total %d\\n\", 7\n"
        "errprintf \"21z error line\\n\"\n"
        "errprintf\"21z no space\\n\"\n"
        "print eprint 5\n"
        "ee_21z := eprint 6\n"
        "printf \"21z sum %g\\n\", sum(body, eprint 1)\n"
        "print \"21z appended\" >> \"DIR/append.txt\"\n"
        "print \"21z appended again\" >> \"DIR/append.txt\"\n"
        "printf \"21z first %d\\n\", 1 >>> \"DIR/over.txt\"\n"
        "printf \"21z second %d\\n\", 2 >>> \"DIR/over.txt\"\n"
        "name_21z := \"DIR/named.txt\"\n"
        "printf \"21z named\\n\" >> name_21z\n"
        "print \"21z by sprintf\" >> sprintf \"DIR/n%d.txt\", 21\n"
        "binary_printf \"%d%ld%lf%s\", 65, 66, 1.5, \"ok\" >>> \"DIR/binary.bin\"\n"
        "print \"21z piped\" | \"sort > DIR/pipe.txt\"\n"
        "errprintf \"21z stderr only\\n\" >> \"DIR/errfile.txt\"\n"
        "if ee_21z > 100 then { errprintf \"21z never\\n\"; abort }\n"
        "print \"21z end\"\n");
    check(save("handwritten.cmd",handwritten),"handwritten fixture saved (paths in a temporary directory)");
    const auto imported=importProgramText(handwritten);
    int errprintfs=0,binaries=0,redirects=0,pipes=0,aborts=0,eprints=0,targetOpaque=0;
    if(imported.valid) walk(imported.program.statements,[&](const Statement &s) {
        errprintfs+=s.kind==Statement::Kind::Printf && s.verb=="errprintf";
        binaries+=s.kind==Statement::Kind::Printf && s.verb=="binary_printf";
        redirects+=!s.redirect.isEmpty() && s.redirect!="|";
        pipes+=s.redirect=="|";
        aborts+=s.kind==Statement::Kind::Abort;
        eprints+=(s.expression+s.values.join(' ')).contains("eprint");
    });
    for(const auto &r: imported.opaque) targetOpaque+=r.coverageId=="program.io" || r.coverageId=="program.flow";
    log<<"typed: errprintf "<<errprintfs<<" binary_printf "<<binaries<<" redirections "<<redirects<<" pipes "<<pipes
       <<" abort "<<aborts<<" eprint "<<eprints<<" opaque "<<imported.opaque.size()<<'\n';
    for(const auto &d: imported.diagnostics) log<<"import diagnostic "<<d.message<<'\n';
    check(imported.valid && errprintfs==5 && binaries==1 && redirects==8 && pipes==1 && aborts==1 && eprints==3 &&
          imported.opaque.isEmpty() && targetOpaque==0,
          "the fixture imports as typed errprintf, binary_printf, redirection, pipe, eprint and abort blocks with "
          "no kept text");
    check(imported.valid && imported.emission.source==handwritten,"the imported text keeps its bytes");
    QList<Diagnostic> fixtureErrors;
    if(imported.valid) for(const auto &d: imported.program.validate()) {
        if(d.severity==Diagnostic::Error) fixtureErrors<<d;
        log<<"fixture diagnostic "<<(d.severity==Diagnostic::Error?"error ":"warning ")<<d.code<<": "<<d.message<<'\n';
    }
    check(imported.valid && fixtureErrors.isEmpty(),"the fixture validates without errors");
    const auto generated=imported.valid?imported.program.emitCommandFile().source:QByteArray();
    check(!generated.isEmpty() && save("generated.cmd",generated),"canonical source generated");
    const auto again=importProgramText(generated);
    QString difference;
    check(again.valid && sameProgram(again.program,imported.program,&difference) &&
          again.program.emitCommandFile().source==generated,
          "generated source reimports as the same typed program "+difference);

    // ---- 2. the sample corpus -------------------------------------------------------------
    const auto cli=QFileInfo(engineExecutable).dir().filePath("evolver.exe");
    auto runCli=[&](const QString &path,const QByteArray &input,int *exitCode=nullptr,QByteArray *err=nullptr) {
        QProcess process;
        process.setWorkingDirectory(dir);
        process.start(cli,{"-p1",root.filePath("fe/cube.fe")});
        if(!process.waitForStarted(10000)) return QByteArray();
        process.write(("read \""+QDir::fromNativeSeparators(path)+"\"\n").toUtf8()+input+"q\nq\n");
        process.closeWriteChannel();
        if(!process.waitForFinished(60000)) { process.kill(); process.waitForFinished(5000); }
        if(exitCode) *exitCode=process.exitStatus()==QProcess::NormalExit?process.exitCode():-1;
        const auto e=process.readAllStandardError();
        if(err) *err=e;
        return process.readAllStandardOutput()+e;
    };
    int corpus=0,corpusOk=0;
    QStringList corpusLog;
    for(const auto &fixture: {"fe/cmccousin.cmd","fe/dirichlet_to_disk.cmd","fe/iges.cmd","fe/iges128.cmd",
                              "fe/iges136.cmd","fe/rewrap.cmd","fe/rewrap2.cmd","fe/slicer.cmd","fe/tuber.cmd",
                              "fe/unshear.cmd","fe/wetfoam2.cmd"}) {
        ++corpus;
        QFile file(root.filePath(fixture));
        const auto bytes=file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
        const auto sample=importProgramText(bytes);
        int opaque=0,typed=0;
        for(const auto &r: sample.opaque) opaque+=r.coverageId=="program.io" || r.coverageId=="program.flow";
        if(sample.valid) walk(sample.program.statements,[&](const Statement &s) {
            typed+=s.kind==Statement::Kind::Printf && s.verb=="errprintf";
        });
        const auto canonical=sample.valid?sample.program.emitCommandFile().source:QByteArray();
        const QString canonicalPath=dir+"/canonical-"+QFileInfo(fixture).fileName();
        QFile out(canonicalPath);
        const bool written=out.open(QIODevice::WriteOnly|QIODevice::Truncate) && out.write(canonical)==canonical.size();
        out.close();
        const auto original=lines(runCli(root.filePath(fixture),{}),bytes);
        const auto reread=lines(runCli(canonicalPath,{}),canonical);
        auto errors=[](const QStringList &l) { QStringList e; for(const auto &x: l) if(x.contains("ERROR")) e<<x; return e; };
        const bool ok=sample.valid && opaque==0 && typed>0 && sample.emission.source==bytes && written &&
                      errors(original)==errors(reread);
        corpusOk+=ok;
        corpusLog<<QString("%1: valid %2, errprintf blocks %3, program.io/flow kept text %4, bytes kept %5, CLI "
                           "errors original %6 canonical %7").arg(fixture).arg(sample.valid).arg(typed).arg(opaque)
                       .arg(sample.emission.source==bytes).arg(errors(original).size()).arg(errors(reread).size());
    }
    for(const auto &l: corpusLog) log<<l<<'\n';
    check(corpus==corpusOk,QString("the %1 sample programs with program.io text import every errprintf as a typed "
                                   "block, keep their bytes, and read in the CLI with the same engine errors in both forms")
                               .arg(corpus));

    // ---- 3. dock widgets and manual links -------------------------------------------------
    shell.setAuthorMode(true);
    shell.confirmDiscard=[&](const QString &) { return true; };
    auto *panel=shell.programPanel;
    auto *expressions=shell.expressionPanel;
    check(panel && expressions && panel->outputTo && panel->outputTarget && panel->outputTargetKind &&
          panel->quitSpelling && panel->flowRule && panel->outputManual,
          "Program dock exposes output, redirection, quit and manual controls");
    QByteArray visual;
    AuthorId firstVisual;
    if(panel && expressions) {
        shell.programDock->raise();
        QTest::qWait(100);
        auto &editor=panel->editor;
        auto kind=[&](const QString &which) { panel->blockKind->setCurrentIndex(panel->blockKind->findData(which)); };
        auto manual=[&](const QString &anchor) {
            const QUrl url(panel->outputManualUrl());
            QFile file(url.toLocalFile());
            const bool ok=url.fragment()==anchor && file.open(QIODevice::ReadOnly) &&
                          file.readAll().contains(("name=\""+url.fragment()+"\"").toUtf8());
            if(!ok) log<<"manual "<<url.toString()<<" expected #"<<anchor<<'\n';
            return ok;
        };
        auto add=[&]()->AuthorId {
            panel->insertWhere->setCurrentIndex(panel->insertWhere->findData("after"));
            const int before=editor.historyCursor();
            click(panel->addBlock);
            if(editor.historyCursor()!=before+1) { log<<"add refused: "<<panel->status->text()<<'\n'; return AuthorId(); }
            return panel->selectedBlock();
        };
        auto to=[&](const QString &mode,const QString &name) {
            panel->outputTo->setCurrentIndex(panel->outputTo->findData(mode));
            panel->outputTargetKind->setCurrentIndex(panel->outputTargetKind->findData("text"));
            panel->outputTarget->setText(name);
        };
        click(panel->newProgram);
        QString why;
        // errprintf "21z visual %g\n", 3
        kind("errprintf"); to(QString(),QString());
        panel->format->setText("21z visual %g\\n"); panel->values->setPlainText("3");
        auto made=panel->formStatement(&why);
        check(made && made->kind==Statement::Kind::Printf && made->verb=="errprintf" && manual("errprintf") &&
              panel->flowRule->isVisibleTo(panel) && panel->flowRule->text().contains("standard error"),
              "errprintf form, its channel note and manual link work");
        firstVisual=add();
        // print 7 >> "<dir>/visual.txt": the file named as plain text.
        kind("print"); panel->expression->setText("7"); to(">>",dir+"/visual.txt");
        made=panel->formStatement(&why);
        check(made && made->redirect==">>" && made->target=="\""+dir+"/visual.txt\"" && manual("redirection") &&
              panel->outputTarget->isVisibleTo(panel),
              "append redirection form writes the plain file name as a quoted text, with its manual link");
        add();
        // binary_printf "%d", 65 >>> "<dir>/visual.bin"
        kind("binary_printf"); panel->format->setText("%d"); panel->values->setPlainText("65");
        to(">>>",dir+"/visual.bin");
        made=panel->formStatement(&why);
        check(made && made->verb=="binary_printf" && made->redirect==">>>" && manual("redirection"),
              "binary_printf form with an overwrite redirection");
        add();
        to(QString(),QString());
        made=panel->formStatement(&why);
        check(made && manual("binary_printf"),"binary_printf manual link");
        // print eprint 4, the eprint from the Expression dock's picker.
        expressions->contextChoice->setCurrentIndex(0);
        expressions->builder.reset(Expressions::hole()); expressions->refresh();
        expressions->literal->setText("4"); click(expressions->setLiteral);
        bool picked=false;
        expressions->refresh();
        for(int i=0;i<expressions->picker->count();++i)
            if(expressions->picker->item(i)->data(Qt::UserRole+2).toString()=="unary:eprint") {
                expressions->picker->setCurrentRow(i); click(expressions->insert); picked=true;
                const QUrl help(expressions->picker->item(i)->data(Qt::UserRole+3).toString());
                QFile page(help.toLocalFile());
                picked&=help.fragment()=="eprint" && page.open(QIODevice::ReadOnly) &&
                        page.readAll().contains("name=\"eprint\"");
                break;
            }
        kind("print"); to(QString(),QString());
        click(panel->expressionFromBuilder);
        made=panel->formStatement(&why);
        check(picked && made && made->expression=="eprint 4" && manual("eprint"),
              "eprint is a picker operator with its manual link, and the builder gives print eprint 4");
        add();
        // abort, then quit spelled exit.
        kind("abort");
        made=panel->formStatement(&why);
        check(made && made->kind==Statement::Kind::Abort && manual("abort") &&
              panel->flowRule->text().contains("ERROR 3234"),"abort form states the measured effect and links the manual");
        add();
        kind("quit"); panel->quitSpelling->setCurrentIndex(panel->quitSpelling->findData("exit"));
        made=panel->formStatement(&why);
        check(made && made->kind==Statement::Kind::Quit && made->verb=="exit" && manual("quit") &&
              panel->flowRule->text().contains("waits for a new datafile"),
              "quit form offers quit, exit and bye, states the measured effect and links the manual");
        add();
        visual=editor.program().emitCommandFile().source;
        save("visual.cmd",visual);
        log<<"visual source\n"<<visual<<'\n';
        const auto visualImport=importProgramText(visual);
        int quits=0; bool quitWarned=false;
        if(visualImport.valid) {
            walk(visualImport.program.statements,[&](const Statement &s) { quits+=s.kind==Statement::Kind::Quit; });
            for(const auto &d: visualImport.program.validate()) quitWarned|=d.code=="quit_effect";
        }
        check(visualImport.valid && visual.contains("errprintf \"21z visual %g\\n\", 3") &&
              visual.contains("print 7 >> \""+dir.toUtf8()+"/visual.txt\"") &&
              visual.contains("binary_printf \"%d\", 65 >>> \"") && visual.contains("print eprint 4") &&
              visual.contains("\nabort") && quits==1 && quitWarned,
              "widget gestures emit errprintf, redirection, binary_printf, eprint, abort and exit; quit is warned");
        click(panel->undo); click(panel->redo);
        check(!firstVisual.isEmpty() && editor.program().find(firstVisual)!=nullptr,
              "undo and redo keep the errprintf block's AuthorId");

        // A block edit of imported text rewrites only that block's bytes.
        const auto before=importProgramText(handwritten);
        auto after=before.program;
        Statement *edited=nullptr;
        for(auto &s: after.statements)
            if(s.kind==Statement::Kind::Printf && s.format=="21z total %d\\n") edited=&s;
        if(edited) { edited->verb="errprintf"; edited->redirect=">>"; edited->target="\""+dir+"/edit.txt\""; }
        QString patchWhy;
        const auto patch=edited?patchProgramText(handwritten,before.program,after,&patchWhy):std::nullopt;
        QByteArray expected=handwritten;
        expected.replace("printf \"21z total %d\\n\", 7\n",
                         "errprintf \"21z total %d\\n\", 7 >> \""+dir.toUtf8()+"/edit.txt\"\n");
        check(patch && patch->text==expected,"a dock edit of an imported printf (to errprintf with a redirection) "
              "changes only that block's bytes "+patchWhy);
    }

    // ---- 4. generated and handwritten text in real engines ------------------------------------
    // The handwritten text in a separate real engine, then the generated text
    // in the active engine through the Program dock's Run; stdout, stderr and
    // the files each writes are compared.
    const QString handPath=dir+"/handwritten.cmd",genPath=dir+"/generated.cmd";
    { QFile f(handPath); f.open(QIODevice::WriteOnly); f.write(handwritten); }
    { QFile f(genPath); f.open(QIODevice::WriteOnly); f.write(generated); }
    clearSandbox();
    Engine probe(nullptr);
    probe.launch(engineExecutable,root.filePath("fe/cube.fe"),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) && probe.ready,
          "a separate real engine loads fe/cube.fe");
    auto probeOut=probe.stdoutBytes.size(),probeErr=probe.stderrBytes.size();
    check(probe.submit("read \""+handPath+"\"") &&
          wait([&] { return probe.busy() || (probe.ready && probe.stdoutBytes.size()>probeOut); },10000) &&
          wait([&] { return probe.ready && !probe.busy(); },120000),"the separate engine reads the handwritten file");
    QTest::qWait(500);
    const auto handStdout=lines(probe.stdoutBytes.mid(probeOut)),handStderr=lines(probe.stderrBytes.mid(probeErr));
    const auto handFiles=sandboxFiles();
    clearSandbox();

    QStringList genStdout,genStderr;
    QMap<QString,QByteArray> genFiles;
    if(panel) {
        panel->sourceView->setPlainText(QString::fromUtf8(generated));
        QString why;
        const bool applied=panel->applyText(&why);
        const auto outStart=active.stdoutBytes.size(),errStart=active.stderrBytes.size();
        click(panel->run);
        check(applied && wait([&] { return active.busy() || (active.ready && active.stdoutBytes.size()>outStart); },10000) &&
              wait([&] { return active.ready && !active.busy(); },120000) && panel->runStdoutStart==outStart,
              "the Program dock runs the generated program in the active engine "+why);
        QTest::qWait(500);
        genStdout=lines(active.stdoutBytes.mid(outStart)); genStderr=lines(active.stderrBytes.mid(errStart));
        genFiles=sandboxFiles();
    }
    save("handwritten-stdout.txt",handStdout.join('\n').toUtf8());
    save("handwritten-stderr.txt",handStderr.join('\n').toUtf8());
    save("generated-stdout.txt",genStdout.join('\n').toUtf8());
    save("generated-stderr.txt",genStderr.join('\n').toUtf8());
    log<<"stdout handwritten "<<handStdout.join(" | ")<<'\n'<<"stdout generated   "<<genStdout.join(" | ")<<'\n';
    log<<"stderr handwritten "<<handStderr.join(" | ")<<'\n'<<"stderr generated   "<<genStderr.join(" | ")<<'\n';
    const QStringList expectedOut={"21z report 3","21z plain","21z total 7","5","5","6","1","21z sum 1","21z end"};
    const QStringList expectedErr={"21z warning 6","21z error line","21z no space","21z stderr only"};
    check(handStdout==expectedOut && genStdout==expectedOut,
          "generated and handwritten programs print the same standard output in real engines");
    check(handStderr==expectedErr && genStderr==expectedErr,
          "errprintf output arrives on standard error only, the same for both, and a redirection does not take it "
          "(D-009)");
    QStringList fileLog;
    for(auto it=handFiles.cbegin();it!=handFiles.cend();++it)
        fileLog<<it.key()+" "+QString::fromLatin1(it.value().toHex(' '));
    log<<"files "<<fileLog.join(" ; ")<<'\n';
    QByteArray binary;
    binary.append("\x41\x00",2).append("\x42\x00\x00\x00",4).append("\x00\x00\x00\x00\x00\x00\xf8\x3f",8).append("ok");
    check(handFiles==genFiles && handFiles.value("append.txt")=="21z appended\r\n21z appended again\r\n" &&
          handFiles.value("over.txt")=="21z second 2\r\n" && handFiles.value("named.txt")=="21z named\r\n" &&
          handFiles.value("n21.txt")=="21z by sprintf\r\n" && handFiles.value("binary.bin")==binary &&
          handFiles.value("pipe.txt").trimmed()=="21z piped" && handFiles.contains("errfile.txt") &&
          handFiles.value("errfile.txt").isEmpty(),
          "both write identical files: >> appends, >>> overwrites, a string variable and sprintf name files, "
          "binary_printf writes little-endian bytes, | pipes to the shell, errprintf leaves its file empty");
    probe.stop(); wait([&] { return probe.finished; },10000);

    // ---- 5. abort in the active engine ----------------------------------------------------
    if(panel) {
        const QByteArray aborting=
            "print \"21z before abort\"\n"
            "procedure stop_21z() {\n"
            "    print \"21z in procedure\";\n"
            "    abort;\n"
            "    print \"21z not printed\";\n"
            "}\n"
            "stop_21z()\n"
            "print \"21z not reached\"\n"
            "late_21z := 1\n";
        save("abort.cmd",aborting);
        panel->sourceView->setPlainText(QString::fromUtf8(aborting));
        QString why;
        const bool applied=panel->applyText(&why);
        AuthorId abortId;
        walk(panel->editor.program().statements,[&](const Statement &s) {
            if(s.kind==Statement::Kind::Abort) abortId=s.authorId;
        });
        const auto generation=active.stateGeneration;
        const auto outStart=active.stdoutBytes.size(),errStart=active.stderrBytes.size();
        panel->mapped.clear();
        click(panel->run);
        check(applied && !abortId.isEmpty() &&
              wait([&] { return active.busy() || (active.ready && active.stdoutBytes.size()>outStart); },10000) &&
              wait([&] { return active.ready && !active.busy(); },120000),"the abort program runs in the active engine");
        QTest::qWait(500);
        const auto out=lines(active.stdoutBytes.mid(outStart)),err=lines(active.stderrBytes.mid(errStart));
        save("abort-stdout.txt",out.join('\n').toUtf8()); save("abort-stderr.txt",err.join('\n').toUtf8());
        bool located=false;
        for(const auto &m: panel->mapped) located|=m.code=="3234" && m.location.statement==abortId;
        log<<"abort stdout "<<out.join(" | ")<<"\nabort stderr "<<err.join(" | ")<<"\nabort run status "
           <<panel->runStatus->text()<<'\n';
        check(out==QStringList({"21z before abort","21z in procedure"}) && err.join(' ').contains("ERROR 3234") &&
              located,"abort ends the whole program (the procedure, the rest of the file) with ERROR 3234, mapped "
              "to the abort block");
        check(active.ready && active.haveState && active.boundary!="NO_MODEL" &&
              active.stateGeneration==generation,"after abort the model is kept and the engine is ready");
        // The CLI: the same, and a definition after abort is not read.
        { QFile f(dir+"/abort.cmd"); f.open(QIODevice::WriteOnly); f.write(aborting); }
        const auto cliAbort=lines(runCli(dir+"/abort.cmd","print late_21z\n"),aborting);
        log<<"CLI abort "<<cliAbort.join(" | ")<<'\n';
        check(marked(cliAbort).join(" | ").startsWith("21z before abort | 21z in procedure | ERROR 3234") &&
              !cliAbort.join(' ').contains("21z not") && cliAbort.join(' ').contains("2381"),
              "the CLI aborts the same way and never reads the definition after abort (2381 for late_21z)");
    }

    // ---- 6. quit in a real engine and the CLI ---------------------------------------------
    for(const QString spelling: {"quit","exit","bye"}) {
        const QByteArray quitting=("print \"21z before "+spelling+"\"\n"+spelling+"\nprint \"21z after "+spelling+"\"\n").toUtf8();
        const QString path=dir+"/"+spelling+".cmd";
        { QFile f(path); f.open(QIODevice::WriteOnly); f.write(quitting); }
        const auto typed=importProgramText(quitting);
        bool warned=false; int quits=0;
        if(typed.valid) {
            walk(typed.program.statements,[&](const Statement &s) { quits+=s.kind==Statement::Kind::Quit && s.verb==spelling; });
            for(const auto &d: typed.program.validate()) warned|=d.code=="quit_effect" && d.severity==Diagnostic::Warning;
        }
        Engine quitter(nullptr);
        quitter.launch(engineExecutable,root.filePath("fe/cube.fe"),root.absolutePath());
        wait([&] { return (quitter.ready && quitter.haveState) || quitter.failed || quitter.finished; });
        const auto start=quitter.stdoutBytes.size();
        quitter.submit("read \""+path+"\"");
        const bool noModel=wait([&] { return quitter.boundary=="NO_MODEL" && quitter.inputContext()=="file_name"; },60000);
        QTest::qWait(300);
        const auto out=lines(quitter.stdoutBytes.mid(start));
        log<<spelling<<" engine: boundary "<<quitter.boundary<<" input "<<quitter.inputContext()<<" stdout "
           <<out.join(" | ")<<'\n';
        const bool engineOk=noModel && marked(out)==QStringList({"21z before "+spelling});
        quitter.stop(); wait([&] { return quitter.finished; },10000);
        int code=-2;
        const auto cliOut=lines(runCli(path,"print \"21z master after\"\n",&code),quitting);
        log<<spelling<<" CLI exit "<<code<<" "<<marked(cliOut).join(" | ")<<'\n';
        check(typed.valid && quits==1 && typed.opaque.isEmpty() && warned && engineOk && code==0 &&
              marked(cliOut)==QStringList({"21z before "+spelling}),
              "'"+spelling+"' is a typed quit block, warned; the real engine drops the model and asks for a datafile "
              "(NO_MODEL) and the CLI exits with code 0; nothing after it runs");
    }

    // ---- 7. the author refuses what the engine refuses -----------------------------------------
    struct Refusal { QByteArray text; QString code; QString engine; };
    const QList<Refusal> refusals={
        {"vv_21z := eprint 4 + 1\n","eprint_operand","3711"},
        {"print sqrt(eprint 4)\n","eprint_operand","3711"},
        {"print -eprint 3\n","eprint_operand","3711"},
        {"print 1 >> 3\n","redirect_target","2331"},
        {"print 1 >>> 3\n","redirect_target","2332"},
        {"print 1 | 3\n","redirect_target","2330"},
        {"binary_printf \"%s\", 65\n","binary_argument","3212"},
        {"binary_printf \"%d%d\", 65\n","binary_arity","4023"},
        {"printf \"%s %d\\n\", sprintf \"a%d\", 1, 2\n","format_argument","3111"},
        {"errprintf \"%d %d\\n\", 1\n","format_arity","2044"},
        {"ii_21z := 0\nwhile eprint (ii_21z < 2) do ii_21z += 1\n","eprint_test","1298"},
        {"{ print 1 } eprint 2\n","eprint_test","1387"},
        {"print eprint 7 >> \"DIR/crash.txt\"\n","redirect_eprint","crash"},
    };
    int refused=0;
    for(const auto &r: refusals) {
        const auto text=withDir(r.text);
        const auto typed=importProgramText(text);
        const auto diagnostics=typed.valid?typed.program.validate():QList<Diagnostic>{};
        const QString path=dir+"/refused.cmd";
        { QFile f(path); f.open(QIODevice::WriteOnly|QIODevice::Truncate); f.write(text); }
        int code=0;
        const auto cliOut=runCli(path,"print \"21z alive\"\n",&code);
        const bool engine=r.engine=="crash"?code!=0:cliOut.contains(("ERROR "+r.engine).toUtf8());
        const bool ok=typed.valid && typed.opaque.isEmpty() && hasCode(diagnostics,r.code) && engine;
        refused+=ok;
        log<<(ok?"refused ":"NOT REFUSED ")<<QString::fromUtf8(text).simplified()<<" -> author "<<r.code
           <<(hasCode(diagnostics,r.code)?" yes":" no")<<", engine "<<r.engine<<(engine?" yes":" no")
           <<" (exit "<<code<<")\n";
    }
    check(refused==refusals.size(),QString("the author refuses all %1 measured engine failures (3711, 2331, 2332, "
                                           "2330, 3212, 4023, 3111, 2044, 1298, 1387 and the access violation of a "
                                           "redirected print eprint) as typed blocks").arg(refusals.size()));

    // eprint where the CLI keeps it (engine-rules.txt): the author accepts it.
    const QList<QByteArray> accepted={
        "print eprint 4\n","vv_21z := eprint 4\n","print eprint -3\n","print eprint eprint 3\n",
        "print sum(body, eprint 1)\n","printf \"%g\\n\", eprint 4\n","errprintf \"%g\\n\", eprint 4\n",
        "define aa_21z real[2]\naa_21z[1] := eprint 5\n","print vertex[eprint 1].x\n","print (eprint 1) ? 2 : 3\n",
        "set vertex[1] x eprint 0.5\n","foreach vertex vv where eprint (id < 2) do print vv.id\n",
        "function real ff_21z(real bb) { return eprint bb }\nprint ff_21z(2)\n",
        "procedure pp_21z(real aa) { print aa }\npp_21z(eprint 6)\n",
        "printf \"%g\\n\", eprint 4 >> \"DIR/kept.txt\"\n"};
    int kept=0;
    for(const auto &text: accepted) {
        const auto typed=importProgramText(withDir(text));
        bool errors=!typed.valid || !typed.opaque.isEmpty();
        if(typed.valid) for(const auto &d: typed.program.validate()) errors|=d.severity==Diagnostic::Error;
        const QString path=dir+"/accepted.cmd";
        { QFile f(path); f.open(QIODevice::WriteOnly|QIODevice::Truncate); f.write(withDir(text)); }
        int code=0;
        const auto cliOut=runCli(path,{},&code);
        const bool engine=code==0 && !cliOut.contains("ERROR");
        kept+=!errors && engine;
        log<<(!errors && engine?"accepted ":"NOT ACCEPTED ")<<QString::fromUtf8(text).simplified()
           <<" -> author "<<(errors?"error":"ok")<<", engine "<<(engine?"ok":"error")<<'\n';
    }
    check(kept==accepted.size(),QString("the author accepts eprint in all %1 positions where the CLI runs it without "
                                        "error").arg(accepted.size()));

    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    log.flush();
    return passed?0:1;
}

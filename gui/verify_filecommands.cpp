// 21aa: files, dynamic commands and action blocks (program.files,
// program.exec, program.action_blocks) in real engines.  Checks that read,
// load, permload, addload, dump, logfile, system, chdir, exec, backquoted
// commands, redirection of any command, whole-model list reports, the
// graphics output menu with its answers and the subcommand prompt import as
// typed blocks, are built with dock widgets and manual links, and run like
// handwritten text; that a load block ends the program and updates the model
// origin as an Apply does; and that the author refuses what the CLI refuses.
// Every side effect lands in a temporary directory.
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

// Output lines without prompts, echoes of `source`, subcommand prompts (which
// echo the raw line read) or the heap report.
QStringList lines(const QByteArray &bytes,const QByteArray &source={})
{
    QStringList echoed;
    for(const auto &line: QString::fromUtf8(source).replace("\r\n","\n").split('\n'))
        if(!line.trimmed().isEmpty()) echoed<<line.trimmed();
    QStringList out;
    static const QRegularExpression prompt("^((Enter command|Subcommand(\\(\\d+\\))?): ?)+");
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        // A prompt is followed by what the engine printed on its line.
        line.remove(prompt);
        if(line.startsWith("more>") || line.trimmed().isEmpty()) continue;
        if(echoed.contains(line.trimmed())) continue;
        out<<line.trimmed();
    }
    return out;
}

QStringList marked(const QStringList &all)
{
    QStringList out;
    for(const auto &line: all) if(line.startsWith("21aa") || line.contains("ERROR")) out<<line;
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

const QStringList ourRows={"program.files","program.exec","program.action_blocks"};

} // namespace

int verifyFileCommands(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    const QString rootPath=QDir::fromNativeSeparators(root.absolutePath());
    check(wait([&] { return active.ready && active.haveState; }),"active real engine reaches a ready boundary");

    // Every file a program reads or writes is in a temporary directory.
    QTemporaryDir sandbox;
    check(sandbox.isValid(),"temporary directory for side effects");
    const QString dir=QDir::fromNativeSeparators(sandbox.path());
    auto write=[&](const QString &name,const QByteArray &bytes) {
        QFile f(dir+"/"+name);
        return f.open(QIODevice::WriteOnly|QIODevice::Truncate) && f.write(bytes)==bytes.size();
    };
    QFile cubeFile(root.filePath("fe/cube.fe"));
    const QByteArray cube=cubeFile.open(QIODevice::ReadOnly)?cubeFile.readAll():QByteArray();
    QByteArray two=cube.left(cube.indexOf("\nread"))+"\nread\nprint \"21aa two loaded\"\n";
    const QStringList inputs={"inner.cmd","two.fe"};
    check(write("inner.cmd","print \"21aa inner\"\n") && write("two.fe",two),
          "inner.cmd and two.fe (cube.fe whose read section prints '21aa two loaded') written");
    auto sandboxFiles=[&] {
        QMap<QString,QByteArray> files;
        for(const auto &info: QDir(dir).entryInfoList(QDir::Files,QDir::Name)) {
            if(info.suffix()=="cmd" || inputs.contains(info.fileName())) continue;
            QFile f(info.absoluteFilePath());
            if(f.open(QIODevice::ReadOnly)) files.insert(info.fileName(),f.readAll());
        }
        return files;
    };
    auto clearSandbox=[&] {
        for(const auto &info: QDir(dir).entryInfoList(QDir::Files))
            if(info.suffix()!="cmd" && !inputs.contains(info.fileName())) QFile::remove(info.absoluteFilePath());
    };
    auto withDir=[&](QByteArray text) { return text.replace("DIR",dir.toUtf8()).replace("ROOT",rootPath.toUtf8()); };

    // ---- 1. the handwritten fixture imports as typed blocks ----------------------------------
    const QByteArray handwritten=withDir(
        "// 21aa files, dynamic commands and action blocks: every file goes to DIR\n"
        "chdir \"DIR\"\n"
        "read \"inner.cmd\"\n"
        "name_21aa := \"inner.cmd\"\n"
        "read name_21aa\n"
        "read sprintf \"%s.cmd\", \"inner\"\n"
        "dump \"fixture.dmp\"\n"
        "dump sprintf \"fixture%d.dmp\", 2\n"
        "logfile \"log.txt\"\n"
        "print \"21aa logged\"\n"
        "logfile off\n"
        "system \"echo 21aa system> system.txt\"\n"
        "exec \"print 2100\"\n"
        "exec sprintf \"print %d\", 2101\n"
        "vv_21aa := `ww_21aa := 7; print \"21aa backquote\"`, ww_21aa*2\n"
        "print vv_21aa\n"
        "list topinfo >> \"topinfo.txt\"\n"
        "list bottominfo >>> \"bottominfo.txt\"\n"
        "dodump_21aa := { print \"21aa piped\"; list procedures }\n"
        "dodump_21aa | \"sort > pipe.txt\"\n"
        "{ print \"21aa block\" } >> \"block.txt\"\n"
        "exec \"print 2102\" >> \"exec.txt\"\n"
        "postscript \"picture.eps\"\n"
        "ooglfile \"picture\"\n"
        "binary_off_file \"picture.boff\"\n"
        "P\n"
        "6\n"
        "menu.off\n"
        "P\n"
        "4\n"
        "menu.tri\n"
        "'P'\n"
        "3\n"
        "n\n"
        "y\n"
        "i\n"
        "menups\n"
        "subcommand\n"
        "print \"21aa sub\"\n"
        "q\n"
        "addload \"two.fe\"\n"
        "print vertex_count\n"
        "chdir \"ROOT\"\n"
        "print \"21aa end\"\n");
    check(save("handwritten.cmd",handwritten),"handwritten fixture saved (paths in a temporary directory)");
    const auto imported=importProgramText(handwritten);
    QMap<QString,int> typed;
    if(imported.valid) walk(imported.program.statements,[&](const Statement &s) {
        if(s.kind==Statement::Kind::File) typed[s.verb]++;
        if(s.kind==Statement::Kind::Exec) typed["exec"]++;
        if(s.kind==Statement::Kind::Report) typed["report"]++;
        if(s.kind==Statement::Kind::GraphicsMenu) typed["menu"]++;
        if(s.kind==Statement::Kind::Subcommand) typed["subcommand"]++;
        if(s.backquoted()) typed["backquote"]++;
        if(!s.redirect.isEmpty()) typed["redirect"]++;
    });
    QStringList typedLog;
    for(auto it=typed.cbegin();it!=typed.cend();++it) typedLog<<it.key()+" "+QString::number(it.value());
    log<<"typed: "<<typedLog.join(", ")<<" opaque "<<imported.opaque.size()<<'\n';
    for(const auto &d: imported.diagnostics) log<<"import diagnostic "<<d.message<<'\n';
    for(const auto &r: imported.opaque) log<<"opaque "<<r.coverageId<<'\n';
    check(imported.valid && imported.opaque.isEmpty() && typed.value("chdir")==2 && typed.value("read")==3 &&
          typed.value("dump")==2 && typed.value("logfile")==2 && typed.value("system")==1 && typed.value("exec")==3 &&
          typed.value("backquote")==1 && typed.value("report")==3 && typed.value("redirect")==5 &&
          typed.value("postscript")==1 && typed.value("ooglfile")==1 && typed.value("binary_off_file")==1 &&
          typed.value("menu")==3 && typed.value("subcommand")==1 && typed.value("addload")==1,
          "the fixture imports as typed file, exec, backquote, redirection, report, menu and subcommand blocks with "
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
    log<<"generated source\n"<<generated<<'\n';
    const auto again=importProgramText(generated);
    QString difference;
    check(again.valid && sameProgram(again.program,imported.program,&difference) &&
          again.program.emitCommandFile().source==generated,
          "generated source reimports as the same typed program "+difference);
    // The menu's answer lines carry no AuthorId comment; its P line does.
    check(generated.contains("\nP  // @author ") && generated.contains("\n6\nmenu.off\n") &&
          generated.contains("\nsubcommand  // @author ") && generated.contains("\nq  // @author ") &&
          generated.contains("vv_21aa := `ww_21aa := 7; print \"21aa backquote\"`, ww_21aa*2  // @author "),
          "canonical text: bare answer lines after P, subcommand ... q, backquotes on one line");

    // ---- 2. the sample corpus -------------------------------------------------------------
    const auto cli=QFileInfo(engineExecutable).dir().filePath("evolver.exe");
    auto runCli=[&](const QString &path,const QByteArray &input,int *exitCode=nullptr,const QString &model={}) {
        QProcess process;
        process.setWorkingDirectory(dir);
        process.start(cli,{"-p1",model.isEmpty()?root.filePath("fe/cube.fe"):model});
        if(!process.waitForStarted(10000)) return QByteArray();
        process.write((path.isEmpty()?QByteArray():("read \""+QDir::fromNativeSeparators(path)+"\"\n").toUtf8())+
                      input+"q\nq\n");
        process.closeWriteChannel();
        if(!process.waitForFinished(60000)) { process.kill(); process.waitForFinished(5000); }
        if(exitCode) *exitCode=process.exitStatus()==QProcess::NormalExit?process.exitCode():-1;
        return process.readAllStandardOutput()+process.readAllStandardError();
    };
    auto errors=[](const QStringList &l) { QStringList e; for(const auto &x: l) if(x.contains("ERROR")) e<<x; return e; };
    int corpus=0,corpusOk=0;
    for(const auto &fixture: {"fe/bonnet_movie.cmd","fe/compdump.cmd","fe/gzipdump.cmd","fe/multiplicate.cmd",
                              "fe/orderdmp.cmd","fe/strdup.cmd","fe/wetfoam2.cmd"}) {
        ++corpus;
        QFile file(root.filePath(fixture));
        const auto bytes=file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
        const auto sample=importProgramText(bytes);
        int opaque=0,blocks=0;
        for(const auto &r: sample.opaque) opaque+=ourRows.contains(r.coverageId);
        if(sample.valid) walk(sample.program.statements,[&](const Statement &s) {
            blocks+=s.kind==Statement::Kind::File || s.kind==Statement::Kind::Report ||
                    (!s.redirect.isEmpty() && s.kind==Statement::Kind::Call);
        });
        const auto canonical=sample.valid?sample.program.emitCommandFile().source:QByteArray();
        const QString canonicalPath=dir+"/canonical-"+QFileInfo(fixture).fileName();
        write("canonical-"+QFileInfo(fixture).fileName(),canonical);
        const auto original=lines(runCli(root.filePath(fixture),{}),bytes);
        const auto reread=lines(runCli(canonicalPath,{}),canonical);
        const bool ok=sample.valid && opaque==0 && blocks>0 && sample.emission.source==bytes &&
                      errors(original)==errors(reread);
        corpusOk+=ok;
        log<<QString("%1: valid %2, typed 21aa blocks %3, 21aa kept text %4, bytes kept %5, CLI errors original %6 "
                     "canonical %7").arg(fixture).arg(sample.valid).arg(blocks).arg(opaque)
                 .arg(sample.emission.source==bytes).arg(errors(original).size()).arg(errors(reread).size())<<'\n';
        clearSandbox();
    }
    {
        // fe/addload_example.fe's read section: addload inside a for loop.
        ++corpus;
        QFile file(root.filePath("fe/addload_example.fe"));
        const auto bytes=file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
        int firstLine=1;
        const auto start=readSectionStart(bytes,&firstLine);
        ProgramImportOptions options; options.firstLine=firstLine;
        const auto sample=importProgramText(start>=0?bytes.mid(start):QByteArray(),options);
        int opaque=0,addloads=0;
        for(const auto &r: sample.opaque) opaque+=ourRows.contains(r.coverageId);
        if(sample.valid) walk(sample.program.statements,[&](const Statement &s) {
            addloads+=s.kind==Statement::Kind::File && s.verb=="addload";
        });
        // The datafile with its read section in canonical form loads like the original.
        const auto rewritten=bytes.left(start)+(sample.valid?sample.program.emitReadSection(firstLine).source:QByteArray());
        write("addload_original.fe",bytes); write("addload_canonical.fe",rewritten);
        const auto original=lines(runCli({},"print vertex_count\nprint body_count\n",nullptr,dir+"/addload_original.fe"));
        const auto reread=lines(runCli({},"print vertex_count\nprint body_count\n",nullptr,dir+"/addload_canonical.fe"));
        auto counts=[](const QStringList &l) { QStringList c; for(const auto &x: l) { bool ok=false; x.toInt(&ok); if(ok) c<<x; } return c; };
        const bool ok=sample.valid && opaque==0 && addloads==1 && sample.emission.source==bytes.mid(start) &&
                      counts(original)==counts(reread) && !counts(original).isEmpty() && errors(original)==errors(reread);
        corpusOk+=ok;
        log<<QString("fe/addload_example.fe#read: valid %1, addload blocks %2, 21aa kept text %3, CLI counts original "
                     "%4 canonical %5").arg(sample.valid).arg(addloads).arg(opaque).arg(counts(original).join(" "))
                 .arg(counts(reread).join(" "))<<'\n';
        clearSandbox();
    }
    check(corpus==corpusOk,QString("the %1 sample programs with program.files and program.action_blocks text import "
                                   "those forms as typed blocks, keep their bytes, and read in the CLI with the same "
                                   "result in both forms").arg(corpus));

    // ---- 3. dock widgets and manual links -------------------------------------------------
    shell.setAuthorMode(true);
    shell.confirmDiscard=[&](const QString &) { return true; };
    auto *panel=shell.programPanel;
    auto *expressions=shell.expressionPanel;
    check(panel && expressions && panel->fileVerb && panel->fileArgument && panel->fileArgumentKind &&
          panel->reportVerb && panel->menuChoice && panel->menuFile && panel->fileRule && panel->fileManual,
          "Program dock exposes file, exec, report, menu, subcommand and manual controls");
    QByteArray visual;
    if(panel && expressions) {
        shell.programDock->raise();
        QTest::qWait(100);
        auto &editor=panel->editor;
        auto kind=[&](const QString &which) { panel->blockKind->setCurrentIndex(panel->blockKind->findData(which)); };
        auto manual=[&](const QString &anchor) {
            const QUrl url(panel->fileManualUrl());
            QFile file(url.toLocalFile());
            const bool ok=url.fragment()==anchor && file.open(QIODevice::ReadOnly) &&
                          file.readAll().contains(("name=\""+url.fragment()+"\"").toUtf8());
            if(!ok) log<<"manual "<<url.toString()<<" expected #"<<anchor<<'\n';
            return ok;
        };
        auto add=[&](const QString &where=QString("after"))->AuthorId {
            panel->insertWhere->setCurrentIndex(panel->insertWhere->findData(where));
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
        auto file=[&](const QString &verb,const QString &argument) {
            kind("file");
            panel->fileVerb->setCurrentIndex(panel->fileVerb->findData(verb));
            panel->fileArgumentKind->setCurrentIndex(panel->fileArgumentKind->findData("text"));
            panel->fileArgument->setText(argument);
        };
        click(panel->newProgram);
        QString why;
        // read "<dir>/inner.cmd": the file named as plain text.
        file("read",dir+"/inner.cmd"); to(QString(),QString());
        auto made=panel->formStatement(&why);
        check(made && made->kind==Statement::Kind::File && made->verb=="read" &&
              made->expression=="\""+dir+"/inner.cmd\"" && manual("read") &&
              panel->fileRule->isVisibleTo(panel) && panel->fileRule->text().contains("1355"),
              "read form writes the plain file name as a quoted text, states its measured effect and links the manual");
        const auto firstVisual=add();
        // dump, the file from the Expression dock's builder.
        expressions->contextChoice->setCurrentIndex(0);
        expressions->builder.reset(Expressions::hole()); expressions->refresh();
        expressions->literal->setText(dir+"/visual.dmp"); click(expressions->setString);
        file("dump",QString());
        click(panel->fileArgumentFromBuilder);
        made=panel->formStatement(&why);
        check(made && made->verb=="dump" && made->expression=="\""+dir+"/visual.dmp\"" &&
              panel->fileArgumentKind->currentData().toString()=="expression" && manual("dump"),
              "dump form takes its file from the expression builder, with its manual link "+why);
        add();
        file("chdir",QDir::toNativeSeparators(dir)+"\\");
        made=panel->formStatement(&why);
        check(!made,"a directory named as text ending in a backslash is refused before it reaches the text");
        file("system","echo 21aa visual>"+dir+"/visual-system.txt");
        made=panel->formStatement(&why);
        check(made && made->verb=="system" && manual("system"),"system form with its manual link");
        add();
        file("logfile|off",QString());
        made=panel->formStatement(&why);
        check(made && made->verb=="logfile" && made->spelling=="off" && manual("logfile") &&
              !panel->fileArgument->isVisibleTo(panel),"logfile off form takes no file");
        // exec with its text as plain text.
        kind("exec");
        panel->fileArgumentKind->setCurrentIndex(panel->fileArgumentKind->findData("text"));
        panel->fileArgument->setText("print 2200");
        made=panel->formStatement(&why);
        check(made && made->kind==Statement::Kind::Exec && made->expression=="\"print 2200\"" && manual("exec") &&
              panel->fileRule->text().contains("2381"),"exec form writes its command text as a quoted text");
        add();
        // list topinfo appended to a file.
        kind("report");
        panel->reportVerb->setCurrentIndex(panel->reportVerb->findData("topinfo"));
        to(">>",dir+"/visual-top.txt");
        made=panel->formStatement(&why);
        check(made && made->kind==Statement::Kind::Report && made->verb=="topinfo" && made->redirect==">>" &&
              manual("list topinfo") && panel->outputTo->isVisibleTo(panel),
              "report form with a redirection of its output, and its manual link");
        add();
        to(QString(),QString());
        // The graphics menu: OFF, the file answered on the next line.
        kind("graphics_menu");
        panel->menuChoice->setCurrentIndex(panel->menuChoice->findData("6"));
        panel->menuFile->setText(dir+"/visual.off");
        made=panel->formStatement(&why);
        check(made && made->kind==Statement::Kind::GraphicsMenu && made->verb=="6" &&
              made->values==QVector<QString>{dir+"/visual.off"} && manual("P") &&
              !panel->menuGrid->isVisibleTo(panel),"graphics menu form: choice and file name answer, manual link");
        add();
        panel->menuChoice->setCurrentIndex(panel->menuChoice->findData("3"));
        panel->menuGrid->setCurrentIndex(panel->menuGrid->findData("n"));
        panel->menuColors->setCurrentIndex(panel->menuColors->findData("y"));
        panel->menuLabels->setCurrentIndex(panel->menuLabels->findData("i"));
        panel->menuFile->setText(dir+"/visual");
        made=panel->formStatement(&why);
        check(made && made->values==QVector<QString>({"n","y","i",dir+"/visual"}) &&
              panel->menuGrid->isVisibleTo(panel),"PostScript menu form answers grid, colors, labels and file");
        add();
        // A subcommand with one command inside.
        kind("subcommand");
        made=panel->formStatement(&why);
        check(made && made->kind==Statement::Kind::Subcommand && manual("subcommand"),"subcommand form and manual link");
        const auto sub=add();
        kind("print"); panel->expression->setText("\"21aa visual sub\"");
        add("body");
        panel->selectBlock(sub);
        // vv := `ww := 5`, ww*3: the assignment, then a command before its value.
        kind("assignment"); panel->variableName->setCurrentText("vv_21aa");
        panel->assignOperator->setCurrentText(":="); panel->expression->setText("ww_21aa*3");
        const auto assigned=add();
        kind("assignment"); panel->variableName->setCurrentText("ww_21aa");
        panel->assignOperator->setCurrentText(":="); panel->expression->setText("5");
        const auto inner=add("init");
        panel->selectBlock(assigned);
        check(!assigned.isEmpty() && !inner.isEmpty() && editor.program().find(assigned) &&
              editor.program().find(assigned)->backquoted() && editor.program().label(inner).endsWith(".init.1") &&
              panel->fileRule->text().contains("twice") && manual("backquote"),
              "a command inserted before an assignment's value becomes backquoted, with its measured limits and "
              "manual link");
        kind("print"); panel->expression->setText("vv_21aa");
        add();
        visual=editor.program().emitCommandFile().source;
        save("visual.cmd",visual);
        log<<"visual source\n"<<visual<<'\n';
        const auto visualImport=importProgramText(visual);
        QList<Diagnostic> visualErrors;
        if(visualImport.valid) for(const auto &d: visualImport.program.validate())
            if(d.severity==Diagnostic::Error) { visualErrors<<d; log<<"visual error "<<d.code<<": "<<d.message<<'\n'; }
        check(visualImport.valid && visualImport.opaque.isEmpty() && visualErrors.isEmpty() &&
              visual.contains("read \""+dir.toUtf8()+"/inner.cmd\"") &&
              visual.contains("dump \""+dir.toUtf8()+"/visual.dmp\"") && visual.contains("exec \"print 2200\"") &&
              visual.contains("list topinfo >> \""+dir.toUtf8()+"/visual-top.txt\"") &&
              visual.contains("\nP  // @author") && visual.contains("\n6\n"+dir.toUtf8()+"/visual.off\n") &&
              visual.contains("\n3\nn\ny\ni\n") && visual.contains("subcommand  // @author") &&
              visual.contains("vv_21aa := `ww_21aa := 5`, ww_21aa*3"),
              "widget gestures emit read, dump, system, exec, a redirected report, both menus, a subcommand and a "
              "backquoted assignment, which import back as the same blocks");
        click(panel->undo); click(panel->redo);
        check(!firstVisual.isEmpty() && editor.program().find(firstVisual)!=nullptr && editor.program().find(inner),
              "undo and redo keep the read block's and the backquoted command's AuthorIds");

        // A block edit of imported text rewrites only that block's bytes.
        const auto before=importProgramText(handwritten);
        auto after=before.program;
        Statement *edited=nullptr;
        for(auto &s: after.statements)
            if(s.kind==Statement::Kind::File && s.verb=="dump" && s.expression=="\"fixture.dmp\"") edited=&s;
        if(edited) { edited->expression="\"edited.dmp\""; edited->redirect=">>"; edited->target="\"dump.txt\""; }
        QString patchWhy;
        const auto patch=edited?patchProgramText(handwritten,before.program,after,&patchWhy):std::nullopt;
        QByteArray expected=handwritten;
        expected.replace("dump \"fixture.dmp\"\n","dump \"edited.dmp\" >> \"dump.txt\"\n");
        check(patch && patch->text==expected,"a dock edit of an imported dump (another file, a redirection) changes only "
              "that block's bytes "+patchWhy);
    }

    // ---- 4. generated and handwritten text in real engines ------------------------------------
    // The handwritten text in a separate real engine, then the generated text
    // in the active engine through the Program dock's Run; stdout, stderr and
    // the files each writes are compared.
    const QString handPath=dir+"/handwritten.cmd",genPath=dir+"/generated.cmd";
    write("handwritten.cmd",handwritten); write("generated.cmd",generated);
    clearSandbox();
    Engine probe(nullptr);
    probe.launch(engineExecutable,root.filePath("fe/cube.fe"),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) && probe.ready,
          "a separate real engine loads fe/cube.fe");
    auto probeOut=probe.stdoutBytes.size(),probeErr=probe.stderrBytes.size();
    check(probe.submit("read \""+handPath+"\"") &&
          wait([&] { return probe.busy() || (probe.ready && probe.stdoutBytes.size()>probeOut); },10000) &&
          wait([&] { return probe.ready && !probe.busy(); },120000),"the separate engine reads the handwritten file");
    QTest::qWait(800);
    const auto handStdout=lines(probe.stdoutBytes.mid(probeOut),handwritten);
    const auto handStderr=lines(probe.stderrBytes.mid(probeErr));
    const auto handFiles=sandboxFiles();
    clearSandbox();
    probe.stop(); wait([&] { return probe.finished; },10000);

    QStringList genStdout,genStderr;
    QMap<QString,QByteArray> genFiles;
    if(panel) {
        panel->sourceView->setPlainText(QString::fromUtf8(generated));
        QString why;
        const bool applied=panel->applyText(&why);
        const auto outStart=active.stdoutBytes.size(),errStart=active.stderrBytes.size();
        const auto generation=active.stateGeneration;
        click(panel->run);
        check(applied && wait([&] { return active.busy() || (active.ready && active.stdoutBytes.size()>outStart); },10000) &&
              wait([&] { return active.ready && !active.busy(); },120000) && panel->runStdoutStart==outStart,
              "the Program dock runs the generated program in the active engine "+why);
        QTest::qWait(800);
        genStdout=lines(active.stdoutBytes.mid(outStart),generated); genStderr=lines(active.stderrBytes.mid(errStart));
        genFiles=sandboxFiles();
        check(active.stateGeneration==generation && shell.modelOrigin!=Shell::ModelOrigin::Program,
              "addload keeps the model generation, so the model origin is unchanged");
    }
    save("handwritten-stdout.txt",handStdout.join('\n').toUtf8());
    save("handwritten-stderr.txt",handStderr.join('\n').toUtf8());
    save("generated-stdout.txt",genStdout.join('\n').toUtf8());
    save("generated-stderr.txt",genStderr.join('\n').toUtf8());
    log<<"stdout handwritten "<<handStdout.join(" | ")<<'\n'<<"stdout generated   "<<genStdout.join(" | ")<<'\n';
    log<<"stderr handwritten "<<handStderr.join(" | ")<<'\n'<<"stderr generated   "<<genStderr.join(" | ")<<'\n';
    const QStringList expected={"21aa inner","21aa inner","21aa inner","21aa logged","21aa backquote","14",
                                "21aa sub","28","21aa end"};
    auto has=[&](const QStringList &out) {
        int at=0;
        for(const auto &line: out) if(at<expected.size() && line==expected[at]) ++at;
        return at==expected.size();
    };
    check(handStdout==genStdout && has(handStdout) && handStdout.contains("2100") && handStdout.contains("2101") &&
          handStdout.contains("Dumping to fixture.dmp.") && !handStdout.contains("2102") &&
          !handStdout.contains("21aa piped") && !handStdout.contains("21aa block"),
          "generated and handwritten programs print the same standard output in real engines (read three times, "
          "the backquoted command before its value, the subcommand, addload's 28 vertices); redirected output "
          "stays out of it");
    check(handStderr==genStderr && errors(handStderr).isEmpty(),"no engine error in either run");
    QStringList fileLog;
    for(auto it=handFiles.cbegin();it!=handFiles.cend();++it)
        fileLog<<it.key()+" ("+QString::number(it.value().size())+" bytes)";
    log<<"files "<<fileLog.join(", ")<<'\n';
    // The log file holds the commands the engine read, as written: compare
    // it without its echoed command lines.
    auto withoutEchoes=[](const QByteArray &bytes) {
        QStringList out;
        for(const auto &line: QString::fromUtf8(bytes).split("\r\n"))
            if(!line.startsWith("Enter command:")) out<<line;
        return out.join('\n');
    };
    bool sameFiles=handFiles.keys()==genFiles.keys();
    QStringList differing;
    for(auto it=handFiles.cbegin();it!=handFiles.cend();++it) {
        const auto other=genFiles.value(it.key());
        const bool same=it.key()=="log.txt"?withoutEchoes(it.value())==withoutEchoes(other):
                        it.key().endsWith(".eps") || it.key().endsWith(".ps")?
                            it.value().left(20)==other.left(20) && qAbs(it.value().size()-other.size())<64:
                        it.value()==other;
        if(!same) differing<<it.key();
    }
    log<<"differing files "<<differing.join(", ")<<'\n';
    const QStringList wanted={"fixture.dmp","fixture2.dmp","log.txt","system.txt","topinfo.txt","bottominfo.txt",
                              "pipe.txt","block.txt","exec.txt","picture.eps","picture.quad","picture.boff",
                              "menu.off","menu.tri","menups.ps"};
    bool allWritten=true;
    for(const auto &w: wanted) allWritten&=handFiles.contains(w) && !handFiles.value(w).isEmpty();
    check(sameFiles && differing.isEmpty() && allWritten && handFiles.value("exec.txt").trimmed()=="2102" &&
          handFiles.value("block.txt").trimmed()=="21aa block" && handFiles.value("pipe.txt").contains("21aa piped") &&
          handFiles.value("system.txt").trimmed()=="21aa system" && handFiles.value("menu.off").startsWith("OFF") &&
          handFiles.value("topinfo.txt").contains("datafilename") &&
          handFiles.value("log.txt").contains("21aa logged") && !handFiles.value("log.txt").contains("2100"),
          "both write the same files in the temporary directory: dumps, the log, system, list reports, the pipe, "
          "the redirected block and exec, PostScript and both menu files");

    // ---- 5. load: the program ends and the model origin follows -------------------------------
    if(panel) {
        const QByteArray loading=withDir("print \"21aa before load\"\n"
                                         "load \"DIR/two.fe\"\n"
                                         "print \"21aa after load\"\n");
        panel->sourceView->setPlainText(QString::fromUtf8(loading));
        QString why;
        const bool applied=panel->applyText(&why);
        bool warned=false;
        for(const auto &d: panel->editor.program().validate()) warned|=d.code=="file_load";
        const auto generation=active.stateGeneration;
        const auto outStart=active.stdoutBytes.size();
        const int records=int(shell.historyRecords.size());
        click(panel->run);
        check(applied && warned && wait([&] { return active.stateGeneration!=generation && active.ready && !active.busy() &&
                                                    !panel->runPending(); },120000),
              "a load block, warned, runs in the active engine and replaces the model "+why);
        QTest::qWait(500);
        const auto out=lines(active.stdoutBytes.mid(outStart),loading);
        log<<"load stdout "<<out.join(" | ")<<"\nload origin "<<shell.modelOriginText()<<" record "
           <<shell.modelLoadRecord<<" (run record "<<records<<")\n";
        check(marked(out)==QStringList({"21aa before load","21aa two loaded"}),
              "load ends the program: the new datafile's read section runs and the block after it does not");
        check(shell.modelOrigin==Shell::ModelOrigin::Datafile &&
              QFileInfo(shell.loadedModelPath)==QFileInfo(dir+"/two.fe") && shell.modelLoadRecord==records &&
              shell.modelLoadBytes==two && shell.modelOriginText().contains("two.fe"),
              "the model origin names the loaded datafile, the Run's History record and its bytes, as an Apply does");
        write("load.cmd",loading);
        const auto cliLoad=lines(runCli(dir+"/load.cmd","print vertex_count\n"),loading);
        log<<"CLI load "<<cliLoad.join(" | ")<<'\n';
        check(marked(cliLoad)==QStringList({"21aa before load","21aa two loaded"}) && cliLoad.contains("14"),
              "the CLI loads the same way (the block after load never runs)");
        // A load the shell cannot resolve: the origin says so.
        const QByteArray indirect=withDir("dn_21aa := \"DIR/two.fe\"\nload dn_21aa\n");
        panel->sourceView->setPlainText(QString::fromUtf8(indirect));
        const bool again=panel->applyText(&why);
        const auto second=active.stateGeneration;
        click(panel->run);
        check(again && wait([&] { return active.stateGeneration!=second && active.ready && !active.busy() &&
                                         !panel->runPending(); },120000) &&
              shell.modelOrigin==Shell::ModelOrigin::Program && shell.modelOriginText().contains("load dn_21aa") &&
              !panel->saveForCli(dir,"refused",true,&why),
              "a load named by a string variable leaves the origin a program load whose file is not resolved, and "
              "Save for CLI refuses it");
        // Back to cube.fe for what follows.
        shell.openModel(root.filePath("fe/cube.fe"));
        wait([&] { return active.ready && active.haveState && shell.modelOrigin==Shell::ModelOrigin::Datafile; });
    }

    // ---- 6. the author refuses what the engine refuses -----------------------------------------
    struct Refusal { QByteArray text; QString code; QString engine; };
    const QList<Refusal> refusals={
        {"read 3\n","file_target","2346"},
        {"load 3\n","file_target","2373"},
        {"dump 3\n","file_target","2374"},
        {"logfile 3\n","file_target","2338"},
        {"system 5\n","file_target","2350"},
        {"chdir 3\n","file_target","2352"},
        {"exec 5\n","file_target","2351"},
        {"logfile on\n","file_log_unnamed","2206"},
        {"pc_21aa ::= { permload \"DIR/two.fe\" }\npc_21aa\n","file_permload","3364"},
        {"permload \"DIR/two.fe\"\n","file_permload","3364"},
        {"exec \"if 1 print 2\"\n","exec_text","2334"},
        {"procedure pp_21aa(real kk) { exec \"print kk\" }\npp_21aa(4)\n","exec_scope","2381"},
        {"define aa_21aa real[2]\naa_21aa[1] := `ww_21aa := 2`, ww_21aa\n","backquote_target","2045"},
        {"vv_21aa := `print \"s\"`, \"text\"\n","backquote_text","3805"},
        {"list quantity nope_21aa\n","report_argument","1899"},
    };
    int refused=0;
    for(const auto &r: refusals) {
        const auto text=withDir(r.text);
        const auto typedRefusal=importProgramText(text);
        const auto diagnostics=typedRefusal.valid?typedRefusal.program.validate({},{{"hooke","method_instance"}}):
                               QList<Diagnostic>{};
        bool found=hasCode(diagnostics,r.code);
        // The quantity check is guidance against the engine's symbols.
        if(r.code=="report_argument") for(const auto &d: diagnostics) found|=d.code==r.code;
        write("refused.cmd",text);
        int code=0;
        const auto cliOut=runCli(dir+"/refused.cmd","print \"21aa alive\"\n",&code);
        const bool engine=cliOut.contains(("ERROR "+r.engine).toUtf8());
        const bool ok=typedRefusal.valid && typedRefusal.opaque.isEmpty() && found && engine;
        refused+=ok;
        log<<(ok?"refused ":"NOT REFUSED ")<<QString::fromUtf8(text).simplified()<<" -> author "<<r.code
           <<(found?" yes":" no")<<", engine "<<r.engine<<(engine?" yes":" no")<<'\n';
        clearSandbox();
    }
    check(refused==refusals.size(),QString("the author refuses all %1 measured engine failures as typed blocks with "
                                           "the engine's error").arg(refusals.size()));
    // Measured without an engine error: refused or warned with the measured effect.
    struct Measured { QByteArray text; QString code; bool error; QString evidence; };
    const QList<Measured> measured={
        {"vv_21aa := 1\nvv_21aa += `ww_21aa := 2`, ww_21aa\nprint vv_21aa\n","backquote_operator",true,"5"},
        {"{ vv_21aa := `ww_21aa := 1`, 3; print \"21aa twice\" }\n","backquote_not_last",true,"21aa twice"},
        {"shell\n","file_shell",true,""},
        {"keylogfile \"DIR/keys.txt\"\nprint 1\nkeylogfile off\n","file_keylog",false,""},
        {"subcommand\nload \"DIR/two.fe\"\nq\n","file_load_subcommand",true,"3634"},
    };
    int noted=0;
    for(const auto &m: measured) {
        const auto text=withDir(m.text);
        const auto typedMeasured=importProgramText(text);
        bool found=false;
        if(typedMeasured.valid) for(const auto &d: typedMeasured.program.validate())
            found|=d.code==m.code && (d.severity==Diagnostic::Error)==m.error;
        const bool typedOk=typedMeasured.valid && typedMeasured.opaque.isEmpty();
        bool engine=true;
        if(!m.evidence.isEmpty() && m.code!="file_shell") {
            write("measured.cmd",text);
            const auto raw=runCli(dir+"/measured.cmd",{});
            const auto out=lines(raw,text);
            engine=m.code=="backquote_not_last"?out.count("21aa twice")==2:
                   m.code=="backquote_operator"?out.contains("5"):QString::fromUtf8(raw).contains(m.evidence);
        }
        noted+=found && typedOk && engine;
        log<<(found && typedOk && engine?"noted ":"NOT NOTED ")<<QString::fromUtf8(text).simplified()<<" -> "<<m.code
           <<(m.error?" error":" warning")<<(found?" yes":" no")<<", engine "<<(engine?"as measured":"differs")<<'\n';
        clearSandbox();
    }
    check(noted==measured.size(),QString("the %1 measured failures without an engine error are refused or warned "
                                         "with the measured effect").arg(measured.size()));
    // A menu or subcommand inside a compound command reads its lines after the
    // whole command (measured): such text stays kept text on its row, and one
    // built there is refused.
    {
        const auto nested=importProgramText(withDir("{ P; print \"x\" }\n6\nDIR/nested.off\n"));
        const bool kept=nested.valid && !nested.opaque.isEmpty() &&
                        nested.opaque.first().coverageId=="program.action_blocks";
        ProgramEditor editor;
        Statement block; block.kind=Statement::Kind::Block;
        QString why;
        editor.insertStatement(block,-1,"block",&why);
        const auto blockId=editor.program().statements.value(0).authorId;
        Statement menu; menu.kind=Statement::Kind::GraphicsMenu; menu.verb="6"; menu.values={dir+"/nested.off"};
        editor.insertInto(blockId,"body",menu,-1,"menu",&why);
        Statement sub; sub.kind=Statement::Kind::Subcommand;
        editor.insertInto(blockId,"body",sub,-1,"subcommand",&why);
        const auto diagnostics=editor.program().validate();
        for(const auto &r: nested.opaque) log<<"nested kept "<<r.coverageId<<'\n';
        check(kept && hasCode(diagnostics,"menu_nested") && hasCode(diagnostics,"subcommand_nested"),
              "a menu inside a braced block stays kept text on program.action_blocks; one built inside a block is "
              "refused (menu_nested, subcommand_nested)");
    }

    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    log.flush();
    return passed?0:1;
}

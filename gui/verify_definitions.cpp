// 21y: prototypes, redefinitions and command lifetime in a real engine.
#include "authoring/programsource.h"
#include "engine.h"
#include "programs.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

using namespace Authoring;

int verifyDefinitions(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
        return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
    };
    const QDir root(active.workingDirectory().isEmpty()?QDir::currentPath():active.workingDirectory());
    QElapsedTimer timer; timer.start();
    while(!(active.ready && active.haveState) && timer.elapsed()<60000) QTest::qWait(20);
    check(active.ready && active.haveState,"active real engine reaches a ready boundary");

    const QByteArray handwritten=
        "procedure report_21y(integer nn);\n"
        "function real adjust_21y(real xx);\n"
        "procedure report_21y(integer nn) { printf \"21y procedure %d\\n\", nn; }\n"
        "function real adjust_21y(real xx) { return xx + 1; }\n"
        "report_21y(2)\n"
        "printf \"21y function %.15g\\n\", adjust_21y(2)\n"
        "ordinary_21y := { printf \"21y ordinary\\n\"; }\n"
        "lasting_21y ::= { printf \"21y lasting\\n\"; }\n"
        "ordinary_21y\nlasting_21y\n"
        "load \"fe/cube.fe\"\nlasting_21y\n";
    check(save("handwritten.cmd",handwritten),"handwritten fixture saved");
    const auto imported=importProgramText(handwritten);
    int prototypes=0,bodies=0,permanent=0,ordinary=0,targetOpaque=0;
    if(imported.valid) for(const auto &s: imported.program.statements) {
        if(s.isDefinition()) { prototypes+=s.prototype; bodies+=!s.prototype; }
        if(s.kind==Statement::Kind::Command) { permanent+=s.spelling=="permanent"; ordinary+=s.spelling.isEmpty(); }
    }
    for(const auto &r: imported.opaque)
        targetOpaque+=r.coverageId=="program.procedures" || r.coverageId=="program.functions" ||
                      r.coverageId=="program.macros";
    check(imported.valid && prototypes==2 && bodies==2 && permanent==1 && ordinary==1 && targetOpaque==0,
          "prototype and command fixtures import as typed blocks with no target source-only region");
    if(imported.valid) check(!ProgramDocument::hasErrors(imported.program.validate()),
                             "prototype, body and command bindings validate");
    const auto generated=imported.valid?imported.program.emitCommandFile().source:QByteArray();
    check(!generated.isEmpty() && save("generated.cmd",generated),"canonical source generated");
    const auto again=importProgramText(generated);
    check(again.valid && again.opaque.size()==imported.opaque.size() &&
          again.program.emitCommandFile().source==generated,
          "generated source reimports as the same typed program");
    for(const auto &fixture: {"fe/equi.cmd","fe/gaussmap.cmd",
                              "planning/gui/fixtures/authoring/v12-roundtrip-handwritten.cmd",
                              "planning/gui/fixtures/authoring/v12-opaque-handwritten.cmd"}) {
        QFile file(root.filePath(fixture));
        const auto sample=file.open(QIODevice::ReadOnly)?importProgramText(file.readAll()):ProgramImport();
        bool target=false;
        for(const auto &r: sample.opaque)
            target|=r.coverageId=="program.procedures" || r.coverageId=="program.functions" ||
                    r.coverageId=="program.macros";
        check(sample.valid && !target,QString("%1 imports without definition or macro source-only blocks").arg(fixture));
    }

    shell.setAuthorMode(true);
    auto *panel=shell.programPanel;
    check(panel && panel->blockKind && panel->callableName && panel->variableManual,
          "Program dock exposes definition and manual controls");
    if(panel) {
        auto manual=[&] {
            const QUrl url(panel->variableManualUrl());
            QFile file(url.toLocalFile());
            return file.open(QIODevice::ReadOnly) &&
                   file.readAll().contains(("name=\""+url.fragment()+"\"").toUtf8());
        };
        QTest::mouseClick(panel->newProgram,Qt::LeftButton);
        panel->blockKind->setCurrentIndex(panel->blockKind->findData("procedure_prototype"));
        panel->callableName->setText("visual_proc_21y");
        QString why;
        const auto proto=panel->formStatement(&why);
        check(proto && proto->prototype && proto->kind==Statement::Kind::Procedure && manual(),
              "procedure prototype form and manual link work");
        QTest::mouseClick(panel->addBlock,Qt::LeftButton);
        const auto id=panel->selectedBlock();
        panel->blockKind->setCurrentIndex(panel->blockKind->findData("function_prototype"));
        panel->callableName->setText("visual_func_21y");
        const auto function=panel->formStatement(&why);
        check(function && function->prototype && function->kind==Statement::Kind::Function && manual(),
              "function prototype form and manual link work");
        QTest::mouseClick(panel->addBlock,Qt::LeftButton);
        panel->blockKind->setCurrentIndex(panel->blockKind->findData("permanent_command"));
        panel->callableName->setText("visual_command_21y");
        const auto command=panel->formStatement(&why);
        check(command && command->kind==Statement::Kind::Command && command->spelling=="permanent" && manual(),
              "permanent command form and manual link work");
        QTest::mouseClick(panel->addBlock,Qt::LeftButton);
        const auto visual=panel->editor.program().emitCommandFile().source;
        const auto visualImport=importProgramText(visual);
        save("visual.cmd",visual);
        log<<"visual status "<<panel->status->text()<<" valid "<<visualImport.valid<<"\n";
        for(const auto &diagnostic: visualImport.diagnostics)
            log<<"visual diagnostic "<<diagnostic.message<<'\n';
        log<<"visual source\n"<<visual<<'\n'; log.flush();
        check(!id.isEmpty() && panel->editor.program().find(id) &&
              visual.contains("procedure visual_proc_21y ( );") &&
              visual.contains("visual_command_21y ::= {") && visualImport.valid,
              "widget gestures emit typed prototype and permanent command");
        QTest::mouseClick(panel->undo,Qt::LeftButton);
        QTest::mouseClick(panel->redo,Qt::LeftButton);
        check(panel->editor.program().find(id)!=nullptr,"undo and redo keep the prototype AuthorId");
        const auto labels=panel->findChildren<QLabel *>();
        bool rule=false;
        for(const auto *label: labels) rule|=label->text().contains("survives load");
        check(rule,"Program dock states the measured load rule");
        panel->blockKind->setCurrentIndex(panel->blockKind->findData("call"));
        panel->callTarget->setCurrentIndex(panel->callTarget->findData("engine-command:gogo"));
        const auto engineMacro=panel->formStatement(&why);
        check(engineMacro && engineMacro->verb=="command" && engineMacro->callee=="gogo" &&
              panel->editor.program().statementSource(*engineMacro)=="gogo",
              "published zero-argument macro has a visual bare-name call choice");
    }

    const auto cli=QFileInfo(engineExecutable).dir().filePath("evolver.exe");
    auto run=[&](const QString &name) {
        QProcess process;
        process.setWorkingDirectory(root.absolutePath());
        process.start(cli,{"-x","-p1","-f",QDir(directory).filePath(name),root.filePath("fe/cube.fe")});
        if(!process.waitForStarted(10000)) return QByteArray();
        process.write("q\nq\n"); process.closeWriteChannel();
        if(!process.waitForFinished(60000)) { process.kill(); return QByteArray(); }
        const auto output=process.readAllStandardOutput()+process.readAllStandardError();
        save(name+"-stdout.txt",output);
        return output;
    };
    const auto handwrittenOut=run("handwritten.cmd"),generatedOut=run("generated.cmd");
    auto reports=[](const QByteArray &out) {
        QStringList lines;
        for(const auto &line: QString::fromUtf8(out).replace("\r\n","\n").split('\n'))
            if(line.startsWith("21y ")) lines<<line.trimmed();
        return lines;
    };
    const auto expected=QStringList({"21y procedure 2","21y function 3","21y ordinary",
                                     "21y lasting","21y lasting"});
    log<<"handwritten "<<reports(handwrittenOut).join(" | ")<<'\n';
    log<<"generated "<<reports(generatedOut).join(" | ")<<'\n';
    check(reports(handwrittenOut)==expected && reports(generatedOut)==expected &&
          !handwrittenOut.contains("ERROR") && !generatedOut.contains("ERROR"),
          "generated and handwritten source agree in real CLI; permanent command survives load");

    const QByteArray repeated=
        "procedure reused_21y(integer xx) { printf \"21y repeat %d\\n\", xx; }\n"
        "function real twice_21y(real xx) { return xx * 2; }\n"
        "reused_21y(3)\nprintf \"21y double %.15g\\n\", twice_21y(3)\n";
    const QString repeatedPath=QDir(directory).filePath("reused.cmd").replace('\\','/');
    const QByteArray master=("read \""+repeatedPath+"\"\nread \""+repeatedPath+"\"\n").toUtf8();
    check(save("reused.cmd",repeated) && save("master.cmd",master),"same-engine reuse fixture saved");
    const auto reusedOut=run("master.cmd");
    check(reports(reusedOut)==QStringList({"21y repeat 3","21y double 6","21y repeat 3","21y double 6"}) &&
          !reusedOut.contains("ERROR"),"procedure and function names can be defined in two program runs in one engine");

    const QByteArray lifetime=
        "temporary_21y := { printf \"21y temporary\\n\"; }\n"
        "lasting_21y ::= { printf \"21y lasting\\n\"; }\n"
        "r :::= { printf \"21y override\\n\"; }\n"
        "temporary_21y\nr\nload \"fe/cube.fe\"\nlasting_21y\nr\n";
    check(save("lifetime.cmd",lifetime),"command lifetime fixture saved");
    const auto lifetimeOut=run("lifetime.cmd");
    check(reports(lifetimeOut)==QStringList({"21y temporary","21y override","21y lasting"}) &&
          lifetimeOut.contains("Vertices: 50") && !lifetimeOut.contains("ERROR"),
          "load clears an ordinary command and letter override, and keeps a permanent command");
    const QByteArray expired="temporary_21y := { printf \"21y temporary\\n\"; }\n"
                             "load \"fe/cube.fe\"\ntemporary_21y\n";
    check(save("expired.cmd",expired),"expired command fixture saved");
    const auto expiredOut=run("expired.cmd");
    check(expiredOut.contains("syntax error") && !expiredOut.contains("21y temporary\n"),
          "calling an ordinary command after load is refused by the real engine");
    const QByteArray unimplemented="procedure not_ready_21y(integer nn);\nnot_ready_21y(1)\n";
    const auto unimplementedImport=importProgramText(unimplemented);
    bool earlyCall=false;
    if(unimplementedImport.valid)
        for(const auto &diagnostic: unimplementedImport.program.validate())
            earlyCall|=diagnostic.code=="prototype_without_body";
    check(save("prototype-without-body.cmd",unimplemented) && earlyCall,
          "the validator identifies a call between prototype and body");
    const auto earlyOut=run("prototype-without-body.cmd");
    check(earlyOut.contains("ERROR 2622"),
          "the real engine refuses that call with error 2622");

    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; log.flush();
    return passed?0:1;
}

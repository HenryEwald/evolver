// 21x variable-family gate: typed import, Editor typing and real-engine replay
// (D-238 Task 34, ide-port-variables; the Program dock is removed).
#include "authoring/programdocument.h"
#include "authoring/programsource.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

using namespace Authoring;

int verifyIdePortVariables(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    QFile prior(root.filePath("planning/gui/validation/21w-elementops/checks.txt"));
    check(prior.open(QIODevice::ReadOnly) && prior.readAll().contains("RESULT PASS"),
          "21w real-engine gate records RESULT PASS");
    QElapsedTimer timer; timer.start();
    while(!(active.ready && active.haveState) && timer.elapsed()<60000) QTest::qWait(20);
    check(active.ready && active.haveState,"active real engine reaches a ready boundary");

    const QByteArray handwritten=
        "permv ::= 7\n"
        "define scalar real\n"
        "scalar := 9\n"
        "define message string\n"
        "message := \"hello\"\n"
        "procedure showvalues() { local first, second, note; first := scalar; second := first + permv; "
        "note := \"local\"; printf \"21x values %g %g %s %s\\n\", first, second, message, note }\n"
        "showvalues()\n"
        "load \"fe/cube.fe\"\n"
        "printf \"21x survived %g\\n\", permv\n";
    check(save("handwritten.cmd",handwritten),"handwritten fixture saved");
    const auto imported=importProgramText(handwritten);
    int vars=0,arrays=0,locals=0,perms=0,scalars=0;
    for(const auto &region: imported.opaque) {
        vars+=region.coverageId=="program.variables";
        arrays+=region.coverageId=="program.arrays";
    }
    std::function<void(const QVector<Statement> &)> walk=[&](const QVector<Statement> &list) {
        for(const auto &s: list) {
            locals+=s.kind==Statement::Kind::Local && s.parameters.size()==2;
            perms+=s.kind==Statement::Kind::Assignment && s.assignOperator=="::=";
            scalars+=s.kind==Statement::Kind::DefineArray && s.values.isEmpty();
            walk(s.body); walk(s.elseBody); walk(s.init); walk(s.step);
        }
    };
    if(imported.valid) walk(imported.program.statements);
    check(imported.valid && vars==0 && arrays==0 && locals==1 && perms==1 && scalars==2,
          "V11a variable fixture imports as typed permanent assignment, scalar definitions and a local name list");
    if(imported.valid) {
        const auto diagnostics=imported.program.validate();
        for(const auto &d: diagnostics)
            log<<"program diagnostic "<<d.code<<" "<<d.message<<'\n';
        check(!ProgramDocument::hasErrors(diagnostics),
              "variable fixture validates, including a string local and permanent value");
    }
    const auto generated=imported.program.emitCommandFile().source;
    check(save("generated.cmd",generated),"canonical source generated");
    const auto roundtrip=importProgramText(generated);
    check(roundtrip.valid && roundtrip.opaque.size()==imported.opaque.size() &&
          roundtrip.program.emitCommandFile().source==generated,
          "generated source imports back as the same typed program");

    // D-238 Task 34: the Program dock is removed. The blocks its fields built
    // are typed in the Editor; the Manual links are manual-index topics.
    shell.autosaveEnabled=false;
    shell.confirmDiscard=[](const QString &) { return true; };
    auto *ws=IdePort::enter(shell);
    check(ws && ws->manualIndex().find("local") && ws->manualIndex().find("define") &&
          !ws->manualIndex().search(u"permanent").isEmpty(),
          "the Editor's manual index has the permanent assignment, define and local topics");
    if(ws) {
        const QString visualText="permv ::= 7\ndefine scalar real\nprocedure localtest() { local first, second }\n";
        const QString path=QDir(directory).absoluteFilePath("visual.cmd");
        save("visual.cmd",QByteArray());
        QString why;
        const int doc=IdePort::open(shell,path,&why);
        Ide::FeEditor *ed=doc>=0?ws->editorAt(doc):nullptr;
        const bool typed=ed && ed->applyTextEdits({Ide::TextEdit{0,0,visualText}}) && ws->save(doc,&why);
        const auto visual=importProgramText(IdePort::bytes(shell,doc));
        const Statement *perm=nullptr,*scalar=nullptr,*procedure=nullptr;
        for(const auto &s: visual.program.statements) {
            if(s.kind==Statement::Kind::Assignment && s.assignOperator=="::=") perm=&s;
            if(s.kind==Statement::Kind::DefineArray && s.values.isEmpty()) scalar=&s;
            if(s.kind==Statement::Kind::Procedure) procedure=&s;
        }
        const Statement *bound=procedure && procedure->body.size()==1?&procedure->body.first():nullptr;
        check(typed && visual.valid && visual.opaque.isEmpty() && perm && scalar && bound &&
              bound->kind==Statement::Kind::Local && bound->parameters.size()==1 &&
              !ProgramDocument::hasErrors(visual.program.validate()),
              "a permanent assignment, a scalar definition and a procedure with two locals typed in the Editor import "
              "as typed blocks "+why);
        if(ed) ed->setModified(false);
    }
    const auto invalid=importProgramText("alpha := 1\nalpha ::= 2\n");
    check(!ProgramDocument::variableNameProblem("g21").isEmpty() && invalid.valid &&
          ProgramDocument::hasErrors(invalid.program.validate()),
          "the author refuses a g-count name and conversion of a transient variable to permanent");

    const auto cli=QFileInfo(engineExecutable).dir().filePath("evolver.exe");
    auto run=[&](const QString &name) {
        QProcess process;
        process.setWorkingDirectory(root.absolutePath());
        process.start(cli,{"-x","-p1","-f",QDir(directory).filePath(name),root.filePath("fe/cube.fe")});
        if(!process.waitForStarted(10000)) return QByteArray();
        process.closeWriteChannel();
        if(!process.waitForFinished(60000)) return QByteArray();
        const auto output=process.readAllStandardOutput()+process.readAllStandardError();
        save(name+"-stdout.txt",output);
        return output;
    };
    const auto handOut=run("handwritten.cmd"),generatedOut=run("generated.cmd");
    auto reports=[](const QByteArray &bytes) {
        QStringList lines;
        for(const auto &line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n'))
            if(line.startsWith("21x ")) lines<<line.trimmed();
        return lines;
    };
    const auto handReports=reports(handOut),generatedReports=reports(generatedOut);
    log<<"handwritten "<<handReports.join(" | ")<<'\n';
    log<<"generated "<<generatedReports.join(" | ")<<'\n'; log.flush();
    check(handReports==QStringList({"21x values 9 16 hello local","21x survived 7"}) &&
          generatedReports==handReports && !generatedOut.contains("ERROR"),
          "real CLI prints identical values from generated and handwritten source; permanent value survives load");
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; log.flush();
    return passed?0:1;
}

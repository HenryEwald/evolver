// 21x-arrays gate: read-section attribute declarations and array operations.
// D-238 Task 34 (ide-port-arrays): the Program and Declarations dock
// gestures became the same source run and edited in the Editor.
#include "authoring/programdocument.h"
#include "authoring/programsource.h"
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

using namespace Authoring;

int verifyIdePortArrays(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    const QByteArray handwritten=
        "define vertex attribute probevalue real[2]\n"
        "define edge attribute probeedge integer\n"
        "define arrone real[2]\n"
        "arrone[1] := 2\n"
        "arrone[2] := 3\n"
        "define arrtwo real[2]\n"
        "arrtwo := 2*arrone\n"
        "printf \"array %g %g\\n\",arrtwo[1],arrtwo[2]\n"
        "define arrsum real[2]\n"
        "arrsum := arrone + arrtwo\n"
        "printf \"array sum %g %g\\n\",arrsum[1],arrsum[2]\n";
    check(save("handwritten.cmd",handwritten),"handwritten array fixture saved");
    const auto imported=importProgramText(handwritten);
    int definitions=0;
    for(const auto &s: imported.program.statements) definitions+=s.kind==Statement::Kind::DefineAttribute;
    check(imported.valid && imported.opaque.isEmpty() && definitions==2,
          "element extra attributes and arithmetic import as typed blocks");
    if(imported.valid) {
        const auto diagnostics=imported.program.validate();
        for(const auto &d: diagnostics) log<<"diagnostic "<<d.code<<" "<<d.message<<'\n';
        check(!ProgramDocument::hasErrors(diagnostics),"array fixture validates");
    }
    const auto generated=imported.program.emitCommandFile().source;
    check(save("generated.cmd",generated),"canonical array source generated");
    ProgramImportOptions options; options.hint=&imported.program;
    const auto reread=importProgramText(generated,options);
    QString difference;
    check(reread.valid && reread.opaque.isEmpty() &&
          sameProgram(reread.program,imported.program,&difference),
          "generated array source reads back with the same bound blocks and AuthorIds");
    if(!difference.isEmpty()) log<<"roundtrip "<<difference<<'\n';

    const auto cli=QFileInfo(engineExecutable).dir().filePath("evolver.exe");
    auto run=[&](const QString &name,const QString &model=QString()) {
        QProcess process;
        process.setWorkingDirectory(root.absolutePath());
        process.start(cli,{"-x","-p1","-f",QDir(directory).filePath(name),
                           model.isEmpty()?root.filePath("fe/cube.fe"):model});
        if(!process.waitForStarted(10000)) return QByteArray();
        process.write("q\nq\n"); process.closeWriteChannel();
        if(!process.waitForFinished(30000)) { process.kill(); process.waitForFinished(); }
        const auto output=process.readAllStandardOutput()+process.readAllStandardError();
        save(name+"-stdout.txt",output);
        return output;
    };
    const auto hand=run("handwritten.cmd"),made=run("generated.cmd");
    check(hand.contains("array 4 6") && made.contains("array 4 6") &&
          hand.contains("array sum 6 9") && made.contains("array sum 6 9") &&
          !hand.contains("ERROR") && !made.contains("ERROR") && !made.contains("syntax error"),
          "real CLI runs generated and handwritten declarations, scaling and addition with identical contents");
    // D-238 Task 34: the handwritten declarations run from the Editor (Run
    // script) print the same array contents in the session.
    {
        QString printed,why;
        const bool ran=IdePort::runScript(shell,QDir(directory).filePath("handwritten.cmd"),60000,&printed,&why);
        check(ran && printed.contains("array 4 6") && printed.contains("array sum 6 9") && !printed.contains("ERROR"),
              "the handwritten declarations run from the Editor give the CLI's array contents "+why);
    }

    const auto constraint=importProgramText("define constraint circle_con formula: x^2 + y^2 = 1\n");
    check(constraint.valid && constraint.opaque.isEmpty() &&
          constraint.program.statements.size()==1 &&
          constraint.program.statements.first().kind==Statement::Kind::DefineConstraint,
          "read-section constraint declaration has a typed constraint block");
    const QByteArray values=
        "define slicearray real[2][2]\n"
        "slicearray[1][1] := 1\nslicearray[1][2] := 2\n"
        "slicearray[2][1] := 3\nslicearray[2][2] := 4\n"
        "print slicearray[1]\n"
        "define words string[2]\nwords[1] := \"hi\"\nprint words[1]\n"
        "define leftarray real[2][2]\nleftarray := slicearray\n"
        "define rightarray real[2][2]\n"
        "rightarray[1][1] := 5\nrightarray[1][2] := 6\n"
        "rightarray[2][1] := 7\nrightarray[2][2] := 8\n"
        "rightarray := leftarray * rightarray\nprint rightarray\n";
    const auto typed=importProgramText(values);
    const auto diagnostics=typed.program.validate();
    for(const auto &d: diagnostics) log<<"values "<<d.code<<" "<<d.message<<'\n';
    check(typed.valid && typed.opaque.isEmpty() && !ProgramDocument::hasErrors(diagnostics),
          "slice, string assignment and aliased product validate as typed blocks");
    const auto canonical=typed.program.emitCommandFile().source;
    options.hint=&typed.program;
    const auto roundtrip=importProgramText(canonical,options);
    check(roundtrip.valid && roundtrip.opaque.isEmpty() && sameProgram(roundtrip.program,typed.program,&difference),
          "array values round trip with bindings and AuthorIds");
    auto correct=[](QString output) {
        output.replace("\r\n","\n");
        return !output.contains("ERROR") && !output.contains("syntax error") &&
               output.contains("\n{ 1, 2}\n") && output.contains("\nhi\n") &&
               output.contains("\n{{19,22},\n {43,50}}\n");
    };
    for(const auto &name: {QString("values.cmd"),QString("canonical.cmd")}) {
        check(save(name,name=="values.cmd"?values:canonical) && correct(QString::fromUtf8(run(name))),
              "CLI prints exact row, string and aliased product for "+name);
    }
    {
        QString printed,reason;
        const bool ran=IdePort::runScript(shell,QDir(directory).filePath("canonical.cmd"),60000,&printed,&reason);
        save("values-editor.txt",printed.toUtf8());
        check(ran && correct(printed),"Editor prints the same row, string and aliased product "+reason);
    }
    save("other-type.cmd","define typedvalues edge[2]\n");
    check(run("other-type.cmd").contains("syntax error"),
          "real CLI refuses an edge datatype array at declaration");
    save("bounds.cmd","define slicearray real[2][2]\nprint slicearray[3]\n");
    check(run("bounds.cmd").contains("ERROR 3023"),"CLI checks slice bounds");
    save("product.cmd","define leftarray real[2][3]\ndefine rightarray real[2][2]\n"
                       "rightarray := leftarray * rightarray\n");
    check(run("product.cmd").contains("ERROR 1916"),"CLI rejects mismatched inner dimensions");
    QFile cube(root.filePath("fe/cube.fe"));
    QByteArray header;
    if(cube.open(QIODevice::ReadOnly)) header="define headerprobe real[2] = {4,5}\n"+cube.readAll();
    check(!header.isEmpty() && save("header.fe",header),"header initializer fixture saved");
    save("header.cmd","printf \"header %g %g\\n\",headerprobe[1],headerprobe[2]\n");
    check(run("header.cmd",QDir(directory).filePath("header.fe")).contains("header 4 5"),
          "real CLI reads and evaluates a datafile-header initializer");

    // 21x-array-headers: the dock builds both datatypes and a partial nested
    // initializer; the importer and editor preserve exact bytes and IDs.
    const QByteArray arrayPrefix=
        "define headerreal real[2][2] = {{4,5},{6}}\n"
        "define headerints integer[2] = {7}\n";
    QFile cubeAgain(root.filePath("fe/cube.fe"));
    QByteArray cubeBytes;
    if(cubeAgain.open(QIODevice::ReadOnly)) cubeBytes=cubeAgain.readAll();
    const auto handwrittenHeader=arrayPrefix+cubeBytes;
    check(!cubeBytes.isEmpty() && save("handwritten-header.fe",handwrittenHeader),
          "handwritten real, integer and partial nested header arrays saved");
    const auto importedHeader=SourceDocument::importRoot(handwrittenHeader);
    check(importedHeader.currentTextValid() && importedHeader.document().headerArrays.size()==2 &&
          importedHeader.opaqueRegions().isEmpty() && importedHeader.sourceBytes()==handwrittenHeader,
          "header arrays import as typed declarations with no source-only region or byte changes");

    // D-238 Task 34: the header arrays are written in the Editor, applied in
    // the session and read back by the same printf the CLI runs.
    save("header-values.cmd","printf \"hdr %g %g %g %g %g %g\\n\",headerreal[1][1],headerreal[1][2],"
                            "headerreal[2][1],headerreal[2][2],headerints[1],headerints[2]\n");
    const auto handValues=run("header-values.cmd",QDir(directory).filePath("handwritten-header.fe"));
    check(handValues.contains("hdr 4 5 6 0 7 0") && !handValues.contains("ERROR"),
          "the real CLI gives the initialized entries and omitted zeros with no errors");
    QString why;
    const QString headerPath=QDir(directory).filePath("handwritten-header.fe");
    const int doc=IdePort::open(shell,headerPath,&why);
    auto *ws=shell.editorWorkspace;
    Ide::FeEditor *ed=ws?ws->editorAt(doc):nullptr;
    auto bytes=[&] { return ws->stateAt(doc)->toBytes(ed->text()); };
    check(ed && bytes()==handwrittenHeader,"the Editor opens the header arrays with their exact bytes "+why);
    if(ed) {
        QString printed;
        const bool ran=IdePort::apply(shell,headerPath,60000,&why) &&
                       IdePort::runScript(shell,QDir(directory).filePath("header-values.cmd"),60000,&printed,&why);
        check(ran && printed.contains("hdr 4 5 6 0 7 0") && !printed.contains("ERROR"),
              "Apply in the session gives the CLI's initialized entries and omitted zeros "+why);
        ws->setCurrent(doc);
        const auto before=bytes();
        const qsizetype at=ed->text().indexOf("{{4,5},{6}}");
        const bool edited=at>=0 && ed->applyTextEdits({Ide::TextEdit{at,at+11,"{{4,9},{6}}"}});
        QByteArray expected=before; expected.replace("{{4,5},{6}}","{{4,9},{6}}");
        check(edited && bytes()==expected,"editing one value in the Editor changes only that value's bytes");
        ed->undo();
        const bool undone=bytes()==before;
        ed->redo();
        check(undone && bytes()==expected,"Undo and Redo of the edit restore and repeat it exactly");
        ed->undo(); ed->setModified(false);
    }
    QFile arrayManual(root.filePath("doc/syntax.htm"));
    check(arrayManual.open(QIODevice::ReadOnly) && arrayManual.readAll().contains("name=\"arrays\""),
          "the manual the Editor's index reads has syntax.htm#arrays");
    IdePort::leave(shell);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; log.flush();
    return passed?0:1;
}

// 21x-arrays gate: read-section attribute declarations and array operations.
#include "authoring/programdocument.h"
#include "authoring/programsource.h"
#include "authoring/editordocument.h"
#include "authoring/sourceimport.h"
#include "declarations.h"
#include "engine.h"
#include "programs.h"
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

int verifyArrays(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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

    shell.setAuthorMode(true);
    auto *panel=shell.programPanel;
    check(panel && panel->declarationElement && panel->dimensions && panel->variableManual,
          "Program dock offers an element declaration form");
    if(panel) {
        QTest::mouseClick(panel->newProgram,Qt::LeftButton);
        panel->blockKind->setCurrentIndex(panel->blockKind->findData("define_attribute"));
        panel->declarationElement->setCurrentIndex(panel->declarationElement->findData("vertex"));
        panel->variableName->setCurrentText("probevalue");
        panel->dataType->setCurrentIndex(panel->dataType->findData("real"));
        panel->dimensions->setPlainText("2");
        QString why;
        const auto form=panel->formStatement(&why);
        const QUrl url(panel->variableManualUrl());
        QFile manual(url.toLocalFile());
        check(form && form->kind==Statement::Kind::DefineAttribute && form->values==QVector<QString>{"2"} &&
              manual.open(QIODevice::ReadOnly) &&
              manual.readAll().contains(("name=\""+url.fragment()+"\"").toUtf8()),
              "dock fields produce an indexed extra attribute and its Manual link works");
        QTest::mouseClick(panel->addBlock,Qt::LeftButton);
        const auto id=panel->selectedBlock();
        QTest::mouseClick(panel->undo,Qt::LeftButton);
        QTest::mouseClick(panel->redo,Qt::LeftButton);
        check(!id.isEmpty() && panel->editor.program().find(id) &&
              panel->editor.program().find(id)->kind==Statement::Kind::DefineAttribute,
              "Undo and Redo preserve the declaration AuthorId");
    }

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

    const auto constraint=importProgramText("define constraint circle_con formula: x^2 + y^2 = 1\n");
    check(constraint.valid && constraint.opaque.isEmpty() &&
          constraint.program.statements.size()==1 &&
          constraint.program.statements.first().kind==Statement::Kind::DefineConstraint,
          "read-section constraint declaration has a typed constraint block");
    save("print-slice.cmd","define slicearray real[2][2]\nprint slicearray[1]\n");
    const auto slice=run("print-slice.cmd");
    check(slice.contains("ERROR 3268"),"real CLI refuses a partial 2-D print index with ERROR 3268");
    save("string-array.cmd","define words string[2]\nwords[1] := \"hi\"\n");
    const auto words=run("string-array.cmd");
    check(words.contains("syntax error"),"real CLI refuses assignment to a string array");
    const auto stringDeclaration=importProgramText("define words string[2]\n");
    check(stringDeclaration.valid && stringDeclaration.opaque.isEmpty() &&
          stringDeclaration.program.statements.size()==1 &&
          stringDeclaration.program.statements.first().kind==Statement::Kind::DefineArray,
          "string array declaration is typed even though element assignment is refused");
    save("other-type.cmd","define typedvalues edge[2]\n");
    check(run("other-type.cmd").contains("syntax error"),
          "real CLI refuses an edge datatype array at declaration");
    const auto product=importProgramText("define leftarray real[2][2]\n"
                                         "define rightarray real[2][2]\n"
                                         "rightarray := leftarray * rightarray\n");
    check(product.valid && ProgramDocument::hasErrors(product.program.validate()),
          "author refuses array * array syntax and directs the user to matrix_multiply");
    save("product.cmd","define leftarray real[2][2]\n"
                       "define rightarray real[2][2]\n"
                       "rightarray := leftarray * rightarray\n");
    check(run("product.cmd").contains("syntax error"),
          "real CLI refuses direct array * array syntax");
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

    auto *declarations=shell.declarationPanel;
    auto &author=*shell.authorDocument;
    QString headerWhy;
    const bool opened=author.openSource(cubeBytes,QDir(directory).filePath("dock-base.fe"),&headerWhy);
    shell.renderAuthor();
    check(opened && declarations && declarations->headerArrayTable && declarations->headerValues &&
          declarations->headerArrayManual,"Declarations dock exposes a header array and value grid");
    auto make=[&](const QString &name,const QString &type,const QString &sizes,const QStringList &values) {
        declarations->headerName->setText(name); declarations->headerType->setCurrentText(type);
        declarations->headerSizes->setText(sizes);
        QTest::mouseClick(declarations->headerShape,Qt::LeftButton);
        for(int i=0;i<values.size() && i<declarations->headerValues->rowCount();++i)
            declarations->headerValues->item(i,1)->setText(values[i]);
        QTest::mouseClick(declarations->addHeaderArray,Qt::LeftButton);
    };
    if(opened && declarations) {
        make("headerreal","real","2 2",{"4","5","6",""});
        log<<"real dock: "<<declarations->status->text()<<" rows="<<declarations->headerValues->rowCount()<<'\n';
        make("headerints","integer","2",{"7",""});
        log<<"integer dock: "<<declarations->status->text()<<" arrays="<<author.model().headerArrays.size()<<'\n';
    }
    const auto dockHeader=author.source();
    check(author.model().headerArrays.size()==2 &&
          author.model().headerArrays[0].initializer=="{{4, 5}, {6}}" &&
          author.model().headerArrays[1].initializer=="{7}" &&
          save("dock-header.fe",dockHeader),
          "dock gestures generate real, integer and partial nested header initializers");
    const auto dockImport=SourceDocument::importRoot(dockHeader,{},&author.model());
    check(dockImport.currentTextValid() && dockImport.opaqueRegions().isEmpty() &&
          dockImport.document().toJson()==author.model().toJson(),
          "dock-generated header arrays reimport without source-only text and retain AuthorIds");
    const auto url=QUrl(declarations?declarations->headerArrayManual->property("manualUrl").toString():QString());
    QFile arrayManual(url.toLocalFile());
    check(arrayManual.open(QIODevice::ReadOnly) && arrayManual.readAll().contains("name=\"arrays\""),
          "header array Manual link reaches syntax.htm#arrays");
    save("header-values.cmd","printf \"hdr %g %g %g %g %g %g\\n\",headerreal[1][1],headerreal[1][2],"
                            "headerreal[2][1],headerreal[2][2],headerints[1],headerints[2]\n");
    const auto handValues=run("header-values.cmd",QDir(directory).filePath("handwritten-header.fe"));
    const auto dockValues=run("header-values.cmd",QDir(directory).filePath("dock-header.fe"));
    check(handValues.contains("hdr 4 5 6 0 7 0") && dockValues.contains("hdr 4 5 6 0 7 0") &&
          !handValues.contains("ERROR") && !dockValues.contains("ERROR"),
          "separate real engines give identical initialized entries, omitted zeros and no errors");
    const auto firstId=author.model().headerArrays.value(0).authorId;
    if(!firstId.isEmpty()) {
        const auto before=author.source();
        auto changed=author.model().headerArrays[0]; changed.initializer="{{4, 9}, {6}}";
        const bool edited=author.updateHeaderArray(firstId,changed,&headerWhy);
        QByteArray expected=before; expected.replace("{{4, 5}, {6}}","{{4, 9}, {6}}");
        check(edited && author.source()==expected && author.model().headerArrays[0].authorId==firstId,
              "editing one value preserves all unrelated header and model bytes and the AuthorId");
        const bool undo=author.undo(),redo=author.redo();
        check(undo && redo && author.model().headerArrays[0].authorId==firstId &&
              author.model().headerArrays[0].initializer=="{{4, 9}, {6}}",
              "Undo and Redo preserve the header array AuthorId");
    }
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n'; log.flush();
    return passed?0:1;
}

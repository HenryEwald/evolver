// 21c gate: datafile lexical round trip and patch ownership.
//
// Through the real Author, Declarations and Expression docks and real engines:
//   1. the model importer reads the datafile lexer's measured rules as the
//      engine does: a backslash ending a line splices it (not in a // comment;
//      one inside a line is error 3659), a line without a leading integer
//      continues the element above, an incomplete header expression continues
//      on the next line, commas are whitespace (semicolons are not, measured),
//      and case is not significant; each reading is compared with the plain
//      CLI on the same file;
//   2. the 25 sample datafiles are imported again (V14 found 7 not valid);
//   3. fe/cube.fe, fe/mound.fe, fe/cat.fe and fe/quad.fe are opened and each
//      declaration and element kind the file has gets one visual edit
//      (insert, remove, qualifier, incidence, subexpression); after every
//      edit the kept text equals the previous text with exactly that
//      change, comments stay with their owners, and Author Undo restores
//      the opened bytes;
//   4. each patched file and its original load in the plain CLI (-p1): the
//      changed value is printed as expected and the energy at load is the
//      same string;
//   5. comment ownership and section creation fixtures: deleting a vertex
//      takes its comment lines with it; a body made in a file without a
//      bodies section creates the section and matches fe/cube.fe's energy;
//   6. the Author dock's Syntax manual button opens doc/syntax.htm.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/sourceimport.h"
#include "declarations.h"
#include "engine.h"
#include "expressions.h"
#include "shell.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QUrl>
#include <QtTest/QTest>

using namespace Authoring;

namespace {

QStringList allIds(const ModelDocument &document)
{
    QStringList ids{document.authorId};
    for(const auto &item:document.parameters) ids<<item.authorId;
    for(const auto &item:document.constraints) ids<<item.authorId;
    for(const auto &item:document.boundaries) ids<<item.authorId;
    for(const auto &item:document.vertices) ids<<item.authorId;
    for(const auto &item:document.edges) ids<<item.authorId;
    for(const auto &item:document.facets) ids<<item.authorId;
    for(const auto &item:document.bodies) ids<<item.authorId;
    return ids;
}

// The `21c ` lines a CLI session printed, prompts removed.
QStringList markedLines(const QByteArray &bytes)
{
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        if(line.startsWith("21c ")) lines<<line;
    }
    return lines;
}

}

int verifyLexical(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
    Q_UNUSED(engineExecutable);
    QDir().mkpath(directory);
    QFile checks(QDir(directory).filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks);
    bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed&=ok;
    };
    auto wait=[&](auto condition,int timeout=60000) {
        QElapsedTimer elapsed; elapsed.start();
        while(!condition() && elapsed.elapsed()<timeout) QTest::qWait(20);
        return condition();
    };
    auto click=[&](QPushButton *button) { QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(10); };
    const QDir root(active.workingDirectory().isEmpty()?QDir::currentPath():active.workingDirectory());
    auto readPath=[&](const QString &path) {
        QFile file(QDir::isAbsolutePath(path)?path:root.filePath(path));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    auto writePath=[&](const QString &path,const QByteArray &bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    // The plain CLI on `file` (in out/ or in/): the marked lines it prints.
    auto cli=[&](const QString &file,const QStringList &commands,QByteArray *all=nullptr) {
        QProcess process;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                                         QDir::toNativeSeparators(root.filePath("doc")));
        process.setProcessEnvironment(environment);
        process.setWorkingDirectory(QFileInfo(file).absolutePath());
        process.setProgram(root.filePath("bin/evolver.exe"));
        process.setArguments({"-p1",QFileInfo(file).fileName()});
        process.start();
        process.write((commands.join('\n')+"\nq\nq\n").toUtf8());
        process.closeWriteChannel();
        process.waitForFinished(180000);
        const auto out=process.readAllStandardOutput()+process.readAllStandardError();
        if(all) *all=out;
        writePath(evidence("cli/"+QFileInfo(file).completeBaseName()+".txt"),out);
        return markedLines(out);
    };

    check(readPath("planning/gui/validation/21b-binding/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21b gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    shell.autosaveEnabled=false;
    shell.checkpointRoot=evidence("checkpoints");
    QStringList asked;
    shell.confirmDiscard=[&](const QString &what) { asked<<what; return true; };
    for(const auto &sub: {"in","out","cli"}) { QDir(evidence(sub)).removeRecursively(); QDir().mkpath(evidence(sub)); }
    shell.findChild<QComboBox *>("workspaceMode")->setCurrentIndex(1);
    auto *author=shell.authorDocument;
    auto *status=shell.findChild<QLabel *>("authorStatus");
    auto *declStatus=shell.declarationPanel?shell.declarationPanel->findChild<QLabel *>("declStatus"):nullptr;
    auto *vertexTable=shell.findChild<QTableWidget *>("authorVertexTable");
    auto *edgeTable=shell.findChild<QTableWidget *>("authorEdgeTable");
    auto *facetTable=shell.findChild<QTableWidget *>("authorFacetTable");
    auto *bodyTable=shell.findChild<QTableWidget *>("authorBodyTable");
    auto *coordinates=shell.findChild<QLineEdit *>("authorCoordinates");
    auto *placeVertex=shell.findChild<QPushButton *>("authorPlaceVertex");
    auto *remove=shell.findChild<QPushButton *>("authorDelete");
    auto *reverseFacet=shell.findChild<QPushButton *>("authorReverseFacet");
    auto *makeBody=shell.findChild<QPushButton *>("authorMakeBody");
    auto *volume=shell.findChild<QLineEdit *>("authorBodyVolume");
    auto *parameterName=shell.findChild<QLineEdit *>("declParameterName");
    auto *parameterValue=shell.findChild<QLineEdit *>("declParameterValue");
    auto *setParameter=shell.findChild<QPushButton *>("declSetParameter");
    auto *constraintTable=shell.findChild<QTableWidget *>("declConstraintTable");
    auto *constraintLabel=shell.findChild<QLineEdit *>("declConstraintLabel");
    auto *constraintFormula=shell.findChild<QLineEdit *>("declConstraintFormula");
    auto *nonnegative=shell.findChild<QCheckBox *>("declNonnegative");
    auto *addConstraint=shell.findChild<QPushButton *>("declAddConstraint");
    auto *updateConstraint=shell.findChild<QPushButton *>("declUpdateConstraint");
    auto *boundaryTable=shell.findChild<QTableWidget *>("declBoundaryTable");
    auto *builderComponent=shell.findChild<QSpinBox *>("declBuilderComponent");
    auto *componentTo=shell.findChild<QPushButton *>("declComponentToBuilder");
    auto *componentFrom=shell.findChild<QPushButton *>("declComponentFromBuilder");
    auto *updateBoundary=shell.findChild<QPushButton *>("declUpdateBoundary");
    auto *fix=shell.findChild<QPushButton *>("declFix");
    auto *unfix=shell.findChild<QPushButton *>("declUnfix");
    auto *syntaxManual=shell.findChild<QPushButton *>("authorSyntaxManual");
    auto *integralOrder2D=shell.findChild<QLineEdit *>("settingsIntegralOrder2D");
    auto *applySettings=shell.findChild<QPushButton *>("settingsApply");
    auto *pane=shell.findChild<QPlainTextEdit *>("authorSource");
    check(author && status && vertexTable && edgeTable && facetTable && bodyTable && coordinates && placeVertex &&
          remove && reverseFacet && makeBody && volume && parameterName && parameterValue && setParameter &&
          constraintTable && constraintLabel && constraintFormula && nonnegative && addConstraint &&
          updateConstraint && boundaryTable && builderComponent && componentTo && componentFrom &&
          updateBoundary && fix && unfix && syntaxManual && pane && shell.expressionPanel && integralOrder2D &&
          applySettings,
          "the Author, Declarations and Expression docks have every control this gate uses, including "
          "Component to builder and the Syntax manual button");
    Q_UNUSED(declStatus);

    // ---- 6. help ------------------------------------------------------------------------
    const auto syntaxUrl=syntaxManual?syntaxManual->property("manualUrl").toString():QString();
    const auto syntaxFile=QUrl(syntaxUrl).toLocalFile();
    check(syntaxManual && syntaxManual->isEnabled() && syntaxFile.endsWith("/syntax.htm") &&
          QFileInfo(syntaxFile).isFile() && readPath(syntaxFile).contains("name=\"comments\"") &&
          readPath(syntaxFile).contains("name=\"line splicing\""),
          "help: the Author dock's Syntax manual button opens the local doc/syntax.htm ("+syntaxUrl+
          "), which has the comments and line splicing sections of lex.comments and lex.lines");

    // ---- 1. the lexer's measured rules --------------------------------------------------
    const auto cube=readPath("fe/cube.fe");
    const QByteArray nl=cube.contains("\r\n")?"\r\n":"\n";
    auto lines=[&](QByteArray text) { return text.replace("\n",nl); };
    auto replaced=[&](QByteArray text,const QByteArray &from,const QByteArray &to) {
        const auto a=lines(from),b=lines(to);
        return text.count(a)==1?text.replace(a,b):QByteArray();
    };
    {
        QByteArray lexical=cube;
        lexical=replaced(lexical,"vertices\n","PARAMETER Hh = 1 +\n  1\nVERTICES\n");
        lexical=replaced(lexical,"1  0.0 0.0 0.0 \n","1  0.0, 0.0, \\\n  hH/4 FIXED\n");
        lexical=replaced(lexical,"2  1.0 0.0 0.0\n","2  1.0,0.0,0.0\n  // the next line continues vertex 2\n   fixed\n");
        lexical=replaced(lexical,"3  1.0 1.0 0.0\n","3  1.0 1.0 \\  \n  0.25\n");
        lexical=replaced(lexical,"4  0.0 1.0 0.0\n","4  0.0 1.0 0.0  // no splice in a comment \\\n");
        lexical=replaced(lexical,"9   1 5   \n","9   1 5\n  /* a comment line */\n   Fixed\n");
        const auto file=evidence("in/lexical.fe");
        writePath(file,lexical);
        const auto imported=SourceDocument::importRoot(lexical,file);
        const auto &model=imported.document();
        const bool valid=imported.currentTextValid() && model.vertices.size()==8 && model.edges.size()==12;
        const auto hh=model.parameters.value(0);
        const auto v1=model.vertices.value(0),v2=model.vertices.value(1),v3=model.vertices.value(2),
                   v4=model.vertices.value(3);
        const auto e9=model.edges.value(8);
        log<<"lexical: valid "<<imported.currentTextValid()<<", Hh = '"<<hh.value<<"', vertex 1 "<<v1.coordinates.join(" | ")
           <<" fixed "<<v1.properties.fixed<<", vertex 2 "<<v2.coordinates.join(" | ")<<" fixed "<<v2.properties.fixed
           <<", vertex 3 "<<v3.coordinates.join(" | ")<<", vertex 4 "<<v4.coordinates.join(" | ")
           <<", edge 9 fixed "<<e9.properties.fixed<<'\n';
        for(const auto &d:imported.diagnostics()) log<<"lexical diagnostic: "<<d.code<<' '<<d.message<<'\n';
        QStringList commands{"printf \"21c Hh %g\\n\", hh"};
        for(int v=1;v<=4;++v) commands<<QString("printf \"21c v%1 %g %g %g %g\\n\", vertex[%1].x, vertex[%1].y, "
                                                "vertex[%1].z, vertex[%1].fixed").arg(v);
        commands<<"printf \"21c e9 %g %g\\n\", edge[9].fixed, vertex_count";
        const auto engine=cli(file,commands);
        log<<"lexical CLI: "<<engine.join(" | ")<<'\n';
        check(valid && hh.name=="Hh" && QString(hh.value).simplified()=="1 + 1" &&
              v1.coordinates==QVector<QString>{"0.0","0.0","hH/4"} && v1.properties.fixed &&
              v2.coordinates==QVector<QString>{"1.0","0.0","0.0"} && v2.properties.fixed &&
              v3.coordinates==QVector<QString>{"1.0","1.0","0.25"} && !v3.properties.fixed &&
              v4.coordinates==QVector<QString>{"0.0","1.0","0.0"} && e9.properties.fixed &&
              engine==QStringList{"21c Hh 2","21c v1 0 0 0.5 1","21c v2 1 0 0 1","21c v3 1 1 0.25 0",
                                  "21c v4 0 1 0 0","21c e9 1 14"},
              "lexical: backslash splices (bare and with trailing spaces; none inside a // comment), a header "
              "expression continued on the next line, commas as whitespace, `fixed` alone on a later line (after a "
              "comment line) and mixed-case keywords and names import as the engine reads them (CLI: "+
              engine.join(" | ")+")");
        const auto middle=replaced(cube,"1  0.0 0.0 0.0 \n","1  0.0 0.0 \\ 0.5\n");
        const auto middleFile=evidence("in/backslash.fe");
        writePath(middleFile,middle);
        const auto refused=SourceDocument::importRoot(middle,middleFile);
        QByteArray out;
        cli(middleFile,{"print vertex[1].z"},&out);
        check(!refused.currentTextValid() && !refused.diagnostics().isEmpty() &&
              refused.diagnostics().first().code=="illegal_backslash" && refused.diagnostics().first().line==5 &&
              out.contains("ERROR 3659"),
              "lexical: a backslash inside a line is refused at line 5, as the engine refuses it (ERROR 3659: "
              "Illegal backslash)");
        const auto semicolon=replaced(cube,"2  1.0 0.0 0.0\n","2  1.0; 0.0; 0.25\n");
        const auto semicolonFile=evidence("in/semicolon.fe");
        writePath(semicolonFile,semicolon);
        const auto guarded=SourceDocument::importRoot(semicolon,semicolonFile);
        const auto engineSemicolon=cli(semicolonFile,{"printf \"21c v2 %g %g %g\\n\", vertex[2].x, vertex[2].y, "
                                                      "vertex[2].z"});
        log<<"semicolon: importer "<<(guarded.diagnostics().isEmpty()?QString("valid"):guarded.diagnostics().first().message)
           <<"; CLI "<<engineSemicolon.join(" | ")<<'\n';
        check(!guarded.currentTextValid() && engineSemicolon==QStringList{"21c v2 1 0 0"},
              "lexical: `2  1.0; 0.0; 0.25` is not imported as three coordinates: the engine reads vertex 2 as "
              "(1, 0, 0), not the (1, 0, 0.25) the manual's `semicolons are whitespace` suggests, so the importer "
              "refuses it rather than guess");
    }

    // ---- 2. the sample corpus -------------------------------------------------------------
    {
        QFile csv(evidence("corpus-models.csv"));
        csv.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream out(&csv);
        out<<"file,bytes,text_valid,vertices,edges,facets,bodies,opaque_regions,first_diagnostic\n";
        int files=0,valid=0;
        QStringList invalid;
        const auto entries=QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name);
        for(const auto &name:entries) {
            const auto bytes=readPath("fe/"+name);
            const auto imported=SourceDocument::importRoot(bytes,root.filePath("fe/"+name));
            const auto &d=imported.document();
            ++files; if(imported.currentTextValid()) ++valid; else invalid<<name;
            out<<name<<','<<bytes.size()<<','<<imported.currentTextValid()<<','<<d.vertices.size()<<','
               <<d.edges.size()<<','<<d.facets.size()<<','<<d.bodies.size()<<','<<imported.opaqueRegions().size()<<','
               <<(imported.diagnostics().isEmpty()?QString():imported.diagnostics().first().code)<<'\n';
        }
        log<<"corpus: "<<valid<<'/'<<files<<" valid; not valid: "<<invalid.join(' ')<<'\n';
        check(files>=25 && invalid.size()<7 && !invalid.contains("mound.fe"),
              QString("corpus: %1 of %2 sample datafiles import as valid text (V14: 18 of 25); fe/mound.fe, an "
                      "open body on the plane z = 0, now imports with an open_body warning; still not valid: %3")
                  .arg(valid).arg(files).arg(invalid.join(", ")));
    }

    // ---- 3./4. visual edits on the four sample files --------------------------------------
    auto selectOnly=[&](QTableWidget *table,const QList<int> &rows) {
        for(auto *other: {vertexTable,edgeTable,facetTable,bodyTable}) other->clearSelection();
        QTest::qWait(10);
        for(const int row:rows) table->selectionModel()->select(table->model()->index(row,0),
            QItemSelectionModel::Select|QItemSelectionModel::Rows);
        QTest::qWait(20);
    };
    auto rowOf=[&](const QString &kind,const QString &label) {
        const auto &d=author->model();
        auto find=[&](const auto &list) {
            for(int i=0;i<list.size();++i) if(list[i].sourceLabel==label) return i;
            return -1;
        };
        return kind=="vertex"?find(d.vertices):kind=="edge"?find(d.edges):kind=="facet"?find(d.facets):find(d.bodies);
    };
    auto selectDeclaration=[&](QTableWidget *table,const QString &label) {
        for(int row=0;row<table->rowCount();++row)
            if(table->item(row,0) && table->item(row,0)->text().section(' ',0,0)==label) {
                table->selectRow(row); QTest::qWait(20); return true;
            }
        return false;
    };
    struct Step { QString name; std::function<bool()> act; QByteArray from,to; };
    struct Journey {
        QString name,source; QVector<Step> steps;
        QStringList commands;          // printed from the patched and the original file
        QStringList expectedPatched;   // the changed-values line expected from the patched file
        QStringList originalCommands;  // for the original, when a new name is printed
    };
    auto fixSelection=[&](QTableWidget *table,const QString &kind,const QString &label,bool on) {
        return [=,&selectOnly,&rowOf]() {
            const int row=rowOf(kind,label);
            if(row<0) return false;
            selectOnly(table,{row});
            click(on?fix:unfix);
            return true;
        };
    };
    auto energyLine=QStringLiteral("printf \"21c energy %.15g\\n\", total_energy");
    QVector<Journey> journeys;
    journeys.append({"cube","fe/cube.fe",{
        {"Place vertex (2, 2, 2) inserts vertex 9 after vertex 8",[&] {
            coordinates->setText("2, 2, 2"); click(placeVertex); return true; },
         "8  0.0 1.0 1.0\n","8  0.0 1.0 1.0\n9  2  2  2\n"},
        {"Fix on edge 1 adds one word to its line",fixSelection(edgeTable,"edge","1",true),
         "1   1 2   \n","1   1 2 fixed   \n"},
        {"Fix on facet 1 adds one word to its line",fixSelection(facetTable,"facet","1",true),
         "1   1 10 -5  -9\n","1   1 10 -5  -9 fixed\n"},
        {"body 1 volume 1.25 rewrites its value",[&] {
            selectOnly(bodyTable,{0}); volume->setText("1.25"); volume->setFocus();
            QTest::keyClick(volume,Qt::Key_Return); QTest::qWait(20); return true; },
         "  volume 1\n","  volume 1.25\n"},
        {"Delete selection of vertex 9 removes its line",[&] {
            selectOnly(vertexTable,{rowOf("vertex","9")}); click(remove); return true; },
         "9  2  2  2\n",""},
        {"Author Undo restores vertex 9",[&] { return author->undo() && (shell.renderAuthor(),true); },
         "8  0.0 1.0 1.0\n","8  0.0 1.0 1.0\n9  2  2  2\n"}},
        {energyLine,"printf \"21c changed %g %g %g %g\\n\", vertex[9].x, edge[1].fixed, facet[1].fixed, body[1].target"},
        {"21c changed 2 1 1 1.25"},{}});
    journeys.append({"mound","fe/mound.fe",{
        {"Declarations: parameter tilt = 0 is a new line after parameter angle",[&] {
            parameterName->setText("tilt"); parameterValue->setText("0"); click(setParameter); return true; },
         "PARAMETER angle = 90    // interior angle between plane and surface, degrees\n",
         "PARAMETER angle = 90    // interior angle between plane and surface, degrees\nparameter tilt = 0\n"},
        {"Declarations: constraint 1 nonnegative adds one word before its comment",[&] {
            if(!selectDeclaration(constraintTable,"1")) return false;
            nonnegative->setChecked(true); click(updateConstraint); return true; },
         "constraint 1   /* the table top */\n","constraint 1 nonnegative   /* the table top */\n"},
        {"Unfix vertex 9 removes one word; its comment stays",fixSelection(vertexTable,"vertex","9",false),
         "9   2.0  2.0 0.0  fixed   /* for table top */\n","9   2.0  2.0 0.0   /* for table top */\n"},
        {"Fix on edge 5 adds one word",fixSelection(edgeTable,"edge","5",true),
         "5   5 6\n","5   5 6 fixed\n"},
        {"Delete selection of facet 7 removes its line with its unconverted properties and comment",[&] {
            selectOnly(facetTable,{rowOf("facet","7")}); click(remove); return true; },
         "7  13 14 15  16  no_refine density 0 fixed /* table top for display */\n",""},
        {"body 1 volume 2 rewrites its value; its density stays",[&] {
            selectOnly(bodyTable,{0}); volume->setText("2"); volume->setFocus();
            QTest::keyClick(volume,Qt::Key_Return); QTest::qWait(20); return true; },
         "volume 1  density 1\n","volume 2  density 1\n"}},
        {energyLine,"printf \"21c changed %g %g %g %g %g\\n\", tilt, vertex[9].fixed, edge[5].fixed, "
                    "sum(facet where original == 7, 1), body[1].target"},
        {"21c changed 0 0 1 0 2"},
        {energyLine,"printf \"21c changed %g %g %g %g %g\\n\", 0, vertex[9].fixed, edge[5].fixed, "
                    "sum(facet where original == 7, 1), body[1].target"}});
    journeys.append({"cat","fe/cat.fe",{
        {"Declarations: parameter HEIGHT = 2 is a new line after ZMAX",[&] {
            parameterName->setText("HEIGHT"); parameterValue->setText("2"); click(setParameter); return true; },
         "PARAMETER  ZMAX = 1.0\n","PARAMETER  ZMAX = 1.0\nparameter HEIGHT = 2\n"},
        {"Expression builder: x1 of boundary 1 becomes RMAX * 1 * cos(p1); only `1 * ` is new",[&] {
            if(!selectDeclaration(boundaryTable,"1")) return false;
            builderComponent->setValue(1); click(componentTo);
            auto &builder=shell.expressionPanel->builder;
            if(builder.preservingSource()!="RMAX * cos(p1)") return false;
            builder.select({0});
            if(!builder.wrapBinary("*") || !builder.selectNextHole() || !builder.setLiteral("1")) return false;
            shell.expressionPanel->refresh();
            click(componentFrom); click(updateBoundary); return true; },
         "x1:  RMAX * cos(p1)\nx2:  RMAX * sin(p1)\nx3:  ZMAX\n",
         "x1:  RMAX * 1 * cos(p1)\nx2:  RMAX * sin(p1)\nx3:  ZMAX\n"},
        {"Unfix vertex 1 removes one word",fixSelection(vertexTable,"vertex","1",false),
         "1    0.00  boundary 1   fixed\n","1    0.00  boundary 1\n"},
        {"Fix on edge 13 adds one word",fixSelection(edgeTable,"edge","13",true),
         "13   1  7\n","13   1  7 fixed\n"},
        {"Reverse facet 1 rewrites its edge loop only",[&] {
            selectOnly(facetTable,{rowOf("facet","1")}); click(reverseFacet); return true; },
         "1   1 14 -7 -13\n","1 13 7 -14 -1\n"}},
        {energyLine,"printf \"21c changed %g %g %g %.6f\\n\", height, vertex[1].fixed, edge[13].fixed, facet[1].x"},
        {},
        {energyLine,"printf \"21c changed %g %g %g %.6f\\n\", 0, vertex[1].fixed, edge[13].fixed, facet[1].x"}});
    journeys.append({"quad","fe/quad.fe",{
        {"Model settings: integral_order_2d 8 is a new header line before the vertices",[&] {
            integralOrder2D->setText("8"); click(applySettings); return true; },
         "// simple skew quadrilateral\n\nvertices\n",
         "// simple skew quadrilateral\n\nintegral_order_2d 8\nvertices\n"},
        {"Declarations: constraint 1 (x3 = 2) is the first declaration, before the vertices",[&] {
            constraintLabel->clear(); constraintFormula->setText("x3 = 2"); nonnegative->setChecked(false);
            click(addConstraint); return true; },
         "integral_order_2d 8\nvertices\n",
         "integral_order_2d 8\nconstraint 1 formula: x3 = 2\n\nvertices\n"},
        {"Unfix vertex 1 removes one word",fixSelection(vertexTable,"vertex","1",false),
         "1   0  0  1   fixed\n","1   0  0  1\n"},
        {"Unfix edge 1 removes one word",fixSelection(edgeTable,"edge","1",false),
         "1   1  2 fixed\n","1   1  2\n"},
        {"Reverse facet 1 rewrites its edge loop only; the trailing space stays",[&] {
            selectOnly(facetTable,{0}); click(reverseFacet); return true; },
         "1   1 2 3 4 \n","1 -4 -3 -2 -1 \n"}},
        {energyLine,"printf \"21c changed %g %g %g %.6f\\n\", integral_order_2d, vertex[1].fixed, edge[1].fixed, "
                    "facet[1].z"},
        {},{}});

    for(auto &journey:journeys) {
        const QString tag=journey.name+": ";
        const auto original=readPath(journey.source);
        const auto input=evidence("in/"+journey.name+".fe");
        writePath(input,original);
        QString why;
        author->newEmpty();
        const bool opened=shell.openAuthorModel(input,&why);
        QTest::qWait(20);
        const auto idsOpened=allIds(author->model());
        check(opened && author->source()==original && author->textPreserved() &&
              (!author->sourceOnlyRegions().isEmpty() || !author->keptSource().isEmpty()),
              tag+"Open .fe keeps the exact bytes, with "+QString::number(author->sourceOnlyRegions().size())+
                  " source-only region(s) (unconverted syntax) and kept "+author->keptSource().join(", ")+" "+why);
        int step=0;
        for(const auto &item:journey.steps) {
            ++step;
            const auto before=author->source();
            const int entries=author->historySize();
            QElapsedTimer timer; timer.start();
            const bool acted=item.act();
            QTest::qWait(20);
            const auto ms=timer.elapsed();
            const auto after=author->source();
            QByteArray expected=before;
            const auto from=lines(item.from),to=lines(item.to);
            const bool unique=expected.count(from)==1;
            expected.replace(from,to);
            const bool exact=unique && after==expected;
            if(!exact) {
                writePath(evidence("out/"+journey.name+"-step"+QString::number(step)+"-got.fe"),after);
                writePath(evidence("out/"+journey.name+"-step"+QString::number(step)+"-expected.fe"),expected);
            }
            log<<tag<<"step "<<step<<" ("<<ms<<" ms) status: "<<status->text()<<'\n';
            check(acted && exact && author->textPreserved() && pane->toPlainText()==QString::fromUtf8(after).replace("\r\n","\n") &&
                  (author->historySize()==entries+1 || item.name.startsWith("Author Undo")),
                  tag+item.name+": the kept text equals the previous text with exactly that change ("+
                      QString::number(from.size())+" -> "+QString::number(to.size())+" bytes), one Author entry");
        }
        const auto patched=author->source();
        QStringList kept;
        for(const auto &id:idsOpened) if(allIds(author->model()).contains(id)) kept<<id;
        const auto savedPath=evidence("out/"+journey.name+".fe");
        check(shell.saveAuthorModel(savedPath,&why) && readPath(savedPath)==patched,
              tag+"Save model .fe writes the patched text; "+QString::number(kept.size())+" of "+
                  QString::number(idsOpened.size())+" opened AuthorIds are still in the model (the rest were deleted)");
        const auto reread=SourceDocument::importRoot(patched,savedPath,&author->model());
        check(reread.currentTextValid() && reread.document().toJson()==author->model().toJson(),
              tag+"the patched text imports as exactly the edited model");
        const auto patchedLines=cli(savedPath,journey.commands);
        const auto originalLines=cli(input,journey.originalCommands.isEmpty()?journey.commands:
                                           journey.originalCommands);
        log<<tag<<"CLI original: "<<originalLines.join(" | ")<<'\n'<<tag<<"CLI patched: "<<patchedLines.join(" | ")<<'\n';
        const bool sameEnergy=patchedLines.size()==2 && originalLines.size()==2 && patchedLines[0]==originalLines[0];
        bool changed=patchedLines.size()==2 && patchedLines[1]!=originalLines.value(1);
        if(!journey.expectedPatched.isEmpty()) changed&=patchedLines.value(1)==journey.expectedPatched[0];
        if(journey.name=="cat" || journey.name=="quad") {
            // The reversed facet's normal flips sign.
            const auto a=originalLines.value(1).section(' ',-1).toDouble(),b=patchedLines.value(1).section(' ',-1).toDouble();
            changed&=qAbs(a+b)<1e-6 && qAbs(a)>1e-6;
        }
        check(sameEnergy && changed,
              tag+"the plain CLI (-p1) loads the patched file with the expected changed values ("+
                  patchedLines.value(1)+"; original "+originalLines.value(1)+") and the same energy at load ("+
                  patchedLines.value(0)+")");
        while(author->canUndo()) author->undo();
        shell.renderAuthor();
        check(author->source()==original && allIds(author->model())==idsOpened,
              tag+"Author Undo back to Open restores the opened bytes and every AuthorId");
    }

    // ---- 21s: a kept-text order change inserts generated points ------------------------------
    {
        QString why;
        author->newEmpty();
        shell.openAuthorModel(evidence("in/quad.fe"),&why);
        const auto opened=author->source();
        auto *order=shell.findChild<QComboBox *>("settingsOrder");
        auto *settingsStatus=shell.findChild<QLabel *>("settingsStatus");
        const int quadratic=order?order->findData("quadratic"):-1;
        if(quadratic>=0) order->setCurrentIndex(quadratic);
        click(applySettings);
        log<<"quadratic in kept text: "<<(settingsStatus?settingsStatus->text():QString())<<'\n';
        const auto changed=author->source();
        const auto reread=SourceDocument::importRoot(changed,"quad-order.fe",&author->model());
        check(quadratic>=0 && changed!=opened && author->model().settings.order=="quadratic" &&
              changed.contains("read") && reread.currentTextValid() &&
              settingsStatus && settingsStatus->text().startsWith("Model settings applied"),
              "settings: switching fe/quad.fe to quadratic inserts midpoint vertices and keeps its read section");
    }

    // ---- 5. comment ownership and section creation ------------------------------------------
    {
        const auto spare=replaced(cube,"8  0.0 1.0 1.0\n",
            "8  0.0 1.0 1.0\n// a spare vertex, in no edge\n9  2 2 2   // spare\n");
        const auto input=evidence("in/spare.fe");
        writePath(input,spare);
        QString why;
        author->newEmpty();
        shell.openAuthorModel(input,&why);
        selectOnly(vertexTable,{rowOf("vertex","9")});
        click(remove);
        check(author->model().vertices.size()==8 && author->source()==cube,
              "comments: deleting vertex 9 removes its line, its trailing comment and the comment line directly "
              "above it; the text is fe/cube.fe byte for byte");
        const auto spareEdge=replaced(cube,"edges  /* given by endpoints and attribute */\n1   1 2   \n",
            "edges  /* given by endpoints and attribute */\n// the first edge\n1   1 2   \n");
        writePath(evidence("in/section-comment.fe"),spareEdge);
        author->newEmpty();
        shell.openAuthorModel(evidence("in/section-comment.fe"),&why);
        selectOnly(edgeTable,{0});
        click(fix);
        const auto fixed=replaced(spareEdge,"1   1 2   \n","1   1 2 fixed   \n");
        check(!fixed.isEmpty() && author->source()==fixed,
              "comments: a comment line between a section header and its first element stays in place when the "
              "element's line changes");

        auto noBodies=cube;
        const auto bodies=lines("bodies  /* one body, defined by its oriented faces */\n1   1 2 3 4 5 6  volume 1\n\n");
        const bool cut=noBodies.count(bodies)==1;
        noBodies.replace(bodies,"");
        const auto noBodiesFile=evidence("in/nobodies.fe");
        writePath(noBodiesFile,noBodies);
        author->newEmpty();
        shell.openAuthorModel(noBodiesFile,&why);
        QList<int> all;
        for(int row=0;row<author->model().facets.size();++row) all<<row;
        selectOnly(facetTable,all);
        volume->setText("1");
        click(makeBody);
        const auto made=author->source();
        writePath(evidence("out/nobodies.fe"),made);
        const auto at=made.indexOf(lines("bodies\n"));
        const auto readAt=made.indexOf(lines("\nread"));
        QByteArray expected=noBodies;
        expected.insert(noBodies.indexOf(lines("read\n")),
                        lines("bodies\n1  1  2  3  4  5  6  volume 1\n\n"));
        check(cut && author->model().bodies.size()==1 && made==expected && at>0 && at<readAt,
              "sections: a body made in a file with no bodies section inserts `bodies` and its line before the "
              "read section; every other byte is kept");
        const auto madeLines=cli(evidence("out/nobodies.fe"),{energyLine,"g 10",energyLine});
        writePath(evidence("in/cube.fe"),cube);
        const auto originalLines=cli(evidence("in/cube.fe"),{energyLine,"g 10",energyLine});
        log<<"sections: CLI made "<<madeLines.join(" | ")<<"; cube.fe "<<originalLines.join(" | ")<<'\n';
        check(madeLines.size()==2 && madeLines==originalLines,
              "sections: the plain CLI prints the same energies for the made body as for fe/cube.fe, at load and "
              "after g 10: "+madeLines.join(" | "));
    }

    // Leave the Author dock with a new document.
    author->newEmpty();
    shell.renderAuthor();
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    log.flush();
    return passed?0:1;
}

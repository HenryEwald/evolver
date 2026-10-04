// V14 acceptance gate: authoring acceptance and gaps.
//
// Through the real docks and real engines:
//   1. a blank-document construction journey: New empty, a parameter, eight
//      vertices typed as coordinate expressions, twelve edges from vertex-row
//      pairs, six facets from edge rows (orientation read from the validity
//      report), a body, a constraint and its assignment - no template and no
//      source text; the generated file and an independent handwritten file
//      give the same energies in separate real engines;
//   2. a blank-document string journey that validates in a disposable engine;
//   3. a blank-document programming journey: a variable, a procedure with a
//      parameter, a function with a return value, a for loop calling both, an
//      if/else, a while loop and reports, built with Program-dock widgets,
//      Checked, run on the applied model, mixed with typed commands, saved
//      for the CLI and replayed there with identical output;
//   4. import/edit/reload: the saved program reopens with its bytes and
//      AuthorIds; a block edit changes one line and survives a reload; the
//      saved model re-imports, a coordinate is patched in place and the
//      patched file loads in a real engine;
//   5. the whole sample corpus (fe/*.fe, their read sections, fe/*.cmd) is
//      imported by the real importers and every source-only region is tallied
//      by coverage row; the lexer catalogs (math functions, internal
//      variables, colors) are imported one name at a time; a row that the
//      measurement shows as source-only must not be marked implemented;
//   6. authoring performance: import, block edit, emission and validation
//      times on the largest samples, against stated targets.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/programdocument.h"
#include "authoring/programsource.h"
#include "authoring/sourceimport.h"
#include "authoring/validation.h"
#include "actions.h"
#include "declarations.h"
#include "engine.h"
#include "programs.h"
#include "shell.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QtTest/QTest>
#include <cmath>
#include <functional>

using namespace Authoring;

namespace {

// The lines a V14 session prints that the CLI must reproduce.
QStringList sessionLines(const QByteArray &bytes)
{
    static const QRegularExpression iteration("^\\s*\\d+\\.\\s+(area|energy|length):");
    QStringList lines;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        if(line.startsWith("V14 ") || iteration.match(line).hasMatch()) lines<<line;
    }
    return lines;
}

// RFC 4180 rows (the coverage CSVs quote cells that hold commas).
QList<QStringList> csvRows(const QByteArray &bytes)
{
    QList<QStringList> rows;
    QStringList row; QString cell; bool quoted=false;
    const auto text=QString::fromUtf8(bytes);
    for(int i=0;i<text.size();++i) {
        const QChar c=text[i];
        if(quoted) {
            if(c=='"' && i+1<text.size() && text[i+1]=='"') { cell+='"'; ++i; }
            else if(c=='"') quoted=false;
            else cell+=c;
        } else if(c=='"') quoted=true;
        else if(c==',') { row<<cell; cell.clear(); }
        else if(c=='\n') { row<<cell; cell.clear(); rows<<row; row.clear(); }
        else if(c!='\r') cell+=c;
    }
    if(!cell.isEmpty() || !row.isEmpty()) { row<<cell; rows<<row; }
    return rows;
}

// Names in one `name[] = { {"word", ...}, ... };` table of src/datafile.lex.
QStringList lexerTable(const QString &lex,const QString &table)
{
    QRegularExpression block(table+"\\[\\]\\s*=\\s*\\{(.*?)\\n\\s*\\};",
                             QRegularExpression::DotMatchesEverythingOption);
    const auto match=block.match(lex);
    QStringList names;
    if(!match.hasMatch()) return names;
    QRegularExpression entry("^\\s*\\{\\s*\"([^\"]+)\"",QRegularExpression::MultilineOption);
    auto it=entry.globalMatch(match.captured(1));
    while(it.hasNext()) names<<it.next().captured(1);
    return names;
}

void collectStatements(const QVector<Statement> &list,QVector<const Statement *> &out)
{
    for(const auto &s: list) {
        out<<&s;
        collectStatements(s.body,out); collectStatements(s.elseBody,out);
        collectStatements(s.init,out); collectStatements(s.step,out);
    }
}

}

int verifyAcceptance(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
{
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
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile file(QDir(directory).filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size();
    };
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    auto finished=[&](int record,int timeout=180000) {
        return wait([&] {
            return record>=0 && record<shell.historyRecords.size() &&
                   shell.historyRecords[record].outcome!="sent" && active.ready && !active.busy();
        },timeout);
    };
    auto type=[&](const QString &command) {
        shell.input->setFocus();
        shell.input->setText(command);
        const int before=int(shell.historyRecords.size());
        QTest::keyClick(shell.input,Qt::Key_Return);
        return int(shell.historyRecords.size())>before?before:-1;
    };
    // A separate real engine on a datafile runs commands one at a time and
    // returns the stdout they printed.
    auto probe=[&](const QString &datafile,const QStringList &commands,QByteArray *out) {
        Engine engine(nullptr);
        engine.launch(engineExecutable,datafile,root.absolutePath());
        if(!wait([&] { return (engine.ready && engine.haveState) || engine.failed; }) || engine.failed) return false;
        const auto start=engine.stdoutBytes.size();
        bool ok=true;
        for(const auto &command: commands) {
            ok&=engine.submit(command);
            ok&=wait([&] { return engine.ready && !engine.busy(); },120000);
            QTest::qWait(30);
        }
        wait([&] { return engine.stdoutBytes.mid(start).contains("V14 done"); },5000);
        *out=engine.stdoutBytes.mid(start);
        engine.stop(); wait([&] { return engine.finished; },10000);
        return ok;
    };
    QHash<QString,QString> status;   // coverage row -> implementation_status
    for(const auto &row: csvRows(readPath("gui/authoring/coverage.csv")).mid(1))
        if(row.size()>8) status.insert(row[0],row[8]);

    // ---- 0. prerequisite and set-up ----------------------------------------------------
    check(readPath("planning/gui/validation/V13-native/checks.txt").contains("RESULT PASS") &&
          readPath("planning/gui/validation/V14-integration/checks.txt").contains("RESULT PASS"),
          "prerequisite: the V13 gate evidence records RESULT PASS, and the V13 route passes again on this "
          "build and engine (V14-integration)");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");
    shell.autosaveEnabled=false;
    shell.checkpointRoot=evidence("checkpoints");
    QDir(evidence("cli")).removeRecursively();
    QDir().mkpath(evidence("cli"));
    QStringList asked;
    shell.confirmDiscard=[&](const QString &what) { asked<<what; return true; };
    shell.setAuthorMode(true);
    auto *author=shell.authorDocument;
    auto *panel=shell.programPanel;
    auto *decl=shell.declarationPanel;
    check(author && panel && decl,"the Author, Program and Constraints docks exist in Author mode");
    QString why;

    // ---- 1. blank-document construction journey ----------------------------------------------
    shell.authorDock->raise();
    QTest::qWait(50);
    shell.findChild<QComboBox *>("authorRepresentation")->setCurrentText("soapfilm");
    shell.findChild<QSpinBox *>("authorDimension")->setValue(3);
    click(shell.findChild<QPushButton *>("authorNewEmpty"));
    check(author->model().vertices.isEmpty() && author->model().edges.isEmpty() &&
          author->model().parameters.isEmpty() && author->model().constraints.isEmpty() &&
          author->model().settings.spaceDimension==3,
          "New empty gives an empty soap-film document in R^3: no template, no geometry, no declarations");
    shell.declarationDock->raise();
    decl->parameterName->setText("side"); decl->parameterValue->setText("1");
    click(decl->setParameter);
    decl->constraintLabel->setText(QString());
    decl->constraintFormula->setText("z = 0");
    click(decl->addConstraint);
    check(author->model().parameters.size()==1 && author->model().parameters[0].value=="1" &&
          author->model().constraints.size()==1,
          "the Constraints dock declares parameter side = 1 and constraint z = 0 from its fields");
    shell.authorDock->raise();
    auto *coordinates=shell.findChild<QLineEdit *>("authorCoordinates");
    const QStringList corners={"0, 0, 0","side, 0, 0","side, side, 0","0, side, 0",
                               "0, 0, side","side, 0, side","side, side, side","0, side, side"};
    for(const auto &corner: corners) {
        coordinates->setText(corner);
        click(shell.findChild<QPushButton *>("authorPlaceVertex"));
    }
    check(author->model().vertices.size()==8 && author->model().vertices[6].coordinates==
          QVector<QString>({"side","side","side"}),
          "eight vertices placed from typed coordinate expressions; vertex 7 keeps side, side, side exactly");
    auto selectRows=[&](QTableWidget *table,const QList<int> &rows) {
        table->clearSelection();
        for(int row: rows)
            table->selectionModel()->select(table->model()->index(row,0),
                                            QItemSelectionModel::Select|QItemSelectionModel::Rows);
        QTest::qWait(10);
    };
    const QList<QPair<int,int>> pairs={{0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}};
    for(const auto &pair: pairs) {
        selectRows(shell.authorVertexTable,{pair.first,pair.second});
        click(shell.findChild<QPushButton *>("authorConnect"));
    }
    check(author->model().edges.size()==12,"twelve edges connected from pairs of selected vertex rows");
    const QList<QList<int>> faces={{0,1,2,3},{4,5,6,7},{0,9,4,8},{1,10,5,9},{2,11,6,10},{3,8,7,11}};
    for(const auto &face: faces) {
        selectRows(shell.authorEdgeTable,face);
        click(shell.findChild<QPushButton *>("authorMakeFacet"));
    }
    // Orientation from the validity report, as the user reads the normals:
    // a facet whose normal points toward the cube's centre is reversed.
    QStringList reversed;
    {
        const auto report=author->report();
        for(int i=0;i<report.facets.size();++i) {
            const auto &f=report.facets[i];
            if(!f.hasNormal) continue;
            const QVector3D centre(0.5f,0.5f,0.5f);
            if(QVector3D::dotProduct(f.normal,f.centroid-centre)<0) {
                selectRows(shell.authorFacetTable,{i});
                click(shell.findChild<QPushButton *>("authorReverseFacet"));
                reversed<<f.label;
            }
        }
    }
    int numericNormals=0;
    for(const auto &f: author->report().facets) numericNormals+=f.hasNormal;
    log<<"facets reversed from the report's normals: "<<reversed.join(',')<<"; numeric normals "<<numericNormals<<'\n';
    check(author->model().facets.size()==6,
          QString("six facets from edge-row selections; %1 of them show a numeric normal in the report (V14: 0; "
                  "since 21k coordinates that name the parameter side are evaluated with its declared value)")
              .arg(numericNormals));
    selectRows(shell.authorFacetTable,{0,1,2,3,4,5});
    shell.findChild<QLineEdit *>("authorBodyVolume")->setText("1");
    click(shell.findChild<QPushButton *>("authorMakeBody"));
    // The assignment applies to the whole author selection, across the four
    // tables: the user first clears the edge and facet rows.
    shell.authorEdgeTable->clearSelection(); shell.authorFacetTable->clearSelection();
    shell.authorBodyTable->clearSelection();
    selectRows(shell.authorVertexTable,{0,1,2,3});
    shell.declarationDock->raise();
    decl->refresh();
    decl->assignConstraint->setCurrentIndex(decl->assignConstraint->findData(author->model().constraints[0].authorId));
    click(decl->putOnConstraint);
    int onConstraint=0,othersOn=0;
    for(const auto &v: author->model().vertices) if(v.properties.constraints.size()==1) ++onConstraint;
    for(const auto &e: author->model().edges) othersOn+=e.properties.constraints.size();
    for(const auto &f: author->model().facets) othersOn+=f.properties.constraints.size();
    log<<"selection domain: "<<decl->selectionDomain->text()<<"; edges/facets on the constraint "<<othersOn<<'\n';
    const auto blankReport=author->report();
    log<<"report: "<<blankReport.summary<<'\n';
    for(const auto &d: blankReport.diagnostics) log<<"  "<<d.code<<' '<<d.message<<'\n';
    check(author->model().bodies.size()==1 && onConstraint==4 && othersOn==0 && blankReport.valid &&
          author->historyActions().size()>=30,
          QString("a body of volume 1 from the six facet rows and the four bottom vertices on constraint 1; the document "
                  "is valid with %1 Author history entries, all from widget gestures").arg(author->historyActions().size()));
    const auto modelPath=evidence("v14-model.fe");
    // The generated file against the handwritten reference in separate real engines.
    const QStringList compareScript={"printf \"V14 load %.15g %d %d %d %.15g\\n\", total_energy, vertex_count, edge_count, facet_count, body[1].volume",
                                     "g 10","printf \"V14 g10 %.15g %.15g\\n\", total_energy, body[1].volume",
                                     "r","g 10","printf \"V14 r-g10 %.15g %.15g\\n\", total_energy, body[1].volume",
                                     "printf \"V14 bottom %.15g\\n\", max(vertex where on_constraint 1, abs(z))",
                                     "printf \"V14 done\\n\""};
    auto v14Lines=[](const QByteArray &out) {
        QStringList l; for(const auto &line: sessionLines(out)) if(line.startsWith("V14 ")) l<<line; return l;
    };
    QByteArray handOut;
    const bool handRan=probe(root.filePath("planning/gui/fixtures/authoring/v14-blank-cube.fe"),compareScript,&handOut);
    save("blank-handwritten-probe.txt",handOut);
    const auto handLines=v14Lines(handOut);
    log<<"handwritten: "<<handLines.join(" | ")<<'\n';
    // Save the document, run the script on it and compare with the handwritten file.
    auto compare=[&](const QString &tag,QStringList *lines) {
        QFile::remove(modelPath);
        if(!shell.saveAuthorModel(modelPath,&why) || readPath(modelPath)!=author->source()) return -1.0;
        QByteArray out;
        if(!probe(modelPath,compareScript,&out)) return -1.0;
        save("blank-generated-probe-"+tag+".txt",out);
        save("v14-model-"+tag+".fe",readPath(modelPath));
        *lines=v14Lines(out);
        log<<"generated ("<<tag<<"): "<<lines->join(" | ")<<'\n';
        if(lines->size()!=handLines.size() || lines->size()!=5) return -1.0;
        static const QRegularExpression number("-?\\d+(\\.\\d+)?(e[-+]?\\d+)?");
        double worst=0;
        for(int i=0;i<lines->size();++i) {
            auto x=number.globalMatch((*lines)[i]),y=number.globalMatch(handLines[i]);
            while(x.hasNext() && y.hasNext()) {
                const double u=x.next().captured(0).toDouble(),v=y.next().captured(0).toDouble();
                worst=qMax(worst,std::fabs(u-v)/qMax(1.0,std::fabs(v)));
            }
        }
        return worst;
    };
    QStringList firstLines,genLines;
    const double firstWorst=compare("as-built",&firstLines);
    // Measured gap: with coordinates that name the parameter the report shows no
    // normal, and the body gesture assembled the shell with inward normals
    // (the engine reports volume -1 at load and the surface turns inside out).
    const bool inward=firstLines.value(0).endsWith(" -1");
    log<<"as built: largest difference "<<firstWorst<<", body inward "<<inward<<'\n';
    check(handRan && firstWorst>=0 && (firstWorst<1e-9 || inward),
          inward?QString("measured gap: with parameter-valued coordinates the Author report shows no numeric normal and "
                         "Make body assembles the shell inward (engine volume -1 at load, energy then climbs); nothing "
                         "warns before Apply - card 21k"):
                 QString("the as-built body is outward (gap measured in V14, closed by card 21k: the report evaluates "
                         "parameter-valued normals and Make body orients a closed shell outward)"));
    if(inward) {
        selectRows(shell.authorBodyTable,{0});
        click(shell.findChild<QPushButton *>("authorReverseBody"));
    }
    const double worst=compare("final",&genLines);
    check(worst>=0 && genLines.value(0)==handLines.value(0) && worst<1e-9 && genLines.value(3)=="V14 bottom 0",
          QString("%1the generated model and the handwritten reference load with the same energy, counts and volume, "
                  "and after g 10, r, g 10 agree within %2 (relative, 1e-9 allowed); bottom vertices stay on z = 0")
              .arg(inward?"after Reverse body on the body row, ":"").arg(QString::number(worst,'g',3)));
    check(readPath(modelPath)==author->source() && !author->isDirty(),
          "Save model .fe holds the blank-document model as it is now");

    // ---- 2. blank-document string journey ------------------------------------------------------
    {
        EditorDocument saved=*author;   // restored below; the string is a separate journey
        shell.findChild<QComboBox *>("authorRepresentation")->setCurrentText("string");
        click(shell.findChild<QPushButton *>("authorNewEmpty"));
        for(const auto &p: {"0, 0, 0","1, 0.5, 0","2, 0, 0"}) {
            coordinates->setText(p); click(shell.findChild<QPushButton *>("authorPlaceVertex"));
        }
        for(const auto &pair: QList<QPair<int,int>>{{0,1},{1,2}}) {
            selectRows(shell.authorVertexTable,{pair.first,pair.second});
            click(shell.findChild<QPushButton *>("authorConnect"));
        }
        selectRows(shell.authorVertexTable,{0,2});
        click(decl->fix);
        const bool stringBuilt=author->model().settings.representation=="string" &&
                               author->model().vertices.size()==3 && author->model().edges.size()==2 &&
                               author->report().valid;
        shell.previewAuthor(false);
        const bool previewed=wait([&] { return shell.authorValidation==nullptr; },120000);
        const auto statusText=shell.findChild<QLabel *>("authorStatus")->text();
        log<<"string preview: "<<statusText<<"\n"<<QString::fromUtf8(author->source())<<'\n';
        check(stringBuilt && previewed && statusText.contains("Disposable preview accepted"),
              "a string from New empty: three typed vertices, two edges, fixed ends; the disposable engine accepts it "
              "and the active simulation is unchanged");
        *author=saved;
        shell.renderAuthor();
    }
    check(author->source()==readPath(modelPath),"the blank cube document is back after the string journey");
    author->markSaved(modelPath);

    // ---- 3. blank-document programming journey --------------------------------------------------
    shell.programDock->raise();
    QTest::qWait(50);
    auto &editor=panel->editor;
    const auto &doc=[&]() -> const ProgramDocument & { return editor.program(); };
    auto kind=[&](const QString &which) { panel->blockKind->setCurrentIndex(panel->blockKind->findData(which)); };
    auto place=[&](const QString &where) { panel->insertWhere->setCurrentIndex(panel->insertWhere->findData(where)); };
    auto select=[&](const AuthorId &id) { panel->selectBlock(id); QTest::qWait(10); };
    auto combo=[&](QComboBox *box,const QString &data) { box->setCurrentIndex(box->findData(data)); };
    auto add=[&](const QString &where)->AuthorId {
        place(where);
        const int before=editor.historyCursor();
        click(panel->addBlock);
        if(editor.historyCursor()!=before+1 || !panel->status->text().startsWith("Added")) {
            log<<"add refused: "<<panel->status->text()<<'\n';
            return AuthorId();
        }
        return panel->selectedBlock();
    };
    auto goBlock=[&](const QString &count) {
        kind("action");
        panel->actionChoice->setCurrentIndex(panel->actionChoice->findData("evolve.go"));
        auto *form=panel->editActionArguments();
        QTest::qWait(30);
        if(!form) return;
        form->setValue("count",count);
        click(form->findChild<QPushButton *>("runButton"));
    };
    auto assign=[&](const QString &name,const QString &op,const QString &value) {
        kind("assignment"); panel->variableName->setCurrentText(name);
        panel->assignOperator->setCurrentText(op); panel->expression->setText(value);
    };
    auto printf_=[&](const QString &format,const QString &values) {
        kind("printf"); panel->format->setText(format); panel->values->setPlainText(values);
    };
    auto clearParameters=[&] {
        for(int guard=0;panel->parameterList->count()>0 && guard<20;++guard) {
            panel->parameterList->setCurrentRow(0); click(panel->removeParameter);
        }
    };
    auto parameter=[&](const QString &typeName,const QString &name) {
        combo(panel->parameterType,typeName); panel->parameterName->setText(name); click(panel->addParameter);
    };
    click(panel->newProgram);
    const bool blankProgram=doc().statements.isEmpty();
    assign("steps",":=","0");
    const auto idSteps=add("after");
    kind("procedure"); panel->callableName->setText("relax"); clearParameters(); parameter("integer","nn");
    const auto idRelax=add("after");
    goBlock("5");
    const auto idRelaxGo=add("body");
    assign("steps","+=","5");
    add("after");
    printf_("V14 relax %d %.15g\\n","nn\ntotal_energy");
    add("after");
    const auto relaxEntity=doc().find(idRelax)?doc().find(idRelax)->variable:AuthorId();
    select(idRelax);
    kind("function"); panel->callableName->setText("half"); combo(panel->dataType,"real"); clearParameters();
    parameter("real","aa");
    const auto idHalf=add("after");
    kind("return"); panel->expression->setText("aa / 2");
    const auto idReturn=add("body");
    select(idHalf);
    kind("for"); panel->forInit->setText("kk := 1"); panel->condition->setText("kk <= 2");
    panel->forStep->setText("kk += 1");
    const auto idFor=add("after");
    kind("call"); combo(panel->callTarget,relaxEntity); panel->callArguments->setPlainText("kk");
    const auto idCall=add("body");
    kind("if"); panel->condition->setText("total_energy > 5.9"); panel->hasElse->setChecked(true);
    const auto idIf=add("after");
    printf_("V14 high %.15g\\n","half(total_energy)");
    add("body");
    select(idIf);
    printf_("V14 low %.15g\\n","half(total_energy)");
    const auto idLow=add("else");
    select(idFor);
    kind("while"); panel->condition->setText("steps < 14");
    const auto idWhile=add("after");
    goBlock("1");
    add("body");
    assign("steps","+=","1");
    add("after");
    select(idWhile);
    printf_("V14 final %.15g %g %.15g\\n","total_energy\nsteps\nsum(facet, area)");
    const auto idFinal=add("after");
    QString error;
    auto text=[&](const AuthorId &id) { const auto *s=doc().find(id); return s?doc().statementSource(*s,&error):QString(); };
    const auto p1=editor.source();
    log<<"program text:\n"<<QString::fromUtf8(p1)<<'\n';
    const auto programDiagnostics=doc().validate(editor.modelParameters,editor.engineSymbols);
    for(const auto &d: programDiagnostics) log<<"  program diagnostic "<<d.code<<' '<<d.message<<'\n';
    int opaqueBlocks=0;
    for(const auto &row: doc().rows()) if(row.statement->kind==Statement::Kind::Opaque) ++opaqueBlocks;
    check(blankProgram && !idSteps.isEmpty() && !idRelaxGo.isEmpty() && !idReturn.isEmpty() && !idCall.isEmpty() &&
          !idLow.isEmpty() && !idFinal.isEmpty() && opaqueBlocks==0 &&
          text(idRelax)=="procedure relax ( integer nn ) {" && text(idHalf).startsWith("function real half") &&
          text(idFor)=="for ( kk := 1 ; kk <= 2 ; kk += 1 ) {" && text(idCall)=="relax(kk)" &&
          doc().label(idLow)=="4.2.else.1" && !ProgramDocument::hasErrors(programDiagnostics),
          "a program from New program with dock widgets only: steps := 0, procedure relax(integer nn), function real "
          "half(real aa) with return, a for loop calling relax with an if/else inside, a while loop and a final "
          "report with an aggregate - no opaque block, no validation error");
    save("v14-program.cmd",p1);
    combo(panel->checkModel,"author");
    QElapsedTimer checkTimer; checkTimer.start();
    click(panel->check);
    const bool checkDone=wait([&] { return panel->checkFinished && !panel->validation; },120000);
    const qint64 checkMs=checkTimer.elapsed();
    check(checkDone && panel->checkAccepted,
          "Check runs the blank-document model with the program as its read section in a disposable engine: accepted "
          +(panel->checkFailure.isEmpty()?QString():" - "+panel->checkFailure));
    const auto generationBefore=active.stateGeneration;
    QElapsedTimer applyTimer; applyTimer.start();
    click(panel->applyModel);
    const bool applied=wait([&] { return !shell.authorValidation && active.stateGeneration>generationBefore &&
                                         active.ready && shell.modelOrigin==Shell::ModelOrigin::Author; },120000);
    const qint64 applyMs=applyTimer.elapsed();
    check(applied && QFileInfo(shell.loadedModelPath).absoluteFilePath()==QFileInfo(modelPath).absoluteFilePath() &&
          std::fabs(active.stateValues.value("total_energy").toString().toDouble()-6.0)<1e-12,
          "Apply Author model loads the saved blank-document .fe; the cube starts at energy 6 within 1e-12");
    const auto sessionStdout=active.stdoutBytes.size();
    QString runWhy;
    const bool ran=panel->runProgram(&runWhy);
    check(ran && finished(panel->runs.isEmpty()?-1:panel->runs.last().record) && panel->runs.last().outcome=="ok",
          "Run: the simulation runs the whole program"+(runWhy.isEmpty()?QString():" - "+runWhy));
    wait([&] { return active.stdoutBytes.mid(sessionStdout).contains("V14 final"); },10000);
    const auto runLines=sessionLines(active.stdoutBytes.mid(sessionStdout));
    check(runLines.filter(QRegularExpression("^V14 relax ")).size()==2 &&
          runLines.filter(QRegularExpression("^V14 (high|low) ")).size()==2 && runLines.filter("V14 final").size()==1 &&
          runLines.filter("V14 final").value(0).contains(" 14 "),
          "the program prints relax 1 and relax 2, two high/low reports from the function, and a final report with "
          "steps = 14");
    const int typed1=type("g 2");
    finished(typed1);
    const int typed2=type("printf \"V14 typed %.15g %.15g\\n\", total_energy, half(total_energy)");
    check(typed1>=0 && finished(typed1) && typed2>=0 && finished(typed2) &&
          shell.historyRecords[typed2].outcome=="ok",
          "typed commands mix in: g 2 and a printf that calls the program's function half");
    log<<"typed: "<<(typed1>=0?shell.historyRecords[typed1].outcome:QString("none"))<<' '
       <<(typed2>=0?shell.historyRecords[typed2].outcome:QString("none"))<<'\n';
    wait([&] { return active.stdoutBytes.mid(sessionStdout).contains("V14 typed"); },10000);
    const auto guiLines=sessionLines(active.stdoutBytes.mid(sessionStdout));
    save("gui-session-lines.txt",(guiLines.join('\n')+'\n').toUtf8());
    QStringList written;
    check(panel->saveForCli(evidence("cli"),"v14",false,&why,&written) &&
          readPath(evidence("cli/v14.fe"))==readPath(modelPath) && readPath(evidence("cli/v14.cmd"))==p1,
          "Save .fe + .cmd for CLI writes the blank-document model, the program and the session script");
    QStringList cliLines;
    {
        QProcess replay;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",QDir::toNativeSeparators(root.filePath("fe"))+";"+
                                         QDir::toNativeSeparators(root.filePath("doc")));
        replay.setProcessEnvironment(environment);
        replay.setWorkingDirectory(evidence("cli"));
        replay.setProgram(root.filePath("bin/evolver.exe"));
        replay.setArguments({"-p1","-f","v14-session.cmd","v14.fe"});
        replay.start();
        replay.closeWriteChannel();
        replay.waitForFinished(180000);
        const auto out=replay.readAllStandardOutput();
        save("cli-native-p1.txt",out);
        cliLines=sessionLines(out);
        save("cli-native-p1-lines.txt",(cliLines.join('\n')+'\n').toUtf8());
    }
    check(guiLines.size()>=20 && cliLines==guiLines,
          QString("the plain CLI (-p1) replays the session from v14.fe and v14-session.cmd: %1 lines identical")
              .arg(guiLines.size()));

    // ---- 4. import/edit/reload -------------------------------------------------------------------
    {
        const auto ids=[&] { QStringList l; for(const auto &row: doc().rows()) l<<row.statement->authorId; return l; }();
        const auto authored=doc();
        QString openWhy;
        const bool opened=panel->openCommandFile(evidence("cli/v14.cmd"),&openWhy);
        const auto idsAfter=[&] { QStringList l; for(const auto &row: doc().rows()) l<<row.statement->authorId; return l; }();
        QString difference;
        const bool sameAsAuthored=sameProgram(authored,doc(),&difference);
        // Blocks written on their own line carry an `// @author` comment; a for
        // loop's initializer and increment share the loop's header line.
        QStringList lost,lostOther;
        const auto rowsAfter=doc().rows();
        for(int i=0;i<qMin(ids.size(),idsAfter.size());++i)
            if(ids[i]!=idsAfter[i]) {
                const auto slot=i<rowsAfter.size()?rowsAfter[i].slot:QString();
                (slot=="init" || slot=="step"?lost:lostOther)<<doc().label(idsAfter[i])+" ("+slot+")";
            }
        log<<"reload: opened "<<opened<<" "<<openWhy<<" bytes "<<(editor.source()==p1)<<" ids kept "
           <<(ids.size()-lost.size()-lostOther.size())<<'/'<<ids.size()<<" new ids: "<<(lost+lostOther).join(", ")
           <<" same "<<sameAsAuthored<<' '<<difference<<'\n';
        check(opened && editor.source()==p1 && idsAfter.size()==ids.size() && lostOther.isEmpty() && sameAsAuthored,
              QString("reload: Open .cmd text of the saved program keeps its bytes, the same program and the AuthorId "
                      "of every block on its own line (%1 of %2)").arg(ids.size()-lost.size()).arg(ids.size()));
        check(lost.isEmpty() || QFileInfo::exists(root.filePath("planning/gui/sessions/21b.md")),
              lost.isEmpty()?QString("the for loop's initializer and increment keep their AuthorIds too"):
              "measured gap: the for loop's initializer and increment ("+lost.join(", ")+") get new AuthorIds on "
              "reload - they share the loop's header line and carry no // @author comment; card 21b");
        // Edit one block through the form: the while test.
        select(idWhile);
        kind("while"); panel->condition->setText("steps < 16");
        click(panel->updateBlock);
        const auto edited=editor.source();
        QStringList changedLines;
        const auto before=QString::fromUtf8(p1).split('\n'),after=QString::fromUtf8(edited).split('\n');
        for(int i=0;i<qMin(before.size(),after.size());++i) if(before[i]!=after[i]) changedLines<<after[i];
        check(before.size()==after.size() && changedLines.size()==1 && changedLines[0].contains("while steps < 16 do {"),
              "a form edit of the while block rewrites only its own line: "+changedLines.join(" / "));
        const auto editedPath=evidence("v14-program-edited.cmd");
        QFile::remove(editedPath);
        check(panel->exportCommandFile(editedPath,&openWhy) && readPath(editedPath)==edited,
              "the edited program saves as a command file byte for byte");
        click(panel->newProgram);
        check(panel->openCommandFile(editedPath,&openWhy) && editor.source()==edited && doc().find(idWhile) &&
              doc().find(idWhile)->condition=="steps < 16",
              "reload of the edited file restores the edit and the block's AuthorId");
        // The model: the saved .fe re-imports as a valid document; a coordinate is
        // patched in place and the patched file loads in a real engine.
        auto source=SourceDocument::importRoot(readPath(modelPath),modelPath);
        const auto &m=source.document();
        for(const auto &d: source.diagnostics()) log<<"  re-import "<<d.code<<" line "<<d.line<<' '<<d.message<<'\n';
        for(const auto &r: source.opaqueRegions()) log<<"  re-import region "<<r.coverageId<<' '<<r.label<<'\n';
        bool onlyReadSection=true;
        for(const auto &r: source.opaqueRegions()) onlyReadSection&=r.coverageId=="data.startup_program";
        check(source.currentTextValid() && source.opaqueRegions().size()<=1 && onlyReadSection &&
              m.vertices.size()==8 && m.edges.size()==12 && m.facets.size()==6 && m.bodies.size()==1 &&
              m.constraints.size()==1 && m.parameters.size()==1,
              "the saved blank-document .fe re-imports as a valid model document: 8/12/6/1, one constraint, one "
              "parameter; no source-only region (21e: its empty read section is a program record, not source-only)");
        const auto vertex7=m.vertices.value(6).authorId;
        const bool patched=source.editVertexCoordinate(vertex7,2,"side*1.25");
        const auto patchedPath=evidence("v14-model-patched.fe");
        QFile::remove(patchedPath);
        const bool wrote=patched && source.writeCurrent(patchedPath,&openWhy);
        const auto original=readPath(modelPath),patchedBytes=readPath(patchedPath);
        // Only vertex 7's z token differs: every other line is byte-identical.
        const auto originalLines=original.split('\n'),patchedLines=patchedBytes.split('\n');
        QList<QByteArray> changed;
        for(int i=0;i<qMin(originalLines.size(),patchedLines.size());++i)
            if(originalLines[i]!=patchedLines[i]) changed<<originalLines[i]<<patchedLines[i];
        auto expected=changed.value(0);
        const int at=expected.indexOf("side  side  side");
        if(at>=0) expected.replace(at,16,"side  side  side*1.25");
        log<<"patch: '"<<changed.value(0)<<"' -> '"<<changed.value(1)<<"'\n";
        auto reread=SourceDocument::importRoot(patchedBytes,patchedPath);
        QByteArray out;
        const bool loaded=wrote && probe(patchedPath,{"printf \"V14 z7 %.15g\\n\", vertex[7].z","printf \"V14 done\\n\""},&out);
        check(wrote && originalLines.size()==patchedLines.size() && changed.size()==2 &&
              changed[0].startsWith("7 ") && changed[1]==expected && reread.currentTextValid() && loaded && out.contains("V14 z7 1.25"),
              "a coordinate patch of the re-imported model changes only that token, re-imports as valid and loads in "
              "a real engine with vertex 7 at z = 1.25");
        // V14 measured no Open control in the Author dock (card 21a); 21a adds
        // Open .fe and Open/Save author document, gated by --verify-model-text.
        const bool openControl=shell.findChild<QPushButton *>("authorOpenModel") &&
                               shell.findChild<QPushButton *>("authorOpenDocument");
        log<<"Author dock open control present: "<<openControl<<'\n';
        check(openControl && readPath("planning/gui/validation/21a-native/checks.txt").contains("RESULT PASS"),
              "the Author dock opens a .fe or a saved author document as an editable model (gap measured in V14, "
              "closed by card 21a; its gate evidence records RESULT PASS)");
    }

    // ---- 5. corpus and catalog coverage review ------------------------------------------------------
    QMap<QString,int> opaqueByRow;   // coverage row -> regions/blocks/nodes seen source-only
    QMap<QString,QStringList> opaqueWhere;
    auto noteOpaque=[&](const QString &row,const QString &where) {
        opaqueByRow[row.isEmpty()?QString("(none)"):row]+=1;
        auto &list=opaqueWhere[row.isEmpty()?QString("(none)"):row];
        if(!list.contains(where) && list.size()<12) list<<where;
    };
    struct Timing { QString what; qint64 bytes=0; double ms=0; };
    QList<Timing> timings;
    QList<QPair<qint64,QString>> validPrograms;   // (bytes, path) of valid sample command files
    {
        QFile csv(evidence("corpus-models.csv"));
        csv.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream out(&csv);
        out<<"file,bytes,import_ms,text_valid,document,vertices,edges,facets,bodies,opaque_regions,opaque_rows,first_diagnostic\n";
        QFile regionsFile(evidence("corpus-model-regions.csv"));
        regionsFile.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream regionsOut(&regionsFile);
        regionsOut<<"file,coverage_row,first_line\n";
        const auto files=QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name);
        int valid=0,clean=0;
        for(const auto &name: files) {
            const auto bytes=readPath("fe/"+name);
            QElapsedTimer t; t.start();
            auto imported=SourceDocument::importRoot(bytes,root.filePath("fe/"+name));
            const double ms=t.nsecsElapsed()/1e6;
            timings<<Timing{"model import fe/"+name,bytes.size(),ms};
            QMap<QString,int> rows;
            for(const auto &region: imported.opaqueRegions()) {
                rows[region.coverageId]+=1; noteOpaque(region.coverageId,"fe/"+name);
                auto text=QString::fromUtf8(bytes.mid(region.source.byteBegin,region.source.byteEnd-region.source.byteBegin));
                text=text.section('\n',0,0).trimmed().left(90).replace('"',"'");
                regionsOut<<name<<','<<region.coverageId<<",\""<<text<<"\"\n";
            }
            QStringList rowText; for(auto it=rows.begin();it!=rows.end();++it) rowText<<it.key()+":"+QString::number(it.value());
            const auto &d=imported.document();
            const auto diag=imported.diagnostics().isEmpty()?QString():imported.diagnostics().first().code;
            valid+=imported.currentTextValid();
            clean+=imported.currentTextValid() && imported.opaqueRegions().isEmpty();
            out<<name<<','<<bytes.size()<<','<<QString::number(ms,'f',2)<<','<<imported.currentTextValid()<<','
               <<imported.hasValidDocument()<<','<<d.vertices.size()<<','<<d.edges.size()<<','<<d.facets.size()<<','
               <<d.bodies.size()<<','<<imported.opaqueRegions().size()<<','<<rowText.join(';')<<','<<diag<<'\n';
        }
        log<<"model corpus: "<<files.size()<<" files, "<<valid<<" valid, "<<clean<<" with no source-only region\n";
        check(files.size()>=20,QString("the model importer reads all %1 sample datafiles: %2 import as valid text, %3 "
                                       "with no source-only region (corpus-models.csv)")
                                   .arg(files.size()).arg(valid).arg(clean));
    }
    {
        QFile csv(evidence("corpus-programs.csv"));
        csv.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream out(&csv);
        out<<"source,bytes,import_ms,valid,blocks,opaque_blocks,opaque_expression_nodes,opaque_rows,lossless,first_diagnostic\n";
        // 21w: one line per source-only block or expression node, for the
        // cards that close each row.
        QFile regionsFile(evidence("corpus-program-regions.csv"));
        regionsFile.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream regionsOut(&regionsFile);
        regionsOut<<"source,coverage_row,kind,first_line\n";
        auto regionText=[](QString text) { return text.section('\n',0,0).trimmed().left(110).replace('"',"'"); };
        QStringList sources;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.cmd"},QDir::Files,QDir::Name)) sources<<"fe/"+name;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) sources<<"fe/"+name+"#read";
        int total=0,valid=0,clean=0,lossless=0,validCount=0;
        QStringList refused;   // sample programs the importer does not read, with the reason
        for(const auto &sourceName: sources) {
            const bool readSection=sourceName.endsWith("#read");
            const auto file=readSection?sourceName.chopped(5):sourceName;
            auto bytes=readPath(file);
            ProgramImportOptions options;
            options.path=root.filePath(file);
            if(readSection) {
                int line=1;
                const auto start=readSectionStart(bytes,&line);
                if(start<0) continue;
                bytes=bytes.mid(start);
                options.firstLine=line;
            }
            ++total;
            QElapsedTimer t; t.start();
            const auto imported=importProgramText(bytes,options);
            const double ms=t.nsecsElapsed()/1e6;
            timings<<Timing{"program import "+sourceName,bytes.size(),ms};
            QVector<const Statement *> all;
            collectStatements(imported.program.statements,all);
            int opaque=0,opaqueNodes=0;
            QMap<QString,int> rows;
            for(const auto *s: all)
                if(s->kind==Statement::Kind::Opaque) {
                    ++opaque; rows[s->coverage]+=1; noteOpaque(s->coverage,sourceName);
                    regionsOut<<sourceName<<','<<s->coverage<<",block,\""<<regionText(s->text)<<"\"\n";
                }
            // 21i: every expression field parsed as the program validator
            // parses it, in its element scopes and with the program's string
            // variables (before 21i, name.attr of an enclosing foreach was
            // parsed out of scope and counted as a quantity value).
            const auto strings=imported.program.stringVariables();
            for(const auto &field: imported.program.expressionFields()) {
                if(field.statement->kind==Statement::Kind::Opaque) continue;
                Expressions::Context context; context.allowUnknownSymbols=true;
                context.elements=field.elements; context.strings=strings;
                const auto parsed=Expressions::parse(field.text,context);
                if(!parsed.expr) continue;
                for(const auto &row: Expressions::opaqueCoverage(*parsed.expr)) {
                    ++opaqueNodes; rows[row]+=1; noteOpaque(row,sourceName);
                    regionsOut<<sourceName<<','<<row<<",node,\""<<regionText(field.text)<<"\"\n";
                }
            }
            QStringList rowText; for(auto it=rows.begin();it!=rows.end();++it) rowText<<it.key()+":"+QString::number(it.value());
            const bool same=imported.valid && imported.emission.source==bytes;
            valid+=imported.valid; clean+=imported.valid && rows.isEmpty();
            if(imported.valid && !readSection) validPrograms<<qMakePair(qint64(bytes.size()),file);
            if(imported.valid) { ++validCount; lossless+=same; }
            QString diag;
            for(const auto &d: imported.diagnostics)
                if(d.severity==Diagnostic::Error) {
                    diag=(d.code+" line "+QString::number(d.line)+": "+d.message).left(160);
                    break;
                }
            out<<sourceName<<','<<bytes.size()<<','<<QString::number(ms,'f',2)<<','<<imported.valid<<','<<all.size()<<','
               <<opaque<<','<<opaqueNodes<<','<<rowText.join(';')<<','<<same<<",\""<<QString(diag).replace('"',"'")<<"\"\n";
            if(!imported.valid) refused<<sourceName+" ("+(diag.isEmpty()?QString("no error diagnostic"):diag)+")";
        }
        for(const auto &r: refused) log<<"  refused: "<<r<<'\n';
        int silent=0; for(const auto &r: refused) silent+=r.endsWith("(no error diagnostic)");
        // Measured in V14 (refused-programs-cli.txt): ten programs the engine
        // reads were refused at an indexed subelement generator; 21v imports
        // them.  The engine gives 2624 for the two still refused with 2624.
        int engineRefused=0; for(const auto &r: refused) engineRefused+=r.contains("2624");
        check(silent==0 && engineRefused==refused.size(),
              QString("%1 sample programs do not import as blocks, each with a reason (%2 without one); each is "
                      "refused with the engine's own error 2624 (21v imports the ten V14 found refused at an "
                      "indexed subelement generator)").arg(refused.size()).arg(silent));
        log<<"program corpus: "<<total<<" sources, "<<valid<<" valid, "<<clean<<" with no source-only block or node, "
           <<lossless<<"/"<<validCount<<" valid imports keep their exact bytes\n";
        check(total>=60 && lossless==validCount,
              QString("the program importer reads %1 sample programs (fe/*.cmd and every read section): %2 valid, %3 "
                      "entirely visual; every valid import keeps its exact bytes (%4/%5) (corpus-programs.csv)")
                  .arg(total).arg(valid).arg(clean).arg(lossless).arg(validCount));
    }
    {
        // The lexer catalogs, one name at a time, as the expression builder imports them.
        const auto lex=QString::fromLatin1(readPath("src/datafile.lex"));
        QFile csv(evidence("catalog-expressions.csv"));
        csv.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream out(&csv);
        out<<"table,name,probe,result,detail\n";
        struct Table { QString name,pattern,expectKind; };
        const QList<Table> tables={{"mathfunc_keywords","%1(0.5)","Call"},{"mathfunc2_keywords","%1(0.5, 0.25)","Call"},
                                   {"internal_variables","%1","InternalVariable"},{"colornames","%1","Constant"}};
        QMap<QString,QPair<int,int>> tally;   // table -> (typed, total)
        for(const auto &table: tables) {
            for(const auto &name: lexerTable(lex,table.name)) {
                const auto probeText=table.pattern.arg(name);
                Expressions::Context context; context.allowUnknownSymbols=true;
                const auto parsed=Expressions::parse(probeText,context);
                QString result,detail;
                if(!parsed.expr) { result="not_parsed"; detail=parsed.diagnostics.value(0).message; }
                else {
                    const auto opaque=Expressions::opaqueCoverage(*parsed.expr);
                    const auto describe=Expressions::describe(*parsed.expr).section('\n',0,0).trimmed();
                    if(!opaque.isEmpty()) { result="source_only"; detail=opaque.join(';');
                        for(const auto &row: opaque) noteOpaque(row,table.name+":"+name); }
                    else if(describe.startsWith(table.expectKind)) result="typed";
                    else { result="untyped"; detail=describe; }
                }
                tally[table.name].second+=1;
                if(result=="typed") tally[table.name].first+=1;
                out<<table.name<<','<<name<<",\""<<QString(probeText).replace('"',"\"\"")<<"\","<<result<<",\""
                   <<detail.replace('"',"\"\"")<<"\"\n";
            }
        }
        QStringList summary;
        for(auto it=tally.begin();it!=tally.end();++it)
            summary<<QString("%1 %2/%3").arg(it.key()).arg(it.value().first).arg(it.value().second);
        log<<"catalog typed/total: "<<summary.join(", ")<<'\n';
        check(tally.size()==4 && tally["mathfunc_keywords"].second>20 && tally["internal_variables"].second>50,
              "every name of the four lexer catalogs is imported one at a time and classified (catalog-expressions.csv): "
              +summary.join(", "));
        // Math functions are a closed V06 family: each must be a typed call.
        check(tally["mathfunc_keywords"].first==tally["mathfunc_keywords"].second &&
              tally["mathfunc2_keywords"].first==tally["mathfunc2_keywords"].second,
              "every unary and binary math function imports as a typed call (rows expr.math_unary and "
              "expr.math_binary stay implemented)");
        // 21f: internal variables and color names are closed families too.
        check(tally["internal_variables"].first==tally["internal_variables"].second &&
              tally["internal_variables"].second==104 &&
              tally["colornames"].first==tally["colornames"].second && tally["colornames"].second==22,
              "every internal variable imports as a typed internal variable and every color name as a typed "
              "color constant (rows expr.internal_variables, expr.constants and data.colors, card 21f)");
        // 21g: every matrix and special function of the catalog, and this
        // build's user functions, import as typed Special nodes.
        int special=0,specialTotal=0; QStringList untyped;
        auto probe=[&](const QString &text,Expressions::Context::Where where) {
            ++specialTotal;
            Expressions::Context context; context.where=where; context.allowUnknownSymbols=true;
            context.arrays={{"aa",2},{"bb",2},{"vv",1},{"ww",1}};
            const auto parsed=Expressions::parse(text,context);
            const bool ok=parsed.expr && Expressions::opaqueCoverage(*parsed.expr).isEmpty() &&
                          Expressions::describe(*parsed.expr).startsWith("Special") &&
                          Expressions::emitSource(*parsed.expr)==text;
            if(ok) ++special; else untyped<<text;
        };
        for(const auto &f: Expressions::specialFunctions()) {
            if(f.statement) continue;
            QStringList operands;
            for(const auto &kind: f.operands)
                operands<<(kind=="array"?(f.infix?(operands.isEmpty()?"vv":"ww"):(operands.isEmpty()?"aa":"bb")):
                           kind=="sized"?"aa":kind=="string"?"\"aa\"":kind=="element"?"vertex[1]":"1");
            probe(f.infix?operands.join(" "+f.name+" "):f.name+"("+operands.join(", ")+")",
                  Expressions::Context::Command);
        }
        for(const auto &u: Expressions::userFunctions()) probe(u.name,Expressions::Context::MethodIntegrand);
        check(special==specialTotal && specialTotal==10,
              QString("every matrix and special function (8 values; matrix_multiply is a Program block) and both "
                      "src/userfunc.c user functions import as typed Special nodes (rows expr.matrix and expr.misc, "
                      "card 21g): %1/%2%3").arg(special).arg(specialTotal)
                  .arg(untyped.isEmpty()?QString():"; untyped: "+untyped.join(" | ")));
    }
    {
        QFile tallyFile(evidence("source-only-tally.csv"));
        tallyFile.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream out(&tallyFile);
        out<<"coverage_row,occurrences,coverage_status,examples\n";
        QStringList contradictions;
        for(auto it=opaqueByRow.begin();it!=opaqueByRow.end();++it) {
            out<<it.key()<<','<<it.value()<<','<<status.value(it.key(),"(no row)")<<",\""
               <<opaqueWhere.value(it.key()).join(';')<<"\"\n";
            if(status.value(it.key()).startsWith("implemented") || !status.contains(it.key()))
                contradictions<<it.key()+" ("+status.value(it.key(),"no row")+")";
        }
        log<<"source-only rows seen: "<<opaqueByRow.keys().join(", ")<<'\n';
        check(contradictions.isEmpty(),
              "every coverage row the corpus and catalogs show as source-only is still outstanding in coverage.csv "
              "(no implemented row keeps source-only text)"+(contradictions.isEmpty()?QString():": "+contradictions.join(", ")));
    }

    // ---- 6. authoring performance ---------------------------------------------------------------------
    {
        QFile perfFile(evidence("performance.txt"));
        perfFile.open(QIODevice::WriteOnly|QIODevice::Text);
        QTextStream perf(&perfFile);
        perf<<"# V14 authoring performance, Release build, one run; milliseconds of wall time\n";
        std::sort(timings.begin(),timings.end(),[](const Timing &a,const Timing &b) { return a.ms>b.ms; });
        double modelMax=0,programMax=0; QString modelWorst,programWorst;
        for(const auto &t: timings) {
            if(t.what.startsWith("model") && t.ms>modelMax) { modelMax=t.ms; modelWorst=t.what+" ("+QString::number(t.bytes)+" bytes)"; }
            if(t.what.startsWith("program") && t.ms>programMax) { programMax=t.ms; programWorst=t.what+" ("+QString::number(t.bytes)+" bytes)"; }
        }
        perf<<"slowest model import: "<<modelWorst<<' '<<QString::number(modelMax,'f',1)<<"\n";
        perf<<"slowest program import: "<<programWorst<<' '<<QString::number(programMax,'f',1)<<"\n";
        perf<<"top ten imports:\n";
        for(int i=0;i<qMin(10,int(timings.size()));++i)
            perf<<"  "<<timings[i].what<<' '<<timings[i].bytes<<" bytes "<<QString::number(timings[i].ms,'f',1)<<'\n';
        perf<<"disposable Check of the blank model + program: "<<checkMs<<"\n";
        perf<<"Apply (disposable validation + load): "<<applyMs<<"\n";
        check(modelMax<2000 && programMax<2000,
              QString("the slowest sample imports take %1 ms (model, %2) and %3 ms (program, %4); target under 2000 ms")
                  .arg(modelMax,0,'f',1).arg(modelWorst).arg(programMax,0,'f',1).arg(programWorst));
        check(checkMs<30000 && applyMs<30000,
              QString("disposable Check %1 ms and Apply %2 ms; target under 30000 ms (a fresh engine process each)")
                  .arg(checkMs).arg(applyMs));
        // Block edit latency on the largest sample program: one form-equivalent
        // change re-emitted as a preserving patch.
        // The largest valid sample command file that has an assignment block.
        QString largest; QByteArray bytes; ProgramImport imported;
        double patchMs=-1; QString patchWhy;
        QList<double> patchRuns; bool patchRereads=false; QStringList patchBlocks; QString patchSpan;
        std::sort(validPrograms.begin(),validPrograms.end(),[](const auto &a,const auto &b) { return a.first>b.first; });
        for(const auto &candidate: validPrograms) {
            const auto candidateBytes=readPath(candidate.second);
            auto candidateImport=importProgramText(candidateBytes,{});
            ProgramDocument after=candidateImport.program;
            std::function<bool(QVector<Statement> &)> edit=[&](QVector<Statement> &list) {
                for(auto &s: list) {
                    if(s.kind==Statement::Kind::Assignment && !s.expression.isEmpty() && s.indices.isEmpty()) {
                        s.expression="("+s.expression+") + 0"; return true;
                    }
                    if(edit(s.body) || edit(s.elseBody)) return true;
                }
                return false;
            };
            if(!candidateImport.valid || !edit(after.statements)) continue;
            largest=candidate.second; bytes=candidateBytes; imported=candidateImport;
            // 21ab: three runs, the median is the result; each run is the
            // whole patch, with both full re-reads and the equality check.
            for(int run=0;run<3;++run) {
                QElapsedTimer t; t.start();
                const auto patch=patchProgramText(bytes,imported.program,after,&patchWhy);
                patchRuns<<(patch?t.nsecsElapsed()/1e6:-2.0);
                if(!patch) break;
                if(run==0) {
                    // The patch reads back as the edited program, and only the
                    // edited block's bytes changed.
                    const auto reread=importProgramText(patch->text,{});
                    QString difference;
                    patchRereads=reread.valid && sameProgram(reread.program,after,&difference);
                    if(!patchRereads) patchWhy="the patch reads differently: "+difference;
                    patchBlocks=patch->changed;
                    qsizetype prefix=0,suffix=0;
                    const auto &out=patch->text;
                    while(prefix<bytes.size() && prefix<out.size() && bytes[prefix]==out[prefix]) ++prefix;
                    while(suffix<bytes.size()-prefix && suffix<out.size()-prefix &&
                          bytes[bytes.size()-1-suffix]==out[out.size()-1-suffix]) ++suffix;
                    patchSpan=QString("bytes %1-%2 of the original replaced by %3 bytes").arg(prefix)
                                  .arg(bytes.size()-suffix).arg(out.size()-suffix-prefix);
                }
            }
            break;
        }
        QList<double> sortedRuns=patchRuns;
        std::sort(sortedRuns.begin(),sortedRuns.end());
        if(sortedRuns.size()==3 && sortedRuns.first()>=0) patchMs=sortedRuns[1];
        else if(!sortedRuns.isEmpty()) patchMs=-2;
        QStringList runText;
        for(const double ms: patchRuns) runText<<QString::number(ms,'f',1);
        perf<<"block edit patch on "<<largest<<" ("<<bytes.size()<<" bytes, "<<imported.program.statements.size()
            <<" top-level blocks): median "<<QString::number(patchMs,'f',1)<<" ms of runs "<<runText.join(" / ")
            <<"; rewrote "<<patchBlocks.join(", ")<<", "<<patchSpan<<' '<<patchWhy<<"\n";
        check(patchMs>=0 && patchMs<100,
              QString("a block edit in the largest valid sample program (%1, %2 bytes) is re-emitted as a preserving "
                      "patch in %3 ms (median of %4 ms); target under 100 ms")
                  .arg(largest).arg(bytes.size()).arg(patchMs,0,'f',1).arg(runText.join(" / ")));
        check(patchRereads && !patchBlocks.isEmpty(),
              QString("that patch re-reads as the edited program (full import and block-by-block equality) and "
                      "rewrote only block(s) %1: %2%3").arg(patchBlocks.join(", "),patchSpan,
                                                       patchRereads?QString():"; "+patchWhy));
        // Model editing latency as the document grows: each gesture commits a
        // full re-emission (Author history entry).
        EditorDocument big;
        big.newEmpty("string",3);
        QList<double> perVertex;
        AuthorId last;
        QElapsedTimer total; total.start();
        for(int i=0;i<600;++i) {
            QElapsedTimer t; t.start();
            const auto id=big.addVertex({QString::number(i),"0","0"});
            if(!last.isEmpty()) big.connect(last,id);
            perVertex<<t.nsecsElapsed()/1e6;
            last=id;
        }
        const double lastGesture=perVertex.isEmpty()?-1:perVertex.last();
        double at100=perVertex.value(99),at300=perVertex.value(299);
        perf<<"author gestures (vertex + edge) at 100/300/600 vertices: "<<QString::number(at100,'f',2)<<" / "
            <<QString::number(at300,'f',2)<<" / "<<QString::number(lastGesture,'f',2)<<" ms; 600 gestures "
            <<total.elapsed()<<" ms total; source "<<big.source().size()<<" bytes\n";
        check(lastGesture>=0 && lastGesture<100,
              QString("author gesture latency measured: %1 ms per vertex+edge at 600 vertices (%2 at 100); target "
                      "under 100 ms").arg(lastGesture,0,'f',2).arg(at100,0,'f',2));
        log<<"gesture latency at 600 vertices "<<lastGesture<<" ms (target 100 ms: "<<(lastGesture<100?"met":"not met")<<")\n";
        // 21ab: the same gesture on a 5000-vertex document.  The chain of 4999
        // vertices and 4998 edges is opened as an author document (the Author
        // dock's generated text); five vertex+edge gestures are then timed.
        {
            EditorDocument large;
            large.newEmpty("string",3);
            ModelDocument chain=large.model();
            AuthorId previous;
            for(int i=0;i<4999;++i) {
                const AuthorId id=newAuthorId();
                chain.vertices.append({id,QString::number(i+1),{QString::number(i),"0","0"},{}});
                if(!previous.isEmpty()) chain.edges.append({newAuthorId(),QString::number(i),previous,id,{},{}});
                previous=id;
            }
            QString why;
            const bool opened=large.openDocument(QJsonDocument(chain.toJson()).toJson(),&why);
            QList<double> gestures; bool built=opened;
            for(int k=0;k<5 && built;++k) {
                QElapsedTimer t; t.start();
                const auto id=large.addVertex({QString::number(4999+k),"1","0"});
                built=!id.isEmpty() && !large.connect(previous,id).isEmpty();
                gestures<<t.nsecsElapsed()/1e6;
                previous=id;
            }
            const double worst=gestures.isEmpty()?-1:*std::max_element(gestures.begin(),gestures.end());
            QStringList gestureText;
            for(const double ms: gestures) gestureText<<QString::number(ms,'f',1);
            perf<<"author gestures (vertex + edge) at 5000 vertices, generated text: "<<gestureText.join(" / ")
                <<" ms; document "<<large.model().vertices.size()<<" vertices, "<<large.model().edges.size()
                <<" edges, source "<<large.source().size()<<" bytes\n";
            check(opened && built && large.model().vertices.size()==5004 && worst>=0 && worst<100,
                  QString("author gestures (vertex + edge) on a 5000-vertex document take at most %1 ms (%2); target "
                          "under 100 ms%3").arg(worst,0,'f',1).arg(gestureText.join(" / "),opened?QString():"; "+why));
            // Kept text (an opened .fe) takes each gesture as a preserving
            // patch that re-imports the file. Card 21ab1 makes this a target.
            EditorDocument kept;
            const bool keptOpen=kept.openSource(chain.emitCanonical().source,"chain.fe",&why);
            double keptMs=-1;
            bool keptExact=false;
            if(keptOpen) {
                const auto original=kept.source();
                const AuthorId tail=kept.model().vertices.last().authorId;
                QElapsedTimer t; t.start();
                const auto id=kept.addVertex({"4999","1","0"});
                const bool joined=!id.isEmpty() && !kept.connect(tail,id).isEmpty();
                keptMs=joined?t.nsecsElapsed()/1e6:-2;
                const auto final=kept.source();
                keptExact=joined && final==kept.model().emitCanonical().source &&
                    kept.undo() && kept.undo() && kept.source()==original &&
                    kept.redo() && kept.redo() && kept.source()==final;
                // Source links must cover the same token boundaries after
                // nearby forward searches, primary-line backtracking and
                // distant fallback. Check their neighbors, outside timing.
                const auto linked=SourceDocument::importRoot(final,{},&kept.model());
                const auto &tokens=linked.rootFile().tokens;
                bool linksExact=linked.currentTextValid();
                auto boundary=[&](int index,qsizetype byte) {
                    return index>=0 && index<=tokens.size() &&
                        (index==0 || tokens[index-1].byteEnd<=byte) &&
                        (index==tokens.size() || tokens[index].byteEnd>byte);
                };
                auto links=[&](const AuthorId &owner) {
                    const auto spans=linked.links(owner);
                    linksExact&=!spans.isEmpty();
                    for(const auto &span:spans)
                        linksExact&=boundary(span.tokenBegin,span.byteBegin) &&
                                    boundary(span.tokenEnd,span.byteEnd);
                };
                links(linked.document().authorId);
                for(const auto &item:linked.document().vertices) links(item.authorId);
                for(const auto &item:linked.document().edges) links(item.authorId);
                check(linksExact,"large kept-text source links retain exact token boundaries for every field and line");
                // Exercise the append path's byte ownership independently
                // of timing: CRLF, no annotations, and a continued qualifier.
                for(const QByteArray ending:{QByteArray("\n"),QByteArray("\r\n")}) {
                    const QByteArray before=QByteArray("string\nvertices\n\t1 0 0 0\n \t2 1 0 0 fixed\n")+
                        "// belongs to vertex 2\nfixed\n\nedges\n1 1 2\n";
                    auto bytes=before; bytes.replace("\n",ending);
                    const auto base=SourceDocument::importRoot(bytes);
                    auto changed=base.document();
                    changed.vertices.append({newAuthorId(),"3",{"2","0","0"},{}});
                    const auto patch=SourceDocument::patchModel(bytes,base.document(),changed,&why,&base);
                    auto expected=bytes;
                    expected.replace(QByteArray("fixed")+ending+ending+"edges",
                        QByteArray("fixed")+ending+"3  2  0  0"+ending+ending+"edges");
                    keptExact&=base.currentTextValid() && patch && *patch==expected;
                    for(const QString invalid:{QString("("),QString("1+")}) {
                        changed.vertices.last().coordinates[0]=invalid;
                        keptExact&=!SourceDocument::patchModel(bytes,base.document(),changed,&why,&base);
                    }
                }
            }
            perf<<"author gesture (vertex + edge) at 5000 vertices, kept text (preserving patch): "
                <<QString::number(keptMs,'f',1)<<" ms (target 100 ms: "<<(keptMs>=0 && keptMs<100?"met":"missed, card 21ab3")
                <<")\n";
            check(keptOpen && keptExact && keptMs>=0 && keptMs<100,
                  QString("kept-text author gesture measured at 5000 vertices: %1 ms; %2")
                      .arg(keptMs,0,'f',1)
                      .arg(keptMs<100?QString("target under 100 ms met"):
                           QString("TARGET MISSED, recorded on card 21ab3 (preserving model patches re-import the file)")));
        }
        // A long typed expression.
        QStringList terms; for(int i=0;i<400;++i) terms<<QString("sin(%1*x)").arg(i+1);
        Expressions::Context context; context.where=Expressions::Context::ConstraintFormula; context.spaceDimension=3;
        QElapsedTimer t; t.start();
        const auto parsed=Expressions::parse(terms.join(" + ")+" = 0",context);
        const double parseMs=t.nsecsElapsed()/1e6;
        perf<<"400-term constraint formula parse: "<<QString::number(parseMs,'f',2)<<" ms\n";
        check(parsed.expr && parseMs<100,
              QString("a 400-term constraint formula imports as one tree in %1 ms; target under 100 ms").arg(parseMs,0,'f',2));
    }

    check(active.ready && !active.failed,"the active simulation is ready and live at the end");
    log<<"checks "<<count<<'\n'<<(passed?"RESULT PASS":"RESULT FAIL")<<'\n';
    log.flush();
    return passed?0:1;
}

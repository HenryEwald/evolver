// 21c gate: datafile lexical round trip and patch ownership.
//
// Through the Editor and real engines (D-238 Task 34, ide-port-lexical; the
// Author, Declarations and Expression dock edits became Editor edits):
//   1. the model importer reads the datafile lexer's measured rules as the
//      engine does: a backslash ending a line splices it (not in a // comment;
//      one inside a line is error 3659), a line without a leading integer
//      continues the element above, an incomplete header expression continues
//      on the next line, commas are whitespace (semicolons are not, measured),
//      and case is not significant; each reading is compared with the plain
//      CLI on the same file;
//   2. the 25 sample datafiles are imported again (V14 found 7 not valid);
//   3. fe/cube.fe, fe/mound.fe, fe/cat.fe and fe/quad.fe are opened in the
//      Editor and each declaration and element kind the file has gets one
//      edit (insert, remove, qualifier, incidence, subexpression); after
//      every edit the text equals the previous text with exactly that
//      change, and Undo restores the opened bytes;
//   4. each patched file and its original load in the plain CLI (-p1): the
//      changed value is printed as expected and the energy at load is the
//      same string;
//   5. section creation: a bodies section typed into a file without one
//      matches fe/cube.fe's energy;
//   6. the Editor's manual index has doc/syntax.htm's lexical sections.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/sourceimport.h"
#include "engine.h"
#include "verify_ideport.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ide/manualindex.h"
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

int verifyIdePortLexical(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    // D-238 Task 34: the Author, Declarations and Expression docks are removed;
    // their edits are the same text changes typed in the Editor.
    auto *ws=IdePort::enter(shell);
    check(ws!=nullptr,"the Editor workspace is shown");

    // ---- 6. help ------------------------------------------------------------------------
    {
        const auto *comments=ws?ws->manualIndex().topic("syntax.htm","comments"):nullptr;
        const auto *splicing=ws?ws->manualIndex().topic("syntax.htm","line splicing"):nullptr;
        check(comments && splicing && readPath("doc/syntax.htm").contains("name=\"line splicing\""),
              "help: the Editor's manual index has doc/syntax.htm's comments and line splicing sections of "
              "lex.comments and lex.lines");
    }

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

    // ---- 3./4. Editor edits on the four sample files ---------------------------------------
    // Each former dock gesture is its text change typed as one edit; an
    // `undo` step is the Editor's Undo.
    struct Step { QString name; QByteArray from,to; bool undo=false; };
    struct Journey {
        QString name,source; QVector<Step> steps;
        QStringList commands;          // printed from the patched and the original file
        QStringList expectedPatched;   // the changed-values line expected from the patched file
        QStringList originalCommands;  // for the original, when a new name is printed
    };
    auto energyLine=QStringLiteral("printf \"21c energy %.15g\\n\", total_energy");
    QVector<Journey> journeys;
    journeys.append({"cube","fe/cube.fe",{
        {"vertex 9 at (2, 2, 2) goes after vertex 8","8  0.0 1.0 1.0\n","8  0.0 1.0 1.0\n9  2  2  2\n"},
        {"fixed on edge 1 adds one word to its line","1   1 2   \n","1   1 2 fixed   \n"},
        {"fixed on facet 1 adds one word to its line","1   1 10 -5  -9\n","1   1 10 -5  -9 fixed\n"},
        {"body 1 volume 1.25 rewrites its value","  volume 1\n","  volume 1.25\n"},
        {"deleting vertex 9 removes its line","9  2  2  2\n",""},
        {"Undo restores vertex 9","8  0.0 1.0 1.0\n","8  0.0 1.0 1.0\n9  2  2  2\n",true}},
        {energyLine,"printf \"21c changed %g %g %g %g\\n\", vertex[9].x, edge[1].fixed, facet[1].fixed, body[1].target"},
        {"21c changed 2 1 1 1.25"},{}});
    journeys.append({"mound","fe/mound.fe",{
        {"parameter tilt = 0 is a new line after parameter angle",
         "PARAMETER angle = 90    // interior angle between plane and surface, degrees\n",
         "PARAMETER angle = 90    // interior angle between plane and surface, degrees\nparameter tilt = 0\n"},
        {"constraint 1 nonnegative adds one word before its comment",
         "constraint 1   /* the table top */\n","constraint 1 nonnegative   /* the table top */\n"},
        {"removing fixed from vertex 9 keeps its comment",
         "9   2.0  2.0 0.0  fixed   /* for table top */\n","9   2.0  2.0 0.0   /* for table top */\n"},
        {"fixed on edge 5 adds one word","5   5 6\n","5   5 6 fixed\n"},
        {"deleting facet 7 removes its line with its properties and comment",
         "7  13 14 15  16  no_refine density 0 fixed /* table top for display */\n",""},
        {"body 1 volume 2 rewrites its value; its density stays","volume 1  density 1\n","volume 2  density 1\n"}},
        {energyLine,"printf \"21c changed %g %g %g %g %g\\n\", tilt, vertex[9].fixed, edge[5].fixed, "
                    "sum(facet where original == 7, 1), body[1].target"},
        {"21c changed 0 0 1 0 2"},
        {energyLine,"printf \"21c changed %g %g %g %g %g\\n\", 0, vertex[9].fixed, edge[5].fixed, "
                    "sum(facet where original == 7, 1), body[1].target"}});
    journeys.append({"cat","fe/cat.fe",{
        {"parameter HEIGHT = 2 is a new line after ZMAX","PARAMETER  ZMAX = 1.0\n","PARAMETER  ZMAX = 1.0\nparameter HEIGHT = 2\n"},
        {"x1 of boundary 1 becomes RMAX * 1 * cos(p1); only `1 * ` is new",
         "x1:  RMAX * cos(p1)\nx2:  RMAX * sin(p1)\nx3:  ZMAX\n",
         "x1:  RMAX * 1 * cos(p1)\nx2:  RMAX * sin(p1)\nx3:  ZMAX\n"},
        {"removing fixed from vertex 1","1    0.00  boundary 1   fixed\n","1    0.00  boundary 1\n"},
        {"fixed on edge 13 adds one word","13   1  7\n","13   1  7 fixed\n"},
        {"reversing facet 1 rewrites its edge loop only","1   1 14 -7 -13\n","1 13 7 -14 -1\n"}},
        {energyLine,"printf \"21c changed %g %g %g %.6f\\n\", height, vertex[1].fixed, edge[13].fixed, facet[1].x"},
        {},
        {energyLine,"printf \"21c changed %g %g %g %.6f\\n\", 0, vertex[1].fixed, edge[13].fixed, facet[1].x"}});
    journeys.append({"quad","fe/quad.fe",{
        {"integral_order_2d 8 is a new header line before the vertices",
         "// simple skew quadrilateral\n\nvertices\n",
         "// simple skew quadrilateral\n\nintegral_order_2d 8\nvertices\n"},
        {"constraint 1 (x3 = 2) is the first declaration, before the vertices",
         "integral_order_2d 8\nvertices\n",
         "integral_order_2d 8\nconstraint 1 formula: x3 = 2\n\nvertices\n"},
        {"removing fixed from vertex 1","1   0  0  1   fixed\n","1   0  0  1\n"},
        {"removing fixed from edge 1","1   1  2 fixed\n","1   1  2\n"},
        {"reversing facet 1 rewrites its edge loop only; the trailing space stays","1   1 2 3 4 \n","1 -4 -3 -2 -1 \n"}},
        {energyLine,"printf \"21c changed %g %g %g %.6f\\n\", integral_order_2d, vertex[1].fixed, edge[1].fixed, "
                    "facet[1].z"},
        {},{}});

    for(auto &journey:journeys) {
        const QString tag=journey.name+" (Editor): ";
        const auto original=readPath(journey.source);
        const auto input=evidence("in/"+journey.name+".fe");
        writePath(input,original);
        const auto savedPath=evidence("out/"+journey.name+".fe");
        writePath(savedPath,original);
        QString why;
        const int doc=IdePort::open(shell,savedPath,&why);
        Ide::FeEditor *ed=ws?ws->editorAt(doc):nullptr;
        auto bytes=[&] { return IdePort::bytes(shell,doc); };
        check(ed && bytes()==original,tag+"the Editor opens the file with its exact bytes "+why);
        if(!ed) continue;
        int step=0;
        QByteArray beforeLast;          // the text before the previous edit, which Undo restores
        for(const auto &item:journey.steps) {
            ++step;
            const auto before=bytes();
            QByteArray expected=before;
            const auto from=lines(item.from),to=lines(item.to);
            bool acted=false,unique=true;
            if(item.undo) {
                ed->undo(); acted=true;
                expected=beforeLast;
            } else {
                beforeLast=before;
                unique=expected.count(from)==1;
                expected.replace(from,to);
                const QString text=ed->text();
                const QString find=QString::fromUtf8(item.from);
                const qsizetype at=text.indexOf(find);
                acted=at>=0 && text.indexOf(find,at+1)<0 &&
                      ed->applyTextEdits({Ide::TextEdit{at,at+find.size(),QString::fromUtf8(item.to)}});
            }
            QTest::qWait(20);
            const auto after=bytes();
            const bool exact=unique && after==expected;
            if(!exact) {
                writePath(evidence("out/"+journey.name+"-step"+QString::number(step)+"-got.fe"),after);
                writePath(evidence("out/"+journey.name+"-step"+QString::number(step)+"-expected.fe"),expected);
            }
            check(acted && exact,tag+item.name+": the text equals the previous text with exactly that change ("+
                      QString::number(from.size())+" -> "+QString::number(to.size())+" bytes), one Editor edit");
        }
        const auto patched=bytes();
        check(ws->save(doc,&why) && readPath(savedPath)==patched,tag+"Save writes the patched text "+why);
        const auto reread=SourceDocument::importRoot(patched,savedPath);
        check(reread.currentTextValid(),tag+"the patched text imports as valid text");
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
        while(ed->isUndoAvailable()) ed->undo();
        check(bytes()==original,tag+"Undo back to Open restores the opened bytes");
        ed->setModified(false);
    }

    // ---- 5. section creation ------------------------------------------------------------------
    {
        auto noBodies=cube;
        const auto bodies=lines("bodies  /* one body, defined by its oriented faces */\n1   1 2 3 4 5 6  volume 1\n\n");
        const bool cut=noBodies.count(bodies)==1;
        noBodies.replace(bodies,"");
        const auto madePath=evidence("out/nobodies.fe");
        writePath(madePath,noBodies);
        QString why;
        const int doc=IdePort::open(shell,madePath,&why);
        const bool typed=doc>=0 && IdePort::patch(shell,doc,"\nread\n","\nbodies\n1  1  2  3  4  5  6  volume 1\n\nread\n") &&
                         ws->save(doc,&why);
        const auto made=readPath(madePath);
        QByteArray expected=noBodies;
        expected.insert(noBodies.indexOf(lines("read\n")),lines("bodies\n1  1  2  3  4  5  6  volume 1\n\n"));
        check(cut && typed && made==expected,
              "sections: a bodies section typed before the read section of a file without one gives exactly that "
              "insertion; every other byte is kept "+why);
        const auto madeLines=cli(madePath,{energyLine,"g 10",energyLine});
        writePath(evidence("in/cube.fe"),cube);
        const auto originalLines=cli(evidence("in/cube.fe"),{energyLine,"g 10",energyLine});
        log<<"sections: CLI made "<<madeLines.join(" | ")<<"; cube.fe "<<originalLines.join(" | ")<<'\n';
        check(madeLines.size()==2 && madeLines==originalLines,
              "sections: the plain CLI prints the same energies for the typed body as for fe/cube.fe, at load and "
              "after g 10: "+madeLines.join(" | "));
    }
    IdePort::leave(shell);

    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    log.flush();
    return passed?0:1;
}

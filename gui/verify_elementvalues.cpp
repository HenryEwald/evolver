// 21k gate: element values and the orientation preview.
//
// Through the real Author dock, Constraints dock and Expression builder, the
// active engine, disposable engines and the plain CLI (bin/evolver.exe -p1):
//   1. what the datafile reader takes, ignores or refuses in an element line
//      (color, frontcolor, backcolor, density/tension, tag, original, opacity,
//      pressure, volconst, body density) is measured live on the CLI, and
//      the author document accepts exactly the forms the reader takes; each
//      accepted probe's canonical emission prints the same values in the CLI;
//   2. the V14 blank-document cube with parameter-valued coordinates: the
//      report shows every facet normal and which side of the body it faces,
//      Make body assembles the shell outward, a reversed body is an inward_body
//      warning, Preview names the engine's volume sign and Apply is refused;
//      after Reverse body the applied model matches the handwritten reference
//      in two real engines, and an explicit `original` still binds;
//   3. fe/phelanc.fe's colors and fe/catbody.fe's volconst import with no
//      source-only region; set again with the widgets (color swatches, the
//      builder) on copies without them, they print the same values as the
//      handwritten files in the CLI; a kept-text value edit changes only its
//      bytes and Undo restores them;
//   4. the manual link, the author JSON and the sample corpus.
#include "authoring/editordocument.h"
#include "authoring/expression.h"
#include "authoring/sourceimport.h"
#include "declarations.h"
#include "engine.h"
#include "expressions.h"
#include "shell.h"

#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QTreeWidget>
#include <QUrl>
#include <QVector3D>
#include <QtTest/QTest>
#include <cmath>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

// A unit cube; probes append words to vertex 1, edge 1, facet 1 and body 1.
const char *cubeBody=
    "vertices\n"
    "1  0.0 0.0 0.0%1\n2  1.0 0.0 0.0\n3  1.0 1.0 0.0\n4  0.0 1.0 0.0\n"
    "5  0.0 0.0 1.0\n6  1.0 0.0 1.0\n7  1.0 1.0 1.0\n8  0.0 1.0 1.0\n"
    "edges\n"
    "1   1 2%2\n2   2 3\n3   3 4\n4   4 1\n5   5 6\n6   6 7\n7   7 8\n8   8 5\n"
    "9   1 5\n10  2 6\n11  3 7\n12  4 8\n"
    "faces\n"
    "1   1 10 -5  -9%3\n2   2 11 -6 -10\n3   3 12 -7 -11\n4   4  9 -8 -12\n5   5  6  7   8\n6  -4 -3 -2  -1\n"
    "bodies\n"
    "1   1 2 3 4 5 6 %4\n";

struct Probe {
    QString name;
    QString header;                    // parameter lines before the cube
    QString vertex,edge,facet,body;    // words appended to element 1's line
    bool accept=false;
    QMap<QString,QString> engine;      // printed value label -> expected value
    QStringList output;                // substrings of the CLI output
    QString refusal;                   // substring of the author refusal
    QString note;
};

// Lines `21k <label> <value>`, prompts removed.
QMap<QString,QString> marked(const QByteArray &bytes)
{
    QMap<QString,QString> values;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        const auto m=QRegularExpression("^21k (\\S+) (\\S+)$").match(line);
        if(m.hasMatch()) values.insert(m.captured(1),m.captured(2));
    }
    return values;
}

}

int verifyElementValues(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    auto writePath=[&](const QString &path,const QByteArray &bytes) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly|QIODevice::Truncate) && file.write(bytes)==bytes.size();
    };
    auto evidence=[&](const QString &name) { return QDir(directory).absoluteFilePath(name); };
    QDir(evidence("cli")).removeRecursively();
    QDir(evidence("probes")).removeRecursively();
    QDir().mkpath(evidence("cli"));
    QDir().mkpath(evidence("probes"));
    const auto evolverPath=QDir::toNativeSeparators(root.filePath("fe"))+";"+QDir::toNativeSeparators(root.filePath("doc"));
    auto cliOn=[&](const QString &name,const QString &datafile,const QStringList &commands) {
        QProcess process;
        auto environment=QProcessEnvironment::systemEnvironment();
        environment.insert("EVOLVERPATH",evolverPath);
        process.setProcessEnvironment(environment);
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.setWorkingDirectory(root.absolutePath());
        process.setProgram(root.filePath("bin/evolver.exe"));
        process.setArguments({"-p1",datafile});
        process.start();
        process.write((commands.join('\n')+"\nq\nq\n").toUtf8());
        process.closeWriteChannel();
        if(!process.waitForFinished(180000)) { process.kill(); process.waitForFinished(5000); }
        const auto out=process.readAll();
        writePath(evidence("cli/"+name+".txt"),out+"\n[exit code "+QByteArray::number(process.exitCode())+"]\n");
        return out;
    };
    // Values compared exactly and within a relative 1e-12.
    struct Compare { int values=0,identical=0,within=0; double worst=0; QStringList rows; };
    auto compare=[&](const QMap<QString,QString> &generated,const QMap<QString,QString> &handwritten) {
        Compare c;
        for(auto it=handwritten.cbegin();it!=handwritten.cend();++it) {
            const auto g=generated.value(it.key());
            ++c.values;
            const double a=g.toDouble(),b=it.value().toDouble();
            const double difference=std::fabs(a-b)/qMax(1.0,std::fabs(b));
            const bool ok=!g.isEmpty() && difference<1e-12;
            c.identical+=g==it.value(); c.within+=ok;
            if(!g.isEmpty()) c.worst=qMax(c.worst,difference);
            c.rows<<it.key()+"\t"+g+"\t"+it.value()+"\t"+(g==it.value()?"identical":ok?"within 1e-12":"DIFFERENT");
        }
        return c;
    };
    auto valueRows=[&](const SourceDocument &imported) {
        int regions=0;
        for(const auto &r: imported.opaqueRegions())
            regions+=r.coverageId=="data.vertices" || r.coverageId=="data.edges" || r.coverageId=="data.facets" ||
                     r.coverageId=="data.bodies";
        return regions;
    };
    // A source-only region still holding a 21k value keyword.
    static const QRegularExpression valueWord("(?i)(^|\\s)(color|frontcolor|backcolor|density|tension|tag|original|"
                                              "pressure|volconst|opacity)(\\s|$)");
    auto valueRegions=[&](const SourceDocument &imported,const QByteArray &bytes) {
        QStringList found;
        for(const auto &r: imported.opaqueRegions()) {
            if(r.coverageId!="data.element_qualifiers") continue;
            const auto text=QString::fromUtf8(bytes.mid(r.source.byteBegin,r.source.byteEnd-r.source.byteBegin));
            if(valueWord.match(text).hasMatch()) found<<text.simplified();
        }
        return found;
    };

    // ---- 0. prerequisite and the active simulation ------------------------------------------
    check(readPath("planning/gui/validation/21j-integrands/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21j gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the reader's value rules, measured live, against the author document -------------
    const QStringList probeScript={
        "printf \"21k fcolor %d\\n\", facet[1].frontcolor","printf \"21k bcolor %d\\n\", facet[1].backcolor",
        "printf \"21k ecolor %d\\n\", edge[1].color","printf \"21k edensity %.17g\\n\", edge[1].density",
        "printf \"21k fdensity %.17g\\n\", facet[1].density","printf \"21k vorig %d\\n\", vertex[1].original",
        "printf \"21k eorig %d\\n\", edge[1].original","printf \"21k forig %d\\n\", facet[1].original",
        "printf \"21k borig %d\\n\", body[1].original","printf \"21k pressure %.17g\\n\", body[1].pressure",
        "printf \"21k volconst %.17g\\n\", body[1].volconst","printf \"21k bdensity %.17g\\n\", body[1].density",
        "printf \"21k volume %.17g\\n\", body[1].volume","printf \"21k energy %.17g\\n\", total_energy",
        "g 5","printf \"21k g5 %.17g\\n\", total_energy"};
    const QString tt="parameter TT = 1.5\n";
    const QVector<Probe> probes={
        {"base","","","","","volume 1",true,{{"fcolor","15"},{"fdensity","1"},{"energy","6"}},{},{},"the reference"},
        {"fcolor","","","","color 3","volume 1",true,{{"fcolor","3"},{"bcolor","3"}},{},{},"color sets both sides"},
        {"fnames","","","","color red backcolor blue","volume 1",true,{{"fcolor","4"},{"bcolor","1"}},{},{},
         "names read as their numbers"},
        {"foverride","","","","frontcolor 7 backcolor 2 color 3","volume 1",true,{{"fcolor","3"},{"bcolor","3"}},{},{},
         "a later color overrides both sides"},
        {"fsides","","","","backcolor 2 frontcolor 5","volume 1",true,{{"fcolor","5"},{"bcolor","2"}},{},{},""},
        {"fclear","","","","color clear","volume 1",true,{{"fcolor","-1"},{"bcolor","-1"}},{},{},""},
        {"f99","","","","color 99","volume 1",true,{{"fcolor","99"}},{},{},"stored as given; the author warns"},
        {"fcexpr","","","","color 1+2","volume 1",false,{{"fcolor","1"}},{"2115"},"color",
         "one integer token; +2 ignored with warnings"},
        {"fcreal","","","","color 2.5","volume 1",false,{},{"1325"},"color","invalid datafile"},
        {"ecolor","","","color green","","volume 1",true,{{"ecolor","2"}},{},{},""},
        {"efront","","","frontcolor 2","","volume 1",false,{{"ecolor","0"}},{"2110"},"does not take frontcolor",
         "ignored on an edge"},
        {"ecolour","","","colour 3","","volume 1",false,{{"ecolor","0"}},{"2110"},"colour","not a datafile keyword"},
        {"vcolor","","color 2","","","volume 1",false,{},{"2105"},"does not take color","ignored on a vertex"},
        {"vdensity","","density 2","","","volume 1",false,{{"energy","6"}},{"2105"},"does not take density",
         "ignored on a vertex"},
        {"edensity","","","density 2","","volume 1",true,{{"edensity","2"},{"energy","8"}},{},{},"edge tension adds length"},
        {"etension",tt,"","tension 2*TT","","volume 1",true,{{"edensity","3"},{"energy","9"}},{},{},"alias, an expression"},
        {"fdensity",tt,"","","density TT + 1","volume 1",true,{{"fdensity","2.5"},{"energy","7.5"}},{},{},
         "an expression across words"},
        {"fdensity0","","","","density 0","volume 1",true,{{"fdensity","0"},{"energy","5"}},{},{},""},
        {"ftag","","","","tag 3","volume 1",true,{},{},{},"facet tag"},
        {"ftagreal","","","","tag 1.5","volume 1",false,{},{"1325"},"tag",""},
        {"etag","","","tag 3","","volume 1",false,{},{"2110"},"does not take tag",""},
        {"fopacity","","","","opacity 0.5","volume 1",false,{},{"2328","2115"},"opacity","a display setting"},
        {"original","","original 5","original 6","original 7","volume 1 original 8",true,
         {{"vorig","5"},{"eorig","6"},{"forig","7"},{"borig","8"}},{},{},""},
        {"orignegative","","","","original -2","volume 1",false,{},{},"positive","a meaningless id is stored"},
        {"pressure","","","","","pressure 2",true,{{"pressure","2"},{"energy","4"}},{},{},"prescribed pressure"},
        {"pressurevolume","","","","","volume 1 pressure 2",false,{},{"1203"},"1203",""},
        {"volconst","","","","","volume 1 volconst 0.5",true,{{"volconst","0.5"},{"volume","1.5"}},{},{},""},
        {"volconstfirst","parameter TT = 0.25\n","","","","volconst 2*TT volume 1",true,
         {{"volconst","0.5"},{"volume","1.5"}},{},{},"before the volume, an expression"},
        {"bdensity","","","","","volume 1 density 3",true,{{"bdensity","3"},{"energy","7.5"}},{},{},"gravity"},
        {"bcolor","","","","","volume 1 color 2",false,{},{"2119"},"color","ignored on a body"},
    };
    int probeAgree=0,emitted=0,emittedSame=0;
    QStringList probeTable,probeDiffer,emitDiffer;
    for(const auto &p: probes) {
        auto word=[](const QString &w) { return w.isEmpty()?QString():" "+w; };
        const auto text=p.header+QString::fromLatin1(cubeBody).arg(word(p.vertex),word(p.edge),word(p.facet),p.body);
        const auto path=evidence("probes/"+p.name+".fe");
        writePath(path,text.toUtf8());
        const auto out=QString::fromUtf8(cliOn("probe-"+p.name,path,probeScript)).replace("\r\n","\n");
        const auto values=marked(out.toUtf8());
        bool engineOk=true;
        for(auto it=p.engine.cbegin();it!=p.engine.cend();++it) engineOk&=values.value(it.key())==it.value();
        for(const auto &s: p.output) engineOk&=out.contains(s);
        if(p.name=="ftag") {
            const auto tag=QString::fromUtf8(cliOn("probe-ftag-tag",path,{"printf \"21k tag %d\\n\", facet[1].tag"}));
            engineOk&=marked(tag.toUtf8()).value("tag")=="3";
        }
        const auto imported=SourceDocument::importRoot(text.toUtf8(),path);
        QStringList errors,warnings;
        for(const auto &d: imported.diagnostics()) errors<<d.message;
        for(const auto &d: imported.document().validate())
            (d.severity==Diagnostic::Error?errors:warnings)<<d.message;
        const bool opaque=!imported.opaqueRegions().isEmpty();
        const bool accepted=imported.currentTextValid() && !ModelDocument::hasErrors(imported.document().validate()) &&
                            errors.isEmpty() && !opaque;
        const bool refusalOk=p.accept || p.refusal.isEmpty() || errors.join(" | ").contains(p.refusal);
        bool ok=engineOk && accepted==p.accept && refusalOk;
        if(p.name=="f99") ok&=warnings.join(" | ").contains("not one of the 16 colors");
        if(p.name=="foverride") ok&=imported.document().facets.value(0).properties.color=="3" &&
                                    imported.document().facets.value(0).properties.frontColor.isEmpty();
        probeAgree+=ok;
        // An accepted probe's canonical emission prints the same values.
        QString emitNote;
        if(accepted) {
            ++emitted;
            const auto canonical=imported.document().emitCanonical().source;
            const auto emittedPath=evidence("probes/"+p.name+"-canonical.fe");
            writePath(emittedPath,canonical);
            const auto again=marked(cliOn("probe-"+p.name+"-canonical",emittedPath,probeScript));
            const bool same=again==values && !values.isEmpty();
            emittedSame+=same;
            if(!same) emitDiffer<<p.name;
            emitNote=same?"canonical emission prints the same values":"canonical emission DIFFERS";
        }
        probeTable<<p.name+"\tauthor "+(accepted?"accepts":"refuses")+"\tengine "+(engineOk?"as measured":"DIFFERENT")+
                    "\tenergy "+values.value("energy")+"\t"+p.note+"\t"+emitNote+"\t"+
                    (errors.isEmpty()?(opaque?QString("source-only region"):QString()):errors.first().left(170));
        if(!ok) probeDiffer<<p.name;
    }
    writePath(evidence("probes.txt"),("probe\tauthor\tengine\tenergy at load\tnote\temission\tfirst refusal\n"+
                                      probeTable.join('\n')+"\n").toUtf8());
    check(probeAgree==probes.size(),
          QString("the author document accepts exactly the element values the datafile reader takes: %1/%2 probes, "
                  "measured live on the CLI (probes.txt, cli/probe-*.txt)%3").arg(probeAgree).arg(probes.size())
              .arg(probeDiffer.isEmpty()?QString():"; differ: "+probeDiffer.join(" ")));
    check(emitted>0 && emittedSame==emitted,
          QString("every accepted probe's canonical emission prints the same values in the CLI: %1/%2%3")
              .arg(emittedSame).arg(emitted).arg(emitDiffer.isEmpty()?QString():"; differ: "+emitDiffer.join(" ")));

    // ---- 2. the V14 blank-document cube: orientation preview and Apply ----------------------
    shell.setAuthorMode(true);
    auto &document=*shell.authorDocument;
    auto *decl=shell.declarationPanel;
    auto *builder=shell.expressionPanel;
    auto *status=shell.findChild<QLabel *>("authorStatus");
    auto *keyword=shell.findChild<QComboBox *>("authorValueKeyword");
    auto *valueText=shell.findChild<QLineEdit *>("authorValueText");
    auto *valueColor=shell.findChild<QComboBox *>("authorValueColor");
    auto *setValue=shell.findChild<QPushButton *>("authorSetValue");
    auto *clearValue=shell.findChild<QPushButton *>("authorClearValue");
    auto *fromBuilder=shell.findChild<QPushButton *>("authorValueFromBuilder");
    auto *valueManual=shell.findChild<QPushButton *>("authorValueManual");
    check(decl && builder && keyword && valueText && valueColor && setValue && clearValue && fromBuilder && valueManual,
          "the Author dock has the element value form (keyword, value, From builder, color swatches, Set, Clear, "
          "Manual)");
    shell.authorDock->raise();
    QTest::qWait(50);
    shell.findChild<QComboBox *>("authorRepresentation")->setCurrentText("soapfilm");
    shell.findChild<QSpinBox *>("authorDimension")->setValue(3);
    click(shell.findChild<QPushButton *>("authorNewEmpty"));
    shell.declarationDock->raise();
    decl->parameterName->setText("side"); decl->parameterValue->setText("1");
    click(decl->setParameter);
    decl->constraintLabel->setText(QString());
    decl->constraintFormula->setText("z = 0");
    click(decl->addConstraint);
    shell.authorDock->raise();
    auto *coordinates=shell.findChild<QLineEdit *>("authorCoordinates");
    for(const auto &corner: {"0, 0, 0","side, 0, 0","side, side, 0","0, side, 0",
                             "0, 0, side","side, 0, side","side, side, side","0, side, side"}) {
        coordinates->setText(corner);
        click(shell.findChild<QPushButton *>("authorPlaceVertex"));
    }
    auto tables={shell.authorVertexTable,shell.authorEdgeTable,shell.authorFacetTable,shell.authorBodyTable};
    auto selectRows=[&](QTableWidget *table,const QList<int> &rows) {
        for(auto *t: tables) t->clearSelection();
        for(int row: rows)
            table->selectionModel()->select(table->model()->index(row,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
        QTest::qWait(10);
    };
    for(const auto &pair: QList<QPair<int,int>>{{0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}}) {
        selectRows(shell.authorVertexTable,{pair.first,pair.second});
        click(shell.findChild<QPushButton *>("authorConnect"));
    }
    for(const auto &face: QList<QList<int>>{{0,1,2,3},{4,5,6,7},{0,9,4,8},{1,10,5,9},{2,11,6,10},{3,8,7,11}}) {
        selectRows(shell.authorEdgeTable,face);
        click(shell.findChild<QPushButton *>("authorMakeFacet"));
    }
    selectRows(shell.authorVertexTable,{0,1,2,3});
    shell.declarationDock->raise();
    decl->refresh();
    decl->assignConstraint->setCurrentIndex(decl->assignConstraint->findData(document.model().constraints.value(0).authorId));
    click(decl->putOnConstraint);
    shell.authorDock->raise();
    int normals=0;
    for(const auto &f: document.report().facets) normals+=f.hasNormal;
    check(document.model().vertices.size()==8 && document.model().vertices[6].coordinates==QVector<QString>({"side","side","side"}) &&
          document.model().facets.size()==6 && normals==6,
          QString("the V14 blank-document cube from widgets (vertex 7 = side, side, side): %1 of 6 facets show a numeric "
                  "normal in the report (V14: 0 of 6), the coordinates evaluated with side = 1").arg(normals));
    selectRows(shell.authorFacetTable,{0,1,2,3,4,5});
    shell.findChild<QLineEdit *>("authorBodyVolume")->setText("1");
    click(shell.findChild<QPushButton *>("authorMakeBody"));
    shell.renderAuthor();
    auto bodyReport=[&] { return document.report().bodies.value(0); };
    auto hasWarning=[&](const QString &code) {
        for(const auto &d: document.report().diagnostics) if(d.code==code) return true;
        return false;
    };
    // Each facet row names the side of the enclosed region its own normal
    // faces; checked against the cube's centre, independently of the body.
    auto sidesAgree=[&] {
        int agree=0;
        const auto report=document.report();
        for(int row=0;row<report.facets.size();++row) {
            const auto &f=report.facets[row];
            const bool out=QVector3D::dotProduct(f.normal,f.centroid-QVector3D(0.5f,0.5f,0.5f))>0;
            const auto text=shell.authorFacetTable->item(row,2)->text();
            agree+=f.hasNormal && text.contains(out?"out of body 1":"into body 1");
        }
        return agree;
    };
    const auto built=bodyReport();
    const auto bodyRow=shell.authorBodyTable->item(0,3)->text(),facetRow=shell.authorFacetTable->item(0,2)->text();
    const int sides=sidesAgree();
    check(document.model().bodies.size()==1 && built.volume && std::fabs(*built.volume-1)<1e-12 &&
          !hasWarning("inward_body") && bodyRow.contains("outward (encloses 1)") && sides==6,
          QString("Make body assembles the six facets outward: the body row reads '%1'; %2 of 6 facet rows name the side "
                  "of the body their normal faces (facet 1, used as -1: '%3') (V14 assembled it inward)")
              .arg(bodyRow).arg(sides).arg(facetRow));
    // A parameter change moves the advisory geometry.
    shell.declarationDock->raise();
    decl->parameterName->setText("side"); decl->parameterValue->setText("2");
    click(decl->setParameter);
    const auto doubled=bodyReport();
    decl->parameterValue->setText("1");
    click(decl->setParameter);
    shell.authorDock->raise();
    check(doubled.volume && std::fabs(*doubled.volume-8)<1e-12 && bodyReport().volume && *bodyReport().volume==1,
          "with side = 2 the report's body encloses 8, and 1 again with side = 1 (the parameter value is substituted)");
    // A reversed body: the warning, Preview's engine sign and a refused Apply.
    selectRows(shell.authorBodyTable,{0});
    click(shell.findChild<QPushButton *>("authorReverseBody"));
    shell.renderAuthor();
    QString inwardMessage;
    for(const auto &d: document.report().diagnostics) if(d.code=="inward_body") inwardMessage=d.message;
    const auto inwardRow=shell.authorBodyTable->item(0,3)->text();
    const int inwardSides=sidesAgree();
    const bool inwardValid=document.report().valid;
    check(inwardMessage.contains("enclose volume -1") && inwardRow.contains("inward") && inwardSides==6 && inwardValid,
          QString("after Reverse body the report warns before any engine (body row '%1', %2 of 6 facet sides, valid %3): %4")
              .arg(inwardRow).arg(inwardSides).arg(inwardValid).arg(inwardMessage.left(200)));
    shell.previewAuthor(false);
    const bool previewDone=wait([&] { return shell.authorValidation==nullptr; },120000);
    const auto previewText=status->text();
    check(previewDone && previewText.contains("with a warning") &&
          previewText.contains("body 1 loads with volume -1 against target 1"),
          "Preview asks the disposable engine and states its volume sign: "+previewText.left(220));
    const auto generation=active.stateGeneration;
    click(shell.findChild<QPushButton *>("authorApply"));
    const bool applyDone=wait([&] { return shell.authorValidation==nullptr; },120000);
    QTest::qWait(300);
    check(applyDone && status->text().startsWith("Apply refused") && active.stateGeneration==generation &&
          !document.appliedMatchesDocument(),
          "Apply of the inward body is refused and the active simulation is unchanged: "+status->text().left(160));
    selectRows(shell.authorBodyTable,{0});
    click(shell.findChild<QPushButton *>("authorReverseBody"));
    // An explicit original on vertex 1: the binding follows it.
    selectRows(shell.authorVertexTable,{0});
    keyword->setCurrentText("original"); valueText->setText("101");
    click(setValue);
    check(document.model().vertices.value(0).properties.original=="101" && !hasWarning("inward_body") &&
          QString::fromUtf8(document.source()).contains("constraint 1  original 101"),
          "Reverse body again, and vertex 1 takes original 101 from the value form (one Author entry)");
    const auto modelPath=evidence("v14-cube-outward.fe");
    QString why;
    const bool saved=shell.saveAuthorModel(modelPath,&why);
    click(shell.findChild<QPushButton *>("authorApply"));
    check(saved && wait([&] { return shell.authorValidation==nullptr && active.stateGeneration>generation &&
                                     active.ready && active.haveState; }) && document.appliedMatchesDocument(),
          "Apply loads the outward cube into the active simulation");
    const bool bound=wait([&] { return shell.findChild<QLabel *>("authorBinding")->text().startsWith("Bound"); },30000);
    const auto bindingText=shell.findChild<QLabel *>("authorBinding")->text();
    check(bound && bindingText.contains("8 of 8 vertices"),
          "the binding binds all 8 vertices, vertex 1 by its original 101: "+bindingText.left(140));
    const QStringList cubeScript={
        "printf \"21k load %.17g\\n\", total_energy","printf \"21k loadvolume %.17g\\n\", body[1].volume",
        "g 10","printf \"21k g10 %.17g\\n\", total_energy","printf \"21k g10volume %.17g\\n\", body[1].volume",
        "r","g 10","printf \"21k rg10 %.17g\\n\", total_energy","printf \"21k rg10volume %.17g\\n\", body[1].volume",
        "printf \"21k bottom %.17g\\n\", max(vertex where on_constraint 1, abs(z))"};
    Engine probe(nullptr);
    probe.options={"-p1"};
    probe.launch(engineExecutable,root.filePath("planning/gui/fixtures/authoring/v14-blank-cube.fe"),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
          probe.ready && !probe.failed,"a separate real engine loads the handwritten V14 reference");
    auto run=[&](Engine &engine,bool viaShell) {
        int sent=0;
        for(const auto &command: cubeScript) {
            if(!(viaShell?shell.dispatch(command,"21k element values"):engine.submit(command))) break;
            ++sent;
            QTest::qWait(1);
            if(!wait([&] { return (engine.ready && !engine.busy()) || engine.failed || engine.finished; })) break;
        }
        return sent;
    };
    const int sentGenerated=run(active,true),sentHand=run(probe,false);
    wait([&] { return marked(active.stdoutBytes).size()>=7 && marked(probe.stdoutBytes).size()>=7; },20000);
    const auto cubeCompare=compare(marked(active.stdoutBytes),marked(probe.stdoutBytes));
    writePath(evidence("v14-cube-engines.txt"),("value\tauthored (active engine)\thandwritten (separate engine)\tresult\n"+
                                                cubeCompare.rows.join('\n')+"\n").toUtf8());
    check(sentGenerated==cubeScript.size() && sentHand==cubeScript.size() && cubeCompare.values==7 &&
          cubeCompare.within==7 && marked(active.stdoutBytes).value("loadvolume")=="1",
          QString("the applied cube and the handwritten reference print the same energy, volume and bottom residual at "
                  "load, after g 10 and after r, g 10: %1/%2 within 1e-12 (%3 identical; v14-cube-engines.txt)")
              .arg(cubeCompare.within).arg(cubeCompare.values).arg(cubeCompare.identical));
    probe.stop();
    wait([&] { return probe.finished; },10000);

    // ---- 3. fe/phelanc.fe colors and fe/catbody.fe volconst ---------------------------------
    const auto phelanc=readPath("fe/phelanc.fe");
    const auto catbody=readPath("fe/catbody.fe");
    {
        const auto p=SourceDocument::importRoot(phelanc,root.filePath("fe/phelanc.fe"));
        const auto c=SourceDocument::importRoot(catbody,root.filePath("fe/catbody.fe"));
        int colored=0;
        for(const auto &f: p.document().facets) colored+=!f.properties.color.isEmpty() && !f.properties.backColor.isEmpty();
        QStringList remaining;
        for(const auto &r: p.opaqueRegions()) remaining<<r.coverageId;
        for(const auto &r: c.opaqueRegions()) remaining<<r.coverageId;
        check(p.currentTextValid() && c.currentTextValid() && valueRows(p)==0 && valueRows(c)==0 &&
              valueRegions(p,phelanc).isEmpty() && valueRegions(c,catbody).isEmpty() && colored==54 &&
              c.document().bodies.value(0).volconst=="2*pi*rmax^2*zmax" &&
              c.document().bodies.value(0).targetVolume==QString("1.1"),
              QString("fe/phelanc.fe (54 facets with color and backcolor) and fe/catbody.fe (volconst 2*pi*rmax^2*zmax "
                      "volume 1.1) import with no source-only region of the element rows or their values; what "
                      "remains source-only is another row's: %1").arg(remaining.join(", ")));
    }
    // phelanc: the colors set again with the swatches on a copy without them.
    const auto colorless=QString::fromUtf8(phelanc).replace(QRegularExpression(" color \\d+ backcolor \\d+"),QString());
    const auto colorlessPath=evidence("phelanc-colorless.fe");
    writePath(colorlessPath,colorless.toUtf8());
    const bool openedPlain=document.openSource(colorless.toUtf8(),colorlessPath,&why);
    shell.renderAuthor();
    const auto handFacets=SourceDocument::importRoot(phelanc,root.filePath("fe/phelanc.fe")).document().facets;
    auto chooseColor=[&](const QString &number) {
        for(const auto &item: colors()) if(QString::number(item.value)==number && !item.swatch.isEmpty()) {
            const int index=valueColor->findData(item.name);
            if(index<0) return false;
            valueColor->setCurrentIndex(index);
            emit valueColor->activated(index);
            return true;
        }
        return false;
    };
    // The Author history keeps its last 100 entries, so each gesture is counted
    // by the Author entry it adds.
    int gesturesSet=0;
    auto setCounted=[&] {
        const auto before=document.historyActions().value(document.historyActions().size()-1);
        const int size=document.historySize(),cursor=document.historyCursor();
        click(setValue);
        gesturesSet+=document.historyCursor()!=cursor || document.historySize()!=size ||
                     document.historyActions().value(document.historyActions().size()-1)!=before;
    };
    bool swatches=openedPlain;
    for(int row=0;row<handFacets.size() && swatches;++row) {
        selectRows(shell.authorFacetTable,{row});
        keyword->setCurrentText("color");
        swatches&=chooseColor(handFacets[row].properties.color);
        setCounted();
        keyword->setCurrentText("backcolor");
        swatches&=chooseColor(handFacets[row].properties.backColor);
        swatches&=keyword->currentText()=="backcolor";
        setCounted();
    }
    const auto phelancBuilt=document.source();
    const auto phelancBuiltPath=evidence("phelanc-widgets.fe");
    writePath(phelancBuiltPath,phelancBuilt);
    int sameValues=0;
    for(int k=0;k<handFacets.size() && k<document.model().facets.size();++k) {
        const auto &a=document.model().facets[k].properties,&b=handFacets[k].properties;
        auto number=[](const QString &text) {
            const auto *named=findColor(text);
            return named?named->value:text.toInt();
        };
        sameValues+=number(a.color)==number(b.color) && number(a.backColor)==number(b.backColor);
    }
    const QStringList colorScript={
        "printf \"21k front %.17g\\n\", sum(facet, frontcolor*id)","printf \"21k back %.17g\\n\", sum(facet, backcolor*id*id)",
        "printf \"21k load %.17g\\n\", total_energy","g 5","printf \"21k g5 %.17g\\n\", total_energy",
        "printf \"21k volume %.17g\\n\", body[3].volume"};
    const auto phelancHand=marked(cliOn("phelanc-handwritten","fe/phelanc.fe",colorScript));
    const auto phelancWidgets=marked(cliOn("phelanc-widgets",phelancBuiltPath,colorScript));
    const auto phelancCompare=compare(phelancWidgets,phelancHand);
    writePath(evidence("phelanc-values.txt"),("value\twidgets\tfe/phelanc.fe\tresult\n"+phelancCompare.rows.join('\n')+"\n").toUtf8());
    log<<"phelanc: opened "<<openedPlain<<", swatches "<<swatches<<", facets with the same colors "<<sameValues
       <<", gestures that added an Author entry "<<gesturesSet<<'\n';
    check(swatches && sameValues==54 && gesturesSet==108 && phelancCompare.values==5 &&
          phelancCompare.within==5 && phelancCompare.identical==5,
          QString("fe/phelanc.fe without its colors, opened in the Author dock: 54 facets take color and backcolor from "
                  "the swatch list (108 gestures, each one Author entry, no typed value); the CLI prints the same color sums, energy "
                  "and volume as fe/phelanc.fe (%1/%2 identical; phelanc-values.txt)")
              .arg(phelancCompare.identical).arg(phelancCompare.values));
    const auto builtLines=QString::fromUtf8(phelancBuilt).split('\n'),handLines=QString::fromUtf8(phelanc).split('\n');
    int differentLines=0;
    for(int k=0;k<qMax(builtLines.size(),handLines.size());++k)
        differentLines+=builtLines.value(k).simplified()!=handLines.value(k).simplified();
    log<<"phelanc: widget-built text differs from fe/phelanc.fe in "<<differentLines<<" line(s) beyond whitespace\n";
    check(differentLines==54,
          QString("the widget-built text differs from fe/phelanc.fe only on the 54 facet lines (%1), where the swatch "
                  "names replace the numbers (color blue for color 1)").arg(differentLines));

    // catbody: volconst built in the Expression builder on a copy without it.
    const auto novolconst=QString::fromUtf8(catbody).replace("volconst 2*pi*rmax^2*zmax   ",QString());
    const auto novolconstPath=evidence("catbody-novolconst.fe");
    writePath(novolconstPath,novolconst.toUtf8());
    const bool openedCat=document.openSource(novolconst.toUtf8(),novolconstPath,&why);
    shell.renderAuthor();
    auto pickKey=[&](const QString &key) {
        builder->filter->setText(key.section(':',1));
        for(int i=0;i<builder->picker->count();++i)
            if(builder->picker->item(i)->data(Qt::UserRole+2).toString().compare(key,Qt::CaseInsensitive)==0) {
                builder->picker->setCurrentRow(i); click(builder->insert); return true;
            }
        return false;
    };
    auto combine=[&](const QString &op) {
        builder->operatorChoice->setCurrentIndex(builder->operatorChoice->findData(op)); click(builder->combine);
    };
    auto literal=[&](const QString &text) { builder->literal->setText(text); click(builder->setLiteral); };
    auto selectRoot=[&] {
        if(auto *top=builder->tree->topLevelItem(0)) { builder->tree->setCurrentItem(top); QTest::qWait(10); }
    };
    builder->builder.reset(hole()); builder->contextChoice->setCurrentIndex(1); builder->refresh();
    literal("2"); combine("*");
    bool gestures=pickKey("constant:pi");
    selectRoot(); combine("*"); gestures&=pickKey("symbol:RMAX");
    combine("^"); literal("2");
    selectRoot(); combine("*"); gestures&=pickKey("symbol:ZMAX");
    const auto volconstText=builder->builder.source();
    selectRows(shell.authorBodyTable,{0});
    keyword->setCurrentText("volconst");
    click(fromBuilder);
    const bool fromBuilderOk=valueText->text()==volconstText;
    click(setValue);
    log<<"catbody: opened "<<openedCat<<" ("<<why<<"), gestures "<<gestures<<", builder '"<<volconstText
       <<"', value field '"<<valueText->text()<<"', body volconst '"<<document.model().bodies.value(0).volconst
       <<"', status "<<status->text().left(200)<<'\n';
    const auto catBuilt=document.source();
    const auto catBuiltPath=evidence("catbody-widgets.fe");
    writePath(catBuiltPath,catBuilt);
    check(openedCat && gestures && fromBuilderOk && document.model().bodies.value(0).volconst==volconstText &&
          shell.authorBodyTable->item(0,2)->text().contains("volconst "+volconstText),
          "fe/catbody.fe without its volconst: volconst = "+volconstText+" built in the Expression builder (picker, "
          "operators, literals), taken by From builder and set on body 1; the body row shows it");
    const QStringList catScript={"printf \"21k load %.17g\\n\", total_energy","printf \"21k loadvolume %.17g\\n\", body[1].volume",
        "printf \"21k volconst %.17g\\n\", body[1].volconst","u","r","g 5","r","g 5",
        "printf \"21k g5 %.17g\\n\", total_energy","printf \"21k g5volume %.17g\\n\", body[1].volume",
        "printf \"21k g5pressure %.17g\\n\", body[1].pressure"};
    const auto catHand=marked(cliOn("catbody-handwritten","fe/catbody.fe",catScript));
    const auto catWidgets=marked(cliOn("catbody-widgets",catBuiltPath,catScript));
    const auto catCompare=compare(catWidgets,catHand);
    writePath(evidence("catbody-values.txt"),("value\twidgets\tfe/catbody.fe\tresult\n"+catCompare.rows.join('\n')+"\n").toUtf8());
    check(catCompare.values==6 && catCompare.within==6,
          QString("the widget-built catbody and fe/catbody.fe print the same volconst, energy, volume and pressure at load "
                  "and after u, r, g 5, r, g 5 in the CLI: %1/%2 within 1e-12 (%3 identical, worst %4; catbody-values.txt)")
              .arg(catCompare.within).arg(catCompare.values).arg(catCompare.identical).arg(catCompare.worst,0,'g',3));

    // ---- 4. kept-text patches, the manual, JSON and the corpus ------------------------------
    {
        document.openSource(catbody,root.filePath("fe/catbody.fe"),&why);
        shell.renderAuthor();
        selectRows(shell.authorBodyTable,{0});
        keyword->setCurrentText("volconst"); valueText->setText("2*pi*rmax^2*zmax*1");
        click(setValue);
        auto expected=catbody; expected.replace("volconst 2*pi*rmax^2*zmax ","volconst 2*pi*rmax^2*zmax*1 ");
        const bool edited=document.source()==expected;
        keyword->setCurrentText("pressure"); valueText->setText("1");
        click(setValue);
        const bool refused=status->text().contains("1203") && document.model().bodies.value(0).pressure.isEmpty();
        click(shell.findChild<QPushButton *>("authorUndo"));
        check(edited && refused && document.source()==catbody,
              "kept text: a volconst edit changes only its bytes, pressure next to a target volume is refused with "
              "error 1203, and Undo restores fe/catbody.fe byte for byte");
        document.openSource(phelanc,root.filePath("fe/phelanc.fe"),&why);
        shell.renderAuthor();
        selectRows(shell.authorFacetTable,{0});
        keyword->setCurrentText("backcolor"); chooseColor("4");
        const auto before=document.source();
        keyword->setCurrentText("tag"); valueText->setText("7");
        click(setValue);
        const bool tagged=QString::fromUtf8(document.source()).contains("\n1 1 2 5 11 25 color 1 backcolor 4 tag 7");
        click(clearValue);
        check(tagged && document.source()==before,
              "kept text: tag 7 is added to facet 1 after its colors, and Clear removes exactly those bytes");
    }
    const auto manualUrl=QUrl(valueManual->property("manualUrl").toString());
    const auto manual=QString::fromLatin1(readPath("doc/datafile.htm"));
    check(manualUrl.isLocalFile() && QFileInfo(manualUrl.toLocalFile()).fileName()=="datafile.htm" &&
          manualUrl.fragment()=="faces section" && QFileInfo::exists(manualUrl.toLocalFile()) &&
          manual.contains("<a name=\"faces section\">") && manual.contains("<a name=\"bodies section\">") &&
          manual.contains("<a name=\"edges section\">") && manual.contains("<a name=\"vertices section\">"),
          "the Element values manual button reaches doc/datafile.htm#faces section (the vertices, edges, faces and "
          "bodies section anchors are present)");
    {
        auto json=SourceDocument::importRoot(readPath("fe/cube.fe"),root.filePath("fe/cube.fe")).document();
        if(!json.facets.isEmpty()) {
            json.facets[0].properties.color="red"; json.facets[0].properties.backColor="3";
            json.facets[0].properties.density="TT + 1"; json.facets[0].properties.tag="2";
        }
        if(!json.edges.isEmpty()) json.edges[0].properties.original="9";
        if(!json.bodies.isEmpty()) { json.bodies[0].volconst="0.5"; json.bodies[0].original="3"; }
        QList<Diagnostic> ignored;
        const auto back=ModelDocument::deserialize(json.serialize(),&ignored);
        check(back && back->toJson()==json.toJson() && back->emitCanonical().source==json.emitCanonical().source &&
              QString::fromUtf8(json.emitCanonical().source).contains("color red  backcolor 3  density TT + 1  tag 2"),
              "the author JSON keeps the element values (additive fields) and the emission writes them after the flags");
    }
    {
        QStringList rows{"file,valid,values,value_regions,element_row_regions,element_qualifier_regions"};
        int regions=0,rowRegions=0,values=0,files=0;
        QStringList remainder;
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) {
            const auto bytes=readPath("fe/"+name);
            const auto imported=SourceDocument::importRoot(bytes,root.filePath("fe/"+name));
            const auto &d=imported.document();
            int fileValues=0,qualifiers=0;
            auto countProperties=[&](const ElementProperties &p) {
                for(const auto *v: {&p.color,&p.frontColor,&p.backColor,&p.density,&p.tag,&p.original}) fileValues+=!v->isEmpty();
            };
            for(const auto &v: d.vertices) countProperties(v.properties);
            for(const auto &e: d.edges) countProperties(e.properties);
            for(const auto &f: d.facets) countProperties(f.properties);
            for(const auto &b: d.bodies)
                fileValues+=!b.pressure.isEmpty()+!b.volconst.isEmpty()+!b.original.isEmpty()+bool(b.density);
            for(const auto &r: imported.opaqueRegions()) if(r.coverageId=="data.element_qualifiers") {
                ++qualifiers;
                remainder<<name+": "+QString::fromUtf8(bytes.mid(r.source.byteBegin,r.source.byteEnd-r.source.byteBegin)).simplified();
            }
            const int fileRegions=valueRegions(imported,bytes).size(),fileRowRegions=valueRows(imported);
            regions+=fileRegions; rowRegions+=fileRowRegions; values+=fileValues; ++files;
            rows<<QString("%1,%2,%3,%4,%5,%6").arg(name).arg(imported.currentTextValid()).arg(fileValues)
                      .arg(fileRegions).arg(fileRowRegions).arg(qualifiers);
        }
        writePath(evidence("corpus-values.csv"),(rows.join('\n')+"\n").toUtf8());
        writePath(evidence("element-qualifiers-remainder.txt"),(remainder.join('\n')+"\n").toUtf8());
        check(regions==0 && rowRegions==0 && values>0,
              QString("the %1 sample datafiles hold no source-only region of data.vertices, data.edges, data.facets or "
                      "data.bodies and no source-only element value (%2 typed values; corpus-values.csv); the %3 "
                      "data.element_qualifiers regions left are flags (element-qualifiers-remainder.txt, card 21l)")
                  .arg(files).arg(values).arg(remainder.size()));
    }

    shell.authorDock->raise();
    QTest::qWait(100);
    check(shell.authorDock->grab().save(evidence("21k-element-values.png")),"Author dock screenshot saved as evidence");
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

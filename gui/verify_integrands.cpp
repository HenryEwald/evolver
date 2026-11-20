// 21j gate: constraint and boundary energy and content integrands.
//
// Through the real Constraints and boundaries dock, Author dock and
// Expression builder, the active engine, a separate real engine and the plain
// CLI (bin/evolver.exe -p1):
//   1. what the engine reads, refuses or silently ignores in an integrand is
//      measured live on the CLI (component counts, order, spellings,
//      content_rank, partner_hitting, a boundary parameter, an equation) and
//      the author document accepts exactly the forms the engine integrates;
//   2. fe/mound.fe is built from an empty document with widget gestures only
//      (parameter, constraint, e1..e3 from the builder, vertices, edges,
//      facets, the open body on the constraint); its generated source runs in
//      the active engine and fe/mound.fe in a separate engine with the same
//      commands, and energies, volumes and constraint residuals agree;
//   3. fe/mound.fe, qmound, tankex and column import with no source-only
//      region of the rows; each integrand is re-spelled through the dock as
//      the builder's canonical tree, only integrand bytes change, and the
//      patched file runs in the CLI like the handwritten one;
//   4. kept text takes whole energy/content blocks and content_rank as
//      preserving patches, and Undo restores the bytes;
//   5. the body rule: rims on a constraint or boundary with content are
//      closed by it; only rims without content are named open;
//   6. the dock's Manual button reaches the datafile manual's declaration
//      sections; the sample datafiles hold no source-only region of the rows.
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
#include <QtTest/QTest>
#include <cmath>

using namespace Authoring;
using namespace Authoring::Expressions;

namespace {

// The body of the probe datafiles: fe/mound.fe's drop without its table.
const char *probeBody=
    "vertices\n"
    "1   0.0  0.0 0.0  constraint 1\n2   1.0  0.0 0.0  constraint 1\n"
    "3   1.0  1.0 0.0  constraint 1\n4   0.0  1.0 0.0  constraint 1\n"
    "5   0.0  0.0 1.0\n6   1.0  0.0 1.0\n7   1.0  1.0 1.0\n8   0.0  1.0 1.0\n"
    "edges\n"
    "1   1 2    constraint 1\n2   2 3    constraint 1\n3   3 4    constraint 1\n4   4 1    constraint 1\n"
    "5   5 6\n6   6 7\n7   7 8\n8   8 5\n9   1 5\n10  2 6\n11  3 7\n12  4 8\n"
    "faces\n"
    "1   1 10 -5  -9\n2   2 11 -6 -10\n3   3 12 -7 -11\n4   4  9 -8 -12\n5   5  6  7   8\n"
    "bodies\n"
    "1   1 2 3 4 5   volume 1\n";

// One probe: a declaration block, whether the author document should accept
// it, what the CLI prints for it, and what the refusal names.
struct Probe {
    QString name;
    QString base;        // "drop" (probeBody), "column" or "slide"
    QString block;       // declaration text replacing the base's
    bool accept=false;
    QStringList engine;  // substrings the CLI output contains
    QString refusal;     // substring of the author document's refusal
    QString note;
};

// Lines that start with `21j `, prompts removed, as label -> value.
QMap<QString,QString> marked(const QByteArray &bytes)
{
    QMap<QString,QString> values;
    for(auto line: QString::fromUtf8(bytes).replace("\r\n","\n").split('\n')) {
        line=line.trimmed();
        for(const auto &prompt: {QStringLiteral("Enter command:"),QStringLiteral("more>")})
            while(line.startsWith(prompt)) line=line.mid(prompt.size()).trimmed();
        const auto m=QRegularExpression("^21j (\\S+ \\S+) (\\S+)$").match(line);
        if(m.hasMatch()) values.insert(m.captured(1),m.captured(2));
    }
    return values;
}

bool hasOpaqueNode(const Expr &e)
{
    if(e.kind==Kind::Opaque) return true;
    for(const auto &c: e.children) if(hasOpaqueNode(c)) return true;
    return false;
}

}

int verifyIntegrands(Shell &shell,Engine &active,const QString &engineExecutable,const QString &directory)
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
    // The engine's %.17g text, compared exactly and within a relative 1e-12.
    struct Compare { int values=0,identical=0,within=0; double worst=0; QStringList rows; };
    auto compare=[&](const QMap<QString,QString> &generated,const QMap<QString,QString> &handwritten) {
        Compare c;
        for(auto it=handwritten.cbegin();it!=handwritten.cend();++it) {
            const auto g=generated.value(it.key());
            ++c.values;
            const double a=g.toDouble(),b=it.value().toDouble();
            const bool residual=it.key().endsWith("residual");
            const double difference=residual?std::fabs(a):std::fabs(a-b)/qMax(1e-300,std::fabs(b));
            const bool ok=residual?(std::fabs(a)<1e-12 && std::fabs(b)<1e-12):difference<1e-12;
            c.identical+=g==it.value(); c.within+=ok && !g.isEmpty();
            if(!g.isEmpty()) c.worst=qMax(c.worst,residual?qMax(std::fabs(a),std::fabs(b)):difference);
            c.rows<<it.key()+"\t"+g+"\t"+it.value()+"\t"+(g==it.value()?"identical":ok?"within 1e-12":"DIFFERENT");
        }
        return c;
    };

    // ---- 0. prerequisite and the active simulation ------------------------------------------
    check(readPath("planning/gui/validation/21i-references/checks.txt").contains("RESULT PASS"),
          "prerequisite: the 21i gate evidence records RESULT PASS");
    check(wait([&] { return active.ready && active.haveState; }),"active simulation reaches a ready boundary");

    // ---- 1. the engine's integrand rules, measured live, against the author document ---------
    const auto columnBytes=readPath("fe/column.fe");
    const auto column=QString::fromUtf8(columnBytes.left(columnBytes.indexOf("\nread"))).replace("\r\n","\n")+"\n";
    const auto slideBytes=readPath("fe/slidestr.fe");
    const auto slide=QString::fromUtf8(slideBytes.left(slideBytes.indexOf("\nread"))).replace("\r\n","\n")+"\n";
    const QString moundEnergy="energy:\ne1: -(-cos(angle*pi/180)*y)\ne2: 0\ne3: 0";
    const QString columnHead="BOUNDARY 1  PARAMETERS 1";
    const QString slideContent="content:\nc1: log(x)*SHARP - STEEP*x    // note this is indefinite integral of y";
    const QVector<Probe> probes={
        {"none","drop","constraint 1\nformula: x3 = 0",true,{},{},"no integrand: the reference energy"},
        {"base","drop","constraint 1\nformula: x3 = 0\n"+moundEnergy,true,{"E1: -(-cos(angle*pi/180)*y)"},{},""},
        {"nocolon","drop","constraint 1\nformula: x3 = 0\nENERGY\nE1 -(-cos(angle*pi/180)*y)\nE2 0\nE3: 0",true,
         {"E1: -(-cos(angle*pi/180)*y)"},{},"keyword and components in capitals, no colon"},
        {"sameline","drop","constraint 1\nformula: x3 = 0\nenergy: e1: -(-cos(angle*pi/180)*y)\ne2: 0\ne3: 0",true,
         {"E1: -(-cos(angle*pi/180)*y)"},{},"e1 on the keyword line"},
        {"cfirst","drop","constraint 1\nformula: x3 = 0\ncontent:\nc1: 0\nc2: 0\nc3: 0\nenergy:\ne1: y\ne2: 0\ne3: 0",true,
         {"CONTENT","E1: y"},{},"content before energy"},
        {"rank","drop","constraint 1 content_rank 2\nformula: x3 = 0\ncontent:\nc1: 0\nc2: 0\nc3: 0",true,
         {"content_rank 2"},{},""},
        {"rankline","drop","constraint 1\ncontent_rank 2\nformula: x3 = 0",true,{"content_rank 2"},{},
         "content_rank on the line after the header"},
        {"rank15","drop","constraint 1 content_rank 1.5\nformula: x3 = 0",true,{"content_rank 1"},{},
         "accepted with a truncation warning"},
        {"rankx","drop","constraint 1 content_rank x\nformula: x3 = 0",false,{"syntax error"},"content_rank",""},
        {"c2","drop","constraint 1\nformula: x3 = 0\ncontent:\nc1: 0\nc2: 0",false,{"1696"},"1696",""},
        {"e0","drop","constraint 1\nformula: x3 = 0\nenergy:",false,{"3228"},"3228",""},
        {"c4","drop","constraint 1\nformula: x3 = 0\ncontent:\nc1: 0\nc2: 0\nc3: 0\nc4: 0",false,{"1106"},"1106",""},
        {"e7","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y\ne2: 0\ne3: 0\ne4: 0\ne5: 0\ne6: 0\ne7: 0",false,
         {"1106"},"1106",""},
        {"e1only","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y",false,{"1139"},"1139","ignored"},
        {"e4","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y\ne2: 0\ne3: 0\ne4: 0",false,{"1139"},"1139","ignored"},
        {"e3c1","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y\ne2: 0\ne3: 0\ncontent:\nc1: 0",false,
         {"1695","1253"},"1695","null expressions"},
        {"e2c3","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y\ne2: 0\ncontent:\nc1: 0\nc2: 0\nc3: 0",false,
         {"1695","1139"},"1695",""},
        {"order","drop","constraint 1\nformula: x3 = 0\nenergy:\ne2: 0\ne1: y\ne3: 0",false,{"1325"},"out of order",""},
        {"twice","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y\ne2: 0\ne3: 0\nenergy:\ne1: 2*y\ne2: 0\ne3: 0",false,
         {"E1: 2*y"},"second energy","the engine keeps the last block"},
        {"ep","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: p1\ne2: 0\ne3: 0",false,{"E1: P1"},
         "boundary parameter","read silently as P1"},
        {"eeq","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: y = 0\ne2: 0\ne3: 0",false,{"E1: y\n"},"equation",
         "read silently as y"},
        {"ex4","drop","constraint 1\nformula: x3 = 0\nenergy:\ne1: x4\ne2: 0\ne3: 0",false,{"1447"},"only 3 coordinates",""},
        {"column","column",columnHead,true,{"E2: 980*(ZH)^2/2*x","C2: ZH*x"},{},"fe/column.fe without its read section"},
        {"bph","column","BOUNDARY 1  PARAMETERS 1 convex partner_hitting content_rank 3",true,
         {"PARTNER_HITTING","content_rank 3"},{},""},
        {"bflag","column","BOUNDARY 1  PARAMETERS 1\ncontent_rank 3",true,{"content_rank 3"},{},"on the next line"},
        {"bflag2","column","BOUNDARY 1  partner_hitting PARAMETERS 1",false,{"1672"},"",
         "flags before PARAMETERS: not read as a boundary"},
        {"bc2","column",columnHead+"__drop c3",false,{"1449"},"1381",""},
        {"bep","column",columnHead+"__e1 p1",false,{"E1: P1"},"boundary parameter","read silently"},
        {"bcontent1","column",columnHead+"__content1",false,{"1253"},"1381","null expressions"},
        {"brx","column","BOUNDARY 1  PARAMETERS 1 content_rank p1",false,{"1325"},"content_rank",""},
        {"slide","slide",slideContent,true,{"CONTENT"},{},"fe/slidestr.fe, a string"},
        {"slidec2","slide","content:\nc1: log(x)*SHARP - STEEP*x\nc2: 0",false,{},"string model",
         "the content is not integrated, so the area differs from slide"},
    };
    QMap<QString,QString> probeEnergy;
    int probeAgree=0;
    QStringList probeTable,probeDiffer;
    for(const auto &p: probes) {
        QString text;
        if(p.base=="drop") text="parameter angle = 45\n"+p.block+"\n\n"+QString::fromLatin1(probeBody);
        else if(p.base=="slide") text=QString(slide).replace(slideContent,p.block);
        else {
            text=column;
            const auto marker=p.block.indexOf("__");
            const auto head=marker<0?p.block:p.block.left(marker),edit=marker<0?QString():p.block.mid(marker+2);
            text.replace(columnHead,head);
            if(edit=="drop c3") text.replace("c3: 0\nENERGY","ENERGY");
            if(edit=="e1 p1") text.replace("e1: 0","e1: p1");
            if(edit=="content1") text.replace("c2: ZH*x\nc3: 0\n","");
        }
        const auto path=evidence("probes/"+p.name+".fe");
        writePath(path,text.toUtf8());
        const auto out=QString::fromUtf8(cliOn("probe-"+p.name,path,{p.base=="column"?"list boundary 1":"list constraint 1","g 5",
            "printf \"21j probe energy %.17g\\n\", total_energy"})).replace("\r\n","\n");
        const auto energy=marked(out.toUtf8()).value("probe energy");
        probeEnergy.insert(p.name,energy);
        bool engineOk=true;
        for(const auto &s: p.engine) engineOk&=out.contains(s);
        const auto imported=SourceDocument::importRoot(text.toUtf8(),path);
        QStringList errors;
        for(const auto &d: imported.diagnostics()) errors<<d.message;
        for(const auto &d: imported.document().validate()) if(d.severity==Diagnostic::Error) errors<<d.message;
        bool opaque=false;
        for(const auto &r: imported.opaqueRegions())
            opaque|=r.coverageId=="data.constraints" || r.coverageId=="data.boundaries";
        const bool accepted=imported.currentTextValid() && !ModelDocument::hasErrors(imported.document().validate()) && !opaque;
        const bool refusalOk=p.accept || p.refusal.isEmpty() || errors.join(" | ").contains(p.refusal);
        const bool ok=engineOk && accepted==p.accept && refusalOk;
        probeAgree+=ok;
        probeTable<<p.name+"\tauthor "+(accepted?"accepts":"refuses")+"\tengine "+(engineOk?"as measured":"DIFFERENT")+
                    "\tenergy "+energy+"\t"+p.note+"\t"+(errors.isEmpty()?(opaque?QString("source-only region"):QString()):
                                                           errors.first().left(160));
        if(!ok) probeDiffer<<p.name;
    }
    writePath(evidence("probes.txt"),("probe\tauthor\tengine\tenergy after g 5\tnote\tfirst refusal\n"+
                                      probeTable.join('\n')+"\n").toUtf8());
    check(probeAgree==probes.size(),
          QString("the author document accepts exactly the integrand forms the engine integrates: %1/%2 probes, measured "
                  "live on the CLI (probes.txt, cli/probe-*.txt)%3").arg(probeAgree).arg(probes.size())
              .arg(probeDiffer.isEmpty()?QString():"; differ: "+probeDiffer.join(" ")));
    check(!probeEnergy.value("base").isEmpty() && probeEnergy.value("base")!=probeEnergy.value("none") &&
          probeEnergy.value("nocolon")==probeEnergy.value("base") && probeEnergy.value("sameline")==probeEnergy.value("base"),
          "the capitalized, colon-less and same-line spellings integrate the same energy as e1: on its own line ("+
          probeEnergy.value("base")+"; without the integrand "+probeEnergy.value("none")+")");
    check(!probeEnergy.value("none").isEmpty() && probeEnergy.value("e1only")==probeEnergy.value("none") &&
          probeEnergy.value("e4")==probeEnergy.value("none"),
          "an energy of 1 or 4 components in R^3 is silently ignored by the engine (energy equals the no-integrand "
          "energy), which is why the author document refuses it");

    // ---- 2. fe/mound.fe built visually --------------------------------------------------------
    shell.setAuthorMode(true);
    auto *panel=shell.declarationPanel;
    auto *builder=shell.expressionPanel;
    check(panel && builder && shell.declarationDock && panel->setIntegrands && panel->hasEnergy,
          "the Constraints and boundaries dock has the integrand group");
    shell.declarationDock->raise();
    QTest::qWait(100);
    auto &document=*shell.authorDocument;
    shell.findChild<QComboBox *>("authorRepresentation")->setCurrentText("soapfilm");
    shell.findChild<QSpinBox *>("authorDimension")->setValue(3);
    click(shell.findChild<QPushButton *>("authorNewEmpty"));
    panel->parameterName->setText("angle"); panel->parameterValue->setText("90");
    click(panel->setParameter);
    auto pickKey=[&](const QString &key) {
        builder->filter->setText(key.section(':',1));
        for(int i=0;i<builder->picker->count();++i)
            if(builder->picker->item(i)->data(Qt::UserRole+2).toString()==key) {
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
    auto fresh=[&](int context) {
        builder->builder.reset(hole()); builder->contextChoice->setCurrentIndex(context); builder->refresh();
    };
    // Constraint 1: z = 0, built in the builder.
    fresh(2);
    bool gestures=pickKey("attribute:z");
    combine("="); literal("0");
    click(panel->constraintFromBuilder);
    panel->constraintLabel->clear();
    click(panel->addConstraint);
    check(gestures && document.model().constraints.size()==1 && document.model().constraints[0].formula=="z = 0",
          "constraint 1 z = 0 built in the builder and declared: "+document.model().constraints.value(0).formula);
    const auto c1=document.model().constraints.value(0).authorId;
    panel->selectDeclaration(c1); QTest::qWait(20);
    check(panel->energyEdits.size()==3 && panel->integrandComponent->count()==6 &&
          panel->integrandTarget->text().contains("constraint 1") && panel->integrandTarget->text().contains("3 component"),
          "selecting constraint 1 offers e1..e3 and c1..c3 and states the model's 3 components: "+
          panel->integrandTarget->text());
    // e1 = -((-cos(angle*pi/180))*y), fe/mound.fe's -(WALLT*y) without the macro.
    fresh(4);
    gestures=pickKey("symbol:angle");
    combine("*"); gestures&=pickKey("constant:pi");
    selectRoot(); combine("/"); literal("180");
    selectRoot(); gestures&=pickKey("function:cos");
    gestures&=pickKey("unary:-");
    combine("*"); gestures&=pickKey("attribute:y");
    selectRoot(); gestures&=pickKey("unary:-");
    const auto e1Text=builder->builder.source();
    const bool e1Clean=builder->diagnostics().isEmpty();
    panel->integrandComponent->setCurrentIndex(0); click(panel->integrandFromBuilder);
    for(int k: {1,2}) {
        fresh(4); literal("0");
        panel->integrandComponent->setCurrentIndex(k); click(panel->integrandFromBuilder);
    }
    click(panel->setIntegrands);
    const auto &built=document.model().constraints.value(0).integrands;
    check(gestures && e1Clean && built.energy.size()==3 && built.energy[0]==e1Text && built.energy[1]=="0" &&
          built.energy[2]=="0" && built.content.isEmpty(),
          "e1 = "+e1Text+", e2 = 0, e3 = 0 built in the builder (picker, operators, literals) and set as constraint 1's "
          "energy integrand in one Author entry");
    check(panel->integrandDomain->text().contains("added to the total energy") &&
          panel->constraintTable->item(0,2)->text().contains("energy e1..e3"),
          "the dock states what the integrand adds and where: "+panel->integrandDomain->text());
    // Refusals before any engine: the rules of section 1 through the widgets.
    const int historyBefore=document.historySize();
    auto refused=[&](const QVector<QString> &energy,const QString &rank,const QString &needle) {
        panel->hasEnergy->setChecked(!energy.isEmpty());
        for(int k=0;k<panel->energyEdits.size();++k) panel->energyEdits[k]->setText(energy.value(k));
        panel->contentRank->setText(rank);
        click(panel->setIntegrands);
        const bool ok=panel->status->text().startsWith("Refused") && panel->status->text().contains(needle);
        return ok;
    };
    const bool refusals=refused({"y","0",""},"","is empty") && refused({"p1","0","0"},"","boundary parameter") &&
                        refused({"y = 0","0","0"},"","equation") && refused({"x4","0","0"},"","only 3 coordinates") &&
                        refused({"y +","0","0"},"","does not parse") && refused({"y","0","0"},"x","content_rank");
    check(refusals && document.historySize()==historyBefore,
          "an empty component, p1, an equation, x4, a syntax error and a coordinate content_rank are refused in the "
          "dock with no Author entry");
    panel->selectDeclaration(c1); QTest::qWait(20);   // reload the stored integrand

    // Vertices, edges, facets and the open body, as in fe/mound.fe.
    auto *coordinates=shell.findChild<QLineEdit *>("authorCoordinates");
    auto *place=shell.findChild<QPushButton *>("authorPlaceVertex");
    for(const auto &point: {"0.0, 0.0, 0.0","1.0, 0.0, 0.0","1.0, 1.0, 0.0","0.0, 1.0, 0.0",
                            "0.0, 0.0, 1.0","1.0, 0.0, 1.0","1.0, 1.0, 1.0","0.0, 1.0, 1.0"}) {
        coordinates->setText(point); click(place);
    }
    auto *vertices=shell.authorVertexTable,*edgesTable=shell.authorEdgeTable,*facetsTable=shell.authorFacetTable;
    auto clearAll=[&] {
        for(auto table:{vertices,edgesTable,facetsTable,shell.authorBodyTable}) table->clearSelection();
        QTest::qWait(10);
    };
    auto selectRows=[&](QTableWidget *table,const QVector<int> &rows) {
        clearAll();
        for(int row: rows)
            table->selectionModel()->select(table->model()->index(row,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
        QTest::qWait(10);
    };
    auto connectRows=[&](int tail,int head) {
        {
            QSignalBlocker blocked(vertices);
            vertices->clearSelection();
            vertices->selectionModel()->select(vertices->model()->index(tail,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
            vertices->selectionModel()->select(vertices->model()->index(head,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
        }
        click(shell.findChild<QPushButton *>("authorConnect"));
    };
    for(const auto &pair: QVector<QPair<int,int>>{{0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}})
        connectRows(pair.first,pair.second);
    selectRows(vertices,{0,1,2,3});
    panel->assignConstraint->setCurrentIndex(panel->assignConstraint->findData(c1)); click(panel->putOnConstraint);
    selectRows(edgesTable,{0,1,2,3});
    click(panel->putOnConstraint);
    for(const auto &rows: QVector<QVector<int>>{{0,9,4,8},{1,10,5,9},{2,11,6,10},{3,8,7,11},{4,5,6,7}}) {
        selectRows(edgesTable,rows);
        click(shell.findChild<QPushButton *>("authorMakeFacet"));
    }
    selectRows(facetsTable,{0,1,2,3,4});
    shell.findChild<QLineEdit *>("authorBodyVolume")->setText("1");
    click(shell.findChild<QPushButton *>("authorMakeBody"));
    clearAll();
    const auto emitted=QString::fromUtf8(document.source());
    const auto &model=document.model();
    check(model.vertices.size()==8 && model.edges.size()==12 && model.facets.size()==5 && model.bodies.size()==1 &&
          emitted.contains("\n1  1  10  -5  -9") && emitted.contains("\n4  4  9  -8  -12") &&
          emitted.contains("\n5  5  6  7  8") && emitted.contains("\n1  1  2  3  4  5  volume 1"),
          "8 vertices, 12 edges, 5 oriented facets and body 1 1 2 3 4 5 volume 1 built with the Author widgets, as "
          "fe/mound.fe lists them");
    QStringList warnings; bool errors=false;
    for(const auto &d: model.validate()) {
        if(d.severity==Diagnostic::Error) errors=true;
        else warnings<<d.code+": "+d.message;
    }
    check(!errors && warnings.size()==1 && warnings[0].startsWith("open_body") && warnings[0].contains("1, 2, 3, 4") &&
          document.report().valid,
          "Make body accepts the drop open on constraint 1; the model is valid and its one warning names rims 1-4, "
          "which no content integral closes (the plane z = 0 adds no volume): "+warnings.value(0).left(140));
    const auto generatedPath=evidence("mound-visual.fe");
    writePath(generatedPath,document.source());
    const auto reimported=SourceDocument::importRoot(document.source(),generatedPath);
    check(reimported.currentTextValid() && reimported.opaqueRegions().isEmpty() &&
          reimported.document().constraints.value(0).integrands==built,
          "the generated source re-imports with the same integrand and no source-only region");

    // The generated model in the active engine (Apply) and fe/mound.fe in a
    // separate engine, with the same commands.
    const QStringList moundScript={
        "printf \"21j load energy %.17g\\n\", total_energy",
        "printf \"21j load volume %.17g\\n\", body[1].volume",
        "g 10", "r", "g 10",
        "printf \"21j g10 energy %.17g\\n\", total_energy",
        "printf \"21j g10 volume %.17g\\n\", body[1].volume",
        "printf \"21j g10 residual %.17g\\n\", max(vertex where on_constraint 1, abs(z))",
        "angle := 45", "recalc", "g 20",
        "printf \"21j a45 energy %.17g\\n\", total_energy",
        "printf \"21j a45 volume %.17g\\n\", body[1].volume",
        "printf \"21j a45 residual %.17g\\n\", max(vertex where on_constraint 1, abs(z))",
        "angle := 30", "recalc", "g 20",
        "printf \"21j a30 energy %.17g\\n\", total_energy",
        "printf \"21j a30 volume %.17g\\n\", body[1].volume",
        "printf \"21j a30 residual %.17g\\n\", max(vertex where on_constraint 1, abs(z))"};
    const auto generation=active.stateGeneration;
    click(shell.findChild<QPushButton *>("authorApply"));
    check(wait([&] { return shell.authorValidation==nullptr && active.stateGeneration>generation &&
                            active.ready && active.haveState; }) && document.appliedMatchesDocument(),
          "Apply loads the visually built model into the active simulation");
    Engine probe(nullptr);
    probe.options={"-p1"};
    probe.launch(engineExecutable,root.filePath("fe/mound.fe"),root.absolutePath());
    check(wait([&] { return (probe.ready && probe.haveState) || probe.failed || probe.finished; }) &&
          probe.ready && !probe.failed,"a separate real engine loads fe/mound.fe");
    auto run=[&](Engine &engine,bool viaShell) {
        int sent=0;
        for(const auto &command: moundScript) {
            if(!(viaShell?shell.dispatch(command,"21j integrands"):engine.submit(command))) break;
            ++sent;
            QTest::qWait(1);
            if(!wait([&] { return (engine.ready && !engine.busy()) || engine.failed || engine.finished; })) break;
        }
        return sent;
    };
    const int sentGenerated=run(active,true),sentHand=run(probe,false);
    wait([&] { return marked(active.stdoutBytes).size()>=11 && marked(probe.stdoutBytes).size()>=11; },20000);
    const auto engineCompare=compare(marked(active.stdoutBytes),marked(probe.stdoutBytes));
    writePath(evidence("mound-engines.txt"),("value\tgenerated (active engine)\tfe/mound.fe (separate engine)\tresult\n"+
                                             engineCompare.rows.join('\n')+"\n").toUtf8());
    check(sentGenerated==moundScript.size() && sentHand==moundScript.size() && engineCompare.values==11 &&
          engineCompare.within==11,
          QString("the visually built mound and fe/mound.fe print the same energy, volume and constraint residual at "
                  "angle 90, 45 and 30 in two real engines: %1/%2 within 1e-12 (%3 identical, worst relative difference or "
                  "residual %4; mound-engines.txt)").arg(engineCompare.within).arg(engineCompare.values)
              .arg(engineCompare.identical).arg(engineCompare.worst,0,'g',3));
    const auto a45=marked(probe.stdoutBytes).value("a45 energy"),a90=marked(probe.stdoutBytes).value("g10 energy");
    log<<"mound energies: angle 90 "<<a90<<", 45 "<<a45<<", 30 "<<marked(probe.stdoutBytes).value("a30 energy")<<'\n';
    probe.stop();
    wait([&] { return probe.finished; },10000);

    // ---- 3. the four datafiles: import, re-spell through the dock, run -----------------------
    struct Fixture { QString file; QStringList script; };
    const QStringList common={"g 10","r","g 10","printf \"21j g10 energy %.17g\\n\", total_energy"};
    const QVector<Fixture> fixtures={
        {"mound.fe",common+QStringList{"printf \"21j g10 volume %.17g\\n\", body[1].volume",
            "printf \"21j g10 residual %.17g\\n\", max(vertex where on_constraint 1, abs(z))",
            "angle := 45","recalc","g 20","printf \"21j a45 energy %.17g\\n\", total_energy"}},
        {"qmound.fe",common+QStringList{"printf \"21j g10 vol %.17g\\n\", vol.value",
            "printf \"21j g10 residual %.17g\\n\", max(vertex where on_constraint 1, abs(z))"}},
        {"tankex.fe",common+QStringList{"printf \"21j g10 volume %.17g\\n\", body[1].volume",
            "printf \"21j g10 residual %.17g\\n\", max(vertex where on_constraint 1, abs(y))",
            "printf \"21j g10 wall %.17g\\n\", max(vertex where on_constraint 2, abs(x^2+z^2-1))"}},
        {"column.fe",common+QStringList{"printf \"21j g10 volume %.17g\\n\", body[1].volume"}}};
    int fixturesOk=0;
    QStringList fixtureRows;
    for(const auto &fixture: fixtures) {
        const auto path=root.filePath("fe/"+fixture.file);
        const auto original=readPath(path);
        QString why;
        const bool opened=document.openSource(original,path,&why);
        shell.renderAuthor();
        int opaqueRows=0,components=0,typed=0;
        for(const auto &r: document.sourceOnlyRegions())
            opaqueRows+=r.coverageId=="data.constraints" || r.coverageId=="data.boundaries";
        // Each declaration with integrands: its components re-spelled as the
        // builder's canonical tree, set through the dock.
        QVector<AuthorId> owners;
        for(const auto &c: document.model().constraints)
            if(!c.integrands.energy.isEmpty() || !c.integrands.content.isEmpty()) owners<<c.authorId;
        for(const auto &b: document.model().boundaries)
            if(!b.integrands.energy.isEmpty() || !b.integrands.content.isEmpty()) owners<<b.authorId;
        bool dockOk=true;
        Context integrand; integrand.where=Context::MethodIntegrand; integrand.allowUnknownSymbols=true;
        integrand.spaceDimension=document.model().settings.spaceDimension;
        for(const auto &owner: owners) {
            panel->selectDeclaration(owner); QTest::qWait(20);
            const auto *in=document.model().integrands(owner);
            bool changed=false;
            auto respell=[&](const QVector<QString> &list,const QVector<QLineEdit *> &edits) {
                for(int k=0;k<list.size() && k<edits.size();++k) {
                    ++components;
                    const auto parsed=parse(list[k],integrand);
                    if(!parsed.expr || hasOpaqueNode(*parsed.expr)) continue;
                    ++typed;
                    const auto canonical=emitSource(*parsed.expr);
                    changed|=canonical!=list[k];
                    edits[k]->setText(canonical);
                }
            };
            respell(in->energy,panel->energyEdits);
            respell(in->content,panel->contentEdits);
            if(changed) {
                click(panel->setIntegrands);
                dockOk&=panel->status->text().startsWith("Integrands set");
            }
        }
        const auto patched=document.source();
        const auto patchedPath=evidence(QString(fixture.file).replace(".fe","-respelled.fe"));
        writePath(patchedPath,patched);
        // Only integrand component lines may differ.
        const auto a=QString::fromUtf8(original).split('\n'),b=QString::fromUtf8(patched).split('\n');
        bool onlyIntegrands=a.size()==b.size();
        int changedLines=0;
        for(int i=0;onlyIntegrands && i<a.size();++i) if(a[i]!=b[i]) {
            ++changedLines;
            onlyIntegrands&=QRegularExpression("^\\s*(energy:?\\s+)?[eEcC][1-9]",QRegularExpression::CaseInsensitiveOption)
                                .match(a[i]).hasMatch();
        }
        const auto handOut=cliOn(fixture.file+"-handwritten",path,fixture.script);
        const auto patchedOut=cliOn(fixture.file+"-respelled",patchedPath,fixture.script);
        const auto c=compare(marked(patchedOut),marked(handOut));
        const bool ok=opened && opaqueRows==0 && components>0 && typed==components && dockOk && onlyIntegrands &&
                      c.values>=2 && c.within==c.values;
        fixturesOk+=ok;
        fixtureRows<<QString("%1: opened %2, source-only regions of the rows %3, components %4 typed %5, dock %6, "
                             "changed lines %7 (integrand lines only: %8), values %9 within 1e-12 %10 identical %11 "
                             "worst %12").arg(fixture.file).arg(opened).arg(opaqueRows).arg(components).arg(typed)
                         .arg(dockOk).arg(changedLines).arg(onlyIntegrands).arg(c.values).arg(c.within).arg(c.identical)
                         .arg(c.worst,0,'g',3);
        writePath(evidence(QString(fixture.file).replace(".fe","-values.txt")),
                  ("value\trespelled\thandwritten\tresult\n"+c.rows.join('\n')+"\n").toUtf8());
    }
    for(const auto &row: fixtureRows) log<<"fixture "<<row<<'\n';
    check(fixturesOk==fixtures.size(),
          QString("fe/mound.fe, qmound, tankex and column import with no source-only region of the rows, every integrand "
                  "component is a typed tree, the dock re-spells them changing only integrand lines, and the patched "
                  "files print the same energies, volumes and residuals in the CLI: %1/%2").arg(fixturesOk).arg(fixtures.size()));

    // ---- 4. whole blocks and content_rank in kept text ---------------------------------------
    {
        const auto path=root.filePath("fe/mound.fe");
        const auto original=readPath(path);
        QString why;
        document.openSource(original,path,&why);
        shell.renderAuthor();
        const auto id=document.model().constraints.value(0).authorId;
        panel->selectDeclaration(id); QTest::qWait(20);
        // Add a content block.
        panel->hasContent->setChecked(true);
        for(auto *edit: panel->contentEdits) edit->setText("0");
        click(panel->setIntegrands);
        const auto added=document.source();
        const QByteArray newline=original.contains("\r\n")?"\r\n":"\n";
        auto expected=original;
        const auto e3=expected.indexOf("e3: 0");
        const auto e3End=expected.indexOf('\n',e3)+1;
        expected.insert(e3End,"  content:"+newline+"    c1: 0"+newline+"    c2: 0"+newline+"    c3: 0"+newline);
        check(document.textPreserved() && added==expected && document.model().constraints[0].integrands.content.size()==3,
              "a content block set in the dock is inserted after the last integrand line of constraint 1; every other "
              "byte of fe/mound.fe is kept");
        click(shell.findChild<QPushButton *>("authorUndo"));
        const bool undone=document.source()==original;
        // Remove the energy block.
        panel->selectDeclaration(id); QTest::qWait(20);
        panel->hasEnergy->setChecked(false);
        click(panel->setIntegrands);
        const auto removed=document.source();
        auto without=original;
        const auto from=without.indexOf("energy:  // for contact angle");
        const auto to=without.indexOf('\n',without.indexOf("e3: 0",from))+1;
        without.remove(from,to-from);
        check(undone && removed==without && document.model().constraints[0].integrands.energy.isEmpty(),
              "Undo restores the bytes; unsetting the energy removes exactly its four lines (the keyword line with its "
              "comment and e1..e3)");
        click(shell.findChild<QPushButton *>("authorUndo"));
        // content_rank on the header line.
        panel->selectDeclaration(id); QTest::qWait(20);
        panel->contentRank->setText("2");
        click(panel->setIntegrands);
        const auto ranked=document.source();
        auto rankExpected=original;
        rankExpected.replace("constraint 1   /* the table top */","constraint 1 content_rank 2   /* the table top */");
        check(ranked==rankExpected && document.model().constraints[0].integrands.contentRank=="2",
              "content_rank 2 is patched into the header line after the label; the comment stays");
        click(shell.findChild<QPushButton *>("authorUndo"));
        check(document.source()==original,"Undo restores fe/mound.fe byte for byte");
        // A component edit is a field patch of its bytes only.
        panel->selectDeclaration(id); QTest::qWait(20);
        panel->energyEdits[0]->setText("-(WALLT*y*1)");
        click(panel->setIntegrands);
        auto fieldExpected=original;
        fieldExpected.replace("e1: -(WALLT*y)","e1: -(WALLT*y*1)");
        check(document.source()==fieldExpected,"an e1 edit changes only its bytes (-(WALLT*y) to -(WALLT*y*1))");
        click(shell.findChild<QPushButton *>("authorUndo"));
    }

    // ---- 5. the body rule -------------------------------------------------------------------------
    {
        const auto tank=SourceDocument::importRoot(readPath("fe/tankex.fe"),root.filePath("fe/tankex.fe"));
        QString openWarning;
        for(const auto &d: tank.document().validate()) if(d.code=="open_body") openWarning=d.message;
        check(tank.currentTextValid() && openWarning.contains("edge(s) 1, 2, 3, 4 bound") &&
              openWarning.contains("closed by the content integral of constraint 2"),
              "fe/tankex.fe: rims 5-8 lie on constraint 2 and are closed by its content integral; only rims 1-4 on the "
              "flat base (no content) are named open: "+openWarning.left(160));
        auto closed=tank.document();
        closed.constraints[0].integrands.content={"0","0","0"};
        bool open=false, anyError=false;
        for(const auto &d: closed.validate()) { open|=d.code=="open_body"; anyError|=d.severity==Diagnostic::Error; }
        check(!open && !anyError,"with a content integrand on constraint 1 too, every rim is closed by content and "
              "the body has no open_body warning");
        const auto col=SourceDocument::importRoot(readPath("fe/column.fe"),root.filePath("fe/column.fe"));
        QString columnWarning;
        for(const auto &d: col.document().validate()) if(d.code=="open_body") columnWarning=d.message;
        check(col.currentTextValid() && columnWarning.contains("edge(s) 7, 8, 9, 10, 11, 12") &&
              columnWarning.contains("closed by the content integral of boundary 1"),
              "fe/column.fe: the top ring on boundary 1 is closed by its content integral (fixed edges included, "
              "src/calcforc.c); the bottom ring on boundary 2 at z = 0 is named open: "+columnWarning.left(160));
    }

    // ---- 6. manual, JSON and the corpus -------------------------------------------------------------
    {
        document.openSource(readPath("fe/column.fe"),root.filePath("fe/column.fe"),nullptr);
        shell.renderAuthor();
        const auto boundaryId=document.model().boundaries.value(0).authorId;
        panel->selectDeclaration(boundaryId); QTest::qWait(20);
        const auto boundaryUrl=QUrl(panel->integrandManual->property("manualUrl").toString());
        check(panel->partnerHitting->isEnabled() && panel->contentEdits.value(1) &&
              panel->contentEdits[1]->text()=="ZH*x" && panel->hasContent->isChecked(),
              "selecting fe/column.fe's boundary 1 loads c2 = ZH*x and enables partner_hitting");
        document.openSource(readPath("fe/mound.fe"),root.filePath("fe/mound.fe"),nullptr);
        shell.renderAuthor();
        panel->selectDeclaration(document.model().constraints.value(0).authorId); QTest::qWait(20);
        const auto constraintUrl=QUrl(panel->integrandManual->property("manualUrl").toString());
        const auto manual=QString::fromLatin1(readPath("doc/datafile.htm"));
        check(constraintUrl.isLocalFile() && QFileInfo(constraintUrl.toLocalFile()).fileName()=="datafile.htm" &&
              constraintUrl.fragment()=="constraint decl" && boundaryUrl.fragment()=="boundary decl" &&
              QFileInfo::exists(constraintUrl.toLocalFile()) && manual.contains("<a name=\"constraint decl\">") &&
              manual.contains("<a name=\"boundary decl\">") && !panel->partnerHitting->isEnabled(),
              "the Integrand manual button reaches doc/datafile.htm#constraint decl for a constraint and #boundary decl "
              "for a boundary (anchors present); partner_hitting is off for a constraint");
        auto json=document.model();
        json.boundaries.append(Boundary{newAuthorId(),"9",1,{"p1","0","0"},false,false,
                                        DeclarationIntegrands{{"0","y","0"},{"x","0","0"},"2"},true});
        QList<Diagnostic> ignored;
        const auto back=ModelDocument::deserialize(json.serialize(),&ignored);
        check(back && back->toJson()==json.toJson() && back->boundaries.last().partnerHitting &&
              back->boundaries.last().integrands.contentRank=="2" &&
              back->emitCanonical().source==json.emitCanonical().source,
              "the author JSON keeps energy, content, content_rank and partner_hitting (additive fields)");

        QStringList rows{"file,valid,constraints_with_integrands,boundaries_with_integrands,components,typed,"
                         "source_only_regions_of_rows"};
        int regions=0,componentsAll=0,typedAll=0,files=0,componentsV14=0;
        // Sample datafiles added after V14 (capillary channels); they must be
        // typed too, but are not part of V14's count.
        const QStringList afterV14{"channel-ellipse.fe","channel-stadium-sector.fe","channel-stadium.fe","ellipse-tube.fe"};
        for(const auto &name: QDir(root.filePath("fe")).entryList({"*.fe"},QDir::Files,QDir::Name)) {
            const auto imported=SourceDocument::importRoot(readPath("fe/"+name),root.filePath("fe/"+name));
            const auto &d=imported.document();
            int fileRegions=0,withC=0,withB=0,fileComponents=0,fileTyped=0;
            for(const auto &r: imported.opaqueRegions())
                fileRegions+=r.coverageId=="data.constraints" || r.coverageId=="data.boundaries";
            Context integrand; integrand.where=Context::MethodIntegrand; integrand.allowUnknownSymbols=true;
            integrand.spaceDimension=d.settings.spaceDimension;
            auto count=[&](const DeclarationIntegrands &in) {
                for(const auto &list: {in.energy,in.content}) for(const auto &text: list) {
                    ++fileComponents;
                    const auto parsed=parse(text,integrand);
                    fileTyped+=parsed.expr && !hasOpaqueNode(*parsed.expr);
                }
            };
            for(const auto &c: d.constraints) if(!c.integrands.energy.isEmpty() || !c.integrands.content.isEmpty()) { ++withC; count(c.integrands); }
            for(const auto &b: d.boundaries) if(!b.integrands.energy.isEmpty() || !b.integrands.content.isEmpty()) { ++withB; count(b.integrands); }
            regions+=fileRegions; componentsAll+=fileComponents; typedAll+=fileTyped; ++files;
            if(!afterV14.contains(name)) componentsV14+=fileComponents;
            rows<<QString("%1,%2,%3,%4,%5,%6,%7").arg(name).arg(imported.currentTextValid()).arg(withC).arg(withB)
                      .arg(fileComponents).arg(fileTyped).arg(fileRegions);
        }
        writePath(evidence("corpus-integrands.csv"),(rows.join('\n')+"\n").toUtf8());
        // V14 counted 46 source-only lines: 31 components and 15 energy/content
        // keyword lines (34 constraint lines in 6 files, 12 in fe/column.fe).
        check(regions==0 && componentsV14==31 && typedAll==componentsAll,
              QString("the %1 sample datafiles hold no source-only region of data.constraints or data.boundaries; the "
                      "%2 integrand components V14 counted as source-only lines (with their 15 keyword lines) and the "
                      "%3 of the later channel samples are all typed trees (corpus-integrands.csv)")
                  .arg(files).arg(componentsV14).arg(componentsAll-componentsV14));
        // The data.boundaries fixture (gui/authoring/fixtures.csv): fe/cat.fe.
        const auto cat=SourceDocument::importRoot(readPath("fe/cat.fe"),root.filePath("fe/cat.fe"));
        int catRegions=0,catParameterized=0;
        for(const auto &r: cat.opaqueRegions()) catRegions+=r.coverageId=="data.boundaries";
        for(const auto &v: cat.document().vertices) catParameterized+=!v.properties.boundary.isEmpty();
        const auto catOut=QString::fromUtf8(cliOn("cat-load","fe/cat.fe",{"list boundary 1","list boundary 2"}));
        check(cat.currentTextValid() && catRegions==0 && cat.document().boundaries.size()==2 && catParameterized==12 &&
              catOut.contains("BOUNDARY 1") && catOut.contains("BOUNDARY 2") && !catOut.contains("ERROR"),
              "fixture fe/cat.fe (data.boundaries): 2 boundaries and 12 parameterized vertices import with no "
              "source-only region, and the CLI loads and lists both boundaries");
    }

    shell.declarationDock->raise();
    QTest::qWait(100);
    check(shell.declarationDock->grab().save(evidence("21j-integrands.png")),"dock screenshot saved as evidence");
    shell.setAuthorMode(false);
    log<<"checks "<<count<<'\n'<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

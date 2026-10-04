// 21ar: captured geometry attributes in a real window.
#include "actions.h"
#include "authoring/expression.h"
#include "engine.h"
#include "expressions.h"
#include "shell.h"
#include "viewport.h"
#include <QAction>
#include <QDateTime>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}
int verifyGeometryQueries(Shell &shell,Engine &active,const QString &executable,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) { ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok; };
    auto save=[&](const QString &name,const QByteArray &bytes) {
        QFile f(out.filePath(name)); return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size();
    };
    auto wait=[&](auto condition) {
        QElapsedTimer t; t.start();
        while(!condition() && t.elapsed()<30000) QTest::qWait(20);
        return condition();
    };
    auto settle=[&](Engine &e) {
        return wait([&] { return e.ready && !e.busy() && e.inputContext().isEmpty(); }) &&
            (QTest::qWait(150),e.ready && !e.busy());
    };
    auto typed=[&](Engine &e,const QString &text) { return e.submit(text) && settle(e); };
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real Qt window exposed off desktop");
    check(shell.viewport->isValid(),"real GPU context");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    const QDir root(active.workingDirectory()); const auto cube=root.filePath("fe/cube.fe");
    Engine second(nullptr); second.options=active.options; second.launch(executable,cube,root.absolutePath());
    check(settle(second),"independent p1 engine ready");
    QStringList script,reports;
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    const QStringList ids={"mid_edge","mid_facet","midv","tetra_point","triple_point","axial_point","dihedral","sqcurve"};
    for(const auto &id : ids) {
        const auto spec=Actions::find("analysis."+id);
        check(spec && shell.findChild<QAction *>("action_analysis."+id),id+": registry action exists");
        check(shell.findChild<QPushButton *>("geometryQuery_"+id),id+": Geometry panel control exists");
        const QUrl manual(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),id+": local manual anchor exists");
    }
    check(both("load "+Actions::quoteString(cube)),"cube loaded identically");
    for(const auto &expression : QStringList{"vertex[1].mid_edge","vertex[1].mid_facet","edge[1].midv","vertex[1].tetra_point","vertex[1].triple_point","vertex[1].axial_point","edge[1].dihedral","vertex[1].sqcurve"}) {
        shell.expressionPanel->importText->setText(expression);
        shell.expressionPanel->importButton->click();
        const auto &node=shell.expressionPanel->builder.root();
        check(Authoring::Expressions::opaqueCoverage(node).isEmpty() && Authoring::Expressions::emitSource(node)==expression,expression+": demonstrated expression-builder node");
    }
    for(const auto &representation : QStringList{"soapfilm","string","simplex"}) {
        Authoring::Expressions::Context context; context.representation=representation;
        for(const auto &type : QStringList{"vertex","edge"}) {
            const auto expression=type+"[1].dihedral";
            const auto parsed=Authoring::Expressions::parse(expression,context);
            const bool expected=(representation=="soapfilm" && type=="edge") || (representation=="string" && type=="vertex");
            check((parsed.expr && !Authoring::Expressions::hasErrors(Authoring::Expressions::validate(*parsed.expr,context)))==expected,representation+" "+expression+": expression validation respects representation");
            if(expected) check(parsed.expr && Authoring::Expressions::emitSource(*parsed.expr)==expression,expression+": exact expression node emission");
        }
    }
    auto select=[&](int type,int ordinal,bool inverted=false) {
        check(shell.requestElementPage(type,ordinal-1) && wait([&] {
            return shell.browsePage.value("type").toString()==elementTypeWord(type) &&
                shell.browsePage.value("offset").toString().toInt()==ordinal-1 &&
                !shell.browsePage.value("elements").toArray().isEmpty();
        }),"typed element browser page available");
        QJsonObject entry;
        for(const auto &value : shell.browsePage.value("elements").toArray())
            if(value.toObject().value("ordinal").toString().toInt()==ordinal) entry=value.toObject();
        auto key=elementKeyFromEntry(entry,active.stateGeneration,active.stateRevision);
        // The native p1 engine's packed sign bit, also exercised by phase 12
        // and 21al1. The engine must confirm the resulting oriented identity.
        if(inverted) key.packedId ^= 0x08000000ULL;
        shell.selectElement(type,key.packedId,-1,"Information gate");
        return wait([&] { return shell.selection.isSet() && !shell.selectionStale && shell.selection.type==type && shell.selection.inverted==inverted; });
    };
    auto inspect=[&](int type,const QString &attribute,const QString &name,int ordinal=1) {
        check(select(type,ordinal),name+": selection confirmed by engine");
        auto button=shell.findChild<QPushButton *>("inspect_"+attribute);
        check(button && button->isEnabled(),name+": inspector control enabled");
        if(!button) return;
        if(name.startsWith("film-")) shell.findChild<QPushButton *>("geometryQuery_"+attribute)->click();
        else button->click();
        auto form=dynamic_cast<ActionForm *>(shell.findChild<QDialog *>("actionForm_analysis."+attribute));
        if(!form) { check(false,name+": captured form opens"); return; }
        const auto reference=elementTypeWord(type)+"["+QString::number(ordinal)+"]";
        const auto expression="print "+reference+"."+attribute;
        if(attribute=="dihedral") check(form->findChild<QLabel *>("manualReference")->text()=="elements.htm#"+QString(type==ElementKey::Vertex?"vertex dihedral":"dihedral"),name+": manual matches the representation");
        check(form->command().startsWith(expression+" >>> "),name+": exact captured preview");
        form->findChild<QPushButton *>("runButton")->click();
        check(settle(active) && wait([&] { return !shell.selectionStale; }),name+": explicit inspector read finishes");
        auto label=shell.findChild<QLabel *>("selection_"+attribute);
        const auto text=label?label->text():QString();
        check(!text.isEmpty() && text!="Read explicitly",name+": exact printed digits visible");
        if(label && (attribute=="dihedral" || attribute=="mid_facet")) {
            shell.selectionDock->raise();
            for(auto parent=label->parentWidget();parent;parent=parent->parentWidget())
                if(auto scroll=qobject_cast<QScrollArea *>(parent)) { scroll->ensureWidgetVisible(label); break; }
            shell.grab().save(out.filePath(name+"-window.png"));
        }
        const auto path=out.filePath(name+".txt"); save(name+"-gui.txt",text.toUtf8());
        check(typed(active,expression+" >>> "+Actions::quoteString(path)) && QString::fromUtf8(read(path)).trimmed()==text,name+": SAME engine typed print digits equal");
        check(typed(second,expression+" >>> "+Actions::quoteString(path)) && QString::fromUtf8(read(path)).trimmed()==text,name+": independent engine digits equal");
        script<<expression+" >>> "+Actions::quoteString(path); reports<<name;
        check(wait([&] { return !shell.selectionStale; }) && shell.findChild<QLabel *>("selection_"+attribute)->text()=="Read explicitly",name+": later revision clears result");
    };
    auto values=[&](const QString &prefix) {
        for(const auto &id : QStringList{"mid_edge","mid_facet","tetra_point","triple_point","axial_point","sqcurve"})
            inspect(ElementKey::Vertex,id,prefix+"-"+id);
        inspect(active.stateValues.value("representation").toString()=="string"?ElementKey::Vertex:ElementKey::Edge,"dihedral",prefix+"-dihedral");
    };
    const auto energy=active.stateValues.value("total_energy"),counts=active.stateValues.value("counts");
    values("film");
    check(active.stateValues.value("total_energy")==energy && active.stateValues.value("counts")==counts,"film reads preserve energy and topology");
    check(!Actions::availability(*Actions::find("analysis.midv"),active.stateValues,true).usable(),"linear midv refused with ERROR 2066 guidance");
    check(select(ElementKey::Vertex,1),"wrong-type vertex confirmed");
    auto wrong=shell.openActionForm("analysis.dihedral");
    check(!wrong->findChild<QPushButton *>("runButton")->isEnabled(),"film vertex dihedral refused before send"); wrong->close();
    check(select(ElementKey::Edge,1),"capture for stale refusal");
    auto stale=shell.openActionForm("analysis.dihedral"); const auto captured=stale->values();
    check(typed(active,"print 1"),"intervening revision published"); stale->refresh();
    check(!stale->findChild<QPushButton *>("runButton")->isEnabled() && !shell.runAction("analysis.dihedral",captured,"Stale gate"),"stale capture refused"); stale->close();
    auto forged=captured; forged["operand.identity"]="forged";
    check(!shell.runAction("analysis.dihedral",forged,"Forged gate"),"forged capture refused");
    auto flagged=read(cube); flagged.replace("8  0.0 1.0 1.0","8  0.0 1.0 1.0\n9  2.0 2.0 2.0 axial_point");
    const auto flaggedPath=out.filePath("flagged.fe");
    check(save("flagged.fe",flagged) && both("load "+Actions::quoteString(flaggedPath)),"nonzero datafile flags loaded identically");
    for(const auto &id : QStringList{"axial_point"}) {
        inspect(ElementKey::Vertex,id,"set-"+id,9);
        check(read(out.filePath("set-"+id+"-gui.txt"))=="1",id+": nonzero flag read");
    }
    check(both("load "+Actions::quoteString(cube)) && both("quadratic"),"quadratic film loaded identically");
    inspect(ElementKey::Edge,"midv","quadratic-midv");
    const int midpoint=read(out.filePath("quadratic-midv-gui.txt")).trimmed().toInt();
    inspect(ElementKey::Vertex,"mid_edge","quadratic-mid-edge",midpoint);
    check(read(out.filePath("quadratic-mid-edge-gui.txt"))=="1","actual quadratic midpoint identified");
    check(both("lagrange 3"),"Lagrange film converted identically");
    const auto pointPath=out.filePath("interior.txt");
    check(typed(active,"print min(vertices where mid_facet,id) >>> "+Actions::quoteString(pointPath)),"interior control point located by engine");
    const int interior=read(pointPath).trimmed().toInt();
    inspect(ElementKey::Vertex,"mid_facet","lagrange-mid-facet",interior);
    check(read(out.filePath("lagrange-mid-facet-gui.txt"))=="1","actual Lagrange interior point identified");
    check(!Actions::availability(*Actions::find("analysis.midv"),active.stateValues,true).usable(),"Lagrange midv refused");
    check(both("load "+Actions::quoteString(root.filePath("fe/knotty.fe"))),"string sample loaded identically");
    const auto stringEnergy=active.stateValues.value("total_energy"),stringCounts=active.stateValues.value("counts");
    values("string");
    check(active.stateValues.value("total_energy")==stringEnergy && active.stateValues.value("counts")==stringCounts,"string reads preserve energy and topology");
    check(select(ElementKey::Edge,1),"wrong-type string edge confirmed");
    wrong=shell.openActionForm("analysis.dihedral");
    check(!wrong->findChild<QPushButton *>("runButton")->isEnabled(),"string edge dihedral refused before send"); wrong->close();
    check(both("g 5"),"string evolved identically");
    inspect(ElementKey::Vertex,"dihedral","evolved-string-dihedral");
    check(both("quadratic"),"string quadratic model converted identically");
    inspect(ElementKey::Edge,"midv","string-quadratic-midv");
    const int stringMidpoint=read(out.filePath("string-quadratic-midv-gui.txt")).trimmed().toInt();
    inspect(ElementKey::Vertex,"mid_edge","string-quadratic-mid-edge",stringMidpoint);
    check(read(out.filePath("string-quadratic-mid-edge-gui.txt"))=="1","actual string quadratic midpoint identified");
    check(both("load "+Actions::quoteString(cube)) && both("g 5"),"film evolved identically");
    inspect(ElementKey::Edge,"dihedral","evolved-film-dihedral");
    inspect(ElementKey::Vertex,"sqcurve","evolved-film-sqcurve");
    check(both("define quantity geometry_curvature info_only method sq_mean_curvature global"),"non-star squared curvature quantity configured identically");
    inspect(ElementKey::Vertex,"sqcurve","quantity-film-sqcurve");
    check(both("check") && typed(active,"print check_count >>> "+Actions::quoteString(out.filePath("consistency.txt"))) && read(out.filePath("consistency.txt")).trimmed()=="0","zero consistency count");
    shell.analysisDock->raise(); shell.grab().save(out.filePath("window.png"));
    script<<"q"<<"q";
    QProcess cli; cli.setWorkingDirectory(root.absolutePath()); cli.start(root.filePath("bin/evolver.exe"),{"-p1",cube});
    check(cli.waitForStarted(5000),"fresh p1 CLI starts"); cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    save("cli-input.cmd",script.join('\n').toUtf8()+"\n"); save("cli-stdout.txt",cli.readAllStandardOutput());
    const auto errors=cli.readAllStandardError(); save("cli-stderr.txt",errors);
    check(ended && cli.exitCode()==0 && !errors.contains("ERROR"),"fresh CLI replay finishes without errors");
    for(const auto &name : reports) check(read(out.filePath(name+".txt")).trimmed()==read(out.filePath(name+"-gui.txt")).trimmed(),name+": exact fresh CLI parity");
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    for(const auto &id : ids) check(!shell.runAction("analysis."+id,Actions::defaults(*Actions::find("analysis."+id)),"No model"),id+": NO_MODEL refusal");
    check(!active.stderrBytes.contains("ERROR") && !second.stderrBytes.contains("ERROR"),"both real engines report no interpreter errors");
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n'; return passed?0:1;
}

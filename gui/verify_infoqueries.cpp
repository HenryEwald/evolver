// 21aq: current information and captured expression values in a real window.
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
int verifyInfoQueries(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    const QStringList ids={"history","list_procedures","datafilename","date_and_time","topinfo","bottominfo","total","length","area","valence","oid"};
    for(const auto &id : ids) {
        const auto spec=Actions::find("analysis."+id);
        check(spec && shell.findChild<QAction *>("action_analysis."+id),id+": registry action exists");
        check(shell.findChild<QPushButton *>("information_"+id),id+": Information panel control exists");
        const QUrl manual(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),id+": local manual anchor exists");
    }
    auto report=[&](const QString &id,const QMap<QString,QString> &values,const QString &command,const QString &name) {
        auto button=shell.findChild<QPushButton *>("information_"+id);
        check(button && button->isEnabled(),name+": Information control enabled");
        button->click();
        auto form=dynamic_cast<ActionForm *>(shell.findChild<QDialog *>("actionForm_analysis."+id));
        if(!form) { check(false,name+": guided form opens"); return QByteArray(); }
        for(auto it=values.cbegin();it!=values.cend();++it) form->setValue(it.key(),it.value());
        form->refresh(); check(form->command()==command,name+": exact preview");
        check(form->findChild<QLabel *>("commandPreview")->text().contains(command),name+": preview visible");
        const auto start=active.stdoutBytes.size();
        form->findChild<QPushButton *>("runButton")->click();
        check(settle(active),name+": real control completes");
        const auto bytes=active.stdoutBytes.mid(start); save(name+"-stdout-gui.txt",bytes);
        const auto next=active.stdoutBytes.size();
        check(typed(active,command),name+": typed command in same engine completes");
        const auto repeated=active.stdoutBytes.mid(next); save(name+"-stdout-typed.txt",repeated);
        if(id=="history") {
            // query.c adds the current command before evaluation. The second
            // read has one new numbered history entry; every earlier byte stays.
            check(!bytes.isEmpty() && repeated.startsWith(bytes) && repeated.size()>bytes.size(),name+": exact historical prefix plus newly executed typed history entry");
            check(repeated.mid(bytes.size()).contains("history"),name+": new entry names the typed history read");
        } else check(bytes==repeated,name+": identical report in SAME engine");
        if(id!="history" && id!="date_and_time") {
            check(typed(second,command),name+": independent engine report completes");
            const auto path=out.filePath(name+".txt");
            check(typed(active,command+" >>> "+Actions::quoteString(path)),name+": exact report redirected");
            const auto saved=read(path); save(name+"-gui.txt",saved);
            check(typed(second,command+" >>> "+Actions::quoteString(path)) && read(path)==saved,name+": independent p1 engine bytes equal");
            script<<command<<command<<command+" >>> "+Actions::quoteString(path); reports<<name;
        }
        return bytes;
    };
    check(both("load "+Actions::quoteString(cube)),"cube loaded identically");
    check(both("procedure info_proc(real arg) { print arg }") &&
          both("info_command := { print 17 }") &&
          both("define quantity info_total info_only method facet_area global"),"live procedure, command and quantity defined");
    // These spellings are expression nodes, not standalone commands. Exercise
    // the existing visual builder's actual Import control before reading them.
    for(const auto &expression : QStringList{"datafilename","date_and_time","edge[1].length","facet[1].area","vertex[1].valence","edge[-1].oid","total info_total"}) {
        shell.expressionPanel->importText->setText(expression);
        shell.expressionPanel->importButton->click();
        const auto &root=shell.expressionPanel->builder.root();
        check(Authoring::Expressions::opaqueCoverage(root).isEmpty() &&
              Authoring::Expressions::emitSource(root)==expression,expression+": demonstrated expression-builder node and exact emission");
    }
    const auto energy=active.stateValues.value("total_energy"),counts=active.stateValues.value("counts");
    report("datafilename",{},"print datafilename","filename");
    check(report("list_procedures",{},"list procedures","procedures").contains("info_proc"),"procedures alias lists live definition");
    report("topinfo",{},"list topinfo","header");
    check(report("bottominfo",{},"list bottominfo","definitions").contains("info_command"),"bottominfo contains live command definition");
    report("total",{{"name","info_total"}},"print total info_total","quantity-total");
    const auto total=read(out.filePath("quantity-total-gui.txt"));
    check(typed(active,"print info_total.value >>> "+Actions::quoteString(out.filePath("quantity-value.txt"))) &&
          read(out.filePath("quantity-value.txt"))==total,"total is exactly the quantity.value expression alias");
    check(!shell.runAction("analysis.total",{{"name","missing_quantity"}},"Unknown quantity gate"),"unpublished quantity refused before send");
    report("history",{},"history","history");
    // Read in the first half of one clock second, then deliberately cross a
    // second to prove that date_and_time is live, not cached GUI metadata.
    QTest::qWait(1010-QDateTime::currentDateTime().time().msec());
    const auto date=report("date_and_time",{},"print date_and_time","date");
    QTest::qWait(1100);
    const auto start=active.stdoutBytes.size();
    check(typed(active,"print date_and_time") && !date.isEmpty() && active.stdoutBytes.mid(start)!=date,"date_and_time advances after clock rollover");
    auto select=[&](int type,int ordinal,bool inverted=false) {
        check(shell.requestElementPage(type,0) && wait([&] {
            return shell.browsePage.value("type").toString()==elementTypeWord(type) &&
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
    auto inspect=[&](int type,const QString &attribute,const QString &name,bool inverted=false) {
        check(select(type,1,inverted),name+": selection confirmed by engine");
        auto button=shell.findChild<QPushButton *>("inspect_"+attribute);
        check(button && button->isEnabled(),name+": inspector control enabled");
        if(!button) return;
        button->click();
        auto form=dynamic_cast<ActionForm *>(shell.findChild<QDialog *>("actionForm_analysis."+attribute));
        if(!form) { check(false,name+": captured form opens"); return; }
        const auto reference=elementTypeWord(type)+"["+(inverted?"-":"")+"1]";
        const auto expression="print "+reference+"."+attribute;
        check(form->command().startsWith(expression+" >>> "),name+": exact captured preview");
        form->findChild<QPushButton *>("runButton")->click();
        check(settle(active) && wait([&] { return !shell.selectionStale; }),name+": explicit inspector read finishes");
        auto label=shell.findChild<QLabel *>("selection_"+attribute);
        const auto text=label?label->text():QString();
        check(!text.isEmpty() && text!="Read explicitly",name+": exact printed digits visible");
        if(label && (name=="edge-length" || inverted || name=="evolved-area")) {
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
    inspect(ElementKey::Edge,"length","edge-length"); inspect(ElementKey::Facet,"area","facet-area");
    for(int type=ElementKey::Vertex;type<=ElementKey::Body;++type) {
        inspect(type,"valence",elementTypeWord(type)+"-valence");
        inspect(type,"oid",elementTypeWord(type)+"-oid");
    }
    inspect(ElementKey::Facetedge,"oid","facetedge-oid");
    check(!shell.findChild<QPushButton *>("inspect_valence"),"facetedge valence refused (internal error 1298)");
    inspect(ElementKey::Edge,"oid","inverted-edge-oid",true);
    check(read(out.filePath("inverted-edge-oid-gui.txt")).trimmed()=="-1","oriented ID preserves confirmed negative orientation");
    check(select(ElementKey::Edge,1),"capture for stale and forged refusal");
    auto stale=shell.openActionForm("analysis.length"); const auto captured=stale->values();
    check(typed(active,"print 1"),"intervening revision published"); stale->refresh();
    check(!stale->findChild<QPushButton *>("runButton")->isEnabled() &&
          !shell.runAction("analysis.length",captured,"Stale gate"),"stale captured identity refused"); stale->close();
    auto forged=captured; forged["operand.identity"]="forged";
    check(!shell.runAction("analysis.length",forged,"Forged gate"),"forged capture refused");
    check(select(ElementKey::Vertex,1),"wrong type confirmed");
    auto wrong=shell.openActionForm("analysis.length");
    check(wrong->command().isEmpty() && !wrong->findChild<QPushButton *>("runButton")->isEnabled(),"length refuses a vertex capture"); wrong->close();
    check(active.stateValues.value("total_energy")==energy && active.stateValues.value("counts")==counts,"information preserves energy and topology");
    check(both("g 5"),"explicit evolution in both engines");
    inspect(ElementKey::Edge,"length","evolved-length"); inspect(ElementKey::Facet,"area","evolved-area");
    report("total",{{"name","info_total"}},"print total info_total","evolved-total");
    check(both("check") && typed(active,"print check_count >>> "+Actions::quoteString(out.filePath("consistency.txt"))) &&
          read(out.filePath("consistency.txt")).trimmed()=="0","zero consistency count");
    shell.analysisDock->raise();
    if(auto information=shell.findChild<QWidget *>("informationPanel"))
        for(auto parent=information->parentWidget();parent;parent=parent->parentWidget())
            if(auto scroll=qobject_cast<QScrollArea *>(parent)) { scroll->ensureWidgetVisible(information); break; }
    shell.grab().save(out.filePath("window.png"));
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
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n'; return passed?0:1;
}

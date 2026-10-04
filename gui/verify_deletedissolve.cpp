// 21al2: guided delete/dissolve where-clause forms against an independent
// engine and a fresh CLI replay.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}
int verifyDeleteDissolve(Shell &shell,Engine &active,const QString &executable,const QString &directory)
{
    QDir().mkpath(directory); const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text)) return 2;
    QTextStream log(&checks); bool passed=true; int count=0;
    auto check=[&](bool ok,const QString &name) {
        ++count; log<<(ok?"PASS ":"FAIL ")<<name<<'\n'; log.flush(); passed &= ok;
    };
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
    const QDir root(active.workingDirectory());
    Engine second(nullptr); second.options=active.options;
    second.launch(executable,root.filePath("fe/cube.fe"),root.absolutePath());
    check(settle(second),"independent engine ready at identical p1 thread count");
    QStringList script,reports;
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    const QString report="{ printf \"energy %.17g\\n\", total_energy; list vertices; list edges; list facets; list bodies }";
    auto compare=[&](const QString &name) {
        const QString a=out.filePath(name+"-gui.txt"),b=out.filePath(name+"-typed.txt");
        check(typed(active,report+" >>> "+Actions::quoteString(a)) && typed(second,report+" >>> "+Actions::quoteString(b)),name+": complete lists and energy reported");
        check(!read(a).isEmpty() && read(a)==read(b),name+": exact energy and complete list parity");
        for(const auto &key : {"counts","total_energy","bodies"})
            check(active.stateValues.value(key)==second.stateValues.value(key),name+": published "+key+" equal");
        save(name+"-state.json",QJsonDocument(active.stateValues).toJson());
        script<<report+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); reports<<name;
    };
    auto consistent=[&](const QString &name) {
        check(both("check"),name+": engine connectivity and orientation check");
        const auto path=out.filePath(name+"-consistency.txt");
        check(typed(active,"print check_count >>> "+Actions::quoteString(path)) && read(path).trimmed()=="0",name+": zero consistency count");
    };
    // Select the first valid element of a type through the real element browser.
    auto select=[&](int type,int skip=0) {
        const auto pages=active.elementPages;
        if(!shell.requestElementPage(type,0) || !wait([&] { return active.elementPages>pages; })) return 0;
        quint64 packed=0; int ordinal=0;
        for(const auto &v : active.elementPage.value("elements").toArray()) {
            const auto entry=v.toObject();
            if(!entry.value("valid").toBool()) continue;
            if(skip--) continue;
            packed=entry.value("id").toString().toULongLong();
            ordinal=entry.value("ordinal").toString().toInt(); break;
        }
        if(!ordinal) return 0;
        shell.selectElement(type,packed,-1,"21al2 real element browser");
        return wait([&] { return shell.selection.isSet() && !shell.selectionStale &&
            shell.selection.ordinal==quint64(ordinal) && shell.selection.revision==active.stateRevision; })?ordinal:0;
    };
    auto capture=[&](ActionForm *form,int type,int skip=0) {
        const int ordinal=select(type,skip);
        check(ordinal>0,form->objectName()+": engine confirms the typed selection");
        form->refresh();
        auto button=form->findChild<QPushButton *>("capture_operand");
        check(button && button->isEnabled(),form->objectName()+": production capture control enabled");
        if(button) QTest::mouseClick(button,Qt::LeftButton);
        return ordinal;
    };
    auto setChoice=[&](ActionForm *form,const QString &id,const QString &value) {
        form->setValue(id,value); return form->value(id)==value;
    };
    // A guided form: choose values through its widgets, check the predicate
    // preview, send it, and send the same text to the independent engine.
    auto run=[&](ActionForm *form,const QString &expected,const QString &name) {
        check(form->command()==expected,name+": exact predicate preview "+expected);
        check(form->findChild<QLabel *>("commandPreview")->text().contains(expected),name+": preview shown to the user");
        const auto geometry=active.geometrySnapshots;
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<expected;
        check(settle(active) && typed(second,expected),name+": guided and typed command finish");
        return geometry;
    };
    for(const auto &id : {"mesh.delete_where","mesh.dissolve_where"}) {
        const QUrl manual(Actions::manualUrl(*Actions::find(id),Actions::documentationRoot()));
        check(read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),QString(id)+": local manual anchor exists");
        check(Actions::find(id)->coverageRow=="mesh.delete_dissolve",QString(id)+": closes the delete/dissolve coverage row");
    }
    check(shell.findChild<QPushButton *>("meshDeleteWhere") && shell.findChild<QPushButton *>("meshDissolveWhere"),
          "Mesh panel offers both guided where builders");
    check(shell.findChild<QPushButton *>("meshDeleteSelected") && Actions::find("mesh.delete_selected") &&
          Actions::find("mesh.dissolve_selected"),"explicit typed-generator scope is preserved");

    // 1. Whole-model delete by attribute comparison on an evolved cube.
    check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))) && both("autodisplay on") &&
          both("r") && both("g 5"),"refined evolved cube in both engines");
    compare("cube-before");
    auto form=shell.openActionForm("mesh.delete_where");
    check(form && form->isVisible(),"delete builder opens");
    check(form->findChild<QComboBox *>("field_scope") && !form->findChild<QWidget *>("field_operand")->isVisibleTo(form),
          "whole-model scope hides the selection operand");
    check(setChoice(form,"element","edges") && setChoice(form,"test","attribute comparison") &&
          setChoice(form,"attribute","area"),"choose edges and an attribute they lack");
    check(form->command().isEmpty() && form->findChild<QLabel *>("commandProblem")->text().contains("area is not available"),
          "edge area refused before sending");
    check(setChoice(form,"attribute","length") && setChoice(form,"comparison","<"),"choose edge length comparison");
    form->setValue("value","0.3");
    const auto counts=active.stateValues.value("counts");
    auto geometry=run(form,"delete edges where length < 0.3","whole delete");
    check(active.stateValues.value("counts")!=counts,"whole delete actually changes topology");
    check(wait([&] { return active.geometrySnapshots>geometry && shell.viewport->hasSnapshot() &&
        shell.viewport->snapshot().primitiveCount()==Snapshot::decode(active.geometryBytes,active.geometryManifest).primitiveCount(); }),
        "deleted geometry reaches the viewport");
    compare("cube-deleted");
    consistent("cube-deleted");
    shell.grab().save(out.filePath("delete-window.png"));

    // 2. A predicate that matches nothing changes nothing.
    form=shell.openActionForm("mesh.delete_where");
    setChoice(form,"element","edges"); setChoice(form,"test","attribute comparison");
    setChoice(form,"attribute","length"); setChoice(form,"comparison",">"); form->setValue("value","100");
    const auto emptyCounts=active.stateValues.value("counts"),emptyEnergy=active.stateValues.value("total_energy");
    run(form,"delete edges where length > 100","empty delete");
    check(active.stateValues.value("counts")==emptyCounts && active.stateValues.value("total_energy")==emptyEnergy,
          "empty delete keeps published counts and energy");
    compare("cube-empty");
    check(read(out.filePath("cube-empty-gui.txt"))==read(out.filePath("cube-deleted-gui.txt")),"empty delete keeps complete lists byte for byte");
    consistent("cube-empty");

    // 3. Delete within the confirmed selection.
    form=shell.openActionForm("mesh.delete_where");
    check(setChoice(form,"scope","confirmed selection") && form->findChild<QWidget *>("field_operand")->isVisibleTo(form) &&
          !form->findChild<QWidget *>("field_element")->isVisibleTo(form),"selection scope shows the captured operand");
    check(form->command().isEmpty() && !form->findChild<QPushButton *>("runButton")->isEnabled(),"selection scope refuses a missing capture");
    check(select(0)>0,"vertex selected for a delete form"); form->refresh();
    check(!form->findChild<QPushButton *>("capture_operand")->isEnabled(),"delete refuses to capture a vertex (engine error 1392)");
    int facet=capture(form,2);
    setChoice(form,"test","attribute comparison"); setChoice(form,"attribute","area");
    setChoice(form,"comparison",">"); form->setValue("value","0");
    check(form->findChild<QLineEdit *>("edit_operand")->isReadOnly(),"captured operand cannot be typed over");
    const auto facets=active.stateValues.value("counts").toObject().value("facets");
    run(form,QString("delete facet[%1] where area > 0").arg(facet),"selected delete");
    check(active.stateValues.value("counts").toObject().value("facets")!=facets,"selected facet delete changes facet count");
    compare("cube-selected-delete");
    consistent("cube-selected-delete");

    // 4. Constraint membership on the mound.
    check(both("load "+Actions::quoteString(root.filePath("fe/mound.fe"))) && both("autodisplay on") && both("r"),
          "refined mound in both engines");
    form=shell.openActionForm("mesh.delete_where");
    setChoice(form,"element","edges"); setChoice(form,"test","on constraint"); form->setValue("constraint","1x");
    check(form->command().isEmpty(),"malformed constraint name refused");
    form->setValue("constraint","1");
    run(form,"delete edges where on_constraint 1","constraint delete");
    compare("mound-constraint-delete");
    consistent("mound-constraint-delete");

    // 5. Dissolve: poke a hole, then remove what became unused.
    form=shell.openActionForm("mesh.dissolve_where");
    setChoice(form,"element","bodies"); setChoice(form,"test","on constraint");
    check(form->command().isEmpty() && form->findChild<QLabel *>("commandProblem")->text().contains("1272"),
          "body constraint test refused with engine error 1272");
    setChoice(form,"test","on boundary");
    check(form->command().isEmpty() && form->findChild<QLabel *>("commandProblem")->text().contains("1274"),
          "body boundary test refused with engine error 1274");
    setChoice(form,"element","edges");
    check(form->command()=="dissolve edges where on_boundary 1","boundary membership predicate preview");
    setChoice(form,"element","facets"); setChoice(form,"test","attribute comparison");
    setChoice(form,"attribute","original"); setChoice(form,"comparison","=="); form->setValue("value","2");
    run(form,"dissolve facets where original == 2","whole dissolve");
    compare("mound-dissolved-facets");
    for(const auto &type : {QString("edges"),QString("vertices")}) {
        form=shell.openActionForm("mesh.dissolve_where");
        setChoice(form,"element",type); setChoice(form,"test","every element");
        run(form,"dissolve "+type,"unconditional dissolve "+type);
        compare("mound-dissolved-"+type);
    }
    consistent("mound-dissolved");

    // 6. Dissolve within the confirmed selection, and an empty dissolve.
    form=shell.openActionForm("mesh.dissolve_where");
    setChoice(form,"scope","confirmed selection");
    int vertex=capture(form,0);
    setChoice(form,"test","attribute comparison"); setChoice(form,"attribute","valence");
    setChoice(form,"comparison","=="); form->setValue("value","0");
    const auto unused=active.stateValues.value("counts");
    run(form,QString("dissolve vertex[%1] where valence == 0").arg(vertex),"empty selected dissolve");
    check(active.stateValues.value("counts")==unused,"used vertex is not dissolved");
    compare("mound-empty-dissolve");
    form=shell.openActionForm("mesh.dissolve_where");
    setChoice(form,"scope","confirmed selection");
    facet=capture(form,2);
    setChoice(form,"test","every element");
    run(form,QString("dissolve facet[%1]").arg(facet),"selected dissolve");
    check(active.stateValues.value("counts")!=unused,"selected facet dissolve changes topology");
    compare("mound-selected-dissolve");
    consistent("mound-selected-dissolve");
    shell.grab().save(out.filePath("dissolve-window.png"));

    // Fresh CLI replay of every command both engines received.
    script<<"q"<<"q";
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh p1 CLI started");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    save("cli-stdout.txt",cli.readAllStandardOutput()); const auto errors=cli.readAllStandardError(); save("cli-stderr.txt",errors);
    check(ended && cli.exitCode()==0 && !errors.contains("ERROR"),"fresh CLI replay successful");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() &&
        read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": exact fresh CLI parity");

    // Stale selections are refused by the form and the shared dispatcher.
    auto stale=shell.openActionForm("mesh.delete_where");
    setChoice(stale,"scope","confirmed selection");
    capture(stale,1);
    auto staleValues=stale->values();
    check(!stale->command().isEmpty(),"fresh edge capture previews");
    check(typed(active,"g 1"),"evolution retires the captured revision");
    stale->refresh(); const auto revision=active.stateRevision;
    check(stale->command().isEmpty() && !stale->findChild<QPushButton *>("runButton")->isEnabled() &&
          !shell.runAction("mesh.delete_where",staleValues,"Stale revision") && active.stateRevision==revision,
          "revision-stale capture sends nothing");
    check(typed(active,"load "+Actions::quoteString(root.filePath("fe/mound.fe"))),"reload reuses ordinals in a new generation");
    check(!shell.runAction("mesh.delete_where",staleValues,"Stale generation"),"generation-stale capture cannot edit a recycled ID");
    stale->close();
    auto fresh=shell.openActionForm("mesh.delete_where");
    setChoice(fresh,"scope","confirmed selection"); capture(fresh,1);
    auto forged=fresh->values(); forged["operand"]="edge[2]";
    check(!shell.runAction("mesh.delete_where",forged,"Forged identity"),"modified operand cannot bypass its captured identity");
    check(!shell.runAction("mesh.delete_where",{{"scope","confirmed selection"},{"operand","edge[1]"},{"test","every element"}},
          "Unconfirmed"),"raw reference cannot bypass confirmation");
    fresh->close();
    auto block=shell.openActionForm("mesh.dissolve_where"); block->setBlockMode([](const QMap<QString,QString> &) {});
    block->setValue("element","edges"); block->setValue("test","every element");
    check(block->command()=="dissolve edges","whole-model predicate can be a program block");
    block->setValue("scope","confirmed selection");
    check(block->command().isEmpty(),"runtime capture cannot silently become an unbound program block"); block->close();
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    for(const auto &id : {"mesh.delete_where","mesh.dissolve_where"})
        check(!shell.runAction(id,{{"scope","whole model"},{"element","edges"},{"test","every element"}},"No model"),
              QString(id)+": NO_MODEL refusal");
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

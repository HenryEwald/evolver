// 21am1: guided set, unset and run-time define attribute forms against an
// independent engine and a fresh CLI replay.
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
int verifyRuntimeAttributes(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    QStringList script,reports,readbacks;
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
    // Read one attribute value back through each engine and the CLI replay.
    auto readback=[&](const QString &name,const QString &expression) {
        const QString a=out.filePath(name+"-gui.txt"),b=out.filePath(name+"-typed.txt");
        const QString command="print "+expression;
        check(typed(active,command+" >>> "+Actions::quoteString(a)) && typed(second,command+" >>> "+Actions::quoteString(b)),
              name+": "+expression+" read back through the engine");
        check(!read(a).isEmpty() && read(a)==read(b),name+": read-back value equal in both engines");
        script<<command+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); readbacks<<name;
        return QString::fromUtf8(read(a)).simplified();
    };
    auto consistent=[&](const QString &name) {
        check(both("check"),name+": engine connectivity and orientation check");
        const auto path=out.filePath(name+"-consistency.txt");
        check(typed(active,"print check_count >>> "+Actions::quoteString(path)) && read(path).trimmed()=="0",name+": zero consistency count");
    };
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
        shell.selectElement(type,packed,-1,"21am1 real element browser");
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
    auto run=[&](ActionForm *form,const QString &expected,const QString &name) {
        check(form->command()==expected,name+": exact preview "+expected);
        check(form->findChild<QLabel *>("commandPreview")->text().contains(expected),name+": preview shown to the user");
        const auto geometry=active.geometrySnapshots;
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<expected;
        check(settle(active) && typed(second,expected),name+": guided and typed command finish");
        return geometry;
    };
    auto problem=[&](ActionForm *form) { return form->findChild<QLabel *>("commandProblem")->text(); };
    for(const auto &id : {"model.set_attribute","model.unset_attribute","model.define_attribute"}) {
        const auto spec=Actions::find(id);
        check(spec && spec->menu=="Model",QString(id)+": Model menu registry action");
        const QUrl manual(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),QString(id)+": local manual anchor exists");
        check(spec->coverageRow=="model.attributes",QString(id)+": closes the attributes coverage row");
    }

    // 1. Run-time declarations: a vector vertex attribute and a scalar facet one.
    check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))) && both("autodisplay on"),"cube in both engines");
    compare("cube-before");
    auto form=shell.openActionForm("model.define_attribute");
    check(form && form->isVisible(),"define form opens");
    form->setValue("name","x");
    check(form->command().isEmpty() && problem(form).contains("2379"),"built-in name refused before sending");
    form->setValue("name","2w");
    check(form->command().isEmpty(),"malformed name refused");
    check(setChoice(form,"element","vertex") && setChoice(form,"datatype","real"),"choose vertex real");
    form->setValue("name","weight"); form->setValue("dimension","3");
    run(form,"define vertex attribute weight real[3]","vector declaration");
    check(readback("weight-declared","vertex[1].weight").contains("0, 0, 0"),"declared vector attribute reads back as three zeros");
    form=shell.openActionForm("model.define_attribute");
    setChoice(form,"element","facet"); setChoice(form,"datatype","integer");
    form->setValue("name","mark"); form->setValue("dimension","0");
    run(form,"define facet attribute mark integer","scalar declaration");
    compare("cube-declared");

    // 2. Set an indexed extra attribute where a comparison holds.
    form=shell.openActionForm("model.set_attribute");
    check(form && !form->findChild<QWidget *>("field_operand")->isVisibleTo(form),"set form opens at whole-model scope");
    check(setChoice(form,"element","edges") && setChoice(form,"property","x"),"choose an edge coordinate");
    check(form->command().isEmpty() && problem(form).contains("x cannot be set on edge"),"edge coordinate refused before sending");
    check(setChoice(form,"element","vertices") && setChoice(form,"property","extra attribute") &&
          form->findChild<QWidget *>("field_extra")->isVisibleTo(form) &&
          !form->findChild<QWidget *>("field_number")->isVisibleTo(form),"extra attribute shows its name and index");
    form->setValue("extra","fixed");
    check(form->command().isEmpty(),"built-in word refused as extra attribute name");
    form->setValue("extra","weight"); form->setValue("index","2"); form->setValue("amount","1.5");
    setChoice(form,"test","attribute comparison"); setChoice(form,"attribute","x");
    setChoice(form,"comparison",">"); form->setValue("value","0.5");
    run(form,"set vertices where x > 0.5 weight[2] 1.5","indexed extra set (where first; the other order is an engine segmentation fault)");
    check(readback("weight-vertex2","vertex[2].weight").contains("1.5"),"vertex 2 (x = 1) has weight[2] = 1.5");
    check(!readback("weight-vertex1","vertex[1].weight").contains("1.5"),"vertex 1 (x = 0) keeps weight[2] = 0");
    compare("cube-weight");

    // 3. Set the scalar extra attribute on a captured facet.
    form=shell.openActionForm("model.set_attribute");
    check(setChoice(form,"scope","confirmed selection") && form->command().isEmpty() &&
          !form->findChild<QPushButton *>("runButton")->isEnabled(),"selection scope refuses a missing capture");
    int facet=capture(form,2,1);
    setChoice(form,"property","extra attribute"); form->setValue("extra","mark");
    form->setValue("index","0"); form->setValue("amount","7");
    check(form->findChild<QLineEdit *>("edit_operand")->isReadOnly(),"captured operand cannot be typed over");
    run(form,QString("set facet[%1] mark 7").arg(facet),"selected extra set");
    check(readback("mark-selected",QString("facet[%1].mark").arg(facet))=="7","captured facet mark reads back 7");
    check(readback("mark-other","facet[1].mark")=="0","other facet mark stays 0");

    // 4. Built-in attributes: density, colour, body target, the fixed flag.
    form=shell.openActionForm("model.set_attribute");
    setChoice(form,"element","facets"); setChoice(form,"property","density"); form->setValue("amount","0.5");
    setChoice(form,"test","attribute comparison"); setChoice(form,"attribute","original");
    setChoice(form,"comparison","=="); form->setValue("value","2");
    const auto energy=active.stateValues.value("total_energy");
    run(form,"set facets density 0.5 where original == 2","facet density");
    check(active.stateValues.value("total_energy")!=energy,"facet density changes the published energy");
    check(readback("density-facet",QString("max(facets where original == 2, density)"))=="0.5","density reads back 0.5");
    form=shell.openActionForm("model.set_attribute");
    setChoice(form,"element","edges"); setChoice(form,"property","color"); form->setValue("amount","4");
    setChoice(form,"test","attribute comparison"); setChoice(form,"attribute","id");
    setChoice(form,"comparison","<="); form->setValue("value","4");
    run(form,"set edges color 4 where id <= 4","edge color");
    check(readback("color-edge","edge[3].color")=="4","edge 3 color reads back 4");
    form=shell.openActionForm("model.set_attribute");
    setChoice(form,"scope","confirmed selection");
    int body=capture(form,3);
    setChoice(form,"property","target"); form->setValue("amount","1.5");
    run(form,QString("set body[%1] target 1.5").arg(body),"body target");
    check(readback("target-body",QString("body[%1].target").arg(body))=="1.5","body target reads back 1.5");
    form=shell.openActionForm("model.set_attribute");
    setChoice(form,"element","vertices"); setChoice(form,"property","fixed");
    check(!form->findChild<QWidget *>("field_amount")->isVisibleTo(form),"fixed flag hides the value");
    setChoice(form,"test","attribute comparison"); setChoice(form,"attribute","z");
    setChoice(form,"comparison",">"); form->setValue("value","0.5");
    run(form,"set vertices fixed where z > 0.5","fixed flag");
    const auto above=readback("above-count","sum(vertices where z > 0.5, 1)");
    check(!above.isEmpty() && above!="0" && readback("fixed-count","sum(vertices where fixed, 1)")==above,
          "exactly the vertices above z = 0.5 are fixed");
    check(both("g 5"),"evolve with target, density and fixed top");
    compare("cube-set");
    consistent("cube-set");

    // 5. Coordinates of a captured vertex reach the viewport.
    form=shell.openActionForm("model.set_attribute");
    setChoice(form,"scope","confirmed selection");
    int vertex=capture(form,0,1);
    setChoice(form,"property","x"); form->setValue("amount","1.25");
    auto geometry=run(form,QString("set vertex[%1] x 1.25").arg(vertex),"vertex coordinate");
    check(readback("vertex-x",QString("vertex[%1].x").arg(vertex))=="1.25","coordinate reads back 1.25");
    check(wait([&] { return active.geometrySnapshots>geometry && shell.viewport->hasSnapshot() &&
        shell.viewport->snapshot().primitiveCount()==Snapshot::decode(active.geometryBytes,active.geometryManifest).primitiveCount(); }),
        "moved vertex geometry reaches the viewport");
    shell.grab().save(out.filePath("set-window.png"));

    // 6. Unset: the fixed flag across the model, the captured body's target.
    form=shell.openActionForm("model.unset_attribute");
    setChoice(form,"element","bodies"); setChoice(form,"property","constraint");
    check(form->command().isEmpty() && problem(form).contains("constraint cannot be unset on body"),"body constraint unset refused");
    setChoice(form,"element","vertices"); setChoice(form,"property","fixed"); setChoice(form,"test","every element");
    run(form,"unset vertices fixed","unset fixed flag");
    check(readback("unfixed-count","sum(vertices where fixed, 1)")=="0","no vertex fixed after unset");
    form=shell.openActionForm("model.unset_attribute");
    setChoice(form,"scope","confirmed selection");
    body=capture(form,3);
    setChoice(form,"property","target");
    run(form,QString("unset body[%1] target").arg(body),"unset body target");
    check(both("g 1"),"evolve with floating volume");
    compare("cube-unset");
    consistent("cube-unset");

    // 7. An empty match changes nothing.
    form=shell.openActionForm("model.set_attribute");
    setChoice(form,"element","facets"); setChoice(form,"property","density"); form->setValue("amount","2");
    setChoice(form,"test","attribute comparison"); setChoice(form,"attribute","area");
    setChoice(form,"comparison",">"); form->setValue("value","100");
    const auto emptyCounts=active.stateValues.value("counts"),emptyEnergy=active.stateValues.value("total_energy");
    run(form,"set facets density 2 where area > 100","empty set");
    check(active.stateValues.value("counts")==emptyCounts && active.stateValues.value("total_energy")==emptyEnergy,
          "empty set keeps published counts and energy");
    compare("cube-empty");
    check(read(out.filePath("cube-empty-gui.txt"))==read(out.filePath("cube-unset-gui.txt")),"empty set keeps complete lists byte for byte");

    // 8. Level-set constraints on the mound: unset where on it, set again.
    check(both("load "+Actions::quoteString(root.filePath("fe/mound.fe"))) && both("autodisplay on"),"mound in both engines");
    form=shell.openActionForm("model.unset_attribute");
    setChoice(form,"element","edges"); setChoice(form,"property","constraint"); form->setValue("number","1x");
    check(form->command().isEmpty(),"malformed constraint name refused");
    form->setValue("number","1"); setChoice(form,"test","on constraint"); form->setValue("constraint","1");
    run(form,"unset edges constraint 1 where on_constraint 1","unset edge constraint");
    check(readback("edge-constraint","sum(edges where on_constraint 1, 1)")=="0","no edge on constraint 1");
    form=shell.openActionForm("model.set_attribute");
    setChoice(form,"element","edges"); setChoice(form,"property","constraint"); form->setValue("number","1");
    setChoice(form,"test","attribute comparison"); setChoice(form,"attribute","id");
    setChoice(form,"comparison","<="); form->setValue("value","4");
    run(form,"set edges constraint 1 where id <= 4","set edge constraint");
    check(readback("edge-constraint-set","sum(edges where on_constraint 1, 1)")=="4","four edges on constraint 1");
    check(both("g 5"),"evolve the mound");
    compare("mound-constraint");
    consistent("mound-constraint");

    // 9. Parametric boundary on the catenoid.
    check(both("load "+Actions::quoteString(root.filePath("fe/cat.fe"))) && both("autodisplay on"),"catenoid in both engines");
    for(const auto &type : {QString("vertices"),QString("edges")}) {
        form=shell.openActionForm("model.unset_attribute");
        setChoice(form,"element",type); setChoice(form,"property","boundary"); form->setValue("number","1");
        setChoice(form,"test","every element");
        run(form,"unset "+type+" boundary 1","unset "+type+" boundary");
    }
    check(readback("boundary-count","sum(vertices where on_boundary 1, 1)")=="0","no vertex on boundary 1");
    form=shell.openActionForm("model.unset_attribute");
    setChoice(form,"element","vertices"); setChoice(form,"property","fixed");
    setChoice(form,"test","attribute comparison"); setChoice(form,"attribute","z");
    setChoice(form,"comparison",">"); form->setValue("value","0");
    run(form,"unset vertices fixed where z > 0","unset top ring fixed");
    check(both("g 3"),"evolve the freed ring");
    compare("cat-free");
    consistent("cat-free");
    shell.grab().save(out.filePath("unset-window.png"));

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
    for(const auto &name : reports+readbacks) check(!read(out.filePath(name+"-gui.txt")).isEmpty() &&
        read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": exact fresh CLI parity");

    // Stale and forged selections are refused by the form and the dispatcher.
    auto stale=shell.openActionForm("model.set_attribute");
    setChoice(stale,"scope","confirmed selection");
    capture(stale,1);
    setChoice(stale,"property","density"); stale->setValue("amount","3");
    auto staleValues=stale->values();
    check(!stale->command().isEmpty(),"fresh edge capture previews");
    check(typed(active,"g 1"),"evolution retires the captured revision");
    stale->refresh(); const auto revision=active.stateRevision;
    check(stale->command().isEmpty() && !stale->findChild<QPushButton *>("runButton")->isEnabled() &&
          !shell.runAction("model.set_attribute",staleValues,"Stale revision") && active.stateRevision==revision,
          "revision-stale capture sends nothing");
    check(typed(active,"load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"reload reuses ordinals in a new generation");
    check(!shell.runAction("model.set_attribute",staleValues,"Stale generation"),"generation-stale capture cannot edit a recycled ID");
    stale->close();
    auto fresh=shell.openActionForm("model.unset_attribute");
    setChoice(fresh,"scope","confirmed selection"); capture(fresh,1);
    setChoice(fresh,"property","fixed");
    auto forged=fresh->values(); forged["operand"]="edge[2]";
    check(!shell.runAction("model.unset_attribute",forged,"Forged identity"),"modified operand cannot bypass its captured identity");
    check(!shell.runAction("model.set_attribute",{{"scope","confirmed selection"},{"operand","edge[1]"},
          {"property","fixed"},{"test","every element"}},"Unconfirmed"),"raw reference cannot bypass confirmation");
    fresh->close();
    auto block=shell.openActionForm("model.set_attribute"); block->setBlockMode([](const QMap<QString,QString> &) {});
    block->setValue("element","vertices"); block->setValue("property","fixed"); block->setValue("test","every element");
    check(block->command()=="set vertices fixed","whole-model set can be a program block");
    block->setValue("scope","confirmed selection");
    check(block->command().isEmpty(),"runtime capture cannot silently become an unbound program block"); block->close();
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    check(!shell.runAction("model.set_attribute",{{"scope","whole model"},{"element","vertices"},{"property","fixed"},
          {"test","every element"}},"No model"),"set: NO_MODEL refusal");
    check(!shell.runAction("model.unset_attribute",{{"scope","whole model"},{"element","vertices"},{"property","fixed"},
          {"test","every element"}},"No model"),"unset: NO_MODEL refusal");
    check(!shell.runAction("model.define_attribute",{{"element","vertex"},{"name","w"},{"datatype","real"},
          {"dimension","0"}},"No model"),"define: NO_MODEL refusal");
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

// 21am: model order forms (linear, quadratic, lagrange n, M) versus typed
// conversions in an independent engine and a fresh CLI.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
}
int verifyModelOrder(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
               (QTest::qWait(120),e.ready && !e.busy());
    };
    auto typed=[&](Engine &e,const QString &text) { return e.submit(text) && settle(e); };
    check(settle(active),"real engine ready");
    check(shell.isVisible() && shell.windowHandle()->isExposed(),"real Qt window exposed off desktop");
    check(shell.viewport->isValid(),"real GPU context");
    log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    const QDir root(active.workingDirectory());
    Engine second(nullptr); second.options=active.options;
    second.launch(executable,root.filePath("fe/cube.fe"),root.absolutePath());
    check(settle(second),"independent engine ready at identical thread count");
    const QStringList ids{"model.order","model.linear","model.quadratic","model.lagrange","model.order_prompt"};
    for(const auto &id : ids) {
        const auto *spec=Actions::find(id);
        check(spec && spec->coverageRow==(id=="model.order"?QString():QString("model.order")) && spec->menu=="Model",id+": Model registry action on the model.order row");
        if(!spec) { second.stop(); return 1; }
        const QUrl manual(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(manual.isLocalFile() && read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),id+": local manual anchor "+manual.fragment()+" exists");
    }
    QStringList script,reports;
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    const QString report="{ printf \"energy %.17g\\n\", total_energy; list vertices; list edges; list facets; list bodies }";
    auto compare=[&](const QString &name) {
        const QString a=out.filePath(name+"-gui.txt"),b=out.filePath(name+"-typed.txt");
        check(typed(active,report+" >>> "+Actions::quoteString(a)) && typed(second,report+" >>> "+Actions::quoteString(b)),name+": complete lists and energy reported");
        check(!read(a).isEmpty() && read(a)==read(b),name+": energy and all element list output match exactly");
        for(const auto &key : {"counts","total_energy","bodies","model_type","lagrange_order"})
            check(active.stateValues.value(key)==second.stateValues.value(key),name+": published "+key+" equal");
        save(name+"-state.json",QJsonDocument(active.stateValues).toJson());
        script<<report+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); reports<<name;
    };
    // check.c vertex_facet_check walks each vertex's facet list; a Lagrange
    // order >= 3 facet-interior control point has none that cycles, so the
    // legacy check reports exactly one "bad facet list" per facet there (the
    // plain CLI does too: 24 on a fresh cube after `lagrange 3`). Below order
    // 3 every count must be zero.
    auto consistent=[&](const QString &name) {
        check(both("check"),name+": engine connectivity check");
        const auto file=out.filePath(name+"-consistency.txt"),twin=out.filePath(name+"-consistency-typed.txt");
        const bool interior=active.stateValues.value("model_type").toString()=="lagrange" &&
            active.stateValues.value("lagrange_order").toString().toInt()>=3;
        const auto expected=interior?QString::number(active.stateValues.value("counts").toObject().value("facets").toString().toLongLong()):QString("0");
        check(typed(active,"print check_count >>> "+Actions::quoteString(file)) &&
              typed(second,"print check_count >>> "+Actions::quoteString(twin)) &&
              read(file).trimmed()==expected && read(twin).trimmed()==expected,
              name+(interior?": consistency count equals the facet count (one interior control point each) in both engines":": consistency count zero in both engines"));
    };
    auto published=[&](const QString &type,int order) {
        return active.stateValues.value("model_type").toString()==type &&
               (order<0 || active.stateValues.value("lagrange_order").toString().toInt()==order);
    };
    // One form conversion and its typed twin; `typedReply` set means the M prompt.
    auto convert=[&](const QString &id,const QMap<QString,QString> &values,const QString &expected,
                     const QString &typedCommand,const QString &typedReply,const QString &type,int order,const QString &name) {
        const auto geometryBefore=active.geometrySnapshots;
        auto form=shell.openActionForm(id); QTest::qWait(40);
        check(form && form->isVisible(),name+": production Model form opens");
        if(!form) return;
        for(auto it=values.begin();it!=values.end();++it) form->setValue(it.key(),it.value());
        check(form->command()==expected,name+": exact preview "+expected);
        if(!typedReply.isEmpty())
            check(form->findChild<QLabel *>("commandPreview")->text().contains("Model type: "+typedReply),name+": prompt reply previewed");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        check(settle(active) && shell.promptPlan.isEmpty(),name+": form command finishes");
        script<<typedCommand;
        if(typedReply.isEmpty()) check(typed(second,typedCommand),name+": independent typed conversion finishes");
        else {
            script<<typedReply;
            check(second.submit(typedCommand) && wait([&] { return !second.inputContext().isEmpty(); }) &&
                  second.promptFor().contains("Pick new model type") && second.submit(typedReply) && settle(second),
                  name+": independent typed M prompt finishes");
        }
        check(published(type,order),name+": engine publishes "+type+(order<0?QString():" order "+QString::number(order)));
        check(wait([&] { return active.geometrySnapshots>geometryBefore && shell.viewport->hasSnapshot() &&
            active.geometryGeneration==active.stateGeneration && shell.viewport->snapshot().primitiveCount()==
            Snapshot::decode(active.geometryBytes,active.geometryManifest).primitiveCount(); }),name+": converted surface published to viewport");
        compare(name);
    };
    auto evolve=[&](const QString &name) {
        const auto energy=active.stateValues.value("total_energy");
        check(both("g 5"),name+": identical evolution after conversion");
        check(active.stateValues.value("total_energy")!=energy,name+": evolution changes energy");
        compare(name+"-evolved");
        consistent(name);
    };

    // cube: every spelling, each from its form, against typed conversions.
    check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"cube: reload both engines");
    check(both("autodisplay on") && both("r"),"cube: geometry enabled and one refinement");
    compare("cube-linear");
    convert("model.quadratic",{},"quadratic","quadratic","","quadratic",-1,"cube-quadratic");
    evolve("cube-quadratic");
    convert("model.linear",{},"linear","linear","","linear",-1,"cube-linear-from-quadratic");
    convert("model.lagrange",{{"order","2"}},"lagrange 2","lagrange 2","","lagrange",2,"cube-lagrange-2");
    evolve("cube-lagrange-2");
    convert("model.order_prompt",{{"type","3"}},"'M'","'M'","3","lagrange",3,"cube-M-3");
    evolve("cube-M-3");
    convert("model.order_prompt",{{"type","2"}},"'M'","'M'","2","quadratic",-1,"cube-M-2");
    convert("model.order_prompt",{{"type","1"}},"'M'","'M'","1","linear",-1,"cube-M-1");
    convert("model.order",{{"order","lagrange"},{"lagrange_order","4"}},"lagrange 4","lagrange 4","","lagrange",4,"cube-order-lagrange-4");
    convert("model.lagrange",{{"order","1"}},"lagrange 1","lagrange 1","","lagrange",1,"cube-lagrange-1");
    convert("model.order",{{"order","quadratic"}},"quadratic","quadratic","","quadratic",-1,"cube-order-quadratic");
    convert("model.order",{{"order","linear"}},"linear","linear","","linear",-1,"cube-order-linear");
    consistent("cube-final");

    // mound: a constrained film converts to quadratic and Lagrange 2 freshly.
    check(both("load "+Actions::quoteString(root.filePath("fe/mound.fe"))),"mound: reload both engines");
    check(both("autodisplay on"),"mound: geometry enabled");
    compare("mound-linear");
    convert("model.quadratic",{},"quadratic","quadratic","","quadratic",-1,"mound-quadratic");
    evolve("mound-quadratic");
    check(both("load "+Actions::quoteString(root.filePath("fe/mound.fe"))) && both("autodisplay on"),"mound: fresh reload for Lagrange");
    convert("model.lagrange",{{"order","2"}},"lagrange 2","lagrange 2","","lagrange",2,"mound-lagrange-2");
    evolve("mound-lagrange-2");

    // simplex: only lagrange n is an engine conversion there.
    check(both("load "+Actions::quoteString(root.filePath("fe/simplex3.fe"))) && both("autodisplay on"),"simplex: reload both engines");
    for(const auto &id : {"model.linear","model.quadratic","model.order_prompt","model.order"}) {
        const auto revision=active.stateRevision;
        auto form=shell.openActionForm(id); QTest::qWait(40);
        check(form && !form->findChild<QPushButton *>("runButton")->isEnabled() &&
              form->findChild<QLabel *>("actionAvailability")->text().contains("model_order_change"),
              QString(id)+": simplex form disabled with the published capability reason");
        check(!shell.runAction(id,{{"order","linear"},{"type","1"}},"Simplex") && active.stateRevision==revision,
              QString(id)+": simplex dispatcher refuses and sends nothing");
        if(form) form->close();
    }
    convert("model.lagrange",{{"order","2"}},"lagrange 2","lagrange 2","","lagrange",2,"simplex-lagrange-2");
    check(both("g 3"),"simplex: Lagrange 2 evolves in both engines");
    compare("simplex-lagrange-2-evolved");

    // Invalid replies and orders send nothing.
    check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"cube: reload for refusals");
    check(!active.stderrBytes.contains("ERROR") && !second.stderrBytes.contains("ERROR"),"all parity commands accepted without errors");
    script<<"q"<<"q"; save("replay.cmd",script.join('\n').toUtf8()+"\n");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh p1 CLI started");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto errors=cli.readAllStandardError();
    save("cli-stdout.txt",cli.readAllStandardOutput()); save("cli-stderr.txt",errors);
    check(ended && cli.exitCode()==0 && !errors.contains("ERROR"),"fresh CLI replay successful");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": fresh CLI exact parity");
    const auto revision=active.stateRevision;
    for(const auto &v : {"0","-1","21","2; g",""})
        check(!shell.runAction("model.lagrange",{{"order",v}},"Invalid order"),QString("invalid Lagrange order refused: ")+v);
    for(const auto &v : {"0","10","12","2; g",""})
        check(!shell.runAction("model.order_prompt",{{"type",v}},"Invalid M reply"),QString("invalid M reply refused: ")+v);
    check(active.stateRevision==revision && shell.promptPlan.isEmpty() && published("linear",-1),"invalid input sends nothing and creates no prompt plan");
    auto invalid=shell.openActionForm("model.order_prompt"); invalid->setValue("type","10");
    auto *typeBox=invalid->findChild<QSpinBox *>("field_type");
    check(typeBox && typeBox->minimum()==1 && typeBox->maximum()==9 && invalid->value("type")=="9" &&
          invalid->findChild<QLabel *>("commandPreview")->text().contains("Model type: 9"),
          "M form cannot express a two-digit reply the engine would misread"); invalid->close();
    auto lagrangeInvalid=shell.openActionForm("model.lagrange"); lagrangeInvalid->setValue("order","21");
    auto *orderBox=lagrangeInvalid->findChild<QSpinBox *>("field_order");
    check(orderBox && orderBox->minimum()==1 && orderBox->maximum()==20 && lagrangeInvalid->command()=="lagrange 20",
          "Lagrange form cannot express an order outside 1..MAXLAGRANGE"); lagrangeInvalid->close();
    auto block=shell.openActionForm("model.order_prompt"); block->setBlockMode([](const QMap<QString,QString> &) {});
    check(block->command().isEmpty() && !block->findChild<QPushButton *>("runButton")->isEnabled(),"program block refuses the prompted M letter without its reply"); block->close();
    auto lagrangeBlock=shell.openActionForm("model.lagrange"); lagrangeBlock->setBlockMode([](const QMap<QString,QString> &) {});
    lagrangeBlock->setValue("order","3");
    check(lagrangeBlock->command()=="lagrange 3","Lagrange form emits its command as a program block"); lagrangeBlock->close();
    check(typed(active,"M :::= { print 12345 }"),"redefine user M");
    auto builtin=shell.openActionForm("model.order_prompt"); builtin->setValue("type","2");
    QTest::mouseClick(builtin->findChild<QPushButton *>("runButton"),Qt::LeftButton);
    check(settle(active) && shell.promptPlan.isEmpty() && published("quadratic",-1),"built-in M bypasses the user M definition");
    check(shell.runAction(*Actions::find("model.order_prompt"),{{"type","1"}},"Current M definition",true) && settle(active) &&
          shell.promptPlan.isEmpty() && published("quadratic",-1),"explicit user definition runs without conversion or leftover prompt replies");
    shell.grab().save(out.filePath("window.png"));
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    for(const auto &id : ids)
        check(!shell.runAction(id,{{"order","2"},{"type","2"}},"No model"),id+": NO_MODEL refuses");
    check(typed(active,root.filePath("fe/cube.fe")),"reload after model order session");
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

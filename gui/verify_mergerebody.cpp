// 21al1: production selection captures against an independent engine and CLI.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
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
int verifyMergeRebody(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    save("two-triangles.fe", "vertices\n1 0 0 0\n2 1 0 0\n3 0 1 0\n4 0 0 .2\n5 1 0 .2\n6 0 1 .2\nedges\n1 1 2\n2 2 3\n3 3 1\n4 4 5\n5 5 6\n6 6 4\nfaces\n1 1 2 3\n2 4 5 6\nread\n");
    QStringList script,reports;
    auto both=[&](const QString &text) { script<<text; return typed(active,text) && typed(second,text); };
    const QString report="{ printf \"energy %.17g\\n\", total_energy; list vertices; list edges; list facets; list bodies }";
    auto compare=[&](const QString &name) {
        const QString a=out.filePath(name+"-gui.txt"),b=out.filePath(name+"-typed.txt");
        check(typed(active,report+" >>> "+Actions::quoteString(a)) && typed(second,report+" >>> "+Actions::quoteString(b)),name+": complete lists and energy reported");
        check(!read(a).isEmpty() && read(a)==read(b),name+": exact energy and complete oriented list parity");
        for(const auto &key : {"counts","total_energy","bodies"})
            check(active.stateValues.value(key)==second.stateValues.value(key),name+": published "+key+" equal");
        save(name+"-state.json",QJsonDocument(active.stateValues).toJson());
        script<<report+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt")); reports<<name;
    };
    auto select=[&](int type,int ordinal,bool inverted=false) {
        const auto pages=active.elementPages;
        if(!shell.requestElementPage(type,0) || !wait([&] { return active.elementPages>pages; })) return false;
        quint64 packed=0;
        for(const auto &v : active.elementPage.value("elements").toArray()) {
            const auto entry=v.toObject();
            if(entry.value("ordinal").toString().toInt()==ordinal) packed=entry.value("id").toString().toULongLong();
        }
        // Evolver's packed orientation bit, as exercised by phase 12.
        if(inverted) packed ^= 0x08000000ULL;
        shell.selectElement(type,packed,-1,"21al1 real element browser");
        return wait([&] { return shell.selection.isSet() && !shell.selectionStale &&
            shell.selection.ordinal==quint64(ordinal) && shell.selection.inverted==inverted &&
            shell.selection.revision==active.stateRevision; });
    };
    auto capture=[&](ActionForm *form,const QString &id,int type,int ordinal,bool inverted=false) {
        check(select(type,ordinal,inverted),id+": engine confirms typed oriented selection");
        form->refresh();
        auto button=form->findChild<QPushButton *>("capture_"+id);
        check(button && button->isEnabled(),id+": production capture control enabled");
        if(button) QTest::mouseClick(button,Qt::LeftButton);
    };
    for(const auto &type : {QString("vertex"),QString("edge"),QString("facet")}) {
        const auto *spec=Actions::find("mesh."+type+"_merge");
        const QUrl manual(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),type+": local manual anchor exists");
        check(both("load "+Actions::quoteString(out.filePath("two-triangles.fe"))) && both("autodisplay on"),type+": load disconnected soapfilm fixture");
        auto form=shell.openActionForm(spec->id);
        check(form && form->isVisible() && !form->findChild<QPushButton *>("runButton")->isEnabled(),type+": guided form refuses missing captures");
        const int t=elementTypeFromWord(type),b=type=="vertex"?4:type=="edge"?4:2;
        capture(form,"first",t,1);
        const auto first=form->value("first");
        capture(form,"second",t,b,type!="vertex");
        check(form->value("first")==first,type+": selecting second never retargets first");
        const auto command=type+"_merge(1,"+(type=="vertex"?"":"-")+QString::number(b)+")";
        check(form->command()==command,type+": exact signed integer preview");
        check(form->findChild<QLineEdit *>("edit_first")->isReadOnly(),type+": operand cannot be typed over");
        if(type=="vertex") {
            check(active.stateGeneration==second.stateGeneration && active.stateRevision==second.stateRevision,
                "independent session reuses generation and revision numbers");
            const auto captured=form->values();
            shell.attachEngine(&second);
            check(!shell.runAction(spec->id,captured,"Different engine session"),
                "same generation and revision in another real engine session refuse captures");
            shell.attachEngine(&active); form->refresh();
        }
        const auto counts=active.stateValues.value("counts"); const auto geometry=active.geometrySnapshots;
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        check(settle(active),type+": production guided merge finishes");
        script<<command; check(typed(second,command),type+": independent typed merge finishes");
        check(active.stateValues.value("counts")!=counts,type+": merge actually changes topology");
        check(wait([&] { return active.geometrySnapshots>geometry && shell.viewport->hasSnapshot() &&
            shell.viewport->snapshot().primitiveCount()==Snapshot::decode(active.geometryBytes,active.geometryManifest).primitiveCount(); }),type+": merged geometry reaches viewport");
        compare(type+"-merged");
        check(both("check"),type+": engine connectivity and orientation check");
        const auto consistency=out.filePath(type+"-consistency.txt");
        check(typed(active,"print check_count >>> "+Actions::quoteString(consistency)) && read(consistency).trimmed()=="0",type+": zero consistency count");
        shell.grab().save(out.filePath(type+"-window.png"));
    }
    for(const auto &type : {QString("edge"),QString("facet")}) {
        check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))) && both("autodisplay on"),type+": cube orientation baseline");
        compare(type+"-orientation-before");
        const auto energy=active.stateValues.value("total_energy"),bodies=active.stateValues.value("bodies");
        auto form=shell.openActionForm("mesh.reverse_orientation");
        capture(form,"element",elementTypeFromWord(type),1,true);
        const auto command="reverse_orientation "+type+"[1]";
        check(form->command()==command,type+": orientation generator names selected source");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<command; check(settle(active) && typed(second,command),type+": guided and typed reversal finish");
        check(active.stateValues.value("total_energy")==energy && active.stateValues.value("bodies")==bodies,type+": reversal preserves exact energy and oriented volume");
        compare(type+"-reversed");
        check(read(out.filePath(type+"-orientation-before-gui.txt"))!=read(out.filePath(type+"-reversed-gui.txt")),
            type+": reversal actually changes oriented element lists");
        check(both("check"),type+": reversal connectivity check");
        const auto path=out.filePath(type+"-reverse-consistency.txt");
        check(typed(active,"print check_count >>> "+Actions::quoteString(path)) && read(path).trimmed()=="0",type+": reversal consistency zero");
    }
    check(both("load "+Actions::quoteString(root.filePath("fe/twointor.fe"))) && both("autodisplay on"),"foam loaded in both engines");
    check(both("r") && both("g 2"),"foam refinement and evolution before reconstruction");
    const auto before=active.stateValues.value("counts"); const auto geometry=active.geometrySnapshots;
    auto rebody=shell.openActionForm("mesh.rebody");
    check(rebody->command()=="rebody","whole-model rebody preview independent of selection");
    QTest::mouseClick(rebody->findChild<QPushButton *>("runButton"),Qt::LeftButton);
    script<<"rebody"; check(settle(active) && typed(second,"rebody"),"guided and typed foam reconstruction finishes");
    check(active.stateValues.value("counts")==before,"connected foam rebody preserves element and body counts");
    // REBODY_ updates content without setting recalc_flag: explicitly request graphics.
    // With autodisplay on, show captures immediately; off, it enters graphics.
    check(both("connected_cells"),"choose connected torus display before graphics entry");
    check(both("autodisplay off"),"disable autodisplay for explicit rebody graphics prompt");
    check(shell.runAction("display.open",{},"Show rebody result") && wait([&] { return active.inputContext()=="graphics"; }) &&
        shell.dispatchAnswer("q","Leave rebody graphics",shell.currentPrompt()) && settle(active),"existing View control shows rebody result");
    script<<"show"<<"q";
    check(second.submit("show") && wait([&] { return second.inputContext()=="graphics"; }) &&
        typed(second,"q"),"independent typed foam display finishes");
    check(wait([&] { return active.geometrySnapshots>geometry && shell.viewport->hasSnapshot() &&
        active.geometryGeneration==active.stateGeneration && shell.viewport->snapshot().primitiveCount()==
        Snapshot::decode(active.geometryBytes,active.geometryManifest).primitiveCount(); }),"foam rebody reaches real viewport");
    check(both("autodisplay on"),"restore autodisplay after explicit rebody display");
    compare("foam-rebody");
    check(both("check"),"foam connectivity and orientation check");
    const auto consistency=out.filePath("foam-consistency.txt");
    check(typed(active,"print check_count >>> "+Actions::quoteString(consistency)) && read(consistency).trimmed()=="0","foam consistency zero");
    shell.grab().save(out.filePath("foam-window.png"));
    // Two disconnected closed cubes assigned to one original body, to force a split.
    QByteArray split("vertices\n");
    const int xyz[8][3]={{0,0,0},{1,0,0},{1,1,0},{0,1,0},{0,0,1},{1,0,1},{1,1,1},{0,1,1}};
    for(int copy=0;copy<2;++copy) for(int v=0;v<8;++v)
        split+=QString("%1 %2 %3 %4\n").arg(copy*8+v+1).arg(xyz[v][0]+copy*2).arg(xyz[v][1]).arg(xyz[v][2]).toUtf8();
    split+="edges\n";
    const int endpoints[12][2]={{1,2},{2,3},{3,4},{4,1},{5,6},{6,7},{7,8},{8,5},{1,5},{2,6},{3,7},{4,8}};
    for(int copy=0;copy<2;++copy) for(int e=0;e<12;++e)
        split+=QString("%1 %2 %3\n").arg(copy*12+e+1).arg(endpoints[e][0]+copy*8).arg(endpoints[e][1]+copy*8).toUtf8();
    split+="faces\n";
    const int loops[6][4]={{1,10,-5,-9},{2,11,-6,-10},{3,12,-7,-11},{4,9,-8,-12},{5,6,7,8},{-4,-3,-2,-1}};
    for(int copy=0;copy<2;++copy) for(int f=0;f<6;++f) {
        split+=QString::number(copy*6+f+1).toUtf8();
        for(int e : loops[f]) split+=' '+QString::number(e+(e<0?-1:1)*copy*12).toUtf8();
        split+='\n';
    }
    split+="bodies\n1 1 2 3 4 5 6 7 8 9 10 11 12 volume 2\nread\n";
    save("disconnected-body.fe",split);
    check(both("load "+Actions::quoteString(out.filePath("disconnected-body.fe"))) && both("autodisplay on"),"disconnected closed body fixture loads");
    compare("split-before");
    auto splitForm=shell.openActionForm("mesh.rebody");
    QTest::mouseClick(splitForm->findChild<QPushButton *>("runButton"),Qt::LeftButton);
    script<<"rebody"; check(settle(active) && typed(second,"rebody"),"guided and typed disconnected rebody finish");
    check(active.stateValues.value("counts").toObject().value("bodies").toString()=="2","rebody creates second connected body");
    compare("split-after");
    check(both("check"),"disconnected rebody connectivity and orientation check");
    const auto splitCheck=out.filePath("split-consistency.txt");
    check(typed(active,"print check_count >>> "+Actions::quoteString(splitCheck)) && read(splitCheck).trimmed()=="0","split body consistency zero");
    script<<"q"<<"q";
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh p1 CLI started");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    save("cli-stdout.txt",cli.readAllStandardOutput()); const auto errors=cli.readAllStandardError(); save("cli-stderr.txt",errors);
    check(ended && cli.exitCode()==0 && !errors.contains("ERROR"),"fresh CLI replay successful");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": exact fresh CLI parity");
    // Refusals exercise the production dispatcher, not just disabled buttons.
    check(typed(active,"load "+Actions::quoteString(out.filePath("two-triangles.fe"))),"reload for identity refusals");
    auto same=shell.openActionForm("mesh.vertex_merge"); capture(same,"first",0,1); capture(same,"second",0,1);
    check(same->command().isEmpty() && !shell.runAction("mesh.vertex_merge",same->values(),"Same element"),"same source element refused in form and dispatcher"); same->close();
    auto stale=shell.openActionForm("mesh.vertex_merge"); capture(stale,"first",0,1); capture(stale,"second",0,4);
    auto staleValues=stale->values();
    check(typed(active,"refine edge[1]"),"topology change retires captured revisions");
    stale->refresh(); const auto revision=active.stateRevision;
    check(stale->command().isEmpty() && !shell.runAction("mesh.vertex_merge",staleValues,"Stale revision") && active.stateRevision==revision,"revision-stale captures send nothing");
    check(typed(active,"load "+Actions::quoteString(out.filePath("two-triangles.fe"))),"reload reuses ordinals in new generation");
    check(!shell.runAction("mesh.vertex_merge",staleValues,"Stale generation"),"generation-stale captures cannot edit recycled IDs"); stale->close();
    auto fresh=shell.openActionForm("mesh.vertex_merge"); capture(fresh,"first",0,1); capture(fresh,"second",0,4);
    auto freshValues=fresh->values();
    auto forged=freshValues; forged["first"]="2";
    check(!shell.runAction("mesh.vertex_merge",forged,"Forged identity"),"modified operand cannot bypass current captured identity");
    check(!shell.runAction("mesh.vertex_merge",{{"first","1"},{"second","4"}},"Unconfirmed IDs"),"raw ordinal IDs cannot bypass confirmation");
    fresh->close();
    auto wrong=shell.openActionForm("mesh.vertex_merge"); check(select(1,1),"wrong-type edge selected"); wrong->refresh();
    check(!wrong->findChild<QPushButton *>("capture_first")->isEnabled(),"vertex form refuses wrong selection type"); wrong->close();
    auto block=shell.openActionForm("mesh.vertex_merge"); block->setBlockMode([](const QMap<QString,QString> &) {});
    check(block->command().isEmpty(),"runtime capture cannot silently become an unbound program block"); block->close();
    const QUrl manual(Actions::manualUrl(*Actions::find("mesh.reverse_orientation"),Actions::documentationRoot()));
    check(read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),"reverse orientation manual exists");
    const QUrl bodyManual(Actions::manualUrl(*Actions::find("mesh.rebody"),Actions::documentationRoot()));
    check(read(bodyManual.toLocalFile()).contains(("name=\""+bodyManual.fragment()+"\"").toUtf8()),"rebody manual exists");
    check(typed(active,"load "+Actions::quoteString(root.filePath("fe/simplex3.fe"))),"simplex model loads");
    check(!shell.runAction("mesh.rebody",{},"Simplex"),"published simplex capability refuses rebody");
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    for(const auto &id : {"mesh.vertex_merge","mesh.edge_merge","mesh.facet_merge","mesh.reverse_orientation","mesh.rebody"})
        check(!shell.runAction(id,{},"No model"),QString(id)+": NO_MODEL refusal");
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

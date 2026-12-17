// 21am2: guided new_vertex, new_edge, new_facet and new_body forms against an
// independent engine and a fresh CLI replay.
#include "actions.h"
#include "engine.h"
#include "selection.h"
#include "shell.h"
#include "viewport.h"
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
#include <QRegularExpression>
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtTest/QTest>

namespace {
QByteArray read(const QString &path) {
    QFile f(path); return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
// The bare integers an engine printed, in order: the IDs `print new_*` returns.
QStringList printedIds(const QByteArray &bytes)
{
    QStringList ids;
    static const QRegularExpression line("(?:^|Enter command:)[ \\t]*([0-9]+)[ \\t]*\\r?$",
                                         QRegularExpression::MultilineOption);
    auto it=line.globalMatch(QString::fromUtf8(bytes));
    while(it.hasNext()) ids << it.next().captured(1);
    return ids;
}
}
int verifyElementCreation(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    QStringList script,reports,guiIds,typedIds;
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
    auto consistent=[&](const QString &name) {
        check(both("check"),name+": engine connectivity and orientation check");
        const auto path=out.filePath(name+"-consistency.txt");
        check(typed(active,"print check_count >>> "+Actions::quoteString(path)) && read(path).trimmed()=="0",name+": zero consistency count");
    };
    auto select=[&](int type,int ordinal,bool inverted=false) {
        // A selection query answered earlier can arrive first, so wait for
        // the page of this type that holds the ordinal.
        quint64 packed=0;
        auto find=[&] {
            for(const auto &v : active.elementPage.value("elements").toArray()) {
                const auto entry=v.toObject();
                if(entry.value("type").toString()==elementTypeWord(type) && entry.value("valid").toBool() &&
                   entry.value("ordinal").toString().toInt()==ordinal) packed=entry.value("id").toString().toULongLong();
            }
            return packed!=0;
        };
        // Pages are bounded by the engine, so walk them to the ordinal.
        quint64 offset=0;
        for(int attempt=0;attempt<20 && !packed;++attempt) {
            const auto pages=active.elementPages;
            if(!shell.requestElementPage(type,offset)) return false;
            if(!wait([&] { return active.elementPages>pages &&
                active.elementPage.value("elements").toArray().first().toObject().value("type").toString()==elementTypeWord(type); }))
                continue;
            if(find()) break;
            if(!active.elementPage.value("more").toBool()) break;
            offset=active.elementPage.value("next_offset").toString().toULongLong();
        }
        // Evolver's packed orientation bit, as exercised by phase 12 and 21al1.
        if(inverted) packed ^= 0x08000000ULL;
        shell.selectElement(type,packed,-1,"21am2 real element browser");
        const bool ok=wait([&] { return shell.selection.isSet() && !shell.selectionStale &&
            shell.selection.ordinal==quint64(ordinal) && shell.selection.inverted==inverted &&
            shell.selection.revision==active.stateRevision; });
        if(!ok) save(QString("select-%1-%2.json").arg(type).arg(ordinal),QJsonDocument(active.elementPage).toJson());
        if(!ok) log<<"  select "<<type<<' '<<ordinal<<" page "<<active.elementPage.value("elements").toArray().size()
                  <<" packed "<<packed<<" selection "<<shell.selection.ordinal<<" stale "<<shell.selectionStale
                  <<" note "<<shell.selectionNote<<'\n';
        return ok;
    };
    auto capture=[&](ActionForm *form,const QString &id,int type,int ordinal,bool inverted=false) {
        check(select(type,ordinal,inverted),form->windowTitle()+" "+id+": engine confirms typed oriented selection");
        form->refresh();
        auto button=form->findChild<QPushButton *>("capture_"+id);
        check(button && button->isEnabled(),form->windowTitle()+" "+id+": production capture control enabled");
        if(button) QTest::mouseClick(button,Qt::LeftButton);
    };
    auto setChoice=[&](ActionForm *form,const QString &id,const QString &value) {
        form->setValue(id,value); return form->value(id)==value;
    };
    auto problem=[&](ActionForm *form) { return form->findChild<QLabel *>("commandProblem")->text(); };
    // Run the form, send the same text typed to the second engine, and
    // require both to print the expected new ID.
    auto run=[&](ActionForm *form,const QString &expected,const QString &id,const QString &name) {
        check(form->command()==expected,name+": exact preview "+expected);
        check(form->findChild<QLabel *>("commandPreview")->text().contains(expected),name+": preview shown to the user");
        const auto a=active.stdoutBytes.size(),b=second.stdoutBytes.size();
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<expected;
        check(settle(active) && typed(second,expected),name+": guided and typed command finish");
        const auto ga=printedIds(active.stdoutBytes.mid(a)),gb=printedIds(second.stdoutBytes.mid(b));
        check(ga==QStringList{id} && gb==ga,name+": both engines report new ID "+id+" (form "+ga.join(',')+", typed "+gb.join(',')+")");
        guiIds<<ga; typedIds<<gb;
    };
    // A command the engine refuses changes no element and no energy.
    auto refused=[&](ActionForm *form,const QString &expected,const QString &error,const QString &name) {
        check(form->command()==expected,name+": exact preview "+expected);
        const auto counts=active.stateValues.value("counts"),energy=active.stateValues.value("total_energy");
        const auto a=active.stderrBytes.size()+active.stdoutBytes.size();
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        check(settle(active) && typed(second,expected),name+": guided and typed command return to the prompt");
        script<<expected;
        const auto said=active.stderrBytes+active.stdoutBytes;
        check(active.stderrBytes.contains(error.toUtf8()) && second.stderrBytes.contains(error.toUtf8()),
              name+": both engines refuse with "+error);
        check(said.size()>a && active.stateValues.value("counts")==counts &&
              active.stateValues.value("total_energy")==energy &&
              second.stateValues.value("counts")==counts,name+": refusal keeps published counts and energy");
    };
    const QStringList ids={"model.new_vertex","model.new_edge","model.new_facet","model.new_body"};
    for(const auto &id : ids) {
        const auto spec=Actions::find(id);
        check(spec && spec->menu=="Model",id+": Model menu registry action");
        const QUrl manual(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(manual.fragment()==id.section('.',1) &&
              read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),id+": local manual anchor exists");
        check(spec->coverageRow=="model.create_elements",id+": closes the element creation coverage row");
    }

    // 1. Vertices from coordinates, including an expression.
    check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))) && both("autodisplay on"),"cube in both engines");
    compare("cube-before");
    auto form=shell.openActionForm("model.new_facet");
    check(form->value("ids").isEmpty() && form->command().isEmpty() && problem(form).contains("closed loop") &&
          !form->findChild<QPushButton *>("runButton")->isEnabled(),"no guessed facet boundary on a fresh cube");
    form->setValue("ids","1 2 3");
    refused(form,"print new_facet(1,2,3)","ERROR 2013","last edge does not return to the first tail");
    compare("cube-open-loop");
    check(read(out.filePath("cube-before-gui.txt"))==read(out.filePath("cube-open-loop-gui.txt")),
          "open loop leaves all oriented lists and energy unchanged");
    form=shell.openActionForm("model.new_vertex");
    check(form && form->isVisible(),"vertex form opens");
    form->setValue("coordinates","0, 0");
    check(form->command().isEmpty() && problem(form).contains("exactly 3") &&
          !form->findChild<QPushButton *>("runButton")->isEnabled(),"two coordinates in 3D refused before sending (engine ERROR 2217)");
    form->setValue("coordinates","0, 0; q");
    check(form->command().isEmpty(),"a second command in a coordinate is refused");
    form->setValue("coordinates","0, , 2");
    check(form->command().isEmpty() && problem(form).contains("Coordinate 2"),"an empty coordinate is refused");
    form->setValue("coordinates","0, 0, 2");
    run(form,"print new_vertex(0,0,2)","15","vertex 15");
    form=shell.openActionForm("model.new_vertex");
    form->setValue("coordinates","1, 0, max(vertex,z)+1");
    run(form,"print new_vertex(1,0,max(vertex,z)+1)","16","vertex 16 from an expression");
    form=shell.openActionForm("model.new_vertex");
    form->setValue("coordinates","0.5,1,2");
    run(form,"print new_vertex(0.5,1,2)","17","vertex 17");
    compare("cube-vertices");

    // 2. Edges from typed and captured vertices; refusals.
    form=shell.openActionForm("model.new_edge");
    check(form && !form->findChild<QWidget *>("field_tail_vertex")->isVisibleTo(form),"edge form opens on typed IDs");
    form->setValue("tail","15"); form->setValue("head","15");
    check(form->command().isEmpty() && problem(form).contains("different"),"an edge from a vertex to itself is refused");
    form->setValue("head","16");
    run(form,"print new_edge(15,16)","37","typed edge 37");
    form=shell.openActionForm("model.new_edge");
    check(setChoice(form,"source","captured vertices") && form->command().isEmpty() &&
          !form->findChild<QPushButton *>("runButton")->isEnabled(),"captured source refuses missing captures");
    capture(form,"tail_vertex",0,16);
    capture(form,"head_vertex",0,16);
    check(form->command().isEmpty() && problem(form).contains("different"),"the same captured vertex twice is refused");
    capture(form,"head_vertex",0,17);
    check(form->findChild<QLineEdit *>("edit_tail_vertex")->isReadOnly(),"captured operand cannot be typed over");
    run(form,"print new_edge(16,17)","38","captured edge 38");
    form=shell.openActionForm("model.new_edge");
    form->setValue("tail","15"); form->setValue("head","17");
    run(form,"print new_edge(15,17)","39","typed edge 39");
    form=shell.openActionForm("model.new_edge");
    form->setValue("tail","15"); form->setValue("head","999");
    refused(form,"print new_edge(15,999)","ERROR 2010","missing head vertex");

    // 3. Facets: refused loops, a captured oriented loop, a typed quad.
    form=shell.openActionForm("model.new_facet");
    check(form && form->isVisible(),"facet form opens on typed IDs");
    form->setValue("ids","37 38");
    check(form->command().isEmpty() && problem(form).contains("at least three"),"two-edge soapfilm loop refused before sending");
    form->setValue("ids","37 -37 38");
    check(form->command().isEmpty() && problem(form).contains("twice"),"repeated edge refused before sending");
    form->setValue("ids","37 0 38");
    check(form->command().isEmpty(),"edge 0 refused before sending");
    form->setValue("ids","37, -39, 38");
    refused(form,"print new_facet(37,-39,38)","ERROR 2012","malformed loop (edge -39 does not start at the head of 37)");
    compare("cube-refused");
    form=shell.openActionForm("model.new_facet");
    check(setChoice(form,"loop","3 captured edges") && !form->findChild<QWidget *>("field_ids")->isVisibleTo(form) &&
          !form->findChild<QWidget *>("field_edge4")->isVisibleTo(form),"three capture slots shown");
    capture(form,"edge1",1,37);
    capture(form,"edge2",1,38);
    capture(form,"edge3",1,37);
    check(form->command().isEmpty() && problem(form).contains("once"),"the same captured edge twice is refused");
    capture(form,"edge3",1,39,true);
    check(form->value("edge3")=="-39","reversed edge keeps its picked orientation");
    auto geometry=active.geometrySnapshots;
    run(form,"print new_facet(37,38,-39)","25","captured oriented loop facet 25");
    check(active.stateValues.value("counts").toObject().value("facets").toString()=="25",
          "triangle adds exactly one facet to the 24 cube facets");
    compare("cube-triangle");
    check(wait([&] { return active.geometrySnapshots>geometry && shell.viewport->hasSnapshot() &&
        shell.viewport->snapshot().primitiveCount()==Snapshot::decode(active.geometryBytes,active.geometryManifest).primitiveCount(); }),
        "new facet geometry reaches the viewport");
    check(typed(active,"print facet[25].area >>> "+Actions::quoteString(out.filePath("facet25-area.txt"))) &&
          !read(out.filePath("facet25-area.txt")).trimmed().isEmpty(),"new facet has an engine area");
    QStringList square={"0, 0, 3","1, 0, 3","1, 1, 3","0, 1, 3"};
    for(int k=0;k<4;++k) {
        form=shell.openActionForm("model.new_vertex"); form->setValue("coordinates",square[k]);
        QString sent=square[k]; sent.remove(' ');
        run(form,"print new_vertex("+sent+")",QString::number(18+k),QString("square vertex %1").arg(18+k));
    }
    const QList<QPair<int,int>> sides={{18,19},{19,20},{20,21},{18,21}};
    for(int k=0;k<4;++k) {
        form=shell.openActionForm("model.new_edge");
        form->setValue("tail",QString::number(sides[k].first)); form->setValue("head",QString::number(sides[k].second));
        run(form,QString("print new_edge(%1,%2)").arg(sides[k].first).arg(sides[k].second),
            QString::number(40+k),QString("square edge %1").arg(40+k));
    }
    form=shell.openActionForm("model.new_facet");
    form->setValue("ids","40 41 42 -43");
    run(form,"print new_facet(40,41,42,-43)","26","typed quad, triangulated; ID is the original");
    check(typed(active,"print sum(facets where original == 26, 1) >>> "+Actions::quoteString(out.filePath("quad-facets.txt"))) &&
          read(out.filePath("quad-facets.txt")).trimmed()=="4","quad triangulated into four facets around a central vertex");

    // 4. A body.
    form=shell.openActionForm("model.new_body");
    check(form && form->isVisible() && form->command()=="print new_body","body form previews print new_body");
    run(form,"print new_body","2","body 2");
    compare("cube-created");
    consistent("cube-created");
    check(both("g 2"),"evolve the cube with the created elements");
    compare("cube-evolved");
    consistent("cube-evolved");
    shell.grab().save(out.filePath("created-window.png"));

    // 5. The simplex model: vertices of a facet, four coordinates.
    check(both("load "+Actions::quoteString(root.filePath("fe/simplex3.fe"))) && both("autodisplay on"),"simplex3 in both engines");
    form=shell.openActionForm("model.new_vertex");
    form->setValue("coordinates","1, 1, 1");
    check(form->command().isEmpty() && problem(form).contains("exactly 4"),"three coordinates in 4D refused");
    form->setValue("coordinates","1, 1, 1, 1");
    run(form,"print new_vertex(1,1,1,1)","6","simplex vertex 6");
    form=shell.openActionForm("model.new_facet");
    form->setValue("ids","2 3 4");
    check(form->command().isEmpty() && problem(form).contains("exactly 4 vertices"),"wrong simplex vertex count refused");
    form->setValue("ids","2 3 -4 6");
    check(form->command().isEmpty() && problem(form).contains("positive"),"negative simplex vertex refused");
    check(shell.elementCreationProblem(*Actions::find("model.new_facet"),{{"loop","3 captured edges"}}).contains("simplex model"),
          "captured edges refused in the simplex model");
    form->setValue("ids","2 3 4 6");
    run(form,"print new_facet(2,3,4,6)","6","simplex facet 6");
    compare("simplex-created");
    check(both("g 2"),"evolve the simplex");
    compare("simplex-evolved");

    // Fresh CLI replay of every command both engines received.
    script<<"q"<<"q";
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh p1 CLI started");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto cliOut=cli.readAllStandardOutput(); save("cli-stdout.txt",cliOut);
    const auto errors=cli.readAllStandardError(); save("cli-stderr.txt",errors);
    check(ended && cli.exitCode()==0,"fresh CLI replay successful");
    check(errors.count("ERROR")==3 && errors.contains("ERROR 2010") && errors.contains("ERROR 2012") &&
          errors.contains("ERROR 2013"),"fresh CLI refuses exactly the three refused commands");
    check(printedIds(cliOut)==guiIds && typedIds==guiIds,"fresh CLI prints the same new IDs in order: "+guiIds.join(' '));
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() &&
        read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": exact fresh CLI parity");

    // Stale and forged selections are refused by the form and the dispatcher.
    check(typed(active,"load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"reload cube");
    auto stale=shell.openActionForm("model.new_edge");
    setChoice(stale,"source","captured vertices");
    capture(stale,"tail_vertex",0,1); capture(stale,"head_vertex",0,3);
    auto staleValues=stale->values();
    check(stale->command()=="print new_edge(1,3)","fresh vertex captures preview");
    check(typed(active,"g 1"),"evolution retires the captured revision");
    stale->refresh(); auto revision=active.stateRevision; auto counts=active.stateValues.value("counts");
    check(stale->command().isEmpty() && !stale->findChild<QPushButton *>("runButton")->isEnabled() &&
          !shell.runAction("model.new_edge",staleValues,"Stale revision") && active.stateRevision==revision &&
          active.stateValues.value("counts")==counts,"revision-stale capture sends nothing");
    check(typed(active,"load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"reload reuses ordinals in a new generation");
    check(!shell.runAction("model.new_edge",staleValues,"Stale generation"),"generation-stale capture cannot create from recycled IDs");
    stale->close();
    auto loop=shell.openActionForm("model.new_facet");
    setChoice(loop,"loop","3 captured edges");
    capture(loop,"edge1",1,1); capture(loop,"edge2",1,2); capture(loop,"edge3",1,3);
    auto forged=loop->values(); forged["edge3"]="-3";
    check(!shell.runAction("model.new_facet",forged,"Forged orientation"),"flipped orientation cannot bypass its captured identity");
    check(!shell.runAction("model.new_facet",{{"loop","3 captured edges"},{"edge1","1"},{"edge2","2"},{"edge3","3"}},"Unconfirmed"),
          "raw edge IDs cannot bypass confirmation");
    check(typed(active,"g 1"),"evolution retires the captured loop");
    revision=active.stateRevision; counts=active.stateValues.value("counts");
    check(!shell.runAction("model.new_facet",loop->values(),"Stale loop") && active.stateValues.value("counts")==counts,
          "revision-stale captured loop sends nothing");
    loop->close();
    auto block=shell.openActionForm("model.new_edge"); block->setBlockMode([](const QMap<QString,QString> &) {});
    block->setValue("tail","1"); block->setValue("head","2");
    check(block->command()=="print new_edge(1,2)","typed edge can be a program block");
    block->setValue("source","captured vertices");
    check(block->command().isEmpty(),"runtime capture cannot silently become an unbound program block"); block->close();
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    check(!shell.runAction("model.new_vertex",{{"coordinates","0,0,0"}},"No model"),"vertex: NO_MODEL refusal");
    check(!shell.runAction("model.new_edge",{{"source","typed vertex IDs"},{"tail","1"},{"head","2"}},"No model"),"edge: NO_MODEL refusal");
    check(!shell.runAction("model.new_facet",{{"loop","typed IDs"},{"ids","1 2 3"}},"No model"),"facet: NO_MODEL refusal");
    check(!shell.runAction("model.new_body",{},"No model"),"body: NO_MODEL refusal");
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

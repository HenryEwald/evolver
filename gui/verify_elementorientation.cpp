// 21an: guided reverse_orientation, wrap_vertex, frontbody/backbody and the
// bare, hit_partner, no_refine, noncontent and nodisplay flags against an
// independent engine and a fresh CLI replay.
#include "actions.h"
#include "engine.h"
#include "selection.h"
#include "shell.h"
#include "viewport.h"
#include <QAction>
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
int verifyElementOrientation(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    // Both engines print the same value to their own files.
    auto printed=[&](const QString &expression,const QString &name) {
        const QString a=out.filePath(name+"-gui.txt"),b=out.filePath(name+"-typed.txt");
        script<<"print "+expression+" >>> "+Actions::quoteString(out.filePath(name+"-cli.txt"));
        if(!typed(active,"print "+expression+" >>> "+Actions::quoteString(a)) ||
           !typed(second,"print "+expression+" >>> "+Actions::quoteString(b))) return QString("<not printed>");
        reports<<name;
        return read(a)==read(b)?QString::fromUtf8(read(a)).trimmed():QString("<differs>");
    };
    auto select=[&](int type,int ordinal) {
        quint64 packed=0;
        auto find=[&] {
            for(const auto &v : active.elementPage.value("elements").toArray()) {
                const auto entry=v.toObject();
                if(entry.value("type").toString()==elementTypeWord(type) && entry.value("valid").toBool() &&
                   entry.value("ordinal").toString().toInt()==ordinal) packed=entry.value("id").toString().toULongLong();
            }
            return packed!=0;
        };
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
        shell.selectElement(type,packed,-1,"21an real element browser");
        return wait([&] { return shell.selection.isSet() && !shell.selectionStale &&
            shell.selection.ordinal==quint64(ordinal) && !shell.selectionEntry.isEmpty() &&
            shell.selection.revision==active.stateRevision; });
    };
    auto capture=[&](ActionForm *form,const QString &id,int type,int ordinal) {
        check(select(type,ordinal),form->windowTitle()+" "+id+": engine confirms the selection");
        form->refresh();
        auto button=form->findChild<QPushButton *>("capture_"+id);
        check(button && button->isEnabled(),form->windowTitle()+" "+id+": production capture control enabled");
        if(button) QTest::mouseClick(button,Qt::LeftButton);
    };
    auto current=[&](ActionForm *form) { return form->findChild<QLabel *>("currentValue")->text(); };
    auto problem=[&](ActionForm *form) { return form->findChild<QLabel *>("commandProblem")->text(); };
    auto open=[&](const QString &id,const QMap<QString,QString> &values) {
        auto form=shell.openActionForm(id);
        for(auto it=values.cbegin();it!=values.cend();++it) form->setValue(it.key(),it.value());
        return form;
    };
    // Run the form; the second engine gets the same text typed (or a typed
    // synonym), and both must return to the prompt without an error.
    auto run=[&](ActionForm *form,const QString &expected,const QString &name,QString typedText=QString()) {
        if(typedText.isEmpty()) typedText=expected;
        check(form->command()==expected,name+": exact preview "+expected+" (got "+form->command()+")");
        check(form->findChild<QLabel *>("commandPreview")->text().contains(expected),name+": preview shown to the user");
        const auto a=active.stderrBytes.size(),b=second.stderrBytes.size();
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        script<<typedText;
        check(settle(active) && typed(second,typedText),name+": guided and typed command finish");
        check(!active.stderrBytes.mid(a).contains("ERROR") && !second.stderrBytes.mid(b).contains("ERROR"),name+": no engine error");
    };
    // The value a fresh capture shows after the change.
    auto shown=[&](const QString &id,const QString &param,int type,int ordinal,const QMap<QString,QString> &values) {
        auto form=open(id,values);
        capture(form,param,type,ordinal);
        const auto text=current(form); form->close(); return text;
    };

    const QStringList ids={"model.reverse_orientation","model.wrap_vertex","model.frontbody","model.backbody",
                           "model.bare","model.hit_partner","model.no_refine","model.noncontent","model.nodisplay"};
    for(const auto &id : ids) {
        const auto spec=Actions::find(id);
        check(spec && spec->menu=="Model" && shell.findChild<QAction *>("action_"+id),id+": Model menu registry action");
        const QUrl manual(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(!manual.fragment().isEmpty() &&
              read(manual.toLocalFile()).contains(("name=\""+manual.fragment()+"\"").toUtf8()),
              id+": local manual anchor exists ("+QFileInfo(manual.toLocalFile()).fileName()+"#"+manual.fragment()+")");
        check(spec->coverageRow=="model.orientation_and_wrap",id+": closes the orientation and wrap coverage row");
    }
    check(read(root.filePath("doc/elements.htm")).contains("name=\"no_display\""),"no_display synonym has its manual anchor");
    for(const auto &p : Actions::find("model.bare")->parameters)
        if(p.id=="element") check(p.choices==QStringList{"vertices","edges"},"bare offers only vertices and edges (the engine sets a facet's bit silently)");

    // 1. Flags on the cube, each shown before and after from the published state.
    check(both("load "+Actions::quoteString(root.filePath("fe/cube.fe"))) && both("autodisplay on"),"cube in both engines");
    compare("cube-before");
    const QMap<QString,QString> selected={{"scope","confirmed selection"},{"operation","set"}};
    auto form=open("model.bare",selected);
    check(!form->findChild<QLabel *>("currentValue")->text().isEmpty(),"bare form shows a current-value line");
    capture(form,"operand",0,1);
    check(current(form)=="Current: vertex[1] bare no","bare: current published value shown ("+current(form)+")");
    run(form,"set vertex[1] bare","captured vertex bare");
    check(shown("model.bare","operand",0,1,selected)=="Current: vertex[1] bare yes","bare: published value after the change");
    check(printed("vertex[1].bare","v1-bare")=="1","bare: both engines read back 1");
    form=open("model.hit_partner",selected);
    capture(form,"operand",0,2);
    check(current(form)=="Current: vertex[2] hit_partner no","hit_partner: current published value shown");
    run(form,"set vertex[2] hit_partner","captured vertex hit_partner");
    check(shown("model.hit_partner","operand",0,2,selected)=="Current: vertex[2] hit_partner yes","hit_partner: published value after the change");
    form=open("model.no_refine",{{"operation","set"},{"scope","whole model"},{"element","edges"},
                                 {"test","attribute comparison"},{"attribute","id"},{"comparison","<="},{"value","4"}});
    check(current(form).startsWith("Whole model"),"whole-model scope says no single current value");
    run(form,"set edges no_refine where id <= 4","edges 1-4 no_refine");
    form=open("model.no_refine",selected);
    capture(form,"operand",2,1);
    check(current(form)=="Current: facet[1] no_refine no","facet no_refine: current published value shown");
    run(form,"set facet[1] no_refine","captured facet no_refine");
    check(shown("model.no_refine","operand",1,4,selected)=="Current: edge[4] no_refine yes","edge 4 no_refine published");
    form=open("model.noncontent",selected);
    capture(form,"operand",1,5);
    check(current(form)=="Current: edge[5] noncontent no","noncontent: current published value shown");
    run(form,"set edge[5] noncontent","captured edge noncontent");
    check(shown("model.noncontent","operand",1,5,selected)=="Current: edge[5] noncontent yes","noncontent published");
    auto geometry=active.geometrySnapshots;
    const auto primitives=shell.viewport->hasSnapshot()?shell.viewport->snapshot().primitiveCount():-1;
    form=open("model.nodisplay",{{"operation","set"},{"scope","whole model"},{"element","facets"},
                                 {"test","attribute comparison"},{"attribute","id"},{"comparison","<"},{"value","3"}});
    run(form,"set facets nodisplay where id < 3","facets 1-2 nodisplay");
    check(wait([&] { return active.geometrySnapshots>geometry && shell.viewport->hasSnapshot() &&
        shell.viewport->snapshot().primitiveCount()<primitives; }),
        QString("hidden facets leave the viewport (%1 primitives before)").arg(primitives));
    form=open("model.nodisplay",{{"operation","clear"},{"scope","confirmed selection"}});
    capture(form,"operand",2,1);
    check(current(form)=="Current: facet[1] nodisplay yes","nodisplay: current published value shown");
    run(form,"unset facet[1] nodisplay","clear facet 1 nodisplay; typed engine uses the no_display synonym",
        "unset facet[1] no_display");
    check(shown("model.nodisplay","operand",2,1,selected)=="Current: facet[1] nodisplay no","nodisplay cleared in published state");
    check(printed("facet[2].no_display","f2-nodisplay")=="1","no_display reads the same flag as nodisplay");
    compare("cube-flags");
    check(both("r"),"refine both");
    check(printed("edge[1].length","e1-length")=="1","no_refine edge 1 keeps length 1 through refinement");
    compare("cube-refined");

    // 2. Front and back bodies.
    check(both("print new_body"),"body 2 in both engines");
    form=open("model.frontbody",selected);
    capture(form,"operand",2,3);
    check(current(form)=="Current: facet[3] front body 1, back none","frontbody: current published bodies shown ("+current(form)+")");
    form->setValue("body","9");
    check(form->command().isEmpty() && problem(form).contains("no body 9"),"a body the engine has not published is refused");
    auto values=form->values(); auto revision=active.stateRevision;
    check(!shell.runAction("model.frontbody",values,"Missing body") && active.stateRevision==revision,"dispatcher refuses the missing body");
    form->setValue("body","0");
    auto zero=values; zero["body"]="0";
    check(form->value("body")=="1" && !shell.runAction("model.frontbody",zero,"Body 0") &&
          active.stateRevision==revision,"body 0 cannot be entered or sent");
    form->setValue("body","2");
    run(form,"set facet[3] frontbody 2","captured facet front body 2");
    check(shown("model.frontbody","operand",2,3,selected)=="Current: facet[3] front body 2, back none","front body 2 published");
    form=open("model.backbody",{{"operation","set"},{"scope","whole model"},{"element","facets"},
                                {"test","attribute comparison"},{"attribute","id"},{"comparison","=="},{"value","4"},{"body","2"}});
    run(form,"set facets backbody 2 where id == 4","facet 4 back body 2");
    check(printed("facet[4].backbody","f4-backbody")=="2","both engines read back body 2");
    compare("cube-bodies-set");
    // Restore both facets, so the refined cube's bodies stay consistent.
    form=open("model.backbody",{{"operation","clear"},{"scope","confirmed selection"}});
    capture(form,"operand",2,4);
    check(current(form)=="Current: facet[4] front body 1, back body 2","backbody: current published bodies shown ("+current(form)+")");
    check(!form->findChild<QWidget *>("field_body")->isVisibleTo(form),"clear takes no body");
    run(form,"unset facet[4] backbody","clear facet 4 back body");
    check(printed("facet[4].backbody","f4-cleared")=="0","back body cleared");
    form=open("model.frontbody",selected);
    capture(form,"operand",2,3);
    form->setValue("body","1");
    run(form,"set facet[3] frontbody 1","facet 3 back on body 1");
    compare("cube-bodies");
    consistent("cube-bodies");

    // 3. Orientation.
    const auto volume=printed("body[1].volume","volume-before");
    form=open("model.reverse_orientation",{{"scope","confirmed selection"}});
    capture(form,"operand",2,5);
    check(current(form)=="Current: facet[5] front body 1, back none, orientation 1","reverse: current facet sides shown ("+current(form)+")");
    run(form,"reverse_orientation facet[5]","captured facet reversed");
    check(shown("model.reverse_orientation","operand",2,5,{{"scope","confirmed selection"}})==
          "Current: facet[5] front none, back body 1, orientation -1","facet 5 now bounds body 1 negatively");
    check(printed("facet[5].frontbody","f5-front")=="0" && printed("facet[5].backbody","f5-back")=="1",
          "both engines: facet 5 moved from front to back of body 1");
    check(printed("body[1].volume","volume-after")==volume && !volume.startsWith("<"),
          "body 1 volume "+volume+" kept: the oriented contribution changes sign with the facet (manual)");
    form=open("model.reverse_orientation",{{"scope","whole model"},{"element","edges"},
              {"test","attribute comparison"},{"attribute","id"},{"comparison","=="},{"value","6"}});
    run(form,"reverse_orientation edges where id == 6","edge 6 reversed by where");
    form=open("model.reverse_orientation",{{"scope","confirmed selection"}});
    capture(form,"operand",1,7);
    const auto edgeBefore=current(form);
    check(edgeBefore.startsWith("Current: edge[7] from vertex ") && edgeBefore.endsWith("orientation 1"),"edge 7 endpoints shown ("+edgeBefore+")");
    run(form,"reverse_orientation edge[7]","captured edge reversed");
    const auto edgeAfter=shown("model.reverse_orientation","operand",1,7,{{"scope","confirmed selection"}});
    const auto tail=edgeBefore.section(' ',4,4),head=edgeBefore.section(' ',7,7).remove(',');
    check(edgeAfter=="Current: edge[7] from vertex "+head+" to vertex "+tail+", orientation -1","edge 7 endpoints swapped ("+edgeAfter+")");
    compare("cube-reversed");
    consistent("cube-reversed");
    check(both("g 2"),"evolve the cube");
    compare("cube-evolved");
    consistent("cube-evolved");
    shell.grab().save(out.filePath("cube-window.png"));
    // `self` is an expression word: the element inside an attribute function.
    check(both("define edge attribute selflength real function { self.selflength := self.length }"),"attribute function using self");
    // A single-element read returns the stored value; an aggregate runs the
    // function (measured in the CLI), so the aggregate is compared.
    const auto selfValue=printed("sum(edges where id == 2, selflength)","self-value");
    check(!selfValue.startsWith("<") && selfValue==printed("edge[2].length","self-length"),"self names the element being read ("+selfValue+")");
    const auto errors=active.stderrBytes.size();
    check(both("print self") && active.stderrBytes.mid(errors).contains("ERROR 2400") &&
          second.stderrBytes.contains("ERROR 2400"),"self outside an attribute function: engine ERROR 2400 in both");
    form=open("model.wrap_vertex",{});
    check(Actions::availability(*Actions::find("model.wrap_vertex"),active.stateValues,true).state==Actions::Availability::Disabled &&
          !form->findChild<QPushButton *>("runButton")->isEnabled(),"wrap_vertex unavailable without a torus or symmetry group");
    form->close();

    // 4. Torus wrap.
    check(both("load "+Actions::quoteString(root.filePath("fe/twointor.fe"))) && both("autodisplay on"),"twointor in both engines");
    compare("torus-before");
    form=open("model.wrap_vertex",{{"transform","torus period shifts"}});
    capture(form,"vertex",0,1);
    check(current(form)=="Current: vertex[1] at (0.5, 0, 0.75)","wrap: current coordinates shown ("+current(form)+")");
    form->setValue("shifts","0 0 0");
    check(form->command().isEmpty() && problem(form).contains("identity"),"all-zero shifts refused");
    form->setValue("shifts","1 0");
    check(form->command().isEmpty() && problem(form).contains("exactly 3"),"one shift per period required");
    form->setValue("shifts","16 0 0");
    check(form->command().isEmpty() && problem(form).contains("-15 to 15"),"shift beyond the wrap field refused");
    form->setValue("shifts","1 0 0");
    run(form,"wrap_vertex(1,1)","vertex 1 shifted one period along x");
    check(shown("model.wrap_vertex","vertex",0,1,{})=="Current: vertex[1] at (1.5, 0, 0.75)","wrapped coordinates published");
    check(select(1,1) && shell.selectionEntry.value("wrap").toString()=="1","edge 1 wrap published as 1 after the move");
    form=open("model.wrap_vertex",{{"transform","torus period shifts"},{"shifts","-1 0 0"}});
    capture(form,"vertex",0,1);
    run(form,"wrap_vertex(1,31)","vertex 1 shifted back (5-bit -1)");
    check(select(1,1) && shell.selectionEntry.value("wrap").toString()=="0","edge 1 wrap back to 0");
    form=open("model.wrap_vertex",{{"transform","group element code"},{"code","64"}});
    capture(form,"vertex",0,1);
    run(form,"wrap_vertex(1,64)","vertex 1 by group element code 64 (period 2)");
    check(shown("model.wrap_vertex","vertex",0,1,{})=="Current: vertex[1] at (0.5, 1, 0.75)","group element moved y by one period");
    check(!shell.runAction("model.wrap_vertex",{{"transform","group element code"},{"code","1"},{"vertex","1"}},"Typed vertex"),
          "a typed vertex ID cannot bypass capture");
    auto lagrange=active.stateValues; lagrange.insert("model_type","lagrange");
    const auto status=Actions::availability(*Actions::find("model.wrap_vertex"),lagrange,true);
    check(status.state==Actions::Availability::Disabled && status.explanation.contains("4323"),"Lagrange model refused (ERROR 4323)");
    compare("torus-wrapped");
    consistent("torus-wrapped");
    check(both("g 2"),"evolve the torus");
    compare("torus-evolved");
    consistent("torus-evolved");

    // Fresh CLI replay of every command both engines received.
    script<<"q"<<"q";
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh p1 CLI started");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    save("cli-stdout.txt",cli.readAllStandardOutput());
    const auto cliErrors=cli.readAllStandardError(); save("cli-stderr.txt",cliErrors);
    check(ended && cli.exitCode()==0,"fresh CLI replay successful");
    check(cliErrors.count("ERROR")==1 && cliErrors.contains("ERROR 2400"),"fresh CLI refuses only `print self`");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() &&
        read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": exact fresh CLI parity");

    // Stale and forged captures are refused by the form and the dispatcher.
    check(typed(active,"load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"reload cube");
    auto stale=open("model.nodisplay",selected);
    capture(stale,"operand",2,1);
    auto staleValues=stale->values();
    check(stale->command()=="set facet[1] nodisplay","fresh capture previews");
    check(typed(active,"g 1"),"evolution retires the captured revision");
    stale->refresh(); revision=active.stateRevision;
    check(stale->command().isEmpty() && !stale->findChild<QPushButton *>("runButton")->isEnabled() &&
          !shell.runAction("model.nodisplay",staleValues,"Stale revision") && active.stateRevision==revision,
          "revision-stale capture sends nothing");
    check(typed(active,"load "+Actions::quoteString(root.filePath("fe/cube.fe"))),"reload reuses ordinals in a new generation");
    check(!shell.runAction("model.nodisplay",staleValues,"Stale generation"),"generation-stale capture refused");
    stale->close();
    auto forged=open("model.reverse_orientation",{{"scope","confirmed selection"}});
    capture(forged,"operand",2,1);
    auto forgedValues=forged->values(); forgedValues["operand"]="facet[2]";
    check(!shell.runAction("model.reverse_orientation",forgedValues,"Forged"),"an operand that is not the captured element is refused");
    check(!shell.runAction("model.reverse_orientation",{{"scope","confirmed selection"},{"operand","facet[1]"}},"Unconfirmed"),
          "a raw reference cannot bypass confirmation");
    forged->close();
    auto block=open("model.no_refine",{{"operation","set"},{"scope","whole model"},{"element","edges"}});
    block->setBlockMode([](const QMap<QString,QString> &) {});
    check(block->command()=="set edges no_refine","whole-model flag can be a program block");
    block->setValue("scope","confirmed selection");
    check(block->command().isEmpty(),"a runtime capture cannot become a program block"); block->close();
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    for(const auto &id : ids)
        check(!shell.runAction(id,Actions::defaults(*Actions::find(id)),"No model"),id+": NO_MODEL refusal");
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

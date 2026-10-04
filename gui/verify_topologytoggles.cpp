// 21ak1: automatic topology forms versus an independent engine and CLI.
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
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
int verifyTopologyToggles(Shell &shell,Engine &active,const QString &executable,const QString &directory)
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
    check(settle(second),"independent engine at identical thread count");
    shell.evolutionDock->show(); shell.evolutionDock->raise(); QTest::qWait(100);
    QStringList script, reports;
    // Reports include scale settings and every coordinate;
    // no client arithmetic rounds any engine-owned number.
    const QString report="{ printf \"energy %.17g scale %.17g bound %.17g length %.17g\\n\", total_energy, scale, scale_limit, autochop_length; foreach vertex vv do printf \"%d %d %.17g %.17g %.17g\\n\", vv.id, vv.fixed, vv.x, vv.y, vv.z }";
    auto compare=[&](const QString &name) {
        const QString a=out.filePath(name+"-gui.txt"), b=out.filePath(name+"-typed.txt"), c=out.filePath(name+"-cli.txt");
        check(typed(active,report+" >>> "+Actions::quoteString(a)) && typed(second,report+" >>> "+Actions::quoteString(b)),name+": engine reports complete");
        const auto bytes=read(a);
        check(!bytes.isEmpty() && bytes==read(b),name+": energy, scale, bound and coordinates equal digit for digit");
        check(active.stateValues.value("total_energy")==second.stateValues.value("total_energy") &&
              active.stateValues.value("bodies")==second.stateValues.value("bodies") &&
              active.stateValues.value("counts")==second.stateValues.value("counts") &&
              active.stateValues.value("topology_settings")==second.stateValues.value("topology_settings"),name+": published energy, volumes/residuals and topology identical");
        script << report+" >>> "+Actions::quoteString(c); reports<<name;
        check(save(name+"-state.json",QJsonDocument(active.stateValues).toJson()),name+": published state saved");
        return bytes;
    };
    auto both=[&](const QString &text) {
        script<<text; return typed(active,text) && typed(second,text);
    };
    auto formRun=[&](const QString &id,const QMap<QString,QString> &values,const QString &command,const QString &reference=QString()) {
        auto button=shell.findChild<QPushButton *>("solverControl_"+id);
        const auto *spec=Actions::find(id);
        const QUrl url(Actions::manualUrl(*spec,Actions::documentationRoot()));
        check(button && button->isEnabled() && read(url.toLocalFile()).contains(("name=\""+url.fragment()+"\"").toUtf8()),id+": named control and reachable manual");
        if(!button) return false;
        if(auto scroll=shell.evolutionDock->findChild<QScrollArea *>()) scroll->ensureWidgetVisible(button);
        QTest::mouseClick(button,Qt::LeftButton); QTest::qWait(40);
        ActionForm *form=nullptr;
        for(auto child : shell.children()) if(child->objectName()=="actionForm_"+id)
            if(auto found=dynamic_cast<ActionForm *>(child)) form=found;
        check(form && form->isVisible(),id+": production form opens");
        if(!form) return false;
        for(auto i=values.begin();i!=values.end();++i) form->setValue(i.key(),i.value());
        check(form->command()==command,id+": exact command preview");
        QTest::mouseClick(form->findChild<QPushButton *>("runButton"),Qt::LeftButton);
        if(!settle(active)) return false;
        script<<command;
        return typed(second,reference.isEmpty()?command:reference);
    };
    const QStringList words={"immediate_autopop","star_finagling","force_deletion","pop_disjoin","pop_enjoin","pop_to_edge","pop_to_face","kraynikpopvertex","kraynikpopedge"};
    for(const auto &model : {QString("cube"),QString("mound")}) {
        check(both("load "+Actions::quoteString(root.filePath("fe/"+model+".fe"))),model+": load both engines");
        check(both("autodisplay off"),model+": suppress unattended native graphics");
        check(both("optimize off") && both("set scale 0.0001"),model+": identical fixed scale");
        for(const auto &word : words) {
            for(const auto &state : {QString("on"),QString("off")}) {
                check(formRun("evolve."+word,{{"state",state}},word+" "+state),model+": "+word+" "+state);
                const auto settings=active.stateValues.value("topology_settings").toObject();
                check(settings==second.stateValues.value("topology_settings").toObject() && settings.value(word).toBool()==(state=="on"),word+": owner flags match typed");
                check(shell.findChild<QLabel *>("topologyState_evolve."+word)->text()==state,word+": dock shows published state");
                compare(model+"-"+word+"-"+state);
            }
        }
        // Exercise both directions of each engine-owned mutually exclusive pair.
        for(const auto &pair : {qMakePair(QString("pop_disjoin"),QString("pop_enjoin")),qMakePair(QString("pop_to_edge"),QString("pop_to_face"))}) {
            for(const auto &word : {pair.first,pair.second,pair.first}) {
                check(formRun("evolve."+word,{{"state","on"}},word+" on"),word+": coupled enable");
                const auto state=active.stateValues.value("topology_settings").toObject();
                const QString other=word==pair.first?pair.second:pair.first;
                check(state.value(word).toBool() && !state.value(other).toBool() && state==second.stateValues.value("topology_settings").toObject(),word+": engine clears counterpart");
                check(shell.findChild<QLabel *>("topologyState_evolve."+other)->text()=="off",other+": coupled dock refresh");
            }
            check(formRun("evolve."+pair.first,{{"state","off"}},pair.first+" off"),pair.first+": restore pair");
        }
        for(const auto &word : {QString("immediate_autopop"),QString("star_finagling"),QString("kraynikpopvertex")})
            check(formRun("evolve."+word,{{"state","on"}},word+" on"),word+": modifiers for evolution");
        check(formRun("evolve.autochop_length",{{"value","0.6/2"}},"autochop := 0.6/2"),model+": length expression");
        check(!active.stateValues.value("topology_settings").toObject().value("autochop").toBool(),"length assignment does not enable chopping");
        check(both("r"),model+": refine before autochop evolution");
        check(active.stateValues.value("topology_settings").toObject().value("autochop_length").toString()=="0.14999999999999999",model+": refinement halves stored length at REAL precision");
        check(shell.findChild<QLabel *>("topologyState_evolve.autochop_length")->text()==active.stateValues.value("topology_settings").toObject().value("autochop_length").toString(),"length label follows engine refinement");
        check(formRun("evolve.autochop_length",{{"value","0.3"}},"autochop := 0.3"),model+": short cutoff before evolution");
        check(formRun("evolve.autopop",{{"state","on"}},"autopop on"),model+": autopop for evolution");
        check(formRun("evolve.autopop_quartic",{{"state","off"}},"autopop_quartic off"),model+": ordinary threshold");
        check(formRun("evolve.autochop",{{"state","on"}},"autochop on"),model+": enable chopping");
        const auto before=active.stateValues.value("counts");
        check(both("g 2"),model+": identical evolution");
        check(active.stateValues.value("counts")!=before,model+": automatic evolution actually changes topology");
        compare(model+"-automatic-evolution");
        check(both("check"),model+": engine consistency after topology change");
        const QString consistency=out.filePath(model+"-consistency.txt");
        check(typed(active,"print check_count >>> "+Actions::quoteString(consistency)) && read(consistency).trimmed()=="0",model+": engine consistency count is zero");
        script<<"print check_count";
        check(both("set scale 1e-10"),model+": small fixed scale for quartic threshold");
        check(formRun("evolve.autopop_quartic",{{"state","on"}},"autopop_quartic on"),model+": enable quartic threshold during evolution");
        check(both("g 2"),model+": quartic automatic evolution");
        compare(model+"-quartic-evolution");
        check(both("check"),model+": consistency after quartic evolution");
        check(typed(active,"print check_count >>> "+Actions::quoteString(consistency)) && read(consistency).trimmed()=="0",model+": quartic consistency count is zero");
        check(formRun("evolve.autopop_quartic",{{"state","off"}},"autopop_quartic off"),model+": restore ordinary threshold");
        check(formRun("evolve.autopop",{{"state","off"}},"autopop off") && formRun("evolve.autochop",{{"state","off"}},"autochop off"),model+": turn automatic changes off");
    }
    // The supplied octahedral film has an unstable central vertex: prove
    // actual popping, not merely refinement or identical flag values.
    for(int mode=0;mode<2;++mode) {
        const QString name="octa-"+QString::number(mode);
        check(both("load "+Actions::quoteString(root.filePath("fe/octa.fe"))),name+": load unstable film");
        check(both("autodisplay off") && both("optimize off") && both("set scale 0.001"),name+": fixed identical evolution");
        for(const auto &word : words) {
            const QString state=(word=="immediate_autopop" || word=="star_finagling" || word=="kraynikpopvertex" ||
                (mode==0 && (word=="pop_disjoin" || word=="pop_to_edge")) ||
                (mode==1 && (word=="pop_enjoin" || word=="pop_to_face")))?"on":"off";
            check(formRun("evolve."+word,{{"state",state}},word+" "+state),name+": configure "+word);
        }
        const auto before=active.stateValues.value("counts");
        check(both("o"),name+": pop unstable vertex");
        const auto counters=active.stateValues.value("mesh_counts").toObject();
        check(counters.value("vertex_pops").toString().toLongLong()>0 && active.stateValues.value("counts")!=before,name+": actual vertex pop changes element counts");
        check(both("g 5"),name+": evolution with configured modifiers");
        compare(name+"-pop-evolution");
        check(both("check"),name+": consistency after pop and evolution");
        const QString file=out.filePath(name+"-consistency.txt");
        check(typed(active,"print check_count >>> "+Actions::quoteString(file)) && read(file).trimmed()=="0",name+": engine consistency count zero");
        script<<"print check_count";
    }
    check(!active.stderrBytes.contains("ERROR") && !second.stderrBytes.contains("ERROR"),"parity commands accepted without engine errors");
    script<<"q"<<"q";
    check(save("replay.cmd",script.join('\n').toUtf8()+"\n"),"CLI replay saved");
    QProcess cli; cli.setWorkingDirectory(root.absolutePath());
    cli.start(root.filePath("bin/evolver.exe"),{"-p1",root.filePath("fe/cube.fe")});
    check(cli.waitForStarted(5000),"fresh CLI at identical p1");
    cli.write(script.join('\n').toUtf8()+"\n"); cli.closeWriteChannel();
    const bool ended=wait([&] { return cli.state()==QProcess::NotRunning; });
    if(!ended) { cli.kill(); cli.waitForFinished(5000); }
    const auto errors=cli.readAllStandardError();
    save("cli-stdout.txt",cli.readAllStandardOutput()); save("cli-stderr.txt",errors);
    check(ended && cli.exitCode()==0 && !errors.contains("ERROR"),"fresh CLI replay successful");
    for(const auto &name : reports) check(!read(out.filePath(name+"-gui.txt")).isEmpty() && read(out.filePath(name+"-gui.txt"))==read(out.filePath(name+"-cli.txt")),name+": CLI parity digit for digit");
    for(const auto &word : words) {
        const auto revision=active.stateRevision;
        check(!shell.runAction("evolve."+word,{{"state","maybe"}},"Invalid flag") && active.stateRevision==revision,word+": invalid flag refused without state change");
    }
    const auto revision=active.stateRevision;
    shell.renderSolver(); shell.renderSolver(); QTest::qWait(160);
    check(active.stateRevision==revision,"refresh sends nothing");
    check(!shell.runAction("evolve.autochop_length",{{"value","0.3; g"}},"Invalid cutoff") && !shell.runAction("evolve.autopop",{{"state","maybe"}},"Invalid flag"),"invalid arguments refused");
    check(active.stateRevision==revision,"refused arguments change no state");
    const auto errorSize=active.stderrBytes.size();
    const auto oldSettings=active.stateValues.value("topology_settings");
    check(typed(active,"autochop := unknown_cutoff_symbol") && active.stderrBytes.mid(errorSize).contains("ERROR"),"invalid expression produces a recoverable engine diagnostic");
    check(active.stateValues.value("topology_settings")==oldSettings,"recoverable error preserves settings");
    check(typed(active,"print 1"),"engine usable after recoverable error");
    check(active.submit("quit") && wait([&] { return active.stateName=="NO_MODEL"; }),"close reaches NO_MODEL");
    check(!active.stateValues.contains("topology_settings"),"no invented settings without a model");
    for(const auto &word : words) {
        const QString id="evolve."+word;
        check(!shell.findChild<QPushButton *>("solverControl_"+id)->isEnabled() && !shell.runAction(id,Actions::defaults(*Actions::find(id)),"No model"),id+": NO_MODEL refusal");
    }
    check(typed(active,root.filePath("fe/cube.fe")),"reopen after topology session");
    const auto fresh=active.stateValues.value("topology_settings").toObject();
    check(fresh.contains("autochop_length") && !fresh.value("autopop").toBool() && !fresh.value("autopop_quartic").toBool() && !fresh.value("autochop").toBool(),"fresh model settings republished on reopen");
    const auto ownerValues=active.stateValues;
    active.stateValues.remove("topology_settings"); shell.renderSolver();
    check(shell.findChild<QLabel *>("topologyState_evolve.autopop")->text()=="unknown" && shell.findChild<QLabel *>("topologyState_evolve.autochop_length")->text()=="unknown","absent optional settings are shown as unknown");
    for(const auto &word : words) check(shell.findChild<QLabel *>("topologyState_evolve."+word)->text()=="unknown",word+": absent optional state unknown");
    active.stateValues=ownerValues; shell.renderSolver();
    shell.grab().save(out.filePath("window.png"));
    save("stdout.txt",active.stdoutBytes); save("stderr.txt",active.stderrBytes);
    save("typed-stdout.txt",second.stdoutBytes); save("typed-stderr.txt",second.stderrBytes);
    second.stop(); QTest::qWait(200);
    log<<"checks "<<count<<"\nRESULT "<<(passed?"PASS":"FAIL")<<'\n';
    return passed?0:1;
}

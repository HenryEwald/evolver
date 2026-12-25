import re
p='gui/verify_channelphysics.cpp'
s=open(p,encoding='utf-8',newline='').read().replace('\r\n','\n')
m=open('gui/verify_fluidmultiphase.cpp',encoding='utf-8',newline='').read().replace('\r\n','\n')
base=m[m.index('Fluid::FluidDesign baseDesign()'):m.index('// Independent least-squares')]
def cut(a,b): i=m.index(a); return m[i:m.index(b,i)]
tank=cut('    auto tank=baseDesign();','    const auto tankStudy=install')
bub=cut('    auto bubble=baseDesign();','    const auto bubbleStudy=')
dbl=cut('    auto doubleBubble=baseDesign();','    const auto doubleStudy=')
wall=cut('    auto onWall=doubleBubble;','    const auto wallStudy=')
s=s.replace('namespace {\n','#include <QTabBar>\n#include "actions.h"\n#include "commandhistory.h"\nnamespace {\n'+base,1)
probe='''
    if(group.startsWith("t42-")) {
        const auto name=group.mid(4);
        if(auto mode=WorkspaceEvidence::selector(shell))mode->setCurrentIndex(2);
        const bool multi=QStringList{"tank","bubble","double","wall"}.contains(name);
        if(multi) {
'''+tank+bub+dbl+wall+'''
            shell.design=name=="tank"?tank:name=="bubble"?bubble:name=="double"?doubleBubble:onWall;
            shell.designUndo.clear();shell.renderDesign();QString why;
            if(!check(shell.saveDesign(out.filePath(name+".evfd"),&why),"saved "+why))return 1;
        } else {
            const QString from="planning/fluid/validation/";
            const QString src=name=="catenoid"?from+"R6-films/fix-round1/catenoid.evfd":name=="constraint-drop"?from+"R6-constraint/constraint-drop.evfd":from+"R6-walls/fix-round1/spline-"+name+".evfd";
            QFile::copy(src,out.filePath(name+".evfd"));QString why;
            if(!check(shell.openDesign(out.filePath(name+".evfd"),&why),"opened "+why))return 1;
        }
        if(!check(shell.showDesignPanel("Study"),"Study"))return 1;
        QTest::qWait(100);
        if(!button("designStudy_generate")||!button("designStudy_preview")||!check(wait([&]{return !shell.studyValidation;},120000)&&shell.studyStatus.contains("accepted"),"Preview "+shell.studyStatus))return 1;
        if(!button("designStudy_apply")||!check(wait([&]{return !shell.studyValidation;},120000)&&settle(),"Apply"))return 1;
        check(shell.loadedDesignHash==shell.design.sha256Hex(),"applied provenance");
        if(multi)check(shell.dispatch(Actions::preview(*Actions::find("evolve.conjugate_gradient"),{{"state","on"}},nullptr),"probe")&&settle(),"CG on");
        const int rows=shell.historyRecords.size();
        if(multi)check(shell.dispatch("fluid_solve","probe"),"solve sent");
        else {if(shell.programRunner)shell.programRunner->checkpointFirst=false;if(!button("designStudy_solve"))return 1;check(shell.studyStatus.startsWith("Solve submitted"),shell.studyStatus);}
        QElapsedTimer t;t.start();
        const bool first=wait([&]{return active.ready&&!active.busy()&&active.inputContext().isEmpty();},1200000);
        QTest::qWait(multi?150:120);
        const bool old=first&&active.ready&&!active.busy();
        log<<"old rule "<<(old?"ready":"NOT READY")<<" settling "<<(shell.modelHistory&&shell.modelHistory->settling())<<" at ms "<<t.elapsed()<<'\\n';
        if(!check(settle(1200000),"new rule settles"))return 1;
        log<<"settled at ms "<<t.elapsed()<<'\\n';
        for(int i=rows;i<shell.historyRecords.size();++i)log<<"row origin "<<shell.historyRecords[i].origin<<" outcome "<<shell.historyRecords[i].outcome<<" command "<<shell.historyRecords[i].command.left(90)<<'\\n';
        const auto at=active.stdoutBytes.size();
        check(shell.dispatch("printf \\"T42 steps %.17g delta %.17g energy %.17g\\\\n\\",gui_converge_steps,abs(total_energy-gui_converge_previous),total_energy","probe")&&settle(),"print");
        const auto r=QRegularExpression("T42 steps [^\\n\\r]*").match(QString::fromUtf8(active.stdoutBytes.mid(at)));
        log<<r.captured(0)<<" constant "<<num(shell.generatedStudy->energyConstant)<<" L0 "<<num(shell.generatedStudy->scales.L0)<<'\\n';
        for(const auto &b:active.stateValues["bodies"].toArray())log<<"body volume "<<b.toObject()["volume"].toString()<<" pressure "<<b.toObject()["pressure"].toString()<<'\\n';
        save("replay.cmd",QByteArray(multi?"conj_grad on\\n":"")+"fluid_solve\\nprintf \\"T42CLI %.17g\\\\n\\", total_energy\\nq\\nq\\n");
        QProcess cli;cli.setWorkingDirectory(active.workingDirectory());
        if(multi)save("model.fe",emitDatafile(*shell.generatedStudy));
        cli.start(QFileInfo(active.executablePath()).dir().filePath("evolver.exe"),{"-p1","-x","-f",out.filePath("replay.cmd"),multi?out.filePath("model.fe"):out.filePath(name+".generated.fe")});
        check(wait([&]{return cli.state()==QProcess::NotRunning;},1200000)&&cli.exitCode()==0,"CLI replay");
        log<<QRegularExpression("T42CLI [^\\n\\r]*").match(QString::fromUtf8(cli.readAllStandardOutput())).captured(0)<<'\\n';
        return passed?0:1;
    }
'''
a='    log<<"Fixed tolerances:'
assert s.count(a)==1
s=s.replace(a,probe+a)
s=s.replace('group.isEmpty()||groups.contains(group),','group.isEmpty()||group.startsWith("t42-")||groups.contains(group),')
open(p,'w',encoding='utf-8',newline='').write(s.replace('\n','\r\n'))

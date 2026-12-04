#include "verify_workspacecommon.h"
#include "shell.h"
#include "ide/programrunner.h"
#include "ide/editorworkspace.h"
#include "ide/feeditor.h"
#include "ribbon.h"
#include "engine.h"
#include "viewport.h"
#include "actions.h"
#include "fluid/generator.h"
#include "authoring/validation.h"
#include "authoring/editordocument.h"
#include "fluid/oracles.h"
#include "fluid/vecmath.h"
#include "tests/fluidfixture.h"
#include <QDir>
#include <QCheckBox>
#include <QComboBox>
#include <QTabBar>
#include <QPushButton>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>

namespace {
Fluid::GeneratedStudy curvedPatch(const Fluid::RevolutionFrame &frame,const Fluid::Vec3 &g,int N) {
    using namespace Fluid;GeneratedStudy s;s.model=Authoring::ModelDocument::linearSoapFilm();s.program=Authoring::ProgramDocument::empty();s.model.settings.integralOrder1D="8";s.model.settings.integralOrder2D="5";
    QVector<Id> lineMethods,faceMethods;
    for(int j=0;j<3;++j){auto d=Density(j);auto field=revolutionField(d,frame,g);
        auto method=[&](QString name,QString type,QVector<QString> vector,QString scalar)->Id{Authoring::MethodInstance i;i.authorId=Authoring::newAuthorId();i.name=name+"_method";i.method=type;i.vectorIntegrand=vector;i.scalarIntegrand=scalar;s.model.methodInstances.append(i);Authoring::Quantity q;q.authorId=Authoring::newAuthorId();q.name=name;q.role="info_only";Authoring::QuantityMethod m;m.inlineInstance=false;m.reference=i.authorId;q.methods={m};s.model.quantities.append(q);return i.authorId;};
        lineMethods<<method("field_"+QString::number(j),"edge_vector_integral",{field.c[0],field.c[1],field.c[2]},{});
        QVector<QString> v;if(d==Density::Content)v={"x/3","y/3","z/3"};
        if(d==Density::Gravity){const auto number=[](double x){return QString::number(x,'g',17);};const auto h="("+number(g.x)+"*x+"+number(g.y)+"*y+"+number(g.z)+"*z)^2/2";v={"-("+h+")*"+number(g.x),"-("+h+")*"+number(g.y),"-("+h+")*"+number(g.z)};}
        faceMethods<<method("facet_"+QString::number(j),d==Density::Wetting?"facet_scalar_integral":"facet_vector_integral",v,d==Density::Wetting?"1":QString());
    }
    for(int i=0;i<=N;++i)for(int j=0;j<=N;++j){double axial=0.1+0.4*i/N,phi=0.2+0.6*j/N,r=frame.type==SurfaceType::Sphere?std::sqrt(frame.R*frame.R-axial*axial):frame.type==SurfaceType::Cone?frame.k*(axial-frame.s0):frame.R;auto p=frame.c0+frame.a*axial+(frame.e1*std::cos(phi)+frame.e2*std::sin(phi))*r;Authoring::Vertex v;v.authorId=Authoring::newAuthorId();v.sourceLabel=QString::number(s.model.vertices.size()+1);v.coordinates={QString::number(p.x,'g',17),QString::number(p.y,'g',17),QString::number(p.z,'g',17)};s.model.vertices<<v;}
    QMap<QPair<int,int>,int> edges;QMap<QPair<int,int>,int> counts;
    auto triangle=[&](int a,int b,int c){if(!frame.liquidOutside)std::swap(b,c);Authoring::Facet f;f.authorId=Authoring::newAuthorId();f.sourceLabel=QString::number(s.model.facets.size()+1);f.properties.quantities=faceMethods;const int v[]={a,b,c};
        for(int j=0;j<3;++j){int a=v[j],b=v[(j+1)%3];auto key=qMakePair(qMin(a,b),qMax(a,b));++counts[key];if(!edges.contains(key)){Authoring::Edge e;e.authorId=Authoring::newAuthorId();e.sourceLabel=QString::number(s.model.edges.size()+1);e.tail=s.model.vertices[a].authorId;e.head=s.model.vertices[b].authorId;edges[key]=s.model.edges.size();s.model.edges<<e;}const auto &e=s.model.edges[edges[key]];f.boundary.append({e.authorId,e.tail!=s.model.vertices[a].authorId});}s.model.facets<<f;};
    for(int i=0;i<N;++i)for(int j=0;j<N;++j){int a=i*(N+1)+j,b=a+N+1;triangle(a,b,b+1);triangle(a,b+1,a+1);}
    for(auto i=edges.cbegin();i!=edges.cend();++i)if(counts[i.key()]==1)s.model.edges[i.value()].properties.quantities=lineMethods;
    return s;
}
}

int verifyFluidPhysics(Shell &shell,Engine &active,const QString &directory) {
    using namespace Fluid;QDir().mkpath(directory);const QDir out(QFileInfo(directory).absoluteFilePath());
    QFile checks(out.filePath("checks.txt"));if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&checks);bool passed=true;
    auto check=[&](bool ok,const QString &name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    auto save=[&](const QString &name,const QByteArray &data){QFile f(out.filePath(name));return f.open(QIODevice::WriteOnly)&&f.write(data)==data.size();};
    auto wait=[&](auto predicate,int limit=30000){QElapsedTimer t;t.start();while(!predicate()&&t.elapsed()<limit)QTest::qWait(10);return predicate();};
    auto settle=[&](Engine &e,int limit=30000){return wait([&]{return e.ready&&!e.busy()&&e.inputContext().isEmpty();},limit)&&(QTest::qWait(120),e.ready&&!e.busy());};
    auto typed=[&](Engine &e,const QString &text,int limit=30000){return e.submit(text)&&settle(e,limit);};
    auto number=[](const QJsonValue &v){return v.toString().toDouble();};
    check(settle(active),"active engine ready");if(auto autosave=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))autosave->setChecked(false);
    check(shell.isVisible()&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"real window exposed off desktop");
    check(shell.viewport->isValid(),"hardware OpenGL context");log<<"renderer "<<shell.viewport->renderer<<"\nGL "<<shell.viewport->version<<'\n';
    Engine probe(nullptr);probe.options={"-p1","-x"};probe.launch(active.executablePath(),QFileInfo("fe/cube.fe").absoluteFilePath(),active.workingDirectory());
    check(settle(probe),"independent real engine ready");
    auto load=[&](const QString &file){return typed(probe,"load "+Actions::quoteString(out.filePath(file)));};
    auto generateFile=[&](const FluidDesign &d,const QString &name,bool closed=false){auto s=generate(d,{closed});check(s.errors.isEmpty(),name+" generation: "+s.errors.join("; "));check(!emitDatafile(s).isEmpty()&&save(name,emitDatafile(s)),name+" written");save(name+".evfd",d.serialize());return s;};
    auto energy=[&]{return number(probe.stateValues["total_energy"]);};
    auto body=[&]{auto b=probe.stateValues["bodies"].toArray();return b.isEmpty()?QJsonObject{}:b[0].toObject();};
    auto compare=[&](double a,double b,double tolerance,const QString &name){double rel=std::fabs(a-b)/qMax(qMax(std::fabs(a),std::fabs(b)),1e-30);log<<name<<" a "<<QString::number(a,'g',17)<<" b "<<QString::number(b,'g',17)<<" relative "<<rel<<" tolerance "<<tolerance<<'\n';check(std::isfinite(rel)&&rel<=tolerance,name);};
    for(auto type:{SurfaceType::Cylinder,SurfaceType::Sphere,SurfaceType::Cone})for(bool outside:{false,true}) {
        if(type!=SurfaceType::Cylinder&&!outside)continue;
        RevolutionFrame f{{0.3,-0.2,0.4},{0,0,1},{1,0,0},{0,1,0},type,1.3,0.7,-1,outside};double errors[2][3]={{}};
        for(int level=0;level<2;++level){auto study=curvedPatch(f,unit({0.2,-0.3,-0.9}),64*(1<<level));const auto file=QString("patch-%1-%2-%3.fe").arg(int(type)).arg(outside).arg(level);check(save(file,emitDatafile(study)),file+" written");check(load(file),file+" real engine load");
            double values[2][3]={{}};for(auto v:probe.stateValues["quantities"].toArray()){auto q=v.toObject();auto name=q["name"].toString();if(name.startsWith("field_"))values[0][name.right(1).toInt()]=number(q["value"]);if(name.startsWith("facet_"))values[1][name.right(1).toInt()]=number(q["value"]);}
            for(int j=0;j<3;++j){errors[level][j]=std::fabs(values[0][j]-values[1][j]);compare(values[0][j],values[1][j],1e-3,file+QString(" Stokes integral %1").arg(j));}
        }
        for(int j=0;j<3;++j)check(errors[0][j]>=3*errors[1][j],QString("patch %1 outside %2 density %3 second order").arg(int(type)).arg(outside).arg(j));
    }
    // First establish static signs before invoking any solve.
    for(int kind=0;kind<3;++kind) {
        FluidDesign d=sphereDropDesign();d.gravity.enabled=true;d.gravity.direction={"0.2","-0.3","-0.9"};d.angles[0].degrees="60";
        if(kind<2){d=bridgeDesign();d.gravity.enabled=true;d.gravity.direction={"0.2","-0.3","-0.9"};d.features.removeAt(1);d.features[0].kind=FeatureKind::Cylinder;d.features[0].rotationDegrees="0";d.features[0].origin.z="-1";d.features[0].dims={{"radius",kind?"1":"1.4"},{"height","5"}};
            if(!kind)d.features[0].dims["inner_radius"]="1";else {d.features[1].dims["radius"]="1.4";d.features[1].dims["inner_radius"]="1";}
            d.features[1].dims["height"]="0.5";
            d.angles={{d.features[1].fluid,d.features[0].id,"60"}};
        }
        double errors[2][3]={{}};
        for(int level=0;level<2;++level){d.mesh.targetLength=level?"0.02":"0.04";
            if(kind<2)d.mesh.targetLength=level?"0.03":"0.06";
            QString prefix=QString("curved-%1-%2").arg(kind).arg(level);
            auto a=generateFile(d,prefix+"-open.fe"),b=generateFile(d,prefix+"-closed.fe",true);
            if(!a.errors.isEmpty()||!b.errors.isEmpty()){probe.stop();return 1;}
            check(load(prefix+"-open.fe")&&typed(probe,"recalc"),prefix+" open load");double e=energy(),v=number(body()["volume"]),g=0;
            auto gravity=[&]{double value=0;for(auto q:probe.stateValues["quantities"].toArray()){auto p=q.toObject();if(p["name"].toString().startsWith("gravity_"))value+=number(p["value"]);}return value;};g=gravity();
            save(prefix+"-open-state.json",QJsonDocument(probe.stateValues).toJson());
            check(load(prefix+"-closed.fe")&&typed(probe,"recalc"),prefix+" closed load");
            const double lhs[]={e,v,g},rhs[]={energy(),number(body()["volume"]),gravity()};
            for(int j=0;j<3;++j){errors[level][j]=std::fabs(lhs[j]-rhs[j]);compare(lhs[j],rhs[j],1e-3,prefix+QString(" integral %1").arg(j));}
        }
        for(int j=0;j<3;++j)check(errors[0][j]>=3*errors[1][j]||errors[0][j]<1e-12,QString("curved %1 integral %2 converges by >=3").arg(kind).arg(j));
    }
    if(!passed){save("engine-stderr.txt",probe.stderrBytes);probe.stop();return 1;}
    auto lines=polygonPinDesign();const auto lineStudy=generateFile(lines,"pinned-lines.fe");
    check(load("pinned-lines.fe")&&typed(probe,"fluid_solve",600000),"pinned sketch lines refine and solve");
    compare(number(body()["volume"]),number(body()["target_volume"]),1e-9,"pinned polygon target volume retained");
    auto bridge=bridgeDesign();bridge.study.refinements=2;const auto bridgeStudy=generateFile(bridge,"bridge.fe");
    check(load("bridge.fe")&&typed(probe,"fluid_solve",600000),"parallel plate bridge solve");
    compare(number(body()["pressure"]),bridgeStudy.scales.L0/0.001,0.01,"bridge pressure 1/r");

    auto column=bridgeDesign(true);column.gravity.enabled=true;column.mesh.targetLength="0.12";column.study.refinements=3;
    column.fluids[1].tension="460";column.fluids[1].density="8000";column.fluids[0].density="0";column.gravity.magnitude="9.8";
    column.features[0].dims["radius"]="0.5";column.features[1].dims["radius"]="0.5";column.features[1].origin={"0","0.25","0.8"};
    column.features[2].dims={{"radius","0.5"},{"height","0.8"},{"top_shift_y","0.25"},{"target_volume","0.45"}};
    auto columnStudy=generateFile(column,"column.fe");check(load("column.fe")&&typed(probe,"fluid_solve",600000),"generated shifted column solve");const double columnEnergy=energy()+columnStudy.energyConstant;
    check(typed(probe,"load "+Actions::quoteString(QFileInfo("fe/column.fe").absoluteFilePath())),"reference column load");
    QString schedule;for(int i=0;i<column.study.refinements;++i)schedule+="g 20; u; V; g 20; r; ";schedule+="g 40; "+Actions::preview(*Actions::find("evolve.converge"),{{"tolerance",column.study.tolerance},{"limit","2000"}},nullptr);
    check(typed(probe,schedule,600000),"reference column identical solve schedule");
    const double referenceScale=columnStudy.scales.sigma0*columnStudy.scales.L0*columnStudy.scales.L0;
    // column.fe's boundary ENERGY omits SG, although its body has density SG.
    // Restore that fixed top-disk contribution when comparing physical energies;
    // retain the untouched example and its raw result as evidence (D-160).
    const double missingDensityEnergy=(8-1)*980*M_PI*0.05*0.05*0.08*0.08/2;
    log<<"column reference raw energy erg "<<QString::number(energy(),'g',17)<<" missing SG disk energy erg "<<QString::number(missingDensityEnergy,'g',17)<<'\n';
    compare(columnEnergy,(energy()+missingDensityEnergy)*1e-7/referenceScale,0.005,"column energy agrees within 0.5 percent");
    double invariance[2]={};
    for(int i=0;i<2;++i){auto drop=sessileDesign(90,true);drop.study.refinements=2;
        // A uniform inclined plane supplies no tangential support. Use the
        // same pinned support rim in both frames to obtain an equilibrium.
        drop.features[1].kind=FeatureKind::SphericalCap;drop.features[1].dims={{"base_radius","1"},{"height","1"}};
        Feature pin;pin.id=Authoring::newAuthorId();pin.name="Support rim";pin.kind=FeatureKind::Ring;pin.role=Role::PinnedEdge;pin.dims={{"radius","1"}};drop.features.append(pin);
        if(!i)for(auto &f:drop.features){f.rotationAxis={"0","1","0"};f.rotationDegrees="20";}
        else drop.gravity.direction={QString::number(std::sin(20*M_PI/180),'g',17),"0",QString::number(-std::cos(20*M_PI/180),'g',17)};
        const auto file=QString("tilt-%1.fe").arg(i);generateFile(drop,file);check(load(file)&&typed(probe,"fluid_solve",600000),file+" solve");invariance[i]=energy()+generate(drop).energyConstant;
        const auto start=probe.stdoutBytes.size();
        check(typed(probe,"printf \"FM3_CONVERGENCE %.17g %.17g\\n\",gui_converge_steps,abs(total_energy-gui_converge_previous)"),file+" convergence report");
        QRegularExpression convergence("FM3_CONVERGENCE ([-+0-9.eE]+) ([-+0-9.eE]+)");
        wait([&]{return convergence.match(QString::fromUtf8(probe.stdoutBytes.mid(start))).hasMatch();});
        const auto result=convergence.match(QString::fromUtf8(probe.stdoutBytes.mid(start)));
        log<<file<<" convergence steps "<<result.captured(1)<<" energy delta "<<result.captured(2)<<'\n';
        check(result.hasMatch()&&result.captured(1).toDouble()<2000&&result.captured(2).toDouble()<=drop.study.tolerance.toDouble(),file+" meets energy tolerance before iteration limit");
    }
    compare(invariance[0],invariance[1],0.001,"rigid rotation gravity invariance within 0.1 percent");
    auto sphere=sphereDropDesign();generateFile(sphere,"sphere.fe");check(load("sphere.fe")&&typed(probe,"fluid_solve",600000),"drop on sphere solve");
    const auto s=generate(sphere);const auto contact=s.model.constraints.first();const auto sides=contact.formula.split('=');const auto marker=probe.stdoutBytes.size();
    check(typed(probe,"printf \"FM3_RESIDUAL %.17g\\n\",max(vertex where on_constraint 1,abs(("+sides[0]+")-("+sides[1]+")))"),"sphere residual report");
    wait([&]{return probe.stdoutBytes.mid(marker).contains("FM3_RESIDUAL");});auto match=QRegularExpression("FM3_RESIDUAL ([-+0-9.eE]+)").match(QString::fromUtf8(probe.stdoutBytes.mid(marker)));
    check(match.hasMatch()&&match.captured(1).toDouble()<=1e-10,"sphere contact residual <= 1e-10");
    probe.stop();wait([&]{return probe.finished;});save("engine-stdout.txt",probe.stdoutBytes);save("engine-stderr.txt",probe.stderrBytes);
    WorkspaceEvidence::selector(shell)->setCurrentIndex(2);shell.design=sessileDesign(60,false);shell.designUndo.clear();shell.renderDesign();QString why;
    check(shell.saveDesign(out.filePath("study.evfd"),&why),"design saved: "+why);
    auto tab = [&](QString name) {
        if (name == "Create" || name == "Modify") {
            shell.ribbon->setCurrentTab("DESIGN");
            QTest::qWait(50);
            return true;
        }
        const QString panel = name == "Fluid" ? "Fluid setup" : name == "Sketch" ? "Sketch tools" : name;
        const bool shown = shell.showDesignPanel(panel);
        QTest::qWait(50);
        return shown;
    };
    tab("Study");
    auto click=[&](const QString &id){auto button=shell.findChild<QPushButton *>("designStudy_"+id);check(button!=nullptr,"Study "+id+" production control");if(button)button->click();};
    click("generate");const auto before=active.stateGeneration;click("preview");check(wait([&]{return !shell.studyValidation;}),"Preview finishes");check(active.stateGeneration==before&&shell.studyStatus.contains("accepted"),"Preview accepted without active reload");
    click("apply");check(wait([&]{return !shell.studyValidation;})&&settle(active),"Apply finishes");shell.refreshDesignGhosts();
    check(shell.loadedDesignHash==shell.design.sha256Hex(),"applied provenance matches open design");
    check(shell.viewport->ghostTriangles()>0,"simulation ghost walls present");
    if(auto mode=WorkspaceEvidence::selector(shell))mode->setCurrentIndex(0);
    QTest::qWait(200);auto withGhost=shell.viewport->grabFramebuffer();withGhost.save(out.filePath("ghost.png"));
    shell.viewport->setGhostScene({});QTest::qWait(100);auto without=shell.viewport->grabFramebuffer();check(withGhost!=without,"ghost wall framebuffer differs");shell.refreshDesignGhosts();
    shell.programRunner->checkpointFirst=false;
    click("solve");check(shell.studyStatus.startsWith("Solve submitted"),"Solve uses Program run route");
    check(!shell.programRunner->editor.program().statements.isEmpty()&&shell.programRunner->editor.program().statements.last().actionId=="fluid.solve","Program contains registered solve operation");
    check(wait([&]{return active.busy();}),"Study solve reaches running engine");click("stop");check(settle(active,120000),"Study Stop returns to ready boundary");
    click("detach");shell.refreshDesignGhosts();check(shell.loadedDesignHash.isEmpty()&&shell.viewport->ghostTriangles()==0,"Detach clears provenance and ghosts");
    check(shell.editorWorkspace && shell.editorWorkspace->currentEditor() && shell.editorWorkspace->currentEditor()->text().contains("vertices") &&
          shell.editorMode,"Detach opens the generated source as an untitled Editor document");
    check(shell.openModel(QFileInfo("fe/cube.fe").absoluteFilePath())&&settle(active),"cube reload");check(shell.viewport->ghostTriangles()==0,"ghost walls disappear on cube reload");
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}

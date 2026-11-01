#include "shell.h"
#include "engine.h"
#include "viewport.h"
#include "programs.h"
#include "authoring/validation.h"
#include "fluid/fluidshape.h"
#include "fluid/oracles.h"
#include "fluid/vecmath.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSet>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextStream>
#include <QWindow>
#include <QtTest/QTest>
#include <cmath>

namespace {
QString num(double x){return QString::number(x,'g',17);}
Fluid::FluidDesign fixture(bool ellipse,double theta,double volume,double h,int gap)
{
    using namespace Fluid;
    auto d=FluidDesign::empty();d.name="Channel physics";d.gravity.enabled=false;d.fluids[1].tension="1";
    d.mesh.targetLength=num(h);d.study.refinements=3;d.study.iterations=300;d.study.conjugateGradient=true;d.study.tolerance="1e-10";d.study.convergenceIterations=4000;
    Sketch sketch;sketch.id=Authoring::newAuthorId();sketch.name="Profile";SketchEntity e;e.id=0;e.centre=0;
    if(ellipse) {
        const double b=M_PI/(3*std::comp_ellint_2(std::sqrt(1-1/2.25)));
        sketch.points={{0,0,0},{1,1.5*b,0}};e.kind=EntityKind::Ellipse;e.a=1;e.radius=b;
    } else {sketch.points={{0,0,0}};e.kind=EntityKind::Circle;e.radius=1;}
    sketch.entities={e};d.sketches={sketch};Feature wall;wall.id=Authoring::newAuthorId();wall.name="Tube";
    wall.kind=FeatureKind::Extrude;wall.role=Role::Wall;wall.sketch=sketch.id;wall.distance="4";
    wall.dims={{"tube","inside"},{"extent","infinite"},{"gap_constant",QString::number(gap)}};
    Feature plug;plug.id=Authoring::newAuthorId();plug.name="Plug";plug.kind=FeatureKind::FluidShape;
    plug.fluid=d.fluids[1].id;plug.dims={{"host",wall.id},{"shape","plug"},{"volume",num(volume)}};
    d.features={wall,plug};d.parameters.append({Authoring::newAuthorId(),"th",num(theta),true});d.angles={{plug.fluid,wall.id,"th"}};return d;
}
struct Result {double energy=NAN,error=NAN;int samples=0;bool ok=false;};
Fluid::FluidDesign startingFixture(const QString &shape,const QString &profile,double volume,double h,double theta=60)
{
    using namespace Fluid;auto d=fixture(false,theta,volume,h,1);auto &s=d.sketches[0];s.entities.clear();s.points.clear();
    auto entity=[&](EntityKind kind,int a,int b,int centre,double r){SketchEntity e;e.id=int(s.entities.size());e.kind=kind;e.a=a;e.b=b;e.centre=centre;e.radius=r;s.entities<<e;};
    if(profile=="ellipse"){const double b=M_PI/(4*std::comp_ellint_2(std::sqrt(0.75)));s.points={{0,0,0},{1,2*b,0}};entity(EntityKind::Ellipse,1,-1,0,b);}
    else if(profile=="slot"){const double r=M_PI/(8+M_PI),half=4*r;s.points={{0,-half,0},{1,half,0},{2,-half,-r},{3,half,-r},{4,half,r},{5,-half,r}};entity(EntityKind::Line,2,3,-1,0);entity(EntityKind::Arc,3,4,1,r);entity(EntityKind::Line,4,5,-1,0);entity(EntityKind::Arc,5,2,0,r);
        d.features[1].dims["anchor_s"]=num(half/(2*M_PI));}
    else {s.points={{0,0,0}};entity(EntityKind::Circle,-1,-1,0,1);}
    d.features[1].name=shape.left(1).toUpper()+shape.mid(1);d.features[1].dims["shape"]=shape;
    d.study.refinements=shape=="drop"&&profile=="slot"?3:1;d.study.iterations=100;
    if(shape=="blob"){d.features[1].dims.remove("volume");d.features[1].dims["centre"]="0,0,0";d.features[1].dims["radius"]="0.2";}
    return d;
}
}

int verifyChannelPhysics(Shell &shell,Engine &active,const QString &directory)
{
    using namespace Fluid;
    QDir().mkpath(directory);const QDir out(QFileInfo(directory).absoluteFilePath());QFile checks(out.filePath("checks.txt"));
    if(!checks.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&checks);bool passed=true;
    QFile records(out.filePath("engine-events.jsonl"));if(!records.open(QIODevice::WriteOnly))return 2;
    auto check=[&](bool ok,const QString &what){log<<(ok?"PASS ":"FAIL ")<<what<<'\n';log.flush();passed&=ok;return ok;};
    // As in verify_fluidgg, archive consumed evidence before releasing the
    // bounded desktop journal; exhaustive vertex paging can exceed its 4 MiB.
    auto drain=[&]{const auto bytes=active.records.join('\n').toUtf8()+"\n";const bool ok=records.write(bytes)==bytes.size()&&records.flush();if(ok)active.releaseEventRecords();return check(ok,"engine event evidence archived");};
    auto save=[&](const QString &path,const QByteArray &bytes){QFile f(out.filePath(path));return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
    auto wait=[](auto condition,int limit=30000){QElapsedTimer t;t.start();while(!condition()&&t.elapsed()<limit)QTest::qWait(20);return condition();};
    auto settle=[&](int limit=30000){return wait([&]{return active.ready&&!active.busy()&&active.inputContext().isEmpty();},limit)&&(QTest::qWait(120),active.ready&&!active.busy());};
    auto number=[](const QJsonValue &v){return v.isString()?v.toString().toDouble():v.toDouble(NAN);};
    auto relative=[](double x,double y){return std::abs(x-y)/qMax(qMax(std::abs(x),std::abs(y)),1e-30);};
    auto button=[&](const QString &name){auto b=shell.findChild<QPushButton *>(name);if(!check(b&&b->isEnabled(),"Study control "+name))return false;b->click();QTest::qWait(60);return true;};
    const auto group=qEnvironmentVariable("EVOLVER_CC_GROUP");
    const QStringList groups{"loads","circle-20-add1","circle-20-add2","circle-40-add1","circle-40-add2","circle-60-add1","circle-60-add2","circle-80-add1","circle-80-add2","ellipse-30","ellipse-60","drop-flat-30","drop-flat-60","shape-drop","shape-plug","shape-sleeve","shape-bridge","shape-blob"};
    if(!check(group.isEmpty()||groups.contains(group),"verification scope "+(group.isEmpty()?QString("all"):group)))return 2;
    auto includes=[&](const QString &name){return group.isEmpty()||group==name;};
    // Allow the existing 4000-step certificate to finish on the fine mesh.
    // This is a watchdog, not an energy or convergence tolerance (R-36).
    constexpr int runTimeout=5400000;
    if(!check(settle(),"real engine ready")||!check(shell.isVisible()&&shell.windowHandle()&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"real window exposed off desktop"))return 1;
    const auto renderer=shell.viewport->renderer.toLower();log<<"renderer "<<renderer<<" GL "<<shell.viewport->version<<'\n';
    if(!check(QGuiApplication::platformName()=="windows"&&shell.viewport->isValid()&&!renderer.isEmpty()&&!renderer.contains("software")&&!renderer.contains("llvmpipe")&&!renderer.contains("gdi generic"),"native hardware graphics"))return 1;
    if(auto autosave=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))autosave->setChecked(false);
    if(auto mode=shell.findChild<QComboBox *>("workspaceMode"))mode->setCurrentIndex(2);
    log<<"Fixed tolerances: G-CC1 polygon energy1e-3 relative; G-CC2 energy/slope1e-3 relative; G-CC7 replay1e-12 relative.\n";
    log<<"Smooth gap1 energies are recorded, without an acceptance tolerance. Solve schedule:3refinements/300CG approach iterations including final mesh, then plain40/certificate tolerance1e-10, cap4000. Circular oracle |E|<0.25 and ellipse theta30 use mesh0.2; other solved cases use0.3.\n";log.flush();
    log<<"Starting shapes: G-CC3 energy1e-3/contact radius1e-2 relative; contact level-set1e-8 absolute model units (L0=1); volume1e-8 relative; replay1e-12. New fixtures CG100/1refinement, flat drops CG100/3refinements; same plain40/1e-10/cap4000. Gap1 throughout.\n";log.flush();
    auto run=[&](const QString &name,const FluidDesign &d,bool solve,double expected=NAN,bool shapeGate=false,double finalTarget=NAN,double expectedRadius=NAN)->Result {
        Result result;log<<"== "<<name<<'\n';log.flush();QString why;
        shell.applyDesignEdit(d,"Channel physics fixture "+name);
        if(!check(shell.saveDesign(out.filePath(name+".evfd"),&why),name+" save: "+why)||!check(shell.showDesignPanel("Study"),name+" Study shown"))return result;
        QTest::qWait(80);
        if(!button("designStudy_generate")||!check(shell.studyStatus.startsWith("Generated"),name+" Generate: "+shell.studyStatus))return result;
        if(!button("designStudy_preview"))return result;
        const bool previewed=wait([&]{return !shell.studyValidation;},120000)&&shell.studyStatus.contains("accepted");
        if(!check(previewed,name+" Preview: "+shell.studyStatus))return result;
        if(!button("designStudy_apply"))return result;
        const bool applied=wait([&]{return !shell.studyValidation;},120000)&&settle();
        if(!check(applied,name+" Apply: "+shell.studyStatus+QString(" ready%1 busy%2 context%3").arg(active.ready).arg(active.busy()).arg(active.inputContext()))) {
            save(name+".apply.stdout.txt",active.stdoutBytes);save(name+".apply.stderr.txt",active.stderrBytes);return result;
        }
        if(!check(shell.loadedDesignHash==d.sha256Hex(),name+" applied provenance"))return result;
        const QString generated=out.filePath(name+".generated.fe");
        if(!check(QFileInfo::exists(generated),name+" applied datafile exists"))return result;
        Evaluator evaluator(d);const auto host=fluidShapeHost(d,d.features[1],&why);const auto mesh=fluidShapeMesh(d,d.features[1],evaluator,d.mesh.targetLength.toDouble());
        const auto kind=d.features[1].dims.value("shape","plug");const int expectedLoops=kind=="blob"?0:kind=="drop"?1:2;
        if(!check(host.has_value()&&mesh.errors.isEmpty()&&mesh.loops.size()==(shapeGate?expectedLoops:2),name+" production seed reference: "+why+mesh.errors.join("; ")))return result;
        const QVector<int> loop=mesh.loops.isEmpty()?QVector<int>{}:mesh.loops[0];result.samples=int(loop.size());double polygonPerimeter=0,freeArea=0;
        for(int i=0;i<loop.size();++i)polygonPerimeter+=norm(mesh.mesh.vertices[loop[i]].p-mesh.mesh.vertices[loop[(i+1)%loop.size()]].p);
        for(const auto &t:mesh.mesh.triangles){const auto a=mesh.mesh.vertices[t.v[0]].p,b=mesh.mesh.vertices[t.v[1]].p,c=mesh.mesh.vertices[t.v[2]].p;freeArea+=norm(cross(b-a,c-a))/2;}
        const double height=shapeGate?NAN:std::abs(dot(host->a,mesh.mesh.vertices[mesh.loops[1][0]].p-mesh.mesh.vertices[loop[0]].p));
        const double theta=d.parameters[0].expression.toDouble(),cosine=std::cos(theta*M_PI/180);
        const double polygon=freeArea-cosine*polygonPerimeter*height,smooth=2*prismArea(*host)-cosine*prismPerimeter(*host)*height;
        log<<name<<" samples "<<result.samples<<" actual_contact_h "<<num(result.samples?polygonPerimeter/result.samples:0)<<" polygon_reference "<<num(polygon)<<" smooth_reference "<<num(smooth)<<'\n';log.flush();
        const double target=std::isfinite(finalTarget)?finalTarget:d.features[1].dims.contains("volume")?d.features[1].dims["volume"].toDouble():mesh.seedVolume;
        QString prefix;
        if(shapeGate){prefix="conj_grad off\ngap_constant := 1\n";if(std::isfinite(finalTarget))prefix+="volume_Water := "+num(finalTarget)+"\n";
            for(const auto &command:prefix.split('\n',Qt::SkipEmptyParts))if(!check(shell.dispatch(command,"Channel physics runtime target")&&settle(),name+" runtime setting "+command))return result;
            log<<name<<" seed_volume "<<num(mesh.seedVolume)<<" requested_volume "<<num(target)<<" kind "<<kind<<'\n';log.flush();
        }
        if(solve) {
            if(auto program=shell.programPanel)program->checkpointFirst->setChecked(false);
            const auto begin=active.stdoutBytes.size();
            if(!button("designStudy_solve")||!check(shell.studyStatus.startsWith("Solve submitted"),name+" Solve: "+shell.studyStatus))return result;
            QElapsedTimer progress;progress.start();
            const bool solved=wait([&]{if(progress.elapsed()>5000){save(name+".solve-progress.txt",active.stdoutBytes.mid(begin));progress.restart();}return active.ready&&!active.busy()&&active.inputContext().isEmpty();},runTimeout);
            save(name+".solve-progress.txt",active.stdoutBytes.mid(begin));
            if(!check(solved&&settle(),name+" Solve ready"))return result;
        }
        result.energy=number(active.stateValues["total_energy"]);
        result.error=relative(result.energy,polygon);
        log<<name<<" energy "<<num(result.energy)<<" polygon_relative "<<num(result.error)<<" smooth_relative "<<num(relative(result.energy,smooth))<<'\n';log.flush();
        if(!check(std::isfinite(result.energy),name+" authoritative energy finite"))return result;
        if(!solve&&d.features[0].dims.value("gap_constant")=="0")check(result.error<=1e-3,name+" G-CC1 polygon energy");
        if(solve&&std::isfinite(expected)) {log<<name<<" oracle "<<num(expected)<<" relative "<<num(relative(result.energy,expected))<<'\n';check(relative(result.energy,expected)<=1e-3,name+(shapeGate?" G-CC3 spherical-cap energy":" G-CC2 circular energy"));}
        const auto marker=active.stdoutBytes.size();
        if(solve) {
            if(!check(shell.dispatch("printf \"CC_SOLVE %.17g %.17g %.17g %.17g %.17g %.17g %.17g\\n\",gui_converge_steps,abs(total_energy-gui_converge_previous),body[1].volume,min(edge,length),max(edge,length),min(facet,area),max(facet,area)","Channel physics"),name+" convergence read dispatched")||!check(settle(),name+" convergence read ready"))return result;
            wait([&]{return active.stdoutBytes.mid(marker).contains("CC_SOLVE");});
            const auto m=QRegularExpression("CC_SOLVE ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+)").match(QString::fromUtf8(active.stdoutBytes.mid(marker)));
            log<<name<<" convergence "<<m.captured(0)<<'\n';
            check(m.hasMatch()&&m.captured(1).toDouble()>0&&m.captured(1).toDouble()<d.study.convergenceIterations,name+" convergence before cap");
            check(m.hasMatch()&&relative(m.captured(3).toDouble(),target)<=1e-8,name+" target volume1e-8");
            check(m.hasMatch()&&m.captured(4).toDouble()>0&&m.captured(6).toDouble()>0,name+" positive final edge lengths and facet areas");
        }
        if(shapeGate){
            if(!check(active.stateValues.value("constraints").isArray(),name+" authoritative constraint declarations"))return result;
            QSet<QString> contactConstraints;for(const auto &value:active.stateValues["constraints"].toArray()){const auto c=value.toObject();if(!check(c.contains("nonnegative")&&c.contains("nonpositive"),name+" constraint sense published"))return result;if(!c["nonnegative"].toBool()&&!c["nonpositive"].toBool())contactConstraints.insert(c["number"].toString());}
            const auto generation=active.stateGeneration,revision=active.stateRevision;quint64 offset=0,seen=0,total=0;bool complete=false;QSet<QString> ids;QVector<Vec3> contact;QJsonArray records;double residual=0;int pages=0;
            for(;pages<8192;++pages){if(!drain())return result;const auto before=active.elementPages;if(!check(shell.requestElementPage(ElementKey::Vertex,offset),name+" request authoritative vertex page"))return result;
                if(!check(wait([&]{return active.failed||(active.elementPages>before&&active.elementPage.value("type").toString()=="vertex"&&!active.elementPage.value("by_id").toBool()&&active.elementPage.value("offset").toString().toULongLong()==offset);})&&!active.failed,name+" authoritative vertex page received")){save(name+".page-failure.json",QJsonDocument(QJsonObject{{"requested_offset",QString::number(offset)},{"page",active.elementPage},{"failed",active.failed},{"ready",active.ready},{"protocol_error",active.lastProtocolError}}).toJson());save(name+".page-failure.stdout.txt",active.stdoutBytes);save(name+".page-failure.stderr.txt",active.stderrBytes);drain();return result;}
                if(!check(active.elementPageGeneration==generation&&active.elementPageRevision==revision&&active.stateGeneration==generation&&active.stateRevision==revision,name+" vertex page revision stable"))return result;
                const auto page=active.elementPage;const auto count=page["total"].toString().toULongLong();if(pages==0)total=count;else if(!check(count==total,name+" vertex page total stable"))return result;
                for(const auto &value:page["elements"].toArray()){const auto vertex=value.toObject();const auto coordinates=vertex.value("coordinates").toArray();const auto id=vertex["id"].toString();
                    if(!(vertex["valid"].toBool()&&!ids.contains(id)&&coordinates.size()==3)){check(false,name+" invalid authoritative vertex record "+id);return result;}ids.insert(id);++seen;
                    bool ok=true;double x[3];for(int k=0;k<3;++k){bool parsed=false;x[k]=coordinates[k].toString().toDouble(&parsed);ok&=parsed&&std::isfinite(x[k]);}if(!ok){check(false,name+" nonfinite authoritative coordinates "+id);return result;}
                    bool on=false;for(const auto &c:vertex["constraints"].toArray())on|=contactConstraints.contains(c.toObject()["number"].toString());if(!on)continue;const Vec3 p{x[0],x[1],x[2]};contact<<p;records<<vertex;residual=std::max(residual,std::abs(prismValue(*host,p)));
                    if(std::isfinite(expectedRadius)&&host->patchNames.value(prismPatch(*host,p))!="flat -v"){check(false,name+" spherical cap left the known flat");return result;}
                }
                if(!page["more"].toBool()){complete=true;++pages;break;}const auto next=page["next_offset"].toString().toULongLong();if(!check(next>offset,name+" vertex cursor advances"))return result;offset=next;
            }
            if(!check(complete&&seen==total,name+" all authoritative vertices covered")||!check(mesh.loops.isEmpty()?contact.isEmpty():!contact.isEmpty(),name+" expected contact vertices present")||!check(residual<1e-8,name+" contact vertices stay on level set1e-8"))return result;
            check(true,name+" finite unique authoritative vertex records");if(std::isfinite(expectedRadius))check(true,name+" spherical cap remains on the known flat");
            double radius=NAN;if(!contact.isEmpty()){Vec3 centre;for(auto p:contact)centre=centre+p;centre=centre*(1.0/contact.size());radius=0;for(auto p:contact)radius+=std::hypot(p.x-centre.x,p.z-centre.z);radius/=contact.size();}
            log<<name<<" element_pages "<<pages<<" vertices "<<seen<<" contact_vertices "<<contact.size()<<" max_host_residual "<<num(residual)<<" mean_contact_radius "<<num(radius)<<'\n';log.flush();
            if(std::isfinite(expectedRadius)){log<<name<<" radius_oracle "<<num(expectedRadius)<<" relative "<<num(relative(radius,expectedRadius))<<'\n';check(std::isfinite(radius)&&relative(radius,expectedRadius)<=1e-2,name+" G-CC3 contact radius");}
            save(name+".contact.json",QJsonDocument(QJsonObject{{"generation",QString::number(generation)},{"revision",QString::number(revision)},{"vertex_count",QString::number(seen)},{"contacts",records},{"max_residual",num(residual)},{"mean_radius",num(radius)}}).toJson());
        }
        const QString script=prefix+(solve?QString("fluid_solve\n"):QString())+"printf \"CC_REPLAY %.17g\\n\",total_energy\nq\nq\n";
        if(!check(save(name+".replay.cmd",script.toUtf8()),name+" replay script saved"))return result;
        QProcess cli;cli.setWorkingDirectory(active.workingDirectory());auto env=QProcessEnvironment::systemEnvironment();env.insert("EVOLVERPATH",active.searchPath());cli.setProcessEnvironment(env);
        cli.start(QFileInfo("build-native/bin/evolver.exe").absoluteFilePath(),{"-p1","-x","-f",out.filePath(name+".replay.cmd"),generated});
        QByteArray stdoutBytes,stderrBytes;QElapsedTimer progress;progress.start();
        const bool started=cli.waitForStarted(5000),finished=started&&wait([&]{stdoutBytes+=cli.readAllStandardOutput();stderrBytes+=cli.readAllStandardError();if(progress.elapsed()>5000){save(name+".replay.stdout.txt",stdoutBytes);save(name+".replay.stderr.txt",stderrBytes);progress.restart();}return cli.state()==QProcess::NotRunning;},runTimeout);
        if(started&&!finished){cli.kill();cli.waitForFinished(5000);}
        stdoutBytes+=cli.readAllStandardOutput();stderrBytes+=cli.readAllStandardError();
        save(name+".replay.stdout.txt",stdoutBytes);save(name+".replay.stderr.txt",stderrBytes);save(name+".state.json",QJsonDocument(active.stateValues).toJson());
        const auto match=QRegularExpression("CC_REPLAY ([-+0-9.eE]+)").match(QString::fromUtf8(stdoutBytes));
        check(finished&&cli.exitCode()==0&&!stderrBytes.contains("ERROR")&&!stdoutBytes.contains("ERROR"),name+" fresh CLI exits cleanly");
        const double replay=match.hasMatch()?match.captured(1).toDouble():NAN;
        log<<name<<" replay "<<num(replay)<<" relative "<<num(relative(result.energy,replay))<<'\n';
        check(match.hasMatch()&&relative(result.energy,replay)<=1e-12,name+" G-CC7 fresh CLI energy");result.ok=passed;return result;
    };
    if(includes("loads"))for(bool ellipse:{false,true})for(double theta:{30.,60.}) {
        const QString base=(ellipse?"ellipse":"circle")+QString("-t%1").arg(theta);Result coarse,fine;
        for(double h:{0.1,0.05}) {
            const auto d=fixture(ellipse,theta,2,h,0);const auto r=run(base+"-h"+num(h)+"-gap0",d,false);if(!r.ok)return 1;
            if(h==0.1)coarse=r;else fine=r;
            if(!run(base+"-h"+num(h)+"-gap1",fixture(ellipse,theta,2,h,1),false).ok)return 1;
        }
        if(fine.samples==coarse.samples) {
            log<<base<<" requested0.1/0.05 share the same volume-refined contact sampling; measure h^2 using actual contact spacing and extra0.025 mesh.\n";
            coarse=fine;fine=run(base+"-h0.025-gap0",fixture(ellipse,theta,2,0.025,0),false);if(!fine.ok)return 1;
        }
        check(fine.samples>coarse.samples&&(coarse.error<1e-12||fine.error<=0.4*coarse.error),base+" G-CC1 quadratic contact-error falloff");if(!passed)return 1;
    }
    for(double theta:{20.,40.,60.,80.})for(double added:{1.,2.}) {
        if(!includes(QString("circle-%1-add%2").arg(theta).arg(added)))continue;
        const double v=plugMinimum(theta,1).volume+added,expected=plugEnergy(v,theta,1);
        if(!check(std::isfinite(expected),"circular plug oracle finite"))return 1;
        // A small total energy needs a finer absolute discretization to
        // satisfy the unchanged relative oracle tolerance (R-34).
        const auto d=fixture(false,theta,v,std::abs(expected)<0.25?0.2:0.3,1);
        if(!run(QString("circle-solve-t%1-add%2").arg(theta).arg(added),d,true,expected).ok)return 1;
    }
    for(double theta:{30.,60.}) {
        if(!includes(QString("ellipse-%1").arg(theta)))continue;
        const double ellipseH=theta==30?0.2:0.3;const auto d=fixture(true,theta,4,ellipseH,1);QString why;const auto host=fluidShapeHost(d,d.features[1],&why);
        if(!check(host.has_value(),"ellipse slope host: "+why))return 1;
        const auto first=run(QString("ellipse-solve-t%1-v4").arg(theta),d,true);if(!first.ok)return 1;
        const auto second=run(QString("ellipse-solve-t%1-v5").arg(theta),fixture(true,theta,5,ellipseH,1),true);if(!second.ok)return 1;
        const double expected=plugEnergyPrism(5,theta,prismPerimeter(*host),prismArea(*host),4,first.energy)-first.energy;
        log<<"ellipse theta "<<num(theta)<<" energy slope "<<num(second.energy-first.energy)<<" oracle "<<num(expected)<<'\n';
        check(relative(second.energy-first.energy,expected)<=1e-3,"ellipse G-CC2 prism energy slope");if(!passed)return 1;
    }
    for(double theta:{30.,60.})if(includes(QString("drop-flat-%1").arg(theta))){const auto oracle=sphericalCap(0.05,theta);const auto d=startingFixture("drop","slot",0.04,0.05,theta);
        if(!run(QString("flat-drop-t%1").arg(theta),d,true,oracle.energy,true,0.05,oracle.footprint).ok)return 1;}
    for(const auto &kind:QStringList{"drop","plug","sleeve","bridge","blob"})if(includes("shape-"+kind)){
        const QString profile=kind=="drop"||kind=="plug"?"ellipse":kind=="bridge"?"slot":"circle";const double volume=kind=="plug"?4:kind=="sleeve"?1:kind=="bridge"?0.1:0.05;const double h=kind=="drop"?0.03:kind=="bridge"?0.06:kind=="blob"?0.05:0.2;
        auto fixtureDesign=startingFixture(kind,profile,volume,h);if(kind=="sleeve")fixtureDesign.study.iterations=1000;
        const auto shapeResult=run("starting-"+kind,fixtureDesign,true,NAN,true);if(!shapeResult.ok)return 1;
        // Connected collar, R1, V1, theta60: first-integral quadrature, advisory until the Task25 oracle.
        if(kind=="sleeve"){const double collar=2.9026609881121965;log<<"starting-sleeve collar_reference "<<num(collar)<<" relative "<<num(relative(shapeResult.energy,collar))<<'\n';check(relative(shapeResult.energy,collar)<=1e-2,"starting-sleeve collar energy1e-2");}
    }
    drain();log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}

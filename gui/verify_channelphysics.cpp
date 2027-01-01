#include "verify_workspacecommon.h"
#include "shell.h"
#include "verifysettle.h"
#include "ide/programrunner.h"
#include "engine.h"
#include "viewport.h"
#include "authoring/validation.h"
#include "fluid/fluidshape.h"
#include "fluid/placefluidpanel.h"
#include "tests/fluidfixture.h"
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>
#include "fluid/meniscus.h"
#include "fluid/regime.h"
#include "fluid/results.h"
#include "mcp/existence.h"
#include "mcp/tools_design.h"
#include "mcp/tools_study.h"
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
    auto archive=[&]{if(active.records.isEmpty())return active.traceComplete();const auto bytes=active.records.join('\n').toUtf8()+"\n";const bool ok=active.traceComplete()&&records.write(bytes)==bytes.size()&&records.flush();if(ok)active.releaseEventRecords();return ok;};
    auto drain=[&]{return check(archive(),"engine event evidence archived");};
    auto save=[&](const QString &path,const QByteArray &bytes){QFile f(out.filePath(path));return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
    auto wait=[](auto condition,int limit=30000){QElapsedTimer t;t.start();while(!condition()&&t.elapsed()<limit)QTest::qWait(20);return condition();};
    auto settle=[&](int limit=30000){return Verify::settled(shell,active,limit);};
    auto number=[](const QJsonValue &v){return v.isString()?v.toString().toDouble():v.toDouble(NAN);};
    auto relative=[](double x,double y){return std::abs(x-y)/qMax(qMax(std::abs(x),std::abs(y)),1e-30);};
    auto button=[&](const QString &name){auto b=shell.findChild<QPushButton *>(name);if(!check(b&&b->isEnabled(),"Study control "+name))return false;b->click();QTest::qWait(60);return true;};
    const auto group=qEnvironmentVariable("EVOLVER_CC_GROUP");
    const QStringList groups{"loads","circle-20-add1","circle-20-add2","circle-40-add1","circle-40-add2","circle-60-add1","circle-60-add2","circle-80-add1","circle-80-add2","ellipse-30","ellipse-60","drop-flat-30","drop-flat-60","circle-drop-rim","solid-free","solid-vessel","shape-drop","shape-plug","shape-sleeve","shape-bridge","shape-blob","limit-20","limit-40","limit-60","limit-80","limit-campaign-30","sleeve-oracle","bridge-oracle","stability-plug","stability-sleeve5","stability-sleeve2","gap-plug","gap-plug-g0","gap-plug-g1","gap-sleeve","gap-sleeve-g0","gap-sleeve-g1","split","migrate"};
    if(!check(group.isEmpty()||groups.contains(group),"verification scope "+(group.isEmpty()?QString("all"):group)))return 2;
    auto includes=[&](const QString &name){return group.isEmpty()||group==name;};
    // Allow the existing 4000-step certificate to finish on the fine mesh.
    // This is a watchdog, not an energy or convergence tolerance (R-36).
    constexpr int runTimeout=10800000;
    if(!check(settle(),"real engine ready")||!check(shell.isVisible()&&shell.windowHandle()&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"real window exposed off desktop"))return 1;
    const auto renderer=shell.viewport->renderer.toLower();log<<"renderer "<<renderer<<" GL "<<shell.viewport->version<<'\n';
    if(!check(QGuiApplication::platformName()=="windows"&&shell.viewport->isValid()&&!renderer.isEmpty()&&!renderer.contains("software")&&!renderer.contains("llvmpipe")&&!renderer.contains("gdi generic"),"native hardware graphics"))return 1;
    if(auto autosave=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))autosave->setChecked(false);
    if(auto mode=WorkspaceEvidence::selector(shell))mode->setCurrentIndex(2);
    log<<"Fixed tolerances: G-CC1 polygon energy1e-3 relative; G-CC2 energy/slope1e-3 relative; G-CC7 replay1e-12 relative.\n";
    log<<"Smooth gap1 energies are recorded, without an acceptance tolerance. Solve schedule:3refinements/300CG approach iterations including final mesh, then plain40/certificate tolerance1e-10, cap4000; circular cases use the Newton schedule (solve). Circular oracle |E|<0.25 and ellipse theta30 use mesh0.2; other solved cases use0.3.\n";log.flush();
    log<<"Starting shapes: G-CC3 energy1e-3/contact radius1e-2 relative; contact level-set1e-8 absolute model units (L0=1); volume1e-8 relative; replay1e-12. New fixtures CG100/1refinement, flat drops CG100/3refinements; same plain40/1e-10/cap4000. Gap1 throughout.\n";log.flush();
    QString extraRuntime;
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
        // The finest load case is a 27 MB datafile: 18 s to load on an idle computer.
        const bool applied=wait([&]{return !shell.studyValidation;},120000)&&settle(120000);
        if(!check(applied,name+" Apply: "+shell.studyStatus+QString(" ready%1 busy%2 context%3").arg(active.ready).arg(active.busy()).arg(active.inputContext()))) {
            save(name+".apply.stdout.txt",active.stdoutBytes);save(name+".apply.stderr.txt",active.stderrBytes);return result;
        }
        if(!check(shell.loadedDesignHash==d.sha256Hex(),name+" applied provenance"))return result;
        const QString generated=out.filePath(name+".generated.fe");
        if(!check(QFileInfo::exists(generated),name+" applied datafile exists"))return result;
        const auto seed=std::find_if(d.features.cbegin(),d.features.cend(),[](const Feature &f) {
            return f.kind==FeatureKind::FluidShape&&!f.suppressed;
        });
        if(!check(seed!=d.features.cend(),name+" active seed"))return result;
        Evaluator evaluator(d);const auto host=fluidShapeHost(d,*seed,&why);const auto mesh=fluidShapeMesh(d,*seed,evaluator,d.mesh.targetLength.toDouble());
        const auto kind=seed->dims.value("shape","plug");const int expectedLoops=kind=="blob"||kind=="solid"?0:kind=="drop"?1:2;
        if(!check((kind=="solid"||host.has_value())&&mesh.errors.isEmpty()&&mesh.loops.size()==(shapeGate?expectedLoops:2),name+" production seed reference: "+why+mesh.errors.join("; ")))return result;
        const QVector<int> loop=mesh.loops.isEmpty()?QVector<int>{}:mesh.loops[0];result.samples=int(loop.size());double polygonPerimeter=0,freeArea=0;
        for(int i=0;i<loop.size();++i)polygonPerimeter+=norm(mesh.mesh.vertices[loop[i]].p-mesh.mesh.vertices[loop[(i+1)%loop.size()]].p);
        for(const auto &t:mesh.mesh.triangles){const auto a=mesh.mesh.vertices[t.v[0]].p,b=mesh.mesh.vertices[t.v[1]].p,c=mesh.mesh.vertices[t.v[2]].p;freeArea+=norm(cross(b-a,c-a))/2;}
        const double height=shapeGate?NAN:std::abs(dot(host->a,mesh.mesh.vertices[mesh.loops[1][0]].p-mesh.mesh.vertices[loop[0]].p));
        const double theta=d.parameters.isEmpty()?90:d.parameters[0].expression.toDouble(),cosine=std::cos(theta*M_PI/180);
        const double polygon=freeArea-cosine*polygonPerimeter*height,smooth=host?2*prismArea(*host)-cosine*prismPerimeter(*host)*height:NAN;
        log<<name<<" samples "<<result.samples<<" actual_contact_h "<<num(result.samples?polygonPerimeter/result.samples:0)<<" polygon_reference "<<num(polygon)<<" smooth_reference "<<num(smooth)<<'\n';log.flush();
        const double target=std::isfinite(finalTarget)?finalTarget:seed->dims.contains("volume")?seed->dims["volume"].toDouble():mesh.seedVolume;
        QString prefix;
        if(shapeGate){prefix="conj_grad off\ngap_constant := 1\n";if(std::isfinite(finalTarget))prefix+="volume_Water := "+num(finalTarget)+"\n";prefix+=extraRuntime;
            for(const auto &command:prefix.split('\n',Qt::SkipEmptyParts))if(!check(shell.dispatch(command,"Channel physics runtime target")&&settle(),name+" runtime setting "+command))return result;
            log<<name<<" seed_volume "<<num(mesh.seedVolume)<<" requested_volume "<<num(target)<<" kind "<<kind<<'\n';log.flush();
        }
        if(solve) {
            if(shell.programRunner)shell.programRunner->checkpointFirst=false;
            const auto begin=active.stdoutBytes.size();
            if(!button("designStudy_solve")||!check(shell.studyStatus.startsWith("Solve submitted"),name+" Solve: "+shell.studyStatus))return result;
            QElapsedTimer progress;progress.start();
            // A long solve sends more events than the journal holds (FIX-462).
            // A failed archive stays failed, so drain() reports it later.
            const bool solved=wait([&]{archive();if(progress.elapsed()>5000){save(name+".solve-progress.txt",active.stdoutBytes.mid(begin));progress.restart();}return active.ready&&!active.busy()&&active.inputContext().isEmpty();},runTimeout);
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
            const bool newton=d.study.solver=="newton";const QString finish=newton?"fluid_relax_converged,solve_status":"gui_converge_steps,abs(total_energy-gui_converge_previous)";
            if(!check(shell.dispatch("printf \"CC_SOLVE %.17g %.17g %.17g %.17g %.17g %.17g %.17g\\n\","+finish+",body[1].volume,min(edge,length),max(edge,length),min(facet,area),max(facet,area)","Channel physics"),name+" convergence read dispatched")||!check(settle(),name+" convergence read ready"))return result;
            wait([&]{return active.stdoutBytes.mid(marker).contains("CC_SOLVE");});
            const auto m=QRegularExpression("CC_SOLVE ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+)").match(QString::fromUtf8(active.stdoutBytes.mid(marker)));
            log<<name<<" convergence "<<m.captured(0)<<'\n';
            if(newton)check(m.hasMatch()&&m.captured(1).toDouble()==1&&m.captured(2).toDouble()==0,name+" solve converged to a stable equilibrium");
            else check(m.hasMatch()&&m.captured(1).toDouble()>0&&m.captured(1).toDouble()<d.study.convergenceIterations,name+" convergence before cap");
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
        cli.start(QFileInfo(active.executablePath()).dir().filePath("evolver.exe"),{"-p1","-x","-f",out.filePath(name+".replay.cmd"),generated});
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
    for (const auto &solidGroup : {QString("solid-free"),QString("solid-vessel")}) {
        if(!includes(solidGroup))continue;
        auto d=startingFixture("drop","circle",1,0.20);
        d.features.removeLast();
        d.features[0].dims.remove("extent");
        d.features[0].symmetric=true;
        d.sketches[0].entities[0].radius=2;
        if(solidGroup=="solid-vessel"){
            QFile sourceFile("planning/gui/validation/fluid-statics-fs1/shared-prism.evfd");
            QString why;
            if(!check(sourceFile.open(QIODevice::ReadOnly),"open saved shared prism"))return 1;
            const auto fixture=FluidDesign::fromJson(QJsonDocument::fromJson(sourceFile.readAll()).object(),&why);
            if(!check(fixture.has_value(),"parse saved shared prism: "+why))return 1;
            d=*fixture;
            d.fluids[1].tension="1";
            d.gravity.enabled=false;
            d.mesh.targetLength="0.20";
        }
        d.study.refinements=1;d.study.iterations=200;d.study.conjugateGradient=true;
        d.study.tolerance="1e-8";d.study.convergenceIterations=3000;
        const Id source=addScaleneSeedSource(d);
        const double radius=std::cbrt(3/(4*M_PI));

        shell.applyDesignEdit(d,"Scalene construction fixture");
        const auto initialHash=shell.design.sha256Hex();
        const int initialUndo=shell.designUndo.index();
        if(!check(shell.showPlaceFluid(),"open production Place fluid")||!shell.placeFluidPanel)return 1;
        auto *card=shell.placeFluidPanel->findChild<QToolButton *>("placeShapeSolid");
        if(!check(card&&card->isEnabled(),"From solid card"))return 1;
        card->click();
        auto *sources=shell.placeFluidPanel->findChild<QComboBox *>("placeSourceSolid");
        auto *volume=shell.placeFluidPanel->findChild<QLineEdit *>("placeVolume");
        auto *ok=shell.placeFluidPanel->findChild<QPushButton *>("placeOk");
        auto *volumeLabel=shell.placeFluidPanel->findChild<QLabel *>("placeVolumes");
        if(!check(sources&&sources->isVisible()&&sources->currentData()==source&&volume&&ok&&volumeLabel,
                "source combo selects the construction feature by ID"))return 1;
        auto enterVolume=[&](const QString &text) {
            volume->selectAll();
            QTest::keyClicks(volume,text);
        };
        enterVolume("125");
        if(!check(wait([&]{return volumeLabel->text().contains("reaches");})&&!ok->isEnabled()&&
                shell.design.sha256Hex()==initialHash,"oversized seed blocks OK and preserves the design"))return 1;
        enterVolume("1");
        if(!check(wait([&]{return ok->isEnabled();}),"closed free seed previews"))return 1;
        if(!button("placeCancel")||!check(shell.design.sha256Hex()==initialHash&&
                shell.designUndo.index()==initialUndo,"Cancel restores the source design"))return 1;
        if(!check(shell.showPlaceFluid()&&shell.placeFluidPanel,"reopen Place fluid"))return 1;
        card=shell.placeFluidPanel->findChild<QToolButton *>("placeShapeSolid");
        if(!check(card,"From solid card after reopening"))return 1;
        card->click();
        if(!check(wait([&]{auto *control=shell.findChild<QPushButton *>("placeOk");return control&&control->isEnabled();}),
                "repeat seed preview")||!button("placeOk"))return 1;
        const auto placed=shell.design;
        const auto placementHash=placed.sha256Hex();
        if(!check(placed.features.last().dims.value("source")==source&&shell.designUndo.index()==initialUndo+1,
                "one accepted placement stores the source ID in one Undo entry"))return 1;
        shell.designUndo.undo();
        if(!check(shell.design.sha256Hex()==initialHash,"Undo restores source-only design"))return 1;
        shell.designUndo.redo();
        if(!check(shell.design.sha256Hex()==placementHash,"Redo restores placement"))return 1;
        if(!run(solidGroup,placed,true,4*M_PI*radius*radius,true,1).ok)return 1;
        const auto marker=active.stdoutBytes.size();
        if(!check(shell.dispatch("printf \"SOLID_PRESSURE %.17g\\n\",body[1].pressure","Solid seed physics")&&settle(),
                "authoritative pressure read"))return 1;
        const auto pressure=QRegularExpression("SOLID_PRESSURE ([-+0-9.eE]+)")
                .match(QString::fromUtf8(active.stdoutBytes.mid(marker)));
        log<<"pressure "<<pressure.captured(1)<<" spherical oracle "<<num(2/radius)<<'\n';
        if(!check(pressure.hasMatch()&&relative(pressure.captured(1).toDouble(),2/radius)<=0.002,
                "free sphere pressure within 0.002 relative"))return 1;
        QFile saved(out.filePath(solidGroup + ".evfd"));
        QString why;
        if(!check(saved.open(QIODevice::ReadOnly),"read saved placement"))return 1;
        const auto reopened=FluidDesign::fromJson(QJsonDocument::fromJson(saved.readAll()).object(),&why);
        if(!check(reopened&&reopened->sha256Hex()==placementHash&&
                reopened->features.last().dims.value("source")==source,"saved placement round-trips the source reference"))return 1;
        auto moved=placed;
        for(auto &feature:moved.features)
            if(feature.id==source)feature.origin.z="3";
        const auto generation=active.stateGeneration;
        shell.applyDesignEdit(moved,"Move construction source past end");
        if(!check(!shell.generateDesignStudy()&&shell.studyStatus.contains("reaches")&&
                active.stateGeneration==generation&&shell.loadedDesignHash==placementHash,
                "source edit invalidates generation and preserves the applied simulation"))return 1;
    }
    if(includes("circle-drop-rim")) {
        auto d=startingFixture("drop","circle",1,0.12);
        auto &wall=d.features[0];
        wall.dims.remove("extent");
        wall.symmetric=true;
        d.sketches[0].entities[0].radius=2;
        d.features[1].dims["anchor_s"]="0.25";
        d.units.system="dimensionless";
        d.fluids[0].density="0";d.fluids[1].density="1";
        d.gravity.enabled=true;d.gravity.direction={"0","1","0"};d.gravity.bond="0.05";
        d.study.refinements=1;d.study.iterations=300;
        d.study.tolerance="1e-7";d.study.convergenceIterations=3000;
        // Hand-seeded transverse-load reference, fluid-statics-loaded checks.
        if(!run("finite-circle-drop",d,true,2.1425766,true,1).ok)return 1;
    }
    for(double theta:{20.,40.,60.,80.})for(double added:{1.,2.}) {
        if(!includes(QString("circle-%1-add%2").arg(theta).arg(added)))continue;
        const double v=plugMinimum(theta,1).volume+added,expected=plugEnergy(v,theta,1);
        if(!check(std::isfinite(expected),"circular plug oracle finite"))return 1;
        // A small total energy needs a finer absolute discretization to
        // satisfy the unchanged relative oracle tolerance (R-34).
        auto d=fixture(false,theta,v,std::abs(expected)<0.25?0.2:0.3,1);
        // FIX-631: on the gradient schedule the contact vertices drift together
        // (shortest edge 1.5e-4). That holds the steps down, and t20-add1
        // ends 1.5e-4 above the energy that solve reaches. New designs use Newton.
        d.study.solver="newton";d.study.conjugateGradient=false;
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
        const QString profile=kind=="drop"||kind=="plug"?"ellipse":kind=="bridge"?"slot":"circle";const double volume=kind=="plug"?4:kind=="sleeve"?3.5:kind=="bridge"?0.1:0.05;const double h=kind=="drop"?0.03:kind=="bridge"?0.06:kind=="blob"?0.05:0.2;
        // FIX-441: a collar must be stable to survive a long Solve. V 1 has two unstable
        // sideways modes at theta 30 to 50 and four at 60; V 3.5 at theta 20 has none.
        auto fixtureDesign=startingFixture(kind,profile,volume,h,kind=="sleeve"?20:60);if(kind=="sleeve"){fixtureDesign.study.iterations=1000;fixtureDesign.study.tolerance="1e-7";fixtureDesign.features[1].dims["thickness"]="0.38";}
        const auto shapeResult=run("starting-"+kind,fixtureDesign,true,NAN,true);if(!shapeResult.ok)return 1;
        // Connected collar, R1, V3.5, theta20: the Task25 meniscus oracle has one root.
        if(kind=="sleeve"){const auto roots=tubeSleeve(1,volume,20);if(!check(roots.size()==1,"starting-sleeve oracle root"))return 1;const double collar=roots[0].energy;log<<"starting-sleeve collar_reference "<<num(collar)<<" relative "<<num(relative(shapeResult.energy,collar))<<'\n';check(relative(shapeResult.energy,collar)<=1e-2,"starting-sleeve collar energy1e-2");}
    }
    // Task 30. Tolerances fixed at this first run from plan section 6.
    log<<"Task30 tolerances: G-CC4 0.05 absolute, self_proximity threshold 0.1 h (fixed at the first event run: caps closer than 0.5 h are still valid plugs);G-CC5, G-CC6 2e-3 relative; G-CC8 exact counts; G-CC9 error falls as the mesh gets finer, gap 1 and gap 0 (sleeve: finer at the contact line); G-CC10 1e-3 relative; G-CC11 centroid move 0.5 b.\n";log.flush();
    const auto rxNumber=QStringLiteral("([-+0-9.eE]+|nan|inf)");
    // Reads through the same dispatch route as every other control.
    auto engineValues=[&](const QString &tag,const QString &expression,int count)->QVector<double> {
        const auto marker=active.stdoutBytes.size();QStringList formats;for(int i=0;i<count;++i)formats<<"%.17g";
        if(!shell.dispatch("printf \""+tag+" "+formats.join(' ')+"\\n\","+expression,"Channel physics")||!settle())return {};
        wait([&]{return active.stdoutBytes.mid(marker).contains(tag.toUtf8());});
        QStringList parts;for(int i=0;i<count;++i)parts<<rxNumber;
        const auto m=QRegularExpression(tag+" "+parts.join(' ')).match(QString::fromUtf8(active.stdoutBytes.mid(marker)));
        QVector<double> out;if(m.hasMatch())for(int i=1;i<=count;++i)out<<m.captured(i).toDouble();return out;
    };
    auto stability=[&](const QString &name)->StabilityResult {
        StabilityResult result;if(!check(bool(shell.generatedStudy),name+" generated study present"))return result;
        const auto &study=*shell.generatedStudy;const auto marker=active.stdoutBytes.size();const auto errorMarker=active.stderrBytes.size();
        for(const auto &line:stabilityCommand(study.pinQuantities.value("1"),study.gapConstant).split('\n'))if(!check(shell.dispatch(line,"Channel physics stability")&&settle(600000),name+" stability line accepted"))return result;
        const auto text=QString::fromUtf8(active.stdoutBytes.mid(marker)),errors=QString::fromUtf8(active.stderrBytes.mid(errorMarker));save(name+".stability.txt",(text+errors).toUtf8());
        result=parseStability(text);check(!QRegularExpression("error[^0-9]{0,8}(1604|1571)",QRegularExpression::CaseInsensitiveOption).match(text+errors).hasMatch(),name+" no gap Hessian error");check(result.valid,name+" inertia read");
        log<<name<<" stability negative "<<result.negative<<" neutral "<<result.neutral<<" lambda_min "<<num(result.lambdaMin)<<'\n';log.flush();return result;
    };
    auto minimumRadius=[&](const QString &name){const auto v=engineValues("CC_RHO","min(vertex,sqrt(x^2+y^2))",1);check(v.size()==1,name+" minimum radius read");return v.value(0,NAN);};
    auto sleeveDesign=[&](double theta,double volume,double h,int gap,int refinements,double neck=0.85){auto d=startingFixture("sleeve","circle",volume,h,theta);d.features[1].dims["thickness"]=num(1-neck);d.features[0].dims["gap_constant"]=QString::number(gap);d.study.refinements=refinements;d.study.iterations=4000;d.study.tolerance="1e-7";return d;};
    auto closestMeniscus=[](const QVector<ChannelMeniscus> &all,double rho){ChannelMeniscus best;double gap=INFINITY;for(const auto &m:all)if(std::abs(m.rho0-rho)<gap){gap=std::abs(m.rho0-rho);best=m;}return best;};
    Mcp::Policy policy;policy.addRoot(QDir::currentPath(),true);policy.addRoot(out.absolutePath(),true);policy.budget.jobHours=24;policy.budget.diskGb=40;
    Mcp::EnginePool pool(active.executablePath(),out.absolutePath(),policy);Mcp::SessionManager sessions(pool,policy,out.absolutePath());Mcp::JobManager jobs;jobs.hourBudget=48;Mcp::ToolRegistry tools;
    Mcp::registerDesignTools(tools,sessions);Mcp::registerStudyTools(tools,sessions,pool,jobs);Mcp::registerJobTools(tools,jobs);
    auto existence=[&](const QString &name,const FluidDesign &d,const QString &family,QJsonObject args)->QJsonObject {
        args["design"]=d.toJson();args["family"]=family;Mcp::ToolResult queued;bool replied=false;
        Mcp::findExistence(tools,sessions,pool,jobs,args,Mcp::ToolContext{},[&](Mcp::ToolResult r){queued=r;replied=true;});
        if(!check(wait([&]{return replied;},120000)&&!queued.isError,name+" existence queued: "+queued.summary))return {};
        const auto id=queued.structured.value("id").toString();std::optional<Mcp::JobRecord> record;
        const bool finished=wait([&]{record=jobs.status(id);return record&&Mcp::jobTerminal(record->state);},runTimeout*8);
        if(!check(finished,name+" existence job finished"))return {};
        save(name+".existence.json",QJsonDocument(record->result).toJson());log<<name<<" existence state "<<record->state<<" "<<record->result.value("state").toString()<<" attempts "<<record->result.value("attempts").toInt()<<" error "<<record->result.value("error").toString()<<'\n';log.flush();return record->result;
    };
    const bool campaignLimit=group=="limit-campaign-30";
    for(double theta:{20.,30.,40.,60.,80.})if((theta!=30&&includes(QString("limit-%1").arg(theta)))||(campaignLimit&&theta==30)){
        const auto minimum=plugMinimum(theta,1);const double v=minimum.volume+(campaignLimit?0.3:1);auto d=fixture(false,theta,v,0.2,1);d.study.refinements=campaignLimit?1:2;
        if(campaignLimit){d.study.tolerance="1e-8";log<<"R-76/R-77 campaign gate: h0.2, one refinement, CG300, certificate1e-8, cap4000, seed oracle+0.3; G-CC4 tolerance remains 0.05 V*.\n";log.flush();}
        const auto result=existence(QString("limit-t%1").arg(theta),d,d.features[1].id,{{"theta",theta},{"v0",QJsonArray{v}},{"v_min",std::max(0.01,minimum.volume-0.5)},{"v_max",v+1},{"step",0.1},{"min_step",0.01},{"directions","down"},{"disabled_events",QJsonArray{"unstable"}},{"thresholds",QJsonObject{{"proximity",0.1},{"wall",0.25}}}});
        // The cap gap is (V-Vmin)/(pi r^2), so a 0.5 h threshold would end the branch pi*0.5*h above Vmin
        // (0.052 at theta 20, h 0.033) while those plugs still exist. Faceted cap positions err by about
        // h^2 kappa/8, far below 0.1 h, and crossed caps give a distance near zero at any threshold.
        QJsonObject lower;for(const auto &b:result.value("branches").toArray())for(const auto &x:b.toObject().value("boundaries").toArray())if(x.toObject().value("terminal").toBool())lower=x.toObject();
        const double fail=lower.value("v_fail").toString().toDouble();
        log<<"limit-t"<<theta<<" oracle "<<num(minimum.volume)<<" v_ok "<<lower.value("v_ok").toString()<<" v_fail "<<lower.value("v_fail").toString()<<" cause "<<lower.value("cause").toString()<<'\n';log.flush();
        check(lower.value("cause").toString()=="self_proximity",QString("limit-t%1 G-CC4 cause").arg(theta));check(std::abs(fail-minimum.volume)<=0.05,QString("limit-t%1 G-CC4 volume").arg(theta));
    }
    if(includes("sleeve-oracle")){
        const auto r=run("sleeve-t10-v3",sleeveDesign(10,3,0.05,1,0,0.746),true,NAN,true);if(!r.ok)return 1;
        const double rho=minimumRadius("sleeve-t10-v3");const auto oracle=closestMeniscus(tubeSleeve(1,3,10),rho);
        log<<"sleeve-t10-v3 rho "<<num(rho)<<" oracle_rho "<<num(oracle.rho0)<<" oracle "<<num(oracle.energy)<<" relative "<<num(relative(r.energy,oracle.energy))<<'\n';check(relative(r.energy,oracle.energy)<=2e-3,"sleeve-t10-v3 G-CC5 energy");
    }
    if(includes("bridge-oracle")){
        const double radius=M_PI/(8+M_PI);auto d=startingFixture("bridge","slot",0.05,0.06,60);d.study.refinements=2;d.study.iterations=300;
        const auto r=run("bridge-t60-v0.05",d,true,NAN,true);if(!r.ok)return 1;
        const auto roots=plateBridge(2*radius,0.05,60);if(!check(!roots.isEmpty(),"bridge oracle root"))return 1;
        const auto oracle=closestMeniscus(roots,0.17);log<<"bridge-t60-v0.05 oracle_rho "<<num(oracle.rho0)<<" oracle "<<num(oracle.energy)<<" relative "<<num(relative(r.energy,oracle.energy))<<'\n';check(relative(r.energy,oracle.energy)<=2e-3,"bridge-t60-v0.05 G-CC6 energy");
    }
    if(includes("stability-plug")){
        const double v=plugMinimum(30,1).volume+1;const auto r=run("stability-plug-t30",fixture(false,30,v,0.2,1),true);if(!r.ok)return 1;
        check(stability("stability-plug-t30").negative==0,"circular plug G-CC8 stable");
    }
    // R-58: the connected collar peaks at V 3.31 for theta 50, so V 5 is the missing one. FIX-458: V 2 at
    // theta 50 has two unstable sideways modes, as G-CC8 first said; V 3.5 at theta 20 is the stable case.
    if(includes("stability-sleeve2")){
        auto stable=sleeveDesign(20,3.5,0.2,1,1,0.62);stable.study.iterations=1000;
        const auto s=run("stability-sleeve-t20-v3.5",stable,true,NAN,true);if(!s.ok)return 1;
        check(stability("stability-sleeve-t20-v3.5").negative==0,"sleeve V3.5 theta20 G-CC8 stable");
        // A short approach, because a long one leaves the unstable collar.
        auto unstable=sleeveDesign(50,2,0.2,1,1,0.6);unstable.study.iterations=100;
        const auto r=run("stability-sleeve-t50-v2",unstable,true,NAN,true);if(!r.ok)return 1;
        check(stability("stability-sleeve-t50-v2").negative==2,"sleeve V2 theta50 G-CC8 unstable in two modes");
    }
    if(includes("stability-sleeve5")){
        const auto d=sleeveDesign(50,5,0.2,1,0);const auto result=existence("stability-sleeve-t50-v5",d,d.features[1].id,{{"theta",50.},{"v0",QJsonArray{5.}},{"v_min",4.5},{"v_max",5.5},{"step",0.5},{"directions","up"}});
        const auto rows=result.value("rows").toArray();const auto first=rows.isEmpty()?QJsonObject{}:rows[0].toObject();log<<"stability-sleeve-t50-v5 state "<<result.value("state").toString()<<" class "<<first.value("class").toString()<<" negative "<<first.value("negative").toInt()<<" row_error "<<first.value("error").toString()<<'\n';
        check(!first.value("error").toString().contains("interface",Qt::CaseInsensitive)&&(result.value("state")==QJsonValue("no_seed")||first.value("class").toString()!="sleeve"||first.value("negative").toInt()>=1),"sleeve V5 G-CC8 not existing or unstable");
    }
    // G-CC9 (FIX-461): the error falls as the mesh gets finer, with and without the gap energy. The gap energy
    // is not compared with its absence: at one mesh either error can be the smaller one. The contact line sets the
    // sleeve error, and meshes 0.2 and 0.1 sample it alike (128 edges), so a sleeve mesh counts as finer only when
    // it has more contact samples. It must then beat every coarser mesh.
    for(const auto &kind:QStringList{"plug","sleeve"})for(int gap:{1,0})if(includes("gap-"+kind)||includes(QString("gap-%1-g%2").arg(kind).arg(gap))){
        const double v=plugMinimum(30,1).volume+1;double coarser=INFINITY;int samples=0,compared=0;
        for(double h:{0.2,0.1,0.05}){
            auto d=kind=="plug"?fixture(false,30,v,h,gap):sleeveDesign(10,3,h,gap,0,0.746);if(kind=="plug"){d.study.refinements=0;d.study.iterations=1000;}
            const QString name=QString("gap-%1-h%2-g%3").arg(kind).arg(h).arg(gap);const auto r=run(name,d,true,NAN,kind=="sleeve");if(!std::isfinite(r.energy))return 1;
            double oracle=plugEnergy(v,30,1);if(kind=="sleeve")oracle=closestMeniscus(tubeSleeve(1,3,10),minimumRadius(name)).energy;
            const double error=relative(r.energy,oracle);log<<name<<" oracle "<<num(oracle)<<" relative "<<num(error)<<'\n';log.flush();
            if(gap==1)check(stability(name).negative==0,name+" G-CC9 stability counts");
            if(samples&&(kind=="plug"||r.samples>samples)){++compared;check(error<coarser,name+" G-CC9 error falls with the mesh");}
            else if(samples)log<<name<<" G-CC9 not compared: contact samples "<<r.samples<<", coarser mesh "<<samples<<'\n';
            coarser=std::isfinite(error)?std::min(coarser,error):-INFINITY;samples=std::max(samples,r.samples);
        }
        check(compared==(kind=="plug"?2:1),QString("gap-%1-g%2 G-CC9 finer meshes compared").arg(kind).arg(gap));
    }
    auto ellipseDrop=[&](double volume,const QString &anchor,double theta=30){auto d=startingFixture("drop","ellipse",volume,0.1,theta);d.features[1].dims["anchor_s"]=anchor;d.study.refinements=2;d.study.iterations=300;d.study.tolerance="1e-8";return d;};
    // R-59: CC-6 refuses cold end drops above V 0.2 (radius above the inradius), so larger drops ramp from it as in R-44.
    if(includes("split"))for(double v:{0.4,0.8}){
        const double half=v/2;const bool ramp=half>0.2;
        const auto single=run(QString("split-single-v%1").arg(half),ellipseDrop(0.2,"0"),true,NAN,true,ramp?half:NAN);if(!single.ok)return 1;
        auto d=ellipseDrop(0.2,"0");auto second=d.fluids[1];second.id=Authoring::newAuthorId();second.name="Second";d.fluids.append(second);
        auto other=d.features[1];other.id=Authoring::newAuthorId();other.name="Drop2";other.fluid=second.id;other.dims["anchor_s"]="0.5";d.features.append(other);d.angles.append({second.id,d.features[0].id,"th"});
        extraRuntime=ramp?"volume_Water_1 := "+num(half)+"\nvolume_Second_2 := "+num(half)+"\n":QString();const auto both=run(QString("split-two-v%1").arg(v),d,true,NAN,true,ramp?half:NAN);extraRuntime.clear();if(!both.ok)return 1;
        RegimePoint p;p.family="drop";p.v=half;p.energy=single.energy;const auto split=splitBranch({p},"drop","split");
        log<<"split-v"<<v<<" two_body "<<num(both.energy)<<" derived "<<num(split[0].energy)<<" relative "<<num(relative(both.energy,split[0].energy))<<'\n';check(relative(both.energy,split[0].energy)<=1e-3,QString("split-v%1 G-CC10 energy").arg(v));
    }
    if(includes("migrate")){
        const double b=M_PI/(4*std::comp_ellint_2(std::sqrt(0.75)));
        const auto s=run("migrate-side",ellipseDrop(0.3,"0.25"),true,NAN,true);if(!s.ok)return 1;
        const auto position=engineValues("CC_CENTROID","avg(vertex,x),avg(vertex,y)",2);const auto sideStability=stability("migrate-side");
        const auto e=run("migrate-end",ellipseDrop(0.2,"0"),true,NAN,true,0.3);if(!e.ok)return 1;const auto endStability=stability("migrate-end");
        log<<"migrate side energy "<<num(s.energy)<<" end energy "<<num(e.energy)<<" centroid "<<num(position.value(0,NAN))<<" "<<num(position.value(1,NAN))<<" b "<<num(b)<<'\n';
        check(std::abs(position.value(0,0))>0.5*b||sideStability.negative>=1,"migrate-side G-CC11 moves or unstable");check(endStability.negative==0,"migrate-end G-CC11 stable");check(e.energy<s.energy,"migrate G-CC11 end energy lower");
    }
    drain();log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}

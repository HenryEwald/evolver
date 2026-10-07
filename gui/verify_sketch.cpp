#include "shell.h"
#include "ribbon.h"
#include "engine.h"
#include "viewport.h"
#include "actions.h"
#include "authoring/validation.h"
#include "fluid/sketchsolver.h"
#include "fluid/oracles.h"
#include "fluid/profiles.h"
#include "fluid/vecmath.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QProcess>
#include <QRegularExpression>
#include <QTabBar>
#include <QTextStream>
#include <QToolButton>
#include <QWindow>
#include <QtTest/QTest>

int verifySketch(Shell &shell,Engine &engine,const QString &directory) {
    using namespace Fluid;QDir().mkpath(directory);QDir out(QFileInfo(directory).absoluteFilePath());QFile file(out.filePath("checks.txt"));if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&file);log.setRealNumberPrecision(17);bool passed=true;
    auto check=[&](bool ok,QString text){log<<(ok?"PASS ":"FAIL ")<<text<<'\n';log.flush();passed&=ok;};
    auto save=[&](QString name,QByteArray bytes){QFile f(out.filePath(name));return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();};
    auto wait=[&](auto predicate,int limit=30000){QElapsedTimer t;t.start();while(!predicate()&&t.elapsed()<limit)QTest::qWait(20);return predicate();};
    auto settle=[&](Engine &e,int limit=30000){return wait([&]{return e.ready&&!e.busy()&&e.inputContext().isEmpty();},limit)&&(QTest::qWait(150),e.ready&&!e.busy());};
    auto number=[](QJsonValue v){return v.isString()?v.toString().toDouble():v.toDouble(NAN);};
    auto compare=[&](double a,double b,double tolerance,QString text){double relative=std::fabs(a-b)/qMax(std::fabs(b),1e-30);log<<text<<" measured "<<a<<" expected "<<b<<" relative "<<relative<<" tolerance "<<tolerance<<'\n';check(std::isfinite(relative)&&relative<=tolerance,text);};
    check(settle(engine),"real engine ready");check(shell.isVisible()&&shell.windowHandle()->isExposed()&&shell.frameGeometry().right()<0,"real window exposed off desktop");check(shell.viewport->isValid(),"real graphics context");log<<"renderer "<<shell.viewport->renderer<<" GL "<<shell.viewport->version<<'\n';
    if(auto autosave=shell.findChild<QCheckBox *>("checkpointAutosaveEnabled"))autosave->setChecked(false);
    const auto generation=engine.stateGeneration,revision=engine.stateRevision;const auto originalCamera=engine.stateValues["view_matrix"];
    shell.design=FluidDesign::empty();shell.design.gravity.enabled=false;shell.design.mesh.targetLength="0.2";shell.design.study.iterations=50;shell.designUndo.clear();shell.findChild<QComboBox *>("workspaceMode")->setCurrentIndex(2);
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
    auto button=[&](QString name){auto b=shell.findChild<QPushButton *>(name);check(b!=nullptr,"control "+name);if(b)QTest::mouseClick(b,Qt::LeftButton);QTest::qWait(70);return b!=nullptr;};
    auto tool=[&](QString name){auto b=shell.findChild<QToolButton *>("sketchTool_"+name+"Button");check(b!=nullptr,"draw tool "+name);if(b)QTest::mouseClick(b,Qt::LeftButton);QTest::qWait(50);};
    auto create = [&](int kind) {
        tab("Create");
        const QString id = "design.create_" + QString::number(kind);
        if (kind == 3 || kind == 5 || kind == 6 || kind == 8) {
            check(shell.runDesignAction(id), "Create kind " + QString::number(kind));
        } else {
            auto b = shell.ribbon->button(id);
            check(b != nullptr, "Create kind " + QString::number(kind));
            if (b)
                QTest::mouseClick(b, Qt::LeftButton);
        }
        QTest::qWait(80);
    };
    check(tab("Sketch"),"Sketch tab");if(!button("sketchNew"))return 1;check(shell.design.sketches.size()==1,"new typed sketch created");if(shell.design.sketches.isEmpty())return 1;
    check(shell.viewport->cameraMode==CameraMode::Local,"sketch camera local");QTest::qWait(400);
    auto click=[&](QPointF point){auto pixel=shell.viewport->sketchPixel(point).toPoint();check(shell.viewport->rect().contains(pixel),"sketch click inside viewport");QTest::mouseClick(shell.viewport,Qt::LeftButton,Qt::NoModifier,pixel);QTest::qWait(70);};
    tool("Rectangle");click({-0.5,-0.5});click({0.5,0.5});
    check(shell.design.sketches[0].entities.size()==4&&shell.design.sketches[0].constraints.size()==4,"synthetic rectangle has four lines and H/V constraints");
    auto constraint=[&](ConstraintKind kind,QString refs,QString expression){auto combo=shell.findChild<QComboBox *>("sketchConstraintKind");combo->setCurrentIndex(int(kind));QMetaObject::invokeMethod(combo,"activated",Qt::DirectConnection,Q_ARG(int,int(kind)));QTest::qWait(30);shell.findChild<QLineEdit *>("sketchRefs")->setText(refs);shell.findChild<QLineEdit *>("sketchDimension")->setText(expression);button("sketchAddConstraint");};
    constraint(ConstraintKind::Fixed,"0","-0.5,-0.5");constraint(ConstraintKind::Distance,"0,1","1");constraint(ConstraintKind::Distance,"1,2","1");
    auto solved=[&](){auto s=shell.design.sketches[0];return solve(s,Evaluator(shell.design));};auto result=solved();
    check(result.status==SketchStatus::FullyConstrained&&result.freedoms==0,"rectangle fully constrained");shell.viewport->grabFramebuffer().save(out.filePath("fully-constrained.png"));check(shell.viewport->property("sketchColour").value<QColor>()==QColor(Qt::white),"fully constrained entities white");
    auto remove=[&](int id){auto list=shell.findChild<QListWidget *>("sketchConstraints");for(int i=0;i<list->count();++i)if(list->item(i)->data(Qt::UserRole).toInt()==id)list->setCurrentRow(i);button("sketchDeleteConstraint");};
    remove(6);result=solved();check(result.status==SketchStatus::UnderConstrained&&result.freedoms==1&&!result.freePoints.isEmpty(),"deleted height: one freedom and free points");shell.viewport->grabFramebuffer().save(out.filePath("under-constrained.png"));check(shell.viewport->property("sketchColour").value<QColor>()==QColor("#438dff"),"under constrained entities blue");
    constraint(ConstraintKind::Distance,"3,2","1.2");result=solved();check(result.status==SketchStatus::Conflicting&&result.conflicting.contains(6),"conflicting dimension named");shell.viewport->grabFramebuffer().save(out.filePath("conflicting.png"));check(shell.viewport->property("sketchColour").value<QColor>()==QColor("#ff4545"),"conflicting entities red");
    auto properties=shell.findChild<QLabel *>("sketchPropertyStatus");check(properties&&properties->text().contains("6"),"conflict listed in Properties");remove(6);constraint(ConstraintKind::Distance,"1,2","1");check(solved().status==SketchStatus::FullyConstrained,"conflict recovered through production controls");
    check(shell.designUndo.canUndo(),"sketch edits have Design Undo");auto before=shell.design.serialize();shell.designUndo.undo();shell.designUndo.redo();check(shell.design.serialize()==before,"sketch Undo/Redo exact");
    check(engine.stateGeneration==generation&&engine.stateRevision==revision&&engine.stateValues["view_matrix"]==originalCamera,"sketch editing and camera leave runtime unchanged");
    button("sketchFinish");
    check(!shell.viewport->sketchController,"Finish exits sketch overlay");
    create(9);
    check(!shell.design.features.isEmpty()&&shell.design.features.last().kind==FeatureKind::Extrude,"Extrude takes selected sketch profile");if(shell.design.features.isEmpty())return 1;
    const auto dropId=shell.design.features.last().id;
    auto after=shell.design;for(auto &f:after.features)if(f.id==dropId){f.name="Extruded drop";f.distance="1";f.origin.z="2";}
    Feature plate;plate.id=Authoring::newAuthorId();plate.name="Plate";plate.kind=FeatureKind::Plate;plate.role=Role::Wall;plate.dims={{"width","6"},{"depth","6"},{"thickness","0.2"}};after.features.append(plate);after.angles={{after.fluids[1].id,plate.id,"90"}};shell.applyDesignEdit(after,"Set drop placement fixture");shell.designSelection=dropId;shell.renderDesign();
    check(shell.runDesignAction("design.place"),"production Place on face starts");DesignPick moving;moving.hit=true;moving.feature=dropId;moving.face=0;DesignPick target;target.hit=true;target.feature=plate.id;target.face=1;shell.pickDesignFace(moving);shell.pickDesignFace(target);
    QStringList errors;auto solids=evaluate(shell.design,&errors);double volume=0,bottom=NAN;for(auto s:solids)if(s.feature==dropId){volume=s.volume;bottom=s.faces[0].surface.point.z;}
    check(errors.isEmpty()&&std::fabs(bottom)<1e-12,"extruded liquid placed onto plate");
    QString why;check(shell.saveDesign(out.filePath("drop.evfd"),&why),"drop .evfd saved: "+why);tab("Study");button("designStudy_generate");check(shell.generatedStudy&&shell.generatedStudy->errors.isEmpty(),"extruded drop production Generate: "+shell.studyStatus);if(!shell.generatedStudy||!shell.generatedStudy->errors.isEmpty())return 1;auto study=*shell.generatedStudy;save("drop.fe",emitDatafile(study));
    button("designStudy_apply");check(wait([&]{return !shell.studyValidation;})&&settle(engine)&&shell.loadedDesignHash==shell.design.sha256Hex(),"production Apply validates and reloads");
    auto command=[&](QString text,int limit=30000){return shell.dispatch(text,"Sketch verification")&&settle(engine,limit);};check(command("conj_grad on"),"CG through shared dispatcher");button("designStudy_solve");check(settle(engine,600000),"production Solve completes");
    const double targetVolume=volume/std::pow(study.scales.L0,3),energy=number(engine.stateValues["total_energy"]);compare(energy+study.energyConstant,sphericalCap(targetVolume,90).energy,0.005,"extruded drop relaxes to spherical cap energy within 0.5 percent");save("drop-state.json",QJsonDocument(engine.stateValues).toJson());shell.viewport->grabFramebuffer().save(out.filePath("relaxed-drop.png"));
    Engine probe(nullptr);probe.options={"-p1","-x"};probe.launch(engine.executablePath(),out.filePath("drop.fe"),engine.workingDirectory());check(settle(probe),"independent engine loads extruded source");check(probe.submit("conj_grad on; fluid_solve")&&settle(probe,600000),"independent extruded drop solve");compare(number(probe.stateValues["total_energy"]),energy,1e-12,"independent engine agrees with production solve");save("independent-stdout.txt",probe.stdoutBytes);save("independent-stderr.txt",probe.stderrBytes);probe.stop();wait([&]{return probe.finished;});
    save("drop.cmd","conj_grad on\nfluid_solve\nprintf \"FM5_ENERGY %.17g\\n\",total_energy\nq\nq\n");QProcess cli;cli.setWorkingDirectory(engine.workingDirectory());cli.start(QFileInfo(engine.executablePath()).dir().filePath("evolver.exe"),{"-p1","-x","-f",out.filePath("drop.cmd"),out.filePath("drop.fe")});check(wait([&]{return cli.state()==QProcess::NotRunning;},600000)&&cli.exitCode()==0,"fresh CLI replay completes");auto stdoutBytes=cli.readAllStandardOutput();save("cli-stdout.txt",stdoutBytes);save("cli-stderr.txt",cli.readAllStandardError());auto match=QRegularExpression("FM5_ENERGY ([-+0-9.eE]+)").match(QString::fromUtf8(stdoutBytes));compare(match.hasMatch()?match.captured(1).toDouble():NAN,energy,1e-12,"CLI energy equals GUI engine");
    // A second profile is drawn in XZ, so its in-plane y axis is global Z.
    shell.design=FluidDesign::empty();shell.design.gravity.enabled=false;shell.design.mesh.targetLength="0.2";shell.designUndo.clear();shell.designSelection.clear();shell.renderDesign();tab("Sketch");shell.findChild<QComboBox *>("sketchPlane")->setCurrentIndex(1);button("sketchNew");shell.viewport->zoomBy(0.5);QTest::qWait(400);tool("Rectangle");click({1,0});click({2,1});shell.findChild<QCheckBox *>("sketchConstruction")->setChecked(true);tool("Line");click({0,0});click({0,1});check(shell.design.sketches[0].entities.size()==5,"ring profile and construction axis drawn");button("sketchFinish");create(10);
    check(!shell.design.features.isEmpty()&&shell.design.features.last().kind==FeatureKind::Revolve,"Revolve takes selected profile");if(shell.design.features.isEmpty())return 1;
    after=shell.design;auto &ring=after.features.last();ring.name="Ring liquid";ring.axisEntity=4;Feature tank; tank.id=Authoring::newAuthorId();tank.name="Tank";tank.kind=FeatureKind::CylinderTank;tank.role=Role::Wall;tank.dims={{"radius","2"},{"height","3"},{"wall","0.2"}};after.features.append(tank);after.angles={{after.fluids[1].id,tank.id,"60"}};shell.applyDesignEdit(after,"Set ring tank fixture");tab("Study");button("designStudy_generate");check(shell.generatedStudy&&shell.generatedStudy->errors.isEmpty(),"revolved ring in cylindrical tank generates without errors: "+shell.studyStatus);
    if(shell.generatedStudy){save("ring.fe",emitDatafile(*shell.generatedStudy));save("ring.evfd",shell.design.serialize());if(shell.generatedStudy->errors.isEmpty()){Engine ringEngine(nullptr);ringEngine.options={"-p1","-x"};ringEngine.launch(engine.executablePath(),out.filePath("ring.fe"),engine.workingDirectory());check(settle(ringEngine),"real engine accepts generated ring");save("ring-state.json",QJsonDocument(ringEngine.stateValues).toJson());save("ring-stderr.txt",ringEngine.stderrBytes);ringEngine.stop();wait([&]{return ringEngine.finished;});}}
    shell.design=FluidDesign::empty();shell.design.gravity.enabled=false;shell.designUndo.clear();shell.designSelection.clear();shell.renderDesign();tab("Sketch");button("sketchNew");QTest::qWait(400);
    check(shell.findChild<QComboBox *>("sketchConstraintKind")->count()==16,"all constraint and dimension kinds available");
    tool("Circle");click({0,0});click({0.5,0});tool("Arc");click({1,0});click({1.5,0});click({1,0.5});
    tool("Polyline");click({-1,-1});click({-0.5,-1});click({-0.5,-0.5});click({-1,-1});
    int circles=0,arcs=0,lines=0;for(auto en:shell.design.sketches[0].entities){circles+=en.kind==EntityKind::Circle;arcs+=en.kind==EntityKind::Arc;lines+=en.kind==EntityKind::Line;}
    check(circles==1&&arcs==1&&lines==3,"Circle Arc and closed Polyline use production clicks");
    save("drawing-tools.evfd",shell.design.serialize());shell.viewport->grabFramebuffer().save(out.filePath("drawing-tools.png"));
    save("engine-stdout.txt",engine.stdoutBytes);save("engine-stderr.txt",engine.stderrBytes);return passed?0:1;
}

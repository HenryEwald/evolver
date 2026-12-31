#include "shell.h"
#include "engine.h"
#include "actions.h"
#include "authoring/validation.h"
#include "fluid/accelerationpanel.h"
#include "fluid/datafiledoc.h"
#include "tests/tankphysicscli.h"
#include "fluid/geometry.h"
#include "fluid/orbit.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QFile>
#include <QDir>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QToolBar>
#include <QToolButton>
#include <QJsonArray>
#include <QTextStream>
#include <QtTest/QTest>
#include <cmath>
int verifyAccelerationUi(Shell &shell,Engine &engine,const QString &directory)
{
    using namespace Fluid; QDir().mkpath(directory);QFile file(directory+"/checks.txt");if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&file);bool passed=true;
    auto check=[&](bool ok,const QString &name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    // These are private disposable fixtures. Reapplying after the step
    // replaces the previous live surface without saving a snapshot.
    shell.confirmDiscard=[](const QString &){return true;};
    auto wait=[&](auto p){QElapsedTimer t;t.start();while(!p()&&t.elapsed()<30000)QTest::qWait(20);return p();};
    check(QGuiApplication::platformName()=="windows"&&shell.viewport->isValid()&&!shell.viewport->renderer.toLower().contains("software")&&!shell.viewport->renderer.toLower().contains("llvmpipe"),"native hardware OpenGL window");log<<"renderer "<<shell.viewport->renderer<<" DPR "<<shell.devicePixelRatioF()<<'\n';
    auto d=FluidDesign::empty();d.units.system="dimensionless";d.gravity.bond="0.1";d.fluids[0].density="0";d.fluids[1].density="1";d.fluids[1].tension="1";d.mesh.targetLength="0.5";
    Feature tank;tank.id=Authoring::newAuthorId();tank.kind=FeatureKind::CylinderTank;tank.role=Role::Wall;tank.name="Tank";tank.dims={{"radius","1"},{"width","2"},{"depth","2"},{"height","2"},{"wall","0.1"}};d.features={tank};
    QString why;const auto liquid=tankFill(d,tank.id,d.fluids[1].id,"0.5",true,&why);if(!liquid){check(false,"tank fixture: "+why);return 1;}d.features.append(*liquid);d.angles={{d.fluids[1].id,tank.id,"90"}};
    d.acceleration.axis={"1","0","0"};d.acceleration.normal={"0","0","1"};d.acceleration.tidal="full";
    shell.applyDesignEdit(d,"Acceleration UI fixture");shell.designUndo.clear();check(shell.saveDesign(directory+"/model.fe",&why),"save named design before production Apply: "+why);shell.runDesignAction("design.gravity");QTest::qWait(50);
    auto edit=[&](const QString &name,const QString &value){auto input=shell.findChild<QLineEdit *>(name);const int before=shell.designUndo.index();if(input){input->setText(value);QMetaObject::invokeMethod(input,"editingFinished",Qt::DirectConnection);}QTest::qWait(30);check(input&&shell.designUndo.index()==before+1,name+" is one Undo entry");};
    const auto untouched=shell.design.serialize();const int untouchedUndo=shell.designUndo.index();
    for(const auto &name:{"accelerationMu","accelerationBodyRadius"}) if(auto input=shell.findChild<QLineEdit *>(name))QMetaObject::invokeMethod(input,"editingFinished",Qt::DirectConnection);
    check(shell.design.serialize()==untouched&&shell.designUndo.index()==untouchedUndo,"unchanged preset readouts do not materialize overrides on blur");
    edit("accelerationOmega","0.01");edit("accelerationCmZ","1");
    for(const auto &model:QStringList{"off","uniform","gradient","both"}) {
        shell.runDesignAction("design.gravity");auto button=shell.findChild<QRadioButton *>("accelerationModel_"+model);const int before=shell.designUndo.index();if(button)button->click();QTest::qWait(30);
        check(button&&shell.design.acceleration.model==model&&shell.designUndo.index()==before+1,model+" production model selection is one Undo entry");
        shell.runDesignAction("design.show_study");auto apply=shell.findChild<QPushButton *>("designStudy_apply");if(apply)apply->click();
        const bool applied=apply&&wait([&]{if(shell.studyValidation)return false;if(shell.loadedDesignHash==shell.design.sha256Hex())return engine.ready&&!engine.busy();return !shell.studyStatus.startsWith("Validating");});
        check(applied&&shell.loadedDesignHash==shell.design.sha256Hex()&&engine.ready&&!engine.busy(),model+" production Apply completes with real engine");log<<"Apply status: "<<shell.studyStatus<<'\n';
        QFile generated(shell.loadedDesignPath);const auto bytes=generated.open(QIODevice::ReadOnly)?generated.readAll():QByteArray();
        check(!bytes.isEmpty()&&bytes.contains("ggrad_")==(model=="gradient"||model=="both"),model+" applied datafile gradient energy presence");
    }
    shell.runDesignAction("design.gravity");
    auto reference=accelerationReference(shell.design);auto readout=shell.findChild<QLabel *>("accelerationReadouts");
    check(reference.error.isEmpty()&&readout&&std::abs(readout->property("omega").toDouble()-.01)<1e-14&&std::abs(readout->property("acceleration").toDouble()-gradientAcceleration(.01,reference.extremity))<1e-14,"advisory readouts agree with shared orbit helpers at fixed1e-14");
    check(readout&&std::abs(readout->property("bond").toDouble()-gradientBond(1,reference.extremity,1,.01))<1e-14,"Bond readout agrees with shared helper at fixed1e-14");
    auto coefficient=shell.findChild<QComboBox *>("accelerationCoefficient");const int undo=shell.designUndo.index();if(coefficient){coefficient->setCurrentText("published");QMetaObject::invokeMethod(coefficient,"activated",Qt::DirectConnection,Q_ARG(int,coefficient->currentIndex()));}
    QTest::qWait(30);check(shell.design.acceleration.coefficient=="published"&&shell.designUndo.index()==undo+1,"published coefficient is one Undo entry");shell.designUndo.undo();QTest::qWait(30);
    auto arrows=shell.findChild<QCheckBox *>("accelerationArrows");const auto before=shell.design.serialize();const int arrowUndo=shell.designUndo.index();if(arrows)arrows->click();QTest::qWait(50);
    auto overlay=shell.findChild<QWidget *>("accelerationFieldOverlay");check(overlay&&overlay->isVisible()&&shell.design.serialize()==before&&shell.designUndo.index()==arrowUndo,"field arrows are a display-only overlay with no document change");
    log<<"before capture window "<<shell.width()<<'x'<<shell.height()<<" minimum "<<shell.minimumSizeHint().width()<<'x'<<shell.minimumSizeHint().height()<<'\n';
    shell.resize(1200,720);shell.viewport->fit();shell.runDesignAction("design.gravity");QTest::qWait(200);
    check(shell.width()<=1200&&shell.height()<=720,"window remains resizable to1200x720 logical pixels");
    auto panel=shell.findChild<QWidget *>("accelerationPanel");
    auto scroll=qobject_cast<QScrollArea *>(shell.designFluidDock->widget());
    check(panel&&scroll&&std::abs(panel->mapTo(scroll->viewport(),QPoint()).y())<80,"Acceleration action reveals its section in the long Fluid form");
    if(panel){panel->grab().save(directory+"/acceleration-panel.png");check(true,"full panel captured at current scale");}
    shell.grab().save(directory+"/window.png");
    auto inspector=shell.findChild<QWidget *>("fieldInspector");
    auto components=shell.findChild<QLabel *>("fieldComponents");
    auto click=[&](QString name){
        auto b=shell.findChild<QPushButton *>(name);
        if(b)b->click();
        QTest::qWait(50);return b&&b->isChecked();
    };
    auto magnitude=[&]{return components?components->property("magnitude").toDouble():-1.;};
    check(inspector&&inspector->isVisible()&&click("fieldUniform")&&std::abs(magnitude()-.1)<1e-12,"uniform design probe matches direct Bond reference");
    check(click("fieldGradient")&&magnitude()>0&&magnitude()<.001,"gradient probe isolates orbital field");
    auto capture=[&](QString name){
        if(auto face=shell.findChild<QPushButton *>("fieldFace"))face->click();
        QTest::qWait(650);
        if(inspector)inspector->setProperty("arrowsPainted",0);
        auto image=shell.viewport->grabFramebuffer();image.save(directory+"/"+name+".png");
        const int count=inspector?inspector->property("arrowsPainted").toInt():0;
        log<<name<<" glyphs "<<count<<"\n";
        check(count>10,name+" renders projected field arrows");
    };
    capture("design-viewport");
    if(inspector)inspector->grab().save(directory+"/design.png");
    auto unit=shell.findChild<QCheckBox *>("fieldUnit");
    auto density=shell.findChild<QSlider *>("fieldSamples");
    const double initial=magnitude();
    if(unit&&density){unit->click();density->setValue(4);}
    check(unit&&density&&initial==magnitude()&&shell.design.serialize()==before&&shell.designUndo.index()==arrowUndo,
        "display controls preserve probe and document");
    auto map=shell.findChild<QWidget *>("fieldMap");
    if(map&&click("fieldB"))QTest::mouseClick(map,Qt::LeftButton,Qt::NoModifier,map->rect().center());
    check(map&&magnitude()<initial*.1,"probe B moves to the near-zero region");
    click("fieldA");
    auto plane=shell.findChild<QComboBox *>("fieldPlane");
    auto offset=shell.findChild<QSlider *>("fieldOffset");
    if(plane&&offset){plane->setCurrentIndex(1);offset->setValue(75);}
    check(plane&&offset&&magnitude()!=initial,"moving the section resamples probe A");
    if(plane&&offset){plane->setCurrentIndex(0);offset->setValue(0);}
    if(unit&&density){unit->click();density->setValue(6);}
    check(click("fieldCombined")&&magnitude()>.09,"combined field includes the uniform contribution");
    shell.setDesignMode(false);check(overlay&&!overlay->isVisible(),"field overlay hidden in Explore");
    QTest::qWait(400);
    check(inspector&&inspector->isVisible()&&click("fieldUniform")&&std::abs(magnitude()-.1)<1e-12,
        "Evolve reads the applied signed load");
    const auto revision=engine.stateRevision;
    check(shell.dispatch("gz := -0.5; showq","verify")&&wait([&]{
        return engine.stateRevision>revision&&!engine.busy()&&std::abs(magnitude()-.0125)<1e-12;
    }),"published change updates the uniform potential derivative without reopening");
    click("fieldGradient");
    capture("evolve-viewport");
    if(inspector)inspector->grab().save(directory+"/evolve.png");
    shell.grab().save(directory+"/evolve-window.png");
    const double prior=magnitude();
    check(shell.dispatch("gg_k := 1; showq","verify")&&wait([&]{
        return !engine.busy()&&magnitude()>prior*1.8;
    }),"runtime radial coefficient changes projected field");
    const auto step=engine.stateRevision,geometry=engine.geometrySnapshot;
    check(shell.dispatch("go 1; showq","verify")&&wait([&]{
        return !engine.busy()&&engine.stateRevision>step&&engine.geometrySnapshot>geometry;
    }),"evolution step publishes new state and geometry");
    log<<"step state "<<step<<" -> "<<engine.stateRevision<<" geometry "<<geometry<<" -> "<<engine.geometrySnapshot<<"\n";
    if(inspector)inspector->close();
    auto action=shell.findChild<QAction *>("actionAccelerationField");
    auto bar=shell.findChild<QToolBar *>("workflow");
    auto tool=bar&&action?qobject_cast<QToolButton *>(bar->widgetForAction(action)):nullptr;
    if(tool)tool->click();
    check(tool&&tool->isVisible()&&!tool->icon().isNull()&&inspector&&inspector->isVisible(),
          "Evolve toolbar icon opens the shared inspector");
    shell.grab().save(directory+"/toolbar.png");
    if(inspector)inspector->close();
    shell.setDesignMode(true);shell.runDesignAction("design.gravity");QTest::qWait(250);
    auto applyOpen=shell.findChild<QToolButton *>("ribbonApplyOpenEvolve");
    auto draft=shell.findChild<QLineEdit *>("designBondNumber");
    if(draft&&applyOpen){
        shell.activateWindow();QTest::qWait(100);
        draft->setFocus();draft->selectAll();QTest::keyClicks(draft,"0.35");
        log<<"before click focus "<<draft->hasFocus()<<" text "<<draft->text()<<" design "<<shell.design.gravity.bond<<"\n";
        QTest::mouseClick(applyOpen,Qt::LeftButton);
        log<<"after click design "<<shell.design.gravity.bond<<"\n";
    }
    check(draft&&applyOpen&&wait([&]{return !shell.handoff.pending()&&!engine.busy()&&!shell.designMode;}),
        "direct ribbon Apply opens Evolve after typing without Enter");
    double actual=-1;
    for(auto item:engine.stateValues["parameters"].toArray()){
        auto obj=item.toObject();
        if(obj["name"].toString().toLower()=="bond_water")actual=obj["value"].toString().toDouble();
    }
    log<<"published Bond "<<actual<<" design "<<shell.design.gravity.bond<<" status "<<shell.studyStatus<<"\n";
    check(std::abs(actual-.35)<1e-12,"ribbon Apply publishes the last typed Bond number");
    if(action)action->trigger();
    check(inspector&&inspector->isVisible(),"View menu reopens field in Evolve");
    if(inspector)inspector->close();
    const QString vane=directory+"/vane-test.fe";
    QFile originalFile("fe/vanetank-zero-thickness.fe");
    originalFile.open(QIODevice::ReadOnly);
    const auto originalSource=originalFile.readAll();
    const auto priorGeneration=engine.stateGeneration;
    const bool opened=QFile::copy(originalFile.fileName(),vane)&&shell.openSharedDatafile(vane,"Open")&&wait([&]{
        return engine.stateGeneration>priorGeneration&&!engine.busy()&&engine.ready&&!shell.treeNamePending;
    });
    shell.setDesignMode(true);QTest::qWait(250);
    check(opened&&shell.design.userText==originalSource&&shell.design.gravity.direction.y=="-1",
        "Evolve Open imports hand tank AX/AY/AZ as opposite settling direction");
    if(opened&&shell.design.userText==originalSource){
        shell.runDesignAction("design.gravity");QTest::qWait(100);
        auto choose=[&](QString name,int index){
            auto box=shell.findChild<QComboBox *>(name);
            if(box){box->setCurrentIndex(index);QMetaObject::invokeMethod(box,"activated",Qt::DirectConnection,Q_ARG(int,index));}
            QTest::qWait(80);
        };
        choose("designUnitSystem",0);
        choose("designGravityPreset",1);
        if(auto both=shell.findChild<QRadioButton *>("accelerationModel_both"))both->click();
        QTest::qWait(100);
        edit("accelerationOmega","0.4");
        auto strength=shell.findChild<QLineEdit *>("design_gravityMagnitude");
        if(strength&&applyOpen){
            strength->setFocus();strength->selectAll();QTest::keyClicks(strength,"2.5");
            QTest::mouseClick(applyOpen,Qt::LeftButton);
        }
        const bool done=wait([&]{return !shell.handoff.pending()&&!shell.studyValidation&&!engine.busy();});
        log<<"hand Apply "<<shell.studyStatus<<"\n";
        check(done&&!shell.designMode,"hand Apply and open Evolve loads both fields");
        QMap<QString,double> fields;
        for(auto item:engine.stateValues["parameters"].toArray()){
            const auto obj=item.toObject();fields[obj["name"].toString().toLower()]=obj["value"].toString().toDouble();
        }
        const double scale=(998.21-1.204)*1e-6/.07275;
        log<<"hand BO "<<fields.value("bo")<<" AZ "<<fields.value("az")<<" ggbond "<<fields.value("ggbond_gas")<<"\n";
        check(std::abs(fields.value("bo")-2.5*scale)<1e-12&&fields.value("az")==-1&&
              std::abs(fields.value("ggbond_gas")+scale*.001*.16)<1e-14,"SI uniform and orbital load parameters match independent conversion");
        QFile saved(vane);saved.open(QIODevice::ReadOnly);const auto bytes=saved.readAll();
        const auto reloaded=readDesignFile(bytes);
        check(reloaded.design&&reloaded.design->units.system=="si"&&reloaded.design->gravity.magnitude=="2.5"&&
              reloaded.userText==originalSource&&bytes.count("quantity ggrad_gas")==1,"hand source survives save and reload with one gradient");
        if(!shell.designMode&&reloaded.design){
            const double energy=engine.stateValues["total_energy"].toString().toDouble();
            const auto cli=TankPhysicsCli::fresh(QFileInfo(engine.executablePath()).dir().filePath("evolver.exe"),
                QDir::currentPath(),directory,"vane-replay",
                {bytes,"printf \"VANE_CHECK %.17g %.17g\\n\",total_energy,ggrad_gas.value\n"});
            const auto result=QRegularExpression("VANE_CHECK ([-+.0-9eE]+) ([-+.0-9eE]+)").match(QString::fromUtf8(cli.log));
            const double replay=result.captured(1).toDouble();
            log<<"Vane CLI "<<QString::number(replay,'g',17)<<" engine "<<QString::number(energy,'g',17)
               <<" orbital energy "<<result.captured(2)<<"\n";
            check(cli.valid&&cli.normalExit&&cli.exitCode==0&&result.hasMatch()&&std::abs(energy-replay)<=1e-12*std::abs(energy)
                &&result.captured(2).toDouble()>0,"fresh CLI agrees to 1e-12 relative with nonzero orbital energy");
            // The seed is a diamond annulus extruded from -SH to SH.
            // Integral z^2 dV = V*SH^2/3. The radial potential is 3/2 times that moment.
            const double volume=.2*(2*M_PI*.6+4*M_PI*.5/3),sh=volume/(4*(.9*.9-.3*.3));
            const double expected=.5*scale*.001*.16*volume*sh*sh;
            check(std::abs(result.captured(2).toDouble()-expected)<1e-12*expected,
                "orbital energy matches analytic ring second moment to 1e-12 relative");
        }
        if(tool)tool->click();
        click("fieldUniform");
        check(!shell.designMode&&components&&components->property("units").toString()=="m/s²"&&std::abs(magnitude()-2.5)<1e-12,"live hand SI gravity matches Design");
        check(!shell.designMode&&click("fieldGradient")&&magnitude()>0,"hand orbital gradient is visible in Evolve");
        if(inspector)inspector->grab().save(directory+"/vane-live.png");
    }
    // Approved proposal: 1 m sphere, omega .001 rad/s and -1.5 micrometers/s^2.
    shell.setDesignMode(true);
    auto sphere=FluidDesign::empty();sphere.units.system="si";sphere.units.length="m";
    sphere.gravity.bond.clear();
    tank.kind=FeatureKind::DomedTank;
    tank.dims={{"radius","1"},{"length","0"},{"low_aspect","1"},{"high_aspect","1"},{"wall","0"}};
    sphere.features={tank};sphere.gravity.enabled=true;sphere.gravity.magnitude="0.0000015";
    sphere.acceleration=d.acceleration;sphere.acceleration.model="both";sphere.acceleration.omega="0.001";
    shell.applyDesignEdit(sphere,"Reference sphere");QTest::qWait(300);
    if(auto reset=shell.findChild<QPushButton *>("fieldReset"))reset->click();
    click("fieldGradient");
    log<<"reference magnitude "<<magnitude()<<" difference "<<(components?components->property("difference").toDouble():-1.)<<"\n";
    check(components&&std::abs(1e6*magnitude()-std::hypot(1.95,.35))<.005&&
        std::abs(1e6*components->property("difference").toDouble()-std::hypot(4.05,.60))<.005,
        "mockup sphere gradient magnitude and A-B difference within 0.005 um/s^2");
    if(inspector)inspector->grab().save(directory+"/sphere.png");
    auto mirror=shell.findChild<QCheckBox *>("fieldMirror");
    const double original=magnitude();
    if(mirror)mirror->click();
    check(mirror&&magnitude()==original,"mirroring preserves the sampled world point");
    if(mirror)mirror->click();
    for(auto name:{"fieldHeat","fieldContours","fieldWire","fieldAxes","fieldOverlay"}){
        auto toggle=shell.findChild<QCheckBox *>(name);
        if(toggle)toggle->click();
        check(toggle&&!toggle->isChecked()&&magnitude()==original,QString(name)+" changes presentation only");
        if(toggle)toggle->click();
    }
    check(click("fieldCombined")&&std::abs(1e6*magnitude()-std::hypot(1.95,1.85))<.005,
        "mockup sphere combined magnitude within 0.005 um/s^2");
    if(inspector)inspector->grab().save(directory+"/combined.png");
    if(inspector)inspector->close();
    check(Actions::find("design.gravity")&&Actions::find("design.gravity")->title=="Acceleration","unchanged action id relabelled Acceleration");
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}

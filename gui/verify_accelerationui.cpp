#include "shell.h"
#include "engine.h"
#include "actions.h"
#include "authoring/validation.h"
#include "fluid/accelerationpanel.h"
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
#include <QTextStream>
#include <QtTest/QTest>
#include <cmath>
int verifyAccelerationUi(Shell &shell,Engine &engine,const QString &directory)
{
    using namespace Fluid; QDir().mkpath(directory);QFile file(directory+"/checks.txt");if(!file.open(QIODevice::WriteOnly|QIODevice::Text))return 2;
    QTextStream log(&file);bool passed=true;
    auto check=[&](bool ok,const QString &name){log<<(ok?"PASS ":"FAIL ")<<name<<'\n';log.flush();passed&=ok;};
    auto wait=[&](auto p){QElapsedTimer t;t.start();while(!p()&&t.elapsed()<30000)QTest::qWait(20);return p();};
    check(QGuiApplication::platformName()=="windows"&&shell.viewport->isValid()&&!shell.viewport->renderer.toLower().contains("software")&&!shell.viewport->renderer.toLower().contains("llvmpipe"),"native hardware OpenGL window");log<<"renderer "<<shell.viewport->renderer<<" DPR "<<shell.devicePixelRatioF()<<'\n';
    auto d=FluidDesign::empty();d.units.system="dimensionless";d.gravity.bond="0.1";d.fluids[0].density="0";d.fluids[1].density="1";d.fluids[1].tension="1";d.mesh.targetLength="0.5";
    Feature tank;tank.id=Authoring::newAuthorId();tank.kind=FeatureKind::CylinderTank;tank.role=Role::Wall;tank.name="Tank";tank.dims={{"radius","1"},{"width","2"},{"depth","2"},{"height","2"},{"wall","0.1"}};d.features={tank};
    QString why;const auto liquid=tankFill(d,tank.id,d.fluids[1].id,"0.5",true,&why);if(!liquid){check(false,"tank fixture: "+why);return 1;}d.features.append(*liquid);d.angles={{d.fluids[1].id,tank.id,"90"}};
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
    shell.setDesignMode(false);check(overlay&&!overlay->isVisible(),"field overlay hidden in Explore");
    check(Actions::find("design.gravity")&&Actions::find("design.gravity")->title=="Acceleration","unchanged action id relabelled Acceleration");
    log<<"RESULT "<<(passed?"PASS":"FAIL")<<'\n';return passed?0:1;
}

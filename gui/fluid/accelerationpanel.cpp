#include "accelerationpanel.h"
#include "vanefield.h"
#include "../shell.h"
#include "../theme.h"
#include "orbit.h"
#include "fieldlabels.h"
#include "spinpanel.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QRadioButton>
#include <QTimer>
#include <QVBoxLayout>
namespace Fluid {
namespace {
OrbitBody presetBody(const QString &name)
{
    for(const auto &body:orbitBodies())if(body.name==name)return body;
    return {};
}
// A custom body starts from the preset it replaces.
void materializeBody(FluidDesign &d)
{
    auto &a=d.acceleration;const auto preset=presetBody(a.body);
    if(!(preset.mu>0))return;
    if(a.mu.isEmpty())a.mu=QString::number(preset.mu,'g',17);
    if(a.bodyRadius.isEmpty())a.bodyRadius=QString::number(preset.radius,'g',17);
}
}
QString accelerationModel(const FluidDesign &d)
{
    return d.acceleration.model.isEmpty()?(d.gravity.enabled?QString("uniform"):QString("off")):d.acceleration.model;
}
void setAccelerationModel(FluidDesign &d,const QString &key)
{
    d.acceleration.model=key;d.gravity.enabled=key=="uniform"||key=="both";
}
void setOrbitBody(FluidDesign &d,const QString &body)
{
    if(body=="custom")materializeBody(d);
    else {d.acceleration.mu.clear();d.acceleration.bodyRadius.clear();}
    d.acceleration.body=body;
}
void setOrbitMu(FluidDesign &d,const QString &value)
{
    materializeBody(d);d.acceleration.mu=value;d.acceleration.body="custom";
}
void setOrbitRadius(FluidDesign &d,const QString &value)
{
    materializeBody(d);d.acceleration.bodyRadius=value;d.acceleration.body="custom";
}
void buildAccelerationPanel(Shell &shell,QFormLayout *outer)
{
    auto panel=new QWidget;panel->setObjectName("accelerationPanel");auto form=new QFormLayout(panel);outer->addRow(panel);
    const auto &d=shell.design; const auto &a=d.acceleration;
    auto title=[&](const QString &s) { auto label=new QLabel(s); auto f=label->font(); f.setBold(true); label->setFont(f); form->addRow(label); };
    auto text=[&](const QString &label,const QString &name,const QString &value,std::function<void(FluidDesign &,QString)> set) {
        auto input=new QLineEdit(value); input->setObjectName(name); form->addRow(label,input);
        QObject::connect(input,&QLineEdit::editingFinished,&shell,[&shell,input,set,label,value] { if(input->text()==value)return;auto after=shell.design; set(after,input->text()); shell.applyDesignEdit(after,"Set "+label); }); return input;
    };
    auto choice=[&](const QString &label,const QString &name,const QStringList &items,const QString &current,std::function<void(FluidDesign &,QString)> set) {
        auto input=new QComboBox; input->setObjectName(name); input->addItems(items); input->setCurrentText(current); form->addRow(label,input);
        QObject::connect(input,&QComboBox::activated,&shell,[&shell,input,set,label] { auto after=shell.design; set(after,input->currentText()); shell.applyDesignEdit(after,"Set "+label); }); return input;
    };
    title("Acceleration field");
    if(!d.hasGeometry()&&!d.userText.isEmpty()){
        auto hint=new QLabel(handVaneField(d.userText)?
            "Vane tank · Liquid settling is opposite the gas direction AX, AY, AZ. Zero Bond gives no uniform load. In SI, one model length uses the selected length unit. The first liquid and ambient gas set the density contrast.":
            "This source file has no generated Design geometry. Edit its loads in the datafile. Fluid settings alone cannot change its equations.");
        hint->setWordWrap(true);form->addRow(hint);
    }
    const auto model=accelerationModel(d);
    const QStringList ids{"off","uniform","gradient","both"},labels{"Off","Uniform","Orbital gravity gradient","Uniform + gradient"};
    auto group=new QButtonGroup(form->parentWidget());
    for(int i=0;i<ids.size();++i) {
        auto button=new QRadioButton(labels[i]); button->setObjectName("accelerationModel_"+ids[i]); button->setChecked(model==ids[i]); group->addButton(button); form->addRow(button);
        QObject::connect(button,&QRadioButton::clicked,&shell,[&shell,key=ids[i]] { auto after=shell.design; setAccelerationModel(after,key); shell.applyDesignEdit(after,"Set acceleration model"); });
    }
    auto arrows=new QCheckBox("Show acceleration field"); arrows->setObjectName("accelerationArrows"); arrows->setChecked(fieldShown(shell)); form->addRow(arrows);
    QObject::connect(arrows,&QCheckBox::toggled,&shell,[&shell](bool on){setFieldShown(shell,on);});
    buildSpinSection(shell,form);
    title("Uniform settings");
    auto enabled=new QCheckBox("Uniform gravity enabled"); enabled->setObjectName("designGravity"); enabled->setChecked(d.gravity.enabled); form->addRow(enabled);
    QObject::connect(enabled,&QCheckBox::toggled,&shell,[&shell](bool on) { auto after=shell.design; after.gravity.enabled=on;
        auto &m=after.acceleration.model; if(!m.isEmpty()) m=on?(m=="gradient"?"both":m=="off"?"uniform":m):(m=="both"?"gradient":m=="uniform"?"off":m);
        shell.applyDesignEdit(after,"Set uniform gravity"); });
    if(d.units.system=="dimensionless") text("Bond number","designBondNumber",d.gravity.bond,[](auto &d,QString v) { d.gravity.bond=v; });
    else text("Gravity (m/s^2)","design_gravityMagnitude",d.gravity.magnitude,[](auto &d,QString v) { d.gravity.magnitude=v; });
    auto direction=new QComboBox; direction->setObjectName("designGravityPreset"); direction->addItems({"-Z","+Z","-Y","Custom"});
    const auto g=d.gravity.direction; direction->setCurrentIndex(g.x=="0"&&g.y=="0"&&g.z=="-1"?0:g.x=="0"&&g.y=="0"&&g.z=="1"?1:g.x=="0"&&g.y=="-1"&&g.z=="0"?2:3); form->addRow("Settling direction",direction);
    QObject::connect(direction,&QComboBox::activated,&shell,[&shell](int i) { if(i==3)return; auto after=shell.design; after.gravity.direction=i==0?Vec3Expr{"0","0","-1"}:i==1?Vec3Expr{"0","0","1"}:Vec3Expr{"0","-1","0"}; shell.applyDesignEdit(after,"Set gravity direction"); });
    text(fieldLabel("gx"),"design_gx",g.x,[](auto &d,QString v){d.gravity.direction.x=v;});
    text(fieldLabel("gy"),"design_gy",g.y,[](auto &d,QString v){d.gravity.direction.y=v;});
    text(fieldLabel("gz"),"design_gz",g.z,[](auto &d,QString v){d.gravity.direction.z=v;});
    auto hint=new QLabel("Tank accelerating toward +y: choose settling direction -y"); hint->setObjectName("designSettlingHint"); hint->setWordWrap(true); form->addRow(hint);
    title("Orbit (SI inputs)");
    choice("Body","accelerationBody",{"Earth","Moon","Mars","custom"},a.body,setOrbitBody);
    double mu=0,radius=0; for(const auto &body:orbitBodies())if(body.name==a.body){mu=body.mu;radius=body.radius;}
    text("Altitude (m)","accelerationAltitude",a.altitude,[](auto &d,QString v){d.acceleration.altitude=v;});
    text("Mu (m^3/s^2)","accelerationMu",a.mu.isEmpty()?QString::number(mu,'g',17):a.mu,setOrbitMu);
    text("Body radius (m)","accelerationBodyRadius",a.bodyRadius.isEmpty()?QString::number(radius,'g',17):a.bodyRadius,setOrbitRadius);
    text("Omega override (rad/s; empty = orbit)","accelerationOmega",a.omega,[](auto &d,QString v){d.acceleration.omega=v;});
    title("Orientation and vehicle CM (design lengths)");
    const auto axis=a.axis;
    choice("Radial axis","accelerationAxis",{"z","y","custom"},axis.x=="0"&&axis.y=="0"&&axis.z=="1"?"z":axis.x=="0"&&axis.y=="1"&&axis.z=="0"?"y":"custom",[](auto &d,QString v){if(v!="custom")d.acceleration.axis=v=="z"?Vec3Expr{"0","0","1"}:Vec3Expr{"0","1","0"};});
    text("Radial X","accelerationAxisX",axis.x,[](auto &d,QString v){d.acceleration.axis.x=v;});
    text("Radial Y","accelerationAxisY",axis.y,[](auto &d,QString v){d.acceleration.axis.y=v;});
    text("Radial Z","accelerationAxisZ",axis.z,[](auto &d,QString v){d.acceleration.axis.z=v;});
    text("CM X","accelerationCmX",a.cm.x,[](auto &d,QString v){d.acceleration.cm.x=v;});
    text("CM Y","accelerationCmY",a.cm.y,[](auto &d,QString v){d.acceleration.cm.y=v;});
    text("CM Z","accelerationCmZ",a.cm.z,[](auto &d,QString v){d.acceleration.cm.z=v;});
    text("Orbit normal X","accelerationNormalX",a.normal.x,[](auto &d,QString v){d.acceleration.normal.x=v;});
    text("Orbit normal Y","accelerationNormalY",a.normal.y,[](auto &d,QString v){d.acceleration.normal.y=v;});
    text("Orbit normal Z","accelerationNormalZ",a.normal.z,[](auto &d,QString v){d.acceleration.normal.z=v;});
    title("Energy coefficient");
    choice("Coefficient","accelerationCoefficient",{"hydrostatic","published"},a.coefficient,[](auto &d,QString v){d.acceleration.coefficient=v;});
    auto note=new QLabel("D-01: hydrostatic uses radial energy coefficient 1/2; published uses 1. Record both in replication studies."); note->setWordWrap(true); form->addRow(note);
    choice("Tidal model","accelerationTidal",{"radial","full"},a.tidal,[](auto &d,QString v){d.acceleration.tidal=v;});
    const auto reference=accelerationReference(d);
    auto readout=new QLabel; readout->setObjectName("accelerationReadouts"); readout->setWordWrap(true);readout->setTextFormat(Qt::PlainText);
    readout->setText(reference.error.isEmpty()?QString("Advisory hydrostatic radial reference\nOmega: %1 rad/s\nTank radial extent (sampled): %2 m\na_gg: %3 m/s^2\nBo_gg: %4 (%5)").arg(reference.omega,0,'g',10).arg(reference.extremity,0,'g',10).arg(reference.acceleration,0,'g',10).arg(reference.bond,0,'g',10).arg(reference.regime):QString("Omega: %1 rad/s\nAdvisory reference: ").arg(reference.omega,0,'g',10)+reference.error);
    readout->setProperty("omega",reference.omega); readout->setProperty("acceleration",reference.acceleration); readout->setProperty("bond",reference.bond); form->addRow(readout);
    auto preview=new QPlainTextEdit; preview->setObjectName("accelerationEnergy"); preview->setReadOnly(true); preview->setMaximumHeight(140); form->addRow("Generated energy",preview);
    auto update=[&shell,preview] { QStringList lines; const auto *generated=shell.generatedCache.find(shell.design.sha256Hex());
        if(generated) for(const auto &line:QString::fromUtf8(generated->text).split('\n')) if(line.contains("gg_")||line.contains("gravity_")||line.contains("bond_")) lines.append(line);
        const auto text=!generated?QString("Generate to inspect the current energy declarations."):lines.isEmpty()?QString("No field-energy declarations in the current generated datafile."):lines.join('\n');
        if(preview->toPlainText()!=text)preview->setPlainText(text);
    }; update(); auto timer=new QTimer(preview); timer->setInterval(400); QObject::connect(timer,&QTimer::timeout,preview,update); timer->start();
}
}

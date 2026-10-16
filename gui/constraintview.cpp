// D-197: samples come from the engine; this panel controls their appearance.
#include "constraintview.h"
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "viewport.h"
#include "scenerenderer.h"
#include "fluid/designscene.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>
#include <cmath>

namespace {
QColor color(int number)
{
    const QColor colors[]={QColor("#54b7ed"),QColor("#f5a65b"),QColor("#c9a2ff"),QColor("#74d7b0"),QColor("#f38aab")};
    return number==0?QColor("#c9a2ff"):colors[(number-1)%5];
}
class ConstraintView : public QGroupBox {
public:
    Shell &shell;
    QCheckBox *enabled,*fill,*wire,*box,*automatic,*contacts;
    QSpinBox *resolution,*opacity;
    QComboBox *clip;
    QListWidget *list;
    QLabel *note;
    QPushButton *refresh;
    QDoubleSpinBox *bounds[6];
    QString catalogKey;
    int refreshRevision=0;
    explicit ConstraintView(Shell &owner):QGroupBox("Constraint surfaces"),shell(owner) {
        setObjectName("constraintView");auto layout=new QVBoxLayout(this);
        enabled=new QCheckBox("Show constraint surfaces");enabled->setObjectName("constraintShow");layout->addWidget(enabled);
        list=new QListWidget;list->setObjectName("constraintList");list->setMaximumHeight(150);layout->addWidget(list);
        auto form=new QFormLayout;layout->addLayout(form);
        clip=new QComboBox;clip->setObjectName("constraintClip");clip->addItem("None",0);form->addRow("Clip other surfaces inside",clip);
        resolution=new QSpinBox;resolution->setObjectName("constraintResolution");resolution->setRange(16,64);resolution->setSingleStep(2);resolution->setValue(32);form->addRow("Sampling resolution",resolution);
        automatic=new QCheckBox("Automatic sampling box");automatic->setObjectName("constraintAutoBounds");automatic->setChecked(true);form->addRow(automatic);
        for(int i=0;i<6;++i) {
            bounds[i]=new QDoubleSpinBox;bounds[i]->setObjectName("constraintBound"+QString::number(i));bounds[i]->setDecimals(8);bounds[i]->setRange(-1e9,1e9);bounds[i]->setValue(i%2?1.3:-1.3);bounds[i]->setEnabled(false);
            form->addRow(QString("%1 %2").arg(QString("XYZ")[i/2]).arg(i%2?"maximum":"minimum"),bounds[i]);
            bounds[i]->hide();form->labelForField(bounds[i])->hide();
        }
        connect(automatic,&QCheckBox::toggled,this,[this,form](bool on){for(auto field:bounds){field->setEnabled(!on);field->setVisible(!on);form->labelForField(field)->setVisible(!on);}});
        refresh=new QPushButton("Refresh surfaces");refresh->setObjectName("constraintRefresh");layout->addWidget(refresh);
        auto appearance=new QFormLayout;layout->addLayout(appearance);
        fill=new QCheckBox("Translucent surfaces");fill->setObjectName("constraintFill");fill->setChecked(true);appearance->addRow(fill);
        wire=new QCheckBox("Surface wireframe");wire->setObjectName("constraintWire");appearance->addRow(wire);
        box=new QCheckBox("Sampling box");box->setObjectName("constraintBox");appearance->addRow(box);
        opacity=new QSpinBox;opacity->setObjectName("constraintOpacity");opacity->setRange(0,100);opacity->setSuffix(" %");opacity->setValue(18);appearance->addRow("Opacity",opacity);
        contacts=new QCheckBox("Highlight constraint contacts");contacts->setObjectName("constraintContacts");appearance->addRow(contacts);
        auto fit=new QPushButton("Fit surface and constraints");fit->setObjectName("constraintFit");layout->addWidget(fit);
        note=new QLabel("Open a model to preview its constraints.");note->setObjectName("constraintNote");note->setWordWrap(true);layout->addWidget(note);
        connect(enabled,&QCheckBox::toggled,this,[this]{sample(false);});
        connect(refresh,&QPushButton::clicked,this,[this]{sample(true);});
        auto local=[this]{
            shell.viewport->setProperty("constraintFill",fill->isChecked());shell.viewport->setProperty("constraintWire",wire->isChecked());
            shell.viewport->setProperty("constraintBox",box->isChecked());shell.viewport->setProperty("constraintOpacity",opacity->value());
            QVariantList visible;for(int i=0;i<list->count();++i)if(list->item(i)->checkState()==Qt::Checked)visible<<list->item(i)->data(Qt::UserRole);
            shell.viewport->setProperty("constraintVisible",visible);shell.viewport->update();
        };
        connect(fill,&QCheckBox::toggled,this,local);connect(wire,&QCheckBox::toggled,this,local);connect(box,&QCheckBox::toggled,this,local);
        connect(opacity,&QSpinBox::valueChanged,this,local);connect(list,&QListWidget::itemChanged,this,local);
        connect(contacts,&QCheckBox::toggled,this,[this](bool on){auto p=shell.viewport->presentation;p.edgeClasses=on;shell.viewport->setPresentation(p);});
        connect(fit,&QPushButton::clicked,this,[this]{shell.viewport->fit();});local();
    }
    void sample(bool force) {
        if(!shell.engine || !shell.engine->ready)return;
        if(resolution->value()%2){note->setText("Choose an even sampling resolution.");return;}
        if(force)++refreshRevision;
        QMap<QString,QString> values{{"enabled",enabled->isChecked()?"1":"0"},{"resolution",QString::number(resolution->value())},{"clip",QString::number(clip->currentData().toInt())},{"refresh",QString::number(refreshRevision)}};
        for(int i=0;i<6;++i) {
            if(!automatic->isChecked() && i%2 && bounds[i]->value()<=bounds[i-1]->value()){note->setText("Maximum bounds must exceed minimum bounds.");return;}
            values.insert("b"+QString::number(i),automatic->isChecked()?"0":QString::number(bounds[i]->value(),'g',17));
        }
        int selected=0;
        for(int i=0;i<list->count();++i)if(list->item(i)->checkState()==Qt::Checked) {
            if(selected==16){note->setText("Choose at most sixteen constraints per preview.");return;}
            values.insert("n"+QString::number(selected++),QString::number(list->item(i)->data(Qt::UserRole).toInt()+1));
        }
        for(;selected<16;++selected)values.insert("n"+QString::number(selected),"0");
        if(shell.runAction("display.constraints",values,"Constraint surfaces"))note->setText("Sampling constraint surfaces in the engine…");
    }
    void reconcile() {
        if(!shell.engine)return;
        const auto preview=shell.engine->geometryManifest.value("constraint_preview").toObject();
        const auto catalog=preview.value("catalog").toArray();
        QString key=QString::number(shell.engine->stateGeneration);
        for(const auto &v:catalog){const auto c=v.toObject();key+="/"+c.value("number").toString()+"/"+c.value("name").toString();}
        if(catalogKey!=key) {
            QSignalBlocker blocked(list),blockedClip(clip);list->clear();clip->clear();clip->addItem("None",0);
            const bool configured=preview.contains("selection");
            const auto selection=preview.value("selection").toArray();
            for(const auto &v:catalog) {
                const auto c=v.toObject();const int number=c.value("number").toString().toInt();
                const QString text=QString("Constraint %1%2 (%3)").arg(number).arg(c.value("name").toString().isEmpty()?"":" — "+c.value("name").toString()).arg(c.value("sense").toString());
                auto item=new QListWidgetItem(text,list);item->setData(Qt::UserRole,number);item->setForeground(color(number));
                item->setCheckState((configured?selection.contains(QString::number(number)):list->count()<=16)?Qt::Checked:Qt::Unchecked);
                if(c.value("sense").toString()!="equality")clip->addItem("Constraint "+QString::number(number),number+1);
            }
            if(configured)clip->setCurrentIndex(qMax(0,clip->findData(preview.value("clip").toString().toInt())));
            else if(clip->count()>1)clip->setCurrentIndex(1);
            if(configured)resolution->setValue(preview.value("resolution").toString().toInt());
            list->setMaximumHeight(qBound(60,24*list->count()+8,150));
            catalogKey=key;
            QVariantList visible;for(int i=0;i<list->count();++i)if(list->item(i)->checkState()==Qt::Checked)visible<<list->item(i)->data(Qt::UserRole);
            shell.viewport->setProperty("constraintVisible",visible);
        }
        const bool supported=shell.engine->stateValues.value("capabilities").toObject().value("constraint_surfaces").toBool();
        const bool ready=supported&&shell.engine->ready&&!shell.engine->failed&&!catalog.isEmpty();
        enabled->setEnabled(ready);
        // A complete geometry transaction is authoritative even while the
        // load command is finishing. Do not retain the previous model's
        // checked state until a later queued ready refresh.
        if(shell.engine->haveGeometry){QSignalBlocker block(enabled);enabled->setChecked(preview.value("enabled").toBool());}
        refresh->setEnabled(ready&&enabled->isChecked());
        shell.viewport->setProperty("constraintBounds",preview.value("bounds").toArray().toVariantList());
        if(!supported)note->setText(shell.engine->stateValues.value("capabilities").toObject().value("constraint_surfaces_reason").toString());
        else if(catalog.isEmpty())note->setText("The current model has no declared constraints.");
        else if(preview.value("enabled").toBool()) {
            note->setText(QString("%1 display triangles · %2 cells per axis. %3Refresh after editing constraint formulas. These are approximate display surfaces.")
                .arg(preview.value("triangle_count").toString()).arg(preview.value("resolution").toString())
                .arg(preview.value("truncated").toBool()?"Preview exceeds display limits; lower resolution or select fewer constraints. ":
                     preview.value("resolution").toString().toInt()<resolution->value()?"Resolution reduced to fit complete surfaces. ":""));
        }else note->setText("Select constraints and turn on Show. Scalar parameter changes refresh the preview; mesh motion uses the cached surfaces.");
    }
};
}
QWidget *buildConstraintView(Shell &shell){return new ConstraintView(shell);}
void refreshConstraintView(Shell &shell){if(auto w=shell.findChild<QWidget *>("constraintView"))static_cast<ConstraintView *>(w)->reconcile();}
void showConstraintView(Shell &shell) {
    if(auto dock=shell.findChild<QDockWidget *>("displayPanel")){dock->show();dock->raise();}
    if(auto w=shell.findChild<QWidget *>("constraintView")) {
        for(auto parent=w->parentWidget();parent;parent=parent->parentWidget())if(auto scroll=qobject_cast<QScrollArea *>(parent)){scroll->ensureWidgetVisible(w);break;}
        w->setFocus();
    }
}
void paintConstraintView(Viewport &viewport,SceneRenderer &renderer,const Snapshot &snapshot,const Camera &camera,const QMatrix4x4 &projection,const SectionPlane *clip)
{
    if(snapshot.constraintFacets.isEmpty() && !viewport.property("constraintBox").toBool())return;
    const auto visible=viewport.property("constraintVisible").toList();
    const bool fill=viewport.property("constraintFill").toBool(),wire=viewport.property("constraintWire").toBool();
    const float opacity=viewport.property("constraintOpacity").toInt()/100.f;
    Fluid::DesignScene scene;QVector<float> lines;
    for(const auto &f:snapshot.constraintFacets) {
        if(!visible.contains(f.constraintNumber))continue;
        const auto rgb=color(f.constraintNumber);
        if(fill&&opacity>0) {
            Fluid::DesignTriangle t;t.feature="constraint";t.face=f.constraintNumber;
            for(int k=0;k<3;++k){t.n[k]=float(f.normal[0][k]);for(int c=0;c<3;++c)t.p[c][k]=float(f.point[c][k]);}
            t.rgba[0]=rgb.redF();t.rgba[1]=rgb.greenF();t.rgba[2]=rgb.blueF();t.rgba[3]=opacity;scene.triangles<<t;
        }
        if(wire)for(int c=0;c<3;++c)for(int v:{c,(c+1)%3})lines<<float(f.point[v][0])<<float(f.point[v][1])<<float(f.point[v][2])<<0.f<<0.f<<0.f<<float(rgb.redF())<<float(rgb.greenF())<<float(rgb.blueF())<<0.f;
    }
    if(!scene.triangles.isEmpty())renderer.paintDesign(scene,camera,projection,clip,false);
    if(viewport.property("constraintBox").toBool()) {
        double low[3],high[3];const auto bounds=viewport.property("constraintBounds").toList();
        if(bounds.size()==6)for(int k=0;k<3;++k){low[k]=bounds[k*2].toDouble();high[k]=bounds[k*2+1].toDouble();}
        if(bounds.size()==6)for(int k=0;k<3;++k)for(int mask=0;mask<4;++mask)for(int end=0;end<2;++end) {
            double p[3];p[k]=end?high[k]:low[k];p[(k+1)%3]=mask&1?high[(k+1)%3]:low[(k+1)%3];p[(k+2)%3]=mask&2?high[(k+2)%3]:low[(k+2)%3];
            lines<<float(p[0])<<float(p[1])<<float(p[2])<<0.f<<0.f<<0.f<<.6f<<.75f<<.85f<<0.f;
        }
    }
    renderer.paintGuides(lines,GL_LINES,.6f,camera,projection,clip);
}

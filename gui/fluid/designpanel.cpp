#include "../shell.h"
#include "designcommands.h"
#include "evaluator.h"
#include "designscene.h"
#include "vecmath.h"
#include "units.h"
#include "sketchsolver.h"
#include <QQuaternion>
#include "../theme.h"
#include "../docktitle.h"
#include <QAction>
#include <QComboBox>
#include <QDockWidget>
#include <QDropEvent>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QScrollArea>
#include <QShortcut>
#include <QStatusBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QTabBar>
#include <QStackedWidget>
#include <QToolBar>
#include <QToolButton>
#include <QTableWidget>
#include <QCheckBox>
#include <QPushButton>
#include <QFileDialog>
#include <QFileInfo>
#include <QSaveFile>
#include <QJsonDocument>
#include <QFile>
#include <QTimer>
#include "generator.h"
#include "templates.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QListWidget>
#include "../engine.h"
#include "../programs.h"
#include "../authoring/editordocument.h"
#include "../authoring/validation.h"

namespace {
const QStringList roles={"Liquid","Gas","Wall","Pinned edge","Ghost"};
const QStringList kinds={"Box","Cylinder","Sphere","Spherical cap","Plate","Rod","Ring","Cylindrical tank","Box tank","Extrude","Revolve"};
const QStringList icons={"droplet","circle-dot","box","pin","square-dashed"};
class DesignTree : public QTreeWidget {
public:
    std::function<void()> reordered;
    void dropEvent(QDropEvent *e) override {
        auto selected=currentItem();
        if(!selected || !selected->parent() || selected->parent()->text(0)!="Features") {e->ignore();return;}
        auto parent=selected->parent();
        auto target=itemAt(e->position().toPoint());
        if(!target || target->parent()!=parent) {e->ignore();return;}
        const int to=parent->indexOfChild(target);
        parent->takeChild(parent->indexOfChild(selected)); parent->insertChild(to,selected);
        e->accept(); if(reordered) reordered();
    }
};
int fieldId(const QString &id,const QString &field) {
    static QHash<QString,int> fields;const auto key=id+"/"+field;
    if(!fields.contains(key))fields[key]=int(fields.size());
    return fields[key];
}
}

void Shell::applyDesignEdit(const Fluid::FluidDesign &after,const QString &what,int mergeId)
{
    if(after.serialize()==design.serialize()) return;
    fluidResults.reset();fluidResultsStatus="Design changed; Apply and Update report explicitly.";
    designUndo.push(new SetDesignCommand(design,design,after,what,[this]{renderDesign();},mergeId));
}

void Shell::buildDesignWorkspace()
{
    if(designDock) return;
    connect(&designUndo,&QUndoStack::cleanChanged,this,[this](bool clean){
        if(auto mode=findChild<QComboBox *>("workspaceMode"))mode->setItemText(2,clean?"Design":"Design *");
        renderFiles();
    });
    auto tree=new DesignTree; tree->setObjectName("designTree"); tree->setHeaderHidden(true);
    tree->setDragDropMode(QAbstractItemView::InternalMove);
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    designDock=new QDockWidget("Browser",this); designDock->setObjectName("designBrowser");
    designDock->setWidget(tree); addDockWidget(Qt::LeftDockWidgetArea,designDock);
    auto scroll=new QScrollArea; scroll->setWidgetResizable(true);
    propertiesDock=new QDockWidget("Properties",this); propertiesDock->setObjectName("designProperties");
    propertiesDock->setWidget(scroll); addDockWidget(Qt::RightDockWidgetArea,propertiesDock);
    DockTitle::install(designDock);DockTitle::install(propertiesDock);
    connect(tree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *item) {
        designSelection=item?item->data(0,Qt::UserRole).toString():QString();
        // Never delete a QTreeWidgetItem while Qt is emitting its change signal.
        QTimer::singleShot(0,this,[this]{renderDesign();});
    });
    connect(tree,&QTreeWidget::itemChanged,this,[this](QTreeWidgetItem *item) {
        const auto id=item->data(0,Qt::UserRole).toString(); if(!design.feature(id)) return;
        if(item->checkState(0)==Qt::Checked) designHidden.remove(id); else designHidden.insert(id);
        QTimer::singleShot(0,this,[this]{renderDesign();});
    });
    connect(tree,&QTreeWidget::customContextMenuRequested,this,[this,tree](QPoint pos) {
        auto item=tree->itemAt(pos); if(!item) return;
        const auto id=item->data(0,Qt::UserRole).toString(); auto f=design.feature(id); if(!f) return;
        QMenu menu; auto suppress=menu.addAction("Suppress"); suppress->setCheckable(true); suppress->setChecked(f->suppressed);
        if(menu.exec(tree->mapToGlobal(pos))==suppress) {
            auto after=design; for(auto &feature:after.features) if(feature.id==id) feature.suppressed=!feature.suppressed;
            applyDesignEdit(after,"Suppress feature");
        }
    });
    tree->reordered=[this,tree] {
        auto after=design; after.features.clear(); auto parent=tree->topLevelItem(3);
        for(int i=0;i<parent->childCount();++i) if(auto f=design.feature(parent->child(i)->data(0,Qt::UserRole).toString())) after.features<<*f;
        QTimer::singleShot(0,this,[this,after]{applyDesignEdit(after,"Reorder features");});
    };
    QMenu *edit=nullptr;
    for(auto a:menuBar()->actions()) if(a->menu() && QString(a->text()).remove('&')=="Edit") edit=a->menu();
    if(!edit) edit=menuBar()->addMenu("&Edit");
    auto undo=designUndo.createUndoAction(this,"Design Undo"); undo->setObjectName("designUndo"); edit->addAction(undo);
    auto redo=designUndo.createRedoAction(this,"Design Redo"); redo->setObjectName("designRedo"); edit->addAction(redo);
    for(auto widget:{static_cast<QWidget *>(designDock),static_cast<QWidget *>(propertiesDock),static_cast<QWidget *>(viewport)}) {
        for(bool back:{true,false}) {
            auto shortcut=new QShortcut(QKeySequence(back?"Ctrl+Z":"Ctrl+Y"),widget);
            shortcut->setObjectName(back?"designUndoShortcut":"designRedoShortcut");
            shortcut->setContext(Qt::WidgetWithChildrenShortcut);
            connect(shortcut,&QShortcut::activated,this,[this,back] {if(designMode) {if(back) designUndo.undo(); else designUndo.redo();}});
        }
    }
    designUndo.setClean(); renderDesign(); designDock->hide(); propertiesDock->hide();
    buildDesignTools();
    viewport->designPicked=[this](const auto &pick){pickDesignFace(pick);};
    viewport->designDragStarted=[this](int axis) {
        const auto f=design.feature(designSelection);if(!f)return false;
        bool ok=true;const auto component=axis==0?f->origin.x:axis==1?f->origin.y:f->origin.z;component.toDouble(&ok);
        if(viewport->designRotate)for(const auto &s:{f->rotationAxis.x,f->rotationAxis.y,f->rotationAxis.z,f->rotationDegrees}){bool numeric;s.toDouble(&numeric);ok&=numeric;}
        if(!ok){statusBar()->showMessage("origin is an expression; edit it in Properties");return false;}
        designDragBefore=design;return true;
    };
    viewport->designDragged=[this](int axis,double distance,double degrees,bool finished) {
        auto after=designDragBefore;for(auto &f:after.features)if(f.id==designSelection) {
            if(!viewport->designRotate) {
                if(distance==0)continue;
                auto component=axis==0?&f.origin.x:axis==1?&f.origin.y:&f.origin.z;
                *component=QString::number(component->toDouble()+Fluid::fromSI(Fluid::Quantity::Length,design.units.length,distance),'g',17);
            } else {
                if(degrees==0)continue;
                auto old=QQuaternion::fromAxisAndAngle(float(f.rotationAxis.x.toDouble()),float(f.rotationAxis.y.toDouble()),float(f.rotationAxis.z.toDouble()),float(f.rotationDegrees.toDouble()));
                const auto rotation=QQuaternion::fromAxisAndAngle(axis==0?1.f:0,axis==1?1.f:0,axis==2?1.f:0,float(degrees))*old;
                QVector3D a;float angle;rotation.getAxisAndAngle(&a,&angle);
                if(a.lengthSquared()==0)a=QVector3D(0,0,1);
                f.rotationAxis={QString::number(a.x(),'g',17),QString::number(a.y(),'g',17),QString::number(a.z(),'g',17)};f.rotationDegrees=QString::number(angle,'g',17);
            }
        }
        if(finished){design=designDragBefore;applyDesignEdit(after,viewport->designRotate?"Rotate feature":"Move feature");}
        else {design=after;renderDesign();}
    };
    auto place=edit->addAction("Place on face");place->setObjectName("designPlaceOnFace");
    connect(place,&QAction::triggered,this,[this]{if(designMode&&!designSelection.isEmpty()){designPlaceStage=1;statusBar()->showMessage("Pick the moving feature face, then a target face");}});
}

void Shell::pickDesignFace(const Fluid::DesignPick &pick)
{
    if(!pick.hit)return;
    if(designPlaceStage==1) {
        if(pick.feature!=designSelection){statusBar()->showMessage("Pick a face of the selected feature first");return;}
        designMovingFace=pick;designPlaceStage=2;statusBar()->showMessage("Pick a target face");return;
    }
    if(designPlaceStage==2) {
        if(pick.feature==designMovingFace.feature)return;
        const auto moving=design.feature(designMovingFace.feature);if(!moving)return;
        QStringList errors;const auto solids=Fluid::evaluate(design,&errors);const Fluid::Face *a=nullptr,*b=nullptr;
        for(const auto &s:solids)for(const auto &f:s.faces){if(f.feature==moving->id&&f.index==designMovingFace.face)a=&f;if(f.feature==pick.feature&&f.index==pick.face)b=&f;}
        if(!a||!b)return;
        if(a->surface.type!=Fluid::SurfaceType::Plane||b->surface.type!=Fluid::SurfaceType::Plane){statusBar()->showMessage("Place on face needs two planar faces");return;}
        Fluid::Evaluator e(design);auto evaluated=*moving;
        auto number=[&](const QString &s,bool length){QString why;return QString::number((length?e.length(s,&why):e.value(s,&why)).value_or(0),'g',17);};
        evaluated.origin={number(moving->origin.x,true),number(moving->origin.y,true),number(moving->origin.z,true)};
        evaluated.rotationAxis={number(moving->rotationAxis.x,false),number(moving->rotationAxis.y,false),number(moving->rotationAxis.z,false)};
        evaluated.rotationDegrees=number(moving->rotationDegrees,false);
        Fluid::Vec3 centre{};for(auto p:b->loops[0].points)centre=centre+p;centre=centre*(1.0/b->loops[0].points.size());
        const auto placed=Fluid::placeOnFace(evaluated,*a,*b,centre);auto after=design;
        for(auto &f:after.features)if(f.id==moving->id){
            auto length=[&](double value){return QString::number(Fluid::fromSI(Fluid::Quantity::Length,design.units.length,value),'g',17);};
            f.origin={length(placed.origin.x),length(placed.origin.y),length(placed.origin.z)};
            f.rotationAxis={QString::number(placed.axis.x,'g',17),QString::number(placed.axis.y,'g',17),QString::number(placed.axis.z,'g',17)};
            f.rotationDegrees=QString::number(placed.degrees,'g',17);
        }
        designPlaceStage=0;applyDesignEdit(after,"Place on face");return;
    }
    designMovingFace=pick;designSelection=pick.feature;renderDesign();
}

void Shell::setDesignMode(bool on)
{
    if(on && !designDock) buildDesignWorkspace();
    if(!designDock || designMode==on) return;
    designMode=on;
    if(!on)viewport->sketchOverlay.reset();
    viewport->setCameraMode(on?CameraMode::Local:CameraMode::Engine);
    // Preserve the user's dock layout while the design owns the centre view.
    for(auto dock:findChildren<QDockWidget *>()) {
        if(dock==designDock || dock==propertiesDock) continue;
        if(on) {dock->setProperty("beforeDesignVisible",dock->isVisible());dock->hide();}
        else if(dock->property("beforeDesignVisible").toBool()) dock->show();
    }
    designDock->setVisible(on); propertiesDock->setVisible(on);
    designTools->setVisible(on);
    if(on)resizeDocks({designDock,propertiesDock},{220,330},Qt::Horizontal);
    for(auto shortcut:findChildren<QShortcut *>()) {
        if(shortcut->objectName().startsWith("design")) shortcut->setEnabled(on);
        if(shortcut->objectName().startsWith("author")) shortcut->setEnabled(!on);
    }
    for(auto name:{"designUndo","designRedo"}) if(auto a=findChild<QAction *>(name)) a->setVisible(on);
    if(on) {renderDesign();viewport->fit();}
    refreshDesignGhosts();
    statusBar()->showMessage(on?"Design workspace - local document, local camera, Design Undo":"Design document retained");
}

void Shell::renderDesign()
{
    if(!designDock) return;
    auto tree=findChild<QTreeWidget *>("designTree");
    tree->blockSignals(true); tree->clear();
    for(const auto &name:QStringList{"Parameters","Fluids","Sketches","Features"}) {
        auto item=new QTreeWidgetItem(tree,{name}); item->setFlags(item->flags()&~Qt::ItemIsDragEnabled);
    }
    auto add=[&](int group,const QString &name,const Fluid::Id &id) {
        auto item=new QTreeWidgetItem(tree->topLevelItem(group),{name}); item->setData(0,Qt::UserRole,id);
        if(id==designSelection) tree->setCurrentItem(item);
        return item;
    };
    for(const auto &p:design.parameters) add(0,p.name,p.id);
    for(const auto &f:design.fluids) add(1,f.name,f.id);
    for(const auto &s:design.sketches) add(2,s.name,s.id);
    for(const auto &f:design.features) {
        auto item=add(3,f.name+(f.suppressed?" (suppressed)":""),f.id);
        item->setIcon(0,Theme::icon(icons[int(f.role)])); item->setCheckState(0,designHidden.contains(f.id)?Qt::Unchecked:Qt::Checked);
    }
    tree->expandAll(); tree->blockSignals(false);
    auto scroll=static_cast<QScrollArea *>(propertiesDock->widget());
    auto old=scroll->widget();
    if(old)for(auto child:old->findChildren<QObject *>())QObject::disconnect(child,nullptr,this,nullptr);
    scroll->takeWidget();if(old) old->deleteLater();
    if(old) {old->hide();for(auto child:old->findChildren<QObject *>())child->setObjectName(QString());}
    auto panel=new QWidget; auto form=new QFormLayout(panel); scroll->setWidget(panel);
    const auto selected=designSelection;
    auto text=[&](const QString &label,const QString &key,const QString &value,
                  std::function<void(Fluid::FluidDesign &,const QString &)> setter,bool expression=true,bool optional=false) {
        auto row=new QWidget; auto layout=new QVBoxLayout(row); layout->setContentsMargins(0,0,0,0);
        auto input=new QLineEdit(value); input->setObjectName("designProperty_"+key);
        auto error=new QLabel; error->setObjectName(input->objectName()+"_error"); error->setWordWrap(true);
        layout->addWidget(input); layout->addWidget(error); form->addRow(label,row);
        auto validate=[this,input,error,expression,optional] {
            QString why; if(expression && !(optional&&input->text().isEmpty())) Fluid::Evaluator(design).value(input->text(),&why);
            error->setText(why); input->setProperty("expressionError",why); return why.isEmpty();
        };
        connect(input,&QLineEdit::textChanged,this,[validate]{validate();}); validate();
        connect(input,&QLineEdit::editingFinished,this,[this,input,setter,key,selected] {
            auto after=design; setter(after,input->text()); applyDesignEdit(after,"Edit "+key,fieldId(selected,key));
        });
    };
    if(const auto f=design.feature(selected)) {
        text("Name","name",f->name,[selected](auto &d,const auto &v){for(auto &x:d.features) if(x.id==selected)x.name=v;},false);
        form->addRow("Kind",new QLabel(kinds[int(f->kind)]));
        if(f->kind==Fluid::FeatureKind::Extrude){text("Distance","distance",f->distance,[selected](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected)x.distance=v;});auto symmetric=new QCheckBox("Symmetric extrusion");symmetric->setObjectName("designExtrudeSymmetric");symmetric->setChecked(f->symmetric);form->addRow(symmetric);connect(symmetric,&QCheckBox::toggled,this,[this,selected](bool on){auto after=design;for(auto &x:after.features)if(x.id==selected)x.symmetric=on;applyDesignEdit(after,"Symmetric extrusion");});}
        if(f->kind==Fluid::FeatureKind::Revolve){text("Angle (degrees)","revolve_degrees",f->revolveDegrees,[selected](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected)x.revolveDegrees=v;});auto axis=new QComboBox;axis->setObjectName("designRevolveAxis");for(auto s:design.sketches)if(s.id==f->sketch)for(auto en:s.entities)if(en.kind==Fluid::EntityKind::Line)axis->addItem(QString("Line %1").arg(en.id),en.id);axis->setCurrentIndex(axis->findData(f->axisEntity));form->addRow("Axis",axis);connect(axis,&QComboBox::activated,this,[this,axis,selected](int i){auto after=design;for(auto &x:after.features)if(x.id==selected)x.axisEntity=axis->itemData(i).toInt();applyDesignEdit(after,"Revolve axis");});}

        for(auto it=f->dims.cbegin();it!=f->dims.cend();++it) {
            const auto key=it.key(); text(key,"dim_"+key,it.value(),[selected,key](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected)x.dims[key]=v;});
        }
        if(f->kind==Fluid::FeatureKind::SphericalCap&&!f->dims.contains("support_radius"))text("Spherical support radius (optional)","support_radius",{},[selected](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected){if(v.isEmpty())x.dims.remove("support_radius");else x.dims["support_radius"]=v;}},true,true);
        if(f->kind==Fluid::FeatureKind::Cylinder)for(const auto &key:QStringList{"inner_radius","top_shift_x","top_shift_y"})if(!f->dims.contains(key))text(key+" (optional)",key,{},[selected,key](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected){if(v.isEmpty())x.dims.remove(key);else x.dims[key]=v;}},true,true);
        if((f->role==Fluid::Role::Liquid||f->role==Fluid::Role::Gas)&&!f->dims.contains("target_volume"))text("Target volume (cubed length units, optional)","target_volume",{},[selected](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected){if(v.isEmpty())x.dims.remove("target_volume");else x.dims["target_volume"]=v;}},true,true);
        if(f->role==Fluid::Role::Wall){auto convex=new QCheckBox("CONVEX gap energy");convex->setChecked(f->convex);convex->setObjectName("designWallConvex");form->addRow(convex);connect(convex,&QCheckBox::clicked,this,[this,selected](bool on){auto after=design;for(auto &x:after.features)if(x.id==selected)x.convex=on;applyDesignEdit(after,"Set wall convex");});
            auto offset=new QCheckBox("Variable wall offset (virtual work)");offset->setObjectName("designWallVariableOffset");offset->setChecked(!f->variableOffset.isEmpty());form->addRow(offset);connect(offset,&QCheckBox::toggled,this,[this,selected](bool on){auto after=design;for(auto &x:after.features)if(x.id==selected)x.variableOffset=on?"enabled":"";applyDesignEdit(after,"Set variable wall offset");});}
        for(const auto &key:QStringList{"origin_x","origin_y","origin_z","axis_x","axis_y","axis_z","angle","mesh"}) {
            const auto v=key=="origin_x"?f->origin.x:key=="origin_y"?f->origin.y:key=="origin_z"?f->origin.z:
                         key=="axis_x"?f->rotationAxis.x:key=="axis_y"?f->rotationAxis.y:key=="axis_z"?f->rotationAxis.z:key=="angle"?f->rotationDegrees:f->meshLength;
            text(key,key,v,[selected,key](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected){
                if(key=="origin_x")x.origin.x=v;else if(key=="origin_y")x.origin.y=v;else if(key=="origin_z")x.origin.z=v;
                else if(key=="axis_x")x.rotationAxis.x=v;else if(key=="axis_y")x.rotationAxis.y=v;else if(key=="axis_z")x.rotationAxis.z=v;
                else if(key=="angle")x.rotationDegrees=v;else x.meshLength=v;
            }},true,key=="mesh");
        }
        auto role=new QComboBox; role->setObjectName("designProperty_role"); role->addItems(roles);role->setCurrentIndex(int(f->role));form->addRow("Role",role);
        connect(role,&QComboBox::activated,this,[this,selected](int i){auto d=design;for(auto &x:d.features)if(x.id==selected)x.role=Fluid::Role(i);applyDesignEdit(d,"Set role");});
        auto fluid=new QComboBox;fluid->setObjectName("designProperty_fluid");for(const auto &x:design.fluids)if(!x.ambient)fluid->addItem(x.name,x.id);
        fluid->setCurrentIndex(fluid->findData(f->fluid));form->addRow("Fluid",fluid);
        connect(fluid,&QComboBox::activated,this,[this,selected,fluid](int i){auto d=design;for(auto &x:d.features)if(x.id==selected)x.fluid=fluid->itemData(i).toString();applyDesignEdit(d,"Set fluid");});
        if(f->role==Fluid::Role::Wall) for(const auto &liquid:design.fluids) if(!liquid.ambient) {
            QString theta="90";for(const auto &a:design.angles)if(a.wall==selected&&a.fluid==liquid.id)theta=a.degrees;
            const auto fid=liquid.id;
            text(liquid.name+" contact angle (deg)","theta_"+fid,theta,[selected,fid](auto &d,const auto &v){
                for(auto &a:d.angles)if(a.wall==selected&&a.fluid==fid){a.degrees=v;return;}
                d.angles.append({fid,selected,v});
            });
        }
    } else if(const auto f=design.fluid(selected)) {
        for(const auto &key:QStringList{"name","tension","density"}) text(key,key,key=="name"?f->name:key=="tension"?f->tension:f->density,
            [selected,key](auto &d,const auto &v){for(auto &x:d.fluids)if(x.id==selected){if(key=="name")x.name=v;else if(key=="tension")x.tension=v;else x.density=v;}},key!="name");
        form->addRow("Source",new QLabel(f->source));
    } else for(const auto &p:design.parameters) if(p.id==selected) {
        text("Name","name",p.name,[selected](auto &d,const auto &v){for(auto &x:d.parameters)if(x.id==selected)x.name=v;},false);
        text("Expression","expression",p.expression,[selected](auto &d,const auto &v){for(auto &x:d.parameters)if(x.id==selected)x.expression=v;});
    }
    if(!design.feature(selected)&&!design.fluid(selected)&&std::none_of(design.parameters.cbegin(),design.parameters.cend(),[&](const auto &p){return p.id==selected;})&&std::none_of(design.sketches.cbegin(),design.sketches.cend(),[&](const auto &s){return s.id==selected;}))
        text("Design name","design_name",design.name,[](auto &d,const auto &v){d.name=v;},false);
    for(auto s:design.sketches)if(s.id==selected){auto result=Fluid::solve(s,Fluid::Evaluator(design));QStringList ids;for(int id:result.conflicting)ids<<QString::number(id);auto status=new QLabel(Fluid::sketchStatusName(result.status)+QString("; %1 free degrees of freedom; constraints: %2").arg(result.freedoms).arg(ids.join(", ")));status->setObjectName("sketchPropertyStatus");status->setWordWrap(true);form->addRow(status);
        text("Sketch name","sketch_name",s.name,[selected](auto &d,const auto &v){for(auto &x:d.sketches)if(x.id==selected)x.name=v;},false);
        text("Plane offset","sketch_offset",s.offset,[selected](auto &d,const auto &v){for(auto &x:d.sketches)if(x.id==selected)x.offset=v;});}
    renderSketchOverlay();
    auto diagnostic=new QLabel(Fluid::Evaluator(design).diagnostics().join('\n'));diagnostic->setWordWrap(true);form->addRow(diagnostic);
    if(auto mode=findChild<QComboBox *>("workspaceMode")) mode->setItemText(2,designUndo.isClean()?"Design":"Design *");
    if(designMode) {
        QStringList errors;auto scene=Fluid::tessellate(Fluid::evaluate(design,&errors),Theme::tokens(Theme::current()),designHidden,designSelection);
        // Stable palette per fluid, so changing feature order does not change its material colour.
        for(auto &t:scene.triangles)if(auto f=design.feature(t.feature))if(f->role==Fluid::Role::Liquid||f->role==Fluid::Role::Gas) {
            const auto color=QColor::fromHsv(int(qHash(f->fluid)%360),145,210);
            if(t.feature!=designSelection){t.rgba[0]=float(color.redF());t.rgba[1]=float(color.greenF());t.rgba[2]=float(color.blueF());}
        }
        diagnostic->setText((Fluid::Evaluator(design).diagnostics()+errors).join('\n'));
        viewport->setDesignScene(scene);
        viewport->designSelected=sketchEditing.isEmpty()&&design.feature(designSelection)?designSelection:QString();
        if(const auto f=design.feature(designSelection)) {
            Fluid::Evaluator e(design);QString why;
            viewport->designAnchor={e.length(f->origin.x,&why).value_or(0),e.length(f->origin.y,&why).value_or(0),e.length(f->origin.z,&why).value_or(0)};
        }
    }
    if(designTools)renderDesignTools();
}

void Shell::buildDesignTools()
{
    auto layout=static_cast<QVBoxLayout *>(centralWidget()->layout());
    designTools=new QWidget;auto tools=new QVBoxLayout(designTools);tools->setContentsMargins(0,0,0,0);
    auto tabs=new QTabBar;tabs->setObjectName("designTabs");for(const auto &name:QStringList{"Create","Modify","Fluid","Mesh","Study","Sketch","Results"})tabs->addTab(name);
    auto pages=new QStackedWidget;pages->setObjectName("designToolPages");tools->addWidget(tabs);tools->addWidget(pages);
    layout->insertWidget(0,designTools);designTools->hide();
    auto createPage=new QWidget;auto createLayout=new QVBoxLayout(createPage);createLayout->setContentsMargins(0,0,0,0);
    auto create=new QToolBar;auto createMore=new QToolBar;createLayout->addWidget(create);createLayout->addWidget(createMore);pages->addWidget(createPage);
    for(int i=0;i<11;++i) {
        auto bar=i<5?create:createMore;
        auto a=bar->addAction(kinds[i]);a->setObjectName("designCreate_"+QString::number(i));a->setData(i);
        connect(a,&QAction::triggered,this,[this,i]{runDesignAction("design.create_"+QString::number(i));});
        auto button=bar->widgetForAction(a);button->setObjectName(a->objectName()+"Button");
    }
    auto modify=new QToolBar;pages->addWidget(modify);
    for(const auto &id:QStringList{"move","rotate","place","duplicate","delete","suppress","add_parameter"}) {
        auto a=modify->addAction(id=="place"?"Place on face":id=="add_parameter"?"Add parameter":id);a->setObjectName("design_"+id);
        connect(a,&QAction::triggered,this,[this,id]{runDesignAction("design."+id);});modify->widgetForAction(a)->setObjectName(a->objectName()+"Button");
    }
    pages->addWidget(new QWidget);pages->addWidget(new QWidget);pages->addWidget(new QWidget);pages->addWidget(new QWidget);pages->addWidget(new QWidget);
    connect(tabs,&QTabBar::currentChanged,this,[this,pages](int index){pages->setCurrentIndex(index);renderDesignTools();});
    QMenu *file=nullptr;for(auto a:menuBar()->actions())if(a->menu()&&QString(a->text()).remove('&')=="File")file=a->menu();
    if(file)for(const auto &id:QStringList{"new","new_template","open","save","save_as"}) {
        auto a=file->addAction(id=="new"?"New design":id=="new_template"?"New design from template...":id=="open"?"Open design...":id=="save"?"Save design":"Save design As...");a->setObjectName("designFile_"+id);
        connect(a,&QAction::triggered,this,[this,id]{runDesignAction("design."+id);});
    }
}

bool Shell::runDesignAction(const QString &id)
{
    if(id.startsWith("design.sketch_")){if(!designDock)buildDesignWorkspace();if(!designMode)if(auto mode=findChild<QComboBox *>("workspaceMode"))mode->setCurrentIndex(2);if(auto tabs=findChild<QTabBar *>("designTabs"))for(int i=0;i<tabs->count();++i)if(tabs->tabText(i)=="Sketch")tabs->setCurrentIndex(i);return runSketchAction(id);}
    if(id=="design.fill_tank") {
        const auto tanks=findChild<QComboBox *>("designFillTank"),fluids=findChild<QComboBox *>("designFillFluid");
        const auto height=findChild<QLineEdit *>("designFillHeight");const auto fraction=findChild<QCheckBox *>("designFillFraction");
        if(!tanks||!fluids||!height||!fraction)return false;
        QString why;auto fill=Fluid::tankFill(design,tanks->currentData().toString(),fluids->currentData().toString(),height->text(),fraction->isChecked(),&why);
        if(!fill){statusBar()->showMessage(why);return false;}auto after=design;after.features.append(*fill);designSelection=fill->id;applyDesignEdit(after,"Fill tank");return true;
    }
    if(id.startsWith("design.study_")) {
        if(!designDock)buildDesignWorkspace();
        const auto operation=id.mid(13);
        if(operation=="generate")return generateDesignStudy();
        if(operation=="preview"){previewDesignStudy();return true;}
        if(operation=="apply"){previewDesignStudy(true);return true;}
        if(operation=="solve")return solveDesignStudy();
        if(operation=="stop"){requestStop();return true;}
        if(operation=="detach")return detachDesignStudy();
        return false;
    }

    if(!designDock) buildDesignWorkspace();
    if(!designMode)if(auto mode=findChild<QComboBox *>("workspaceMode"))mode->setCurrentIndex(2);
    const auto operation=id.section('.',1);
    if(operation=="new") {
        if(!designUndo.isClean()&&!askDiscard("The Design document has unsaved changes."))return false;
        design=Fluid::FluidDesign::empty();sketchEditing.clear();sketchPending.clear();sketchRefs.clear();designPath.clear();designSelection.clear();designHidden.clear();designMeshPreview=false;designUndo.clear();designUndo.setClean();renderDesign();return true;
    }
    if(operation=="new_template") {
        // FM7 template library: a modal chooser with thumbnails from tessellate().
        QDialog dialog(this);dialog.setObjectName("designTemplateDialog");dialog.setWindowTitle("New design from template");
        auto layout=new QHBoxLayout(&dialog);auto list=new QListWidget;list->setObjectName("designTemplateList");list->setIconSize(QSize(64,64));list->setMinimumWidth(320);
        auto side=new QVBoxLayout;auto preview=new QLabel;preview->setObjectName("designTemplateThumbnail");preview->setFixedSize(256,256);
        auto description=new QLabel;description->setObjectName("designTemplateDescription");description->setWordWrap(true);description->setMaximumWidth(256);
        auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        layout->addWidget(list);side->addWidget(preview);side->addWidget(description);side->addStretch();side->addWidget(buttons);layout->addLayout(side);
        const auto library=Fluid::templateLibrary();const auto tokens=Theme::tokens(Theme::current());QVector<QImage> pictures;
        for(const auto &t:library){QString why;const auto d=Fluid::loadTemplate(t.resource,&why);pictures<<(d?Fluid::designThumbnail(*d,tokens,QSize(256,256)):QImage());
            auto item=new QListWidgetItem(QIcon(QPixmap::fromImage(pictures.last().scaled(64,64,Qt::KeepAspectRatio,Qt::SmoothTransformation))),t.title,list);item->setData(Qt::UserRole,t.resource);}
        connect(list,&QListWidget::currentRowChanged,&dialog,[&](int row){if(row<0||row>=library.size())return;preview->setPixmap(QPixmap::fromImage(pictures[row]));description->setText(library[row].description);});
        connect(list,&QListWidget::itemDoubleClicked,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        list->setCurrentRow(0);
        if(dialog.exec()!=QDialog::Accepted||!list->currentItem())return false;
        QString why;const bool ok=newDesignFromTemplate(list->currentItem()->data(Qt::UserRole).toString(),&why);
        if(!ok&&!why.isEmpty())statusBar()->showMessage(why);
        return ok;
    }
    if(operation=="remove_fluid") {
        // Only an unused, non-ambient fluid can be removed; its angles and pair tensions go with it.
        const auto f=design.fluid(designSelection);if(!f){statusBar()->showMessage("Select a fluid to remove");return false;}
        if(f->ambient){statusBar()->showMessage("The ambient fluid cannot be removed");return false;}
        if(std::any_of(design.features.cbegin(),design.features.cend(),[&](const auto &x){return x.fluid==f->id&&(x.role==Fluid::Role::Liquid||x.role==Fluid::Role::Gas);})){statusBar()->showMessage(f->name+" is used by a feature");return false;}
        const auto id=f->id;auto after=design;after.fluids.removeIf([&](const auto &x){return x.id==id;});after.angles.removeIf([&](const auto &a){return a.fluid==id;});after.tensions.removeIf([&](const auto &t){return t.a==id||t.b==id;});
        for(auto &x:after.features)if(x.fluid==id)x.fluid.clear();designSelection.clear();applyDesignEdit(after,"Remove fluid");return true;
    }
    if(operation=="add_parameter") {
        auto after=design;QStringList names;for(const auto &p:design.parameters)names<<p.name;
        int n=int(design.parameters.size())+1;while(names.contains("parameter_"+QString::number(n)))++n;
        Fluid::DesignParameter parameter{Authoring::newAuthorId(),"parameter_"+QString::number(n),"1",false};after.parameters.append(parameter);
        designSelection=parameter.id;applyDesignEdit(after,"Add parameter");return true;
    }
    if(operation=="open"||operation=="save"||operation=="save_as") {
        const auto path=operation=="open"?QFileDialog::getOpenFileName(this,"Open design",designPath,"Fluid designs (*.evfd);;All files (*)"):
            operation=="save"&&!designPath.isEmpty()?designPath:QFileDialog::getSaveFileName(this,"Save design",designPath.isEmpty()?"design.evfd":designPath,"Fluid designs (*.evfd)");
        if(path.isEmpty())return false;
        QString why;const bool ok=operation=="open"?openDesign(path,&why):saveDesign(path,&why);
        if(!ok)statusBar()->showMessage(why);
        return ok;
    }
    if(operation.startsWith("create_")) {
        const int kind=operation.mid(7).toInt();if(kind<0||kind>10)return false;
        const auto scene=viewport->designScene();double extent=0;for(int i=0;i<3;++i)extent=qMax(extent,scene.high[i]-scene.low[i]);
        const double length=extent>0?Fluid::fromSI(Fluid::Quantity::Length,design.units.length,extent/4):Fluid::fromSI(Fluid::Quantity::Length,design.units.length,0.001);
        auto value=[&](double scale=1){return QString::number(length*scale,'g',17);};
        auto after=design;Fluid::Feature feature;feature.id=Authoring::newAuthorId();feature.kind=Fluid::FeatureKind(kind);feature.name=kinds[kind]+" "+QString::number(design.features.size()+1);
        feature.role=kind==4||kind==7||kind==8?Fluid::Role::Wall:kind==6?Fluid::Role::PinnedEdge:Fluid::Role::Liquid;
        for(const auto &f:design.fluids)if(!f.ambient){feature.fluid=f.id;break;}
        if(kind>=9){const Fluid::Sketch *sketch=nullptr;for(const auto &s:design.sketches)if(s.id==designSelection)sketch=&s;if(!sketch){statusBar()->showMessage("Select a finished sketch profile");return false;}feature.sketch=sketch->id;feature.distance=value();feature.dims={{"profile_index",QString::number(sketchProfileIndex)}};for(auto en:sketch->entities)if(en.construction&&en.kind==Fluid::EntityKind::Line){feature.axisEntity=en.id;break;}}
        else if(kind==0||kind==4||kind==8){feature.dims={{"width",value()},{"depth",value()},{kind==4?"thickness":"height",value(kind==4?0.1:1)}};if(kind==8)feature.dims["wall"]=value(0.1);}
        else {feature.dims={{"radius",value(0.5)}};if(kind==1||kind==5||kind==7)feature.dims["height"]=value();if(kind==3)feature.dims["contact_angle"]="90";if(kind==7)feature.dims["wall"]=value(0.1);}
        after.features<<feature;
        if(designMovingFace.hit&&designMovingFace.feature==designSelection) {
            QStringList errors;const auto solids=Fluid::evaluate(after,&errors);const Fluid::Face *moving=nullptr,*target=nullptr;
            for(const auto &s:solids)for(const auto &f:s.faces){if(f.feature==feature.id&&f.index==0)moving=&f;if(f.feature==designMovingFace.feature&&f.index==designMovingFace.face)target=&f;}
            if(moving&&target&&moving->surface.type==Fluid::SurfaceType::Plane&&target->surface.type==Fluid::SurfaceType::Plane) {
                Fluid::Vec3 centre{};for(auto p:target->loops[0].points)centre=centre+p;centre=centre*(1.0/target->loops[0].points.size());
                const auto placement=Fluid::placeOnFace(feature,*moving,*target,centre);auto &added=after.features.last();
                auto length=[&](double v){return QString::number(Fluid::fromSI(Fluid::Quantity::Length,design.units.length,v),'g',17);};
                added.origin={length(placement.origin.x),length(placement.origin.y),length(placement.origin.z)};
                added.rotationAxis={QString::number(placement.axis.x,'g',17),QString::number(placement.axis.y,'g',17),QString::number(placement.axis.z,'g',17)};added.rotationDegrees=QString::number(placement.degrees,'g',17);
            }
        }
        designMovingFace={};designSelection=feature.id;applyDesignEdit(after,"Create "+kinds[kind]);
        if(design.features.size()==1)viewport->fit();
        return true;
    }
    if(operation=="move"||operation=="rotate") {viewport->designRotate=operation=="rotate";viewport->update();return true;}
    if(operation=="place") {if(!design.feature(designSelection))return false;designPlaceStage=1;statusBar()->showMessage("Pick the moving feature face, then a target face");return true;}
    auto after=design;
    if(operation=="duplicate") {
        auto f=design.feature(designSelection);if(!f)return false;auto copy=*f;copy.id=Authoring::newAuthorId();copy.name+=" copy";after.features<<copy;
        for(const auto &a:design.angles)if(a.wall==f->id)after.angles.append({a.fluid,copy.id,a.degrees});
        designSelection=copy.id;
    } else if(operation=="delete") {
        after.parameters.removeIf([&](const auto &p){return p.id==designSelection;});
        after.features.removeIf([&](const auto &f){return f.id==designSelection;});after.angles.removeIf([&](const auto &a){return a.wall==designSelection;});
    } else if(operation=="suppress") {for(auto &f:after.features)if(f.id==designSelection)f.suppressed=!f.suppressed;}
    else if(operation=="preview_mesh") {designMeshPreview=true;renderDesign();return true;}
    else return false;
    applyDesignEdit(after,operation+" feature");return true;
}

bool Shell::saveDesign(const QString &path,QString *why)
{
    if(QFileInfo::exists(path)&&fileKind(path)!=FileKind::FluidDesign) {
        if(why)*why=QFileInfo(path).fileName()+" is "+fileKindName(fileKind(path))+". Nothing was written.";
        return false;
    }
    const auto bytes=design.serialize();QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit()){if(why)*why=file.errorString();return false;}
    designPath=QFileInfo(path).absoluteFilePath();designUndo.setClean();renderDesign();renderFiles();return true;
}
bool Shell::openDesign(const QString &path,QString *why)
{
    QFile file(path);if(!file.open(QIODevice::ReadOnly)||file.size()>8*1024*1024){if(why)*why="Cannot read design (limit 8 MiB): "+file.errorString();return false;}
    auto parsed=Fluid::FluidDesign::fromJson(QJsonDocument::fromJson(file.readAll()).object(),why);if(!parsed)return false;
    if(!designUndo.isClean()&&!askDiscard("The Design document has unsaved changes."))return false;
    design=*parsed;sketchEditing.clear();sketchPending.clear();sketchRefs.clear();designPath=QFileInfo(path).absoluteFilePath();designSelection.clear();designHidden.clear();designUndo.clear();designUndo.setClean();designMeshPreview=false;
    renderDesign();refreshDesignGhosts();viewport->fit();renderFiles();return true;
}

bool Shell::newDesignFromTemplate(const QString &resource,QString *why)
{
    auto loaded=Fluid::loadTemplate(resource,why);if(!loaded)return false;
    if(!designUndo.isClean()&&!askDiscard("The Design document has unsaved changes."))return false;
    if(!designDock)buildDesignWorkspace();
    if(!designMode)if(auto mode=findChild<QComboBox *>("workspaceMode"))mode->setCurrentIndex(2);
    // A template is a new, unsaved design: Save As names it before Apply.
    design=*loaded;sketchEditing.clear();sketchPending.clear();sketchRefs.clear();designPath.clear();designSelection.clear();designHidden.clear();designMeshPreview=false;designUndo.clear();designUndo.setClean();
    renderDesign();refreshDesignGhosts();viewport->fit();renderFiles();statusBar()->showMessage("New design from template "+design.name+"; save it before Apply");return true;
}

void Shell::renderDesignTools()
{
    auto tabs=findChild<QTabBar *>("designTabs");auto pages=findChild<QStackedWidget *>("designToolPages");if(!tabs||!pages)return;
    // Rebuild only the selected form. Retire names immediately so queued Qt
    // editingFinished signals and verification find the current controls.
    const int index=tabs->currentIndex();if(index<2)return;
    auto old=pages->widget(index);for(auto child:old->findChildren<QObject *>())QObject::disconnect(child,nullptr,this,nullptr);
    pages->removeWidget(old);old->hide();for(auto child:old->findChildren<QObject *>())child->setObjectName(QString());old->deleteLater();
    auto page=new QWidget;auto form=new QFormLayout(page);auto scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setMaximumHeight(280);scroll->setWidget(page);pages->insertWidget(index,scroll);pages->setCurrentIndex(index);
    auto text=[&](QString label,QString key,QString value,std::function<void(Fluid::FluidDesign &,QString)> setter,bool optional=false) {
        auto row=new QWidget;auto layout=new QHBoxLayout(row);layout->setContentsMargins(0,0,0,0);
        auto input=new QLineEdit(value);input->setObjectName("design_"+key);auto error=new QLabel;error->setWordWrap(true);layout->addWidget(input);layout->addWidget(error);form->addRow(label,row);
        auto validate=[this,input,error,optional]{QString why;if(!optional||!input->text().isEmpty())Fluid::Evaluator(design).value(input->text(),&why);error->setText(why);};
        connect(input,&QLineEdit::textChanged,this,[validate]{validate();});validate();
        connect(input,&QLineEdit::editingFinished,this,[this,input,key,setter]{auto after=design;setter(after,input->text());applyDesignEdit(after,"Edit "+key,fieldId(design.id,key));});
    };
    if(index==5){renderSketchTools(form);return;}
    if(index==6){form->addRow(buildFluidResults());return;}
    if(index==2) {
        auto tanks=new QComboBox;tanks->setObjectName("designFillTank");
        for(const auto &f:design.features)if(f.role==Fluid::Role::Wall&&!f.suppressed&&(f.kind==Fluid::FeatureKind::CylinderTank||f.kind==Fluid::FeatureKind::BoxTank))tanks->addItem(f.name,f.id);
        auto fluids=new QComboBox;fluids->setObjectName("designFillFluid");for(const auto &f:design.fluids)if(!f.ambient)fluids->addItem(f.name,f.id);
        auto height=new QLineEdit("0.5");height->setObjectName("designFillHeight");auto fraction=new QCheckBox("Fill fraction");fraction->setObjectName("designFillFraction");fraction->setChecked(true);
        auto fill=new QPushButton("Fill tank");fill->setObjectName("designFillTankButton");fill->setEnabled(tanks->count()>0);
        form->addRow("Tank",tanks);form->addRow("Fill fluid",fluids);form->addRow("Fill height ("+design.units.length+") / fraction",height);form->addRow(fraction);form->addRow(fill);
        connect(fill,&QPushButton::clicked,this,[this]{runDesignAction("design.fill_tank");});
        if(const auto selected=design.feature(designSelection)) {
            auto role=new QComboBox;role->setObjectName("designFluid_role");role->addItems(roles);role->setCurrentIndex(int(selected->role));form->addRow("Selected role",role);
            const auto id=selected->id;connect(role,&QComboBox::activated,this,[this,id](int i){auto d=design;for(auto &f:d.features)if(f.id==id)f.role=Fluid::Role(i);applyDesignEdit(d,"Set role");});
            if(selected->role==Fluid::Role::Gas){auto gas=new QComboBox;gas->setObjectName("designGasModel");gas->addItem("Fixed volume","fixed_volume");gas->addItem("Ideal gas","ideal_gas");gas->setCurrentIndex(selected->gasModel=="ideal_gas"?1:0);form->addRow("Bubble model",gas);
                connect(gas,&QComboBox::activated,this,[this,id,gas]{auto after=design;for(auto &f:after.features)if(f.id==id)f.gasModel=gas->currentData().toString();applyDesignEdit(after,"Set gas model");});
                text("Ambient pressure ("+design.units.pressure+")","ambientPressure",selected->dims.value("ambient_pressure",QString::number(Fluid::fromSI(Fluid::Quantity::Pressure,design.units.pressure,101325),'g',17)),[id](auto &d,QString v){for(auto &f:d.features)if(f.id==id)f.dims["ambient_pressure"]=v;});
            }
        }
        auto table=new QTableWidget(int(design.fluids.size()),4);table->setObjectName("designFluids");
        table->setHorizontalHeaderLabels({"Name","Tension ("+design.units.tension+")","Density ("+design.units.density+")","Source"});
        for(int row=0;row<design.fluids.size();++row){const auto &f=design.fluids[row];const QStringList values={f.name,f.tension,f.density,f.source};
            for(int col=0;col<4;++col){auto item=new QTableWidgetItem(values[col]);if(col==3)item->setFlags(item->flags()&~Qt::ItemIsEditable);table->setItem(row,col,item);}}
        table->setMaximumHeight(120);form->addRow(table);
        connect(table,&QTableWidget::cellChanged,this,[this,table](int row,int col){if(row>=design.fluids.size()||col==3)return;auto after=design;auto &f=after.fluids[row];const auto v=table->item(row,col)->text();if(col==0)f.name=v;else if(col==1)f.tension=v;else f.density=v;applyDesignEdit(after,"Edit fluid",fieldId(f.id,QString::number(col)));});
        auto library=new QComboBox;library->setObjectName("designFluidLibrary");for(const auto &f:Fluid::library())library->addItem(f.name);
        auto add=new QPushButton("Add from library");add->setObjectName("designAddLibraryFluid");auto custom=new QPushButton("Add custom fluid");custom->setObjectName("designAddCustomFluid");
        auto removeFluid=new QPushButton("Remove fluid");removeFluid->setObjectName("designRemoveFluid");
        auto row=new QWidget;auto layout=new QHBoxLayout(row);layout->setContentsMargins(0,0,0,0);layout->addWidget(library);layout->addWidget(add);layout->addWidget(custom);layout->addWidget(removeFluid);form->addRow(row);
        // Only an unused, non-ambient fluid can be removed; its angles and pair tensions go with it.
        connect(removeFluid,&QPushButton::clicked,this,[this,table]{const int row=table->currentRow();if(row<0||row>=design.fluids.size())return;designSelection=design.fluids[row].id;runDesignAction("design.remove_fluid");});
        form->addRow(new QLabel("Reference value; verify for your material"));
        connect(add,&QPushButton::clicked,this,[this,library]{auto values=Fluid::library();if(library->currentIndex()<0)return;auto f=values[library->currentIndex()];auto d=design;
            d.fluids.append({Authoring::newAuthorId(),f.name,QString::number(Fluid::fromSI(Fluid::Quantity::Tension,d.units.tension,f.tension),'g',17),QString::number(Fluid::fromSI(Fluid::Quantity::Density,d.units.density,f.density),'g',17),f.source,false});applyDesignEdit(d,"Add library fluid");});
        connect(custom,&QPushButton::clicked,this,[this]{auto d=design;d.fluids.append({Authoring::newAuthorId(),"Custom",QString::number(Fluid::fromSI(Fluid::Quantity::Tension,d.units.tension,0.07275),'g',17),QString::number(Fluid::fromSI(Fluid::Quantity::Density,d.units.density,998.21),'g',17),"User supplied",false});applyDesignEdit(d,"Add custom fluid");});
        for(int i=0;i<design.fluids.size();++i)for(int j=i+1;j<design.fluids.size();++j)if(!design.fluids[i].ambient&&!design.fluids[j].ambient) {
            const auto a=design.fluids[i].id,b=design.fluids[j].id;QString tension;for(auto t:design.tensions)if((t.a==a&&t.b==b)||(t.a==b&&t.b==a))tension=t.tension;
            text(design.fluids[i].name+" / "+design.fluids[j].name+" ("+design.units.tension+")","interface_"+a+"_"+b,tension,[a,b](auto &d,QString v){for(auto &t:d.tensions)if((t.a==a&&t.b==b)||(t.a==b&&t.b==a)){t.tension=v;return;}d.tensions.append({a,b,v});},true);
        }
        for(const auto &wall:design.features)if(wall.role==Fluid::Role::Wall)for(const auto &liquid:design.fluids)if(!liquid.ambient) {
            const auto wid=wall.id,fid=liquid.id;QString theta="90";for(const auto &a:design.angles)if(a.wall==wid&&a.fluid==fid)theta=a.degrees;
            text(liquid.name+" / "+wall.name+" (deg)","theta_"+wid+"_"+fid,theta,[wid,fid](auto &d,QString v){for(auto &a:d.angles)if(a.wall==wid&&a.fluid==fid){a.degrees=v;return;}d.angles.append({fid,wid,v});});
        }
        auto gravity=new QCheckBox("Gravity enabled");gravity->setObjectName("designGravity");gravity->setChecked(design.gravity.enabled);form->addRow(gravity);
        connect(gravity,&QCheckBox::toggled,this,[this](bool on){auto d=design;d.gravity.enabled=on;applyDesignEdit(d,"Set gravity");});
        text("Gravity (m/s^2)","gravityMagnitude",design.gravity.magnitude,[](auto &d,QString v){d.gravity.magnitude=v;});
        auto direction=new QComboBox;direction->setObjectName("designGravityPreset");direction->addItems({"-Z","+Z","-Y","Custom"});
        const auto g=design.gravity.direction;direction->setCurrentIndex(g.x=="0"&&g.y=="0"&&g.z=="-1"?0:g.x=="0"&&g.y=="0"&&g.z=="1"?1:g.x=="0"&&g.y=="-1"&&g.z=="0"?2:3);
        form->addRow("Direction",direction);connect(direction,&QComboBox::activated,this,[this](int i){auto d=design;if(i==3)return;d.gravity.direction=i==0?Fluid::Vec3Expr{"0","0","-1"}:i==1?Fluid::Vec3Expr{"0","0","1"}:Fluid::Vec3Expr{"0","-1","0"};applyDesignEdit(d,"Set gravity direction");});
        text("gx","gx",g.x,[](auto &d,QString v){d.gravity.direction.x=v;});text("gy","gy",g.y,[](auto &d,QString v){d.gravity.direction.y=v;});text("gz","gz",g.z,[](auto &d,QString v){d.gravity.direction.z=v;});
        Fluid::Evaluator e(design);QString why;QStringList diagnostics;const auto solids=Fluid::evaluate(design,&diagnostics);double volume=0;
        for(const auto &s:solids)if(s.role==Fluid::Role::Liquid)volume+=s.volume;
        const Fluid::FluidSpec *liquid=nullptr;for(const auto &s:solids)if(s.role==Fluid::Role::Liquid){liquid=design.fluid(design.feature(s.feature)->fluid);break;}
        if(!liquid)for(const auto &f:design.fluids)if(!f.ambient){liquid=&f;break;}
        auto numeric=[&](QString s){return e.value(s,&why).value_or(NAN);};
        if(liquid&&design.ambient()) {
            const double sigma=Fluid::toSI(Fluid::Quantity::Tension,design.units.tension,numeric(liquid->tension));
            const double rho=Fluid::toSI(Fluid::Quantity::Density,design.units.density,numeric(liquid->density)),ambient=Fluid::toSI(Fluid::Quantity::Density,design.units.density,numeric(design.ambient()->density)),acceleration=numeric(design.gravity.magnitude);
            const auto scales=Fluid::scales(sigma,rho,ambient,acceleration,design.gravity.enabled,volume);
            QStringList summary;summary<<QString("sigma0: %1 N/m; L0: %2 m; Capillary length: %3 m").arg(scales.sigma0,0,'g',17).arg(scales.L0,0,'g',17).arg(std::sqrt(sigma/(std::fabs(rho-ambient)*acceleration)),0,'g',17);
            for(const auto &f:design.fluids)if(!f.ambient) {
                const double dr=Fluid::toSI(Fluid::Quantity::Density,design.units.density,numeric(f.density))-ambient;
                const double b=Fluid::bond(dr,design.gravity.enabled?acceleration:0,scales.L0,Fluid::toSI(Fluid::Quantity::Tension,design.units.tension,numeric(f.tension)));
                const double geometric=Fluid::bond(dr,design.gravity.enabled?acceleration:0,std::cbrt(volume),Fluid::toSI(Fluid::Quantity::Tension,design.units.tension,numeric(f.tension)));
                summary<<QString("%1 Bond (L0): %2; Geometry Bond (cube root of liquid volume): %3").arg(f.name).arg(b,0,'g',17).arg(geometric,0,'g',17);
                if(volume>0)summary<<Fluid::bondWarnings(geometric);
            }
            auto live=new QLabel(summary.join('\n'));live->setObjectName("designScales");live->setProperty("bond",Fluid::bond(rho-ambient,scales.g,scales.L0,scales.sigma0));live->setWordWrap(true);form->addRow(live);
        }
    } else {
        text("Target edge length ("+design.units.length+")","meshLength",design.mesh.targetLength,[](auto &d,QString v){d.mesh.targetLength=v;});
        if(const auto f=design.feature(designSelection)){const auto id=f->id;text("Feature override","meshOverride",f->meshLength,[id](auto &d,QString v){for(auto &f:d.features)if(f.id==id)f.meshLength=v;},true);}
        auto order=new QComboBox;order->setObjectName("designMeshOrder");order->addItems({"linear","quadratic","lagrange"});order->setCurrentText(design.mesh.order);form->addRow("Element order",order);
        connect(order,&QComboBox::activated,this,[this,order](int){auto d=design;d.mesh.order=order->currentText();applyDesignEdit(d,"Set mesh order");});
        auto preview=new QPushButton("Preview mesh");preview->setObjectName("designPreviewMesh");form->addRow(preview);connect(preview,&QPushButton::clicked,this,[this]{runDesignAction("design.preview_mesh");});
        auto diagnostics=new QLabel;diagnostics->setObjectName("designMeshDiagnostics");diagnostics->setWordWrap(true);form->addRow(diagnostics);
    }
    if(tabs->currentIndex()==4) {
        const QStringList ids={"generate","preview","apply","solve","stop","detach"},titles={"Generate","Preview","Apply","Solve","Stop","Detach to element editor"};
        for(int i=0;i<ids.size();++i){auto button=new QPushButton(titles[i]);button->setObjectName("designStudy_"+ids[i]);form->addRow(button);const auto id=ids[i];connect(button,&QPushButton::clicked,this,[this,id]{runDesignAction("design.study_"+id);});}
        auto status=new QLabel(studyStatus);status->setWordWrap(true);status->setObjectName("designStudyStatus");form->addRow(status);
        // Study settings (design section 5) are part of the document and its Undo.
        auto setting=[&](QString label,QString key,QString value,std::function<bool(Fluid::FluidDesign &,QString)> setter) {
            auto input=new QLineEdit(value);input->setObjectName("design_"+key);form->addRow(label,input);
            connect(input,&QLineEdit::editingFinished,this,[this,input,key,setter]{auto after=design;if(!setter(after,input->text().trimmed())){statusBar()->showMessage("Invalid "+key);renderDesignTools();return;}applyDesignEdit(after,"Edit "+key,fieldId(design.id,key));});
        };
        setting("Refinements (0-8)","studyRefinements",QString::number(design.study.refinements),[](auto &d,QString v){bool ok;const int n=v.toInt(&ok);if(!ok||n<0||n>8)return false;d.study.refinements=n;return true;});
        setting("Iterations per stage","studyIterations",QString::number(design.study.iterations),[](auto &d,QString v){bool ok;const int n=v.toInt(&ok);if(!ok||n<=0)return false;d.study.iterations=n;return true;});
        setting("Convergence tolerance","studyTolerance",design.study.tolerance,[](auto &d,QString v){bool ok;const double t=v.toDouble(&ok);if(!ok||!(t>0))return false;d.study.tolerance=v;return true;});
    }
    if(designMeshPreview && designMode) {
        const auto generated=Fluid::generate(design);auto scene=viewport->designScene();scene.meshLines.clear();scene.contactLines.clear();scene.meshTriangles.clear();
        QStringList errors=generated.errors+generated.warnings;
        if(generated.errors.isEmpty()) {
            QMap<Fluid::Id,Fluid::Vec3> vertices;
            for(const auto &v:generated.model.vertices){auto coordinates=generated.model.vertexPosition(v);double values[3];for(int k=0;k<3;++k)values[k]=generated.model.advisoryValue(coordinates.value(k)).value_or(0)*generated.scales.L0;vertices[v.authorId]={values[0],values[1],values[2]};}
            for(const auto &edge:generated.model.edges) {const auto a=vertices.value(edge.tail),b=vertices.value(edge.head);std::array<float,6> line={float(a.x),float(a.y),float(a.z),float(b.x),float(b.y),float(b.z)};
                scene.meshLines<<line;
                // One-sided guard constraints cover the free mesh as well.
                // Only two-sided contact constraints belong to the contact line.
                bool contact=false;for(const auto &id:edge.properties.constraints)if(const auto c=generated.model.constraint(id))contact|=!c->nonnegative&&!c->nonpositive;
                if(contact)scene.contactLines<<line;
            }
            QMap<Fluid::Id,Authoring::Edge> edges;for(const auto &edge:generated.model.edges)edges[edge.authorId]=edge;
            const auto color=Theme::tokens(Theme::current()).accent;
            for(const auto &facet:generated.model.facets)if(facet.boundary.size()==3) {
                Fluid::DesignTriangle t{};Fluid::Vec3 points[3];
                for(int i=0;i<3;++i){const auto ref=facet.boundary[i];const auto edge=edges.value(ref.target);points[i]=vertices.value(ref.reversed?edge.head:edge.tail);t.p[i][0]=float(points[i].x);t.p[i][1]=float(points[i].y);t.p[i][2]=float(points[i].z);}
                const auto n=Fluid::unit(Fluid::cross(points[1]-points[0],points[2]-points[0]));t.n[0]=float(n.x);t.n[1]=float(n.y);t.n[2]=float(n.z);
                t.rgba[0]=float(color.redF());t.rgba[1]=float(color.greenF());t.rgba[2]=float(color.blueF());t.rgba[3]=0.15f;scene.meshTriangles<<t;
            }
        }
        viewport->setDesignScene(scene);if(auto label=findChild<QLabel *>("designMeshDiagnostics"))label->setText(errors.join('\n'));
    }
}


bool Shell::generateDesignStudy()
{
    generatedStudy=Fluid::generate(design);generatedDesignHash=design.sha256Hex();
    studyStatus=(generatedStudy->errors+generatedStudy->warnings).join("\n");
    const bool ok=generatedStudy->errors.isEmpty();
    if(ok){studyStatus="Generated. Preview validates in a disposable engine; Apply loads explicitly.";designMeshPreview=true;}
    renderDesignTools();return ok;
}

void Shell::previewDesignStudy(bool apply)
{
    if(studyValidation||!engine)return;
    if(apply&&designPath.isEmpty()){studyStatus="Save the design as .evfd before Apply.";renderDesignTools();return;}
    if(!generatedStudy||generatedDesignHash!=design.sha256Hex())if(!generateDesignStudy())return;
    const auto source=Fluid::emitDatafile(*generatedStudy),hash=design.sha256Hex().toUtf8();
    const auto path=designPath;
    auto validation=new Authoring::DisposableValidation(this);studyValidation=validation;
    validation->completed=[this,validation,apply,source,hash,path](const Authoring::ValidationResult &result){
        studyValidation=nullptr;
        if(!result.accepted)studyStatus="Preview rejected: "+result.failure;
        else if(!apply)studyStatus="Preview accepted. Active simulation unchanged.";
        else if(design.sha256Hex().toUtf8()!=hash||designPath!=path)studyStatus="Design changed during validation; Generate and Apply again.";
        else {
            bool inward=false;for(const auto &v:result.state.value("bodies").toArray()){auto b=v.toObject();inward|=b.value("volume").toString().toDouble()*b.value("target_volume").toString().toDouble()<0;}
            const auto target=QFileInfo(path).dir().filePath(QFileInfo(path).completeBaseName()+".generated.fe");
            if(inward)studyStatus="Apply refused: generated facets face inward.";
            else if(QFileInfo::exists(target)&&fileKind(target)!=FileKind::Datafile)studyStatus="Apply refused: generated path contains another file kind.";
            else if(!engine->ready||engine->busy()||!engine->inputContext().isEmpty())studyStatus="Apply waits for a ready engine boundary.";
            else {QSaveFile file(target);const bool written=file.open(QIODevice::WriteOnly)&&file.write(source)==source.size()&&file.commit();
                if(written&&applyValidatedSource(target,source)){loadedDesignPath=path;loadedDesignHash=QString::fromUtf8(hash);studyStatus="Applied generated model. Solve runs the Program document.";}
                else studyStatus="Apply could not write or load the generated file.";
            }
        }
        validation->deleteLater();renderDesignTools();
    };
    studyStatus=apply?"Validating before Apply...":"Validating in a disposable engine...";renderDesignTools();
    validation->startDatafile(source,engine->executablePath(),engine->workingDirectory());
}

bool Shell::solveDesignStudy()
{
    refreshDesignGhosts();
    if(!generatedStudy||generatedDesignHash!=design.sha256Hex()||loadedDesignHash!=generatedDesignHash||loadedDesignGeneration!=engine->stateGeneration){studyStatus="Apply this design before Solve.";renderDesignTools();return false;}
    if(programPanel->keepUnsavedProgram("the generated solve program"))return false;
    auto program=generatedStudy->program;
    Authoring::Statement run;run.authorId=Authoring::newAuthorId();run.kind=Authoring::Statement::Kind::Action;run.actionId="fluid.solve";program.statements.append(run);
    QString why;bool ok=programPanel->editor.load(program.serialize(),&why);
    if(ok){programPanel->checkModel->setCurrentIndex(0);programPanel->refresh();ok=programPanel->runProgram(&why);}
    studyStatus=ok?"Solve submitted through Program; Stop requests safe cancellation.":"Solve refused: "+why;renderDesignTools();return ok;
}

bool Shell::detachDesignStudy()
{
    if(!generatedStudy||generatedDesignHash!=design.sha256Hex())if(!generateDesignStudy())return false;
    if(authorDocument->isDirty()&&!askDiscard("The Author document has unsaved changes."))return false;
    QString why;const bool ok=authorDocument->openSource(Fluid::emitDatafile(*generatedStudy),{},&why);
    if(!ok){studyStatus=why;renderDesignTools();return false;}
    loadedDesignHash.clear();loadedDesignPath.clear();loadedDesignGeneration=0;
    ghostCandidatePath.clear();ghostCandidateGeneration=0;viewport->setGhostScene({});
    renderAuthor();if(auto mode=findChild<QComboBox *>("workspaceMode"))mode->setCurrentIndex(1);return true;
}

void Shell::refreshDesignGhosts()
{
    if(!engine||!engine->haveState||!engine->stateValues.value("model_present").toBool()) {loadedDesignHash.clear();loadedDesignGeneration=0;viewport->setGhostScene({});return;}
    if(loadedDesignGeneration!=engine->stateGeneration) {
        loadedDesignHash.clear();loadedDesignGeneration=0;
        QFile file(ghostCandidateGeneration==engine->stateGeneration?ghostCandidatePath:QString());
        if(file.open(QIODevice::ReadOnly)) {
            const auto line=QString::fromUtf8(file.readLine(256)).trimmed();
            if(line=="// evolver-fluid-design "+design.id+" sha256 "+design.sha256Hex()) {loadedDesignHash=design.sha256Hex();loadedDesignPath=designPath;loadedDesignGeneration=engine->stateGeneration;}
        }
    }
    if(loadedDesignHash!=design.sha256Hex()||loadedDesignGeneration!=engine->stateGeneration){viewport->setGhostScene({});return;}
    if(!generatedStudy||generatedDesignHash!=loadedDesignHash){generatedStudy=Fluid::generate(design);generatedDesignHash=design.sha256Hex();}
    if(!generatedStudy->errors.isEmpty())return;
    QStringList errors;auto solids=Fluid::evaluate(design,&errors);solids.removeIf([](const Fluid::Solid &s){return s.role!=Fluid::Role::Wall;});
    const double scale=1/generatedStudy->scales.L0;
    for(auto &solid:solids){
        Fluid::Vec3 offset{};for(const auto &wall:generatedStudy->reportWalls)if(wall.face.feature==solid.feature&&!wall.offset.isEmpty())for(auto v:engine->stateValues.value("parameters").toArray()){auto p=v.toObject();if(p["name"].toString()==wall.offset)offset=wall.offsetDirection*p["value"].toString().toDouble()*generatedStudy->scales.L0;}
        for(auto &face:solid.faces){face.surface.point=face.surface.point+offset;for(auto &loop:face.loops)for(auto &p:loop.points)p=p+offset;}
        solid.role=Fluid::Role::Ghost;for(auto &face:solid.faces){face.surface.point=face.surface.point*scale;face.surface.radius*=scale;for(auto &loop:face.loops)for(auto &p:loop.points)p=p*scale;}}
    auto ghost=Fluid::tessellate(solids,Theme::tokens(Theme::current()),{},{});ghost.lines.clear();ghost.pickEdges.clear();viewport->setGhostScene(ghost);
}

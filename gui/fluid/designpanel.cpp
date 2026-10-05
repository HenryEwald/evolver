#include "../shell.h"
#include "designcommands.h"
#include "evaluator.h"
#include "designscene.h"
#include "../theme.h"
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
int fieldId(const QString &id,const QString &field) { return int(qHash(id+"/"+field)&0x7fffffff); }
}

void Shell::applyDesignEdit(const Fluid::FluidDesign &after,const QString &what,int mergeId)
{
    if(after.serialize()==design.serialize()) return;
    designUndo.push(new SetDesignCommand(design,design,after,what,[this]{renderDesign();},mergeId));
}

void Shell::buildDesignWorkspace()
{
    if(designDock) return;
    auto tree=new DesignTree; tree->setObjectName("designTree"); tree->setHeaderHidden(true);
    tree->setDragDropMode(QAbstractItemView::InternalMove);
    tree->setContextMenuPolicy(Qt::CustomContextMenu);
    designDock=new QDockWidget("Browser",this); designDock->setObjectName("designBrowser");
    designDock->setWidget(tree); addDockWidget(Qt::LeftDockWidgetArea,designDock);
    auto scroll=new QScrollArea; scroll->setWidgetResizable(true);
    propertiesDock=new QDockWidget("Properties",this); propertiesDock->setObjectName("designProperties");
    propertiesDock->setWidget(scroll); addDockWidget(Qt::RightDockWidgetArea,propertiesDock);
    connect(tree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *item) {
        designSelection=item?item->data(0,Qt::UserRole).toString():QString(); renderDesign();
    });
    connect(tree,&QTreeWidget::itemChanged,this,[this](QTreeWidgetItem *item) {
        const auto id=item->data(0,Qt::UserRole).toString(); if(!design.feature(id)) return;
        if(item->checkState(0)==Qt::Checked) designHidden.remove(id); else designHidden.insert(id);
        renderDesign();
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
        applyDesignEdit(after,"Reorder features");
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
}

void Shell::setDesignMode(bool on)
{
    if(on && !designDock) buildDesignWorkspace();
    if(!designDock || designMode==on) return;
    designMode=on;
    viewport->setCameraMode(on?CameraMode::Local:CameraMode::Engine);
    // Preserve the user's dock layout while the design owns the centre view.
    for(auto dock:findChildren<QDockWidget *>()) {
        if(dock==designDock || dock==propertiesDock) continue;
        if(on) {dock->setProperty("beforeDesignVisible",dock->isVisible());dock->hide();}
        else if(dock->property("beforeDesignVisible").toBool()) dock->show();
    }
    designDock->setVisible(on); propertiesDock->setVisible(on);
    for(auto shortcut:findChildren<QShortcut *>()) {
        if(shortcut->objectName().startsWith("design")) shortcut->setEnabled(on);
        if(shortcut->objectName().startsWith("author")) shortcut->setEnabled(!on);
    }
    for(auto name:{"designUndo","designRedo"}) if(auto a=findChild<QAction *>(name)) a->setVisible(on);
    if(on) {renderDesign();viewport->fit();}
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
    for(const auto &s:design.sketches) add(2,"Sketch",s.id);
    for(const auto &f:design.features) {
        auto item=add(3,f.name+(f.suppressed?" (suppressed)":""),f.id);
        item->setIcon(0,Theme::icon(icons[int(f.role)])); item->setCheckState(0,designHidden.contains(f.id)?Qt::Unchecked:Qt::Checked);
    }
    tree->expandAll(); tree->blockSignals(false);
    auto scroll=static_cast<QScrollArea *>(propertiesDock->widget());
    auto old=scroll->takeWidget(); if(old) old->deleteLater();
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
        for(auto it=f->dims.cbegin();it!=f->dims.cend();++it) {
            const auto key=it.key(); text(key,"dim_"+key,it.value(),[selected,key](auto &d,const auto &v){for(auto &x:d.features)if(x.id==selected)x.dims[key]=v;});
        }
        for(const auto key:QStringList{"origin_x","origin_y","origin_z","axis_x","axis_y","axis_z","angle","mesh"}) {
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
        for(const auto key:QStringList{"name","tension","density"}) text(key,key,key=="name"?f->name:key=="tension"?f->tension:f->density,
            [selected,key](auto &d,const auto &v){for(auto &x:d.fluids)if(x.id==selected){if(key=="name")x.name=v;else if(key=="tension")x.tension=v;else x.density=v;}},key!="name");
        form->addRow("Source",new QLabel(f->source));
    } else for(const auto &p:design.parameters) if(p.id==selected) {
        text("Name","name",p.name,[selected](auto &d,const auto &v){for(auto &x:d.parameters)if(x.id==selected)x.name=v;},false);
        text("Expression","expression",p.expression,[selected](auto &d,const auto &v){for(auto &x:d.parameters)if(x.id==selected)x.expression=v;});
    }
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
    }
}

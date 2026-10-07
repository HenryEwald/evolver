#include "../shell.h"
#include "profiles.h"
#include "sketchsolver.h"
#include "units.h"
#include "vecmath.h"
#include <QAction>
#include <QLineF>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QStatusBar>
#include <QTabBar>
#include <QTimer>
#include <QToolBar>

namespace {
Fluid::Sketch *selected(Fluid::FluidDesign &d,const Fluid::Id &id){for(auto &s:d.sketches)if(s.id==id)return &s;return nullptr;}
Fluid::PlaneFrame sketchFrame(const Fluid::FluidDesign &d,const Fluid::Sketch &s,QString *error){
    return Fluid::sketchPlaneFrame(d,s,error).value_or(Fluid::PlaneFrame{});
}
int nextPoint(const Fluid::Sketch &s){int id=0;for(auto p:s.points)id=qMax(id,p.id+1);return id;}
int nextEntity(const Fluid::Sketch &s){int id=0;for(auto p:s.entities)id=qMax(id,p.id+1);return id;}
int nextConstraint(const Fluid::Sketch &s){int id=0;for(auto p:s.constraints)id=qMax(id,p.id+1);return id;}
}
void Shell::renderSketchTools(QFormLayout *form) {
    auto plane=new QComboBox;plane->setObjectName("sketchPlane");plane->addItems({"XY","XZ","YZ","Picked planar face"});form->addRow("Plane",plane);
    auto offset=new QLineEdit("0");offset->setObjectName("sketchOffset");form->addRow("Offset expression",offset);
    auto add=new QPushButton("New sketch");add->setObjectName("sketchNew");form->addRow(add);
    connect(add,&QPushButton::clicked,this,[this]{runDesignAction("design.sketch_new");});
    auto sketch=selected(design,designSelection);
    auto edit=new QPushButton(sketchEditing.isEmpty()?"Edit selected sketch":"Finish sketch");edit->setObjectName("sketchFinish");form->addRow(edit);
    connect(edit,&QPushButton::clicked,this,[this]{runDesignAction(sketchEditing.isEmpty()?"design.sketch_edit":"design.sketch_finish");});
    auto bar=new QToolBar;form->addRow(bar);
    for(QString tool:{"Select","Line","Arc","Circle","Rectangle","Polyline"}){auto a=bar->addAction(tool);a->setObjectName("sketchTool_"+tool);a->setCheckable(true);a->setChecked(sketchTool==tool);connect(a,&QAction::triggered,this,[this,tool]{runDesignAction("design.sketch_tool_"+tool.toLower());});bar->widgetForAction(a)->setObjectName(a->objectName()+"Button");}
    auto construction=new QCheckBox("Construction geometry (axis)");construction->setObjectName("sketchConstruction");construction->setChecked(sketchConstruction);form->addRow(construction);connect(construction,&QCheckBox::toggled,this,[this](bool on){sketchConstruction=on;});
    auto kind=new QComboBox;kind->setObjectName("sketchConstraintKind");for(int i=0;i<=int(Fluid::ConstraintKind::Angle);++i)kind->addItem(Fluid::constraintName(Fluid::ConstraintKind(i)),i);kind->setCurrentIndex(sketchConstraintKind);form->addRow("Constraint / dimension",kind);
    connect(kind,&QComboBox::activated,this,[this](int i){sketchConstraintKind=i;sketchRefs.clear();renderDesign();});
    auto refs=new QLineEdit;refs->setObjectName("sketchRefs");QStringList ids;for(int id:sketchRefs)ids<<QString::number(id);refs->setText(ids.join(','));refs->setPlaceholderText("Click references in Select, or enter IDs");form->addRow("References",refs);
    auto expression=new QLineEdit(sketchDimension);expression->setObjectName("sketchDimension");expression->setPlaceholderText("Expression; Fixed x,y; Tangent + / - / internal");form->addRow("Dimension expression",expression);connect(expression,&QLineEdit::textChanged,this,[this](QString s){sketchDimension=s;});
    auto constraint=new QPushButton("Add constraint / dimension");constraint->setObjectName("sketchAddConstraint");form->addRow(constraint);connect(constraint,&QPushButton::clicked,this,[this]{runDesignAction("design.sketch_constraint");});
    if(sketch){auto solved=*sketch;auto result=Fluid::solve(solved,Fluid::Evaluator(design));QStringList errors;auto loops=Fluid::profiles(solved,&errors);auto profile=new QComboBox;profile->setObjectName("sketchProfile");for(int i=0;i<loops.size();++i)profile->addItem(QString("Profile %1 (%2 holes)").arg(i+1).arg(loops[i].holes.size()),i);profile->setCurrentIndex(qMin(sketchProfileIndex,int(loops.size())-1));form->addRow("Sweep profile",profile);connect(profile,&QComboBox::activated,this,[this](int i){sketchProfileIndex=i;});
        auto status=new QLabel(Fluid::sketchStatusName(result.status)+QString("; %1 free degrees of freedom").arg(result.freedoms));status->setObjectName("sketchStatus");status->setWordWrap(true);form->addRow(status);
        auto list=new QListWidget;list->setObjectName("sketchConstraints");list->setMaximumHeight(85);for(auto c:sketch->constraints){auto item=new QListWidgetItem(QString("%1: %2 %3").arg(c.id).arg(Fluid::constraintName(c.kind),c.expression),list);item->setData(Qt::UserRole,c.id);if(result.conflicting.contains(c.id))item->setForeground(QColor("#ff4545"));}
        form->addRow(list);auto remove=new QPushButton("Delete selected constraint");remove->setObjectName("sketchDeleteConstraint");form->addRow(remove);connect(remove,&QPushButton::clicked,this,[this]{runDesignAction("design.sketch_delete_constraint");});
    }
    auto help=new QLabel("Arc: centre, start, end (counterclockwise). Polyline: click its first point to close. Select references in the constraint's order; point references for distances and Fixed, entity references for H/V, radius and angles. Blue: free; white: fully constrained; red: conflict. Snaps: points and midpoints within 8 pixels, then the 0.1-unit grid.");help->setWordWrap(true);form->addRow(help);
}
bool Shell::runSketchAction(const QString &id) {
    using namespace Fluid;
    if(id=="design.sketch_new"){
        auto plane=findChild<QComboBox *>("sketchPlane");auto offset=findChild<QLineEdit *>("sketchOffset");if(!plane||!offset)return false;
        Sketch s;s.id=Authoring::newAuthorId();s.name="Sketch "+QString::number(design.sketches.size()+1);s.plane=SketchPlane(plane->currentIndex());s.offset=offset->text();
        if(s.plane==SketchPlane::Face){s.faceFeature=designMovingFace.feature;s.faceIndex=designMovingFace.face;}
        QString why;auto fr=sketchFrame(design,s,&why);if(!why.isEmpty()){statusBar()->showMessage(why);return false;}
        auto after=design;after.sketches.append(s);designSelection=sketchEditing=s.id;sketchPending.clear();sketchRefs.clear();sketchTool="Select";sketchConstruction=false;sketchProfileIndex=0;applyDesignEdit(after,"New sketch");
        // Empty Design needs a useful local modelling scale before its first line.
        if(design.features.isEmpty()){auto parts=viewport->camera.decompose();parts.scale=Fluid::fromSI(Quantity::Length,design.units.length,1)*0.5;for(int i=0;i<3;++i)parts.translation[i]=0;viewport->camera.compose(parts);}
        const double n[]={fr.n.x,fr.n.y,fr.n.z};viewport->standardView(n);return true;
    }
    if(id=="design.sketch_edit"){auto s=selected(design,designSelection);if(!s)return false;sketchEditing=s->id;sketchPending.clear();sketchRefs.clear();QString why;auto fr=sketchFrame(design,*s,&why);if(!why.isEmpty())return false;renderDesign();const double n[]={fr.n.x,fr.n.y,fr.n.z};viewport->standardView(n);return true;}
    if(id=="design.sketch_finish"){sketchEditing.clear();sketchPending.clear();sketchRefs.clear();viewport->sketchOverlay.reset();renderDesign();return true;}
    if(id.startsWith("design.sketch_tool_")){sketchTool=id.mid(19);sketchTool[0]=sketchTool[0].toUpper();sketchPending.clear();sketchRefs.clear();renderDesign();return true;}
    auto after=design;auto s=selected(after,designSelection);if(!s)return false;
    if(id=="design.sketch_constraint"){
        auto input=findChild<QLineEdit *>("sketchRefs");if(!input)return false;QVector<int> refs;for(auto text:input->text().split(',',Qt::SkipEmptyParts)){bool ok=false;int n=text.trimmed().toInt(&ok);if(!ok||n<0)return false;refs<<n;}
        const auto kind=ConstraintKind(sketchConstraintKind);QString expression=sketchDimension;
        if(kind==ConstraintKind::Fixed&&expression.isEmpty()&&refs.size()==1)for(auto p:s->points)if(p.id==refs[0])expression=QString::number(p.x,'g',17)+","+QString::number(p.y,'g',17);
        s->constraints.append({nextConstraint(*s),kind,refs,expression});QString why;if(!Sketch::fromJson(s->toJson(),&why)){statusBar()->showMessage(why);return false;}
        solve(*s,Evaluator(after));sketchRefs.clear();applyDesignEdit(after,"Sketch "+constraintName(kind));return true;
    }
    if(id=="design.sketch_delete_constraint"){auto list=findChild<QListWidget *>("sketchConstraints");if(!list||!list->currentItem())return false;int id=list->currentItem()->data(Qt::UserRole).toInt();s->constraints.removeIf([&](auto c){return c.id==id;});solve(*s,Evaluator(after));applyDesignEdit(after,"Delete sketch constraint");return true;}
    return false;
}
void Shell::renderSketchOverlay() {
    using namespace Fluid;
    auto s=selected(design,sketchEditing);viewport->sketchOverlay.reset();viewport->sketchClicked=[this](QPointF p){sketchClick(p);};
    if(!designMode||!s){viewport->update();return;}QString why;auto fr=sketchFrame(design,*s,&why);if(!why.isEmpty()){statusBar()->showMessage(why);return;}
    auto solved=*s;viewport->sketchResult=solve(solved,Evaluator(design));viewport->sketchOverlay=solved;viewport->sketchFrame=fr;viewport->sketchUnit=toSI(Quantity::Length,design.units.length,1);viewport->designSelected.clear();viewport->update();
}
void Shell::sketchClick(QPointF p) {
    using namespace Fluid;
    auto after=design;auto s=selected(after,sketchEditing);if(!s)return;
    const auto pixel=viewport->sketchPixel(p);double best=8;int pointId=-1;
    for(auto point:s->points){QPointF q{point.x,point.y};double dist=QLineF(pixel,viewport->sketchPixel(q)).length();if(dist<best){best=dist;p=q;pointId=point.id;}}
    int entityId=-1;double entityDistance=8;
    QMap<int,QPointF> points;for(auto point:s->points)points[point.id]={point.x,point.y};
    for(auto en:s->entities){ProfileSegment segment{en.kind,points.value(en.a),points.value(en.b),points.value(en.centre),en.radius,true};if(en.kind==EntityKind::Circle)segment.a=segment.b=segment.centre+QPointF(en.radius,0);
        const auto midpoint=profilePoint(segment,0.5);double dist=QLineF(pixel,viewport->sketchPixel(midpoint)).length();if(dist<best&&pointId<0){best=dist;p=midpoint;}
        int count=en.kind==EntityKind::Line?1:96;for(int i=0;i<count;++i){auto a=viewport->sketchPixel(profilePoint(segment,double(i)/count)),b=viewport->sketchPixel(profilePoint(segment,double(i+1)/count)),delta=b-a;double t=QPointF::dotProduct(pixel-a,delta)/qMax(1e-20,QPointF::dotProduct(delta,delta));auto q=a+delta*qBound(0.,t,1.);dist=QLineF(pixel,q).length();if(dist<entityDistance){entityDistance=dist;entityId=en.id;}}}
    if(sketchTool=="Select"){
        auto kind=ConstraintKind(sketchConstraintKind);bool wantsPoint=kind==ConstraintKind::Coincident||kind==ConstraintKind::Fixed||kind==ConstraintKind::Distance||kind==ConstraintKind::HorizontalDistance||kind==ConstraintKind::VerticalDistance||(kind==ConstraintKind::Symmetric&&sketchRefs.size()<2)||(kind==ConstraintKind::PointOnEntity&&sketchRefs.isEmpty());
        int ref=wantsPoint?pointId:entityId;if(ref>=0)sketchRefs.append(ref);renderDesignPanels();viewport->update();return;
    }
    if(best==8)p={std::round(p.x()*10)/10,std::round(p.y()*10)/10};
    sketchPending.append(p);int needed=sketchTool=="Arc"?3:2;if(sketchPending.size()<needed)return;
    auto addPoint=[&](QPointF p){for(auto q:s->points)if(QLineF(p,{q.x,q.y}).length()<1e-9)return q.id;int id=nextPoint(*s);s->points.append({id,p.x(),p.y()});return id;};
    auto line=[&](QPointF a,QPointF b){int ai=addPoint(a),bi=addPoint(b);if(ai!=bi)s->entities.append({nextEntity(*s),EntityKind::Line,ai,bi,-1,0,sketchConstruction});};
    auto a=sketchPending[0],b=sketchPending[1];
    if(sketchTool=="Rectangle"){
        if(std::fabs(a.x()-b.x())<1e-9||std::fabs(a.y()-b.y())<1e-9){sketchPending.clear();return;}
        const int first=nextEntity(*s);line(a,{b.x(),a.y()});line({b.x(),a.y()},b);line(b,{a.x(),b.y()});line({a.x(),b.y()},a);
        if(s->entities.size()>=4)for(int i=0;i<4;++i)s->constraints.append({nextConstraint(*s),i%2?ConstraintKind::Vertical:ConstraintKind::Horizontal,{first+i},{}});
    } else if(sketchTool=="Circle") {double r=QLineF(a,b).length();if(r>1e-9)s->entities.append({nextEntity(*s),EntityKind::Circle,-1,-1,addPoint(a),r,sketchConstruction});}
    else if(sketchTool=="Arc"){auto end=sketchPending[2];double r=QLineF(a,b).length(),er=QLineF(a,end).length();if(r>1e-9&&er>1e-9){end=a+(end-a)*(r/er);s->entities.append({nextEntity(*s),EntityKind::Arc,addPoint(b),addPoint(end),addPoint(a),r,sketchConstruction});}}
    else line(a,b);
    const bool closed=sketchTool=="Polyline"&&pointId>=0&&std::any_of(s->entities.cbegin(),s->entities.cend(),[&](auto en){return en.a==pointId;});
    sketchPending.clear();if(sketchTool=="Polyline"&&!closed)sketchPending.append(b);solve(*s,Evaluator(after));applyDesignEdit(after,"Draw sketch "+sketchTool);
}

#include "accelerationpanel.h"
#include "accelerationfield.h"
#include "vanefield.h"
#include "../shell.h"
#include "../engine.h"
#include "../theme.h"
#include "evaluator.h"
#include "orbit.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFormLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace Fluid {
namespace {
QString number(double x) { return QString::number(x,'g',4); }
QString vectorText(Vec3 v) { return number(v.x)+"　"+number(v.y)+"　"+number(v.z); }
Vec3 point(const double *p) { return {p[0],p[1],p[2]}; }
const Vec3 basis[]={{1,0,0},{0,1,0},{0,0,1}};
const QColor colours[]={"#ffc070","#88e5ff","#d4b7ff"};

AccelerationField preview(const FluidDesign &d)
{
    AccelerationField f;
    Evaluator e(d);QString why;
    auto val=[&](QString s){return e.value(s,&why).value_or(NAN);};
    auto length=[&](QString s){return e.length(s,&why).value_or(NAN);};
    auto direction=[&](Vec3Expr v){
        Vec3 a{val(v.x),val(v.y),val(v.z)};
        if(!std::isfinite(norm(a))||norm(a)==0)f.error="Invalid field direction";
        return unit(a);
    };
    const auto &a=d.acceleration;
    const bool scaled=d.units.system=="dimensionless";
    const bool vane=!d.hasGeometry()&&handVaneField(d.userText);
    f.units=scaled?"design units":"m/s²";
    f.source="Design preview";
    if(d.gravity.enabled&&(a.model.isEmpty()||a.model=="uniform"||a.model=="both")){
        double g=val(d.gravity.magnitude);
        if(scaled&&vane){
            g=val(d.gravity.bond);
            f.units="Bond load";
        }else if(scaled&&!d.gravity.bond.isEmpty()){
            // D-270: express the direct Bond input as an equivalent acceleration.
            double rho=0,sigma=0,L=val(d.units.lengthScale);
            for(const auto &fluid:d.fluids){
                rho=qMax(rho,val(fluid.density));
                if(!fluid.ambient&&sigma==0)sigma=val(fluid.tension);
            }
            if(!(rho>0&&sigma>0&&L>0))f.error="Invalid Bond reference";
            else g=val(d.gravity.bond)*sigma/(rho*L*L);
            f.source+=" · Bond reference";
        }
        f.uniform=direction(d.gravity.direction)*g;
    }
    if(a.model=="both"||a.model=="gradient"){
        f.axis=direction(a.axis);f.normal=direction(a.normal);
        f.cm={length(a.cm.x),length(a.cm.y),length(a.cm.z)};
        double mu=NAN,radius=NAN;
        for(const auto &b:orbitBodies())if(b.name==a.body){mu=b.mu;radius=b.radius;}
        if(!a.mu.isEmpty())mu=val(a.mu);
        if(!a.bodyRadius.isEmpty())radius=val(a.bodyRadius);
        const double w=a.omega.isEmpty()?orbitOmega(mu,radius,val(a.altitude)):val(a.omega);
        if(!std::isfinite(w)||w<0)f.error="Invalid orbit";
        f.radial=(a.coefficient=="published"?6:3)*w*w;
        f.tidal=a.tidal=="full"?w*w:0;
        if(scaled&&vane){
            const double lengthScale=val(d.units.lengthScale);
            f.radial*=lengthScale;f.tidal*=lengthScale;f.units="Bond load";
        }
        f.source+=" · ω "+number(w)+" rad/s";
    }
    return f;
}

QMap<QString,double> publishedParameters(const Engine &e)
{
    QMap<QString,double> params;
    for(const auto &entry:e.stateValues["parameters"].toArray()){
        const auto o=entry.toObject();
        bool ok=false;const double value=o["value"].toString().toDouble(&ok);
        if(ok)params[o["name"].toString().toLower()]=value;
    }
    return params;
}

AccelerationField live(const Engine &e,QComboBox *fluid)
{
    AccelerationField f;
    f.source="Evolve · revision "+QString::number(e.stateRevision);
    const auto &state=e.stateValues;
    const auto params=publishedParameters(e);
    QStringList loads;
    for(const auto &entry:state["parameters"].toArray()){
        const QString name=entry.toObject()["name"].toString().toLower();
        if(name.startsWith("bond_"))loads<<name.mid(5);
        if(name.startsWith("ggbond_"))loads<<name.mid(7);
    }
    loads.removeDuplicates();
    if(!params.contains("gx")&&!params.contains("gg_k"))loads.clear();
    const bool vane=params.contains("bo")&&params.contains("ax")&&params.contains("ay")&&params.contains("az")
        &&params.contains("uvh")&&params.contains("vtank")&&params.contains("vw");
    const bool seam=params.contains("fluid_bond")&&params.contains("fluid_ax")&&params.contains("fluid_fill");
    if(vane||seam)loads=QStringList{"Vane tank"};
    if(loads.isEmpty())loads<<"Built-in gravity";
    const QString previous=fluid->currentText();
    QSignalBlocker guard(fluid);
    fluid->clear();fluid->addItems(loads);
    if(loads.contains(previous))fluid->setCurrentText(previous);
    const auto name=fluid->currentText();
    if(name=="Built-in gravity"){
        f.units="engine units";
        bool ok=false;
        const double g=state["gravity_constant"].toString().toDouble(&ok);
        const int dim=state["space_dimension"].toString().toInt();
        if(!ok||!state["gravity_enabled"].isBool())f.error="Gravity state unavailable";
        else if(dim!=2&&dim!=3)f.error="Needs 2D or 3D geometry";
        else if(state["gravity_enabled"].toBool())f.uniform=basis[dim-1]*(-g);
        else f.source+=" · gravity off";
        return f;
    }
    f.units="scaled load";
    auto v=[&](const QString &prefix){
        return Vec3{params.value(prefix+"x",NAN),params.value(prefix+"y",NAN),params.value(prefix+"z",NAN)};
    };
    if(vane||seam){
        const auto axis=v(vane?"a":"fluid_a");
        const double bond=params.value(vane?"bo":"fluid_bond");
        const double scale=vane?params.value("vf_scale",1):1;
        if(!(scale>0)){f.error="Invalid vane load scale";return f;}
        // The hand reference's AX/AY/AZ point in the direction of gas
        // buoyancy. The generated seam uses its own direction convention.
        f.uniform=axis*((vane?-1:1)*bond*dot(axis,axis)/scale);
        f.units=params.value("vf_si")==1?"m/s²":"Bond load";
        if(f.units=="m/s²"){
            f.metresPerCoordinate=params.value("vf_length",NAN);
            if(!(f.metresPerCoordinate>0)){f.error="Invalid vane length scale";return f;}
        }
        f.source+=" · Bo "+number(bond)+" · direction "+vectorText(axis*(vane?-1:1));
        if(params.contains("ggbond_gas")){
            f.axis=v("gg_a");f.normal=v("gg_n");f.cm=v("gg_c");
            const double b=-params["ggbond_gas"]/scale;
            f.radial=6*b*params.value("gg_k",NAN)*dot(f.axis,f.axis);
            f.tidal=b*params.value("gg_t",NAN)*dot(f.normal,f.normal);
        }
    }else if(params.contains("bond_"+name)){
        const Vec3 g=v("g");
        f.uniform=g*(params["bond_"+name]*dot(g,g));
    }
    if(params.contains("ggbond_"+name)){
        f.axis=v("gg_a");f.normal=v("gg_n");f.cm=v("gg_c");
        const double b=params["ggbond_"+name];
        f.radial=6*b*params.value("gg_k",NAN)*dot(f.axis,f.axis);
        f.tidal=b*params.value("gg_t",NAN)*dot(f.normal,f.normal);
    }
    if(state["truncated"].toBool())f.error="Incomplete parameter list";
    return f;
}

void glyph(QPainter &p,QPointF start,QPointF delta,QColor colour,double width=2)
{
    p.save();p.translate(start);
    const double size=std::hypot(delta.x(),delta.y());
    p.setPen(QPen(colour,width));p.setBrush(colour);
    if(size<.01){p.setBrush(Qt::NoBrush);p.drawEllipse(QPointF(),3,3);}
    else {
        p.rotate(std::atan2(delta.y(),delta.x())*180/M_PI);
        const double h=qMin(7.,size*.6);
        p.drawLine(QPointF(),QPointF(size-h*.65,0));
        p.setPen(Qt::NoPen);
        p.drawPolygon(QPolygonF{{size,0},{size-h,h*.53},{size-h,-h*.53}});
    }
    p.restore();
}

QColor ramp(double t)
{
    static const QColor stops[]={"#202e55","#245892","#108eac","#45c9bc","#f8db78"};
    const double q=qBound(0.,t,1.)*4;
    const int i=qMin(3,int(q));
    auto mix=[&](int a,int b){return qRound(a+(b-a)*(q-i));};
    return QColor(mix(stops[i].red(),stops[i+1].red()),mix(stops[i].green(),stops[i+1].green()),mix(stops[i].blue(),stops[i+1].blue()));
}

class Inspector;
class Map:public QWidget {
public:
    Inspector &owner;
    explicit Map(Inspector &o):owner(o){setCursor(Qt::CrossCursor);setMinimumSize(380,420);}
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *e) override {if(e->buttons()&Qt::LeftButton)mousePressEvent(e);}
};

class Inspector:public QDialog {
public:
    Shell &shell;
    Map *map=new Map(*this);
    QLabel *compass=new QLabel;
    QComboBox *plane=new QComboBox,*fluid=new QComboBox;
    QButtonGroup *modes=new QButtonGroup(this),*probes=new QButtonGroup(this);
    QSlider *samples,*offset;
    QCheckBox *heat,*contours,*wire,*axes,*normalise,*overlay,*mirror;
    QLabel *source,*caption,*summary,*readout,*profile,*slope,*position;
    QTimer timer;
    AccelerationField field;
    Vec3 centre,u,v,n,origin;
    double radius=1,peak=1,factor=1;
    QString unitLabel;
    QPointF probe[2]={{.65,.35},{-.70,-.25}};
    QRectF plot;
    QVector<QLineF> section;
    bool design=false;
    QString stamp;
    // The icon on the field, and the badge beside it.
    QPointer<QToolButton> opener;
    QRect chip;
    QString chipText;
    // Gradient editor: design rows write the document, live rows the parameters.
    struct DesignRow { QWidget *editor;std::function<QString(const FluidDesign &)> get; };
    QVector<DesignRow> designRows;
    struct LiveRow { QLineEdit *input;QString name; };   // an empty name is the strength
    QVector<LiveRow> liveRows;
    QWidget *designEdits=nullptr,*liveEdits=nullptr,*orbitRows=nullptr;
    QLabel *editHint=nullptr,*editStatus=nullptr;
    QComboBox *liveCoefficient=nullptr,*liveTidal=nullptr;
    QPushButton *apply=nullptr,*revert=nullptr;
    qulonglong editGeneration=0;
    int mode()const{return modes->checkedId();}
    Vec3 at(QPointF q)const{return origin+(u*q.x()+v*q.y())*radius;}
    QPointF screen(QPointF q)const{return plot.center()+QPointF(q.x(),-q.y())*(plot.width()/2);}
    QPointF uv(Vec3 a)const{return QPointF(dot(a,u),dot(a,v));}
    explicit Inspector(Shell &s):QDialog(&s,Qt::Window),shell(s)
    {
        setObjectName("fieldInspector");setWindowTitle("Acceleration field  —  Surface Evolver");
        resize(qMin(1500,shell.screen()->availableGeometry().width()*95/100),750);
        setStyleSheet("#fieldInspector {background:#161c25;} #fieldInspector QWidget {color:#e6edf6;font:14px 'Segoe UI';}"
            "#fieldInspector QFrame[panel=true] {background:#222832;border:1px solid #394352;}"
            "#fieldInspector QPushButton,#fieldInspector QComboBox,#fieldInspector QLineEdit {background:#2c3441;border:1px solid #485768;border-radius:4px;padding:7px;}"
            "#fieldInspector QPushButton:checked {background:#214267;border-color:#539bf5;}"
            "#fieldInspector QLineEdit {padding:5px;} #fieldInspector QLineEdit:focus {border-color:#539bf5;}"
            "#fieldInspector QPushButton:disabled,#fieldInspector QLineEdit:disabled,#fieldInspector QComboBox:disabled {color:#7d8a9b;}"
            "#fieldInspector QPushButton:hover {border-color:#88e5ff;}"
            "#fieldInspector QLabel[heading=true] {color:#a6c3e2;font:bold 12px 'Segoe UI';padding-top:6px;}"
            "#fieldInspector QCheckBox {padding:2px;} #fieldInspector QComboBox QAbstractItemView {background:#222832;}");
        auto row=new QHBoxLayout(this);row->setContentsMargins(0,0,0,0);
        auto panel=[&](int w){
            auto frame=new QFrame;frame->setProperty("panel",true);frame->setFixedWidth(w);row->addWidget(frame);
            auto l=new QVBoxLayout(frame);l->setContentsMargins(16,13,16,14);l->setSpacing(8);return l;
        };
        auto label=[](QVBoxLayout *l,QString text="",bool heading=false){
            auto a=new QLabel(text);a->setProperty("heading",heading);a->setWordWrap(true);
            a->setMinimumWidth(0);l->addWidget(a);return a;
        };
        auto left=panel(234);
        label(left,"ACCELERATION",true);
        auto button=[&](QLayout *l,QString name,QString text,QButtonGroup *group,int id){
            auto b=new QPushButton(text);b->setObjectName(name);b->setCheckable(true);b->setAutoDefault(false);
            group->addButton(b,id);l->addWidget(b);connect(b,&QPushButton::clicked,this,[this]{refresh(true);});return b;
        };
        button(left,"fieldUniform","↓    Uniform gravity",modes,0);
        button(left,"fieldGradient","↔    Gravity gradient",modes,1);
        button(left,"fieldCombined","Σ    Combined field",modes,2)->setChecked(true);
        left->addWidget(fluid);
        label(left,"FIELD DISPLAY",true);
        auto toggle=[&](QString name,QString title,bool on){
            auto b=new QCheckBox(title);b->setObjectName(name);b->setChecked(on);left->addWidget(b);
            connect(b,&QCheckBox::toggled,this,[this]{refresh(true);});return b;
        };
        overlay=toggle("fieldOverlay","Arrows in 3D viewport",true);
        heat=toggle("fieldHeat","Magnitude map",true);
        contours=toggle("fieldContours","Equal magnitude lines",true);
        wire=toggle("fieldWire","Model wireframe",true);
        axes=toggle("fieldAxes","Axes and center of mass",true);
        normalise=toggle("fieldUnit","Equal arrow lengths",false);
        mirror=toggle("fieldMirror","Mirror section",false);
        connect(mirror,&QCheckBox::toggled,this,[this]{
            for(auto &q:probe)q.setX(-q.x());
            inspect();
        });
        auto slider=[&](QString name,int lo,int hi,int initial){
            auto b=new QSlider(Qt::Horizontal);b->setObjectName(name);b->setRange(lo,hi);b->setValue(initial);
            left->addWidget(b);connect(b,&QSlider::valueChanged,this,[this]{refresh(true);});return b;
        };
        label(left,"SAMPLE DENSITY",true);samples=slider("fieldSamples",3,10,6);
        label(left,"SECTION PLANE",true);
        plane->addItems({"XZ","XY","YZ"});plane->setObjectName("fieldPlane");left->addWidget(plane);
        offset=slider("fieldOffset",-100,100,0);position=label(left);
        auto face=new QPushButton("Face section in 3D");face->setObjectName("fieldFace");face->setAutoDefault(false);left->addWidget(face);
        connect(face,&QPushButton::clicked,this,[this]{
            auto direction=cross(u,v);
            const double xyz[]={direction.x,direction.y,direction.z};
            shell.viewport->standardView(xyz);
        });
        left->addStretch();
        for(auto combo:{plane,fluid})connect(combo,&QComboBox::currentIndexChanged,this,[this]{refresh(true);});
        auto reset=new QPushButton("Reset display");reset->setObjectName("fieldReset");reset->setAutoDefault(false);left->addWidget(reset);
        connect(reset,&QPushButton::clicked,this,[this]{
            mirror->setChecked(false);probe[0]={.65,.35};probe[1]={-.7,-.25};modes->button(2)->setChecked(true);probes->button(0)->setChecked(true);
            for(auto b:{overlay,heat,wire,axes,contours})b->setChecked(true);
            normalise->setChecked(false);samples->setValue(6);offset->setValue(0);plane->setCurrentIndex(0);refresh(true);
        });
        auto middle=new QVBoxLayout;row->addLayout(middle,1);middle->setContentsMargins(10,10,10,10);
        source=label(middle);middle->addWidget(map,1);caption=label(middle);
        auto right=panel(302);label(right,"POINT PROBE   /   X   Y   Z",true);
        auto buttons=new QHBoxLayout;right->addLayout(buttons);
        button(buttons,"fieldA","A",probes,0)->setChecked(true);button(buttons,"fieldB","B",probes,1);
        label(right,"Click or drag in the section to place the selected probe.");
        auto dial=new QHBoxLayout;right->addLayout(dial);
        summary=new QLabel;summary->setWordWrap(true);dial->addWidget(summary,1);dial->addWidget(compass);
        map->setObjectName("fieldMap");
        readout=label(right);readout->setObjectName("fieldComponents");
        label(right,"MAGNITUDE   /   A TO B",true);profile=label(right);
        slope=label(right);right->addStretch();
        label(right,"Probe values are display estimates. Only the gradient settings change the design or the model.");
        buildEditor(panel(286));
        opener=new QToolButton(shell.viewport);opener->setObjectName("accelerationFieldButton");
        opener->setCheckable(true);opener->setCursor(Qt::PointingHandCursor);opener->setIconSize(QSize(16,16));
        // The badge is always dark, so the icon does not follow the theme.
        opener->setStyleSheet("QToolButton {background:rgba(20,28,40,225);border:1px solid #485768;border-radius:4px;padding:0;}"
            "QToolButton:hover,QToolButton:focus {border-color:#88e5ff;} QToolButton:checked {background:#214267;border-color:#539bf5;}");
        opener->hide();
        connect(opener,&QToolButton::clicked,this,[this]{
            if(isVisible()&&!isMinimized())hide();
            else {showNormal();raise();}
            syncOpener();
        });
        shell.viewport->installEventFilter(this);
        connect(&timer,&QTimer::timeout,this,[this]{refresh(false);placeOpener();syncApply();});
    }
    ~Inspector()override{delete opener.data();}
    void buildEditor(QVBoxLayout *);
    void syncEditor();
    void syncApply();
    bool applyLive();
    void clearLiveEdits();
    bool liveEdited()const;
    QString strengthName()const{return fluid->currentText()=="Vane tank"?QString("ggbond_gas"):"ggbond_"+fluid->currentText();}
    // The vane tank integrates over the gas, so its published load is negative.
    double strengthSign()const{return fluid->currentText()=="Vane tank"?-1:1;}
    void setShown(bool on)
    {
        if(on){
            shell.viewport->setProperty("fieldInspector",QVariant::fromValue(static_cast<QObject *>(this)));
            refresh(true);timer.start(160);
        }else{
            timer.stop();hide();shell.viewport->setProperty("fieldInspector",QVariant());
        }
        placeOpener();shell.viewport->update();
    }
    void syncOpener()
    {
        if(!opener)return;
        const bool open=isVisible()&&!isMinimized();
        opener->setChecked(open);
        opener->setIcon(Theme::icon(open?"panel-right-close":"panel-right-open",QColor("#e6edf6")));
        const QString title=open?"Hide the field inspector":"Open the field inspector";
        opener->setToolTip(title);opener->setAccessibleName(title);
    }
    void placeOpener();
    bool eventFilter(QObject *object,QEvent *event)override
    {
        if(object==shell.viewport&&(event->type()==QEvent::Resize||event->type()==QEvent::DynamicPropertyChange))placeOpener();
        return QDialog::eventFilter(object,event);
    }
    void showEvent(QShowEvent *)override{
        refresh(true);syncOpener();
    }
    // Closing the window leaves the field on the viewport.
    void hideEvent(QHideEvent *)override{syncOpener();}
    void refresh(bool force);
    void inspect();
    void paint3D(QPainter &);
};

void Inspector::refresh(bool force)
{
    auto e=shell.engine;
    design=shell.designMode;
    const auto &scene=shell.viewport->snapshot();
    const auto key=design?"D"+shell.design.sha256Hex()+QString::number(quintptr(scene.facets.constData())):
        QString("E%1/%2/%3/%4").arg(e->stateGeneration).arg(e->stateRevision).arg(e->geometrySnapshot).arg(e->finished);
    if(!force&&stamp==key)return;
    stamp=key;
    if(!design)setProperty("generation",e->stateGeneration);
    fluid->setVisible(!design);
    field=design?preview(shell.design):live(*e,fluid);
    if(!design&&scene.spaceDimension==2&&plane->currentIndex()!=1){
        QSignalBlocker guard(plane);plane->setCurrentIndex(1);
    }
    plane->setEnabled(design||scene.spaceDimension!=2);
    if(!design&&(e->finished||e->failed||!e->stateGeneration||e->stateGeneration!=e->geometryGeneration))
        field.error="Waiting for a matching engine snapshot";
    if(design&&shell.viewport->showingExportPreview())field.error="Close the export preview to inspect the design";
    if(!std::isfinite(norm(field.uniform)+norm(field.cm)+norm(field.axis)+norm(field.normal)+std::abs(field.radial)+std::abs(field.tidal)))
        field.error="Field parameters unavailable or invalid";
    double low[3],high[3];
    if(!scene.bounds(low,high)&&field.error.isEmpty())field.error="Load a model to inspect its field";
    centre=(point(low)+point(high))*.5;
    const int i=plane->currentIndex();
    u=basis[i==2?1:0]*(mirror->isChecked()?-1:1);
    v=basis[i==1?1:2];n=basis[i==0?1:i==1?2:0];
    auto half=(point(high)-point(low))*.5;
    radius=std::max({half.x,half.y,half.z});
    if(!(radius>0))radius=1;
    origin=centre+n*(radius*offset->value()/100.);
    position->setText(QString("YZX").mid(i,1)+" = "+number(dot(origin,n)*field.metresPerCoordinate)+(field.units=="m/s²"?" m":""));
    peak=0;
    for(double x:{-1.,1.})for(double y:{-1.,1.})peak=qMax(peak,norm(field.at(at({x,y}),mode())));
    if(!std::isfinite(peak))field.error="Field out of range";
    section.clear();
    // Intersect the published display triangles with the selected section.
    // Bound the wireframe work for very dense snapshots.
    auto line=[&](Vec3 a,Vec3 b){section.append(QLineF(uv(a-origin)/radius,uv(b-origin)/radius));};
    auto cut=[&](const QVector<Snapshot::Facet> &facets){
        int stride=1+int(facets.size()/60000);
        for(int j=0;j<facets.size();j+=stride){
            const auto &t=facets.at(j);
            Vec3 hit[3];int count=0;
            for(int k=0;k<3;k++){
                auto a=point(t.point[k]),b=point(t.point[(k+1)%3]);
                double x=dot(a-origin,n),y=dot(b-origin,n);
                if(std::abs(x)<radius*1e-8&&std::abs(y)<radius*1e-8)line(a,b);
                else if((x<=0)!=(y<=0))hit[count++]=a+(b-a)*(x/(x-y));
            }
            if(count==2)line(hit[0],hit[1]);
        }
    };
    if(isVisible()&&wire->isChecked()&&field.error.isEmpty()){   // only the map draws the section
        cut(scene.facets);cut(scene.constraintFacets);
        for(int j=0;j<scene.edges.size();j+=1+int(scene.edges.size()/60000)){
            auto a=point(scene.edges[j].point[0]),b=point(scene.edges[j].point[1]);
            if(std::abs(dot(a-origin,n))+std::abs(dot(b-origin,n))<radius*1e-7)line(a,b);
        }
    }
    factor=field.units=="m/s²"&&peak>0&&peak<.001?1e6:1;
    unitLabel=factor>1?"µm/s²":field.units;
    source->setText("<b>"+field.source+"</b>　 /　 "+plane->currentText()+" section　 /　 "+unitLabel);
    caption->setText(!field.error.isEmpty()?field.error:
        (mode()==0?QString("Uniform gravity is constant across the model."):
        mode()==1?QString("The orbital term is zero at the vehicle center of mass."):
        QString("Combined adds uniform gravity and the orbital term. Spin is excluded."))+
        "<br>Arrows show projected direction. Color and profile use the full vector. The square samples space around the model.");
    syncEditor();
    inspect();shell.viewport->update();
}

// The badge and the icon stay at the top centre, between the Browser and the
// view cube or Sketch palette.
void Inspector::placeOpener()
{
    if(!opener)return;
    const bool on=fieldShown(shell)&&!shell.viewport->showingExportPreview();
    opener->setVisible(on);
    if(!on)return;
    syncOpener();
    const auto insets=shell.viewport->property("designFitInsets").toRect();   // left, top, right, bottom
    const bool inDesign=shell.designMode;
    const int left=8+(inDesign?insets.x():0);
    const int right=shell.viewport->width()-8-qMax(shell.viewport->presentation.showCube?128:0,inDesign?insets.width():0);
    const auto metrics=shell.viewport->fontMetrics();
    const QString text=field.error.isEmpty()?plane->currentText()+"   ·   "+modes->checkedButton()->text().mid(1).trimmed():
        "Acceleration   ·   "+field.error;
    const int height=metrics.height()+10,side=qMax(24,height);
    chipText=metrics.elidedText(text,Qt::ElideRight,qMax(0,right-left-side-22));
    const int width=metrics.horizontalAdvance(chipText)+18,total=width+4+side;
    const int x=qBound(left,(shell.viewport->width()-total)/2,qMax(left,right-total));
    const QRect next(x,10,width,side);
    if(next!=chip){chip=next;shell.viewport->update();}
    opener->setGeometry(x+width+4,10,side,side);
    opener->raise();
}

void Inspector::buildEditor(QVBoxLayout *l)
{
    auto heading=[](QVBoxLayout *to,QString text){
        auto a=new QLabel(text);a->setProperty("heading",true);a->setWordWrap(true);to->addWidget(a);return a;
    };
    auto note=[](QVBoxLayout *to,QString text){
        auto a=new QLabel(text);a->setWordWrap(true);a->setMinimumWidth(0);to->addWidget(a);return a;
    };
    heading(l,"GRADIENT SETTINGS");
    auto scroll=new QScrollArea;scroll->setObjectName("fieldEditScroll");scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet("#fieldEditScroll,#fieldEditBody {background:transparent;}");
    auto body=new QWidget;body->setObjectName("fieldEditBody");scroll->setWidget(body);l->addWidget(scroll,1);
    auto column=new QVBoxLayout(body);column->setContentsMargins(0,0,8,0);column->setSpacing(6);
    editHint=note(column,"");editHint->setObjectName("fieldEditHint");

    // Design: each change is one Undo entry, as in the Acceleration form.
    designEdits=new QWidget;column->addWidget(designEdits);
    auto d=new QVBoxLayout(designEdits);d->setContentsMargins(0,0,0,0);d->setSpacing(6);
    using Set=std::function<void(FluidDesign &,QString)>;
    using Get=std::function<QString(const FluidDesign &)>;
    auto commit=[this](const Set &set,const QString &value,const QString &what){
        auto after=shell.design;set(after,value);shell.applyDesignEdit(after,"Set "+what);refresh(true);
    };
    auto choice=[&](QVBoxLayout *to,QString name,QString what,QList<QPair<QString,QString>> items,Get get,Set set){
        auto box=new QComboBox;box->setObjectName(name);box->setAccessibleName(what);
        for(const auto &item:items)box->addItem(item.first,item.second);
        to->addWidget(box);designRows.append({box,get});
        connect(box,&QComboBox::activated,this,[this,box,commit,set,get,what]{
            const auto value=box->currentData().toString();
            if(value!=get(shell.design))commit(set,value,what);
        });
    };
    auto input=[&](QLayout *to,QString name,QString what,Get get,Set set){
        auto edit=new QLineEdit;edit->setObjectName(name);edit->setAccessibleName(what);edit->setToolTip(what);edit->setMinimumWidth(0);
        if(to)to->addWidget(edit);
        designRows.append({edit,get});
        connect(edit,&QLineEdit::editingFinished,this,[this,edit,commit,set,get,what]{
            if(!edit->isModified())return;
            edit->setModified(false);
            if(edit->text()!=get(shell.design))commit(set,edit->text(),what);
        });
        return edit;
    };
    auto triple=[&](QString name,QString what,Vec3Expr Acceleration::*member){
        note(d,what);
        auto row=new QHBoxLayout;row->setSpacing(4);d->addLayout(row);
        int i=0;
        for(auto part:{&Vec3Expr::x,&Vec3Expr::y,&Vec3Expr::z}){
            const auto axis=QString("XYZ").mid(i++,1);
            input(row,name+axis,what+" "+axis,[member,part](const FluidDesign &a){return a.acceleration.*member.*part;},
                [member,part](FluidDesign &a,QString v){a.acceleration.*member.*part=v;});
        }
    };
    choice(d,"fieldEditModel","acceleration model",{{"Off","off"},{"Uniform","uniform"},{"Gravity gradient","gradient"},{"Uniform + gradient","both"}},
        accelerationModel,setAccelerationModel);
    orbitRows=new QWidget;d->addWidget(orbitRows);
    auto designColumn=d;d=new QVBoxLayout(orbitRows);d->setContentsMargins(0,0,0,0);d->setSpacing(6);
    heading(d,"ORBIT");
    choice(d,"fieldEditBody_orbit","orbit body",{{"Earth","Earth"},{"Moon","Moon"},{"Mars","Mars"},{"Custom body","custom"}},
        [](const FluidDesign &a){return a.acceleration.body;},setOrbitBody);
    auto form=new QFormLayout;form->setContentsMargins(0,0,0,0);form->setRowWrapPolicy(QFormLayout::DontWrapRows);d->addLayout(form);
    form->addRow("Mu (m³/s²)",input(nullptr,"fieldEditMu","body mu in m³/s²",[](const FluidDesign &a){return a.acceleration.mu;},setOrbitMu));
    form->addRow("Radius (m)",input(nullptr,"fieldEditRadius","body radius in m",[](const FluidDesign &a){return a.acceleration.bodyRadius;},setOrbitRadius));
    form->addRow("Altitude (m)",input(nullptr,"fieldEditAltitude","altitude in m",
        [](const FluidDesign &a){return a.acceleration.altitude;},[](FluidDesign &a,QString v){a.acceleration.altitude=v;}));
    auto omega=input(nullptr,"fieldEditOmega","orbit rate in rad/s; empty uses the orbit",
        [](const FluidDesign &a){return a.acceleration.omega;},[](FluidDesign &a,QString v){a.acceleration.omega=v;});
    omega->setPlaceholderText("from orbit");form->addRow("ω (rad/s)",omega);
    heading(d,"DIRECTION AND CENTER");
    triple("fieldEditAxis","Radial axis",&Acceleration::axis);
    triple("fieldEditNormal","Orbit normal",&Acceleration::normal);
    triple("fieldEditCm","Center of mass (design lengths)",&Acceleration::cm);
    heading(d,"GRADIENT MODEL");
    const QList<QPair<QString,QString>> coefficients{{"Hydrostatic (1/2)","hydrostatic"},{"Published (1)","published"}};
    const QList<QPair<QString,QString>> tides{{"Radial term only","radial"},{"Full tidal field","full"}};
    choice(d,"fieldEditCoefficient","radial coefficient",coefficients,
        [](const FluidDesign &a){return a.acceleration.coefficient;},[](FluidDesign &a,QString v){a.acceleration.coefficient=v;});
    choice(d,"fieldEditTidal","tidal model",tides,
        [](const FluidDesign &a){return a.acceleration.tidal;},[](FluidDesign &a,QString v){a.acceleration.tidal=v;});
    designColumn->addStretch();

    // Evolve: the same quantities as published parameters of the running model.
    liveEdits=new QWidget;column->addWidget(liveEdits);
    auto e=new QVBoxLayout(liveEdits);e->setContentsMargins(0,0,0,0);e->setSpacing(6);
    auto liveInput=[&](QLayout *to,QString name,QString what,QString parameter){
        auto edit=new QLineEdit;edit->setObjectName(name);edit->setAccessibleName(what);edit->setToolTip(what);edit->setMinimumWidth(0);
        to->addWidget(edit);liveRows.append({edit,parameter});
        connect(edit,&QLineEdit::textEdited,this,[this]{editStatus->clear();syncApply();});
        connect(edit,&QLineEdit::returnPressed,this,[this]{applyLive();});
    };
    note(e,"Strength (gradient Bond number, ∝ ω²)");
    liveInput(e,"fieldLiveStrength","Gradient Bond number","");
    auto liveTriple=[&](QString name,QString what,QString prefix){
        note(e,what);auto row=new QHBoxLayout;row->setSpacing(4);e->addLayout(row);
        for(auto axis:{"x","y","z"})liveInput(row,name+QString(axis).toUpper(),what+" "+QString(axis).toUpper(),prefix+axis);
    };
    liveTriple("fieldLiveAxis","Radial axis","gg_a");
    liveTriple("fieldLiveNormal","Orbit normal","gg_n");
    liveTriple("fieldLiveCm","Center of mass (model lengths)","gg_c");
    auto liveChoice=[&](QString name,QString what,QList<QPair<QString,QString>> items,QList<double> values){
        auto box=new QComboBox;box->setObjectName(name);box->setAccessibleName(what);
        for(int i=0;i<items.size();i++)box->addItem(items[i].first,values[i]);
        note(e,what);e->addWidget(box);
        connect(box,&QComboBox::activated,this,[this,box]{box->setProperty("edited",true);editStatus->clear();syncApply();});
        return box;
    };
    liveCoefficient=liveChoice("fieldLiveCoefficient","Radial coefficient",coefficients,{.5,1});
    liveTidal=liveChoice("fieldLiveTidal","Tidal model",tides,{0,1});
    auto buttons=new QHBoxLayout;e->addLayout(buttons);
    apply=new QPushButton("Apply to model");apply->setObjectName("fieldLiveApply");
    revert=new QPushButton("Revert");revert->setObjectName("fieldLiveRevert");
    for(auto b:{apply,revert}){b->setAutoDefault(false);buttons->addWidget(b);}
    connect(apply,&QPushButton::clicked,this,[this]{applyLive();});
    connect(revert,&QPushButton::clicked,this,[this]{clearLiveEdits();editStatus->clear();refresh(true);});
    editStatus=note(e,"");editStatus->setObjectName("fieldLiveStatus");
    column->addStretch();
}

void Inspector::clearLiveEdits()
{
    for(const auto &row:liveRows)row.input->setModified(false);
    for(auto box:{liveCoefficient,liveTidal})box->setProperty("edited",false);
}

bool Inspector::liveEdited()const
{
    for(const auto &row:liveRows)if(row.input->isModified())return true;
    return liveCoefficient->property("edited").toBool()||liveTidal->property("edited").toBool();
}

void Inspector::syncEditor()
{
    designEdits->setVisible(design);
    if(design){
        liveEdits->hide();
        const auto &d=shell.design;
        const bool editable=d.hasGeometry()||d.userText.isEmpty()||handVaneField(d.userText);
        const auto model=accelerationModel(d);
        const bool gradient=model=="gradient"||model=="both";
        editHint->setText(!editable?"This datafile sets its own loads. Edit them in the Editor workspace.":
            gradient?"Each change is one Undo step in the design. Apply the design to use it in Evolve.":
            "Choose a model with the gravity gradient to edit the orbit.");
        designEdits->setEnabled(editable);orbitRows->setEnabled(gradient);
        for(const auto &row:designRows){
            const auto value=row.get(d);
            if(auto box=qobject_cast<QComboBox *>(row.editor))box->setCurrentIndex(box->findData(value));
            else if(auto edit=static_cast<QLineEdit *>(row.editor);!(edit->hasFocus()&&edit->isModified())&&edit->text()!=value)edit->setText(value);
        }
        const bool custom=d.acceleration.body=="custom";
        for(const auto &row:designRows)
            if(row.editor->objectName()=="fieldEditMu"||row.editor->objectName()=="fieldEditRadius"){
                auto form=static_cast<QFormLayout *>(orbitRows->findChild<QFormLayout *>());
                form->setRowVisible(row.editor,custom);
            }
        return;
    }
    const auto params=publishedParameters(*shell.engine);
    const bool available=params.contains(strengthName())&&params.contains("gg_k")&&!shell.engine->stateValues["truncated"].toBool();
    liveEdits->setVisible(available);
    editHint->setText(available?"Changes the running model only. The design keeps its own values.":
        "This model has no gravity gradient. Turn it on in Design, then Apply.");
    // Values typed for another model or another fluid do not carry over.
    if(editGeneration!=shell.engine->stateGeneration){clearLiveEdits();editStatus->clear();editGeneration=shell.engine->stateGeneration;}
    const auto strength=liveRows.first().input;
    if(strength->property("parameter").toString()!=strengthName()){strength->setModified(false);strength->setProperty("parameter",strengthName());}
    if(!available)return;
    for(const auto &row:liveRows){
        if(row.input->isModified())continue;
        const double value=row.name.isEmpty()?strengthSign()*params[strengthName()]:params.value(row.name,NAN);
        const auto text=QString::number(value+0.,'g',10);
        if(row.input->text()!=text)row.input->setText(text);
    }
    auto select=[&](QComboBox *box,double value){
        if(box->property("edited").toBool())return;
        int index=-1;
        for(int i=0;i<box->count();i++)if(box->itemData(i).toDouble()==value)index=i;
        box->setPlaceholderText(number(value));box->setCurrentIndex(index);
    };
    select(liveCoefficient,params.value("gg_k"));select(liveTidal,params.value("gg_t"));
    syncApply();
}

void Inspector::syncApply()
{
    const bool edited=liveEdited();
    apply->setEnabled(edited&&shell.engine->ready&&!shell.engine->busy());
    revert->setEnabled(edited);
}

bool Inspector::applyLive()
{
    if(design||!liveEdited())return false;
    auto refuse=[this](const QString &why){editStatus->setText(why);return false;};
    if(!shell.engine->ready||shell.engine->busy())return refuse("Wait for the engine to finish.");
    const auto params=publishedParameters(*shell.engine);
    if(!params.contains(strengthName()))return refuse("This model has no gravity gradient.");
    QStringList commands;
    auto assign=[&](const QString &name,double value){
        if(params.value(name,NAN)!=value)commands<<name+" := "+QString::number(value,'g',17);
    };
    QMap<QString,double> typed;
    for(const auto &row:liveRows){
        if(!row.input->isModified())continue;
        bool ok=false;const double value=row.input->text().trimmed().toDouble(&ok);
        if(!ok||!std::isfinite(value)){row.input->setFocus();return refuse(row.input->accessibleName()+" needs a number.");}
        typed[row.name]=value;
    }
    if(typed.contains("")){
        const double before=params[strengthName()],after=strengthSign()*typed[""];
        if(typed[""]<0)return refuse("The strength cannot be negative.");
        // Every fluid shares the orbit, so the other loads keep their density ratio.
        for(auto it=params.begin();it!=params.end();++it){
            if(!it.key().startsWith("ggbond_")||it.key()==strengthName())continue;
            if(before==0)return refuse("The strength is zero, so the ratio between fluids is unknown. Set it in Design.");
            assign(it.key(),it.value()*(after/before));
        }
        assign(strengthName(),after);
    }
    for(const QString &prefix:{QString("gg_a"),QString("gg_n")}){
        Vec3 a{};double *part[]={&a.x,&a.y,&a.z};bool edited=false;
        for(int i=0;i<3;i++){
            const auto name=prefix+QString("xyz").mid(i,1);
            edited|=typed.contains(name);*part[i]=typed.value(name,params.value(name,NAN));
        }
        if(!edited)continue;
        if(!(norm(a)>0)||!std::isfinite(norm(a)))return refuse(prefix=="gg_a"?"The radial axis needs a nonzero length.":"The orbit normal needs a nonzero length.");
        a=unit(a);
        for(int i=0;i<3;i++)assign(prefix+QString("xyz").mid(i,1),*part[i]);
    }
    for(auto name:{"gg_cx","gg_cy","gg_cz"})if(typed.contains(name))assign(name,typed[name]);
    if(liveCoefficient->property("edited").toBool())assign("gg_k",liveCoefficient->currentData().toDouble());
    if(liveTidal->property("edited").toBool())assign("gg_t",liveTidal->currentData().toDouble());
    if(commands.isEmpty()){clearLiveEdits();refresh(true);editStatus->setText("The model already has these values.");return false;}
    if(!shell.dispatch("{ "+commands.join("; ")+"; recalc }","Inspector"))return refuse("The engine did not take the change. See the Console.");
    clearLiveEdits();syncApply();
    editStatus->setText("Sent to the model. Step or Run to evolve with the new gradient.");
    return true;
}

void Inspector::inspect()
{
    map->update();
    if(!field.error.isEmpty()){
        readout->setProperty("magnitude",QVariant());readout->setProperty("difference",QVariant());
        compass->clear();summary->setText(field.error);readout->clear();slope->clear();profile->clear();return;
    }
    const int id=probes->checkedId();
    Vec3 a=at(probe[0]),b=at(probe[1]),x=id?b:a,val=field.at(x,mode()),delta=field.at(b,mode())-field.at(a,mode());
    const auto dir=uv(val);
    const QString angle=dir.isNull()?"No in-plane direction":number(std::atan2(dir.y(),dir.x())*180/M_PI)+"° from screen right";
    summary->setText(QString("<span style='font-size:21px;color:%1'><b>%2</b></span>  %3<br>%4")
        .arg(colours[mode()].name(),number(norm(val)*factor),unitLabel,angle));
    QPixmap dial(58,58);dial.fill(Qt::transparent);
    QPainter painter(&dial);painter.setRenderHint(QPainter::Antialiasing);painter.setPen(QColor("#637a97"));
    painter.drawEllipse(2,2,54,54);
    const double length=std::hypot(dir.x(),dir.y());
    glyph(painter,{29,29},length?QPointF(dir.x(),-dir.y())*(23/length):QPointF(),colours[mode()],2.5);
    painter.end();compass->setPixmap(dial);
    QString text="A　"+vectorText(a*field.metresPerCoordinate)+"<br>B　"+vectorText(b*field.metresPerCoordinate)+"<br><br><b>Components　 X　 Y　 Z</b>";
    for(int j=0;j<3;j++)
        text+="<br><span style='color:"+colours[j].name()+"'>"+QStringList{"Uniform","Gradient","Combined"}[j]+"</span>　"+vectorText(field.at(x,j)*factor);
    readout->setText(text);
    readout->setProperty("magnitude",norm(val));readout->setProperty("difference",norm(delta));
    readout->setProperty("units",field.units);readout->setProperty("uniformY",field.uniform.y);
    QPixmap image(QSize(264,104)*devicePixelRatioF());image.setDevicePixelRatio(devicePixelRatioF());image.fill("#181f29");QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);p.setPen(QColor("#405066"));
    for(int y:{18,49,80})p.drawLine(10,y,254,y);
    p.setPen(QColor("#bccadd"));p.drawText(8,98,"A");p.drawText(244,98,"B");
    const double top=qMax(norm(field.at(a,mode())),norm(field.at(b,mode())));
    p.drawText(8,14,number(top*factor));p.drawText(8,78,"0");
    QPolygonF graph;
    for(int j=0;j<=120;j++){
        double mag=norm(field.at(a+(b-a)*(j/120.),mode()));
        graph<<QPointF(12+2*j,80-62*(top?mag/top:0));
    }
    p.setPen(QPen(colours[mode()],2));p.drawPolyline(graph);p.end();profile->setPixmap(image);
    QString derivatives;
    for(int i=0;i<3;i++)derivatives+="<br>∂a/∂"+QString("xyz").mid(i,1)+"　"+vectorText(mode()?field.change(basis[i])*(1/field.metresPerCoordinate):Vec3{});
    slope->setText("Separation　"+number(norm(b-a)*field.metresPerCoordinate)+(field.units=="m/s²"?" m":"")+"<br>|a(B) − a(A)|　"+number(norm(delta)*factor)+
        "<br>Δa　"+vectorText(delta*factor)+"<br><br><b>Local gradient　 /　 "+(field.units=="m/s²"?"s⁻²":"per unit length")+"</b>"+derivatives);
}

void Map::mousePressEvent(QMouseEvent *e)
{
    if(!owner.plot.contains(e->position())||!owner.field.error.isEmpty())return;
    QPointF q=(e->position()-owner.plot.center())*(2/owner.plot.width());
    owner.probe[owner.probes->checkedId()]={q.x(),-q.y()};owner.inspect();
}
void Map::paintEvent(QPaintEvent *)
{
    auto &o=owner;
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(),QColor("#121820"));
    if(!o.field.error.isEmpty()){p.setPen(Qt::white);p.drawText(rect(),Qt::AlignCenter,o.field.error);return;}
    const int size=qMin(width()-84,height()-114);
    o.plot=QRectF((width()-size)/2.,(height()-size)/2.-14,size,size);
    auto box=o.plot;auto &f=o.field;
    auto value=[&](QPointF q){return o.peak?norm(f.at(o.at(q),o.mode()))/o.peak:0.;};
    if(o.heat->isChecked()||o.contours->isChecked()){
        const int res=qMin(size,480);
        QImage image(res,res,QImage::Format_RGB32);
        QVector<int> prev(res,-1);
        for(int j=0;j<res;j++){
            int last=-1;
            for(int i=0;i<res;i++){
                double t=value({2.*i/(res-1)-1,1-2.*j/(res-1)});
                int band=int(t*8);
                auto colour=o.heat->isChecked()?ramp(t):QColor("#1b3043");
                if(o.contours->isChecked()&&((i&&last!=band)||(j&&prev[i]!=band)))colour=colour.lighter(150);
                image.setPixel(i,j,colour.rgb());last=prev[i]=band;
            }
        }
        p.setRenderHint(QPainter::SmoothPixmapTransform);p.drawImage(box,image);
    }
    p.setPen(QPen(QColor(200,231,255,37),1));
    for(int i=-5;i<=5;i++){
        p.drawLine(o.screen({i/5.,-1}),o.screen({i/5.,1}));
        p.drawLine(o.screen({-1,i/5.}),o.screen({1,i/5.}));
    }
    p.setPen(QPen(QColor("#9fc4dd"),1));p.drawRect(box);
    if(o.wire->isChecked()){
        p.setPen(QPen(QColor(234,248,255,190),1.5));
        for(auto line:o.section)p.drawLine(o.screen(line.p1()),o.screen(line.p2()));
    }
    if(o.axes->isChecked()){
        p.setPen(QPen(QColor(255,255,255,150),1,Qt::DashLine));
        p.drawLine(o.screen({-1,0}),o.screen({1,0}));p.drawLine(o.screen({0,-1}),o.screen({0,1}));
        auto cm=o.screen(o.uv(f.cm-o.origin)/o.radius);
        if(box.contains(cm)&&norm(f.axis)>0){
            p.drawEllipse(cm,6,6);p.drawText(cm+QPointF(7,17),std::abs(dot(f.cm-o.origin,o.n))<1e-9?"CM":"CM proj.");
        }
        auto title=o.plane->currentText();p.setPen(Qt::white);
        p.drawText(o.screen({1,0})+QPointF(7,5),(o.mirror->isChecked()?"−":"+")+title.left(1));
        p.drawText(o.screen({0,1})+QPointF(-10,-9),"+"+title.right(1));
    }
    const int k=o.samples->value();
    for(int i=1-k;i<k;i++)for(int j=1-k;j<k;j++){
        QPointF q(i/double(k),j/double(k)),start=o.screen(q);
        Vec3 a=f.at(o.at(q),o.mode());auto d=o.uv(a);
        double scale=o.normalise->isChecked()?std::hypot(d.x(),d.y()):o.peak;
        if(d.isNull()&&norm(a)>0){
            p.setPen(Qt::white);p.drawText(start,dot(a,o.n)>0?"⊙":"⊗");continue;
        }
        QPointF delta=scale?QPointF(d.x(),-d.y())*(size*.39/k/scale):QPointF();
        glyph(p,start,delta,QColor("#13253a"),3.5);
        glyph(p,start,delta,o.mode()==1?QColor("#edfcff"):colours[o.mode()]);
    }
    QPointF A=o.screen(o.probe[0]),B=o.screen(o.probe[1]);
    p.setPen(QPen(Qt::white,1.4,Qt::DashLine));p.drawLine(A,B);
    for(int i=0;i<2;i++){
        auto pos=i?B:A;auto colour=i==o.probes->checkedId()?QColor("#ffda7e"):Qt::white;
        p.setBrush(QColor("#131f2e"));p.setPen(QPen(colour,2));p.drawEllipse(pos,6,6);
        QRectF tag(qBound(2.,pos.x()-52,width()-106.),qBound(2.,pos.y()+(i?14:-43),height()-31.),104,28);
        p.setPen(Qt::NoPen);p.drawRoundedRect(tag,4,4);p.setPen(colour);
        p.drawText(tag,Qt::AlignCenter,QString(i?"B   ":"A   ")+number(norm(f.at(o.at(o.probe[i]),o.mode()))*o.factor));
    }
    int y=height()-46;
    QLinearGradient bar(width()/2-100,y,width()/2+50,y);
    for(int i=0;i<=4;i++)bar.setColorAt(i/4.,ramp(i/4.));
    p.fillRect(width()/2-100,y,150,8,bar);
    p.setPen(QColor("#d4e3f4"));p.drawText(width()/2-145,y+9,"|a|  0");
    p.drawText(width()/2+60,y+9,number(o.peak*o.factor)+"  "+o.unitLabel);
    p.drawText(QRect(0,height()-31,width(),28),Qt::AlignCenter,
        QString(o.normalise->isChecked()?"Equal lengths":"Length ∝ projection")+"    ○ zero    ⊙ +normal    ⊗ −normal");
}

void Inspector::paint3D(QPainter &p)
{
    if(!fieldShown(shell)||shell.viewport->showingExportPreview())return;
    p.fillRect(chip,QColor(20,28,40,225));p.setPen(field.error.isEmpty()?colours[mode()]:QColor("#e6edf6"));p.drawText(chip,Qt::AlignCenter,chipText);
    if(!overlay->isChecked()||!field.error.isEmpty()||shell.designMode!=design)return;
    if(!design&&(shell.engine->stateGeneration!=shell.engine->geometryGeneration||
        property("generation").toULongLong()!=shell.engine->stateGeneration))return;
    p.save();p.setRenderHint(QPainter::Antialiasing);
    auto project=[&](Vec3 x,QPointF &q){
        double xyz[]={x.x,x.y,x.z};return shell.viewport->projectPoint(xyz,&q);
    };
    int count=0;
    QPointF base,right,up;
    project(origin,base);project(origin+u*radius,right);project(origin+v*radius,up);
    const auto horizontal=right-base,vertical=up-base;
    const double area=std::abs(horizontal.x()*vertical.y()-vertical.x()*horizontal.y());
    const double extent=qMax(QPointF::dotProduct(horizontal,horizontal),QPointF::dotProduct(vertical,vertical));
    const bool edgeOn=area<extent*.12;
    if(edgeOn){
        // A second line, so the icon keeps its place while the view turns.
        const QString hint="Edge-on: use Face section in 3D";
        const QRect line(chip.x(),chip.bottom()+4,p.fontMetrics().horizontalAdvance(hint)+18,p.fontMetrics().height()+6);
        p.fillRect(line,QColor(20,28,40,225));p.setPen(QColor("#e6edf6"));p.drawText(line,Qt::AlignCenter,hint);
    }
    const int k=samples->value();
    for(int i=1-k;i<k;i++)for(int j=1-k;j<k;j++){
        if(edgeOn&&(QPointF::dotProduct(horizontal,horizontal)<QPointF::dotProduct(vertical,vertical)?i:j))continue;
        auto x=at({double(i)/k,double(j)/k}),a=field.at(x,mode());
        QPointF pos,tip;
        if(!project(x,pos))continue;
        const double scale=normalise->isChecked()?norm(a):peak;
        if(scale&&!project(x+a*(radius*.74/k/scale),tip))continue;
        auto d=scale?tip-pos:QPointF();
        if(std::hypot(d.x(),d.y())<.1&&norm(a)>0){
            p.setPen(colours[mode()]);p.drawText(pos,"∥");continue;
        }
        glyph(p,pos,d,QColor("#102234"),3.5);
        glyph(p,pos,d,colours[mode()]);++count;
    }
    setProperty("arrowsPainted",count);
    p.restore();
}

Inspector *inspector(QWidget *shell)
{
    return static_cast<Inspector *>(shell->findChild<QWidget *>("fieldInspector",Qt::FindDirectChildrenOnly));
}
}
void paintField(QWidget *viewport,QPainter &p)
{
    auto w=static_cast<Inspector *>(viewport->property("fieldInspector").value<QObject *>());
    if(w)w->paint3D(p);
}
bool fieldShown(const Shell &shell) { return shell.property("accelerationArrows").toBool(); }
void setFieldShown(Shell &shell,bool on)
{
    if(fieldShown(shell)!=on){
        shell.setProperty("accelerationArrows",on);
        auto w=inspector(&shell);
        if(!w&&on){
            w=new Inspector(shell);
            QObject::connect(w,&QObject::destroyed,shell.viewport,[v=shell.viewport]{v->setProperty("fieldInspector",QVariant());});
            w->move(shell.geometry().center()-QPoint(w->width()/2,w->height()/2));
        }
        if(w)w->setShown(on);
    }
    // The toolbar and View menu action and the Design checkbox show one state.
    if(auto action=shell.findChild<QAction *>("actionAccelerationField"))action->setChecked(on);
    if(auto box=shell.findChild<QCheckBox *>("accelerationArrows")){QSignalBlocker guard(box);box->setChecked(on);}
}
}

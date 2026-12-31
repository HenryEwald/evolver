// D-197: samples come from the engine; this panel controls their appearance.
#include "theme.h"
#include "constraintview.h"
#include "actions.h"
#include "engine.h"
#include "shell.h"
#include "settings/settingsstore.h"
#include "viewport.h"
#include "scenerenderer.h"
#include "fluid/designscene.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHash>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QMap>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

namespace {
QColor color(int number)
{
    const QColor colors[]={QColor("#54b7ed"),QColor("#f5a65b"),QColor("#c9a2ff"),QColor("#74d7b0"),QColor("#f38aab")};
    return number==0?QColor("#c9a2ff"):colors[(number-1)%5];
}
// The outline of a sampled surface is the set of triangle edges used once
// within that constraint: the rim where a patch box or the clip constraint
// cut it. Closed surfaces such as a tank shell have none.
struct OutlineEdge { int number; qint64 a[3],b[3]; };
bool operator==(const OutlineEdge &x,const OutlineEdge &y)
{ return x.number==y.number&&std::equal(x.a,x.a+3,y.a)&&std::equal(x.b,x.b+3,y.b); }
size_t qHash(const OutlineEdge &e,size_t seed=0)
{ return qHashMulti(seed,e.number,e.a[0],e.a[1],e.a[2],e.b[0],e.b[1],e.b[2]); }
struct Outline { const void *data=nullptr; qsizetype size=0; double sum=0; QVector<int> numbers; QVector<double> points; };
const Outline &outline(const QVector<Snapshot::Facet> &facets)
{
    static Outline cache;
    // A later snapshot can reuse the same allocation; the coordinate sum
    // tells a resampled surface from a repaint of the cached one.
    double sum=0,extent=0;
    for(const auto &f:facets)for(int c=0;c<3;++c) {
        sum+=f.point[c][0]+2*f.point[c][1]+3*f.point[c][2]+f.constraintNumber;
        for(int k=0;k<3;++k)extent=std::max(extent,std::abs(f.point[c][k]));
    }
    if(cache.data==facets.constData()&&cache.size==facets.size()&&cache.sum==sum)return cache;
    cache=Outline();cache.data=facets.constData();cache.size=facets.size();cache.sum=sum;
    if(!(extent>0))return cache;
    // Neighbouring triangles share vertices from the same engine
    // interpolation; quantising absorbs rounding from reversed clip order
    // and collapses the slivers left where a grid node lies on the surface.
    const double tolerance=1e-6*extent;
    auto key=[tolerance](const double *p,qint64 *k){for(int i=0;i<3;++i)k[i]=qint64(std::llround(p[i]/tolerance));};
    QHash<OutlineEdge,int> uses;QHash<OutlineEdge,std::pair<const double *,const double *>> ends;
    for(const auto &f:facets) {
        qint64 corner[3][3];
        for(int c=0;c<3;++c)key(f.point[c],corner[c]);
        if(std::equal(corner[0],corner[0]+3,corner[1])||std::equal(corner[1],corner[1]+3,corner[2])||std::equal(corner[2],corner[2]+3,corner[0]))continue;
        for(int c=0;c<3;++c) {
            const double *p=f.point[c],*q=f.point[(c+1)%3];
            OutlineEdge e;e.number=f.constraintNumber;
            std::copy(corner[c],corner[c]+3,e.a);std::copy(corner[(c+1)%3],corner[(c+1)%3]+3,e.b);
            if(std::lexicographical_compare(e.b,e.b+3,e.a,e.a+3)){std::swap(e.a,e.b);std::swap(p,q);}
            if(++uses[e]==1)ends.insert(e,{p,q});
        }
    }
    struct Segment { int number; const double *p,*q; };
    QVector<Segment> open;
    for(auto it=uses.cbegin();it!=uses.cend();++it)
        if(it.value()==1)open<<Segment{it.key().number,ends.value(it.key()).first,ends.value(it.key()).second};
    // A patch-box cut can end inside a neighbour's edge (a T-junction), so
    // collinear unmatched edges cancel where they overlap; the outline is
    // where an odd number of them cover the line.
    QVector<bool> done(open.size(),false);
    for(int i=0;i<open.size();++i) {
        if(done[i])continue;
        const double *origin=open[i].p;double direction[3],length=0;
        for(int k=0;k<3;++k){direction[k]=open[i].q[k]-origin[k];length+=direction[k]*direction[k];}
        length=std::sqrt(length);for(double &d:direction)d/=length;
        auto along=[&](const double *r,double &t){
            double v[3],off=0;t=0;
            for(int k=0;k<3;++k){v[k]=r[k]-origin[k];t+=v[k]*direction[k];}
            for(int k=0;k<3;++k)off+=(v[k]-t*direction[k])*(v[k]-t*direction[k]);
            return std::sqrt(off)<=tolerance;
        };
        QVector<std::pair<double,int>> events;
        for(int j=i;j<open.size();++j) {
            double ta,tb;
            if(done[j]||open[j].number!=open[i].number||!along(open[j].p,ta)||!along(open[j].q,tb))continue;
            done[j]=true;events<<std::pair{std::min(ta,tb),1}<<std::pair{std::max(ta,tb),-1};
        }
        std::sort(events.begin(),events.end());
        int cover=0;double from=0;
        for(const auto &event:events) {
            if(cover%2&&event.first-from>tolerance) {
                cache.numbers<<open[i].number;
                for(double t:{from,event.first})for(int k=0;k<3;++k)cache.points<<origin[k]+t*direction[k];
            }
            cover+=event.second;from=event.first;
        }
    }
    return cache;
}
class ConstraintView : public QGroupBox {
public:
    Shell &shell;
    QCheckBox *enabled,*fill,*outlines,*wire,*box,*automatic,*contacts;
    QSpinBox *resolution,*opacity;
    QComboBox *clip;
    QListWidget *list;
    QLabel *note;
    QPushButton *refresh;
    QDoubleSpinBox *bounds[6];
    QString catalogKey;
    QString defaultKey;      // the layout shown by default that the panel last took over
    // Serial 0 means "prepared by a file, never switched", which the engine's
    // default still shows, so everything sent from here starts at 1.
    int refreshRevision=1;
    QMap<int,int> drawnAs;   // constraints whose surface is drawn under another number
    QList<int> sampled;      // what the engine holds now
    explicit ConstraintView(Shell &owner):QGroupBox("Constraint surfaces"),shell(owner) {
        setObjectName("constraintView");auto layout=new QVBoxLayout(this);
        enabled=new QCheckBox("Show constraint surfaces");enabled->setObjectName("constraintShow");layout->addWidget(enabled);
        list=new QListWidget;list->setObjectName("constraintList");list->setMaximumHeight(150);layout->addWidget(list);
        auto form=new QFormLayout;layout->addLayout(form);
        clip=new QComboBox;clip->setObjectName("constraintClip");clip->addItem("Automatic",-1);clip->addItem("None",0);form->addRow("Clip other surfaces inside",clip);
        clip->setToolTip("Automatic cuts the surfaces at every one-sided constraint that the whole mesh satisfies.");
        resolution=new QSpinBox;resolution->setObjectName("constraintResolution");resolution->setRange(16,64);resolution->setSingleStep(2);resolution->setValue(32);form->addRow("Sampling resolution",resolution);
        automatic=new QCheckBox("Automatic sampling box");automatic->setObjectName("constraintAutoBounds");automatic->setChecked(true);form->addRow(automatic);
        for(int i=0;i<6;++i) {
            bounds[i]=new QDoubleSpinBox;bounds[i]->setObjectName("constraintBound"+QString::number(i));bounds[i]->setDecimals(8);bounds[i]->setRange(-1e9,1e9);bounds[i]->setValue(i%2?1.3:-1.3);bounds[i]->setEnabled(false);
            form->addRow(QString("%1 %2").arg(QString("XYZ")[i/2]).arg(i%2?"maximum":"minimum"),bounds[i]);
            bounds[i]->hide();form->labelForField(bounds[i])->hide();
        }
        connect(automatic,&QCheckBox::toggled,this,[this,form](bool on){for(auto field:bounds){field->setEnabled(!on);field->setVisible(!on);form->labelForField(field)->setVisible(!on);}});
        refresh=new QPushButton("Refresh surfaces");refresh->setObjectName("constraintRefresh");layout->addWidget(refresh,0,Qt::AlignLeft);Theme::setRole(refresh,"command","refresh-cw");
        auto appearance=new QFormLayout;layout->addLayout(appearance);
        fill=new QCheckBox("Translucent surfaces");fill->setObjectName("constraintFill");fill->setChecked(true);appearance->addRow(fill);
        outlines=new QCheckBox("Surface outlines");outlines->setObjectName("constraintOutline");outlines->setChecked(true);appearance->addRow(outlines);
        wire=new QCheckBox("Surface wireframe");wire->setObjectName("constraintWire");appearance->addRow(wire);
        box=new QCheckBox("Sampling box");box->setObjectName("constraintBox");appearance->addRow(box);
        opacity=new QSpinBox;opacity->setObjectName("constraintOpacity");opacity->setRange(0,100);opacity->setSuffix(" %");opacity->setValue(18);appearance->addRow("Opacity",opacity);
        contacts=new QCheckBox("Highlight constraint contacts");contacts->setObjectName("constraintContacts");appearance->addRow(contacts);
        auto fit=new QPushButton("Fit surface and constraints");fit->setObjectName("constraintFit");layout->addWidget(fit,0,Qt::AlignLeft);Theme::setRole(fit,"command","maximize");
        note=new QLabel("Open a model to preview its constraints.");note->setObjectName("constraintNote");note->setWordWrap(true);layout->addWidget(note);
        connect(enabled,&QCheckBox::toggled,this,[this]{sample(false);});
        connect(refresh,&QPushButton::clicked,this,[this]{sample(true);});
        auto local=[this]{
            shell.viewport->setProperty("constraintFill",fill->isChecked());shell.viewport->setProperty("constraintWire",wire->isChecked());
            shell.viewport->setProperty("constraintOutline",outlines->isChecked());
            shell.viewport->setProperty("constraintBox",box->isChecked());shell.viewport->setProperty("constraintOpacity",opacity->value());
            publishVisible();shell.viewport->update();
        };
        connect(fill,&QCheckBox::toggled,this,local);connect(outlines,&QCheckBox::toggled,this,local);connect(wire,&QCheckBox::toggled,this,local);connect(box,&QCheckBox::toggled,this,local);
        connect(opacity,&QSpinBox::valueChanged,this,local);connect(list,&QListWidget::itemChanged,this,local);
        connect(list,&QListWidget::itemChanged,this,[this](QListWidgetItem *item){
            // Hiding is local. A constraint that was never sampled needs the engine.
            if(enabled->isChecked()&&item->checkState()==Qt::Checked&&!sampled.contains(item->data(Qt::UserRole).toInt()))sample(false);
        });
        connect(clip,&QComboBox::activated,this,[this]{if(enabled->isChecked())sample(false);});
        connect(contacts,&QCheckBox::toggled,this,[this](bool on){shell.settingsStore->setValue("viewport/edgeClasses",on,"page");});
        connect(fit,&QPushButton::clicked,this,[this]{shell.viewport->fit();});local();
    }
    // Constraints with one surface are drawn under the first of them, so it
    // stays while any of them is ticked.
    void publishVisible() {
        QVariantList visible;
        for(int i=0;i<list->count();++i)if(list->item(i)->checkState()==Qt::Checked) {
            const int number=list->item(i)->data(Qt::UserRole).toInt();
            for(int shown:{number,drawnAs.value(number,number)})if(!visible.contains(shown))visible<<shown;
        }
        shell.viewport->setProperty("constraintVisible",visible);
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
        // A file sets its own layout after the engine has already shown all
        // constraints, so follow the engine until this panel has sent something.
        QString layout;
        if(preview.value("enabled").toBool()&&preview.value("automatic").toBool()) {
            for(const auto &v:preview.value("selection").toArray())layout+=v.toString()+",";
            layout+="/"+preview.value("clip").toString()+"/"+preview.value("requested_resolution").toString();
        }
        if(catalogKey!=key||(!layout.isEmpty()&&layout!=defaultKey)) {
            QSignalBlocker blocked(list),blockedClip(clip);list->clear();clip->clear();clip->addItem("Automatic",-1);clip->addItem("None",0);
            const bool configured=preview.contains("selection");
            const auto selection=preview.value("selection").toArray();int chosen=0;
            for(const auto &v:catalog) {
                const auto c=v.toObject();const int number=c.value("number").toString().toInt();
                const bool drawable=c.value("drawable").toBool(true);
                const QString text=QString("Constraint %1%2 (%3)").arg(number).arg(c.value("name").toString().isEmpty()?"":" — "+c.value("name").toString()).arg(c.value("sense").toString());
                auto item=new QListWidgetItem(text,list);item->setData(Qt::UserRole,number);item->setData(Qt::UserRole+1,text);item->setForeground(color(number));
                item->setCheckState(drawable&&(configured?selection.contains(QString::number(number)):chosen<16)?Qt::Checked:Qt::Unchecked);
                chosen+=item->checkState()==Qt::Checked;
                if(!drawable) {
                    item->setFlags(item->flags()&~(Qt::ItemIsEnabled|Qt::ItemIsUserCheckable));
                    item->setText(text+", cannot be drawn");
                    item->setToolTip("The formula uses values of mesh elements, so it has no surface of its own.");
                }
                if(drawable&&c.value("sense").toString()!="equality")clip->addItem("Constraint "+QString::number(number),number+1);
            }
            clip->setCurrentIndex(qMax(0,clip->findData(configured?preview.value("clip").toString().toInt():-1)));
            if(configured)resolution->setValue(preview.value("requested_resolution").toString(preview.value("resolution").toString()).toInt());
            list->setMaximumHeight(qBound(60,24*list->count()+8,150));
            catalogKey=key;defaultKey=layout;
        }
        drawnAs.clear();sampled.clear();
        if(preview.value("enabled").toBool()) {
            for(const auto &v:preview.value("coincident").toArray())
                drawnAs.insert(v.toObject().value("number").toString().toInt(),v.toObject().value("drawn_as").toString().toInt());
            for(const auto &v:preview.value("selection").toArray())sampled<<v.toString().toInt();
        }
        {
            QSignalBlocker blocked(list);
            for(int i=0;i<list->count();++i) {
                auto item=list->item(i);const int number=item->data(Qt::UserRole).toInt();
                if(!(item->flags()&Qt::ItemIsEnabled))continue;
                const auto text=item->data(Qt::UserRole+1).toString()+(drawnAs.contains(number)?QString(", same surface as %1").arg(drawnAs.value(number)):QString());
                if(item->text()!=text)item->setText(text);
            }
        }
        publishVisible();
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
            QStringList guards;for(const auto &v:preview.value("clipped_by").toArray())guards<<v.toString();
            note->setText(QString("%1 display triangles · %2 cells per axis. %3%4Refresh after editing constraint formulas. These are approximate display surfaces.")
                .arg(preview.value("triangle_count").toString()).arg(preview.value("resolution").toString())
                .arg(preview.value("truncated").toBool()?"Preview exceeds display limits; lower resolution or select fewer constraints. ":
                     preview.value("resolution").toString().toInt()<resolution->value()?"Resolution reduced to fit complete surfaces. ":"")
                .arg(guards.isEmpty()?QString():QString("Cut at constraint%1 %2. ").arg(guards.size()>1?"s":"",guards.join(", "))));
        }else note->setText("Select constraints and turn on Show. Preferences > Viewport sets whether a model shows them when it loads. Scalar parameter changes refresh the preview; mesh motion uses the cached surfaces.");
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
    if(viewport.property("constraintOutline").toBool()) {
        const auto &edges=outline(snapshot.constraintFacets);QVector<float> rims;
        for(int i=0;i<edges.numbers.size();++i) {
            if(!visible.contains(edges.numbers[i]))continue;
            const auto rgb=color(edges.numbers[i]);
            for(int end=0;end<2;++end)rims<<float(edges.points[6*i+3*end])<<float(edges.points[6*i+3*end+1])<<float(edges.points[6*i+3*end+2])
                <<0.f<<0.f<<0.f<<float(rgb.redF())<<float(rgb.greenF())<<float(rgb.blueF())<<0.f;
        }
        if(!rims.isEmpty())renderer.paintGuides(rims,GL_LINES,1.f,camera,projection,clip);
    }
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

#include "theme.h"
#include "enginesectionpanel.h"
#include "viewport.h"
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <cmath>

namespace {
const int kOffsetSteps=1000;
QPushButton *smallButton(const QString &text,const QString &tip,QWidget *parent)
{
    auto b=new QPushButton(text,parent);b->setToolTip(tip);b->setAccessibleName(tip);
    b->setAutoDefault(false);b->setFocusPolicy(Qt::NoFocus);
    b->setMinimumWidth(0);
    Theme::setRole(b,"command");
    b->setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);
    return b;
}
QDoubleSpinBox *spin(double lo,double hi,int decimals,const QString &name,QWidget *parent)
{
    auto s=new QDoubleSpinBox(parent);s->setRange(lo,hi);s->setDecimals(decimals);s->setKeyboardTracking(false);
    s->setObjectName(name);s->setAccessibleName(name);s->setButtonSymbols(QAbstractSpinBox::UpDownArrows);
    return s;
}
}

EngineSectionPanel::EngineSectionPanel(Viewport *parent):QFrame(parent),viewport(parent)
{
    setObjectName("sectionPanel");setFrameShape(QFrame::StyledPanel);setAutoFillBackground(true);
    setAttribute(Qt::WA_NoMousePropagation);   // a click in the panel must never orbit the camera
    auto grid=new QGridLayout(this);grid->setContentsMargins(8,6,8,6);grid->setHorizontalSpacing(6);grid->setVerticalSpacing(4);
    int row=0;
    title=new QLabel(this);title->setStyleSheet("font-weight:600");
    auto off=smallButton("Off","Turn the section plane off (clip_view off)",this);off->setObjectName("sectionPanelOff");
    grid->addWidget(title,row,0,1,3);grid->addWidget(off,row,3);++row;
    connect(off,&QPushButton::clicked,this,[this]{viewport->setSection(false);});

    // Orientation presets.
    auto presets=new QHBoxLayout;
    const char *axisNames[3]={"X","Y","Z"};
    for(int k=0;k<3;++k) {
        auto b=smallButton(axisNames[k],QString("Plane perpendicular to %1, through the model centre").arg(axisNames[k]),this);
        b->setObjectName(QString("sectionPanelAxis%1").arg(k));presets->addWidget(b);
        connect(b,&QPushButton::clicked,this,[this,k]{viewport->sectionChoice(k);});
    }
    auto view=smallButton("View","Plane facing the camera, through the model centre",this);view->setObjectName("sectionPanelView");
    auto flip=smallButton("Flip","Keep the other side",this);flip->setObjectName("sectionPanelFlip");
    auto square=smallButton("Square","Snap the normal to the nearest world axis, keeping the plane through its current centre",this);square->setObjectName("sectionPanelSquare");
    presets->addWidget(view);presets->addWidget(flip);presets->addWidget(square);presets->addStretch();
    connect(square,&QPushButton::clicked,this,[this]{double pivot[3];viewport->sectionAnchorPoint(pivot);viewport->applySectionPlane(Section::snappedToAxis(viewport->sectionPlaneState(),pivot));});
    connect(view,&QPushButton::clicked,this,[this]{viewport->sectionChoice(3);});
    connect(flip,&QPushButton::clicked,this,[this]{viewport->sectionChoice(4);});
    grid->addWidget(new QLabel("Normal to",this),row,0);grid->addLayout(presets,row,1,1,3);++row;

    // Exact normal.
    grid->addWidget(new QLabel("Normal",this),row,0);
    auto normals=new QHBoxLayout;
    for(int k=0;k<3;++k) {
        normal[k]=spin(-1e6,1e6,6,QString("sectionNormal%1").arg(axisNames[k]),this);normal[k]->setPrefix(QString("%1 ").arg(axisNames[k]));
        normals->addWidget(normal[k]);
        connect(normal[k],QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[this]{if(!updating)applyNormal();});
    }
    grid->addLayout(normals,row,1,1,3);++row;

    // Rotation by angle.
    azimuth=spin(-180,180,2,"sectionAzimuth",this);azimuth->setSuffix(QString::fromUtf8(" \xC2\xB0"));azimuth->setWrapping(true);
    elevation=spin(-90,90,2,"sectionElevation",this);elevation->setSuffix(QString::fromUtf8(" \xC2\xB0"));
    azimuthSlider=new QSlider(Qt::Horizontal,this);azimuthSlider->setRange(-1800,1800);azimuthSlider->setObjectName("sectionAzimuthSlider");
    elevationSlider=new QSlider(Qt::Horizontal,this);elevationSlider->setRange(-900,900);elevationSlider->setObjectName("sectionElevationSlider");
    azimuthSlider->setAccessibleName("Section azimuth");elevationSlider->setAccessibleName("Section elevation");
    grid->addWidget(new QLabel("Azimuth",this),row,0);grid->addWidget(azimuthSlider,row,1,1,2);grid->addWidget(azimuth,row,3);++row;
    grid->addWidget(new QLabel("Elevation",this),row,0);grid->addWidget(elevationSlider,row,1,1,2);grid->addWidget(elevation,row,3);++row;
    azimuth->setToolTip("Direction of the normal in the XY plane, from +X toward +Y");
    elevation->setToolTip("Tilt of the normal out of the XY plane, toward +Z");
    connect(azimuth,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[this]{if(!updating)applyAngles(true);});
    connect(elevation,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[this]{if(!updating)applyAngles(true);});
    for(auto slider:{azimuthSlider,elevationSlider}) {
        // sliderMoved precedes valueChanged. Preview the new thumb position.
        connect(slider,&QSlider::sliderMoved,this,[this]{
            if(updating)return;
            QSignalBlocker a(azimuth),e(elevation);
            azimuth->setValue(azimuthSlider->sliderPosition()/10.);elevation->setValue(elevationSlider->sliderPosition()/10.);
            applyAngles(false);
        });
        connect(slider,&QSlider::sliderReleased,this,[this]{viewport->sectionEditing=false;applyAngles(true);});
        connect(slider,&QSlider::valueChanged,this,[this,slider]{   // keyboard / wheel
            if(updating || slider->isSliderDown())return;
            QSignalBlocker a(azimuth),e(elevation);
            azimuth->setValue(azimuthSlider->sliderPosition()/10.);elevation->setValue(elevationSlider->sliderPosition()/10.);
            applyAngles(true);
        });
    }

    // Rotation about world axes.
    step=spin(0.1,180,1,"sectionStep",this);step->setValue(15);step->setSuffix(QString::fromUtf8(" \xC2\xB0"));
    step->setToolTip("Step for the rotate buttons");
    auto rotates=new QHBoxLayout;
    for(int k=0;k<3;++k) {
        auto minus=smallButton(QString::fromUtf8("\xE2\x88\x92%1").arg(axisNames[k]),QString("Rotate the plane about the %1 axis, negative").arg(axisNames[k]),this);
        auto plus=smallButton(QString("+%1").arg(axisNames[k]),QString("Rotate the plane about the %1 axis, positive").arg(axisNames[k]),this);
        minus->setObjectName(QString("sectionRotate%1Minus").arg(axisNames[k]));plus->setObjectName(QString("sectionRotate%1Plus").arg(axisNames[k]));
        rotates->addWidget(minus);rotates->addWidget(plus);
        connect(minus,&QPushButton::clicked,this,[this,k]{rotate(k,-1);});
        connect(plus,&QPushButton::clicked,this,[this,k]{rotate(k,1);});
    }
    grid->addWidget(new QLabel("Rotate",this),row,0);grid->addLayout(rotates,row,1,1,2);grid->addWidget(step,row,3);++row;

    // Exact position.
    offset=spin(-1e9,1e9,9,"sectionOffset",this);offset->setToolTip("Signed distance of the plane from the origin along the unit normal, in model units");
    offsetSlider=new QSlider(Qt::Horizontal,this);offsetSlider->setRange(0,kOffsetSteps);offsetSlider->setObjectName("sectionOffsetSlider");
    offsetSlider->setAccessibleName("Section position");
    auto back=smallButton(QString(),"Move the plane against its normal by 2% of the model size",this);back->setObjectName("sectionNudgeBack");
    auto fwd=smallButton(QString(),"Move the plane along its normal by 2% of the model size",this);fwd->setObjectName("sectionNudgeForward");
    Theme::setRole(back,"command","arrow-left");Theme::setRole(fwd,"command","arrow-right");
    auto centre=smallButton("Centre","Put the plane through the model centre",this);centre->setObjectName("sectionCentre");
    grid->addWidget(new QLabel("Position",this),row,0);grid->addWidget(offsetSlider,row,1,1,3);++row;
    auto exact=new QHBoxLayout;exact->addWidget(back);exact->addWidget(offset,1);exact->addWidget(fwd);exact->addWidget(centre);
    grid->addLayout(exact,row,1,1,3);++row;
    connect(offset,QOverload<double>::of(&QDoubleSpinBox::valueChanged),this,[this](double v){if(!updating)applyOffset(v,true);});
    connect(offsetSlider,&QSlider::sliderMoved,this,[this](int v){
        if(updating)return;
        double lo,hi;const auto u=Section::unitized(viewport->sectionPlaneState());
        double l[3],h[3];viewport->sectionExtent(l,h);Section::offsetRange(u,l,h,&lo,&hi);
        const double d=lo+(hi-lo)*v/kOffsetSteps;{QSignalBlocker b(offset);offset->setValue(d);}applyOffset(d,false);
    });
    connect(offsetSlider,&QSlider::sliderReleased,this,[this]{viewport->sectionEditing=false;applyOffset(offset->value(),true);});
    connect(offsetSlider,&QSlider::valueChanged,this,[this](int v){
        if(updating || offsetSlider->isSliderDown())return;
        double lo,hi,l[3],h[3];viewport->sectionExtent(l,h);Section::offsetRange(viewport->sectionPlaneState(),l,h,&lo,&hi);
        applyOffset(lo+(hi-lo)*v/kOffsetSteps,true);
    });
    auto nudge=[this](double sign){
        double lo,hi,l[3],h[3];viewport->sectionExtent(l,h);Section::offsetRange(viewport->sectionPlaneState(),l,h,&lo,&hi);
        const double extent=hi-lo;applyOffset(Section::unitized(viewport->sectionPlaneState()).offset+sign*extent*0.02,true);
    };
    connect(back,&QPushButton::clicked,this,[nudge]{nudge(-1);});
    connect(fwd,&QPushButton::clicked,this,[nudge]{nudge(1);});
    connect(centre,&QPushButton::clicked,this,[this]{
        double l[3],h[3];viewport->sectionExtent(l,h);const auto u=Section::unitized(viewport->sectionPlaneState());
        double d=0;for(int k=0;k<3;++k)d+=u.normal[k]*(l[k]+h[k])/2;applyOffset(d,true);
    });

    status=new QLabel(this);status->setWordWrap(true);status->setStyleSheet("color:palette(mid)");
    grid->addWidget(status,row,0,1,4);++row;
    others=new QLabel(this);others->setWordWrap(true);others->setObjectName("sectionOthersNote");
    clearOthers=smallButton("Clear others","Zero the other engine clip planes so only this section cuts",this);clearOthers->setObjectName("sectionClearOthers");
    Theme::setRole(clearOthers,"caution");
    grid->addWidget(others,row,0,1,3);grid->addWidget(clearOthers,row,3);++row;
    connect(clearOthers,&QPushButton::clicked,this,[this]{viewport->clearForeignSectionPlanes();});
    for(auto slider:{azimuthSlider,elevationSlider,offsetSlider}) {
        connect(slider,&QSlider::sliderPressed,this,[this]{viewport->sectionEditing=true;});
        connect(slider,&QSlider::sliderReleased,this,[this]{viewport->sectionEditing=false;});
    }
    hide();
}

void EngineSectionPanel::reposition()
{
    adjustSize();
    move(16,qMax(16,viewport->height()-height()-56));
    // Keep clear of the top-left HUD; sit at the right edge when the viewport is wide enough.
    if(viewport->width()>width()+260)move(viewport->width()-width()-16,qMin(120,qMax(16,viewport->height()-height()-16)));
}

void EngineSectionPanel::refresh()
{
    if(!viewport->sectionEnabled){hide();return;}
    updating=true;
    const auto plane=viewport->sectionPlaneState();const auto u=Section::unitized(plane);
    double l[3],h[3];viewport->sectionExtent(l,h);double lo=0,hi=0;Section::offsetRange(u,l,h,&lo,&hi);
    double az=0,el=0;Section::anglesOf(u,&az,&el);
    title->setText(QString("Section plane %1").arg(viewport->presentation.sectionPlane));
    for(int k=0;k<3;++k){QSignalBlocker b(normal[k]);normal[k]->setValue(u.normal[k]);}
    {QSignalBlocker a(azimuth),e(elevation),as(azimuthSlider),es(elevationSlider);
     azimuth->setValue(az);elevation->setValue(el);azimuthSlider->setValue(qRound(az*10));elevationSlider->setValue(qRound(el*10));}
    {QSignalBlocker o(offset),s(offsetSlider);
     offset->setValue(u.offset);
     offsetSlider->setValue(hi>lo?qBound(0,qRound((u.offset-lo)/(hi-lo)*kOffsetSteps),kOffsetSteps):0);}
    status->setText(QString("Keeps normal \xC2\xB7 x \xE2\x89\xA4 position (%1 .. %2 spans the model). In the view: drag the straight arrow to slide, the curved arrows to rotate (Shift snaps 15 degrees); double-click the straight arrow to flip, a curved one to square up; Esc cancels a drag.")
                    .arg(lo,0,'g',6).arg(hi,0,'g',6));
    const auto foreign=viewport->sectionForeignPlanes();
    QStringList names;for(int p:foreign)names<<QString::number(p);
    others->setVisible(!foreign.isEmpty());clearOthers->setVisible(!foreign.isEmpty());
    if(!foreign.isEmpty())others->setText(QString("Engine clip plane(s) %1 also cut the model.").arg(names.join(", ")));
    updating=false;
    show();raise();reposition();
}

void EngineSectionPanel::applyNormal()
{
    const double n[3]={normal[0]->value(),normal[1]->value(),normal[2]->value()};
    double pivot[3];viewport->sectionAnchorPoint(pivot);
    const auto next=Section::withNormal(viewport->sectionPlaneState(),n,pivot);
    if(Section::normalLength(next)<=0 || (n[0]==0 && n[1]==0 && n[2]==0)){refresh();return;}
    viewport->applySectionPlane(next);
}

void EngineSectionPanel::applyAngles(bool commit)
{
    double pivot[3];viewport->sectionAnchorPoint(pivot);
    const bool slider=azimuthSlider->isSliderDown() || elevationSlider->isSliderDown();
    const double az=slider?azimuthSlider->sliderPosition()/10.:azimuth->value(),el=slider?elevationSlider->sliderPosition()/10.:elevation->value();
    const auto next=Section::withAngles(viewport->sectionPlaneState(),az,el,pivot);
    if(commit)viewport->applySectionPlane(next);else viewport->previewSectionPlane(next);
}

void EngineSectionPanel::applyOffset(double distance,bool commit)
{
    const auto next=Section::withDistance(viewport->sectionPlaneState(),distance);
    if(commit)viewport->applySectionPlane(next);else viewport->previewSectionPlane(next);
}

void EngineSectionPanel::rotate(int axis,double sign)
{
    double pivot[3];viewport->sectionAnchorPoint(pivot);
    viewport->applySectionPlane(Section::rotatedAbout(viewport->sectionPlaneState(),axis,sign*step->value(),pivot));
}

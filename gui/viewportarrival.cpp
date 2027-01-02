// D-313: how a model arrives in the Evolve view, leaves it, and moves when the
// panels around it open. Presentation only (D-003): the snapshot, the camera
// and the engine are never touched, and the last frame is the ordinary picture.
#include "viewport.h"
#include "motion.h"
#include "motionwidgets.h"
#include "navigation.h"
#include "theme.h"
#include "viewporthud.h"
#include <QPainter>
#include <QTimer>
#include <QVector4D>
#include <cmath>

namespace {
// How long an outgoing picture waits for the next model before it leaves alone.
constexpr int HoldMilliseconds=400;
// The front rises a little to the right, so it never lines up with a flat edge.
constexpr double FrontTilt=14*3.14159265358979323846/180;
// Resizes this soon after expectReframe() belong to it.
constexpr int ReframeWindow=150;
QPointF centreInWindow(const QWidget *w) { return w->mapTo(w->window(),QPointF(0,0))+QPointF(w->width()/2.,w->height()/2.); }
double spanOf(const QWidget *w) { return qMax(1,qMin(w->width(),w->height())); }
}

void Viewport::startArrivals()
{
    arrivals=true;
    arrivalTime.start();
    departureHold=new QTimer(this);
    departureHold->setSingleShot(true);
    connect(departureHold,&QTimer::timeout,this,[this] {
        // No model followed: the picture fades to the empty view.
        if(outgoing.isNull() || departure.running()) return;
        departure.start(Motion::exitDuration(Motion::Emphasis));
        if(!departure.running()) endDeparture();
        update();
    });
    // One step per presented frame; the next frame is asked for only while
    // something still moves.
    connect(this,&QOpenGLWidget::frameSwapped,this,[this] {
        if(hud) hud->applyArrival();
        if(arriving() && !arrivalHeld) update();
    });
}

bool Viewport::canArrive() const { return cameraMode==CameraMode::Engine && canAnimate(); }

bool Viewport::canAnimate() const
{
    return arrivals && Motion::mode()!=Motion::Mode::Off && isVisible() && isValid() &&
        !(window()->windowState()&Qt::WindowMinimized) && failure.isEmpty();
}

bool Viewport::arriving() const { return arrival.running() || departure.running(); }
bool Viewport::presentsModel() const { return hasSnapshot() || !outgoing.isNull(); }

// Keeps the picture of the model that is about to go.
void Viewport::beginDeparture()
{
    arrivalDrawn=false;
    if(!outgoing.isNull() || !scene.valid || !canArrive()) return;
    const auto image=grabFramebuffer();
    if(image.isNull()) return;
    outgoing=QPixmap::fromImage(image);
    outgoingCentre=centreInWindow(this);
    outgoingCube=presentation.showCube && scene.spaceDimension==3 && !camera.isEmpty();
    if(outgoingCube) outgoingTurn=camera.decompose();
    departure.stop();
    departureHold->start(HoldMilliseconds);
}

void Viewport::endDeparture()
{
    departure.stop();
    if(departureHold) departureHold->stop();
    outgoing=QPixmap();
}

void Viewport::beginArrival()
{
    const bool followed=!outgoing.isNull();
    const bool same=!modelSource.isEmpty() && modelSource==shownSource;
    shownSource=modelSource;
    arrivalDrawn=false;
    Motion::finish(this,"reframe");
    if(!canArrive() || (same && !followed)) { finishArrival(); return; }
    departureHold->stop();
    // The cube and the control bar stay where they are while models change.
    cubeStays=followed && outgoingCube && presentation.showCube && scene.spaceDimension==3;
    barStays=followed;
    if(followed) departure.start(Motion::duration(same?Motion::Standard:Motion::Emphasis));
    if(same) { arrival.stop(); shown=Entrance::Frame(); return; }
    const bool reduced=Motion::mode()==Motion::Mode::Reduced;
    arrival.start(Motion::duration(Motion::Entrance,!reduced));
    shown=arrival.running()?Entrance::at(0,reduced):Entrance::Frame();
}

void Viewport::arriveAfter(QWidget *page)
{
    if(!page || !arrival.running()) return;
    holdArrival(true);
    // A newer change may have taken this one's place.
    // A widget still counts as alive while it says it is destroyed.
    connect(page,&QObject::destroyed,this,[this](QObject *gone) {
        if(auto next=Motion::crossfadeOverlay(window()); next && next!=gone) arriveAfter(next);
        else holdArrival(false);
    });
}

void Viewport::knowSource(const QString &source)
{
    if(!canArrive() || source==shownSource) return;
    beginDeparture();
    shownSource=source;
}

void Viewport::presentDesign()
{
    // The Design page is not on screen yet: setCameraMode() comes back here.
    if(cameraMode!=CameraMode::Local) { designArrives=true; return; }
    designArrives=false;
    finishArrival();
    // Reduced: the page change already fades, and nothing is added to it.
    if(!canAnimate() || Motion::mode()==Motion::Mode::Reduced) return;
    cubeStays=barStays=true;
    outgoingTurn=camera.decompose();
    arrival.start(Motion::duration(Motion::Entrance,true));
    if(!arrival.running()) { cubeStays=barStays=false; return; }
    shown=Entrance::design(0);
    arriveAfter(Motion::crossfadeOverlay(window()));
    update();
}

QImage Viewport::sceneWithoutCube()
{
    cubeApart=true;
    const auto image=grabFramebuffer();
    cubeApart=false;
    return image;
}

QPixmap Viewport::cubePicture(QRectF *area) const
{
    if(arriving() || !presentation.showCube || !activeScene().valid || camera.isEmpty() || activeScene().spaceDimension!=3) return {};
    const auto layout=ViewCube::layout(rect());
    const QRect box=layout.cube.united(layout.home).united(layout.rollLeft).united(layout.rollRight).adjusted(-24,-24,24,24).toAlignedRect()&rect();
    const double dpr=devicePixelRatioF();
    QPixmap picture((QSizeF(box.size())*dpr).toSize());
    picture.setDevicePixelRatio(dpr);
    picture.fill(Qt::transparent);
    QPainter painter(&picture);
    painter.translate(-box.topLeft());
    ViewCube::paint(painter,camera.decompose().rotation,layout,Theme::tokens(Theme::current()),{},presentation.showTriad);
    *area=box;
    return picture;
}

void Viewport::holdArrival(bool on)
{
    if(arrivalHeld==on) return;
    arrivalHeld=on;
    update();
}

void Viewport::finishArrival()
{
    const bool was=arriving() || !outgoing.isNull();
    arrival.stop();
    arrivalHeld=false;
    shown=Entrance::Frame();
    cubeStays=barStays=false;
    endDeparture();
    Motion::finish(this,"reframe");
    reframe=0;
    if(hud) hud->applyArrival();
    if(was) update();
}

void Viewport::stepArrival()
{
    if(arrivalHeld) return;
    const double now=arrivalTime.isValid()?arrivalTime.nsecsElapsed()/1e6:0;
    if(arrival.running()) {
        arrival.advance(now);
        shown=!arrival.running()?Entrance::Frame():cameraMode==CameraMode::Local?Entrance::design(arrival.progress()):
            Entrance::at(arrival.progress(),Motion::mode()==Motion::Mode::Reduced);
        if(!arrival.running()) cubeStays=barStays=false;
    }
    if(departure.running() && !departure.advance(now)) endDeparture();
}

QMatrix4x4 Viewport::restingProjection() const
{
    const double aspect=double(qMax(1,height()))/qMax(1,width());
    return presentation.perspective?camera.perspectiveProjection(aspect):camera.projection(aspect);
}

// The picture's own movement, in window units after the projection, so picks
// and labels follow what is drawn.
QMatrix4x4 Viewport::arrivalTransform() const
{
    QMatrix4x4 post;
    if(reframe>0) {
        const double grow=1+(reframeSpan/spanOf(this)-1)*reframe;
        const QPointF away=(reframeCentre-centreInWindow(this))*reframe;
        post.translate(float(2*away.x()/qMax(1,width())),float(-2*away.y()/qMax(1,height())));
        post.scale(float(grow),float(grow),1);
    }
    if(shown.scale<1) {
        double centre[3];sceneCentre(centre);
        const auto at=restingProjection()*camera.modelView()*QVector4D(float(centre[0]),float(centre[1]),float(centre[2]),1);
        if(at.w()>0) {
            const float x=at.x()/at.w(),y=at.y()/at.w();
            post.translate(x,y);post.scale(float(shown.scale),float(shown.scale),1);post.translate(-x,-y);
        }
    }
    return post;
}

static QPointF cornerInWindow(const QWidget *w) { return w->mapTo(w->window(),QPointF(w->width(),w->height())); }

// Called before a panel beside the view opens or closes: the picture glides
// from where it stands to where the new size puts it.
void Viewport::expectReframe()
{
    if(!canArrive() || !scene.valid || Motion::duration(Motion::Emphasis,true)<=0) return;
    reframeStart=QPointF(centreInWindow(this)*(1-reframe)+reframeCentre*reframe);
    reframeStartSpan=spanOf(this)*(1-reframe)+reframeSpan*reframe;
    reframeStartCorner=cornerInWindow(this)+(reframeCorner-cornerInWindow(this))*reframe;
    reframeExpected=true;
    QTimer::singleShot(ReframeWindow,this,[this] { reframeExpected=false; });
}

void Viewport::reframeAfterResize()
{
    if(!reframeExpected) return;
    Motion::finish(this,"reframe");
    reframeCentre=reframeStart;
    reframeSpan=reframeStartSpan;
    reframeCorner=reframeStartCorner;
    reframe=1;
    Motion::animate(this,"reframe",1.0,0.0,Motion::duration(Motion::Emphasis,true),Motion::inOut(),
        [this](const QVariant &v) { reframe=v.toDouble(); if(hud) hud->applyArrival(); update(); });
    if(hud) hud->applyArrival();
}

QPoint Viewport::barShift() const
{
    if(reframe<=0) return {};
    return QPointF((reframeCentre.x()-centreInWindow(this).x())*reframe,(reframeCorner.y()-cornerInWindow(this).y())*reframe).toPoint();
}

double Viewport::barDrop() const
{
    if(Motion::mode()!=Motion::Mode::Full) return 0;
    if(cameraMode==CameraMode::Local) return 0;
    if(!scene.valid && departure.running()) return Motion::easeInOutCubic(departure.progress());
    return arrival.running() && !barStays?1-shown.controls:0;
}

void Viewport::paintArrival()
{
    if(!arrival.running()) return;
    if(cameraMode==CameraMode::Local) {
        const auto &t=Theme::tokens(Theme::current());
        sceneRenderer.designFront={shown.sweep?arrivalFront():QVector3D(),shown.sweep?float(shown.wire):2.f,float(shown.film),t.accent};
        return;
    }
    SceneRenderer::Reveal reveal;
    reveal.wire=shown.wire;reveal.film=shown.film;reveal.sweep=shown.sweep;
    const auto &t=Theme::tokens(Theme::current());
    const bool gradient=presentation.gradientBackground && presentation.lighting==ViewPresentation::Lighting::Studio;
    const auto flat=QColor::fromRgbF(designClear[0],designClear[1],designClear[2]);
    reveal.top=gradient?t.viewportTop:flat;reveal.bottom=gradient?t.viewportBottom:flat;
    // Between the accent and the text colour: clear on both backgrounds.
    const auto mix=[](const QColor &a,const QColor &b,double p) {
        return QColor::fromRgbF(float(a.redF()+(b.redF()-a.redF())*p),float(a.greenF()+(b.greenF()-a.greenF())*p),float(a.blueF()+(b.blueF()-a.blueF())*p));
    };
    reveal.outline=mix(t.accent,t.text,.3);
    const double dpr=devicePixelRatioF();
    reveal.pixels=QSize(qRound(width()*dpr),qRound(height()*dpr));
    reveal.line=arrivalFront();
    sceneRenderer.paintReveal(reveal,camera,projectionMatrix(),dpr);
}

QVector3D Viewport::arrivalFront() const
{
    const double dpr=devicePixelRatioF();
    // The front runs along `up` from the model's foot to its top.
    const double ux=std::sin(FrontTilt),uy=std::cos(FrontTilt);
    double low[3],high[3],from=INFINITY,to=-INFINITY;
    const auto reach=[&](double x,double y) { const double s=ux*x+uy*y;from=qMin(from,s);to=qMax(to,s); };
    const double w=qRound(width()*dpr),h=qRound(height()*dpr);
    if(activeScene().bounds(low,high)) {
        const auto clip=projectionMatrix()*camera.modelView();
        for(int i=0;i<8;++i) {
            const auto v=clip*QVector4D(float(i&1?high[0]:low[0]),float(i&2?high[1]:low[1]),float(i&4?high[2]:low[2]),1);
            if(v.w()>0) reach((v.x()/v.w()+1)*w/2,(v.y()/v.w()+1)*h/2);
        }
    }
    const double windowTo=ux*w+uy*h;
    from=qBound(0.0,from,windowTo);to=qBound(0.0,to,windowTo);
    if(!(to-from>16)) { from=0;to=windowTo; }
    return QVector3D(float(ux/(to-from)),float(uy/(to-from)),float(-from/(to-from)));
}

void Viewport::paintDeparture(QPainter &painter)
{
    if(outgoing.isNull()) return;
    painter.save();
    if(scene.valid && cubeStays) {
        const auto layout=ViewCube::layout(rect());
        const auto keep=layout.cube.united(layout.home).united(layout.rollLeft).united(layout.rollRight).adjusted(-6,-6,6,6);
        painter.setClipRegion(QRegion(rect())-QRegion(keep.toAlignedRect()));
    }
    painter.setOpacity(departure.running()?1-Motion::easeInOutCubic(departure.progress()):1);
    painter.drawPixmap(outgoingCentre-centreInWindow(this)+QPointF(rect().width()-outgoing.deviceIndependentSize().width(),
        rect().height()-outgoing.deviceIndependentSize().height())/2,outgoing);
    painter.restore();
}

void Viewport::paintArrivingCube(QPainter &painter,const CameraParts &parts,const ViewCube::Layout &layout,bool axes)
{
    const auto &tokens=Theme::tokens(Theme::current());
    const auto hit=cubeHit(property("cubeHoverPixel").toPoint());
    if(reframe>0) {
        // A growing view takes the cube along. In a shrinking one the cube
        // fades in at its new corner, since the panel now covers the old one.
        const double shift=(reframeCorner.x()-cornerInWindow(this).x())*reframe;
        if(shift<0) painter.translate(shift,0);
        else if(shift>0) painter.setOpacity(painter.opacity()*(1-reframe));
    }
    if(arrival.running() && cubeStays) {
        const auto turned=Navigation::interpolate(outgoingTurn,parts,Motion::easeInOutCubic(Entrance::span(arrival.progress(),0,.6)));
        ViewCube::paint(painter,turned.rotation,layout,tokens,hit,axes);
    }
    else ViewCube::paint(painter,parts.rotation,layout,tokens,hit,axes,arrival.running()?&shown:nullptr);
}

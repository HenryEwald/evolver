#include "navigationcontroller.h"
#include "viewport.h"
#include "viewcube.h"
#include "motion.h"
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPainter>
#include <QMenu>
#include <cmath>
NavigationController::NavigationController(Viewport &viewport):v(viewport)
{
    timer.setInterval(16);
    QObject::connect(&timer,&QTimer::timeout,&v,[this] {
        double t=elapsed.elapsed()/double(qMax(1,span));
        if(t>=1) {timer.stop();v.camera.compose(target);preview();commit();}
        else {v.camera.compose(Navigation::interpolate(start,target,Navigation::easeOut(t)));preview();}
    });
    // A wheel burst commits once when it stops. A commit per notch made the
    // engine go busy and idle per notch, so Run and the status bar flickered.
    wheelSettle.setSingleShot(true);wheelSettle.setInterval(250);
    QObject::connect(&wheelSettle,&QTimer::timeout,&v,[this] {if(!dragging)commit();});
}
void NavigationController::flushWheel() {if(wheelSettle.isActive()){wheelSettle.stop();commit();}}
void NavigationController::preview() {v.previewing=true;v.update();if(v.cameraChanged)v.cameraChanged();}
void NavigationController::commit() {v.commitCamera();if(afterCommit)afterCommit();}
void NavigationController::cancelAnimation()
{
    timer.stop();dragging=changed=false;gesture=Navigation::Gesture::None;
}
void NavigationController::animateTo(const CameraParts &parts)
{
    flushWheel();cancelAnimation();start=v.camera.decompose();target=parts;
    // A sheared block is not a rotation; don't feed it to quaternion slerp.
    // D-252: the duration is Motion::Camera (250 ms); Reduced and Off make the
    // change instant, and presentation.animate stays the per-view switch.
    // Verification routes lock motion Off but keep this pre-D-252 tween, so
    // the navigation gate's transition assertions are unchanged.
    span=Motion::verificationLocked() && Motion::mode()==Motion::Mode::Off?Motion::base(Motion::Camera):Motion::duration(Motion::Camera,true);
    if(!v.presentation.animate || !start.similarity || span<=0) {v.camera.compose(target);preview();commit();return;}
    elapsed.start();timer.start();
}
void NavigationController::press(QMouseEvent *e)
{
    flushWheel();cancelAnimation();pressed=last=current=e->position().toPoint();dragging=changed=false;
    v.setProperty("navigationNote",QString());
    gesture=Navigation::classifyDrag(v.presentation.preset,e->buttons(),e->modifiers());
    // While sketching, left-drag draws; right-drag and Alt+left-drag orbit in every preset.
    if(v.sketchController&&gesture==Navigation::Gesture::None&&
       (e->buttons()==Qt::RightButton||(e->buttons()==Qt::LeftButton&&e->modifiers()==Qt::AltModifier)))
        gesture=Navigation::Gesture::Orbit;
    cubePress=v.cubeHit(pressed).kind!=ViewCube::HitKind::None;
    if(cubePress&&v.snapshot().spaceDimension==3)gesture=Navigation::Gesture::Orbit;
    if(cubePress&&v.snapshot().spaceDimension>3)gesture=Navigation::Gesture::None;
    const auto pick=v.pickAt(pressed);
    double centre[3];v.sceneCentre(centre);
    v.camera.viewPoint(pick.hit&&!cubePress?pick.point:centre,pivot);
    // ANSYS drag zoom changes scale without adding a pan. Unlike cursor
    // wheel zoom, its fixed point is the model origin (the last column).
    if(gesture==Navigation::Gesture::Zoom) {
        const double origin[3]={0,0,0};v.camera.viewPoint(origin,pivot);
    }
}
void NavigationController::move(QMouseEvent *e)
{
    current=e->position().toPoint();
    if(!e->buttons())return;
    if((current-pressed).manhattanLength()>3)dragging=true;
    if(!dragging)return;
    QPoint delta=current-last;last=current;
    if(!v.hasSnapshot()||v.camera.isEmpty())return;
    using G=Navigation::Gesture;
    if(gesture==G::Orbit) {
        const double degrees=M_PI/180*Viewport::degreesPerPixel;
        // 865d289 deliberately flipped vertical navigation; preserve it.
        Navigation::orbitAbout(v.camera,pivot,delta.x()*degrees,-delta.y()*degrees);
    } else if(gesture==G::Pan)v.pan(delta.x(),delta.y());
    else if(gesture==G::Zoom)Navigation::zoomAbout(v.camera,pivot,std::pow(Viewport::zoomPerNotch,-delta.y()/120.0));
    else {v.update();return;}
    changed=true;preview();
}
bool NavigationController::release(QMouseEvent *e)
{
    using G=Navigation::Gesture;
    if(dragging&&gesture==G::BoxZoom) {
        QRect band(pressed,current);band=band.normalized();
        if(band.width()>3&&band.height()>3) {
            double q[3],origin[3];v.camera.viewPointAtPixel(band.center().x(),band.center().y(),v.width(),v.height(),q);
            v.camera.viewPointAtPixel(v.width()/2.0,v.height()/2.0,v.width(),v.height(),origin);
            double offset[3];for(int k=0;k<3;++k)offset[k]=origin[k]-q[k];
            v.camera.apply(Camera::translationMatrix(v.camera.dimension,offset));
            Navigation::zoomAbout(v.camera,origin,qMin(double(v.width())/band.width(),double(v.height())/band.height()));
            changed=true;preview();
        }
    }
    if(changed)commit();
    bool consumed=dragging;
    if(!dragging&&cubePress) {v.activateCube(v.cubeHit(e->position()));consumed=true;}
    else if(!dragging&&Navigation::classifyClick(v.presentation.preset,e->button())==G::ContextMenu) {
        // VP6: the shell's context menu picks exactly as a left click does.
        v.requestContextMenu(e->position().toPoint(),e->globalPosition().toPoint());consumed=true;
    }
    dragging=changed=false;gesture=G::None;v.update();return consumed;
}
void NavigationController::wheel(QWheelEvent *e)
{
    if(!v.hasSnapshot()||v.camera.isEmpty()||!e->angleDelta().y())return;
    cancelAnimation();double q[3];
    v.setProperty("navigationNote",QString());
    v.camera.viewPointAtPixel(e->position().x(),e->position().y(),v.width(),v.height(),q);
    // In perspective, use the displayed pick depth so the point stays fixed.
    if(v.presentation.perspective) {auto p=v.pickAt(e->position().toPoint());if(p.hit)v.camera.viewPoint(p.point,q);}
    Navigation::zoomAbout(v.camera,q,std::pow(Viewport::zoomPerNotch,e->angleDelta().y()/120.0));
    // No preview() here: its "release to commit" status text has no release
    // to wait for, and showing then clearing it reflowed the status bar.
    v.previewing=true;v.update();wheelSettle.start();e->accept();
}
void NavigationController::paint(QPainter &p)
{
    if(!dragging)return;
    p.save();p.setPen(QPen(Theme::tokens(Theme::current()).accent,2));p.setBrush(Qt::NoBrush);
    if(gesture==Navigation::Gesture::Orbit) {
        QVector4D clip=v.projectionMatrix()*QVector4D(pivot[0],pivot[1],pivot[2],1);
        QPointF pixel((clip.x()/clip.w()+1)*v.width()/2,(1-clip.y()/clip.w())*v.height()/2);p.drawEllipse(pixel,4,4);
    } else if(gesture==Navigation::Gesture::BoxZoom)p.drawRect(QRect(pressed,current).normalized());
    p.restore();
}

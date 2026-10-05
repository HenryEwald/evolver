#include "navigation.h"
#include "viewcube.h"
#include <algorithm>
#include <cmath>
namespace {
void about(Camera &c,const double q[3],const Camera &a)
{
    const double minus[3]={-q[0],-q[1],-q[2]};
    c.apply(Camera::translationMatrix(c.dimension,minus));c.apply(a.view);
    c.apply(Camera::translationMatrix(c.dimension,q));
}
using Quaternion=std::array<double,4>; // w,x,y,z; double precision throughout (1e-12 gate).
Quaternion quaternion(const double r[3][3])
{
    Quaternion q{};
    double trace=r[0][0]+r[1][1]+r[2][2];
    if(trace>0) {
        double s=2*std::sqrt(trace+1);q[0]=s/4;
        q[1]=(r[2][1]-r[1][2])/s;q[2]=(r[0][2]-r[2][0])/s;q[3]=(r[1][0]-r[0][1])/s;
    } else {
        int i=0;for(int k=1;k<3;++k)if(r[k][k]>r[i][i])i=k;
        int j=(i+1)%3,k=(i+2)%3;double s=2*std::sqrt(std::max(0.0,1+r[i][i]-r[j][j]-r[k][k]));
        q[i+1]=s/4;q[0]=(r[k][j]-r[j][k])/s;q[j+1]=(r[j][i]+r[i][j])/s;q[k+1]=(r[k][i]+r[i][k])/s;
    }
    double n=0;for(double v:q)n+=v*v;n=std::sqrt(n);for(double &v:q)v/=n;
    return q;
}
void rotation(const Quaternion &q,double r[3][3])
{
    double w=q[0],x=q[1],y=q[2],z=q[3];
    r[0][0]=1-2*(y*y+z*z);r[0][1]=2*(x*y-z*w);r[0][2]=2*(x*z+y*w);
    r[1][0]=2*(x*y+z*w);r[1][1]=1-2*(x*x+z*z);r[1][2]=2*(y*z-x*w);
    r[2][0]=2*(x*z-y*w);r[2][1]=2*(y*z+x*w);r[2][2]=1-2*(x*x+y*y);
}
}
void Navigation::orbitAbout(Camera &c,const double q[3],double spin,double tip)
{ Camera a;a.setIdentity(c.dimension);a.spin(spin);a.tip(tip);about(c,q,a); }
void Navigation::zoomAbout(Camera &c,const double q[3],double factor)
{ Camera a;a.setIdentity(c.dimension);a.zoom(factor);about(c,q,a); }
void Navigation::rollAbout(Camera &c,const double q[3],double radians)
{ Camera a;a.setIdentity(c.dimension);a.roll(radians);about(c,q,a); }
CameraParts Navigation::standardTarget(const Camera &c,const double centre[3],const double direction[3],QString *note)
{
    CameraParts now=c.decompose(),target;
    if(note) { note->clear();
    if(!now.similarity)*note=QString("The camera was not a pure rotation and scale; the standard view uses scale %1").arg(now.scale,0,'g',6); }
    target.scale=now.scale;ViewCube::rotationFromBasis(ViewCube::basisFrom(direction),target.rotation);
    double q[3];c.viewPoint(centre,q);
    for(int i=0;i<3;++i) {double rc=0;for(int j=0;j<3;++j)rc+=target.rotation[i][j]*centre[j];target.translation[i]=q[i]-target.scale*rc;}
    return target;
}
CameraParts Navigation::interpolate(const CameraParts &a,const CameraParts &b,double t)
{
    if(t<=0)return a;
    if(t>=1)return b;
    auto qa=quaternion(a.rotation),qb=quaternion(b.rotation);double dot=0;
    for(int k=0;k<4;++k)dot+=qa[k]*qb[k];
    if(dot<0) {dot=-dot;for(double &v:qb)v=-v;}
    dot=std::clamp(dot,0.0,1.0);double angle=std::acos(dot),wa=1-t,wb=t;
    if(angle>1e-9) {wa=std::sin((1-t)*angle)/std::sin(angle);wb=std::sin(t*angle)/std::sin(angle);}
    Quaternion q;double n=0;for(int k=0;k<4;++k){q[k]=wa*qa[k]+wb*qb[k];n+=q[k]*q[k];}
    n=std::sqrt(n);for(double &v:q)v/=n;
    CameraParts result;rotation(q,result.rotation);result.scale=a.scale*std::pow(b.scale/a.scale,t);
    for(int k=0;k<3;++k)result.translation[k]=(1-t)*a.translation[k]+t*b.translation[k];
    return result;
}
double Navigation::easeOut(double t) {t=std::clamp(t,0.0,1.0);return 1-std::pow(1-t,3);}
Navigation::Gesture Navigation::classifyDrag(ViewPresentation::NavPreset p,Qt::MouseButtons b,Qt::KeyboardModifiers m)
{
    using P=ViewPresentation::NavPreset;
    if(p==P::Evolver) {
        if(b==Qt::MiddleButton&&m==Qt::NoModifier)return Gesture::Pan;
        if(b==Qt::LeftButton&&m==Qt::NoModifier)return Gesture::Orbit;
        if(b==Qt::LeftButton&&m==Qt::ShiftModifier)return Gesture::Pan;
    } else if(p==P::Fusion&&b==Qt::MiddleButton) {
        if(m==Qt::NoModifier)return Gesture::Pan;
    if(m==Qt::ShiftModifier)return Gesture::Orbit;
    } else if(p==P::Ansys) {
        if(b==Qt::RightButton&&m==Qt::NoModifier)return Gesture::BoxZoom;
        if(b==Qt::MiddleButton) {
            if(m==Qt::NoModifier)return Gesture::Orbit;
    if(m==Qt::ControlModifier)return Gesture::Pan;
    if(m==Qt::ShiftModifier)return Gesture::Zoom;
        }
    }
    return Gesture::None;
}
Navigation::Gesture Navigation::classifyClick(ViewPresentation::NavPreset,Qt::MouseButton b)
{return b==Qt::LeftButton?Gesture::Select:b==Qt::RightButton?Gesture::ContextMenu:Gesture::None;}

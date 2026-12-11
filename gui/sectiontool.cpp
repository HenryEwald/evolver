#include "sectiontool.h"
#include <cmath>
namespace Section {
static const double kPi=3.14159265358979323846;
int choosePlane(const QJsonArray &coefficients)
{
    for(int i=0;i<10;++i) {
        if(i>=coefficients.size())return i+1;
        const auto row=coefficients[i].toArray();
        bool zero=row.size()>=4;
        for(int j=0;j<4 && zero;++j) {
            bool ok=row[j].isDouble();
            const double v=ok?row[j].toDouble():row[j].toString().toDouble(&ok);
            zero=ok && std::isfinite(v) && v==0;
        }
        if(zero)return i+1;
    }
    return 0;
}
SectionPlane axisPlane(int axis,const double low[3],const double high[3])
{
    SectionPlane p; for(double &v:p.normal)v=0;
    if(axis>=0 && axis<3){p.normal[axis]=1;p.offset=(low[axis]+high[axis])/2;}
    return p;
}
SectionPlane flipped(const SectionPlane &p)
{
    SectionPlane f=p;for(double &v:f.normal)v=-v;f.offset=-f.offset;return f;
}
SectionPlane alignedToView(const double direction[3],const double centre[3])
{
    SectionPlane p;p.offset=0;
    for(int k=0;k<3;++k){p.normal[k]=direction[k];p.offset+=direction[k]*centre[k];}
    return p;
}
QString commitCommands(int plane,const SectionPlane &p)
{
    if(plane<1 || plane>10)return {};
    QStringList parts;
    for(int k=0;k<4;++k) {
        const double v=k<3?p.normal[k]:p.offset;
        if(!std::isfinite(v))return {};
        parts<<QString("clip_coeff[%1][%2] := %3").arg(plane).arg(k+1).arg(QString::number(v==0?0:v,'g',17));
    }
    parts<<"clip_view on";return parts.join("; ");
}
QString offCommand(){return "clip_view off";}
bool kept(const SectionPlane &p,const double point[3])
{
    return p.normal[0]*point[0]+p.normal[1]*point[1]+p.normal[2]*point[2]<=p.offset;
}
static bool rowZero(const QJsonArray &row)
{
    bool zero=row.size()>=4;
    for(int j=0;j<4 && zero;++j) {
        bool ok=row[j].isDouble();
        const double v=ok?row[j].toDouble():row[j].toString().toDouble(&ok);
        zero=ok && std::isfinite(v) && v==0;
    }
    return zero;
}
bool isEngineDefault(const QJsonArray &row)
{
    if(row.size()<4)return false;
    const double want[4]={1,0,0,0};
    for(int j=0;j<4;++j) {
        bool ok=row[j].isDouble();
        const double v=ok?row[j].toDouble():row[j].toString().toDouble(&ok);
        if(!ok || v!=want[j])return false;
    }
    return true;
}
QList<int> foreignPlanes(const QJsonArray &coefficients,int own)
{
    QList<int> out;
    for(int i=0;i<coefficients.size() && i<10;++i)
        if(i+1!=own && !rowZero(coefficients[i].toArray()))out<<i+1;
    return out;
}
QString clearCommands(const QList<int> &planes)
{
    QStringList parts;
    for(int plane:planes)if(plane>=1 && plane<=10)
        for(int k=1;k<=4;++k)parts<<QString("clip_coeff[%1][%2] := 0").arg(plane).arg(k);
    return parts.join("; ");
}
double normalLength(const SectionPlane &p){return std::sqrt(p.normal[0]*p.normal[0]+p.normal[1]*p.normal[1]+p.normal[2]*p.normal[2]);}
SectionPlane unitized(const SectionPlane &p)
{
    const double length=normalLength(p);
    if(!(length>0) || !std::isfinite(length))return p;
    SectionPlane u;for(int k=0;k<3;++k)u.normal[k]=p.normal[k]/length;u.offset=p.offset/length;return u;
}
void anglesOf(const SectionPlane &p,double *azimuthDeg,double *elevationDeg)
{
    const auto u=unitized(p);const double deg=180/kPi;
    if(azimuthDeg)*azimuthDeg=std::atan2(u.normal[1],u.normal[0])*deg;
    if(elevationDeg)*elevationDeg=std::asin(std::fmax(-1.,std::fmin(1.,u.normal[2])))*deg;
}
SectionPlane withNormal(const SectionPlane &p,const double normal[3],const double pivot[3])
{
    const double length=std::sqrt(normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2]);
    if(!(length>0) || !std::isfinite(length))return p;
    SectionPlane q;q.offset=0;
    for(int k=0;k<3;++k){q.normal[k]=normal[k]/length;q.offset+=q.normal[k]*pivot[k];}
    return q;
}
SectionPlane withAngles(const SectionPlane &p,double azimuthDeg,double elevationDeg,const double pivot[3])
{
    const double a=azimuthDeg*kPi/180,e=elevationDeg*kPi/180;
    const double n[3]={std::cos(e)*std::cos(a),std::cos(e)*std::sin(a),std::sin(e)};
    return withNormal(p,n,pivot);
}
SectionPlane rotatedAbout(const SectionPlane &p,int axis,double degrees,const double pivot[3])
{
    const auto u=unitized(p);const double t=degrees*kPi/180,c=std::cos(t),s=std::sin(t);
    const int i=(axis+1)%3,j=(axis+2)%3;double n[3]={u.normal[0],u.normal[1],u.normal[2]};
    n[i]=c*u.normal[i]-s*u.normal[j];n[j]=s*u.normal[i]+c*u.normal[j];
    return withNormal(p,n,pivot);
}
SectionPlane rotatedAboutVector(const SectionPlane &p,const double axis[3],double degrees,const double pivot[3])
{
    const double length=std::sqrt(axis[0]*axis[0]+axis[1]*axis[1]+axis[2]*axis[2]);
    if(!(length>0) || !std::isfinite(length))return p;
    const auto u=unitized(p);const double k[3]={axis[0]/length,axis[1]/length,axis[2]/length};
    const double t=degrees*kPi/180,c=std::cos(t),s=std::sin(t);
    const double *n=u.normal;const double dot=k[0]*n[0]+k[1]*n[1]+k[2]*n[2];
    const double cross[3]={k[1]*n[2]-k[2]*n[1],k[2]*n[0]-k[0]*n[2],k[0]*n[1]-k[1]*n[0]};
    double r[3];for(int i=0;i<3;++i)r[i]=n[i]*c+cross[i]*s+k[i]*dot*(1-c);
    return withNormal(p,r,pivot);
}
SectionPlane snappedToAxis(const SectionPlane &p,const double pivot[3])
{
    const auto u=unitized(p);int best=0;
    for(int k=1;k<3;++k)if(std::fabs(u.normal[k])>std::fabs(u.normal[best]))best=k;
    double n[3]={0,0,0};n[best]=u.normal[best]<0?-1:1;
    return withNormal(p,n,pivot);
}
void basis(const SectionPlane &p,double u[3],double v[3])
{
    const auto w=unitized(p);const double *n=w.normal;
    const double up[3]={0,std::fabs(n[2])<.9?0.:1.,std::fabs(n[2])<.9?1.:0.};
    u[0]=n[1]*up[2]-n[2]*up[1];u[1]=n[2]*up[0]-n[0]*up[2];u[2]=n[0]*up[1]-n[1]*up[0];
    double length=std::sqrt(u[0]*u[0]+u[1]*u[1]+u[2]*u[2]);if(length>0)for(int k=0;k<3;++k)u[k]/=length;
    v[0]=n[1]*u[2]-n[2]*u[1];v[1]=n[2]*u[0]-n[0]*u[2];v[2]=n[0]*u[1]-n[1]*u[0];
}
SectionPlane withDistance(const SectionPlane &p,double distance)
{
    auto u=unitized(p);u.offset=distance;return u;
}
void offsetRange(const SectionPlane &p,const double low[3],const double high[3],double *lo,double *hi)
{
    const auto u=unitized(p);double a=0,b=0;
    for(int k=0;k<3;++k){const double x=u.normal[k]*low[k],y=u.normal[k]*high[k];a+=std::fmin(x,y);b+=std::fmax(x,y);}
    if(lo)*lo=a;
    if(hi)*hi=b;
}
}

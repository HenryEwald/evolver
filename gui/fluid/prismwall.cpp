#include "prismwall.h"
#include "vecmath.h"
#include <algorithm>
#include <cmath>
namespace Fluid {
namespace {
double length(QPointF q){return std::hypot(q.x(),q.y());}
QPointF unit2(QPointF q){const double l=length(q);return l>0?q/l:QPointF();}
double cross2(QPointF x,QPointF y){return x.x()*y.y()-x.y()*y.x();}
QPointF pq(const PrismProfile &p,double u,double v){const double du=u-p.m.x(),dv=v-p.m.y();return {p.delta.x()*du+p.delta.y()*dv,-p.delta.y()*du+p.delta.x()*dv};}
QPointF local(const PrismProfile &p,Vec3 x){const Vec3 d=x-p.c;return pq(p,dot(p.eu,d),dot(p.ev,d));}
double clampTo(double x,double h){return x-std::max(std::min(x,h),-h);}
// rho has radial length units; the ellipse's normalized rho is dimensionless.
double epsilon2(const PrismProfile &p){return 1e-24*p.r*p.r;}
double normalEpsilon2(const PrismProfile &p){return p.shape==PrismProfile::Shape::Ellipse?1e-24/(p.A*p.A):epsilon2(p);}
double signedArea(const QVector<ProfileSegment> &segments){double total=0;for(const auto &s:segments){
    if(s.kind==EntityKind::Line)total+=cross2(s.a,s.b)/2;
    else if(s.kind==EntityKind::Ellipse)total+=(s.ccw?1:-1)*M_PI*s.radius*s.minor;
    else total+=(cross2(s.centre,s.b-s.a)+s.radius*s.radius*profileSweep(s))/2;
}return total;}
QString num(double x){return QString::number(x,'g',17);}
QString combination(const QVector<QPair<double,QString>> &terms){QStringList parts;for(const auto &term:terms)if(term.first!=0)parts<<"("+num(term.first)+"*("+term.second+"))";return parts.isEmpty()?QString("0"):"("+parts.join('+')+")";}
QString coordinate(Vec3 axis,Vec3 centre){return combination({{axis.x,"x-("+num(centre.x)+")"},{axis.y,"y-("+num(centre.y)+")"},{axis.z,"z-("+num(centre.z)+")"}});}
struct Text {QString P,Q,pc,qc,rho,np,nq;};
Text expressions(const PrismProfile &p,double scale){
    Text t;const QString u=coordinate(p.eu,p.c*scale)+"-("+num(p.m.x()*scale)+")",v=coordinate(p.ev,p.c*scale)+"-("+num(p.m.y()*scale)+")";
    t.P=combination({{p.delta.x(),u},{p.delta.y(),v}});t.Q=combination({{-p.delta.y(),u},{p.delta.x(),v}});t.pc=t.P;t.qc=t.Q;
    auto clamp=[](QString x,double h){return "("+x+"-maximum(minimum("+x+","+num(h)+"),"+num(-h)+"))";};
    if(p.shape==PrismProfile::Shape::Slot)t.pc=clamp(t.P,p.halfLength*scale);
    if(p.shape==PrismProfile::Shape::RoundedRect){t.pc=clamp(t.P,(p.A-p.r)*scale);t.qc=clamp(t.Q,(p.B-p.r)*scale);}
    if(p.shape==PrismProfile::Shape::Ellipse){
        t.np="("+t.P+"/"+num(p.A*scale)+"^2)";t.nq="("+t.Q+"/"+num(p.B*scale)+"^2)";
        t.rho="sqrt("+t.np+"^2+"+t.nq+"^2+"+num(normalEpsilon2(p)/(scale*scale))+")";
    }else{t.rho="sqrt("+t.pc+"^2+"+t.qc+"^2+"+num(epsilon2(p)*scale*scale)+")";t.np=t.pc;t.nq=t.qc;}
    t.np="("+t.np+"/"+t.rho+")";t.nq="("+t.nq+"/"+t.rho+")";return t;
}
double speed(double A,double B,double t){return std::hypot(A*std::sin(t),B*std::cos(t));}
double arcIntegral(double A,double B,double lo,double hi,double fa,double fm,double fb,double estimate,double tolerance,int depth){
    const double mid=(lo+hi)/2,fl=speed(A,B,(lo+mid)/2),fr=speed(A,B,(mid+hi)/2);
    const double left=(mid-lo)*(fa+4*fl+fm)/6,right=(hi-mid)*(fm+4*fr+fb)/6,delta=left+right-estimate;
    if(depth==0||std::fabs(delta)<=15*tolerance)return left+right+delta/15;
    return arcIntegral(A,B,lo,mid,fa,fl,fm,left,tolerance/2,depth-1)+arcIntegral(A,B,mid,hi,fm,fr,fb,right,tolerance/2,depth-1);
}
double ellipseAngle(const PrismProfile &p,double fraction){
    const double quarter=prismPerimeter(p)/4,quarters=4*fraction;const int quadrant=std::min(3,int(quarters));
    const double part=quarters-quadrant,target=quarter*(quadrant%2?1-part:part);
    double lo=0,hi=M_PI/2;
    if(target<=0)hi=0;else if(target>=quarter)lo=hi;else for(int i=0;i<46;++i){
        const double t=(lo+hi)/2,fa=p.B,fm=speed(p.A,p.B,t/2),fb=speed(p.A,p.B,t);
        const double value=arcIntegral(p.A,p.B,0,t,fa,fm,fb,t*(fa+4*fm+fb)/6,quarter*1e-13,24);
        if(value<target)lo=t;else hi=t;
    }
    const double t=(lo+hi)/2;return quadrant==0?t:quadrant==1?M_PI-t:quadrant==2?M_PI+t:2*M_PI-t;
}
}
std::optional<PrismProfile> prismProfile(const Profile &profile,const PlaneFrame &frame,double unitLength,QStringList *errors){
    if(errors)errors->clear();auto fail=[&](QString why)->std::optional<PrismProfile>{if(errors)errors->append(why);return {};};
    if(!profile.holes.isEmpty())return fail("a Tube wall profile cannot have holes");
    if(!(unitLength>0)||!std::isfinite(unitLength))return fail("invalid prism length unit");
    if(!std::isfinite(norm(frame.origin))||!std::isfinite(norm(frame.eu))||!std::isfinite(norm(frame.ev))||!std::isfinite(norm(frame.n))||std::fabs(norm(frame.eu)-1)>1e-9||std::fabs(norm(frame.ev)-1)>1e-9||norm(cross(frame.eu,frame.ev)-frame.n)>1e-9||std::fabs(dot(frame.eu,frame.ev))>1e-9)return fail("invalid prism frame");
    PrismProfile p;p.c=frame.origin;p.eu=frame.eu;p.ev=frame.ev;p.a=frame.n;p.segments=profile.outer;
    if(p.segments.isEmpty())return fail("profile shape not supported yet");
    double size=0;
    for(auto &s:p.segments){
        if(s.kind==EntityKind::Spline)return fail("profile shape not supported yet");
        s.a*=unitLength;s.b*=unitLength;s.centre*=unitLength;s.radius*=unitLength;s.minor*=unitLength;for(auto &point:s.ctrl)point*=unitLength;
        if(!std::isfinite(length(s.a))||!std::isfinite(length(s.b))||!std::isfinite(length(s.centre)))return fail("profile shape not supported yet");
        size=std::max(size,std::max(length(s.b-s.a),s.radius));
    }
    if(!(size>0)||!std::isfinite(size))return fail("profile shape not supported yet");
    const double tolerance=1e-9*size;
    if(signedArea(p.segments)<0){std::reverse(p.segments.begin(),p.segments.end());for(auto &s:p.segments)flipSegment(s);}
    if(p.segments.size()==1){const auto &s=p.segments[0];p.m=s.centre;
        if(s.kind==EntityKind::Circle&&s.radius>0){p.shape=PrismProfile::Shape::Circle;p.r=s.radius;p.inradius=p.r;p.patchNames={"wall"};p.patchKinds={PatchCap};return p;}
        if(s.kind==EntityKind::Ellipse&&s.radius>0&&s.minor>0&&s.minor<=s.radius&&length(s.axis)>0){p.shape=PrismProfile::Shape::Ellipse;p.A=s.radius;p.B=s.minor;p.delta=unit2(s.axis);p.segments[0].axis=p.delta;p.inradius=p.B;p.patchNames={"end +u","side +v","end -u","side -v"};p.patchKinds={PatchEnd,PatchSide,PatchEnd,PatchSide};return p;}
        return fail("profile shape not supported yet");
    }
    const int count=p.segments.size();if(count!=4&&count!=8)return fail("profile shape not supported yet");
    int first=0;while(first<count&&p.segments[first].kind!=EntityKind::Line)++first;if(first==count)return fail("profile shape not supported yet");
    std::rotate(p.segments.begin(),p.segments.begin()+first,p.segments.end());p.delta=unit2(p.segments[0].b-p.segments[0].a);
    QVector<QPointF> centres;
    for(int i=0;i<count;++i){const auto &s=p.segments[i],&next=p.segments[(i+1)%count];
        if(s.kind!=(i%2?EntityKind::Arc:EntityKind::Line)||length(s.b-s.a)<=tolerance||length(s.b-next.a)>tolerance)return fail("profile shape not supported yet");
        if(length(unit2(profileDerivative(s,1))-unit2(profileDerivative(next,0)))>1e-9)return fail("profile shape not supported yet");
        if(i%2){
            if(!(s.radius>0)||!std::isfinite(s.radius)||std::fabs(profileSweep(s)-(count==4?M_PI:M_PI/2))>1e-9||std::fabs(length(s.a-s.centre)-s.radius)>tolerance||std::fabs(length(s.b-s.centre)-s.radius)>tolerance)return fail("profile shape not supported yet");
            if(centres.isEmpty())p.r=s.radius;else if(std::fabs(s.radius-p.r)>tolerance)return fail("profile shape not supported yet");centres<<s.centre;
        }else{
            const QPointF direction=unit2(s.b-s.a);const double parallel=QPointF::dotProduct(direction,p.delta);
            if((count==4||i%4==0)?std::fabs(std::fabs(parallel)-1)>1e-9:std::fabs(parallel)>1e-9)return fail("profile shape not supported yet");
        }
    }
    for(auto centre:centres)p.m+=centre;p.m/=centres.size();
    if(count==4){const QPointF d=centres[1]-centres[0];p.halfLength=length(d)/2;if(!(p.halfLength>tolerance)||std::fabs(cross2(unit2(d),p.delta))>1e-9)return fail("profile shape not supported yet");p.shape=PrismProfile::Shape::Slot;p.inradius=p.r;p.patchNames={"flat -v","cap +u","flat +v","cap -u"};p.patchKinds={PatchFlat,PatchCap,PatchFlat,PatchCap};}
    else {for(auto centre:centres){const QPointF q=pq(p,centre.x(),centre.y());p.A=std::max(p.A,std::fabs(q.x())+p.r);p.B=std::max(p.B,std::fabs(q.y())+p.r);}p.shape=PrismProfile::Shape::RoundedRect;p.inradius=std::min(p.A,p.B);p.patchNames={"flat -v","corner +u-v","flat +u","corner +u+v","flat +v","corner -u+v","flat -u","corner -u-v"};p.patchKinds={PatchFlat,PatchCap,PatchFlat,PatchCap,PatchFlat,PatchCap,PatchFlat,PatchCap};}
    return p;
}
double prismValue(const PrismProfile &p,const Vec3 &x){const auto q=local(p,x);const double P=q.x(),Q=q.y(),e2=epsilon2(p);
    switch(p.shape){
    case PrismProfile::Shape::Circle:return p.r-std::sqrt(P*P+Q*Q+e2);
    case PrismProfile::Shape::Slot:{const double pc=clampTo(P,p.halfLength);return p.r-std::sqrt(pc*pc+Q*Q+e2);}
    case PrismProfile::Shape::Ellipse:return std::min(p.A,p.B)*(1-std::sqrt(P*P/(p.A*p.A)+Q*Q/(p.B*p.B)+1e-24));
    case PrismProfile::Shape::RoundedRect:{const double pc=clampTo(P,p.A-p.r),qc=clampTo(Q,p.B-p.r);return p.r-std::sqrt(pc*pc+qc*qc+e2);}
    case PrismProfile::Shape::Sectors:return NAN;
    }return NAN;
}
Vec3 prismNormal(const PrismProfile &p,const Vec3 &x){auto q=local(p,x);double P=q.x(),Q=q.y();
    if(p.shape==PrismProfile::Shape::Sectors)return {NAN,NAN,NAN};
    if(p.shape==PrismProfile::Shape::Slot)P=clampTo(P,p.halfLength);
    if(p.shape==PrismProfile::Shape::RoundedRect){P=clampTo(P,p.A-p.r);Q=clampTo(Q,p.B-p.r);}
    if(p.shape==PrismProfile::Shape::Ellipse){P/=p.A*p.A;Q/=p.B*p.B;}
    const double divisor=std::sqrt(P*P+Q*Q+normalEpsilon2(p));P/=divisor;Q/=divisor;
    return p.eu*(P*p.delta.x()-Q*p.delta.y())+p.ev*(P*p.delta.y()+Q*p.delta.x());
}
QString prismFormula(const PrismProfile &p,double scale){const auto t=expressions(p,scale);
    if(p.shape==PrismProfile::Shape::Sectors)return "sqrt(-1)";
    if(p.shape==PrismProfile::Shape::Ellipse)return "("+num(std::min(p.A,p.B)*scale)+"*(1-sqrt(("+t.P+"/"+num(p.A*scale)+")^2+("+t.Q+"/"+num(p.B*scale)+")^2+"+num(1e-24)+")))";
    return "("+num(p.r*scale)+"-"+t.rho+")";
}
std::array<QString,3> prismNormalText(const PrismProfile &p,double scale){
    if(p.shape==PrismProfile::Shape::Sectors)return {"sqrt(-1)","sqrt(-1)","sqrt(-1)"};
    const auto t=expressions(p,scale);std::array<QString,3> out;const double eu[]={p.eu.x,p.eu.y,p.eu.z},ev[]={p.ev.x,p.ev.y,p.ev.z};
    for(int i=0;i<3;++i)out[i]=combination({{eu[i]*p.delta.x()+ev[i]*p.delta.y(),t.np},{-eu[i]*p.delta.y()+ev[i]*p.delta.x(),t.nq}});return out;
}
QString prismAxialText(const PrismProfile &p,double scale){return coordinate(p.a,p.c*scale);}
int prismPatch(const PrismProfile &p,const Vec3 &x){const auto q=local(p,x);const double P=q.x(),Q=q.y();
    switch(p.shape){
    case PrismProfile::Shape::Circle:return 0;
    case PrismProfile::Shape::Slot:if(P>p.halfLength)return 1;if(P<-p.halfLength)return 3;return Q>0?2:0;
    case PrismProfile::Shape::Ellipse:return std::fabs(P/p.A)>=std::fabs(Q/p.B)?(P>=0?0:2):(Q>=0?1:3);
    case PrismProfile::Shape::RoundedRect:{const bool u=std::fabs(P)>p.A-p.r,v=std::fabs(Q)>p.B-p.r;if(u&&v)return P>0?(Q<0?1:3):(Q>0?5:7);if(u)return P>0?2:6;return Q>0?4:0;}
    case PrismProfile::Shape::Sectors:return -1;
    }return -1;
}
bool prismOppositePatches(const PrismProfile &p,int i,int j){
    auto flat=[&](int k){return k>=0&&k<p.patchKinds.size()&&(p.patchKinds[k]==PatchFlat||p.patchKinds[k]==PatchSide);};
    if(!flat(i)||!flat(j))return false;
    if(p.shape==PrismProfile::Shape::Ellipse)return (i==1&&j==3)||(i==3&&j==1);
    if(i>=p.segments.size()||j>=p.segments.size())return false;
    return QPointF::dotProduct(unit2(profileDerivative(p.segments[i],0.5)),unit2(profileDerivative(p.segments[j],0.5)))<-0.99;
}
Vec3 prismPoint(const PrismProfile &p,double fraction,double w){
    if(!std::isfinite(fraction)||p.segments.isEmpty())return {NAN,NAN,NAN};fraction-=std::floor(fraction);QPointF q;
    if(p.shape==PrismProfile::Shape::Ellipse)q=profilePoint(p.segments[0],ellipseAngle(p,fraction)/(2*M_PI));
    else {double distance=fraction*prismPerimeter(p);for(int i=0;i<p.segments.size();++i){const double l=segmentLength(p.segments[i]);if(distance<=l||i==p.segments.size()-1){q=profilePoint(p.segments[i],l>0?distance/l:0);break;}distance-=l;}}
    return p.c+p.eu*q.x()+p.ev*q.y()+p.a*w;
}
double prismArea(const PrismProfile &p){switch(p.shape){case PrismProfile::Shape::Circle:return M_PI*p.r*p.r;case PrismProfile::Shape::Slot:return M_PI*p.r*p.r+4*p.halfLength*p.r;case PrismProfile::Shape::Ellipse:return M_PI*p.A*p.B;case PrismProfile::Shape::RoundedRect:return 4*p.A*p.B-(4-M_PI)*p.r*p.r;case PrismProfile::Shape::Sectors:return NAN;}return NAN;}
double prismPerimeter(const PrismProfile &p){if(p.shape==PrismProfile::Shape::Sectors)return NAN;double result=0;for(const auto &s:p.segments)result+=segmentLength(s);return result;}
}

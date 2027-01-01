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
const QString notStar="profile_not_star: profile is not star-shaped about its centre; simplify the profile";
bool onArc(const ProfileSegment &s,double angle){double step=(s.ccw?1:-1)*(angle-std::atan2((s.a-s.centre).y(),(s.a-s.centre).x()));while(step<0)step+=2*M_PI;return step<=std::fabs(profileSweep(s))+1e-12;}
double distanceTo(const ProfileSegment &s,QPointF point){
    if(s.kind==EntityKind::Line){const auto d=s.b-s.a;const double t=std::clamp(QPointF::dotProduct(point-s.a,d)/QPointF::dotProduct(d,d),0.0,1.0);return length(point-s.a-d*t);}
    const auto d=point-s.centre;if(onArc(s,std::atan2(d.y(),d.x())))return std::fabs(length(d)-s.radius);
    return std::min(length(point-s.a),length(point-s.b));
}
std::optional<PrismProfile> sectorProfile(PrismProfile p,QStringList *errors){
    auto fail=[&](QString why)->std::optional<PrismProfile>{if(errors)errors->append(why);return {};};
    p.shape=PrismProfile::Shape::Sectors;p.delta={1,0};p.r=p.A=p.B=p.halfLength=0;p.m={};p.sectorAngles.clear();p.patchNames.clear();p.patchKinds.clear();p.sharpCorners.clear();
    QVector<QPointF> polygon;double size=0;
    for(const auto &s:p.segments){
        if(s.kind==EntityKind::Ellipse)return fail("elliptical arcs are not supported yet");
        if(s.kind!=EntityKind::Line&&s.kind!=EntityKind::Arc)return fail("profile shape not supported yet");
        const double l=segmentLength(s);if(!(l>0)||!std::isfinite(l))return fail(notStar);size=std::max(size,l);
        if(s.kind==EntityKind::Arc&&(!(s.radius>0)||!std::isfinite(s.radius)))return fail(notStar);
        const int count=s.kind==EntityKind::Line?1:64;for(int i=0;i<count;++i)polygon<<profilePoint(s,double(i)/count);
    }
    if(polygon.size()<3)return fail(notStar);
    for(int i=0;i<p.segments.size();++i)if(length(p.segments[i].b-p.segments[(i+1)%p.segments.size()].a)>1e-9*size)return fail(notStar);
    const QPointF origin=polygon[0];QPointF moment;double twiceArea=0;
    for(int i=0;i<polygon.size();++i){const auto x=polygon[i]-origin,y=polygon[(i+1)%polygon.size()]-origin;const double weight=cross2(x,y);twiceArea+=weight;moment+=(x+y)*weight;}
    if(!(twiceArea>0)||!std::isfinite(twiceArea))return fail(notStar);p.m=origin+moment/(3*twiceArea);
    double total=0;
    for(int i=0;i<polygon.size();++i){const auto x=polygon[i]-p.m,y=polygon[(i+1)%polygon.size()]-p.m;const double step=std::atan2(cross2(x,y),QPointF::dotProduct(x,y));if(!(step>0)||!std::isfinite(step))return fail(notStar);total+=step;}
    if(std::fabs(total-2*M_PI)>1e-9)return fail(notStar);
    p.inradius=INFINITY;
    for(int i=0;i<p.segments.size();++i){const auto &s=p.segments[i];double angle=std::atan2((s.a-p.m).y(),(s.a-p.m).x());
        if(i==0&&angle<=-M_PI)angle+=2*M_PI;
        if(i>0){while(angle<=p.sectorAngles.last())angle+=2*M_PI;if(!(angle<p.sectorAngles[0]+2*M_PI))return fail(notStar);}
        p.sectorAngles<<angle;p.patchNames<<QString("segment %1").arg(i+1);p.patchKinds<<(s.kind==EntityKind::Line?PatchFlat:PatchCap);
        const auto incoming=unit2(profileDerivative(p.segments[(i+p.segments.size()-1)%p.segments.size()],1)),outgoing=unit2(profileDerivative(s,0));
        if(std::acos(std::clamp(QPointF::dotProduct(incoming,outgoing),-1.0,1.0))>M_PI/180)p.sharpCorners<<i;
        p.inradius=std::min(p.inradius,distanceTo(s,p.m));
    }
    if(!(p.inradius>0)||!std::isfinite(p.inradius))return fail(notStar);
    p.sectorAngles<<p.sectorAngles[0]+2*M_PI; // closing sentinel, after the segment starts
    return p;
}
int sectorIndex(const PrismProfile &p,QPointF point){
    double phi=std::atan2(point.y(),point.x());if(phi<p.sectorAngles[0])phi+=2*M_PI;
    for(int i=1;i<p.segments.size();++i)if(phi<p.sectorAngles[i])return i-1;return p.segments.size()-1;
}
double sectorValue(const PrismProfile &p,QPointF point){
    const auto &s=p.segments[sectorIndex(p,point)];
    if(s.kind==EntityKind::Line){const auto d=unit2(s.b-s.a);return cross2(d,point-(s.a-p.m));}
    // D-236: only the visible circle intersection belongs to this wall.
    const auto c=s.centre-p.m;const double phi=std::atan2(point.y(),point.x());const QPointF ray(std::cos(phi),std::sin(phi));
    const double perpendicular=cross2(c,ray),eps=1e-24*s.radius*s.radius;
    const double boundary=QPointF::dotProduct(c,ray)+(s.ccw?1:-1)*std::sqrt(std::max(0.0,s.radius*s.radius-perpendicular*perpendicular)+eps);
    return boundary-std::sqrt(QPointF::dotProduct(point,point)+1e-24*p.inradius*p.inradius);
}
QPointF sectorNormal(const PrismProfile &p,QPointF point){const auto &s=p.segments[sectorIndex(p,point)];
    if(s.kind==EntityKind::Line){const auto d=unit2(s.b-s.a);return {d.y(),-d.x()};}
    const auto d=point-(s.centre-p.m);return d*((s.ccw?1:-1)/std::sqrt(QPointF::dotProduct(d,d)+1e-24*s.radius*s.radius));
}
struct SectorText {QString value;std::array<QString,3> normal;};
SectorText sectorExpressions(const PrismProfile &p,double scale){
    const QString u="("+coordinate(p.eu,p.c*scale)+"-("+num(p.m.x()*scale)+"))",v="("+coordinate(p.ev,p.c*scale)+"-("+num(p.m.y()*scale)+"))";
    const QString raw="atan2("+v+","+u+")",phi="("+raw+"<"+num(p.sectorAngles[0])+"?"+raw+"+2*pi:"+raw+")";
    const QString cosine="cos("+raw+")",sine="sin("+raw+")",rho="sqrt("+u+"^2+"+v+"^2+"+num(1e-24*p.inradius*p.inradius*scale*scale)+")";
    QVector<QString> values;std::array<QVector<QString>,3> normals;const double eu[]={p.eu.x,p.eu.y,p.eu.z},ev[]={p.ev.x,p.ev.y,p.ev.z};
    for(const auto &s:p.segments){QString value,np,nq;
        if(s.kind==EntityKind::Line){const auto d=unit2(s.b-s.a),a=(s.a-p.m)*scale;np=num(d.y());nq=num(-d.x());value=combination({{-d.y(),u+"-("+num(a.x())+")"},{d.x(),v+"-("+num(a.y())+")"}});}
        else {const auto c=(s.centre-p.m)*scale;const double r=s.radius*scale,sign=s.ccw?1:-1;
            const QString projection=combination({{c.x(),cosine},{c.y(),sine}}),perpendicular=combination({{c.x(),sine},{-c.y(),cosine}});
            value="("+projection+(s.ccw?"+":"-")+"sqrt(maximum("+num(r*r)+"-"+perpendicular+"^2,0)+"+num(1e-24*r*r)+")-"+rho+")";
            const QString dx="("+u+"-("+num(c.x())+"))",dy="("+v+"-("+num(c.y())+"))",denominator="sqrt("+dx+"^2+"+dy+"^2+"+num(1e-24*r*r)+")";
            np="("+num(sign)+"*"+dx+"/"+denominator+")";nq="("+num(sign)+"*"+dy+"/"+denominator+")";
        }
        values<<value;for(int i=0;i<3;++i)normals[i]<<combination({{eu[i],np},{ev[i],nq}});
    }
    auto select=[&](const QVector<QString> &pieces){QString text=pieces.last();for(int i=pieces.size()-2;i>=0;--i)text="("+phi+"<"+num(p.sectorAngles[i+1])+"?"+pieces[i]+":"+text+")";return text;};
    SectorText text;text.value=select(values);for(int i=0;i<3;++i)text.normal[i]=select(normals[i]);return text;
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
        if(s.kind==EntityKind::Spline)return fail("spline profiles are not supported for Tube walls yet; replace the spline with arcs");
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
        return sectorProfile(p,errors);
    }
    const int count=p.segments.size();if(count!=4&&count!=8)return sectorProfile(p,errors);
    int first=0;while(first<count&&p.segments[first].kind!=EntityKind::Line)++first;if(first==count)return sectorProfile(p,errors);
    std::rotate(p.segments.begin(),p.segments.begin()+first,p.segments.end());p.delta=unit2(p.segments[0].b-p.segments[0].a);
    QVector<QPointF> centres;
    for(int i=0;i<count;++i){const auto &s=p.segments[i],&next=p.segments[(i+1)%count];
        if(s.kind!=(i%2?EntityKind::Arc:EntityKind::Line)||length(s.b-s.a)<=tolerance||length(s.b-next.a)>tolerance)return sectorProfile(p,errors);
        if(length(unit2(profileDerivative(s,1))-unit2(profileDerivative(next,0)))>1e-9)return sectorProfile(p,errors);
        if(i%2){
            if(!(s.radius>0)||!std::isfinite(s.radius)||std::fabs(profileSweep(s)-(count==4?M_PI:M_PI/2))>1e-9||std::fabs(length(s.a-s.centre)-s.radius)>tolerance||std::fabs(length(s.b-s.centre)-s.radius)>tolerance)return sectorProfile(p,errors);
            if(centres.isEmpty())p.r=s.radius;else if(std::fabs(s.radius-p.r)>tolerance)return sectorProfile(p,errors);centres<<s.centre;
        }else{
            const QPointF direction=unit2(s.b-s.a);const double parallel=QPointF::dotProduct(direction,p.delta);
            if((count==4||i%4==0)?std::fabs(std::fabs(parallel)-1)>1e-9:std::fabs(parallel)>1e-9)return sectorProfile(p,errors);
        }
    }
    for(auto centre:centres)p.m+=centre;p.m/=centres.size();
    if(count==4){const QPointF d=centres[1]-centres[0];p.halfLength=length(d)/2;if(!(p.halfLength>tolerance)||std::fabs(cross2(unit2(d),p.delta))>1e-9)return sectorProfile(p,errors);p.shape=PrismProfile::Shape::Slot;p.inradius=p.r;p.patchNames={"flat -v","cap +u","flat +v","cap -u"};p.patchKinds={PatchFlat,PatchCap,PatchFlat,PatchCap};}
    else {for(auto centre:centres){const QPointF q=pq(p,centre.x(),centre.y());p.A=std::max(p.A,std::fabs(q.x())+p.r);p.B=std::max(p.B,std::fabs(q.y())+p.r);}p.shape=PrismProfile::Shape::RoundedRect;p.inradius=std::min(p.A,p.B);p.patchNames={"flat -v","corner +u-v","flat +u","corner +u+v","flat +v","corner -u+v","flat -u","corner -u-v"};p.patchKinds={PatchFlat,PatchCap,PatchFlat,PatchCap,PatchFlat,PatchCap,PatchFlat,PatchCap};}
    return p;
}
PrismProfile scaledPrism(const PrismProfile &p,double scale){
    auto q=p;q.c=p.c*scale;q.m*=scale;q.r*=scale;q.halfLength*=scale;q.A*=scale;q.B*=scale;q.w0*=scale;q.w1*=scale;q.inradius*=scale;
    for(auto &s:q.segments){s.a*=scale;s.b*=scale;s.centre*=scale;s.radius*=scale;s.minor*=scale;for(auto &c:s.ctrl)c*=scale;}return q;
}
double prismValue(const PrismProfile &p,const Vec3 &x){const auto q=local(p,x);const double P=q.x(),Q=q.y(),e2=epsilon2(p);
    switch(p.shape){
    case PrismProfile::Shape::Circle:return p.r-std::sqrt(P*P+Q*Q+e2);
    case PrismProfile::Shape::Slot:{const double pc=clampTo(P,p.halfLength);return p.r-std::sqrt(pc*pc+Q*Q+e2);}
    case PrismProfile::Shape::Ellipse:return std::min(p.A,p.B)*(1-std::sqrt(P*P/(p.A*p.A)+Q*Q/(p.B*p.B)+1e-24));
    case PrismProfile::Shape::RoundedRect:{const double pc=clampTo(P,p.A-p.r),qc=clampTo(Q,p.B-p.r);return p.r-std::sqrt(pc*pc+qc*qc+e2);}
    case PrismProfile::Shape::Sectors:return sectorValue(p,q);
    }return NAN;
}
bool prismHolds(const PrismProfile &p,const QVector<Vec3> &points){
    if(points.isEmpty())return false;
    double low=INFINITY,high=-INFINITY;
    for(const auto &x:points){
        if(!(prismValue(p,x)>=-1e-9*p.inradius))return false;
        const double w=dot(x-p.c,p.a);low=std::min(low,w);high=std::max(high,w);
    }
    return p.infinite||(high>p.w0&&low<p.w1);
}
Vec3 prismNormal(const PrismProfile &p,const Vec3 &x){auto q=local(p,x);double P=q.x(),Q=q.y();
    if(p.shape==PrismProfile::Shape::Sectors){const auto n=sectorNormal(p,q);return p.eu*n.x()+p.ev*n.y();}
    if(p.shape==PrismProfile::Shape::Slot)P=clampTo(P,p.halfLength);
    if(p.shape==PrismProfile::Shape::RoundedRect){P=clampTo(P,p.A-p.r);Q=clampTo(Q,p.B-p.r);}
    if(p.shape==PrismProfile::Shape::Ellipse){P/=p.A*p.A;Q/=p.B*p.B;}
    const double divisor=std::sqrt(P*P+Q*Q+normalEpsilon2(p));P/=divisor;Q/=divisor;
    return p.eu*(P*p.delta.x()-Q*p.delta.y())+p.ev*(P*p.delta.y()+Q*p.delta.x());
}
QString prismFormula(const PrismProfile &p,double scale){
    if(p.shape==PrismProfile::Shape::Sectors)return sectorExpressions(p,scale).value;
    const auto t=expressions(p,scale);
    if(p.shape==PrismProfile::Shape::Ellipse)return "("+num(std::min(p.A,p.B)*scale)+"*(1-sqrt(("+t.P+"/"+num(p.A*scale)+")^2+("+t.Q+"/"+num(p.B*scale)+")^2+"+num(1e-24)+")))";
    return "("+num(p.r*scale)+"-"+t.rho+")";
}
std::array<QString,3> prismNormalText(const PrismProfile &p,double scale){
    if(p.shape==PrismProfile::Shape::Sectors)return sectorExpressions(p,scale).normal;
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
    case PrismProfile::Shape::Sectors:return sectorIndex(p,q);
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
Vec3 prismCorner(const PrismProfile &p,int segment){const auto q=p.segments[segment].a;return p.c+p.eu*q.x()+p.ev*q.y();}
bool prismFlatWalls(const PrismProfile &p){return std::all_of(p.segments.cbegin(),p.segments.cend(),[](const ProfileSegment &s){return s.kind==EntityKind::Line;});}
int prismCornerAt(const PrismProfile &p,const Vec3 &x,double tolerance){
    for(int i:p.sharpCorners){const auto y=x-prismCorner(p,i);if(std::hypot(dot(y,p.eu),dot(y,p.ev))<=tolerance)return i;}return -1;
}
double prismArea(const PrismProfile &p){switch(p.shape){case PrismProfile::Shape::Circle:return M_PI*p.r*p.r;case PrismProfile::Shape::Slot:return M_PI*p.r*p.r+4*p.halfLength*p.r;case PrismProfile::Shape::Ellipse:return M_PI*p.A*p.B;case PrismProfile::Shape::RoundedRect:return 4*p.A*p.B-(4-M_PI)*p.r*p.r;case PrismProfile::Shape::Sectors:return signedArea(p.segments);}return NAN;}
double prismPerimeter(const PrismProfile &p){double result=0;for(const auto &s:p.segments)result+=segmentLength(s);return result;}
double prismCurvature(const PrismProfile &p,double fraction){
    if(!std::isfinite(fraction))return NAN;
    auto ellipse=[](double a,double b,QPointF axis,QPointF q){const double x=QPointF::dotProduct(q,axis)/a,y=(-q.x()*axis.y()+q.y()*axis.x())/b;return a*b/std::pow(a*a*y*y+b*b*x*x,1.5);};
    if(p.shape==PrismProfile::Shape::Circle)return 1/p.r;
    const auto point=prismPoint(p,fraction,0)-p.c;const QPointF q(dot(point,p.eu),dot(point,p.ev));
    if(p.shape==PrismProfile::Shape::Ellipse)return ellipse(p.A,p.B,p.delta,q-p.m);
    if(p.shape==PrismProfile::Shape::Slot||p.shape==PrismProfile::Shape::RoundedRect)return p.patchKinds.value(prismPatch(p,prismPoint(p,fraction,0)))==PatchFlat?0:1/p.r;
    fraction-=std::floor(fraction);double distance=fraction*prismPerimeter(p);
    for(int k=0;k<p.segments.size();++k){const auto &s=p.segments[k];const double length=segmentLength(s);if(distance<=length||k==p.segments.size()-1){
        if(s.kind==EntityKind::Line)return 0;
        if(s.kind==EntityKind::Arc||s.kind==EntityKind::Circle)return 1/s.radius;
        if(s.kind==EntityKind::Ellipse)return ellipse(s.radius,s.minor,s.axis,profilePoint(s,length>0?distance/length:0)-s.centre);
        return NAN;
    }distance-=length;}return NAN;
}
}

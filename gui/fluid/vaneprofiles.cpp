#include "vaneprofiles.h"
#include <algorithm>
#include <QRegularExpression>
#include <cmath>
namespace Fluid {
std::optional<VaneSet> vaneProfiles(const QVector<VaneSet> &groups, const QStringList &features,
                                  const Containment &tank, QString *error)
{
    auto fail=[&](const QString &why)->std::optional<VaneSet>{if(error)*error=why;return {};};
    if(groups.isEmpty() || groups.size()!=features.size())return fail("missing vane groups");
    VaneSet set=groups.first();
    set.count=0;
    for(const auto &g:groups) {
        if(g.count<2 || g.count>16)return fail("use 2..16 copies per radial group");
        set.count+=g.count;
        if(set.count>16)return fail("use at most 16 radial vanes");
    }
    if(set.count<2 || set.count>16)return fail("use 2..16 uniformly spaced radial vanes");
    set.profiles.resize(set.count);set.profileFeatures.resize(set.count);
    const double pi=std::acos(-1.0);
    for(int i=0;i<groups.size();++i) {
        const auto &g=groups[i];
        const Vec3 shift=g.point-set.point;
        const double axial=dot(shift,set.axis);
        if(norm(g.axis-set.axis)>1e-9 || norm(shift-set.axis*axial)>1e-9*std::max(1.0,tank.R))
            return fail("vane groups need the same directed copy axis");
        for(int j=0;j<g.count;++j) {
            const auto direction=vaneDirection(g,j);
            double angle=std::atan2(dot(direction,set.e2),dot(direction,set.e1));
            if(angle<0)angle+=2*pi;
            const int k=int(std::llround(angle*set.count/(2*pi)))%set.count;
            if(norm(direction-vaneDirection(set,k))>1e-9 || !set.profiles[k].isEmpty())
                return fail("vane groups must tile distinct uniformly spaced rays");
            set.profiles[k]=g.pieces;set.profileFeatures[k]=features[i];
            for(auto &piece:set.profiles[k])for(auto &p:piece)p.ry()+=axial;
        }
    }
    const auto section=sectionPolygon(set,tank,64,error);
    if(!section)return {};
    set.window={0,0,section->first().y(),section->first().y(),0};
    for(const auto &p:*section) {
        set.window.s1=std::max(set.window.s1,p.x());
        set.window.t0=std::min(set.window.t0,p.y());set.window.t1=std::max(set.window.t1,p.y());
    }
    set.window.wall=set.window.s1;
    int edges=0;
    for(const auto &profile:set.profiles) {
        if(profile.isEmpty())return fail("missing vane ray");
        PlateObstacle plate;plate.pieces=profile;
        const auto boundary=plateBoundary(plate);
        if(boundary.isEmpty() || boundary.size()>48)return fail("vane outline needs 1..48 exposed segments; simplify its chords");
        for(const auto &piece:profile) {
            if(piece.size()<3)return fail("vane pieces require three corners");
            for(int i=0;i<piece.size();++i) {
                const auto a=piece[i],b=piece[(i+1)%piece.size()];
                if(!std::isfinite(a.x()) || !std::isfinite(a.y()) || !(std::hypot(b.x()-a.x(),b.y()-a.y())>0))
                    return fail("vane pieces require finite distinct corners");
                ++edges;
            }
        }
    }
    if(edges>2048)return fail("vane profiles exceed 2048 partition edges; simplify the outlines");
    return set;
}
QString vaneOpeningText(const VaneSet &set,int copy)
{
    const auto radial=vaneDirection(set,copy);
    const QString s="("+linearText(radial,-dot(radial,set.point))+")";
    const QString t="("+linearText(set.axis,-dot(set.axis,set.point))+")";
    PlateObstacle plate;plate.pieces=set.profiles[copy];
    const auto boundary=plateBoundary(plate);
    QString distance;QStringList edges,distances,inside;
    for(const auto &edge:boundary) {
        const auto a=edge.a,b=edge.b;const auto d=b-a;
        const double length2=d.x()*d.x()+d.y()*d.y();
        const QString u="("+s+"-("+shortest(a.x())+"))",v="("+t+"-("+shortest(a.y())+"))";
        const QString projection="minimum(1,maximum(0,("+shortest(d.x())+"*"+u+"+"+shortest(d.y())+"*"+v+")/"+shortest(length2)+"))";
        const QString squared="("+u+"-("+shortest(d.x())+")*("+projection+"))^2+("+v+"-("+shortest(d.y())+")*("+projection+"))^2";
        distances.append("("+squared+")");
        distance=distance.isEmpty()?distances.last():"minimum("+distance+","+distances.last()+")";
        const auto normal=radial*(d.y()/std::sqrt(length2))+set.axis*(-d.x()/std::sqrt(length2));
        edges.append(linearText(normal,-dot(normal,set.point)-(d.y()*a.x()-d.x()*a.y())/std::sqrt(length2)));
    }
    // Sign from the complete union, distance from its exposed boundary only.
    // A min/max over convex pieces alone incorrectly admits their shared edges.
    for(const auto &piece:set.profiles[copy]) {
        QStringList tests;
        for(int i=0;i<piece.size();++i) {
            const auto a=piece[i],b=piece[(i+1)%piece.size()];
            const double length=std::hypot(b.x()-a.x(),b.y()-a.y());
            const double ds=(b.y()-a.y())/length,dt=-(b.x()-a.x())/length;
            const auto normal=radial*ds+set.axis*dt;
            const auto edge=linearText(normal,-dot(normal,set.point)-ds*a.x()-dt*a.y());
            tests.append("("+edge+") <= 0");
        }
        inside.append("("+tests.join(" and ")+")");
    }
    QString contact=edges.last();
    for(int i=edges.size()-2;i>=0;--i)contact="("+distances[i]+" == 0 ? ("+edges[i]+") : "+contact+")";
    // At exact contact use an oriented linear edge, avoiding sqrt(0)'s
    // undefined autodiff. Corners remain piecewise differentiable as before.
    return "minimum("+s+",(("+distance+") > 0 ? (("+inside.join(" or ")+") ? -sqrt("+distance+") : sqrt("+distance+")) : "+contact+"))";
}
bool vaneSeedClear(const VaneSet &set,int copy,double s0,double s1,double t0,double t1)
{
    const QVector<QPointF> box{{s0,t0},{s1,t0},{s1,t1},{s0,t1}};
    for(const auto &piece:set.profiles[copy]) {
        const auto clipped=clipConvex(piece,box);
        double area=0;
        for(int i=0;i<clipped.size();++i) {
            const auto a=clipped[i],b=clipped[(i+1)%clipped.size()];area+=a.x()*b.y()-b.x()*a.y();
        }
        if(std::fabs(area)>1e-12*std::max(1.0,(s1-s0)*(t1-t0)))return false;
    }
    return true;
}
QString vaneSegmentCutText(const VaneSet &set,int copy)
{
    const auto ray=vaneDirection(set,copy);
    QString text="function real fluid_window_cut_"+QString::number(copy+1)+"(real u0, real v0, real u1, real v1)\n{\n local lo,hi,aa,bb,uu,vv;\n";
    for(const auto &piece:set.profiles[copy]) {
        text+=" lo := 0; hi := 1;\n";
        for(int i=0;i<piece.size();++i) {
            const auto a=piece[i],b=piece[(i+1)%piece.size()];
            const double length=std::hypot(b.x()-a.x(),b.y()-a.y());
            const double ds=(b.y()-a.y())/length,dt=-(b.x()-a.x())/length;
            text+=" aa := ("+shortest(ds)+")*(u0-("+shortest(a.x())+"))+("+shortest(dt)+")*(v0-("+shortest(a.y())+"));\n";
            text+=" bb := ("+shortest(ds)+")*(u1-u0)+("+shortest(dt)+")*(v1-v0);\n";
            text+=" if bb > 0 then hi := minimum(hi,-aa/bb) else if bb < 0 then lo := maximum(lo,-aa/bb) else if aa > 0 then lo := 2;\n";
        }
        text+=" if lo <= hi then { uu := u0+(u1-u0)*(lo+hi)/2; vv := v0+(v1-v0)*(lo+hi)/2;\n";
        QStringList position;const double point[]={set.point.x,set.point.y,set.point.z},r[]={ray.x,ray.y,ray.z},axis[]={set.axis.x,set.axis.y,set.axis.z};
        for(int j=0;j<3;++j)position.append(shortest(point[j])+"+("+shortest(r[j])+")*uu+("+shortest(axis[j])+")*vv");
        text+=" if fluid_window_"+QString::number(copy+1)+"("+position.join(",")+") < -1e-8 then return 1; };\n";
    }
    return text+" return 0;\n}\n";
}
double vaneOpeningValue(const VaneSet &set,int copy,Vec3 point)
{
    const auto delta=point-set.point;
    const QPointF p(dot(delta,vaneDirection(set,copy)),dot(delta,set.axis));
    bool inside=false;
    PlateObstacle plate;plate.pieces=set.profiles[copy];
    for(const auto &piece:plate.pieces) {
        bool in=true;
        for(int i=0;i<piece.size();++i) {
            const auto a=piece[i],b=piece[(i+1)%piece.size()];
            in=in&&((b.x()-a.x())*(p.y()-a.y())-(b.y()-a.y())*(p.x()-a.x())>=0);
        }
        inside=inside||in;
    }
    double squared=INFINITY;
    for(const auto &edge:plateBoundary(plate)) {
        const auto d=edge.b-edge.a,v=p-edge.a;
        const double u=std::clamp(QPointF::dotProduct(v,d)/QPointF::dotProduct(d,d),0.0,1.0);
        const auto distance=v-d*u;squared=std::min(squared,QPointF::dotProduct(distance,distance));
    }
    return std::min(p.x(),(inside?-1:1)*std::sqrt(squared));
}
QString vaneInteriorAuditText(const VaneSet &set,const QString &constraint,int copy)
{
    const auto ray=vaneDirection(set,copy);
    const QString s=linearText(ray,-dot(ray,set.point)),t=linearText(set.axis,-dot(set.axis,set.point));
    auto at=[](QString value,const QString &vertex){return value.replace(QRegularExpression("\\b([xyz])\\b"),vertex+".\\1");};
    QString text="function real fluid_window_contains_"+QString::number(copy+1)+"(real uu, real vv)\n{\n local u0,v0,u1,v1,nn; nn := 0;\n";
    text+=" foreach edge ee where on_constraint "+constraint+" do {\n";
    text+=" u0 := "+at(s,"ee.vertex[1]")+"; v0 := "+at(t,"ee.vertex[1]")+";\n";
    text+=" u1 := "+at(s,"ee.vertex[2]")+"; v1 := "+at(t,"ee.vertex[2]")+";\n";
    text+=" if ((v0 > vv) != (v1 > vv)) then { if u0+(vv-v0)*(u1-u0)/(v1-v0) > uu then nn += 1; };\n };\n return nn imod 2;\n}\n";
    return text;
}
QVector<QVector<QPointF>> vaneDisplayRegion(const VaneSet &set,const QVector<QPointF> &section,int copy)
{
    const auto pieces=vaneRegion(set,section,copy);
    QVector<QVector<QPointF>> out;
    const int rows=48;
    const double dt=(set.window.t1-set.window.t0)/rows;
    for(int row=0;row<rows;++row) {
        const double t0=set.window.t0+row*dt,t1=t0+dt;
        QVector<QPair<double,double>> intervals;
        for(const auto &piece:pieces) {
            // Intersect with both horizontal ends. Their shared interval is
            // inside a convex polygon for the whole strip (display only).
            double lo[2]={INFINITY,INFINITY},hi[2]={-INFINITY,-INFINITY};
            for(int end=0;end<2;++end) {
                const double t=end?t1:t0;
                for(int i=0;i<piece.size();++i) {
                    const auto a=piece[i],b=piece[(i+1)%piece.size()];
                    if(t<std::min(a.y(),b.y()) || t>std::max(a.y(),b.y()))continue;
                    if(a.y()==b.y()) {lo[end]=std::min(lo[end],std::min(a.x(),b.x()));hi[end]=std::max(hi[end],std::max(a.x(),b.x()));}
                    else {const double s=a.x()+(b.x()-a.x())*(t-a.y())/(b.y()-a.y());lo[end]=std::min(lo[end],s);hi[end]=std::max(hi[end],s);}
                }
            }
            const double low=std::max(lo[0],lo[1]),high=std::min(hi[0],hi[1]);
            if(high>low)intervals.append({low,high});
        }
        std::sort(intervals.begin(),intervals.end());
        for(int i=0;i<intervals.size();++i) {
            double low=intervals[i].first,high=intervals[i].second;
            while(i+1<intervals.size() && intervals[i+1].first<=high)high=std::max(high,intervals[++i].second);
            out.append({{low,t0},{high,t0},{high,t1},{low,t1}});
        }
    }
    return out;
}
}

#include "interfaceevents.h"
#include "vecmath.h"
#include <QHash>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <queue>
#include <limits>
namespace Fluid {
namespace {
// Closest point on a triangle (Ericson, Real-Time Collision Detection, 5.1.5).
double pointTriangle(const Vec3 &p,const Vec3 &a,const Vec3 &b,const Vec3 &c){
    const Vec3 ab=b-a,ac=c-a,ap=p-a;const double d1=dot(ab,ap),d2=dot(ac,ap);if(d1<=0&&d2<=0)return norm(ap);
    const Vec3 bp=p-b;const double d3=dot(ab,bp),d4=dot(ac,bp);if(d3>=0&&d4<=d3)return norm(bp);
    const double vc=d1*d4-d3*d2;if(vc<=0&&d1>=0&&d3<=0)return norm(ap-ab*(d1/(d1-d3)));
    const Vec3 cp=p-c;const double d5=dot(ab,cp),d6=dot(ac,cp);if(d6>=0&&d5<=d6)return norm(cp);
    const double vb=d5*d2-d1*d6;if(vb<=0&&d2>=0&&d6<=0)return norm(ap-ac*(d2/(d2-d6)));
    const double va=d3*d6-d5*d4;if(va<=0&&d4-d3>=0&&d5-d6>=0)return norm(bp-(c-b)*((d4-d3)/((d4-d3)+(d5-d6))));
    const double denominator=1/(va+vb+vc),v=vb*denominator,w=vc*denominator;return norm(ap-ab*v-ac*w);
}
double segmentDistance(const Vec3 &p,const Vec3 &q,const Vec3 &x,const Vec3 &y){
    const Vec3 d=q-p,e=y-x,r=p-x;const double a=dot(d,d),b=dot(d,e),c=dot(d,r),f=dot(e,r),g=dot(e,e);double s=0,t=0;
    const auto clamp=[](double v){return std::max(0.0,std::min(1.0,v));};
    if(a==0){if(g>0)t=clamp(f/g);}
    else if(g==0)s=clamp(-c/a);
    else {const double denominator=a*g-b*b;if(denominator>0)s=clamp((b*f-c*g)/denominator);t=(b*s+f)/g;
        if(t<0){t=0;s=clamp(-c/a);}else if(t>1){t=1;s=clamp((b-c)/a);}}
    return norm(r+d*s-e*t);
}
bool segmentTriangle(const Vec3 &p,const Vec3 &q,const Vec3 &a,const Vec3 &b,const Vec3 &c){
    const Vec3 direction=q-p,ab=b-a,ac=c-a,h=cross(direction,ac);const double determinant=dot(ab,h);
    // Relative roundoff guard only; physical proximity still uses the caller's h threshold.
    constexpr double epsilon=64*std::numeric_limits<double>::epsilon();
    if(std::abs(determinant)<=epsilon*norm(direction)*norm(ab)*norm(ac))return false;
    const Vec3 offset=p-a;const double u=dot(offset,h)/determinant;if(u< -epsilon||u>1+epsilon)return false;
    const Vec3 v=cross(offset,ab);const double w=dot(direction,v)/determinant;if(w< -epsilon||u+w>1+epsilon)return false;
    const double t=dot(ac,v)/determinant;return t>=-epsilon&&t<=1+epsilon;
}
double facetDistance(const EventInput &in,const std::array<int,3> &a,const std::array<int,3> &b){
    double distance=INFINITY;
    for(int k=0;k<3;++k){
        if(segmentTriangle(in.vertices[a[k]],in.vertices[a[(k+1)%3]],in.vertices[b[0]],in.vertices[b[1]],in.vertices[b[2]])
            ||segmentTriangle(in.vertices[b[k]],in.vertices[b[(k+1)%3]],in.vertices[a[0]],in.vertices[a[1]],in.vertices[a[2]]))return 0;
        distance=std::min(distance,pointTriangle(in.vertices[a[k]],in.vertices[b[0]],in.vertices[b[1]],in.vertices[b[2]]));
        distance=std::min(distance,pointTriangle(in.vertices[b[k]],in.vertices[a[0]],in.vertices[a[1]],in.vertices[a[2]]));
        for(int j=0;j<3;++j)distance=std::min(distance,segmentDistance(in.vertices[a[k]],in.vertices[a[(k+1)%3]],in.vertices[b[j]],in.vertices[b[(j+1)%3]]));
    }
    return distance;
}
quint64 cellKey(qint64 x,qint64 y,qint64 z){const auto part=[](qint64 k){return quint64(k+(1<<20))&0x1fffff;};return part(x)<<42|part(y)<<21|part(z);}
// Bunched contact facets are far smaller than the mean edge, so "same sheet" is
// measured along the surface in lengths of h, not in mesh rings.
constexpr double sheetReach=4;
QVector<QVector<int>> vertexRings(const EventInput &in){
    QVector<QVector<int>> ring(in.vertices.size());
    for(const auto &t:in.facets)for(int j=0;j<3;++j){ring[t[j]]<<t[(j+1)%3];ring[t[j]]<<t[(j+2)%3];}
    for(auto &r:ring){std::sort(r.begin(),r.end());r.erase(std::unique(r.begin(),r.end()),r.end());}
    return ring;
}
// Marks every vertex within radius of a source along mesh edges.
void surfaceReach(const EventInput &in,const QVector<QVector<int>> &ring,const QVector<int> &sources,double radius,QVector<double> &distance,QVector<int> &touched){
    using Entry=std::pair<double,int>;std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> queue;
    for(int v:sources){distance[v]=0;touched<<v;queue.push({0,v});}
    while(!queue.empty()){const auto [d,v]=queue.top();queue.pop();if(d>distance[v])continue;
        for(int w:ring[v]){const double next=d+norm(in.vertices[w]-in.vertices[v]);if(next<=radius&&next<distance[w]){if(!std::isfinite(distance[w]))touched<<w;distance[w]=next;queue.push({next,w});}}}
}
double selfRatio(const EventInput &in,double h){
    const int count=int(in.vertices.size());const auto ring=vertexRings(in);
    QVector<double> reach(count,INFINITY);QVector<int> touched;int reached=-1;
    auto sameSheet=[&](int f,const std::array<int,3> &other){
        if(reached!=f){for(int v:touched)reach[v]=INFINITY;touched.clear();const auto &t=in.facets[f];surfaceReach(in,ring,{t[0],t[1],t[2]},sheetReach*h,reach,touched);reached=f;}
        return std::any_of(other.begin(),other.end(),[&](int v){return std::isfinite(reach[v]);});};
    QVector<QVector<int>> near(count);
    for(int v=0;v<count;++v){auto &n=near[v];n<<v;n+=ring[v];for(int w:ring[v])n+=ring[w];std::sort(n.begin(),n.end());n.erase(std::unique(n.begin(),n.end()),n.end());}
    const double cell=2*h;QHash<quint64,QVector<int>> grid;grid.reserve(in.facets.size()*2);
    auto bounds=[&](const std::array<int,3> &t,int axis,bool high){double value=high?-INFINITY:INFINITY;for(int v:t){const auto &p=in.vertices[v];const double x=axis==0?p.x:axis==1?p.y:p.z;value=high?std::max(value,x):std::min(value,x);}return qint64(std::floor(value/cell));};
    for(int f=0;f<in.facets.size();++f){const auto &t=in.facets[f];
        for(qint64 x=bounds(t,0,false);x<=bounds(t,0,true);++x)for(qint64 y=bounds(t,1,false);y<=bounds(t,1,true);++y)for(qint64 z=bounds(t,2,false);z<=bounds(t,2,true);++z)grid[cellKey(x,y,z)]<<f;}
    QVector<int> stamp(in.facets.size(),-1);double smallest=INFINITY;
    for(int f=0;f<in.facets.size();++f){const auto &a=in.facets[f];stamp[f]=f;QVector<int> around;for(int v:a)around+=near[v];std::sort(around.begin(),around.end());
        for(qint64 x=bounds(a,0,false)-1;x<=bounds(a,0,true)+1;++x)for(qint64 y=bounds(a,1,false)-1;y<=bounds(a,1,true)+1;++y)for(qint64 z=bounds(a,2,false)-1;z<=bounds(a,2,true)+1;++z){
            const auto it=grid.constFind(cellKey(x,y,z));if(it==grid.cend())continue;
            for(int g:it.value()){if(g<=f||stamp[g]==f)continue;stamp[g]=f;const auto &b=in.facets[g];
                if(std::any_of(b.begin(),b.end(),[&](int v){return std::binary_search(around.begin(),around.end(),v);}))continue;
                if(sameSheet(f,b))continue;
                smallest=std::min(smallest,facetDistance(in,a,b));}}}
    return smallest/h;
}
double loopRatio(const EventInput &in,double h){
    double smallest=INFINITY;
    for(int i=0;i<in.loops.size();++i){const auto &a=in.loops[i];
        QVector<double> arc(a.size()+1,0.0);for(int s=0;s<a.size();++s)arc[s+1]=arc[s]+norm(in.vertices[a[(s+1)%a.size()]]-in.vertices[a[s]]);
        for(int s=0;s<a.size();++s)for(int t=s+1;t<a.size();++t)if(t-s>=in.wrapEdges&&a.size()-(t-s)>=in.wrapEdges&&arc[t]-arc[s]>=sheetReach*h&&arc.last()-(arc[t]-arc[s])>=sheetReach*h)smallest=std::min(smallest,norm(in.vertices[a[s]]-in.vertices[a[t]]));
        for(int j=i+1;j<in.loops.size();++j)for(int s:a)for(int t:in.loops[j])smallest=std::min(smallest,norm(in.vertices[s]-in.vertices[t]));}
    return smallest/h;
}
}
EventResult detectEvents(const EventInput &in){
    EventResult r;if(in.facets.isEmpty()||!in.profile)return r;
    double total=0;int edges=0;for(const auto &t:in.facets)for(int k=0;k<3;++k){total+=norm(in.vertices[t[(k+1)%3]]-in.vertices[t[k]]);++edges;}
    const double h=r.meanEdge=total/edges;if(!(h>0))return r;
    QSet<int> onLoop,used;for(const auto &loop:in.loops)for(int v:loop)onLoop.insert(v);for(const auto &t:in.facets)for(int v:t)used.insert(v);
    // A free vertex beside its own contact line is near the wall by construction.
    QVector<double> fromLoop(in.vertices.size(),INFINITY);QVector<int> touched;surfaceReach(in,vertexRings(in),onLoop.values().toVector(),sheetReach*h,fromLoop,touched);
    for(int v:used)if(!onLoop.contains(v)&&!std::isfinite(fromLoop[v]))r.minWallRatio=std::min(r.minWallRatio,prismValue(*in.profile,in.vertices[v])/h);
    r.minSelfRatio=selfRatio(in,h);r.minLoopRatio=loopRatio(in,h);
    if(r.minWallRatio<in.wallFactor)r.events<<"wall_touch";
    if(r.minSelfRatio<in.proximityFactor)r.events<<"self_proximity";
    if(r.minLoopRatio<in.proximityFactor)r.events<<"loop_proximity";
    if(in.mirrorNormal){
        const auto &p=*in.profile;const Vec3 centre=p.c+p.eu*p.m.x()+p.ev*p.m.y();double mean=0,lowest=INFINITY,highest=-INFINITY;
        for(int v:used){const double s=dot(*in.mirrorNormal,in.vertices[v]-centre);mean+=s;lowest=std::min(lowest,s);highest=std::max(highest,s);r.minMirrorRatio=std::min(r.minMirrorRatio,std::fabs(s)/h);}
        // The body's own side comes from its mean, so either normal sign works.
        const bool crossed=mean>=0?lowest<0:highest>0;
        if(crossed||r.minMirrorRatio<in.proximityFactor)r.events<<"mirror_touch";
    }
    return r;
}
}

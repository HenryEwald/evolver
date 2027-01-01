#include "clipmesh.h"
#include "vecmath.h"
#include <QMap>
#include <QSet>
#include <algorithm>
#include <limits>
namespace Fluid {
namespace {
using Edge=QPair<int,int>;
Edge edge(int a,int b){return qMakePair(std::min(a,b),std::max(a,b));}
const QString manifoldError="clipped surface is not manifold; move the shape";
const QString grazingError="the shape meets the wall at a grazing angle; move the anchor or change the volume";
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
void triangle(SurfaceMesh &m,int a,int b,int c){if(a!=b&&b!=c&&c!=a)m.triangles.append({{a,b,c},0});}
bool snap(const ClipInput &in,SurfaceMesh &m){
    for(auto &v:m.vertices){
        double value=in.f(v.p);if(!finite(v.p)||!std::isfinite(value))return false;
        if(std::abs(value)>=0.05*in.h)continue;
        for(int k=0;k<5&&std::abs(value)>=1e-13*in.h;++k){
            const auto g=in.gradient(v.p);const double length2=dot(g,g);if(!finite(g)||!(length2>0))return false;
            v.p=v.p-g*(value/length2);value=in.f(v.p);if(!finite(v.p)||!std::isfinite(value))return false;
        }
        if(std::abs(value)>1e-12*in.h)return false;
    }return true;
}
QVector<int> classify(const ClipInput &in,const SurfaceMesh &m){
    QVector<int> result;for(const auto &v:m.vertices){const double f=in.f(v.p);result<< (f>1e-12*in.h?1:f < -1e-12*in.h?-1:0);}return result;
}
bool cut(const ClipInput &in,const SurfaceMesh &source,const QVector<int> &classes,SurfaceMesh &m){
    m.vertices=source.vertices;QMap<Edge,int> intersections;
    auto crossing=[&](int a,int b){
        if(!classes[a])return a;
        if(!classes[b])return b;
        const auto key=edge(a,b);
        if(intersections.contains(key))return intersections.value(key);
        Vec3 lo=source.vertices[a].p,hi=source.vertices[b].p,p;const bool positive=classes[a]>0;
        for(int k=0;k<60;++k){p=(lo+hi)*0.5;const double value=in.f(p);if(!std::isfinite(value))return -1;
            if(std::abs(value)<1e-13*in.h)break;
            if((value>0)==positive)lo=p;else hi=p;}
        if(std::abs(in.f(p))>1e-12*in.h)return -1;
        const int index=int(m.vertices.size());m.vertices.append({p,{0}});intersections[key]=index;return index;
    };
    for(const auto &t:source.triangles){
        bool outside=false,inside=false;for(int v:t.v){outside|=classes[v]<0;inside|=classes[v]>0;}
        if(!outside){triangle(m,t.v[0],t.v[1],t.v[2]);continue;}if(!inside)continue;
        QVector<int> polygon;auto append=[&](int v){if(polygon.isEmpty()||polygon.last()!=v)polygon<<v;};
        for(int k=0;k<3;++k){const int a=t.v[k],b=t.v[(k+1)%3];if(classes[a]>=0)append(a);
            if((classes[a]<0&&classes[b]>=0)||(classes[a]>=0&&classes[b]<0)){const int v=crossing(a,b);if(v<0)return false;append(v);}}
        if(polygon.size()>1&&polygon.first()==polygon.last())polygon.removeLast();
        if(polygon.size()==3)triangle(m,polygon[0],polygon[1],polygon[2]);
        else if(polygon.size()==4){const auto p=[&](int k){return m.vertices[polygon[k]].p;};
            if(norm(p(0)-p(2))<=norm(p(1)-p(3))){triangle(m,polygon[0],polygon[1],polygon[2]);triangle(m,polygon[0],polygon[2],polygon[3]);}
            else {triangle(m,polygon[0],polygon[1],polygon[3]);triangle(m,polygon[1],polygon[2],polygon[3]);}}
    }return true;
}
bool boundary(const ClipInput &in,const SurfaceMesh &m,QVector<QVector<int>> &loops){
    struct Use {int count=0,direction=0,a=-1,b=-1;};QMap<Edge,Use> edges;
    for(const auto &t:m.triangles)for(int k=0;k<3;++k){int a=t.v[k],b=t.v[(k+1)%3];auto &use=edges[edge(a,b)];++use.count;use.direction+=a<b?1:-1;use.a=a;use.b=b;}
    QMap<int,int> next;QMap<int,int> incoming;
    for(const auto &use:edges){
        if(use.count==2){if(use.direction)return false;continue;}if(use.count!=1)return false;
        if(std::abs(in.f(m.vertices[use.a].p))>1e-12*in.h||std::abs(in.f(m.vertices[use.b].p))>1e-12*in.h)return false;
        // Reverse the free triangle's edge to obtain the missing wall band.
        if(next.contains(use.b))return false;
        next[use.b]=use.a;++incoming[use.a];
    }
    for(auto it=next.cbegin();it!=next.cend();++it)if(incoming.value(it.key())!=1)return false;
    loops.clear();while(!next.isEmpty()){
        const int start=next.firstKey();QVector<int> loop;int v=start;
        do {if(!next.contains(v))return false;loop<<v;v=next.take(v);}while(v!=start);
        if(loop.size()<3)return false;
        loops<<loop;
    }return true;
}
bool collapseSmall(const ClipInput &in,SurfaceMesh &m,const QVector<QVector<int>> &loops){
    QSet<int> contact;for(const auto &loop:loops)for(int v:loop)contact.insert(v);
    // Collapse only topologically legal edges. A contact endpoint always wins.
    for(int count=int(m.triangles.size());count>0;--count){
        int tiny=-1;for(int k=0;k<m.triangles.size();++k){const auto &t=m.triangles[k];auto a=m.vertices[t.v[0]].p,b=m.vertices[t.v[1]].p,c=m.vertices[t.v[2]].p;
            if(norm(cross(b-a,c-a))/2<1e-6*in.h*in.h){tiny=k;break;}}
        if(tiny<0)return true;
        const auto t=m.triangles[tiny];QVector<QPair<double,Edge>> candidates;
        for(int k=0;k<3;++k){auto e=edge(t.v[k],t.v[(k+1)%3]);candidates<<qMakePair(norm(m.vertices[e.first].p-m.vertices[e.second].p),e);}std::sort(candidates.begin(),candidates.end());
        bool collapsed=false;
        for(const auto &candidate:candidates){int keep=candidate.second.first,drop=candidate.second.second;if(contact.contains(drop)&&!contact.contains(keep))std::swap(keep,drop);
            if(in.keep&&in.keep(m.vertices[drop].p)){if(in.keep(m.vertices[keep].p))continue;std::swap(keep,drop);}
            QSet<int> nk,nd,opposite;for(const auto &face:m.triangles){bool hasK=false,hasD=false;for(int v:face.v){hasK|=v==keep;hasD|=v==drop;}
                for(int v:face.v){if(v==keep||v==drop)continue;if(hasK)nk.insert(v);if(hasD)nd.insert(v);if(hasK&&hasD)opposite.insert(v);}}
            if((nk&nd)!=opposite||opposite.isEmpty())continue;
            // Two contact vertices may collapse only along the contact boundary.
            if(contact.contains(keep)&&contact.contains(drop)&&opposite.size()!=1)continue;
            bool valid=true;for(const auto &face:m.triangles){bool hasK=false,hasD=false;for(int v:face.v){hasK|=v==keep;hasD|=v==drop;}if(!hasD||hasK)continue;
                Vec3 before[3],after[3];for(int k=0;k<3;++k){before[k]=m.vertices[face.v[k]].p;after[k]=m.vertices[face.v[k]==drop?keep:face.v[k]].p;}
                if(dot(cross(before[1]-before[0],before[2]-before[0]),cross(after[1]-after[0],after[2]-after[0]))<=0){valid=false;break;}}
            if(!valid)continue;
            const auto old=m.triangles;m.triangles.clear();for(const auto &face:old){int v[3];for(int k=0;k<3;++k)v[k]=face.v[k]==drop?keep:face.v[k];triangle(m,v[0],v[1],v[2]);}
            contact.remove(drop);collapsed=true;break;
        }if(!collapsed)return false;
    }return false;
}
double minAngle(const SurfaceMesh &m){
    double angle=180;for(const auto &t:m.triangles)for(int k=0;k<3;++k){auto p=m.vertices[t.v[k]].p,a=m.vertices[t.v[(k+1)%3]].p-p,b=m.vertices[t.v[(k+2)%3]].p-p;const double product=norm(a)*norm(b);
        if(!(product>0)||!std::isfinite(product))return 0;
        angle=std::min(angle,std::acos(std::clamp(dot(a,b)/product,-1.0,1.0))*180/M_PI);}return angle;
}
void compact(SurfaceMesh &m,QVector<QVector<int>> &loops){
    QVector<int> ids(m.vertices.size(),-1);QVector<MeshVertex> vertices;
    for(auto &t:m.triangles)for(int &v:t.v){if(ids[v]<0){ids[v]=int(vertices.size());vertices.append({m.vertices[v].p,{0}});}v=ids[v];}
    for(auto &loop:loops)for(int &v:loop)v=ids[v];
    m.vertices=vertices;
}
}
ClipResult clipToLevelSet(const ClipInput &in){
    ClipResult result;auto fail=[&](const QString &s){result.errors<<s;return result;};
    if(!in.f||!in.gradient||!(in.h>0)||!std::isfinite(in.h)||in.primitive.triangles.isEmpty())return fail("invalid clipping input");
    if(in.primitive.triangles.size()>200000)return fail("mesh facet count exceeds 200000");
    for(const auto &t:in.primitive.triangles)for(int v:t.v)if(v<0||v>=in.primitive.vertices.size())return fail("invalid primitive triangle");
    const auto qualityError=[&] {
        return QString("mesh quality: minimum facet angle %1 degrees is below 5 at edge length %2 (SI)")
            .arg(result.minAngleDegrees,0,'g',12).arg(in.h,0,'g',12);
    };
    auto source=in.primitive;if(!snap(in,source))return fail("cannot project a vertex onto the wall level set");const auto classes=classify(in,source);
    if(!classes.contains(1))return fail(classes.contains(0)?grazingError:QString("the shape lies outside the wall"));
    if(!classes.contains(0)&&!classes.contains(-1)){result.mesh=source;result.minAngleDegrees=minAngle(source);if(result.minAngleDegrees<5)return fail(qualityError());return result;}
    if(!cut(in,source,classes,result.mesh))return fail("cannot locate a wall intersection");
    if(result.mesh.triangles.isEmpty())return fail(grazingError);
    if(!boundary(in,result.mesh,result.loops))return fail(manifoldError);
    if(result.loops.isEmpty()&&classes.contains(0))return fail(grazingError);
    if(!collapseSmall(in,result.mesh,result.loops))
        return fail(QString("mesh quality: cannot collapse degenerate facets at edge length %1 (SI)")
            .arg(in.h,0,'g',12));
    if(result.mesh.triangles.isEmpty())return fail(grazingError);
    if(!boundary(in,result.mesh,result.loops))return fail(manifoldError);
    result.minAngleDegrees=minAngle(result.mesh);if(result.minAngleDegrees<5)return fail(qualityError());
    compact(result.mesh,result.loops);return result;
}
SurfaceMesh icosphere(Vec3 centre,double radius,double h){
    SurfaceMesh m;if(!finite(centre)||!(radius>0)||!std::isfinite(radius)||!(h>0)||!std::isfinite(h))return m;
    const double t=(1+std::sqrt(5.0))/2;const Vec3 points[]={{-1,t,0},{1,t,0},{-1,-t,0},{1,-t,0},{0,-1,t},{0,1,t},{0,-1,-t},{0,1,-t},{t,0,-1},{t,0,1},{-t,0,-1},{-t,0,1}};
    for(auto p:points)m.vertices.append({unit(p),{0}});
    const int faces[][3]={{0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},{1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},{3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},{4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1}};
    for(const auto &f:faces)triangle(m,f[0],f[1],f[2]);
    for(;;){double largest=0;for(const auto &f:m.triangles)for(int k=0;k<3;++k)largest=std::max(largest,norm(m.vertices[f.v[k]].p-m.vertices[f.v[(k+1)%3]].p)*radius);
        if(largest<=h)break;
        if(m.triangles.size()>50000)return {};
        QMap<Edge,int> splits;auto midpoint=[&](int a,int b){const auto e=edge(a,b);if(splits.contains(e))return splits.value(e);int v=int(m.vertices.size());m.vertices.append({unit(m.vertices[a].p+m.vertices[b].p),{0}});splits[e]=v;return v;};
        const auto old=m.triangles;m.triangles.clear();for(const auto &f:old){int a=f.v[0],b=f.v[1],c=f.v[2],ab=midpoint(a,b),bc=midpoint(b,c),ca=midpoint(c,a);triangle(m,a,ab,ca);triangle(m,b,bc,ab);triangle(m,c,ca,bc);triangle(m,ab,bc,ca);}
    }
    for(auto &v:m.vertices){v.p=centre+v.p*radius;if(!finite(v.p))return {};}return m;
}
SurfaceMesh openCylinder(Vec3 a,Vec3 b,double radius,double h){
    SurfaceMesh m;const double length=norm(b-a);if(!finite(a)||!finite(b)||!(length>0)||!std::isfinite(length)||!(radius>0)||!std::isfinite(radius)||!(h>0)||!std::isfinite(h))return m;
    const double around=std::max(3.0,std::ceil(2*M_PI*radius*std::sqrt(2.0)/h)),along=std::max(1.0,std::ceil(length*std::sqrt(2.0)/h));
    if(!std::isfinite(around)||!std::isfinite(along)||around*along>100000)return m;
    const int n=int(around),rows=int(along);const auto basis=frame(a,b-a);
    for(int j=0;j<=rows;++j)for(int k=0;k<n;++k){const double angle=2*M_PI*k/n;const auto p=a+(b-a)*(double(j)/rows)+(basis.eu*std::cos(angle)+basis.ev*std::sin(angle))*radius;if(!finite(p))return {};m.vertices.append({p,{0}});}
    for(int j=0;j<rows;++j)for(int k=0;k<n;++k){int a=j*n+k,b=j*n+(k+1)%n,c=(j+1)*n+k,d=(j+1)*n+(k+1)%n;triangle(m,a,b,c);triangle(m,b,d,c);}
    return m;
}
}

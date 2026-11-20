#include "topology.h"
#include <QMap>
#include <algorithm>
#include <limits>
#include <stdexcept>
namespace Fluid {
namespace {
double component(Vec3 p,int i) { return i==0?p.x:i==1?p.y:p.z; }
bool finite(Vec3 p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
Vec3 low(Vec3 a,Vec3 b) { return {std::min(a.x,b.x),std::min(a.y,b.y),std::min(a.z,b.z)}; }
Vec3 high(Vec3 a,Vec3 b) { return {std::max(a.x,b.x),std::max(a.y,b.y),std::max(a.z,b.z)}; }
void require(bool ok,const char *why) { if(!ok) throw std::invalid_argument(why); }
struct Triangle { Vec3 a,e1,e2,lo,hi,centre; };
struct Node { Vec3 lo,hi; int start=0,count=0,left=-1,right=-1; };
class Gas {
    QVector<Triangle> triangles;
    QVector<int> order;
    QVector<Node> nodes;
    double epsilon;
    int build(int start,int count) {
        Node node; node.start=start; node.count=count;
        node.lo=node.hi=triangles[order[start]].a;
        for(int i=start;i<start+count;++i) { const auto &t=triangles[order[i]]; node.lo=low(node.lo,t.lo); node.hi=high(node.hi,t.hi); }
        const int index=nodes.size(); nodes.append(node);
        if(count>8) {
            const auto span=node.hi-node.lo; int axis=span.y>span.x?1:0;
            if(span.z>component(span,axis)) axis=2;
            const int middle=start+count/2;
            std::nth_element(order.begin()+start,order.begin()+middle,order.begin()+start+count,
                [&](int a,int b) { return component(triangles[a].centre,axis)<component(triangles[b].centre,axis); });
            const int left=build(start,middle-start),right=build(middle,start+count-middle);
            nodes[index].left=left; nodes[index].right=right;
        }
        return index;
    }
    bool box(const Node &node,Vec3 p,Vec3 d) const {
        double from=-epsilon,to=std::numeric_limits<double>::infinity();
        for(int i=0;i<3;++i) {
            double a=(component(node.lo,i)-epsilon-component(p,i))/component(d,i);
            double b=(component(node.hi,i)+epsilon-component(p,i))/component(d,i);
            if(a>b) std::swap(a,b);
            from=std::max(from,a); to=std::min(to,b); if(from>to) return false;
        }
        return true;
    }
    int hits(int index,Vec3 p,Vec3 d,bool &ambiguous,bool &boundary) const {
        const auto &node=nodes[index]; if(!box(node,p,d)) return 0;
        if(node.left>=0) return hits(node.left,p,d,ambiguous,boundary)+hits(node.right,p,d,ambiguous,boundary);
        int count=0;
        for(int i=node.start;i<node.start+node.count;++i) {
            const auto &t=triangles[order[i]]; const auto normal=cross(t.e1,t.e2);
            const auto h=cross(d,t.e2); const double det=dot(t.e1,h);
            if(std::abs(det)<=1e-12*norm(normal)) {
                if(std::abs(dot(p-t.a,normal))<=epsilon*norm(normal)) ambiguous=true;
                continue;
            }
            const auto delta=p-t.a,q=cross(delta,t.e1);
            const double u=dot(delta,h)/det,v=dot(d,q)/det,distance=dot(t.e2,q)/det;
            if(u< -1e-10 || v< -1e-10 || u+v>1+1e-10 || distance< -epsilon) continue;
            if(std::abs(distance)<=epsilon) { boundary=true; continue; }
            if(u<=1e-10 || v<=1e-10 || u+v>=1-1e-10) ambiguous=true;
            ++count;
        }
        return count;
    }
public:
    Gas(const TopologyInput &in,double eps):epsilon(eps) {
        require(in.gasFacets.size()<=200000 && in.gasVertices.size()<=200000,"Topology mesh exceeds 200000 vertices/facets");
        QMap<QPair<int,int>,int> edges; QVector<bool> used(in.gasVertices.size(),false);
        for(const auto &face:in.gasFacets) {
            for(int i:face) require(i>=0 && i<in.gasVertices.size(),"Invalid gas facet index");
            const auto a=in.gasVertices[face[0]],b=in.gasVertices[face[1]],c=in.gasVertices[face[2]];
            const double area=norm(cross(b-a,c-a)); require(std::isfinite(area) && area>0,"Degenerate gas facet");
            triangles.append({a,b-a,c-a,low(a,low(b,c)),high(a,high(b,c)),a+(b-a)*(1.0/3)+(c-a)*(1.0/3)});
            for(int j=0;j<3;++j) { int x=face[j],y=face[(j+1)%3]; if(x>y) std::swap(x,y); ++edges[{x,y}]; used[face[j]]=true; }
        }
        for(int count:edges) require(count==2,"Gas surface must be closed and manifold");
        for(bool value:used) require(value,"Unused gas vertex");
        order.resize(triangles.size()); for(int i=0;i<order.size();++i) order[i]=i;
        nodes.reserve(2*triangles.size()); if(!triangles.isEmpty()) build(0,triangles.size());
    }
    bool inside(Vec3 p) const {
        if(nodes.isEmpty()) return false;
        // Fixed irrational directions; shared-edge or coplanar hits retry.
        for(const auto d:{unit(Vec3{1,std::sqrt(2.0),std::sqrt(3.0)}),unit(Vec3{std::sqrt(5.0),-std::sqrt(7.0),1})}) {
            bool ambiguous=false,boundary=false; const int count=hits(0,p,d,ambiguous,boundary);
            if(boundary) return true; // surface cells conservatively belong to gas
            if(!ambiguous) return count%2!=0;
        }
        throw std::runtime_error("Ambiguous gas ray parity in both directions");
    }
};
struct Barrier {
    QVector<Vec3> vertices; Vec3 normal; int drop;
    bool crosses(Vec3 a,Vec3 b,double eps) const {
        double da=dot(a-vertices[0],normal),db=dot(b-vertices[0],normal);
        // Give centres exactly on the sheet one consistent side. Blocking
        // both outgoing directions would invent a finite-volume sheet region.
        if(std::abs(da)<=eps) da=2*eps;
        if(std::abs(db)<=eps) db=2*eps;
        if((da>eps && db>eps) || (da< -eps && db< -eps)) return false;
        // A move lying in a vane's plane does not cross the sheet.
        if(std::abs(da-db)<=eps) return false;
        const double t=da/(da-db); if(t<0 || t>1) return false;
        const auto p=a+(b-a)*t;
        const int x=(drop+1)%3,y=(drop+2)%3;
        const double px=component(p,x),py=component(p,y); bool inside=false;
        for(int i=0,j=vertices.size()-1;i<vertices.size();j=i++) {
            const double ax=component(vertices[j],x),ay=component(vertices[j],y),bx=component(vertices[i],x),by=component(vertices[i],y);
            const double dx=bx-ax,dy=by-ay,length=std::hypot(dx,dy);
            if(std::abs((px-ax)*dy-(py-ay)*dx)<=eps*length && (px-ax)*(px-bx)+(py-ay)*(py-by)<=eps*eps) return true;
            if((ay>py)!=(by>py) && px<ax+(py-ay)*dx/dy) inside=!inside;
        }
        return inside;
    }
};
}
TopologyResult classifyTopology(const TopologyInput &in)
{
    require(in.insideTank && in.wallDistance,"Topology requires tank predicates");
    require(finite(in.boxMin) && finite(in.boxMax) && finite(in.axis) && finite(in.axisPoint) && finite(in.drain),"Nonfinite topology coordinates");
    const auto span=in.boxMax-in.boxMin; const double extent=std::max({span.x,span.y,span.z});
    require(finite(span) && span.x>0 && span.y>0 && span.z>0 && in.voxels>=2 && in.voxels<=256,"Invalid topology bounds/resolution (2..256)");
    require(std::isfinite(norm(in.axis)) && norm(in.axis)>0 && std::isfinite(in.contactTolerance) && in.contactTolerance>=0,"Invalid topology axis/tolerance");
    const double step=extent/in.voxels,cellVolume=step*step*step,eps=extent*1e-10;
    require(std::isfinite(cellVolume) && cellVolume>0,"Invalid voxel volume");
    for(auto p:in.gasVertices) require(finite(p),"Nonfinite gas vertex");
    Gas gas(in,eps); QVector<Barrier> barriers;
    for(const auto &polygon:in.barriers) {
        require(polygon.size()>=3,"Barrier needs at least three vertices");
        for(auto p:polygon) require(finite(p),"Nonfinite barrier");
        Vec3 normal;
        for(int i=1;i+1<polygon.size() && norm(normal)==0;++i) normal=cross(polygon[i]-polygon[0],polygon[i+1]-polygon[0]);
        require(std::isfinite(norm(normal)) && norm(normal)>0,"Degenerate barrier"); normal=unit(normal);
        for(auto p:polygon) require(std::abs(dot(p-polygon[0],normal))<=eps,"Barrier must be planar");
        int drop=std::abs(normal.y)>std::abs(normal.x)?1:0; if(std::abs(normal.z)>std::abs(component(normal,drop))) drop=2;
        if(component(normal,drop)<0) normal=normal*(-1); // winding-independent centre tie
        barriers.append({polygon,normal,drop});
    }
    TopologyResult result; result.voxelSize=step; std::array<bool,72> bins{};
    const auto basis=frame(in.axisPoint,in.axis);
    for(auto p:in.gasVertices) {
        const double distance=in.wallDistance(p); require(std::isfinite(distance),"Nonfinite wall distance");
        if(std::abs(distance)>in.contactTolerance) continue;
        ++result.contactVertices; const auto delta=p-in.axisPoint;
        const double x=dot(delta,basis.eu),y=dot(delta,basis.ev);
        if(std::hypot(x,y)<=eps) continue; // azimuth is undefined on the axis
        double angle=std::atan2(y,x); if(angle<0) angle+=2*M_PI;
        bins[std::min(71,static_cast<int>(angle*72/(2*M_PI)))]=true;
    }
    const int covered=std::count(bins.begin(),bins.end(),true); result.ringCoverage=covered/72.0; result.ringClosed=covered==72;
    const int nx=std::ceil(span.x/step),ny=std::ceil(span.y/step),nz=std::ceil(span.z/step),count=nx*ny*nz;
    const auto position=[&](int index) { const int x=index%nx,y=(index/nx)%ny,z=index/(nx*ny); return in.boxMin+Vec3{(x+0.5)*step,(y+0.5)*step,(z+0.5)*step}; };
    QVector<unsigned char> liquid(count,0); int tankCount=0,liquidCount=0;
    for(int i=0;i<count;++i) { const auto p=position(i); if(in.insideTank(p)) { ++tankCount; if(!gas.inside(p)) { liquid[i]=1; ++liquidCount; } } }
    int drain=-1;
    if(in.insideTank(in.drain) && !gas.inside(in.drain)) {
        const auto p=in.drain-in.boxMin;
        if(p.x>=0 && p.y>=0 && p.z>=0 && p.x<=span.x && p.y<=span.y && p.z<=span.z)
            drain=std::min(nz-1,static_cast<int>(p.z/step))*nx*ny+std::min(ny-1,static_cast<int>(p.y/step))*nx+std::min(nx-1,static_cast<int>(p.x/step));
    }
    QVector<int> queue; queue.reserve(liquidCount); double reachable=0;
    for(int start=0;start<count;++start) {
        if(!liquid[start]) continue;
        queue.clear(); queue.append(start); liquid[start]=0; bool hasDrain=false;
        for(int head=0;head<queue.size();++head) {
            const int index=queue[head],x=index%nx,y=(index/nx)%ny,z=index/(nx*ny); if(index==drain) hasDrain=true;
            const std::array<int,6> next{{x>0?index-1:-1,x+1<nx?index+1:-1,y>0?index-nx:-1,y+1<ny?index+nx:-1,z>0?index-nx*ny:-1,z+1<nz?index+nx*ny:-1}};
            for(int neighbour:next) if(neighbour>=0 && liquid[neighbour]) {
                bool blocked=false; for(const auto &barrier:barriers) if(barrier.crosses(position(index),position(neighbour),eps)) { blocked=true; break; }
                if(!blocked) { liquid[neighbour]=0; queue.append(neighbour); }
            }
        }
        // Threshold uses the sampled tank volume; denominator retains all liquid.
        if(queue.size()<0.001*tankCount) continue;
        const double volume=queue.size()*cellVolume; result.regions.append({volume,hasDrain}); if(hasDrain) reachable+=queue.size();
    }
    result.severed=result.regions.size()>=2;
    result.reachableFraction=liquidCount?reachable/liquidCount:0;
    return result;
}
}

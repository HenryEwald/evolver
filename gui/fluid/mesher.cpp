#include "mesher.h"
#include "vecmath.h"
#include "vendor/earcut.hpp"
#include <QSet>
#include <array>
#include <limits>
namespace Fluid {
namespace {
using Edge=QPair<int,int>;
Edge edge(int a,int b){return qMakePair(qMin(a,b),qMax(a,b));}
Vec3 centre(const Loop &l){Vec3 c;for(auto p:l.points)c=c+p;return c*(1.0/l.points.size());}
bool circular(const Loop &l){return !l.curveKind.isEmpty()&&std::all_of(l.curveKind.cbegin(),l.curveKind.cend(),[](int k){return k==1;});}
QVector<Vec3> sampled(const Loop &l,double h) {
    QVector<Vec3> result;
    if(l.sampled)return l.points;
    if(circular(l)) {
        const Vec3 c=centre(l),u=unit(l.points[0]-c),n=unit(cross(l.points[1]-l.points[0],l.points[2]-l.points[0])),v=cross(n,u);
        const double r=norm(l.points[0]-c);const int count=qMax(3,int(std::ceil(2*M_PI*r/h)));
        for(int i=0;i<count;++i){double t=2*M_PI*i/count;result.append(c+(u*std::cos(t)+v*std::sin(t))*r);}return result;
    }
    for(int i=0;i<l.points.size();++i){auto a=l.points[i],b=l.points[(i+1)%l.points.size()];const int count=qMax(1,int(std::ceil(std::sqrt(2.0)*norm(b-a)/h)));for(int j=0;j<count;++j)result.append(a+(b-a)*(double(j)/count));}
    return result;
}
double area(const Face &f) {
    const auto &s=f.surface;
    if(f.patch)return f.patchWidth*f.patchHeight;
    if(s.type==SurfaceType::Sphere){if(f.loops.isEmpty())return 4*M_PI*s.radius*s.radius;const double z=dot(centre(f.loops[0])-s.point,s.axis);return 2*M_PI*s.radius*(s.radius-z);}
    if(s.type==SurfaceType::Cylinder)return 2*M_PI*s.radius*norm(centre(f.loops[1])-centre(f.loops[0]));
    if(s.type==SurfaceType::Cone){const double z0=dot(centre(f.loops[0])-s.point,s.axis),z1=dot(centre(f.loops[1])-s.point,s.axis);return M_PI*(s.k*(z0-s.s0)+s.k*(z1-s.s0))*std::fabs(z1-z0)*std::sqrt(1+s.k*s.k);}
    double a=0;for(int k=0;k<f.loops.size();++k){const auto &l=f.loops[k];double v=0;if(circular(l))v=M_PI*std::pow(norm(l.points[0]-centre(l)),2);else {Vec3 sum;for(int i=0;i<l.points.size();++i)sum=sum+cross(l.points[i],l.points[(i+1)%l.points.size()]);v=std::fabs(dot(sum,f.outward))/2;}a+=(k==0?1:-1)*v;}return a;
}
}
SurfaceMesh meshFaces(const Solid &solid,const QVector<int> &faces,double h,MeshDiagnostics *diagnostics,FaceMesh mode) {
    MeshDiagnostics md;SurfaceMesh m;double total=0,size=0;
    if(!std::isfinite(h)||h<=0){md.errors.append("target edge length must be positive and finite");if(diagnostics)*diagnostics=md;return m;}
    for(int fi:faces) {
        if(fi<0||fi>=solid.faces.size()){md.errors.append("invalid face index");continue;}
        const auto &f=solid.faces[fi];double smallest=0;total+=area(f);
        if(f.patch)smallest=qMin(f.patchWidth,f.patchHeight);
        else if(f.surface.type==SurfaceType::Sphere)smallest=2*f.surface.radius;
        else if(f.surface.type==SurfaceType::Cone)smallest=qMin(2*M_PI*qMin(norm(f.loops[0].points[0]-centre(f.loops[0])),norm(f.loops[1].points[0]-centre(f.loops[1]))),norm(centre(f.loops[1])-centre(f.loops[0])));
        else if(f.surface.type==SurfaceType::Cylinder)smallest=qMin(2*M_PI*f.surface.radius,norm(centre(f.loops[1])-centre(f.loops[0])));
        else if(f.surface.type==SurfaceType::Plane) {
            const auto fr=frame(f.surface.point,f.outward);double lo[2]={INFINITY,INFINITY},hi[2]={-INFINITY,-INFINITY};
            for(const auto &l:f.loops)for(auto p:l.points){const double coords[2]={dot(p-fr.origin,fr.eu),dot(p-fr.origin,fr.ev)};for(int k=0;k<2;++k){lo[k]=qMin(lo[k],coords[k]);hi[k]=qMax(hi[k],coords[k]);}}
            smallest=qMin(hi[0]-lo[0],hi[1]-lo[1]);
        } else md.errors.append("unsupported mesh surface");
        size=qMax(size,smallest);
        md.largestLength=md.largestLength>0?qMin(md.largestLength,smallest/4):smallest/4;
        if(mode==FaceMesh::ConvexFan && (f.surface.type!=SurfaceType::Plane || f.patch ||
            f.loops.size()!=1 || f.loops[0].points.size()<3))
            md.errors.append("convex fan needs a single planar boundary loop");
        if(mode==FaceMesh::Standard && smallest<4*h*(1-1e-12))md.errors.append(QString("target edge length too large for face %1; use at most %2").arg(fi).arg(smallest/4,0,'g',17));
    }
    const double estimate=2*total/(std::sqrt(3.0)/4*h*h);md.estimatedFacets=int(qMin(estimate,double(std::numeric_limits<int>::max())));
    if(estimate>200000)md.errors.append("estimated facet count exceeds 200000");
    if(!md.errors.isEmpty()){if(diagnostics)*diagnostics=md;return m;}
    // SI scale-relative welding, shared boundary samples have one identity.
    const double weld=qMax(size, h)*1e-11;QMap<QString,int> ids;
    auto vertex=[&](Vec3 p,int fi){QString key=QString::number(qRound64(p.x/weld))+","+QString::number(qRound64(p.y/weld))+","+QString::number(qRound64(p.z/weld));int v;
        if(ids.contains(key))v=ids[key];else {v=int(m.vertices.size());ids[key]=v;m.vertices.append({p,{}});}if(!m.vertices[v].faces.contains(fi))m.vertices[v].faces.append(fi);return v;};
    auto triangle=[&](int a,int b,int c,int fi){const auto &f=solid.faces[fi];const Vec3 p=m.vertices[a].p,q=m.vertices[b].p,r=m.vertices[c].p;Vec3 n=f.outward;
        if(f.surface.type==SurfaceType::Sphere)n=((p+q+r)*(1.0/3)-f.surface.point)*(f.outwardAway?1:-1);
        if(f.surface.type==SurfaceType::Cylinder||f.surface.type==SurfaceType::Cone){auto y=(p+q+r)*(1.0/3)-f.surface.point;n=(y-f.surface.axis*dot(y,f.surface.axis));if(f.surface.type==SurfaceType::Cone)n=n-f.surface.axis*(norm(n)*f.surface.k);n=n*(f.outwardAway?1:-1);}
        if(f.surface.type==SurfaceType::Torus){auto y=(p+q+r)*(1.0/3)-f.surface.point;auto radial=unit(y-f.surface.axis*dot(y,f.surface.axis));n=(y-radial*f.surface.radius)*(f.outwardAway?1:-1);}
        // R4: a Freeform patch keeps its grid orientation, flipped by outwardAway.
        if(f.surface.type==SurfaceType::Freeform||f.surface.type==SurfaceType::Prism)n=cross(q-p,r-p)*(f.outwardAway?1:-1);
        if(f.surface.type==SurfaceType::Revolved)n=cross(q-p,r-p)*(f.patchForward?1:-1);
        if(dot(cross(q-p,r-p),n)<0)std::swap(b,c);
        if(a==b||b==c||a==c||norm(cross(q-p,r-p))<h*h*1e-14)return;
        m.triangles.append({{a,b,c},fi});};
    int coneCount=0;
    for(const auto &f:solid.faces)if(f.surface.type==SurfaceType::Cone&&!f.patch)for(const auto &l:f.loops)coneCount=qMax(coneCount,int(std::ceil(2*M_PI*norm(l.points[0]-centre(l))/h)));
    auto boundarySamples=[&](const Loop &l){if(!coneCount||!circular(l))return sampled(l,h);QVector<Vec3> result;auto c=centre(l),u=unit(l.points[0]-c),n=unit(cross(l.points[1]-l.points[0],l.points[2]-l.points[0])),v=cross(n,u);const double r=norm(l.points[0]-c);for(int i=0;i<coneCount;++i){double t=2*M_PI*i/coneCount;result.append(c+(u*std::cos(t)+v*std::sin(t))*r);}return result;};
    for(int fi:faces) {
        const auto &f=solid.faces[fi];const auto &s=f.surface;
        if(f.patch) {
            const int cols=qMax(f.patchCols,int(std::ceil(std::sqrt(2.0)*f.patchWidth/h))),rows=qMax(f.patchRows,int(std::ceil(std::sqrt(2.0)*f.patchHeight/h)));
            QVector<QVector<int>> grid(cols+1,QVector<int>(rows+1));
            for(int i=0;i<=cols;++i)for(int j=0;j<=rows;++j)grid[i][j]=vertex(f.patch(double(i)/cols,double(j)/rows),fi);
            for(int i=0;i<cols;++i)for(int j=0;j<rows;++j){triangle(grid[i][j],grid[i+1][j],grid[i+1][j+1],fi);triangle(grid[i][j],grid[i+1][j+1],grid[i][j+1],fi);}
        } else if(s.type==SurfaceType::Plane) {
            if(mode==FaceMesh::ConvexFan) {
                const auto &loop=f.loops[0];
                const int middle=vertex(centre(loop),fi);
                for(int i=0;i<loop.points.size();++i)
                    triangle(vertex(loop.points[i],fi),vertex(loop.points[(i+1)%loop.points.size()],fi),middle,fi);
                continue;
            }
            // A tensor grid avoids the long, thin diagonals produced by earcut
            // on a densely sampled rectangle. Use the same boundary counts as
            // sampled(), so adjacent faces retain identical welded vertices.
            if(f.loops.size()==1&&f.loops[0].points.size()==4&&!circular(f.loops[0])) {
                const auto &p=f.loops[0].points;const Vec3 a=p[1]-p[0],b=p[3]-p[0];
                if(std::fabs(dot(a,b))<=1e-12*norm(a)*norm(b)&&norm(p[2]-p[0]-a-b)<=weld*2) {
                    const int nx=int(std::ceil(std::sqrt(2.0)*norm(a)/h)),ny=int(std::ceil(std::sqrt(2.0)*norm(b)/h));
                    QVector<QVector<int>> grid(nx+1,QVector<int>(ny+1));
                    for(int i=0;i<=nx;++i)for(int j=0;j<=ny;++j)grid[i][j]=vertex(p[0]+a*(double(i)/nx)+b*(double(j)/ny),fi);
                    for(int i=0;i<nx;++i)for(int j=0;j<ny;++j){triangle(grid[i][j],grid[i+1][j],grid[i+1][j+1],fi);triangle(grid[i][j],grid[i+1][j+1],grid[i][j+1],fi);}
                    continue;
                }
            }
            auto fr=frame(s.point,f.outward);std::vector<std::vector<std::array<double,2>>> polygon;QVector<int> indices;
            for(const auto &l:f.loops){std::vector<std::array<double,2>> ring;for(auto p:boundarySamples(l)){ring.push_back({dot(p-fr.origin,fr.eu),dot(p-fr.origin,fr.ev)});indices.append(vertex(p,fi));}polygon.push_back(ring);}
            const auto tris=mapbox::earcut<uint32_t>(polygon);for(size_t i=0;i<tris.size();i+=3)triangle(indices[tris[i]],indices[tris[i+1]],indices[tris[i+2]],fi);
            // Earcut can discard collinear boundary samples. Put each discarded
            // point back by splitting its containing triangle edge.
            for(int v:indices){bool used=false;for(const auto &t:m.triangles)if(t.face==fi)for(int k:t.v)used|=k==v;if(used)continue;
                const int count=int(m.triangles.size());for(int ti=0;ti<count;++ti){auto t=m.triangles[ti];if(t.face!=fi)continue;for(int j=0;j<3;++j){int a=t.v[j],b=t.v[(j+1)%3],c=t.v[(j+2)%3];auto ab=m.vertices[b].p-m.vertices[a].p,av=m.vertices[v].p-m.vertices[a].p;const double u=dot(av,ab)/dot(ab,ab);if(u>1e-12&&u<1-1e-12&&norm(av-ab*u)<weld*2){m.triangles[ti]={{a,v,c},fi};triangle(v,b,c,fi);break;}}}
            }
        } else if(s.type==SurfaceType::Sphere&&f.loops.isEmpty()) {
            const double t=(1+std::sqrt(5.0))/2;
            const Vec3 points[]={{-1,t,0},{1,t,0},{-1,-t,0},{1,-t,0},{0,-1,t},{0,1,t},{0,-1,-t},{0,1,-t},{t,0,-1},{t,0,1},{-t,0,-1},{-t,0,1}};
            int v[12];for(int i=0;i<12;++i)v[i]=vertex(s.point+unit(points[i])*s.radius,fi);
            const int tris[][3]={{0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},{1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},{3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},{4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1}};
            for(const auto &tr:tris)triangle(v[tr[0]],v[tr[1]],v[tr[2]],fi);
        } else {
            const auto base=boundarySamples(f.loops[0]);const Vec3 c=centre(f.loops[0]),u=unit(base[0]-c),v=cross(s.axis,u);const int count=int(base.size());
            double z0=dot(c-s.point,s.axis),z1=0,arc=0;
            if(s.type==SurfaceType::Sphere)arc=s.radius*std::acos(qBound(-1.0,z0/s.radius,1.0));
            else {z1=dot(centre(f.loops[1])-s.point,s.axis);arc=std::fabs(z1-z0)*(s.type==SurfaceType::Cone?std::sqrt(1+s.k*s.k):1);}
            const int rows=qMax(1,int(std::ceil(arc/h)));QVector<int> previous;for(auto p:base)previous.append(vertex(p,fi));
            for(int j=1;j<=rows;++j){QVector<int> current;
                if(s.type==SurfaceType::Sphere&&j==rows){const int pole=vertex(s.point+s.axis*s.radius,fi);for(int k=0;k<count;++k)triangle(previous[k],previous[(k+1)%count],pole,fi);break;}
                double z,r;
                if(s.type==SurfaceType::Sphere){const double t=arc/s.radius*(1-double(j)/rows);z=s.radius*std::cos(t);r=s.radius*std::sin(t);}
                else {z=z0+(z1-z0)*double(j)/rows;r=s.type==SurfaceType::Cone?s.k*(z-s.s0):s.radius;}
                for(int k=0;k<count;++k){const double t=2*M_PI*k/count;current.append(vertex((s.type==SurfaceType::Cylinder?c+(centre(f.loops[1])-c)*(double(j)/rows):s.point+s.axis*z)+(u*std::cos(t)+v*std::sin(t))*r,fi));}
                for(int k=0;k<count;++k){const int next=(k+1)%count;triangle(previous[k],previous[next],current[next],fi);triangle(previous[k],current[next],current[k],fi);}previous=current;
            }
        }
    }
    // Split each triangle's longest edge; both incident triangles use one midpoint.
    // This is longest-edge bisection with propagation across shared edges.
    for(int pass=0;pass<32;++pass) {
        QMap<Edge,int> splits;
        for(const auto &t:m.triangles){int longest=0;
            for(int j=1;j<3;++j)if(norm(m.vertices[t.v[j]].p-m.vertices[t.v[(j+1)%3]].p)>norm(m.vertices[t.v[longest]].p-m.vertices[t.v[(longest+1)%3]].p))longest=j;
            const auto key=edge(t.v[longest],t.v[(longest+1)%3]);if(splits.contains(key))continue;
            const auto a=m.vertices[key.first].p,b=m.vertices[key.second].p;if(norm(b-a)<=h*(1+1e-12))continue;
            Vec3 p=(a+b)*0.5;const auto &s=solid.faces[t.face].surface;
            if(s.type==SurfaceType::Sphere)p=s.point+unit(p-s.point)*s.radius;
            else if(s.type==SurfaceType::Cone){auto y=p-s.point;const double z=dot(y,s.axis);p=s.point+s.axis*z+unit(y-s.axis*z)*(s.k*(z-s.s0));}
            else if(s.type==SurfaceType::Cylinder&&solid.faces[t.face].patch){auto y=p-s.point;p=s.point+s.axis*dot(y,s.axis)+unit(y-s.axis*dot(y,s.axis))*s.radius;}
            else if(s.type==SurfaceType::Torus){auto y=p-s.point;auto radial=unit(y-s.axis*dot(y,s.axis));auto c=s.point+radial*s.radius;p=c+unit(p-c)*s.minor;}
            else if(s.type==SurfaceType::Cylinder){const auto &f=solid.faces[t.face];const auto lo=centre(f.loops[0]),hi=centre(f.loops[1]);const double fraction=dot(p-lo,s.axis)/dot(hi-lo,s.axis);const auto c=lo+(hi-lo)*fraction;auto y=p-c;p=c+unit(y-s.axis*dot(y,s.axis))*s.radius;}
            splits[key]=vertex(p,t.face);
        }
        if(splits.isEmpty())break;
        const auto old=m.triangles;m.triangles.clear();
        for(const auto &t:old){int mid[3],n=0;for(int j=0;j<3;++j){mid[j]=splits.value(edge(t.v[j],t.v[(j+1)%3]),-1);if(mid[j]>=0)++n;}
            if(n==0){m.triangles.append(t);continue;}
            if(n==3){for(int j=0;j<3;++j)triangle(t.v[j],mid[j],mid[(j+2)%3],t.face);triangle(mid[0],mid[1],mid[2],t.face);}
            else if(n==1){int j=0;while(mid[j]<0)++j;triangle(t.v[j],mid[j],t.v[(j+2)%3],t.face);triangle(mid[j],t.v[(j+1)%3],t.v[(j+2)%3],t.face);}
            else {int j=0;while(mid[j]>=0)++j;int a=t.v[(j+1)%3],b=t.v[(j+2)%3],c=t.v[j],ab=mid[(j+1)%3],bc=mid[(j+2)%3];triangle(b,bc,ab,t.face);triangle(a,ab,c,t.face);triangle(ab,bc,c,t.face);}
        }
        if(m.triangles.size()>200000){md.errors.append("mesh facet count exceeds 200000");break;}
    }
    for(auto &v:m.vertices)v.faces.clear();
    for(const auto &t:m.triangles)for(int v:t.v)if(!m.vertices[v].faces.contains(t.face))m.vertices[v].faces.append(t.face);
    if(diagnostics)*diagnostics=md;
    return m;
}
SurfaceMesh meshFacesCached(const Solid &solid,const QVector<int> &faces,double h,MeshDiagnostics *diagnostics,InterfaceMeshCache &cache) {
    // Infinite prisms have no boundary loops; the analytic cache key cannot
    // distinguish their profile or drawn axial range. Mesh the patch directly.
    for(int fi:faces)if(fi>=0&&fi<solid.faces.size()&&solid.faces[fi].surface.type==SurfaceType::Prism)return meshFaces(solid,faces,h,diagnostics);
    auto key=[&](const Face &f){const double tolerance=h*1e-9;auto number=[&](double v){return QString::number(qRound64(v/tolerance));};
        auto point=[&](Vec3 p){return number(p.x)+","+number(p.y)+","+number(p.z);};
        auto axis=[](Vec3 n){if(n.x<-1e-12||(std::fabs(n.x)<1e-12&&n.y<-1e-12)||(std::fabs(n.x)<1e-12&&std::fabs(n.y)<1e-12&&n.z<0))n=n*(-1);return n;};
        QStringList points;for(const auto &l:f.loops)for(auto p:l.points)points.append(point(p));points.sort();
        const auto &s=f.surface;QString surface;const auto n=axis(s.axis);
        if(s.type==SurfaceType::Plane)surface=point(n)+":"+number(dot(n,s.point));
        else if(s.type==SurfaceType::Sphere)surface=point(s.point)+":"+number(s.radius)+(f.loops.isEmpty()?QString():":"+point(s.axis));
        else if(s.type==SurfaceType::Cylinder)surface=point(n)+":"+point(s.point-n*dot(s.point,n))+":"+number(s.radius);
        else surface=point(s.axis)+":"+point(s.point+s.axis*s.s0)+":"+number(s.k);
        return QString::number(int(s.type))+":"+surface+":"+points.join(";");};
    QVector<int> fresh;for(int fi:faces)if(!cache.faces.contains(key(solid.faces[fi])))fresh.append(fi);
    SurfaceMesh result;if(!fresh.isEmpty())result=meshFaces(solid,fresh,h,diagnostics);else if(diagnostics)*diagnostics={};
    if(diagnostics&&!diagnostics->errors.isEmpty())return result;
    for(int fi:fresh){SurfaceMesh face;QMap<int,int> ids;for(const auto &t:result.triangles)if(t.face==fi){auto copy=t;for(int j=0;j<3;++j){if(!ids.contains(t.v[j])){ids[t.v[j]]=face.vertices.size();face.vertices.append(result.vertices[t.v[j]]);}copy.v[j]=ids[t.v[j]];}face.triangles.append(copy);}const auto k=key(solid.faces[fi]);cache.faces[k]=face;cache.normals[k]=solid.faces[fi].outward;}
    const double tolerance=h*1e-9;QMap<QString,int> vertices;
    auto vertexKey=[&](Vec3 p){return QString::number(qRound64(p.x/tolerance))+","+QString::number(qRound64(p.y/tolerance))+","+QString::number(qRound64(p.z/tolerance));};
    for(int i=0;i<result.vertices.size();++i)vertices[vertexKey(result.vertices[i].p)]=i;
    for(int fi:faces)if(!fresh.contains(fi)){const auto k=key(solid.faces[fi]);const auto &face=cache.faces[k];QVector<int> ids;
        for(const auto &v:face.vertices){const auto vk=vertexKey(v.p);if(!vertices.contains(vk)){vertices[vk]=result.vertices.size();result.vertices.append({v.p,{fi}});}ids.append(vertices[vk]);}
        for(auto t:face.triangles){for(int &v:t.v)v=ids[v];t.face=fi;if(dot(cache.normals[k],solid.faces[fi].outward)<0)std::swap(t.v[1],t.v[2]);result.triangles.append(t);}
    }
    for(auto &v:result.vertices)v.faces.clear();
    for(const auto &t:result.triangles)for(int v:t.v)if(!result.vertices[v].faces.contains(t.face))result.vertices[v].faces.append(t.face);
    return result;
}
}

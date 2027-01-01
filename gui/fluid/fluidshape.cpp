#include "fluidshape.h"
#include "prismfield.h"
#include "reportscales.h"
#include "clipmesh.h"
#include "units.h"
#include "vecmath.h"
#include <algorithm>
#include <cmath>
#include <iterator>
namespace Fluid {
namespace {
std::optional<double> requestedVolume(const FluidDesign &d,const Feature &f,const Evaluator &e,QString *why){
    const auto mode=f.dims.value("volume_mode","physical");
    if(mode!="physical"&&mode!="normalized"){if(why)*why="unknown volume mode";return {};}
    std::optional<double> scale;
    if(mode=="normalized"){
        if(d.reportScales.isDefault()){if(why)*why="normalized volumes need report scales";return {};}
        scale=reportScaleLength(d,why);if(!scale)return {};
    }
    const auto value=e.value(f.dims.value("volume"),why);if(!value)return {};
    const double volume=scale?*value*std::pow(*scale,3):toSI(Quantity::Volume,effectiveUnits(d.units).length,*value);
    if(!(volume>0)||!std::isfinite(volume)){if(why)*why="volume must be positive and finite";return {};}return volume;
}
// FIX-509: a contact line has one vertex on each sharp corner it meets. An edge that cuts
// across a corner lies on neither wall, and its wall integrals are wrong. Where a corner
// passes through the primitive, move the nearest vertex onto it before clipping.
void meetCorners(const PrismProfile &host,SurfaceMesh &m,double tolerance){
    struct Hit {int vertex;Vec3 p;};QVector<Hit> hits;
    for(int corner:host.sharpCorners){const auto base=prismCorner(host,corner);
        auto local=[&](int v){const auto y=m.vertices[v].p-base;return QPointF(dot(y,host.eu),dot(y,host.ev));};
        auto cross2=[](QPointF a,QPointF b){return a.x()*b.y()-a.y()*b.x();};
        for(const auto &t:m.triangles){const QPointF q[]={local(t.v[0]),local(t.v[1]),local(t.v[2])};const double whole=cross2(q[1]-q[0],q[2]-q[0]);
            if(std::abs(whole)<=tolerance*tolerance)continue;
            double weight[3];bool inside=true;for(int k=0;k<3;++k){weight[k]=cross2(q[(k+1)%3],q[(k+2)%3])/whole;inside&=weight[k]>=-1e-12;}
            if(!inside)continue;
            double w=0;for(int k=0;k<3;++k)w+=weight[k]*dot(m.vertices[t.v[k]].p-base,host.a);
            const auto p=base+host.a*w;
            if(std::any_of(hits.cbegin(),hits.cend(),[&](const Hit &h){return norm(h.p-p)<=tolerance;}))continue;
            int near=t.v[0];for(int v:t.v)if(norm(m.vertices[v].p-p)<norm(m.vertices[near].p-p))near=v;
            hits<<Hit{near,p};
        }
    }
    QMap<int,int> uses;for(const auto &h:hits)++uses[h.vertex];
    // Two hits at one vertex: the shape only grazes the corner.
    for(const auto &h:hits)if(uses[h.vertex]==1)m.vertices[h.vertex].p=h.p;
}
ShapeMesh clippedPrimitive(const PrismProfile &host,SurfaceMesh primitive,double h){
    if(!host.sharpCorners.isEmpty())meetCorners(host,primitive,1e-9*h);
    ClipInput input;input.primitive=std::move(primitive);input.h=h;
    if(!host.sharpCorners.isEmpty())input.keep=[&](const Vec3 &x){return prismCornerAt(host,x,1e-9*h)>=0;};
    input.f=[&](const Vec3 &x){return prismValue(host,x);};
    // prismNormal is a unit normal, not the gradient of the ellipse level
    // set. Differentiate the actual scalar field for the Newton projection.
    input.gradient=[&](const Vec3 &x){const double step=std::max(h*1e-4,host.inradius*1e-7);
        const Vec3 dx{step,0,0},dy{0,step,0},dz{0,0,step};
        return Vec3{(input.f(x+dx)-input.f(x-dx))/(2*step),(input.f(x+dy)-input.f(x-dy))/(2*step),(input.f(x+dz)-input.f(x-dz))/(2*step)};};
    const auto clip=clipToLevelSet(input);ShapeMesh result;result.mesh=clip.mesh;result.loops=clip.loops;result.errors=clip.errors;
    for(const auto &loop:result.loops)for(int v:loop)result.mesh.vertices[v].faces={0,1};
    if(result.errors.isEmpty()){
        result.seedVolume=shapeVolume(result,host);
        if(!(result.seedVolume>0)||!std::isfinite(result.seedVolume))result.errors<<"starting shape has no positive finite volume";
        if(!host.infinite)for(const auto &v:result.mesh.vertices){const double w=dot(v.p-host.c,host.a);if(w<host.w0||w>host.w1){result.errors<<"starting shape extends beyond the finite host wall";break;}}
    }return result;
}
// FIX-072: a sphere clipped by the wall leaves a sliver where an icosphere
// vertex lies just outside the snap band, so the 5 degree quality gate
// refused about one wall-side blob click in five. The sphere is the same in
// any orientation: when the first (unrotated) clip fails only on quality,
// retry with a fixed sequence of rotations about the centre. A shape that
// already meshes is unchanged, and the threshold stays 5 degrees.
ShapeMesh clippedSphere(const PrismProfile &host,Vec3 centre,double radius,double h){
    auto result=clippedPrimitive(host,icosphere(centre,radius,h),h);
    const auto quality=[](const ShapeMesh &r){return !r.errors.isEmpty()&&r.errors.first().startsWith("mesh quality:");};
    const Vec3 axis=unit(Vec3{1,1.6180339887498949,0.7071067811865476});
    for(int k=1;k<=12&&quality(result);++k){
        const double angle=k*0.6180339887498949,c=std::cos(angle),s=std::sin(angle);
        auto sphere=icosphere(centre,radius,h);
        for(auto &v:sphere.vertices){const Vec3 p=v.p-centre;
            v.p=centre+p*c+cross(axis,p)*s+axis*(dot(axis,p)*(1-c));}
        auto retry=clippedPrimitive(host,std::move(sphere),h);
        if(retry.errors.isEmpty()){result=retry;break;}
    }
    return result;
}
std::optional<Vec3> blobCentre(const QString &text,const Evaluator &e,QString *why){
    QStringList parts;int begin=0,depth=0;for(int k=0;k<text.size();++k){if(text[k]=='(')++depth;else if(text[k]==')')--depth;else if(text[k]==','&&!depth){parts<<text.mid(begin,k-begin);begin=k+1;}}
    parts<<text.mid(begin);if(depth||parts.size()!=3){if(why)*why="centre must contain three length expressions: x,y,z";return {};}
    const auto x=e.length(parts[0],why),y=e.length(parts[1],why),z=e.length(parts[2],why);if(!x||!y||!z)return {};return Vec3{*x,*y,*z};
}
std::optional<Solid> convexExtrusion(const FluidDesign &design, const Feature &feature, QString *why)
{
    const auto fail = [&](const QString &text) -> std::optional<Solid> {
        *why = feature.name + ": " + text;
        return {};
    };
    if (feature.kind != FeatureKind::Extrude || feature.profileOpen || feature.suppressed)
        return fail("choose a closed extrusion");

    const auto sketch = std::find_if(design.sketches.cbegin(), design.sketches.cend(),
        [&](const Sketch &s) { return s.id == feature.sketch; });
    if (sketch == design.sketches.cend() || sketch->plane == SketchPlane::Face)
        return fail("the extrusion needs a sketch on a datum plane");

    // Evaluating the standalone extrusion rules out a dependency on a fluid.
    auto standalone = design;
    standalone.features = {feature};
    standalone.features[0].dims.remove("target_volume");
    QStringList errors;
    const auto solids = evaluate(standalone, &errors);
    if (!errors.isEmpty() || solids.size() != 1)
        return fail(errors.isEmpty() ? QString("the extrusion is unavailable") : errors.join("; "));
    const auto &solid = solids.first();
    if (!(solid.volume > 0) || !std::isfinite(solid.volume))
        return fail("the extrusion needs a positive finite volume");

    QVector<Vec3> corners;
    for (const auto &face : solid.faces) {
        if (face.surface.type != SurfaceType::Plane || face.loops.size() != 1 ||
            face.loops.first().points.size() < 3 ||
            std::any_of(face.loops.first().curveKind.cbegin(), face.loops.first().curveKind.cend(),
                [](int kind) { return kind != 0; }))
            return fail("use a straight-edged extrusion without holes");
        corners += face.loops.first().points;
    }
    const double tolerance = 1e-10 * std::cbrt(solid.volume);
    for (const auto &face : solid.faces)
        for (const auto &point : corners)
            if (dot(point - face.surface.point, face.outward) > tolerance)
                return fail("the extrusion must be convex");
    return solid;
}

ShapeMesh solidSeedMesh(const FluidDesign &design, const Feature &seed, double volume, double h)
{
    ShapeMesh result;
    const auto fail = [&](const QString &why) {
        result.errors << why;
        return result;
    };
    QString why;
    const auto *wall = design.feature(seed.dims.value("host"));
    if (!wall || wall->suppressed || wall->kind != FeatureKind::Extrude || wall->role != Role::Wall)
        return fail("Choose a closed vessel or finite circular Tube for the free seed");
    std::optional<PrismProfile> tube;
    std::optional<Solid> vessel;
    if (wall->dims.value("tube") == "inside") {
        tube = fluidShapeHost(design, seed, &why);
        if (!tube) return fail(why);
        if (tube->infinite || tube->shape != PrismProfile::Shape::Circle)
            return fail("A free seed in a Tube needs a finite circular wall");
    } else {
        vessel = convexExtrusion(design, *wall, &why);
        if (!vessel) return fail(why);
    }

    const auto *source = design.feature(seed.dims.value("source"));
    if (!source || source->role != Role::Ghost)
        return fail("Choose a closed construction extrusion for the seed");
    const auto construction = convexExtrusion(design, *source, &why);
    if (!construction) return fail(why);
    const auto &solid = *construction;
    QVector<int> faces;
    for (const auto &face : solid.faces)
        faces << face.index;

    const double scale = std::cbrt(volume / solid.volume);
    MeshDiagnostics diagnostics;
    result.mesh = meshFaces(solid, faces, h / scale, &diagnostics, FaceMesh::ConvexFan);
    result.warnings = diagnostics.warnings;
    if (!diagnostics.errors.isEmpty())
        return fail(diagnostics.errors.join("; "));
    if (result.mesh.triangles.isEmpty())
        return fail("The construction extrusion produced no triangles");

    // Measure closure and a translation-invariant volume and centroid from
    // the meshed faces. Opposite directed uses must cancel on every edge.
    const Vec3 origin = result.mesh.vertices.first().p;
    QMap<QPair<int, int>, QPair<int, int>> edgeUses;
    long double signedVolume = 0;
    Vec3 moment{};
    for (auto &triangle : result.mesh.triangles) {
        triangle.face = 0;
        const Vec3 a = result.mesh.vertices[triangle.v[0]].p - origin;
        const Vec3 b = result.mesh.vertices[triangle.v[1]].p - origin;
        const Vec3 c = result.mesh.vertices[triangle.v[2]].p - origin;
        const double tetrahedron = dot(a, cross(b, c)) / 6;
        signedVolume += tetrahedron;
        moment = moment + (a + b + c) * (tetrahedron / 4);
        for (int i = 0; i < 3; ++i) {
            const int from = triangle.v[i], to = triangle.v[(i + 1) % 3];
            auto &use = edgeUses[qMakePair(qMin(from, to), qMax(from, to))];
            ++use.first;
            use.second += from < to ? 1 : -1;
        }
    }
    for (const auto &use : edgeUses)
        if (use.first != 2 || use.second != 0)
            return fail("The construction mesh is not a closed oriented shell");
    if (std::abs(signedVolume / solid.volume - 1) > 1e-8 || !std::isfinite(signedVolume))
        return fail("The shell volume disagrees with the construction extrusion");
    const Vec3 centre = origin + moment * (1 / double(signedVolume));
    const double tolerance = 1e-10 * (tube ? tube->r : std::cbrt(vessel->volume));
    for (auto &vertex : result.mesh.vertices) {
        vertex.p = centre + (vertex.p - centre) * scale;
        vertex.faces = {0};
        if (tube) {
            const double axial = dot(vertex.p - tube->c, tube->a);
            if (!(axial > tube->w0 + tolerance && axial < tube->w1 - tolerance))
                return fail("The scaled seed reaches an open Tube end");
            if (!(prismValue(*tube, vertex.p) > tolerance))
                return fail("The scaled seed reaches the Tube wall");
        } else {
            for (const auto &face : vessel->faces)
                if (!(dot(vertex.p - face.surface.point, face.outward) < -tolerance))
                    return fail(QString("The scaled seed reaches vessel face %1").arg(face.index + 1));
        }
    }

    signedVolume = 0;
    for (const auto &triangle : result.mesh.triangles) {
        const Vec3 a = result.mesh.vertices[triangle.v[0]].p - centre;
        const Vec3 b = result.mesh.vertices[triangle.v[1]].p - centre;
        const Vec3 c = result.mesh.vertices[triangle.v[2]].p - centre;
        if (!(norm(cross(b - a, c - a)) > 0))
            return fail("The scaled seed has a degenerate facet");
        signedVolume += dot(a, cross(b, c)) / 6;
    }
    if (!std::isfinite(signedVolume) || std::abs(signedVolume / volume - 1) > 1e-8)
        return fail("The scaled seed did not preserve the requested volume");
    result.seedVolume = double(signedVolume);
    return result;
}

ShapeMesh dropMesh(const PrismProfile &host,Vec3 centre,double volume,double h){
    ShapeMesh result;double radius=std::cbrt(3*volume/(2*M_PI)),previousRadius=0,previousVolume=0;
    // Secant corrections after the first sample. The zero-radius sample has zero
    // volume and supplies the initial secant without another mesh. A step past the
    // inradius samples the inradius itself: on a sharply curved end the secant
    // overshoots a radius that holds the volume. Only a drop that does not fit at
    // the inradius is refused; after that sample the steps bisect a bracket.
    bool capped=false;double low=0,high=host.inradius;
    for(int step=0;step<=12;++step){
        if(!(radius>0)||!std::isfinite(radius)){result.errors<<"drop radius correction failed";return result;}
        if(radius>host.inradius){if(capped){result.errors<<"too big for a drop here: use Plug or Blob";return result;}capped=true;radius=host.inradius;}
        result=clippedSphere(host,centre,radius,h);
        if(!result.errors.isEmpty()){
            result.errors.prepend(QString("drop volume trial %1, radius %2, requested volume %3 (SI)")
                .arg(step+1).arg(radius,0,'g',12).arg(volume,0,'g',12));
            return result;
        }
        if(std::abs(result.seedVolume-volume)<=0.02*volume)return result;
        if(capped&&radius==host.inradius&&result.seedVolume<volume){result.errors<<"too big for a drop here: use Plug or Blob";return result;}
        if(result.seedVolume<volume)low=std::max(low,radius);else high=std::min(high,radius);
        const double difference=result.seedVolume-previousVolume;
        if(difference==0)break;
        double next=radius+(volume-result.seedVolume)*(radius-previousRadius)/difference;
        if(capped&&!(next>low&&next<high))next=(low+high)/2;
        previousRadius=radius;previousVolume=result.seedVolume;radius=next;
    }
    result.errors<<"drop seed volume did not reach 2% accuracy in twelve steps";return result;
}
ShapeMesh bridgeMesh(const PrismProfile &host,Vec3 p,double volume,double h){
    // A sharp corner has two normals. Aim the bridge through the profile centre.
    const auto radial=p-host.c;
    const auto n=prismCornerAt(host,p,1e-10*host.inradius)>=0 ?
        unit(radial-host.a*dot(radial,host.a)) : prismNormal(host,p);
    ShapeMesh result;double bound=0;
    for(int k=0;k<64;++k)bound=std::max(bound,norm(prismPoint(host,double(k)/64,0)-host.c));
    const double steps=std::ceil((4*bound+4*h)/(h/2));
    if(!std::isfinite(steps)||steps>1000000){result.errors<<"no opposite wall for a bridge here";return result;}
    double lo=0,hi=0;bool entered=false,found=false;
    for(int k=1;k<=int(steps);++k){double t=k*h/2,value=prismValue(host,p-n*t);
        if(!std::isfinite(value))break;
        if(value>0){entered=true;lo=t;}else if(entered){hi=t;found=t>4*h;break;}}
    if(!found){result.errors<<"no opposite wall for a bridge here";return result;}
    for(int k=0;k<60;++k){double mid=(lo+hi)/2,value=prismValue(host,p-n*mid);if(value>0)lo=mid;else hi=mid;}
    const double length=(lo+hi)/2;const auto opposite=p-n*length;
    double radius=std::sqrt(volume/(M_PI*length)),previousRadius=0,previousVolume=0;
    for(int step=0;step<=2;++step){
        if(!(radius>0)||!std::isfinite(radius))break;
        const double extension=0.5*h+2*radius;
        // Keep the primitive finer than the requested maximum so the fixed
        // 0.05h snap window cannot leave a very thin terminal axial strip.
        result=clippedPrimitive(host,openCylinder(p+n*extension,opposite-n*extension,radius,h/2),h);
        if(!result.errors.isEmpty())return result;
        if(result.loops.size()!=2){result.errors<<"the bridge does not touch both walls";return result;}
        if(std::abs(result.seedVolume-volume)<=0.02*volume)return result;
        const double difference=result.seedVolume-previousVolume;if(difference==0)break;
        const double next=radius+(volume-result.seedVolume)*(radius-previousRadius)/difference;previousRadius=radius;previousVolume=result.seedVolume;radius=next;
    }
    result.errors<<"bridge seed volume did not reach 2% accuracy in two secant steps";return result;
}
bool contactLoops(ShapeMesh &shape,int contact){
    QMap<QPair<int,int>,QPair<int,int>> edges;QMap<QPair<int,int>,int> counts;
    for(const auto &t:shape.mesh.triangles)for(int k=0;k<3;++k){int a=t.v[k],b=t.v[(k+1)%3];auto key=qMakePair(std::min(a,b),std::max(a,b));++counts[key];edges[key]={b,a};}
    QMap<int,int> next,incoming;for(auto it=counts.cbegin();it!=counts.cend();++it){if(it.value()==2)continue;if(it.value()!=1)return false;auto e=edges[it.key()];if(next.contains(e.first))return false;next[e.first]=e.second;++incoming[e.second];}
    for(auto it=next.cbegin();it!=next.cend();++it)if(incoming.value(it.key())!=1)return false;
    while(!next.isEmpty()){int first=next.firstKey(),v=first;QVector<int> loop;do{if(!next.contains(v))return false;loop<<v;if(!shape.mesh.vertices[v].faces.contains(contact))shape.mesh.vertices[v].faces<<contact;v=next.take(v);}while(v!=first);if(loop.size()<3)return false;shape.loops<<loop;}return true;
}
std::optional<double> sleeveThickness(const PrismProfile &host,const Feature &f,const Evaluator &e,QString *why){
    if(!f.dims.contains("thickness"))return 0.15*host.inradius;
    return e.length(f.dims.value("thickness"),why);
}
std::optional<Solid> sleeveSolid(const PrismProfile &host,const Feature &f,double volume,double anchor,double thickness,double h,QString *why){
    auto fail=[&](QString text)->std::optional<Solid>{if(why)*why=text;return {};};
    if(!(thickness>0)||!std::isfinite(thickness)||thickness>=host.inradius)return fail("the sleeve is too thick for this profile");
    const double samples=std::max(128.0,std::ceil(2*prismPerimeter(host)/h));if(!std::isfinite(samples)||samples>4096)return fail("mesh facet count exceeds 200000");
    const int count=int(samples);QVector<Vec3> outer,inner;QVector<QPointF> local;double area=0,width=0;
    for(int k=0;k<count;++k){auto p=prismPoint(host,double(k)/count,0),q=p-prismNormal(host,p)*thickness;outer<<p;inner<<q;const auto x=q-host.c;local<<QPointF(dot(x,host.eu),dot(x,host.ev));}
    auto cross2=[](QPointF a,QPointF b){return a.x()*b.y()-a.y()*b.x();};
    for(int k=0;k<count;++k){area+=cross2(local[k],local[(k+1)%count])/2;width=std::max(width,norm(inner[k]-inner[(k+1)%count])*count);}
    if(!(area>0)||!(area<prismArea(host)))return fail("the sleeve is too thick for this profile");
    auto intersects=[&](QPointF a,QPointF b,QPointF c,QPointF d){
        if(std::max(a.x(),b.x())<std::min(c.x(),d.x())||std::max(c.x(),d.x())<std::min(a.x(),b.x())||std::max(a.y(),b.y())<std::min(c.y(),d.y())||std::max(c.y(),d.y())<std::min(a.y(),b.y()))return false;
        return cross2(b-a,c-a)*cross2(b-a,d-a)<=0&&cross2(d-c,a-c)*cross2(d-c,b-c)<=0;};
    for(int i=0;i<count;++i)for(int j=i+2;j<count;++j)if(!(i==0&&j==count-1)&&intersects(local[i],local[(i+1)%count],local[j],local[(j+1)%count]))return fail("the sleeve is too thick for this profile");
    double outerArea=0;for(int k=0;k<count;++k){const auto x=outer[k]-host.c,y=outer[(k+1)%count]-host.c;outerArea+=cross2({dot(x,host.eu),dot(x,host.ev)},{dot(y,host.eu),dot(y,host.ev)})/2;}
    const double length=volume/(outerArea-area),low=anchor-length/2,high=anchor+length/2;
    if(!std::isfinite(length)||!std::isfinite(low)||!std::isfinite(high))return fail("sleeve axial extent must be finite");
    if(!host.infinite&&(low<host.w0||high>host.w1))return fail("sleeve extends beyond the finite host wall");
    Solid solid;solid.feature=f.id;solid.role=f.role;solid.volume=volume;
    auto loop=[&](const QVector<Vec3> &points,double w,bool reverse=false){Loop l;l.sampled=true;for(auto p:points)l.points<<p+host.a*w;if(reverse)std::reverse(l.points.begin(),l.points.end());l.curveKind=QVector<int>(count,0);return l;};
    for(int end=0;end<2;++end){double w=end?high:low;Face face;face.feature=f.id;face.index=end;face.surface.type=SurfaceType::Plane;face.surface.point=host.c+host.a*w;face.surface.axis=face.outward=host.a*(end?1:-1);face.loops={loop(outer,w),loop(inner,w,true)};solid.faces<<face;}
    Face lateral;lateral.feature=f.id;lateral.index=2;lateral.surface.type=SurfaceType::Freeform;lateral.outwardAway=false;lateral.patchCols=count;lateral.patchRows=1;lateral.patchWidth=width;lateral.patchHeight=length;lateral.loops={loop(inner,low),loop(inner,high)};
    lateral.patch=[inner,host,low,length,count](double u,double v){double s=u*count;int k=std::min(count-1,int(s));double t=s-k;return inner[k]*(1-t)+inner[(k+1)%count]*t+host.a*(low+v*length);};solid.faces<<lateral;
    Face wall;wall.feature=f.id;wall.index=3;wall.surface.type=SurfaceType::Prism;wall.surface.prism=std::make_shared<const PrismProfile>(host);wall.surface.point=host.c;wall.surface.axis=host.a;wall.outwardAway=true;wall.loops={loop(outer,low),loop(outer,high,true)};wall.outward=prismNormal(host,outer[0]);solid.faces<<wall;return solid;
}
// The flat end annuli as structured strips between the wall ring and the lateral
// mesh's inner ring. Earcut on a convex outer ring clips ears of three consecutive
// wall vertices; a free triangle lying on the wall keeps full tension inside the
// wetted region and the contact line zigzags around it. Here every triangle has
// at most two wall vertices.
bool sleeveEnds(SurfaceMesh &mesh,const Solid &solid,const PrismProfile &host,double thickness,double h){
    const int count=solid.faces[0].loops[0].points.size(),rows=std::max(1,int(std::ceil(thickness/h)));
    double scale=0;for(const auto &v:mesh.vertices)scale=std::max(scale,norm(v.p-host.c));const double tolerance=1e-9*std::max(1.0,scale);
    for(int end=0;end<2;++end){
        const auto &face=solid.faces[end];const auto &outer=face.loops[0].points;auto inner=face.loops[1].points;std::reverse(inner.begin(),inner.end());
        if(outer.size()!=count||inner.size()!=count)return false;
        QVector<QVector<int>> ring(rows+1);
        for(int k=0;k<count;++k){
            int found=-1;for(int i=0;i<mesh.vertices.size()&&found<0;++i)if(norm(mesh.vertices[i].p-inner[k])<=tolerance)found=i;
            if(found<0)return false;mesh.vertices[found].faces<<end;ring[rows]<<found;
        }
        for(int j=0;j<rows;++j)for(int k=0;k<count;++k){const double t=double(j)/rows;mesh.vertices<<MeshVertex{outer[k]*(1-t)+inner[k]*t,{end}};ring[j]<<int(mesh.vertices.size()-1);}
        auto add=[&](int a,int b,int c){
            const auto n=cross(mesh.vertices[b].p-mesh.vertices[a].p,mesh.vertices[c].p-mesh.vertices[a].p);
            if(dot(n,face.outward)<0)std::swap(b,c);mesh.triangles<<MeshTriangle{{a,b,c},end};};
        for(int j=0;j<rows;++j)for(int k=0;k<count;++k){const int n=(k+1)%count;add(ring[j][k],ring[j][n],ring[j+1][n]);add(ring[j][k],ring[j+1][n],ring[j+1][k]);}
    }
    return true;
}
ShapeMesh plugCaps(const PrismProfile &host,const QVector<double> &fractions,const double *ends,double h){
    ShapeMesh result;auto &mesh=result.mesh;QVector<Vec3> outline;
    const Vec3 centre=host.c+host.eu*host.m.x()+host.ev*host.m.y();double radius=0;
    for(double s:fractions){outline<<prismPoint(host,s,0);radius=std::max(radius,norm(outline.last()-centre));}
    const double rows=std::ceil(std::sqrt(2.0)*radius/h);const int count=int(outline.size());
    if(!std::isfinite(rows)||rows<1||rows>100000){result.errors<<"mesh facet count exceeds 200000";return result;}
    QVector<int> counts;qint64 estimated=0;int previousCount=0;
    for(int row=1;row<=int(rows);++row){
        // Closed forms are convex. Keep every radial line for a general
        // star profile, so a ring never bridges across a concave notch.
        const int n=host.shape==PrismProfile::Shape::Sectors?count:std::max(3,int(std::ceil(double(count)*row/rows)));
        estimated+=previousCount?previousCount+n:n;previousCount=n;counts<<n;
        if(estimated>100000){result.errors<<"mesh facet count exceeds 200000";return result;}
    }
    auto vertex=[&](Vec3 p,bool contact=false){const int id=int(mesh.vertices.size());mesh.vertices.append({p,contact?QVector<int>{0,1}:QVector<int>{0}});return id;};
    for(int end=0;end<2;++end){
        auto triangle=[&](int a,int b,int c){if(!end)std::swap(b,c);mesh.triangles.append({{a,b,c},0});};
        const int pole=vertex(centre+host.a*ends[end]);QVector<int> previous,samples;
        for(int row=1;row<=int(rows);++row){
            const int n=counts[row-1];QVector<int> current,labels;
            for(int k=0;k<n;++k){const int index=int(qint64(k)*count/n);labels<<index;
                const auto p=row==int(rows)?outline[index]:centre+(outline[index]-centre)*(row/rows);
                current<<vertex(p+host.a*ends[end],row==int(rows));
            }
            if(previous.isEmpty())for(int k=0;k<n;++k)triangle(pole,current[k],current[(k+1)%n]);
            else {
                int i=0,j=0;const int before=int(previous.size());
                while(i<before||j<n){
                    const int a=previous[i%before],b=current[j%n];
                    const int nextI=i>=before?2*count:i+1==before?count:samples[i+1];
                    const int nextJ=j>=n?2*count:j+1==n?count:labels[j+1];
                    const int c=current[(j+1)%n],d=previous[(i+1)%before];
                    if(nextI<nextJ){triangle(a,b,d);++i;}
                    else if(nextJ<nextI){triangle(a,b,c);++j;}
                    else {if(norm(mesh.vertices[c].p-mesh.vertices[a].p)<norm(mesh.vertices[d].p-mesh.vertices[b].p)){triangle(a,b,c);triangle(a,c,d);}
                        else {triangle(a,b,d);triangle(d,b,c);}++i;++j;}
                }
            }
            previous=current;samples=labels;
        }
        if(end)std::reverse(previous.begin(),previous.end());result.loops<<previous;
    }
    // Conforming long-edge bisection preserves the exact contact polygon;
    // it splits interior edges only (the sampled perimeter already meets h).
    auto edge=[](int a,int b){return qMakePair(std::min(a,b),std::max(a,b));};
    for(int pass=0;pass<20;++pass){
        QMap<QPair<int,int>,int> splits;
        for(const auto &t:mesh.triangles)for(int j=0;j<3;++j){const auto key=edge(t.v[j],t.v[(j+1)%3]);
            if(splits.contains(key)||norm(mesh.vertices[key.first].p-mesh.vertices[key.second].p)<=h*(1+1e-12))continue;
            if(mesh.vertices[key.first].faces.size()==2&&mesh.vertices[key.second].faces.size()==2){result.errors<<"plug contact sampling exceeds target edge length";return result;}
            splits[key]=vertex((mesh.vertices[key.first].p+mesh.vertices[key.second].p)*0.5);
        }
        if(splits.isEmpty())return result;
        const auto old=mesh.triangles;mesh.triangles.clear();
        for(const auto &t:old){int mid[3],n=0;for(int j=0;j<3;++j){mid[j]=splits.value(edge(t.v[j],t.v[(j+1)%3]),-1);if(mid[j]>=0)++n;}
            auto triangle=[&](int a,int b,int c){mesh.triangles.append({{a,b,c},0});};
            if(!n)mesh.triangles<<t;
            else if(n==3){for(int j=0;j<3;++j)triangle(t.v[j],mid[j],mid[(j+2)%3]);triangle(mid[0],mid[1],mid[2]);}
            else if(n==1){int j=0;while(mid[j]<0)++j;triangle(t.v[j],mid[j],t.v[(j+2)%3]);triangle(mid[j],t.v[(j+1)%3],t.v[(j+2)%3]);}
            else {int j=0;while(mid[j]>=0)++j;const int a=t.v[(j+1)%3],b=t.v[(j+2)%3],c=t.v[j],ab=mid[(j+1)%3],bc=mid[(j+2)%3];triangle(b,bc,ab);triangle(a,ab,c);triangle(ab,bc,c);}
        }
        if(mesh.triangles.size()>200000){result.errors<<"mesh facet count exceeds 200000";return result;}
    }
    result.errors<<"plug cap refinement did not reach target edge length";return result;
}
}
namespace {
struct SeedProbe {
    ShapeMesh shape;PrismProfile host;bool clipped=false;double h=0,tolerance=0,low=INFINITY,high=-INFINITY;
    QMap<QPair<qint64,qint64>,QVector<int>> cells;
    QPointF local(Vec3 p)const{p=p-host.c;return {dot(p,host.eu),dot(p,host.ev)};}
    QPair<qint64,qint64> cell(QPointF p)const{return {qint64(std::floor(p.x()/h)),qint64(std::floor(p.y()/h))};}
    bool inside(Vec3 p)const{
        if(clipped&&prismValue(host,p)<=tolerance)return false;
        const double w=dot(p-host.c,host.a);if(w<=low+tolerance||w>=high-tolerance)return false;
        QVector<QPair<double,int>> hits;
        for(int index:cells.value(cell(local(p)))){const auto &t=shape.mesh.triangles[index];const auto a=shape.mesh.vertices[t.v[0]].p,e=shape.mesh.vertices[t.v[1]].p-a,f=shape.mesh.vertices[t.v[2]].p-a,n=cross(e,f);
            const double ee=dot(e,e),ef=dot(e,f),ff=dot(f,f),denominator=ee*ff-ef*ef;if(!(denominator>0))continue;
            auto on=[&](Vec3 q){q=q-a;const double x=(ff*dot(q,e)-ef*dot(q,f))/denominator,y=(ee*dot(q,f)-ef*dot(q,e))/denominator;return x>=-1e-12&&y>=-1e-12&&x+y<=1+1e-12;};
            const double plane=dot(p-a,n);if(std::abs(plane)<=tolerance*norm(n)&&on(p))return false;
            const double direction=dot(host.a,n);if(std::abs(direction)<=1e-14*norm(n))continue;
            const double distance=-plane/direction;if(distance>tolerance&&on(p+host.a*distance))hits<<qMakePair(distance,direction>0?1:-1);
        }
        std::sort(hits.begin(),hits.end());int winding=0;
        for(int k=0;k<hits.size();){int end=k;bool positive=false,negative=false;while(end<hits.size()&&hits[end].first-hits[k].first<=tolerance){positive|=hits[end].second>0;negative|=hits[end].second<0;++end;}if(positive!=negative)winding+=positive?1:-1;k=end;}
        // The missing prism wall is parallel to this ray. Its intersections
        // are impossible for a query strictly inside the host level set.
        return winding!=0;
    }
};
QMap<Id,SeedProbe> seedProbes(const FluidDesign &d,const Evaluator &e,QStringList &errors){
    QMap<Id,SeedProbe> probes;
    for(const auto &f:d.features)if(!f.suppressed&&f.kind==FeatureKind::FluidShape&&(f.role==Role::Liquid||f.role==Role::Gas)){
        QString why;const auto h=e.length(f.meshLength.isEmpty()?d.mesh.targetLength:f.meshLength,&why);const auto host=fluidShapeHost(d,f,&why);
        if(!h||(!host&&f.dims.value("shape")!="solid")){errors<<why;return {};}
        SeedProbe p;
        p.h=*h;p.shape=fluidShapeMesh(d,f,e,*h);errors+=p.shape.errors;if(!errors.isEmpty())return {};
        p.clipped=f.dims.value("shape")!="solid";
        if(host)p.host=*host;else p.host.c=p.shape.mesh.vertices.first().p;
        p.tolerance=std::max(*h,p.host.inradius)*1e-10;
        for(const auto &v:p.shape.mesh.vertices){const double w=dot(v.p-p.host.c,p.host.a);p.low=std::min(p.low,w);p.high=std::max(p.high,w);}
        for(int k=0;k<p.shape.mesh.triangles.size();++k){const auto &t=p.shape.mesh.triangles[k];QPointF low(INFINITY,INFINITY),high(-INFINITY,-INFINITY);
            for(int v:t.v){const auto q=p.local(p.shape.mesh.vertices[v].p);low.setX(std::min(low.x(),q.x()));low.setY(std::min(low.y(),q.y()));high.setX(std::max(high.x(),q.x()));high.setY(std::max(high.y(),q.y()));}
            const auto a=p.cell(low-QPointF(p.tolerance,p.tolerance)),b=p.cell(high+QPointF(p.tolerance,p.tolerance));
            if(b.first-a.first>8||b.second-a.second>8){errors<<"starting shape exceeds overlap search budget";return {};}
            for(qint64 x=a.first;x<=b.first;++x)for(qint64 y=a.second;y<=b.second;++y)p.cells[{x,y}]<<k;
        }probes.insert(f.id,p);
    }return probes;
}
bool overlappingSeeds(const FluidDesign &d,const QMap<Id,SeedProbe> &probes){
    for(auto a=probes.cbegin();a!=probes.cend();++a)for(auto b=std::next(a);b!=probes.cend();++b){
        const auto x=d.feature(a.key()),y=d.feature(b.key());const auto axial=[](const Feature *f){return QStringList{"plug","sleeve"}.contains(f->dims.value("shape","plug"));};
        if(x->dims.value("host")==y->dims.value("host")&&axial(x)&&axial(y)){
            if(std::min(a->high,b->high)-std::max(a->low,b->low)>std::max(a->tolerance,b->tolerance))return true;
            continue;
        }
        auto inside=[](const SeedProbe &source,const SeedProbe &target){
            for(const auto &v:source.shape.mesh.vertices)if(target.inside(v.p))return true;
            // Identical meshes have no vertex strictly inside each other.
            // Interior points just behind outward faces cover that case.
            for(const auto &t:source.shape.mesh.triangles){const auto a=source.shape.mesh.vertices[t.v[0]].p,b=source.shape.mesh.vertices[t.v[1]].p,c=source.shape.mesh.vertices[t.v[2]].p;const auto q=(a+b+c)*(1.0/3)-unit(cross(b-a,c-a))*(source.h*1e-6);if(source.inside(q)&&target.inside(q))return true;}return false;
        };
        if(inside(*a,*b)||inside(*b,*a))return true;
    }return false;
}
}
QVector<QPair<Id,Id>> fluidShapeOverlaps(const FluidDesign &d,QStringList *errors){
    QStringList problems;Evaluator evaluator(d);const auto probes=seedProbes(d,evaluator,problems);if(errors)*errors+=problems;
    QVector<QPair<Id,Id>> result;if(!problems.isEmpty())return result;QMap<Id,int> age;for(int k=0;k<d.features.size();++k)age[d.features[k].id]=k;
    for(auto a=probes.cbegin();a!=probes.cend();++a)for(auto b=std::next(a);b!=probes.cend();++b){QMap<Id,SeedProbe> pair;pair.insert(a.key(),*a);pair.insert(b.key(),*b);
        if(overlappingSeeds(d,pair))result<< (age[a.key()]<age[b.key()]?qMakePair(a.key(),b.key()):qMakePair(b.key(),a.key()));}return result;
}
bool isTube(const Feature &f){return f.kind==FeatureKind::Extrude&&f.role==Role::Wall&&f.dims.value("tube")=="inside";}
std::optional<PrismProfile> fluidShapeHost(const FluidDesign &d,const Feature &f,QString *why){
    const auto host=d.feature(f.dims.value("host"));
    if(!host||host->suppressed||host->kind!=FeatureKind::Extrude||host->role!=Role::Wall||host->dims.value("tube")!="inside"){
        if(why)*why="Choose the wall this fluid sits in";return {};
    }
    // Evaluate only the host: evaluating every shape here would recurse.
    auto hostDesign=d;hostDesign.features={*host};QStringList errors;const auto solids=evaluate(hostDesign,&errors);
    if(!errors.isEmpty()||solids.size()!=1||solids[0].faces.size()!=1||!solids[0].faces[0].surface.prism){if(why)*why=errors.isEmpty()?"Choose the wall this fluid sits in":errors.join("; ");return {};}
    auto prism = *solids[0].faces[0].surface.prism;
    prism.closeCircularRim = !prism.infinite && prism.shape == PrismProfile::Shape::Circle
        && f.dims.value("shape") == "drop"
        && d.acceleration.model != "gradient" && d.acceleration.model != "both" && !d.acceleration.spin.enabled;
    return prism;
}
double shapeVolume(const ShapeMesh &shape,const PrismProfile &host){
    long double volume=0;
    for(const auto &t:shape.mesh.triangles){const auto a=shape.mesh.vertices[t.v[0]].p,b=shape.mesh.vertices[t.v[1]].p,c=shape.mesh.vertices[t.v[2]].p;volume+=dot((a+b+c)*(1.0/3),cross(b-a,c-a))/6;}
    const auto field=prismField(Density::Content,host,1,{});
    // Loops follow the missing wall boundary, opposite the free triangles.
    for(const auto &loop:shape.loops)for(int i=0;i<loop.size();++i)volume+=lineIntegral(field,shape.mesh.vertices[loop[i]].p,shape.mesh.vertices[loop[(i+1)%loop.size()]].p);
    return double(volume);
}
double shapeMoment(const ShapeMesh &shape,const PrismProfile &host,const Vec3 &d){
    long double moment=0;
    for(const auto &t:shape.mesh.triangles){const auto a=shape.mesh.vertices[t.v[0]].p,b=shape.mesh.vertices[t.v[1]].p,c=shape.mesh.vertices[t.v[2]].p;
        // The edge-midpoint rule is exact for the quadratic integrand.
        const double square=(std::pow(dot(d,a+b)/2,2)+std::pow(dot(d,b+c)/2,2)+std::pow(dot(d,c+a)/2,2))/3;moment+=square/2*dot(d,cross(b-a,c-a))/2;}
    const auto field=prismField(Density::Pin,host,1,d);
    for(const auto &loop:shape.loops)for(int i=0;i<loop.size();++i)moment+=lineIntegral(field,shape.mesh.vertices[loop[i]].p,shape.mesh.vertices[loop[(i+1)%loop.size()]].p);
    return double(moment);
}
ShapeMesh fluidShapeMesh(const FluidDesign &d,const Feature &f,const Evaluator &e,double h){
    ShapeMesh result;auto fail=[&](QString why){result.errors<<why;return result;};QString why;
    if(f.role!=Role::Liquid&&f.role!=Role::Gas)return fail("Fluid starting shapes must be Liquid or Gas");
    const auto kind=f.dims.value("shape","plug");
    if(!(h>0)||!std::isfinite(h))return fail("target edge length must be positive and finite");
    if(kind=="solid"){
        const auto volume=requestedVolume(d,f,e,&why);
        return volume?solidSeedMesh(d,f,*volume,h):fail(why);
    }
    const auto host=fluidShapeHost(d,f,&why);if(!host)return fail(why);
    if(kind!="plug"&&kind!="drop"&&kind!="blob"&&kind!="bridge"&&kind!="sleeve")return fail(kind+" starting shape is not available yet");
    if(kind=="blob"){
        const auto centre=blobCentre(f.dims.value("centre","0,0,0"),e,&why);if(!centre)return fail(why);
        if(prismValue(*host,*centre)<0)return fail("Starting shape is outside the wall");
        const auto radius=e.length(f.dims.value("radius"),&why);if(!radius)return fail(why);
        if(!(*radius>0)||!std::isfinite(*radius))return fail("radius must be positive and finite");
        return clippedSphere(*host,*centre,*radius,h);
    }
    const auto volume=requestedVolume(d,f,e,&why);if(!volume)return fail(why);
    const auto anchor=e.length(f.dims.value("anchor_w","0"),&why);if(!anchor)return fail(why);
    const auto fraction=e.value(f.dims.value("anchor_s","0"),&why);if(!fraction)return fail(why);
    if(!std::isfinite(*fraction)||*fraction<0||*fraction>1)return fail("anchor_s must be between 0 and 1");
    if(kind=="drop")return dropMesh(*host,prismPoint(*host,*fraction,*anchor),*volume,h);
    if(kind=="bridge")return bridgeMesh(*host,prismPoint(*host,*fraction,*anchor),*volume,h);
    if(kind=="sleeve"){
        const auto thickness=sleeveThickness(*host,f,e,&why);if(!thickness)return fail(why);
        const auto solid=sleeveSolid(*host,f,*volume,*anchor,*thickness,h,&why);if(!solid)return fail(why);
        MeshDiagnostics md;result.mesh=meshFaces(*solid,{2},h,&md);result.errors=md.errors;result.warnings=md.warnings;if(!result.errors.isEmpty())return result;
        if(!sleeveEnds(result.mesh,*solid,*host,*thickness,h))return fail("sleeve mesh is not manifold");
        if(!contactLoops(result,3)||result.loops.size()!=2)return fail("sleeve mesh is not manifold");
        result.seedVolume=shapeVolume(result,*host);
        if(!(result.seedVolume>0)||!std::isfinite(result.seedVolume))return fail("starting shape has no positive finite volume");
        return result;
    }
    if(!(h>0)||!std::isfinite(h))return fail("target edge length must be positive and finite");
    const double area=prismArea(*host),perimeter=prismPerimeter(*host),length=*volume/area;
    if(!(area>0)||!(perimeter>0)||!std::isfinite(area)||!std::isfinite(perimeter)||!(length>0)||!std::isfinite(length))return fail("invalid host profile area or perimeter");
    const double ends[]={*anchor-length/2,*anchor+length/2};
    if(!std::isfinite(ends[0])||!std::isfinite(ends[1]))return fail("plug axial extent must be finite");
    if(!host->infinite&&(ends[0]<host->w0||ends[1]>host->w1))return fail("plug extends beyond the finite host wall");
    double intervals=std::max(24.0,std::ceil(perimeter/h));
    for(int attempt=0;attempt<9;++attempt,intervals*=2){
        QVector<double> fractions;double offset=0;
        for(const auto &segment:host->segments){const double span=segmentLength(segment)/perimeter;const double count=std::ceil(intervals*span);
            if(!std::isfinite(count)||count>100000-fractions.size())return fail("mesh facet count exceeds 200000");
            for(int i=0;i<int(count);++i)fractions<<offset+span*i/count;offset+=span;
        }
        auto candidate=plugCaps(*host,fractions,ends,h);
        if(!candidate.errors.isEmpty())return candidate;
        candidate.seedVolume=shapeVolume(candidate,*host);
        if(std::isfinite(candidate.seedVolume)&&std::fabs(candidate.seedVolume-*volume)<=1e-3*(*volume))return candidate;
    }
    return fail("plug seed volume did not reach 1e-3 relative accuracy within the refinement budget");
}
std::optional<Solid> fluidShapeSolid(const FluidDesign &d,const Feature &f,const Evaluator &e,QStringList *errors){
    auto fail=[&](QString why)->std::optional<Solid>{if(errors)*errors<<why;return {};};QString why;
    const auto h=e.length(f.meshLength.isEmpty()?d.mesh.targetLength:f.meshLength,&why);if(!h)return fail(why);
    const auto shape=fluidShapeMesh(d,f,e,*h);if(!shape.errors.isEmpty())return fail(shape.errors.join("; "));
    const auto kind=f.dims.value("shape");
    const auto host=kind=="solid"?std::nullopt:fluidShapeHost(d,f,&why);
    if(kind!="solid"&&!host)return fail(why);
    const auto volume=kind=="blob"?std::optional<double>(shape.seedVolume):requestedVolume(d,f,e,&why);if(!volume)return fail(why);
    if(f.dims.value("shape")=="sleeve"){const auto anchor=e.length(f.dims.value("anchor_w","0"),&why),thickness=sleeveThickness(*host,f,e,&why);if(!anchor||!thickness)return fail(why);return sleeveSolid(*host,f,*volume,*anchor,*thickness,*h,&why);}
    Solid solid;solid.feature=f.id;solid.role=f.role;solid.volume=*volume;Face free;free.feature=f.id;free.surface.type=SurfaceType::Freeform;Face wall;
    if(host){wall.feature=f.id;wall.index=1;wall.surface.type=SurfaceType::Prism;wall.surface.prism=std::make_shared<const PrismProfile>(*host);wall.surface.point=host->c;wall.surface.axis=host->a;wall.outwardAway=true;}
    for(const auto &t:shape.mesh.triangles)free.displayTriangles.append({shape.mesh.vertices[t.v[0]].p,shape.mesh.vertices[t.v[1]].p,shape.mesh.vertices[t.v[2]].p});
    for(const auto &indices:shape.loops){Loop loop;loop.sampled=true;for(int index:indices)loop.points<<shape.mesh.vertices[index].p;loop.curveKind=QVector<int>(loop.points.size(),0);free.loops<<loop;wall.loops<<loop;}
    if(!shape.loops.isEmpty())wall.outward=prismNormal(*host,shape.mesh.vertices[shape.loops[0][0]].p);
    solid.faces<<free;if(!shape.loops.isEmpty())solid.faces<<wall;return solid;
}
}

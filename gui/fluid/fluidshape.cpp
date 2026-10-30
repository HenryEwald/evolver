#include "fluidshape.h"
#include "prismfield.h"
#include "units.h"
#include "vecmath.h"
#include <cmath>
namespace Fluid {
namespace {
std::optional<double> requestedVolume(const FluidDesign &d,const Feature &f,const Evaluator &e,QString *why){
    const auto mode=f.dims.value("volume_mode","physical");
    if(mode!="physical"){if(why)*why=mode=="normalized"?"normalized volumes need report scales":"unknown volume mode";return {};}
    const auto value=e.value(f.dims.value("volume"),why);if(!value)return {};
    const double volume=toSI(Quantity::Volume,effectiveUnits(d.units).length,*value);
    if(!(volume>0)||!std::isfinite(volume)){if(why)*why="volume must be positive and finite";return {};}return volume;
}
QString vertexKey(Vec3 p){return QString::number(p.x,'g',17)+","+QString::number(p.y,'g',17)+","+QString::number(p.z,'g',17);}
}
std::optional<PrismProfile> fluidShapeHost(const FluidDesign &d,const Feature &f,QString *why){
    const auto host=d.feature(f.dims.value("host"));
    if(!host||host->suppressed||host->kind!=FeatureKind::Extrude||host->role!=Role::Wall||host->dims.value("tube")!="inside"){
        if(why)*why="Choose the wall this fluid sits in";return {};
    }
    // Evaluate only the host: evaluating every shape here would recurse.
    auto hostDesign=d;hostDesign.features={*host};QStringList errors;const auto solids=evaluate(hostDesign,&errors);
    if(!errors.isEmpty()||solids.size()!=1||solids[0].faces.size()!=1||!solids[0].faces[0].surface.prism){if(why)*why=errors.isEmpty()?"Choose the wall this fluid sits in":errors.join("; ");return {};}
    return *solids[0].faces[0].surface.prism;
}
double shapeVolume(const ShapeMesh &shape,const PrismProfile &host){
    long double volume=0;
    for(const auto &t:shape.mesh.triangles){const auto a=shape.mesh.vertices[t.v[0]].p,b=shape.mesh.vertices[t.v[1]].p,c=shape.mesh.vertices[t.v[2]].p;volume+=dot((a+b+c)*(1.0/3),cross(b-a,c-a))/6;}
    const auto field=prismField(Density::Content,host,1,{});
    // Loops follow the missing wall boundary, opposite the free triangles.
    for(const auto &loop:shape.loops)for(int i=0;i<loop.size();++i)volume+=lineIntegral(field,shape.mesh.vertices[loop[i]].p,shape.mesh.vertices[loop[(i+1)%loop.size()]].p);
    return double(volume);
}
ShapeMesh fluidShapeMesh(const FluidDesign &d,const Feature &f,const Evaluator &e,double h){
    ShapeMesh result;auto fail=[&](QString why){result.errors<<why;return result;};QString why;
    if(f.role!=Role::Liquid&&f.role!=Role::Gas)return fail("Fluid starting shapes must be Liquid or Gas");
    const auto host=fluidShapeHost(d,f,&why);if(!host)return fail(why);
    const auto kind=f.dims.value("shape","plug");if(kind!="plug")return fail(kind+" starting shape is not available yet");
    const auto volume=requestedVolume(d,f,e,&why);if(!volume)return fail(why);
    const auto anchor=e.length(f.dims.value("anchor_w","0"),&why);if(!anchor)return fail(why);
    const auto fraction=e.value(f.dims.value("anchor_s","0"),&why);if(!fraction)return fail(why);
    if(!std::isfinite(*fraction)||*fraction<0||*fraction>1)return fail("anchor_s must be between 0 and 1");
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
        Solid caps;caps.feature=f.id;caps.role=f.role;
        for(int end=0;end<2;++end){Face cap;cap.feature=f.id;cap.index=end;cap.surface.type=SurfaceType::Plane;cap.surface.axis=cap.outward=host->a*(end?1:-1);cap.surface.point=host->c+host->a*ends[end];Loop loop;loop.sampled=true;
            for(double s:fractions)loop.points<<prismPoint(*host,s,ends[end]);loop.curveKind=QVector<int>(loop.points.size(),0);cap.loops={loop};caps.faces<<cap;
        }
        MeshDiagnostics diagnostics;ShapeMesh candidate;candidate.mesh=meshFaces(caps,{0,1},h,&diagnostics);candidate.errors=diagnostics.errors;candidate.warnings=diagnostics.warnings;
        if(!candidate.errors.isEmpty())return candidate;
        QMap<QString,int> vertices;for(int i=0;i<candidate.mesh.vertices.size();++i)vertices[vertexKey(candidate.mesh.vertices[i].p)]=i;
        for(int end=0;end<2;++end){QVector<int> loop;for(const auto &p:caps.faces[end].loops[0].points){const auto it=vertices.constFind(vertexKey(p));if(it==vertices.cend())return fail("plug contact vertex was lost while meshing");loop<<*it;}
            if(end)std::reverse(loop.begin(),loop.end());for(int index:loop)candidate.mesh.vertices[index].faces={0,1};candidate.loops<<loop;
        }
        for(auto &t:candidate.mesh.triangles)t.face=0;
        for(auto &v:candidate.mesh.vertices)if(v.faces!=QVector<int>{0,1})v.faces={0};
        candidate.seedVolume=shapeVolume(candidate,*host);
        if(std::isfinite(candidate.seedVolume)&&std::fabs(candidate.seedVolume-*volume)<=1e-3*(*volume))return candidate;
    }
    return fail("plug seed volume did not reach 1e-3 relative accuracy within the refinement budget");
}
std::optional<Solid> fluidShapeSolid(const FluidDesign &d,const Feature &f,const Evaluator &e,QStringList *errors){
    auto fail=[&](QString why)->std::optional<Solid>{if(errors)*errors<<why;return {};};QString why;
    const auto h=e.length(f.meshLength.isEmpty()?d.mesh.targetLength:f.meshLength,&why);if(!h)return fail(why);
    const auto shape=fluidShapeMesh(d,f,e,*h);if(!shape.errors.isEmpty())return fail(shape.errors.join("; "));
    const auto host=fluidShapeHost(d,f,&why);if(!host)return fail(why);const auto volume=requestedVolume(d,f,e,&why);if(!volume)return fail(why);
    Solid solid;solid.feature=f.id;solid.role=f.role;solid.volume=*volume;Face free;free.feature=f.id;free.surface.type=SurfaceType::Freeform;Face wall;wall.feature=f.id;wall.index=1;wall.surface.type=SurfaceType::Prism;wall.surface.prism=std::make_shared<const PrismProfile>(*host);wall.surface.point=host->c;wall.surface.axis=host->a;wall.outwardAway=true;
    for(const auto &indices:shape.loops){Loop loop;loop.sampled=true;for(int index:indices)loop.points<<shape.mesh.vertices[index].p;loop.curveKind=QVector<int>(loop.points.size(),0);free.loops<<loop;wall.loops<<loop;}
    if(!shape.loops.isEmpty())wall.outward=prismNormal(*host,shape.mesh.vertices[shape.loops[0][0]].p);
    solid.faces<<free;if(!shape.loops.isEmpty())solid.faces<<wall;return solid;
}
}

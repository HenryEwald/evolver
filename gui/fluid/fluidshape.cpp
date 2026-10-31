#include "fluidshape.h"
#include "prismfield.h"
#include "clipmesh.h"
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
ShapeMesh clippedSphere(const PrismProfile &host,Vec3 centre,double radius,double h){
    ClipInput input;input.primitive=icosphere(centre,radius,h);input.h=h;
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
std::optional<Vec3> blobCentre(const QString &text,const Evaluator &e,QString *why){
    QStringList parts;int begin=0,depth=0;for(int k=0;k<text.size();++k){if(text[k]=='(')++depth;else if(text[k]==')')--depth;else if(text[k]==','&&!depth){parts<<text.mid(begin,k-begin);begin=k+1;}}
    parts<<text.mid(begin);if(depth||parts.size()!=3){if(why)*why="centre must contain three length expressions: x,y,z";return {};}
    const auto x=e.length(parts[0],why),y=e.length(parts[1],why),z=e.length(parts[2],why);if(!x||!y||!z)return {};return Vec3{*x,*y,*z};
}
ShapeMesh dropMesh(const PrismProfile &host,Vec3 centre,double volume,double h){
    ShapeMesh result;double radius=std::cbrt(3*volume/(2*M_PI)),previousRadius=0,previousVolume=0;
    // Two secant corrections after the first sample. The zero-radius sample
    // has zero volume and supplies the initial secant without another mesh.
    for(int step=0;step<=2;++step){
        if(!(radius>0)||!std::isfinite(radius)){result.errors<<"drop radius correction failed";return result;}
        if(radius>host.inradius){result.errors<<"too big for a drop here: use Plug or Blob";return result;}
        result=clippedSphere(host,centre,radius,h);if(!result.errors.isEmpty())return result;
        if(std::abs(result.seedVolume-volume)<=0.02*volume)return result;
        const double difference=result.seedVolume-previousVolume;
        if(difference==0)break;
        const double next=radius+(volume-result.seedVolume)*(radius-previousRadius)/difference;
        previousRadius=radius;previousVolume=result.seedVolume;radius=next;
    }
    result.errors<<"drop seed volume did not reach 2% accuracy in two secant steps";return result;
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
    const auto kind=f.dims.value("shape","plug");if(kind!="plug"&&kind!="drop"&&kind!="blob")return fail(kind+" starting shape is not available yet");
    if(!(h>0)||!std::isfinite(h))return fail("target edge length must be positive and finite");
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
    const auto host=fluidShapeHost(d,f,&why);if(!host)return fail(why);
    const auto volume=f.dims.value("shape")=="blob"?std::optional<double>(shape.seedVolume):requestedVolume(d,f,e,&why);if(!volume)return fail(why);
    Solid solid;solid.feature=f.id;solid.role=f.role;solid.volume=*volume;Face free;free.feature=f.id;free.surface.type=SurfaceType::Freeform;Face wall;wall.feature=f.id;wall.index=1;wall.surface.type=SurfaceType::Prism;wall.surface.prism=std::make_shared<const PrismProfile>(*host);wall.surface.point=host->c;wall.surface.axis=host->a;wall.outwardAway=true;
    for(const auto &indices:shape.loops){Loop loop;loop.sampled=true;for(int index:indices)loop.points<<shape.mesh.vertices[index].p;loop.curveKind=QVector<int>(loop.points.size(),0);free.loops<<loop;wall.loops<<loop;}
    if(!shape.loops.isEmpty())wall.outward=prismNormal(*host,shape.mesh.vertices[shape.loops[0][0]].p);
    solid.faces<<free;if(!shape.loops.isEmpty())solid.faces<<wall;return solid;
}
}

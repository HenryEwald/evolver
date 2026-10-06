#include "geometry.h"
#include "evaluator.h"
#include "vecmath.h"
#include "units.h"
#include <QJsonArray>
namespace Fluid {
std::optional<Feature> tankFill(const FluidDesign &d,const Id &id,const Id &fluid,const QString &height,bool fraction,QString *error) {
    const auto tank=d.feature(id);const auto material=d.fluid(fluid);
    auto refuse=[&](QString why)->std::optional<Feature>{if(error)*error=why;return {};};
    if(!tank||tank->suppressed||tank->role!=Role::Wall||(tank->kind!=FeatureKind::CylinderTank&&tank->kind!=FeatureKind::BoxTank))return refuse("Choose an unsuppressed tank wall");
    if(!material||material->ambient)return refuse("Choose a liquid fluid");
    Evaluator evaluator(d);QString why;const auto maximum=evaluator.length(tank->dims.value("height"),&why);
    const auto input=fraction?evaluator.value(height,&why):evaluator.length(height,&why);
    if(!maximum||!input)return refuse(why);
    const double h=*input*(fraction?*maximum:1);
    if(!(h>0&&h<*maximum))return refuse("Fill must be strictly between the floor and tank rim");
    Feature fill=*tank;fill.id=Authoring::newAuthorId();fill.name=tank->name+" fill";fill.role=Role::Liquid;fill.fluid=fluid;
    fill.kind=tank->kind==FeatureKind::CylinderTank?FeatureKind::Cylinder:FeatureKind::Box;fill.dims.remove("wall");
    fill.dims["height"]=fraction?"("+height+")*("+tank->dims.value("height")+")":height;fill.convex=false;fill.variableOffset.clear();return fill;
}
static Loop circle(double r,double z,bool reverse=false) {
    Loop l;for(int i=0;i<64;++i){const double t=(reverse?-1:1)*2*M_PI*i/64;l.points.append({r*std::cos(t),r*std::sin(t),z});l.curveKind.append(1);}return l;
}
static Face plane(Id id,int index,Vec3 n,const QVector<Vec3> &points) {
    Face f;f.feature=id;f.index=index;f.outward=n;f.surface.type=SurfaceType::Plane;f.surface.axis=n;f.surface.point=points[0];f.loops={{points,QVector<int>(points.size(),0)}};return f;
}
static Face disk(Id id,int index,double r,double z,Vec3 n) {
    auto f=plane(id,index,n,{{0,0,z}});f.loops={circle(r,z,n.z<0)};return f;
}
static QVector<Face> boxFaces(Id id,double w,double d,double bottom,double top) {
    const double x=w/2,y=d/2;
    return {plane(id,0,{0,0,-1},{{-x,-y,bottom},{-x,y,bottom},{x,y,bottom},{x,-y,bottom}}),
      plane(id,1,{0,0,1},{{-x,-y,top},{x,-y,top},{x,y,top},{-x,y,top}}),
      plane(id,2,{0,-1,0},{{-x,-y,bottom},{x,-y,bottom},{x,-y,top},{-x,-y,top}}),
      plane(id,3,{1,0,0},{{x,-y,bottom},{x,y,bottom},{x,y,top},{x,-y,top}}),
      plane(id,4,{0,1,0},{{x,y,bottom},{-x,y,bottom},{-x,y,top},{x,y,top}}),
      plane(id,5,{-1,0,0},{{-x,y,bottom},{-x,-y,bottom},{-x,-y,top},{-x,y,top}})};
}
static Face side(Id id,int index,double radius,double bottom,double top,bool away=true) {
    Face f;f.feature=id;f.index=index;f.surface={SurfaceType::Cylinder,{0,0,0},{0,0,1},radius,0,0,0};f.loops={circle(radius,bottom),circle(radius,top)};f.outward={away?1.0:-1.0,0,0};f.outwardAway=away;return f;
}
QVector<Solid> evaluate(const FluidDesign &d,QStringList *diagnostics) {
    QStringList errors;Evaluator e(d);errors=e.diagnostics();QVector<Solid> result;
    for(const auto &f:d.features) {
        if(f.suppressed)continue;
        const int before=int(errors.size());
        auto val=[&](const QString &s,bool length=false){QString why;const auto v=length?e.length(s,&why):e.value(s,&why);if(!v)errors.append(f.name+": "+why);return v.value_or(0);};
        auto dim=[&](const QString &key){const double v=val(f.dims.value(key),true);if(!(v>0))errors.append(f.name+": dimension "+key+" must be positive");return v;};
        const Vec3 o{val(f.origin.x,true),val(f.origin.y,true),val(f.origin.z,true)};
        Vec3 axis{val(f.rotationAxis.x),val(f.rotationAxis.y),val(f.rotationAxis.z)};
        const double angle=val(f.rotationDegrees)*M_PI/180;
        if(norm(axis)==0)errors.append(f.name+": rotation axis must be nonzero");else axis=unit(axis);
        auto rotate=[&](Vec3 p){return p*std::cos(angle)+cross(axis,p)*std::sin(angle)+axis*(dot(axis,p)*(1-std::cos(angle)));};
        Solid s;s.feature=f.id;s.role=f.role;
        if(f.role==Role::PinnedEdge&&!f.sketch.isEmpty()) {
            // FM3 accepts a declared polygon of fixed line coordinates. FM5
            // supplies the constrained sketch solver and interactive editor.
            const Sketch *sketch=nullptr;for(const auto &candidate:d.sketches)if(candidate.id==f.sketch)sketch=&candidate;
            if(!sketch)errors.append(f.name+": pinned sketch is missing");
            else if(!sketch->toJson().value("constraints").toArray().isEmpty())errors.append(f.name+": constrained sketches require the FM5 solver");
            else {
                QMap<int,Vec3> points;const auto raw=sketch->toJson();const QString planeName=raw.value("plane").toString("xy").toLower();
                const double offset=val(raw.value("offset").toVariant().toString().isEmpty()?"0":raw.value("offset").toVariant().toString(),true);
                auto coordinate=[&](const QJsonValue &v){return val(v.toVariant().toString(),true);};
                for(auto entry:raw.value("points").toArray()){auto p=entry.toObject();const double x=coordinate(p["x"]),y=coordinate(p["y"]);points[p["id"].toInt()]=planeName=="xz"?Vec3{x,offset,y}:planeName=="yz"?Vec3{offset,x,y}:Vec3{x,y,offset};}
                QVector<Vec3> polygon;int first=-1,last=-1;
                for(auto entry:raw.value("entities").toArray()){auto line=entry.toObject();if(line.value("construction").toBool())continue;const int a=line["a"].toInt(-1),b=line["b"].toInt(-1);
                    if(line["kind"].toString().toLower()!="line"||!points.contains(a)||!points.contains(b)||a==b||(last!=-1&&last!=a)){errors.append(f.name+": pinned sketch must be an ordered closed line loop");break;}
                    if(first==-1)first=a;
                    polygon.append(points[a]);last=b;
                }
                if(polygon.size()<3||last!=first)errors.append(f.name+": pinned sketch must be a closed line loop");
                else {const auto n=unit(cross(polygon[1]-polygon[0],polygon[2]-polygon[0]));bool convex=norm(n)>0;
                    for(int j=0;j<polygon.size();++j){const auto a=polygon[j],b=polygon[(j+1)%polygon.size()],c=polygon[(j+2)%polygon.size()];convex&=norm(b-a)>0&&dot(cross(b-a,c-b),n)>0;for(int k=0;k<polygon.size();++k)convex&=dot(cross(b-a,polygon[k]-a),n)>=-1e-20;for(int k=j+1;k<polygon.size();++k)convex&=norm(a-polygon[k])>0;}
                    if(!convex)errors.append(f.name+": pinned line loop must be a nondegenerate convex polygon");else s.faces={plane(f.id,0,n,polygon)};}
                if(planeName!="xy"&&planeName!="xz"&&planeName!="yz")errors.append(f.name+": pinned sketch plane must be XY, XZ or YZ");
            }
        } else switch(f.kind) {
        case FeatureKind::Box:case FeatureKind::Plate:case FeatureKind::BoxTank: {
            const double w=dim("width"),depth=dim("depth");
            const double h=dim(f.kind==FeatureKind::Plate?"thickness":"height");
            s.faces=boxFaces(f.id,w,depth,f.kind==FeatureKind::Plate?-h:0,f.kind==FeatureKind::Plate?0:h);s.volume=w*depth*h;
            if(f.kind==FeatureKind::BoxTank) {
                const double t=dim("wall");auto inner=s.faces;inner.removeAt(1);
                for(auto &a:inner){a.outward=a.outward*(-1);a.surface.axis=a.outward;for(auto &l:a.loops)std::reverse(l.points.begin(),l.points.end());}
                auto outer=boxFaces(f.id,w+2*t,depth+2*t,-t,h);outer.removeAt(1);s.faces=inner+outer;
                for(int i=0;i<4;++i) {const auto &in=inner[i+1].loops[0].points;const auto &out=outer[i+1].loops[0].points;
                    s.faces.append(plane(f.id,0,{0,0,1},{in[2],in[3],out[3],out[2]}));}
                s.volume=(w+2*t)*(depth+2*t)*(h+t)-w*depth*h;
            }
            break;
        }
        case FeatureKind::Cylinder:case FeatureKind::Rod: {
            const double r=dim("radius"),h=dim("height");s.faces={disk(f.id,0,r,0,{0,0,-1}),disk(f.id,1,r,h,{0,0,1}),side(f.id,2,r,0,h)};s.volume=M_PI*r*r*h;
            if(f.dims.contains("inner_radius")) {const double inner=dim("inner_radius");if(inner>=r)errors.append(f.name+": inner radius must be less than radius");
                for(int i=0;i<2;++i)s.faces[i].loops.append(circle(inner,i?h:0,i==1));
                s.faces.append(side(f.id,3,inner,0,h,false));s.volume-=M_PI*inner*inner*h;}
            if(f.dims.contains("top_shift_x")||f.dims.contains("top_shift_y")) {
                Vec3 shift{val(f.dims.value("top_shift_x","0"),true),val(f.dims.value("top_shift_y","0"),true),0};
                s.faces[1].surface.point=s.faces[1].surface.point+shift;
                for(auto &loop:s.faces[1].loops)for(auto &p:loop.points)p=p+shift;
                for(int i=2;i<s.faces.size();++i)for(auto &p:s.faces[i].loops[1].points)p=p+shift;
            }
            break;
        }
        case FeatureKind::CylinderTank: {
            const double r=dim("radius"),h=dim("height"),t=dim("wall");
            s.faces={disk(f.id,0,r,0,{0,0,1}),side(f.id,1,r,0,h,false),disk(f.id,2,r+t,-t,{0,0,-1}),side(f.id,3,r+t,-t,h)};
            auto top=disk(f.id,4,r+t,h,{0,0,1});top.loops.append(circle(r,h,true));s.faces.append(top);
            s.volume=M_PI*((r+t)*(r+t)*(h+t)-r*r*h);break;
        }
        case FeatureKind::Sphere: {
            const double r=dim("radius");Face a;a.feature=f.id;a.surface={SurfaceType::Sphere,{0,0,0},{0,0,1},r,0,0,0};a.outward={0,0,1};s.faces={a};s.volume=4*M_PI*r*r*r/3;break;
        }
        case FeatureKind::SphericalCap: {
            double r,h,a;
            if(f.dims.contains("radius")) {r=dim("radius");const double theta=val(f.dims.value("contact_angle"));if(!(theta>0&&theta<180))errors.append(f.name+": contact angle must be strictly between 0 and 180 degrees");h=r*(1-std::cos(theta*M_PI/180));a=r*std::sin(theta*M_PI/180);}
            else {a=dim("base_radius");h=dim("height");r=(a*a+h*h)/(2*h);}
            Face cap;cap.feature=f.id;cap.index=1;cap.surface={SurfaceType::Sphere,{0,0,h-r},{0,0,1},r,0,0,0};cap.outward={0,0,1};cap.loops={circle(a,0)};
            s.faces={disk(f.id,0,a,0,{0,0,-1}),cap};s.volume=M_PI*h*(3*a*a+h*h)/6;
            // An explicit spherical support forms an exact primitive cavity;
            // this does not infer an intersection or perform a boolean.
            if(f.dims.contains("support_radius")) {
                const double R=dim("support_radius");
                if(R<=a)errors.append(f.name+": wetted cap on sphere is wider than a hemisphere");
                else {const double z=-std::sqrt(R*R-a*a),sag=R+z;
                    if(sag>=h)errors.append(f.name+": spherical support exceeds drop height");
                    auto base=cap;base.index=0;base.surface={SurfaceType::Sphere,{0,0,z},{0,0,1},R,0,0,0};base.outward={0,0,-1};base.outwardAway=false;base.loops={circle(a,0)};s.faces[0]=base;s.volume-=M_PI*sag*sag*(R-sag/3);
                }
            }
            break;
        }
        case FeatureKind::Ring: {const double r=dim("radius");auto a=disk(f.id,0,r,0,{0,0,1});s.faces={a};break;}
        case FeatureKind::Extrude:case FeatureKind::Revolve:errors.append(f.name+": sketches arrive in FM5");break;
        }
        if(f.dims.contains("target_volume")) {const double volume=val(f.dims["target_volume"])*toSI(Quantity::Volume,d.units.length,1);if(!(volume>0))errors.append(f.name+": target volume must be positive");else s.volume=volume;}
        if(errors.size()!=before)continue;
        for(int i=0;i<s.faces.size();++i){auto &a=s.faces[i];a.index=i;a.outward=rotate(a.outward);a.surface.point=rotate(a.surface.point)+o;a.surface.axis=rotate(a.surface.axis);for(auto &l:a.loops)for(auto &p:l.points)p=rotate(p)+o;}
        result.append(s);
    }
    if(diagnostics)*diagnostics=errors;
    return result;
}
}

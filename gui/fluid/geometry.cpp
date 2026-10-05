#include "geometry.h"
#include "evaluator.h"
#include "vecmath.h"
namespace Fluid {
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
        switch(f.kind) {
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
            const double r=dim("radius"),h=dim("height");s.faces={disk(f.id,0,r,0,{0,0,-1}),disk(f.id,1,r,h,{0,0,1}),side(f.id,2,r,0,h)};s.volume=M_PI*r*r*h;break;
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
            s.faces={disk(f.id,0,a,0,{0,0,-1}),cap};s.volume=M_PI*h*(3*a*a+h*h)/6;break;
        }
        case FeatureKind::Ring: {const double r=dim("radius");auto a=disk(f.id,0,r,0,{0,0,1});s.faces={a};break;}
        case FeatureKind::Extrude:case FeatureKind::Revolve:errors.append(f.name+": sketches arrive in FM5");break;
        }
        if(errors.size()!=before)continue;
        for(int i=0;i<s.faces.size();++i){auto &a=s.faces[i];a.index=i;a.outward=rotate(a.outward);a.surface.point=rotate(a.surface.point)+o;a.surface.axis=rotate(a.surface.axis);for(auto &l:a.loops)for(auto &p:l.points)p=rotate(p)+o;}
        result.append(s);
    }
    if(diagnostics)*diagnostics=errors;
    return result;
}
}

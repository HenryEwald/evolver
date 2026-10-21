#include "unit.h"
#include "fluid/wallfields.h"
#include "fluid/vecmath.h"
#include "fluid/generator.h"
#include "fluidfixture.h"
#include <random>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
using namespace Fluid;
static Vec3 add(Vec3 a, Vec3 b, double t = 1) { return {a.x + t * b.x, a.y + t * b.y, a.z + t * b.z}; }
UNIT_SUITE(wallFieldGradient)
{
    std::mt19937 rng(27);std::uniform_real_distribution<double> random(-1,1);
    auto vector=[&](){return Vec3{random(rng),random(rng),random(rng)};};
    for(int i=0;i<64;++i) {
        const auto f=frame(vector(),vector());
        const GradientField gg{unit(vector()),unit(vector()),vector(),i%2?1.0:0.5,i%3?1.0:0.0};
        const auto w=planeField(Density::GravityGradient,f,{},gg);
        const auto a=f.origin+f.eu*0.1+f.ev*0.2,b=a+f.eu*0.3,c=b+f.ev*0.3,d=a+f.ev*0.3;
        const double line=lineIntegral(w,a,b)+lineIntegral(w,b,c)+lineIntegral(w,c,d)+lineIntegral(w,d,a);
        // Tensor two-point Gauss rule integrates the cubic flux exactly.
        double area=0;for(int x:{-1,1})for(int y:{-1,1}) {
            const auto at=a+f.eu*(0.15+x*0.15/std::sqrt(3.0))+f.ev*(0.15+y*0.15/std::sqrt(3.0));
            area+=densityAt(Density::GravityGradient,at,f.n,{},gg)*0.09/4;
        }
        u.near(line,area,std::abs(area)*1e-9,"random plane Stokes identity");
    }
    auto d=sessileDesign(90,false);d.acceleration.model="gradient";d.acceleration.omega="0.01";
    d.acceleration.axis={"1","2","3"};d.acceleration.cm={"0.1","0.2","0.3"};
    const auto g=generate(d);const auto bytes=emitDatafile(g);
    u.check(g.errors.isEmpty()&&bytes.contains("ggrad_wall_"),"plane wall emits gradient edge energy: "+g.errors.join("; "));
    u.check(bytes.contains("gg_k")&&bytes.contains("gg_cx"),"wall parameters remain runtime expressions");
    const auto closed=generate(d,{true});u.check(closed.errors.isEmpty()&&!emitDatafile(closed).contains("ggrad_wall_"),"closed parity model retains facet field only");
    auto pinned=bridgeDesign(true);pinned.acceleration=d.acceleration;
    u.check(generate(pinned).errors.isEmpty()&&!generate(pinned).gradientConstants.isEmpty(),"circular pinned plane constants supported");
    auto polygon=polygonPinDesign();polygon.acceleration=d.acceleration;
    u.check(generate(polygon).errors.isEmpty()&&!generate(polygon).gradientConstants.isEmpty(),"polygon pinned plane constants supported");
    auto tank=sessileDesign(90,false);tank.units.length="m";tank.features[0].kind=FeatureKind::BoxTank;
    tank.features[0].dims={{"width","1"},{"depth","1"},{"height","2"},{"wall","0.1"}};
    tank.acceleration=d.acceleration;tank.acceleration.tidal="full";
    const auto box=generate(tank),closedBox=generate(tank,{true});
    u.check(box.errors.isEmpty()&&emitDatafile(box).contains("ggrad_wall_"),"half-full box tank has wall terms: "+box.errors.join("; "));
    u.check(closedBox.errors.isEmpty()&&!box.gradientConstants.isEmpty(),"box corners retain fixed-plane corrections");
    auto rim=tank;rim.features[1].dims["height"]="2";
    const auto rimResult=generate(rim);
    u.check(!rimResult.errors.isEmpty(),"box tank rim still refused: "+rimResult.errors.join(";"));
    auto curved=sphereDropDesign();curved.acceleration=d.acceleration;
    u.check(generate(curved).errors.contains("gravity gradient on wetted walls needs Task 27/28"),"curved wall gradient remains refused");
    // Optional validation artifacts; tests remain independent of a real engine.
    const auto output=qEnvironmentVariable("EVOLVER_WALL_GRADIENT_FIXTURE");
    if(!output.isEmpty()) {
        QDir().mkpath(output);
        for(const auto &entry:QVector<QPair<QString,QByteArray>>{{"box.evfd",tank.serialize()},{"open.fe",emitDatafile(box)},{"closed.fe",emitDatafile(closedBox)}}) {
            QFile file(QDir(output).filePath(entry.first));u.check(file.open(QIODevice::WriteOnly)&&file.write(entry.second)==entry.second.size(),"write physics fixture "+entry.first);
        }
        QFile meta(QDir(output).filePath("constants.json"));
        QJsonObject constants;for(auto i=box.gradientConstants.cbegin();i!=box.gradientConstants.cend();++i)constants[i.key()]=i.value();
        u.check(meta.open(QIODevice::WriteOnly)&&meta.write(QJsonDocument(constants).toJson())>0,"write fixed constants");
        for(auto &feature:tank.features){feature.rotationAxis={"1","2","3"};feature.rotationDegrees="27";}
        const auto tilted=generate(tank),tiltedClosed=generate(tank,{true});
        u.check(tilted.errors.isEmpty()&&tiltedClosed.errors.isEmpty(),"tilted box generates");
        for(const auto &entry:QVector<QPair<QString,QByteArray>>{{"tilted-open.fe",emitDatafile(tilted)},{"tilted-closed.fe",emitDatafile(tiltedClosed)}}) {
            QFile file(QDir(output).filePath(entry.first));u.check(file.open(QIODevice::WriteOnly)&&file.write(entry.second)==entry.second.size(),"write physics fixture "+entry.first);
        }
        QJsonObject tiltedConstants;for(auto i=tilted.gradientConstants.cbegin();i!=tilted.gradientConstants.cend();++i)tiltedConstants[i.key()]=i.value();
        QFile tiltedMeta(QDir(output).filePath("tilted-constants.json"));
        u.check(tiltedMeta.open(QIODevice::WriteOnly)&&tiltedMeta.write(QJsonDocument(tiltedConstants).toJson())>0,"write tilted constants");
    }
}
UNIT_SUITE(planeFields)
{
    // Tilted plane through (0.3,-0.2,0.5): orthonormal eu, ev, n = eu x ev.
    const double s = 1 / std::sqrt(2.0);
    const PlaneFrame f{{0.3, -0.2, 0.5}, {s, 0, s}, {0, 1, 0}, {-s, 0, s}};
    const Vec3 g{0.2, -0.3, -std::sqrt(1 - 0.13)};
    for (Density d : {Density::Wetting, Density::Content, Density::Gravity}) {
        const FieldText w = planeField(d, f, g);
        // Triangle counter-clockwise about n.
        const Vec3 a = add(f.origin, f.eu, 0.1), b = add(add(f.origin, f.eu, 1.2), f.ev, 0.3), c = add(add(f.origin, f.eu, 0.4), f.ev, 1.1);
        const double circulation = lineIntegral(w, a, b) + lineIntegral(w, b, c) + lineIntegral(w, c, a);
        // Area integral: 4^5 subtriangles, 3-point midpoint rule (exact for degree 2 per subtriangle).
        double area = 0;
        std::function<void(Vec3, Vec3, Vec3, int)> split = [&](Vec3 p, Vec3 q, Vec3 r, int depth) {
            if (depth == 0) {
                const Vec3 pq = add(p, add(q, p, -1), 0.5), qr = add(q, add(r, q, -1), 0.5), rp = add(r, add(p, r, -1), 0.5);
                const Vec3 e1 = add(q, p, -1), e2 = add(r, p, -1);
                const double cx = e1.y * e2.z - e1.z * e2.y, cy = e1.z * e2.x - e1.x * e2.z, cz = e1.x * e2.y - e1.y * e2.x;
                const double A = 0.5 * std::sqrt(cx * cx + cy * cy + cz * cz);
                area += A / 3 * (densityAt(d, pq, f.n, g) + densityAt(d, qr, f.n, g) + densityAt(d, rp, f.n, g));
                return;
            }
            const Vec3 pq = add(p, add(q, p, -1), 0.5), qr = add(q, add(r, q, -1), 0.5), rp = add(r, add(p, r, -1), 0.5);
            split(p, pq, rp, depth - 1); split(pq, q, qr, depth - 1); split(rp, qr, r, depth - 1); split(pq, qr, rp, depth - 1);
        };
        split(a, b, c, 5);
        u.near(circulation, area, 1e-12 * qMax(1.0, std::fabs(area)),
               QString("Stokes exact on a tilted plane, density %1").arg(int(d)));
    }
}

#include "fluid/vecmath.h"
UNIT_SUITE(revolutionFields) {
    const Vec3 g=unit({0.2,-0.3,-0.9});
    for(auto type:{SurfaceType::Cylinder,SurfaceType::Sphere,SurfaceType::Cone})for(bool outside:{false,true}) {
        if(type!=SurfaceType::Cylinder&&!outside)continue;
        RevolutionFrame f{{0.3,-0.2,0.4},{0,0,1},{1,0,0},{0,1,0},type,1.3,0.7,-1,outside};
        auto point=[&](double s,double phi){double r=type==SurfaceType::Sphere?std::sqrt(f.R*f.R-s*s):type==SurfaceType::Cylinder?f.R:f.k*(s-f.s0);return f.c0+f.a*s+(f.e1*std::cos(phi)+f.e2*std::sin(phi))*r;};
        for(auto d:{Density::Wetting,Density::Content,Density::Gravity}) {
            auto w=revolutionField(d,f,g);double errors[2]={},sums[2]={};
            for(int level=0;level<2;++level) {
                const int N=80*(1<<level);double sum=0,line=0;
                auto triangle=[&](Vec3 a,Vec3 b,Vec3 c){auto n=cross(b-a,c-a);if(!outside)n=n*(-1);sum+=norm(n)/2*densityAt(d,(a+b+c)*(1.0/3),unit(n),g);};
                for(int i=0;i<N;++i)for(int j=0;j<N;++j){double s=0.1+0.4*i/N,t=0.2+0.6*j/N,ds=0.4/N,dt=0.6/N;auto a=point(s,t),b=point(s+ds,t),c=point(s+ds,t+dt),e=point(s,t+dt);triangle(a,b,c);triangle(a,c,e);}
                for(int i=0;i<N;++i){double s=0.1+0.4*i/N,t=0.2+0.6*i/N;line+=lineIntegral(w,point(s,0.2),point(s+0.4/N,0.2))+lineIntegral(w,point(0.5,t),point(0.5,t+0.6/N))+lineIntegral(w,point(s+0.4/N,0.8),point(s,0.8))+lineIntegral(w,point(0.1,t+0.6/N),point(0.1,t));}
                if(!outside)line=-line;
                sums[level]=sum;errors[level]=std::fabs(line-sum);
            }
            QString label=QString("surface %1 outside %2 density %3").arg(int(type)).arg(outside).arg(int(d));
            u.check(errors[0]>=3.5*errors[1],label+" second order");u.check(errors[1]/std::fabs(sums[1])<1e-4,label+" relative below 1e-4");
        }
    }
    RevolutionFrame f{{},{0,0,1},{1,0,0},{0,1,0},SurfaceType::Sphere,1,0,0,true};
    auto chosen=chooseSphereAxis(f,{0,0,1});u.near(dot(chosen.a,{0,0,1}),0,1e-15,"sphere poles avoid wetted mean normal");
}

UNIT_SUITE(wallExampleEquivalence) {
    RevolutionFrame f{{},{0,1,0},{1,0,0},{0,0,-1},SurfaceType::Cylinder,1.3,0,0,false};
    const auto wet=revolutionField(Density::Wetting,f,{0,0,-1});
    FieldText tank;tank.evaluate=[&](const Vec3 &x){return Vec3{-x.z,0,x.x}*(f.R*x.y/(x.x*x.x+x.z*x.z));};
    for(int loop=0;loop<3;++loop){const int N=50;double difference=0;
        auto point=[&](double s,double t){return Vec3{f.R*std::cos(t),s,-f.R*std::sin(t)};};
        auto segment=[&](Vec3 a,Vec3 b){difference+=lineIntegral(wet,a,b)-lineIntegral(tank,a,b);};
        for(int i=0;i<N;++i){const double t=0.2+loop*0.3+double(i)/N,s=0.1+0.7*i/N;segment(point(s,0.2+loop*0.3),point(s+0.7/N,0.2+loop*0.3));segment(point(0.8,t),point(0.8,t+1.0/N));segment(point(s+0.7/N,1.2+loop*0.3),point(s,1.2+loop*0.3));segment(point(0.1,t+1.0/N),point(0.1,t));}
        u.near(difference,0,1e-12,"tankex cylinder wetting equivalence");
    }
    auto plane=planeField(Density::Wetting,frame({},{0,0,1}),{});FieldText mound;mound.evaluate=[](const Vec3 &x){return Vec3{-x.y,0,0};};
    double difference=0;const Vec3 vertices[]={{0,0,0},{1,0,0},{1,1,0},{0,1,0}};
    for(int i=0;i<4;++i)difference+=lineIntegral(plane,vertices[i],vertices[(i+1)%4])-lineIntegral(mound,vertices[i],vertices[(i+1)%4]);
    u.near(difference,0,1e-12,"mound plane field equivalence in the example orientation");
}

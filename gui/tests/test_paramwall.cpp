// gui/tests/test_paramwall.cpp
#include "unit.h"
#include "fluid/chebfit.h"
#include "fluid/paramwall.h"
#include "fluid/vecmath.h"
#include "textreader.h"
#include <cmath>
#include "fluid/generator.h"
#include "fluid/geometry.h"
#include "fluidfixture.h"
#include <QRegularExpression>
#include <QDir>
#include <QFile>
using namespace Fluid;
using TestText::Node;
using TestText::TextReader;

namespace {
ProfileSegment lineSegment(QPointF a, QPointF b)
{
    ProfileSegment s;
    s.kind = EntityKind::Line;
    s.a = a;
    s.b = b;
    return s;
}
ProfileSegment splineSegment(const QVector<QPointF> &ctrl)
{
    ProfileSegment s;
    s.kind = EntityKind::Spline;
    s.a = ctrl.first();
    s.b = ctrl.last();
    s.ctrl = ctrl;
    return s;
}

const int kOrder = 64;

// The closed/open self-check (design section 8) on a revolved profile: the
// circulation of `field` around the (s, phi) rectangle [sLo, sHi] x
// [phi0, phi1], oriented as the boundary with the liquid's outward normal,
// against the surface integral of the density. s is split at `cuts` so each
// Gauss-Legendre panel is smooth.
struct RevolvedLoop {
    const RevolvedProfile *profile;
    RevolutionFrame frame;
    QVector<double> cuts;
    double phi0;
    double phi1;
    Vec3 point(double s, double phi) const
    {
        const Vec3 radial = frame.e1 * std::cos(phi) + frame.e2 * std::sin(phi);
        return frame.c0 + frame.a * s + radial * *profile->rhoAtS(s);
    }
    Vec3 alongS(double s, double phi) const
    {
        const Vec3 radial = frame.e1 * std::cos(phi) + frame.e2 * std::sin(phi);
        return frame.a + radial * *profile->slopeAtS(s);
    }
    Vec3 alongPhi(double s, double phi) const
    {
        const Vec3 tangent = frame.e2 * std::cos(phi) - frame.e1 * std::sin(phi);
        return tangent * *profile->rhoAtS(s);
    }
    double circulation(const std::function<Vec3(const Vec3 &)> &w) const
    {
        double nodes[kOrder];
        double weights[kOrder];
        gaussLegendre64(nodes, weights);
        double total = 0;
        for (int k = 0; k + 1 < cuts.size(); ++k) {
            const double a = cuts[k];
            const double b = cuts[k + 1];
            for (int i = 0; i < kOrder; ++i) {
                const double s = 0.5 * (a + b) + 0.5 * (b - a) * nodes[i];
                const double weight = 0.5 * (b - a) * weights[i];
                total += weight * dot(w(point(s, phi0)), alongS(s, phi0));
                total -= weight * dot(w(point(s, phi1)), alongS(s, phi1));
            }
        }
        for (int i = 0; i < kOrder; ++i) {
            const double phi = 0.5 * (phi0 + phi1) + 0.5 * (phi1 - phi0) * nodes[i];
            const double weight = 0.5 * (phi1 - phi0) * weights[i];
            total += weight * dot(w(point(cuts.last(), phi)), alongPhi(cuts.last(), phi));
            total -= weight * dot(w(point(cuts.first(), phi)), alongPhi(cuts.first(), phi));
        }
        return frame.liquidOutside ? total : -total;
    }
    double surface(Density d, const Vec3 &g, const GradientField &gg = {}) const
    {
        double nodes[kOrder];
        double weights[kOrder];
        gaussLegendre64(nodes, weights);
        double total = 0;
        for (int k = 0; k + 1 < cuts.size(); ++k) {
            const double a = cuts[k];
            const double b = cuts[k + 1];
            for (int i = 0; i < kOrder; ++i) {
                const double s = 0.5 * (a + b) + 0.5 * (b - a) * nodes[i];
                for (int j = 0; j < kOrder; ++j) {
                    const double phi = 0.5 * (phi0 + phi1) + 0.5 * (phi1 - phi0) * nodes[j];
                    const double weight = 0.25 * (b - a) * (phi1 - phi0) * weights[i] * weights[j];
                    Vec3 normal = cross(alongS(s, phi), alongPhi(s, phi));
                    if (!frame.liquidOutside)
                        normal = normal * (-1);
                    total += weight * norm(normal) * densityAt(d, point(s, phi), unit(normal), g, gg);
                }
            }
        }
        return total;
    }
};

// A two-piece cubic spline (C1 at its knot, s = 0.6) followed by a line.
QVector<ProfileSegment> splineWallChain()
{
    const QVector<QPointF> ctrl = {{0, 1.0}, {0.2, 1.15}, {0.4, 1.35}, {0.6, 1.3},
                                   {0.6, 1.3}, {0.8, 1.25}, {1.0, 1.1}, {1.2, 1.2}};
    return {splineSegment(ctrl), lineSegment({1.2, 1.2}, {1.8, 1.0})};
}

RevolutionFrame tiltedFrame(bool outside)
{
    const PlaneFrame basis = frame({}, {0.2, 0.1, 1});
    RevolutionFrame f;
    f.c0 = {0.3, -0.2, 0.4};
    f.a = basis.n;
    f.e1 = basis.eu;
    f.e2 = basis.ev;
    f.type = SurfaceType::Freeform;
    f.liquidOutside = outside;
    return f;
}
}

UNIT_SUITE(splineWallSelfCheck)
{
    QStringList errors;
    const auto profile = RevolvedProfile::make(splineWallChain(), &errors);
    u.check(profile.has_value() && profile->pieceCount() == 2, "spline wall profile has two pieces");
    if (!profile)
        return;
    const Vec3 g = unit({0.2, -0.3, -0.9});
    const double gravity[3] = {g.x, g.y, g.z};
    for (bool outside : {true, false}) {
        RevolvedLoop loop{&*profile, tiltedFrame(outside), {0.15, 0.6, 1.2, 1.6}, 0.3, 1.9};
        for (Density d : {Density::Wetting, Density::Content, Density::Gravity}) {
            const QString label = QString("outside %1 density %2").arg(outside).arg(int(d));
            QStringList why;
            const auto field = splineRevolutionField(d, *profile, loop.frame, g, true, &why);
            u.check(field.has_value() && why.isEmpty(), label + " field is built " + why.join(" "));
            if (!field)
                continue;
            const double area = loop.surface(d, g);
            const double exact = loop.circulation(field->evaluate);
            u.near(exact, area, 1e-8 * std::fabs(area), label + " exact-profile circulation equals the surface integral");
            Node component[3];
            bool readable = true;
            for (int j = 0; j < 3; ++j) {
                TextReader reader(field->c[j]);
                component[j] = reader.parse();
                readable = readable && !reader.failed();
            }
            u.check(readable, label + " field text reads back");
            if (!readable)
                continue;
            const auto fromText = [&](const Vec3 &x) {
                const double v[6] = {x.x, x.y, x.z, gravity[0], gravity[1], gravity[2]};
                return Vec3{component[0](v), component[1](v), component[2](v)};
            };
            const double fitted = loop.circulation(fromText);
            u.near(fitted, area, 1e-8 * std::fabs(area), label + " fitted text circulation equals the surface integral");
            u.check(field->c[0].contains("?"), label + " text selects the piece with ?:");
            const auto range = profile->wettedRange();
            for (double s : {range.first - 0.2, range.second + 0.2}) {
                const Vec3 point = loop.frame.c0 + loop.frame.a * s + loop.frame.e1 * 1.4;
                const double error = norm(fromText(point) - field->evaluate(point));
                u.check(error <= 1e-9 * std::max(1.0, norm(field->evaluate(point))),
                    label + " emitted coefficients clamp outside the profile range");
            }
            if (d == Density::Gravity)
                u.check(field->c[0].contains("gx") && field->c[2].contains("gz"), label + " runtime gravity stays symbolic");
        }
    }
    QStringList why;
    const auto fixed = splineRevolutionField(Density::Gravity, *profile, tiltedFrame(true), g, false, &why);
    u.check(fixed.has_value() && !fixed->c[0].contains("gx"), "numeric gravity writes no gx");
}

UNIT_SUITE(splineWallRefusals)
{
    const Vec3 g = {0, 0, -1};
    QStringList errors;
    const auto turning = RevolvedProfile::make({splineSegment({{0, 1}, {1, 1.2}, {1, 1.4}, {0, 1.6}})}, &errors);
    QStringList why;
    u.check(turning && !splineRevolutionField(Density::Wetting, *turning, tiltedFrame(true), g, false, &why), "a profile that turns back in s is refused");
    u.check(why.join(" ").contains("turns back"), "the refusal says the profile turns back: " + why.join(" "));

    const auto step = RevolvedProfile::make({lineSegment({0, 1}, {0.5, 1}), lineSegment({0.5, 1}, {0.5, 1.4}), lineSegment({0.5, 1.4}, {1, 1.4})}, &errors);
    why.clear();
    u.check(step && !splineRevolutionField(Density::Content, *step, tiltedFrame(true), g, false, &why), "a piece perpendicular to the axis is refused");
    u.check(why.join(" ").contains("perpendicular to the axis"), "the refusal names the perpendicular piece: " + why.join(" "));

    // ds/dt = 0 at s = 0: the slope is unbounded there and no fit meets 1e-10.
    const auto vertical = RevolvedProfile::make({splineSegment({{0, 1}, {0, 1.3}, {0.5, 1.5}, {1, 1.5}})}, &errors);
    why.clear();
    u.check(vertical && !splineRevolutionField(Density::Wetting, *vertical, tiltedFrame(true), g, false, &why), "an unfittable coefficient is refused, never degraded");
    u.check(why.join(" ").contains("does not fit"), "the refusal says which coefficient does not fit: " + why.join(" "));
}

UNIT_SUITE(wallFieldGradientCurved)
{
    // Fixed tolerances before the first run: 1e-8 Stokes for smooth patches,
    // 1e-7 for finite-difference curl. Test both oriented sides and both terms.
    const GradientField gg{unit({1,2,3}),unit({2,-1,0.5}),{0.2,-0.1,0.3},1,1};
    auto read = [&](const FieldText &field, const GradientField &values) {
        const QMap<QString,double> parameters{{"gg_ax",values.axis.x},{"gg_ay",values.axis.y},{"gg_az",values.axis.z},
            {"gg_nx",values.normal.x},{"gg_ny",values.normal.y},{"gg_nz",values.normal.z},
            {"gg_cx",values.centre.x},{"gg_cy",values.centre.y},{"gg_cz",values.centre.z},
            {"gg_k",values.coefficient},{"gg_t",values.tidal}};
        QVector<Node> nodes;
        for(const auto &c:field.c){QString text=c;for(auto i=parameters.cbegin();i!=parameters.cend();++i)
            text.replace(QRegularExpression("\\b"+i.key()+"\\b"),"("+QString::number(i.value(),'g',17)+")");
            TextReader reader(text);nodes.append(reader.parse());u.check(!reader.failed(),"gradient component parses");}
        return [nodes](const Vec3 &x){const double at[]{x.x,x.y,x.z};return Vec3{nodes[0](at),nodes[1](at),nodes[2](at)};};
    };
    for(auto type:{SurfaceType::Cylinder,SurfaceType::Sphere,SurfaceType::Cone})for(bool outside:{false,true}) {
        auto f=tiltedFrame(outside);f.type=type;f.R=1.3;f.k=0.7;f.s0=-1;
        const auto field=revolutionField(Density::GravityGradient,f,{},true,{}, {},gg);
        const auto text=read(field,gg);
        // Curl on the surface, differentiating an extension into ambient space.
        const double sv=0.3,phi=0.7;
        const double rho=type==SurfaceType::Cylinder?f.R:type==SurfaceType::Sphere?std::sqrt(f.R*f.R-sv*sv):f.k*(sv-f.s0);
        const double slope=type==SurfaceType::Cylinder?0:type==SurfaceType::Sphere?-sv/rho:f.k;
        const auto radial=f.e1*std::cos(phi)+f.e2*std::sin(phi);
        const auto x=f.c0+f.a*sv+radial*rho;
        const auto normal=unit(radial-f.a*slope)*(outside?-1:1);
        auto checkCurl=[&](const std::function<Vec3(const Vec3 &)> &w,const GradientField &v) {
            const double h=1e-5;Vec3 dx=(w(x+Vec3{h,0,0})-w(x-Vec3{h,0,0}))*(0.5/h);
            Vec3 dy=(w(x+Vec3{0,h,0})-w(x-Vec3{0,h,0}))*(0.5/h),dz=(w(x+Vec3{0,0,h})-w(x-Vec3{0,0,h}))*(0.5/h);
            const double actual=dot({dy.z-dz.y,dz.x-dx.z,dx.y-dy.x},normal);
            const double expected=densityAt(Density::GravityGradient,x,normal,{},v);
            u.near(actual,expected,1e-7*std::max(1.0,std::abs(expected)),"curved curl matches cubic flux");
        };
        checkCurl(field.evaluate,gg);checkCurl(text,gg);
        // Integrate a true curved rectangle, not straight chords, in the chart.
        double nodes[64],weights[64];gaussLegendre64(nodes,weights);
        auto point=[&](double s,double p){const double r=type==SurfaceType::Cylinder?f.R:type==SurfaceType::Sphere?std::sqrt(f.R*f.R-s*s):f.k*(s-f.s0);return f.c0+f.a*s+(f.e1*std::cos(p)+f.e2*std::sin(p))*r;};
        auto tangentS=[&](double s,double p){const double r=type==SurfaceType::Cylinder?f.R:type==SurfaceType::Sphere?std::sqrt(f.R*f.R-s*s):f.k*(s-f.s0);const double slope=type==SurfaceType::Cylinder?0:type==SurfaceType::Sphere?-s/r:f.k;return f.a+(f.e1*std::cos(p)+f.e2*std::sin(p))*slope;};
        auto tangentPhi=[&](double s,double p){return cross(f.a,point(s,p)-f.c0);};
        double line=0,area=0;
        for(int i=0;i<64;++i){const double s=0.3+0.2*nodes[i],p=0.5+0.3*nodes[i];
            line+=weights[i]*(0.2*(dot(text(point(s,0.2)),tangentS(s,0.2))-dot(text(point(s,0.8)),tangentS(s,0.8)))
                +0.3*(dot(text(point(0.5,p)),tangentPhi(0.5,p))-dot(text(point(0.1,p)),tangentPhi(0.1,p))));
            for(int j=0;j<64;++j){const double q=0.5+0.3*nodes[j];const auto normal=cross(tangentS(s,q),tangentPhi(s,q));
                area+=weights[i]*weights[j]*0.06*norm(normal)*densityAt(Density::GravityGradient,point(s,q),unit(normal),{},gg);}}
        u.near(line,area,1e-8*std::max(1.0,std::abs(area)),"analytic curved patch emitted Stokes");
        auto shiftedFrame=f;shiftedFrame.c0=shiftedFrame.c0+f.a*0.12;
        auto shifted=revolutionField(Density::GravityGradient,f,{},true,"0.12",f.a,gg);
        const auto shiftedText=read(shifted,gg);
        const auto shiftedNumeric=revolutionField(Density::GravityGradient,shiftedFrame,{},false,{}, {},gg);
        u.near(norm(shiftedText(x+f.a*0.12)-shiftedNumeric.evaluate(x+f.a*0.12)),0,1e-9,"translated runtime curved wall");

        auto changed=gg;changed.coefficient=0.5;changed.tidal=0;changed.centre={-0.3,0.4,0.1};changed.axis=unit({-2,1,3});
        checkCurl(read(field,changed),changed);
        const auto numeric=read(revolutionField(Density::GravityGradient,f,{},false,{}, {},gg),gg);
        u.near(norm(numeric(x)-field.evaluate(x)),0,1e-10,"numeric text matches exact evaluation");
    }
    // Independent full cap flux, including the chart pole. The circulation
    // must include the pole gauge constant, not merely a local curl match.
    for(bool outside:{false,true}) {
        auto f=tiltedFrame(outside);f.type=SurfaceType::Sphere;f.R=1.3;f.capPoleGauge=true;
        for(auto density:{Density::Wetting,Density::Content,Density::Gravity,Density::GravityGradient}) {
            const Vec3 gravity=unit({1,-2,3});
            const auto field=revolutionField(density,f,gravity,false,{}, {},gg);
            const auto text=read(field,gg);
            double nodes[64],weights[64];gaussLegendre64(nodes,weights);double line=0,flux=0;
            for(int i=0;i<64;++i) {
                const double phi=M_PI*(1+nodes[i]);const auto radial=f.e1*std::cos(phi)+f.e2*std::sin(phi);
                const auto x=f.c0+radial*f.R;
                line+=M_PI*weights[i]*dot(text(x),cross(f.a,x-f.c0));
                for(int j=0;j<64;++j) {
                    const double s=f.R*(1+nodes[j])/2;const auto normal=radial*std::sqrt(1-s*s/(f.R*f.R))+f.a*(s/f.R);
                    const auto at=f.c0+normal*f.R;
                    flux+=M_PI*f.R*f.R/2*weights[i]*weights[j]*densityAt(density,at,normal,gravity,gg);
                }
            }
            // Flux fields carry the geometric orientation in the edge;
            // unsigned wetting additionally carries the wall-side sign.
            u.near(line,(density==Density::Wetting&&outside?-1:1)*flux,1e-10*std::max(1.0,std::abs(flux)),"regular hemisphere full flux");
            double chords=0;
            for(int i=0;i<64;++i) {
                auto at=[&](int j){const double phi=2*M_PI*j/64;return f.c0+(f.e1*std::cos(phi)+f.e2*std::sin(phi))*f.R;};
                chords+=lineIntegral(field,at(i),at(i+1));
            }
            u.near(chords,line,1e-10*std::max(1.0,std::abs(line)),"linear chords pull back spherical arcs");
            const auto pole=f.c0+f.a*f.R;
            u.check(std::isfinite(norm(text(pole)))&&std::isfinite(norm(field.evaluate(pole))),"pole evaluates without removable singularity");
            u.near(norm(text(pole)-field.evaluate(pole)),0,1e-10,"pole emitted and numeric values agree");
        }
    }
    QStringList errors;
    const auto profile=RevolvedProfile::make(splineWallChain(),&errors);
    u.check(profile.has_value(),"profile fixture exists");
    if(profile)for(bool outside:{false,true}) {
        RevolvedLoop loop{&*profile,tiltedFrame(outside),{0.15,0.6,1.2,1.6},0.3,1.9};
        const auto field=splineRevolutionField(Density::GravityGradient,*profile,loop.frame,{},true,&errors,gg);
        u.check(field.has_value()&&errors.isEmpty(),"gradient profile fits: "+errors.join(";"));
        if(!field)continue;
        const double area=loop.surface(Density::GravityGradient,{},gg);
        u.near(loop.circulation(field->evaluate),area,1e-8*std::max(1.0,std::abs(area)),"profile exact Stokes");
        u.near(loop.circulation(read(*field,gg)),area,1e-8*std::max(1.0,std::abs(area)),"profile emitted fit Stokes");
    }
    auto drop=sphereDropDesign();drop.acceleration.model="gradient";drop.acceleration.omega="0.01";drop.acceleration.tidal="full";
    drop.acceleration.axis={"1","2","3"};drop.acceleration.cm={"0.1","0.2","0.3"};
    const auto open=generate(drop),closed=generate(drop,{true});
    u.check(open.errors.isEmpty()&&closed.errors.isEmpty(),"sphere contact generates: "+open.errors.join(";"));
    u.check(emitDatafile(open).contains("ggrad_wall_"),"sphere contact has gradient wall quantity");
    for(const QString length:{QString("0"),QString("1.2")}) {
        auto d=FluidDesign::empty();d.gravity.enabled=false;d.acceleration=drop.acceleration;d.mesh.targetLength="0.2";
        Feature tank;tank.id=Authoring::newAuthorId();tank.name="Tank";tank.kind=FeatureKind::DomedTank;tank.role=Role::Wall;
        tank.dims={{"radius","1"},{"length",length},{"low_aspect","1"},{"high_aspect","1"},{"wall","0.05"}};
        d.features={tank};QString why;auto fill=tankFill(d,tank.id,d.fluids[1].id,"0.1",true,&why);
        u.check(fill.has_value(),"DomedTank fill exists: "+why);if(fill)d.features.append(*fill);
        const auto model=generate(d);u.check(model.errors.isEmpty(),"DomedTank sphere/capsule generates: "+model.errors.join(";"));
    }
    const auto output=qEnvironmentVariable("EVOLVER_CURVED_GRADIENT_FIXTURE");
    if(!output.isEmpty()) {
        // Fine initial hemisphere; refinement alone preserves its faceting.
        drop.mesh.targetLength="0.05";const auto fine=generate(drop),fineClosed=generate(drop,{true});
        u.check(fine.errors.isEmpty()&&fineClosed.errors.isEmpty(),"fine physics fixtures generate");
        QDir().mkpath(output);for(const auto &entry:QVector<QPair<QString,QByteArray>>{{"sphere-open.fe",emitDatafile(fine)},{"sphere-closed.fe",emitDatafile(fineClosed)}}) {
        QFile file(QDir(output).filePath(entry.first));u.check(file.open(QIODevice::WriteOnly)&&file.write(entry.second)==entry.second.size(),"write curved fixture");}}
}

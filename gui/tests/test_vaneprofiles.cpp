#include "unit.h"
#include "fluid/vaneprofiles.h"
#include "fluid/convexpieces.h"
#include "authoring/modeldocument.h"
#include "authoring/expression.h"
#include "vaneprofilefixture.h"
#include "fluid/generator.h"
#include <QRegularExpression>
#include <cmath>
using namespace Fluid;
namespace {
Containment tank()
{
    Containment c;c.R=1;c.pieces={{-2,-1,{0,2,-1},-2},{-1,1,{1},-1},{1,2,{1,0,-1},1}};
    return c;
}
UNIT_SUITE(fluidVaneProfileGeneration)
{
    for(int family=0;family<3;++family) {
        QString why;const auto d=VaneProfileFixture::design(family,&why);
        u.check(why.isEmpty(),"production authoring operations accept family "+QString::number(family)+": "+why);
        const auto generated=generate(d);
        u.check(generated.errors.isEmpty(),"closed outward seam model generates: "+generated.errors.join("; "));
        u.check(generated.seam.enabled && !generated.seam.set.profiles.isEmpty(),"general profile route selected");
        for(const auto &coefficient:{QString("hydrostatic"),QString("published")}) {
            auto gradient=d;gradient.acceleration.model="gradient";gradient.acceleration.coefficient=coefficient;gradient.acceleration.omega="1";
            const auto field=generate(gradient);
            u.check(field.errors.isEmpty()&&field.omega==1&&field.coefficient==coefficient,"closed seam gradient generates: "+field.errors.join("; "));
            u.check(field.model.settings.integralOrder2D=="3"&&field.model.settings.integralOrder1D=="4","gradient quadrature orders retained");
        }
    }
    QString why;auto thin=VaneProfileFixture::design(0,&why);
    for(auto &p:thin.parameters)if(p.name=="SH")p.expression="1e-7";
    const auto result=generate(thin);
    u.check(result.errors.isEmpty(),"thin polygonal annulus containment needs no advisory remeshing: "+result.errors.join("; "));
}
VaneSet group(int count=4)
{
    VaneSet g;g.count=count;
    g.pieces={{{0.7,-1.4},{1.2,-1.4},{1.2,1.4}},{{0.7,-1.4},{1.2,1.4},{0.7,1.4}}};
    return g;
}
}
UNIT_SUITE(fluidVaneProfiles)
{
    QString why;
    const auto set=vaneProfiles({group()},{"simple"},tank(),&why);
    u.check(bool(set),"bounded axial blades accepted: "+why);
    if(!set)return;
    u.check(bool(Authoring::Expressions::parse(vaneOpeningText(*set,0)).expr),"emitted piecewise field parses");
    u.near(vaneOpeningValue(*set,0,{0.8,0,0}),-0.1,1e-12,"negative inside vane material");
    u.check(vaneOpeningValue(*set,0,{0.95,0,0})<0,"partition diagonal is not a false opening");
    u.near(vaneOpeningValue(*set,0,{0.4,0,0}),0.3,1e-12,"positive in central gap");
    u.near(vaneOpeningValue(*set,0,{0.9,0,1.6}),0.2,1e-12,"passage beyond finite axial blade");
    u.near(vaneOpeningValue(*set,0,{0.7,0,0}),0,1e-12,"boundary contact");
    u.check(vaneOpeningValue(*set,0,{-0.2,0,0})<0,"a seam cannot cross to the opposite radial half-plane");
    u.check(vaneSeedClear(*set,0,0.1,0.5,-0.4,0.4),"clear seam rectangle accepted");
    u.check(!vaneSeedClear(*set,0,0.6,1,-1.8,1.8),"interior intersection rejected even if all corners clear");
    auto second=group(2);second.e1={0,1,0};second.e2={-1,0,0};
    for(auto &piece:second.pieces)for(auto &p:piece)p.rx()*=0.5;
    const auto asymmetric=vaneProfiles({group(2),second},{"xz","yz"},tank(),&why);
    u.check(asymmetric && asymmetric->count==4,"two unequal perpendicular profiles combine");
    if(asymmetric) {
        u.check(vaneOpeningValue(*asymmetric,0,{0.5,0,0})>0,"wide x opening");
        u.check(vaneOpeningValue(*asymmetric,1,{0,0.5,0})<0,"narrow y opening");
        u.check(asymmetric->profileFeatures==QStringList{"xz","yz","xz","yz"},"ray identity preserved");
    }
    u.check(!vaneProfiles({group(2),group(2)},{"a","b"},tank(),&why),"duplicate rays refused");
    auto wrong=second;wrong.point={0.1,0,0};
    u.check(!vaneProfiles({group(2),wrong},{"a","b"},tank(),&why),"offset axes refused");
    VaneSet curved=group();QVector<QPointF> hole;
    for(int i=0;i<12;++i) {const double a=2*std::acos(-1.0)*i/12;hole.append({0.5+0.4*std::cos(a),0.4*std::sin(a)});}
    curved.pieces=convexPieces({{0,-2},{1.5,-2},{1.5,2},{0,2}},{hole},&why);
    const auto rounded=vaneProfiles({curved},{"curved"},tank(),&why);
    u.check(bool(rounded),"curved opening represented by explicit chords: "+why);
    if(rounded) {
        u.check(bool(Authoring::Expressions::parse(vaneOpeningText(*rounded,0)).expr),"rounded field parses");
        u.check(vaneOpeningValue(*rounded,0,{0.5,0,0})>0,"rounded opening centre is free");
        u.check(vaneOpeningValue(*rounded,0,{0.95,0,0})<0,"outside rounded opening is vane");
        u.near(vaneOpeningValue(*rounded,0,{0.9,0,0}),0,1e-12,"rounded tip contact");
    }
}

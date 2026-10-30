#include "unit.h"
#include "fluid/units.h"
#include "fluid/fluiddesign.h"
#include "fluid/oracles.h"
using namespace Fluid;
UNIT_SUITE(fluidUnits)
{
    Units saved;
    saved.system="dimensionless";
    saved.length="cm";
    const auto identity=effectiveUnits(saved);
    u.check(identity.length=="1"&&identity.tension=="1"&&identity.density=="1"
        &&identity.pressure=="1"&&identity.force=="1", "dimensionless display units are all identity");
    saved.system="si";
    const auto restored=effectiveUnits(saved);
    u.check(restored.length=="cm"&&restored.tension=="mN/m"&&restored.density=="kg/m^3"
        &&restored.pressure=="Pa"&&restored.force=="uN", "saved SI choices survive dimensionless display");
    for (const auto quantity : {Quantity::Length, Quantity::Tension, Quantity::Density, Quantity::Pressure,
             Quantity::Force, Quantity::Acceleration, Quantity::Energy, Quantity::Area, Quantity::Volume}) {
        u.near(toSI(quantity, "1", 2.5), 2.5, 0, "dimensionless toSI identity");
        u.near(fromSI(quantity, "1", 2.5), 2.5, 0, "dimensionless fromSI identity");
        u.check(unitsFor(quantity).last() == "1", "dimensionless unit listed last");
    }
    u.near(toSI(Quantity::Length, "mm", 2.5), 0.0025, 1e-18, "mm to m");
    u.near(fromSI(Quantity::Pressure, "kPa", 1500), 1.5, 1e-15, "Pa to kPa");
    u.near(toSI(Quantity::Tension, "dyn/cm", 72.8), 0.0728, 1e-15, "dyn/cm to N/m");
    u.near(toSI(Quantity::Volume, "mm", 1), 1e-9, 1e-24, "mm^3 to m^3");
    u.check(std::isnan(toSI(Quantity::Length, "furlong", 1)), "unknown unit is NaN");
    const auto water = library().value(0);
    u.check(water.name == "Water" && !water.source.isEmpty(), "library has cited water");
    const Scales s = scales(0.0728, 998.2, 1.204, 9.80665, true, 1e-9);
    u.near(s.L0, std::sqrt(0.0728 / ((998.2 - 1.204) * 9.80665)), 1e-15, "capillary length");
    u.near(bond(998.2 - 1.204, 9.80665, s.L0, 0.0728), 1.0, 1e-12, "Bond number is 1 at the capillary length");
    const Scales z = scales(0.0728, 998.2, 1.204, 9.80665, false, 8e-9);
    u.near(z.L0, 2e-3, 1e-15, "no gravity: cube root of volume");
    u.check(!bondWarnings(1e3).isEmpty() && !bondWarnings(1e-9).isEmpty() && bondWarnings(0.5).isEmpty(), "bond warnings");
}
UNIT_SUITE(fluidOracles)
{
    u.near(slotMeniscusRise(0), 0, 0, "zero slot field");
    u.near(slotMeniscusRise(1e-6), 1e-6 / 8, 1e-19, "weak slot field has analytic linear limit");
    const double B = 0.9 * std::sqrt(3.0);
    // Independent composite Simpson integration of the stated pressure law.
    double sum = 0;
    for (int i = 0; i <= 10000; ++i) {
        const double x = i / 10000.0, s = B * x * (1 - x * x) / 2;
        sum += (i == 0 || i == 10000 ? 1 : i % 2 ? 4 : 2) * std::tan(std::asin(s));
    }
    u.near(slotMeniscusRise(B), sum / 30000, 1e-13, "slot quadrature against independent Simpson rule");
    u.near(slotMeniscusRise(-B), -slotMeniscusRise(B), 1e-15, "slot field reverses rise");
    u.near(slotMeniscusRise(B / 8, 2), 2 * slotMeniscusRise(B), 1e-14, "slot length scaling");
    u.check(std::isnan(slotMeniscusRise(3 * std::sqrt(3.0)))
        && std::isnan(slotMeniscusRise(6)) && std::isnan(slotMeniscusRise(-6))
        && std::isnan(slotMeniscusRise(NAN)) && std::isnan(slotMeniscusRise(1, -1)), "singular or invalid slot inputs refused");
    const CapSolution h = sphericalCap(1.0, 90);
    u.near(h.R, std::cbrt(3 / (2 * M_PI)), 1e-15, "hemisphere radius");
    u.near(h.height, h.R, 1e-15, "hemisphere height");
    u.near(h.footprint, h.R, 1e-15, "hemisphere footprint");
    u.near(h.energy, 2 * M_PI * h.R * h.R, 1e-13, "hemisphere energy");
    u.near(h.pressure, 2 / h.R, 1e-15, "hemisphere pressure");
    const CapSolution s = sphericalCap(1.0, 60);
    const double c = 0.5;
    u.near(M_PI * std::pow(s.R, 3) * (2 - 3 * c + c * c * c) / 3, 1.0, 1e-13, "60 degree cap volume");
    const MeniscusSolution m = tubeMeniscus(1.0, 2.0, 60);
    u.near(m.capRadius, 2.0, 1e-15, "meniscus radius a/cos(theta)");
    u.near(m.pressure, -2 * 0.5 / 1.0, 1e-15, "meniscus pressure");
}
UNIT_SUITE(plugoracle)
{
    const auto sphere=plugMinimum(180,1),flat=plugMinimum(90,1),wet=plugMinimum(60,1);
    u.near(sphere.volume,4*M_PI/3,1e-12,"180deg minimum is a sphere volume");
    u.near(sphere.freeArea,4*M_PI,1e-12,"180deg spherical free area");
    u.near(sphere.wettedArea,0,0,"nonwet minimum has no wall band");
    u.near(flat.volume,0,0,"90deg minimum volume exactly zero");
    u.near(flat.energy,2*M_PI,1e-12,"90deg two flat disks");
    const double s=std::sin(M_PI/3),c=std::cos(M_PI/3),h=(1-s)/c,Rc=1/c;
    const double capVolume=M_PI*h*h*(3*Rc-h)/3,capArea=2*M_PI*Rc*h;
    u.near(wet.volume,2*M_PI*h-2*capVolume,1e-12,"60deg volume from independent spherical caps");
    u.near(wet.freeArea,2*capArea,1e-12,"60deg free area from cap height");
    u.near(wet.wettedArea,4*M_PI*h,1e-12,"60deg wall band area");
    u.near(wet.energy,2*capArea-c*4*M_PI*h,1e-12,"60deg energy from caps and wall band");
    const auto dry=plugMinimum(120,1);
    u.near(dry.volume,2*capVolume,1e-12,"120deg nonwet volume is two caps");
    u.near(dry.energy,2*capArea,1e-12,"120deg nonwet minimum energy has no wall band");
    u.near(plugEnergy(wet.volume,60,1),wet.energy,1e-12,"minimum energy joins plug branch");
    u.near(plugEnergy(wet.volume+2,60,1)-plugEnergy(wet.volume+1,60,1),-2*c,1e-12,"circular plug energy slope");
    u.check(std::isnan(plugEnergy(wet.volume-0.1,60,1)),"no circular plug below minimum");
    u.near(plugMinimum(89.999,1).volume,plugMinimum(90.001,1).volume,1e-6,"minimum volume continuous across90deg");
    for(double angle:{0.,20.,60.,89.999999999,90.,90.000000001,120.,180.}) {
        const auto p=plugMinimum(angle,1),scaled=plugMinimum(angle,2);
        u.check(std::isfinite(p.volume)&&p.volume>=0&&std::isfinite(p.energy),"finite valid minimum at "+QString::number(angle,'g',15));
        u.near(scaled.volume,8*p.volume,1e-12,"radius-cubed volume scaling");
        u.near(scaled.energy,4*p.energy,1e-12,"radius-squared energy scaling");
    }
    for(double angle:{30.,80.})for(double radius:{1.,2.}) {
        const auto p=plugMinimum(angle,radius);const double v=p.volume+3;
        u.near(plugEnergyPrism(v,angle,2*M_PI*radius,M_PI*radius*radius,p.volume,p.energy),plugEnergy(v,angle,radius),1e-12,"circular specialization of prism law");
    }
    const double r=M_PI/(1+M_PI),half=r/2,area=4*half*r+M_PI*r*r;
    u.near(plugEnergyPrism(1+2*area,60,2*M_PI,area,1,2),2-c*2*M_PI*2,1e-12,"slot wetted band grows with added axial length");
    u.near(plugEnergyPrism(100,90,2*M_PI,area,1,2),2,0,"prism energy exactly flat at90deg");
    const auto example=plugMinimum(20,1);
    u.near(example.volume,1.840259,1e-6,"2006 worked minimum volume (D-12)");
    u.near(example.energy,1.095353,1e-6,"2006 worked minimum energy");
    u.near(plugEnergy(5,20,1),-4.843018,1e-6,"2006 volume5 plug energy");
    u.near(plugEnergy(2.5,20,1),-0.144555,1e-6,"2006 volume2.5 plug energy");
    for(double invalid:{-1.,181.,double(NAN)})u.check(std::isnan(plugMinimum(invalid,1).energy),"invalid contact angle refused");
    for(double invalid:{0.,-1.,double(NAN)})u.check(std::isnan(plugMinimum(60,invalid).volume),"invalid radius refused");
    u.check(std::isnan(plugEnergyPrism(0,60,1,1,1,2))&&std::isnan(plugEnergyPrism(2,60,1,0,1,2))&&std::isnan(plugEnergyPrism(2,60,0,1,1,2)),"invalid prism inputs and subminimum refused");
}

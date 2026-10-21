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

#pragma once
#include <cmath>
namespace Fluid {
struct CapSolution { double R, height, footprint, energy, pressure; };
CapSolution sphericalCap(double volume, double thetaDegrees);   // sigma = 1, no gravity
struct MeniscusSolution { double capRadius, sagitta, contactHeight, energy, pressure; };
MeniscusSolution tubeMeniscus(double tubeRadius, double volume, double thetaDegrees);   // concave (theta < 90)
struct PlugSolution { double volume=NAN, freeArea=NAN, wettedArea=NAN, energy=NAN; };
// Jaron/Collicott Eqs.1-4, circular radius R, sigma=1, zero gravity.
PlugSolution plugMinimum(double thetaDegrees, double R);
double plugEnergy(double volume, double thetaDegrees, double R); // NaN below minimum
// Thesis Eqs.4.17-4.18 (D-09): fixed menisci, growing wetted band.
double plugEnergyPrism(double volume, double thetaDegrees, double perimeter, double area, double vMin, double eMin);
double slotMeniscusRise(double B, double L = 1); // NaN when |sin(psi)| reaches 1
}

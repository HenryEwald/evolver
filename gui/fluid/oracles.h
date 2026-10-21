#pragma once
namespace Fluid {
struct CapSolution { double R, height, footprint, energy, pressure; };
CapSolution sphericalCap(double volume, double thetaDegrees);   // sigma = 1, no gravity
struct MeniscusSolution { double capRadius, sagitta, contactHeight, energy, pressure; };
MeniscusSolution tubeMeniscus(double tubeRadius, double volume, double thetaDegrees);   // concave (theta < 90)
double slotMeniscusRise(double B, double L = 1); // NaN when |sin(psi)| reaches 1
}

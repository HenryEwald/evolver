#pragma once
#include <QVector>
namespace Fluid {
struct MeniscusSolution { double rho0 = 0, curvature = 0, volume = 0, freeArea = 0, wettedArea = 0, energy = 0, contactZ = 0; };
// Liquid bridge between parallel plates z = +-H/2, liquid at rho < rho(z), contact angle theta on both.
QVector<MeniscusSolution> plateBridge(double H, double volume, double thetaDegrees);
// Sleeve (annulus) in a circular tube of radius R, liquid between rho(z) and R, contact angle theta at both ends.
QVector<MeniscusSolution> tubeSleeve(double R, double volume, double thetaDegrees);
}

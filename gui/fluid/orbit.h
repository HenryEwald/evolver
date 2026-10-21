#pragma once
#include <QString>
#include <QVector>
namespace Fluid {
struct OrbitBody { QString name; double mu,radius; };
const QVector<OrbitBody> &orbitBodies();
double orbitOmega(double mu,double bodyRadius,double altitude);
double gradientAcceleration(double omega,double s);
double gradientBond(double rho,double radius,double sigma,double omega);
}

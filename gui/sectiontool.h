#pragma once
#include <QJsonArray>
#include <QList>
#include <QString>
// VD-6: display-only preview; the engine owns every committed section.
struct SectionPlane { double normal[3]={1,0,0}; double offset=0; };
namespace Section {
int choosePlane(const QJsonArray &);
SectionPlane axisPlane(int axis,const double low[3],const double high[3]);
SectionPlane flipped(const SectionPlane &);
SectionPlane alignedToView(const double direction[3],const double centre[3]);
QString commitCommands(int plane,const SectionPlane &);
QString offCommand();
bool kept(const SectionPlane &,const double point[3]);
// The engine clips against every non-zero clip_coeff row while clip_view is on, and
// lexinit.c seeds plane 1 as {1,0,0,0}. Rows other than the tool's own therefore
// keep cutting (the "always cuts the YZ plane" defect) unless they are reported/cleared.
bool isEngineDefault(const QJsonArray &row);
QList<int> foreignPlanes(const QJsonArray &coefficients,int own); // 1-based, non-zero or unreadable rows
QString clearCommands(const QList<int> &planes);
double normalLength(const SectionPlane &);
SectionPlane unitized(const SectionPlane &); // unit normal, same half-space; unchanged if degenerate
void anglesOf(const SectionPlane &,double *azimuthDeg,double *elevationDeg);
SectionPlane withAngles(const SectionPlane &,double azimuthDeg,double elevationDeg,const double pivot[3]);
SectionPlane withNormal(const SectionPlane &,const double normal[3],const double pivot[3]); // keeps pivot on the plane
SectionPlane rotatedAbout(const SectionPlane &,int axis,double degrees,const double pivot[3]);
SectionPlane rotatedAboutVector(const SectionPlane &,const double axis[3],double degrees,const double pivot[3]); // Rodrigues, pivot stays on the plane
SectionPlane snappedToAxis(const SectionPlane &,const double pivot[3]); // normal to the nearest signed world axis
void basis(const SectionPlane &,double u[3],double v[3]); // in-plane unit axes, v = n x u
SectionPlane withDistance(const SectionPlane &,double distance); // unit normal, plane at this distance from the origin
void offsetRange(const SectionPlane &,const double low[3],const double high[3],double *lo,double *hi); // distance span of the box
}

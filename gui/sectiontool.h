#pragma once
#include <QJsonArray>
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
}

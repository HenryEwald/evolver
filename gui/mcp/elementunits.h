#pragma once
// Units of the engine's stored measures (FIX-231). The surface of a model with
// surface dimension d is measured in model_length^d and a body in
// model_length^(d+1): total_area of a string model is a length and its body
// volume an area. A string facet is the region inside its edge loop, so its
// area stays model_length^2 (doc/model.htm).
#include <QJsonObject>
#include <QString>
namespace Mcp {
struct ModelMeasure { int surface=2,facet=2; };
// From a state snapshot's values or an element page; both name the
// representation and the surface dimension. Without them (an older engine, or
// no model) the ordinary soap film applies.
inline ModelMeasure modelMeasure(const QJsonObject &source)
{
    const QString kind=source.value("representation").toString(); bool ok=false; ModelMeasure m;
    const int d=source.value("surface_dimension").toString().toInt(&ok);
    if(ok && d>0) m.surface=d; else if(kind=="string") m.surface=1;
    m.facet=kind=="string"?2:m.surface; return m;
}
inline QString lengthPower(int n) { return n==1?QString("model_length"):"model_length^"+QString::number(n); }
inline QString bodyUnit(const ModelMeasure &m) { return lengthPower(m.surface+1); }
inline QString columnUnit(const QString &c,const ModelMeasure &m)
{
    if(c=="coordinates" || c=="length") return "model_length";
    if(c=="area") return lengthPower(m.facet);
    if(c=="volume" || c=="target_volume" || c=="volconst") return bodyUnit(m);
    if(c=="pressure") return "engine_pressure";
    if(c=="density") return "engine_density";
    if(c=="boundary_parameters") return "engine_parameter";
    return "1";
}
}
